/* SPDX-License-Identifier: MIT */
/*
 * Connects the behaviour in core/ to the hardware. Every millisecond it reads
 * the inputs, asks the core what to do, and passes on the answer.
 */
#include <zephyr/drivers/adc.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

#include "powerfinger.h"
#include "sensor.h"
#include "usb.h"

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

/* If the program ever stops, a button could stay down. Restart it instead. */
#define STUCK_MS 500

#define PINS DT_PATH(zephyr_user)

static const struct gpio_dt_spec puck = GPIO_DT_SPEC_GET(PINS, puck_gpios);
static const struct gpio_dt_spec switch1 = GPIO_DT_SPEC_GET(PINS, switch1_gpios);
static const struct gpio_dt_spec switch2 = GPIO_DT_SPEC_GET(PINS, switch2_gpios);
static const struct gpio_dt_spec drag_lock = GPIO_DT_SPEC_GET(PINS, drag_lock_gpios);
static const struct gpio_dt_spec puck_click = GPIO_DT_SPEC_GET(PINS, puck_click_gpios);
static const struct gpio_dt_spec light = GPIO_DT_SPEC_GET(DT_ALIAS(led0), gpios);

/* Positions in io-channels. Its macros need plain numbers here. */
#define SPEED 0
#define STEADY 1
#define HOLD_STILL 2
#define DIALS 3

static const struct adc_dt_spec dials[DIALS] = {
	[SPEED] = ADC_DT_SPEC_GET_BY_IDX(PINS, SPEED),
	[STEADY] = ADC_DT_SPEC_GET_BY_IDX(PINS, STEADY),
	[HOLD_STILL] = ADC_DT_SPEC_GET_BY_IDX(PINS, HOLD_STILL),
};

/* Sixteen 12-bit readings add up to a 16-bit dial position. */
#define DIAL_READINGS 16
static uint32_t dial_sums[DIALS];

static const struct device *const watchdog = DEVICE_DT_GET(DT_ALIAS(watchdog0));

static K_TIMER_DEFINE(every_ms, NULL, NULL);

static bool closed(const struct gpio_dt_spec *contact)
{
	return gpio_pin_get_dt(contact) > 0;
}

/* Returns zero, which is the safe end of every dial, if it cannot be read. */
static uint32_t read_dial(int dial)
{
	uint16_t reading = 0;
	struct adc_sequence sequence = {
		.buffer = &reading,
		.buffer_size = sizeof(reading),
	};

	if (adc_sequence_init_dt(&dials[dial], &sequence) != 0 ||
	    adc_read_dt(&dials[dial], &sequence) != 0) {
		return 0;
	}
	return reading;
}

/* A running average, so that electrical noise does not reach the core. */
static void update_dial(int dial)
{
	dial_sums[dial] += read_dial(dial) - dial_sums[dial] / DIAL_READINGS;
}

static uint16_t dial_position(int dial)
{
	return (uint16_t)MIN(dial_sums[dial], PF_DIAL_MAX);
}

static int start_watchdog(void)
{
	const struct wdt_timeout_cfg timeout = {
		.window.max = STUCK_MS,
		.flags = WDT_FLAG_RESET_SOC,
	};
	int err = wdt_install_timeout(watchdog, &timeout);

	return err < 0 ? err : wdt_setup(watchdog, WDT_OPT_PAUSE_HALTED_BY_DBG);
}

static int start_controls(void)
{
	const struct gpio_dt_spec *const contacts[] = {
		&puck, &switch1, &switch2, &drag_lock, &puck_click,
	};
	int err = gpio_pin_configure_dt(&light, GPIO_OUTPUT_INACTIVE);

	for (size_t i = 0; i < ARRAY_SIZE(contacts) && !err; i++) {
		err = gpio_pin_configure_dt(contacts[i], GPIO_INPUT);
	}
	for (int i = 0; i < DIALS && !err; i++) {
		err = adc_channel_setup_dt(&dials[i]);
		dial_sums[i] = read_dial(i) * DIAL_READINGS;
	}
	return err;
}

int main(void)
{
	static pf_core core;
	uint32_t last;
	int next_dial = 0;
	int err = start_watchdog();

	if (!err) {
		err = start_controls();
	}
	if (!err) {
		err = usb_start();
	}
	if (err) {
		/* The watchdog tries again. */
		LOG_ERR("Could not start: %d", err);
		return err;
	}

	pf_init(&core);
	sensor_start();
	k_timer_start(&every_ms, K_MSEC(1), K_MSEC(1));
	last = k_uptime_get_32();

	while (true) {
		pf_input in = {0};
		pf_output out;
		uint32_t now;

		k_timer_status_sync(&every_ms);
		wdt_feed(watchdog, 0);

		update_dial(next_dial);
		next_dial = (next_dial + 1) % DIALS;

		in.sensor_ok = sensor_read(&in.dx, &in.dy);
		in.usb_ok = usb_awake();
		in.puck = closed(&puck);
		in.switch1 = closed(&switch1);
		in.switch2 = closed(&switch2);
		in.drag_lock = closed(&drag_lock);
		in.puck_click = closed(&puck_click);
		in.speed = dial_position(SPEED);
		in.steady = dial_position(STEADY);
		in.hold_still = dial_position(HOLD_STILL);

		now = k_uptime_get_32();
		out = pf_step(&core, &in, (uint16_t)MIN(now - last, UINT16_MAX));
		last = now;

		gpio_pin_set_dt(&light, out.light);
		if (out.retry_sensor) {
			sensor_start();
		}
		usb_send(&out);
	}
}
