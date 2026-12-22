/* SPDX-License-Identifier: MIT */
/*
 * Zephyr has a PMW3610 driver, but it cannot tell when the sensor has failed
 * and cannot restart it, and SPEC.md needs both.
 *
 * Register addresses are from PixArt's datasheet. The datasheet does not give
 * the start-up order, so that follows Zephyr's driver.
 */
#include "sensor.h"

#include <zephyr/drivers/spi.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(sensor, LOG_LEVEL_INF);

/* Which way the sensor faces. Not proven yet: set these on the first unit. */
#define X_SIGN 1
#define Y_SIGN 1

#define REG_PRODUCT_ID 0x00
#define REG_MOTION 0x02
#define REG_DELTA_XY_H 0x05
#define REG_PERFORMANCE 0x11
#define REG_BURST_READ 0x12
#define REG_RUN_DOWNSHIFT 0x1b
#define REG_REST1_RATE 0x1c
#define REG_REST1_DOWNSHIFT 0x1d
#define REG_OBSERVATION1 0x2d
#define REG_POWER_UP_RESET 0x3a
#define REG_CLOCK_REQUEST 0x41
#define REG_PAGE 0x7f
#define REG_PAGE1_RES_STEP 0x05

#define WRITE 0x80

#define PRODUCT_ID 0x3e
#define RESET 0x5a
#define CLOCK_ON 0xba
#define CLOCK_OFF 0xb5
#define PAGE_0 0x00
#define PAGE_1 0xff
#define OBSERVATION1_READY 0x0f
#define MOTION_SEEN 0x80

/* Always awake, so that the first movement is not late. After a reset this
 * register reads 0x01, and without a sensor 0xff or 0x00. */
#define PERFORMANCE 0xfd

#define RES_STEP_MASK 0x1f
#define RES_STEP_3200_CPI (3200 / 200)

/* The datasheet does not say how long the sensor takes to power up. */
#define POWER_UP_MS 50
#define RESET_MS 10
#define OBSERVE_MS 10
#define CLOCK_ON_US 300
#define CHECK_EVERY_MS 100

#define SPI_MODE (SPI_WORD_SET(8) | SPI_TRANSFER_MSB | SPI_MODE_CPOL | \
		  SPI_MODE_CPHA | SPI_HALF_DUPLEX)

static const struct spi_dt_spec bus =
	SPI_DT_SPEC_GET(DT_NODELABEL(sensor), SPI_MODE);

/* Keeps the sensor selected between sending an address and reading from it. */
static const struct spi_dt_spec bus_selected =
	SPI_DT_SPEC_GET(DT_NODELABEL(sensor), SPI_MODE | SPI_HOLD_ON_CS);

static enum {
	STOPPED,
	POWERING_UP,
	RESETTING,
	OBSERVING,
	RUNNING,
} state;
static uint32_t state_since;
static uint32_t checked_at;

static void enter(int next)
{
	state = next;
	state_since = k_uptime_get_32();
}

static bool waited(uint32_t ms)
{
	/* One more, because this may be the end of a millisecond. */
	return k_uptime_get_32() - state_since > ms;
}

/* The wire has no way to report an error, so a failed read shows up as a wrong
 * value. */
static void read_registers(uint8_t address, uint8_t *values, size_t count)
{
	const struct spi_buf out = {.buf = &address, .len = 1};
	const struct spi_buf_set outs = {.buffers = &out, .count = 1};
	const struct spi_buf in = {.buf = values, .len = count};
	const struct spi_buf_set ins = {.buffers = &in, .count = 1};

	spi_write_dt(&bus_selected, &outs);
	spi_read_dt(&bus_selected, &ins);
	spi_release_dt(&bus_selected);
}

static uint8_t read_register(uint8_t address)
{
	uint8_t value = 0;

	read_registers(address, &value, 1);
	return value;
}

static void write_register(uint8_t address, uint8_t value)
{
	uint8_t bytes[] = {address | WRITE, value};
	const struct spi_buf out = {.buf = bytes, .len = sizeof(bytes)};
	const struct spi_buf_set outs = {.buffers = &out, .count = 1};

	spi_write_dt(&bus, &outs);
}

static void stop(const char *why, uint8_t value)
{
	LOG_ERR("%s: 0x%02x", why, value);
	enter(STOPPED);
}

static bool still_set_up(void)
{
	uint8_t value = read_register(REG_PERFORMANCE);

	checked_at = k_uptime_get_32();
	if (value != PERFORMANCE) {
		stop("Lost the sensor", value);
		return false;
	}
	return true;
}

static void configure(void)
{
	uint8_t res_step;

	for (uint8_t reg = REG_MOTION; reg <= REG_DELTA_XY_H; reg++) {
		read_register(reg);
	}
	write_register(REG_PERFORMANCE, PERFORMANCE);
	write_register(REG_RUN_DOWNSHIFT, 0x04);
	write_register(REG_REST1_RATE, 0x04);
	write_register(REG_REST1_DOWNSHIFT, 0x0f);

	write_register(REG_PAGE, PAGE_1);
	res_step = read_register(REG_PAGE1_RES_STEP) & ~RES_STEP_MASK;
	write_register(REG_PAGE1_RES_STEP, res_step | RES_STEP_3200_CPI);
	write_register(REG_PAGE, PAGE_0);

	write_register(REG_CLOCK_REQUEST, CLOCK_OFF);
}

void sensor_start(void)
{
	enter(POWERING_UP);
}

static void check_product(void)
{
	uint8_t id = read_register(REG_PRODUCT_ID);

	if (id != PRODUCT_ID) {
		stop("No sensor. Its product number reads", id);
		return;
	}
	write_register(REG_CLOCK_REQUEST, CLOCK_ON);
	k_busy_wait(CLOCK_ON_US);
	write_register(REG_OBSERVATION1, 0);
	enter(OBSERVING);
}

static void finish_start(void)
{
	uint8_t seen = read_register(REG_OBSERVATION1);

	if ((seen & OBSERVATION1_READY) != OBSERVATION1_READY) {
		stop("The sensor did not start", seen);
		return;
	}
	configure();
	if (still_set_up()) {
		LOG_INF("Sensor running");
		enter(RUNNING);
	}
}

/* Each axis is 12 bits, with the top four of both in the last byte. */
static int16_t twelve_bits(uint8_t high, uint8_t low)
{
	int16_t value = (int16_t)((high << 8) | low);

	return value >= 0x800 ? value - 0x1000 : value;
}

static bool read_motion(int16_t *dx, int16_t *dy)
{
	uint8_t burst[4] = {0}; /* motion, x low, y low, both high */

	read_registers(REG_BURST_READ, burst, sizeof(burst));
	if (!(burst[0] & MOTION_SEEN)) {
		return k_uptime_get_32() - checked_at < CHECK_EVERY_MS ||
		       still_set_up();
	}
	/* A sensor that has come loose looks like movement, so check first. */
	if (!still_set_up()) {
		return false;
	}
	*dx = X_SIGN * twelve_bits(burst[3] >> 4, burst[1]);
	*dy = Y_SIGN * twelve_bits(burst[3] & 0x0f, burst[2]);
	return true;
}

bool sensor_read(int16_t *dx, int16_t *dy)
{
	*dx = 0;
	*dy = 0;

	switch (state) {
	case POWERING_UP:
		if (waited(POWER_UP_MS)) {
			write_register(REG_POWER_UP_RESET, RESET);
			enter(RESETTING);
		}
		break;
	case RESETTING:
		if (waited(RESET_MS)) {
			check_product();
		}
		break;
	case OBSERVING:
		if (waited(OBSERVE_MS)) {
			finish_start();
		}
		break;
	case RUNNING:
		return read_motion(dx, dy);
	case STOPPED:
		break;
	}
	return state == RUNNING;
}
