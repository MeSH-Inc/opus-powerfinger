/* SPDX-License-Identifier: MIT */
#include "usb.h"

#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/usb/class/usbd_hid.h>
#include <zephyr/usb/usbd.h>

#include "reports.h"

LOG_MODULE_REGISTER(usb, LOG_LEVEL_INF);

/* pid.codes' shared number for private testing. Get our own before anyone
 * outside the project has a unit. */
#define VENDOR_ID 0x1209
#define PRODUCT_ID 0x0001

#define MAX_POWER_2MA (100 / 2)

#define LEFT BIT(0)
#define RIGHT BIT(1)

static const uint8_t descriptor[] = {
	HID_USAGE_PAGE(HID_USAGE_GEN_DESKTOP),
	HID_USAGE(HID_USAGE_GEN_DESKTOP_MOUSE),
	HID_COLLECTION(HID_COLLECTION_APPLICATION),
	HID_USAGE(HID_USAGE_GEN_DESKTOP_POINTER),
	HID_COLLECTION(HID_COLLECTION_PHYSICAL),
	/* Two buttons, then six unused bits */
	HID_USAGE_PAGE(HID_USAGE_GEN_BUTTON),
	HID_USAGE_MIN8(1),
	HID_USAGE_MAX8(2),
	HID_LOGICAL_MIN8(0),
	HID_LOGICAL_MAX8(1),
	HID_REPORT_SIZE(1),
	HID_REPORT_COUNT(2),
	HID_INPUT(0x02), /* data, variable, absolute */
	HID_REPORT_SIZE(6),
	HID_REPORT_COUNT(1),
	HID_INPUT(0x01), /* constant */
	/* Wheel, 8 bits */
	HID_USAGE_PAGE(HID_USAGE_GEN_DESKTOP),
	HID_USAGE(HID_USAGE_GEN_DESKTOP_WHEEL),
	HID_LOGICAL_MIN8(-127),
	HID_LOGICAL_MAX8(127),
	HID_REPORT_SIZE(8),
	HID_REPORT_COUNT(1),
	HID_INPUT(0x06), /* data, variable, relative */
	/* X and Y, 16 bits each, from -32767 to 32767 */
	HID_USAGE(HID_USAGE_GEN_DESKTOP_X),
	HID_USAGE(HID_USAGE_GEN_DESKTOP_Y),
	HID_LOGICAL_MIN16(0x01, 0x80),
	HID_LOGICAL_MAX16(0xff, 0x7f),
	HID_REPORT_SIZE(16),
	HID_REPORT_COUNT(2),
	HID_INPUT(0x06),
	HID_END_COLLECTION,
	HID_END_COLLECTION,
};

#define REPORT_BYTES 6
BUILD_ASSERT(DT_PROP(DT_NODELABEL(mouse), in_report_size) == REPORT_BYTES);

static const struct device *const mouse = DEVICE_DT_GET(DT_NODELABEL(mouse));

USBD_DEVICE_DEFINE(usb, DEVICE_DT_GET(DT_NODELABEL(zephyr_udc0)), VENDOR_ID,
		   PRODUCT_ID);
USBD_DESC_LANG_DEFINE(language);
USBD_DESC_MANUFACTURER_DEFINE(manufacturer, "PowerFinger");
USBD_DESC_PRODUCT_DEFINE(product, "PowerFinger");
USBD_DESC_CONFIG_DEFINE(configuration_name, "Mouse");
USBD_CONFIGURATION_DEFINE(configuration, 0, MAX_POWER_2MA, &configuration_name);

/* Shared with the USB thread. */
static atomic_t ready;
static atomic_t dropped; /* since the main loop last looked */
static atomic_t sending;
static atomic_t buttons_now;

/* Only used by the main loop. */
static report_queue queue;
static bool awake;
static bool restarted;

/* Belongs to the USB stack while `sending` is set. */
UDC_STATIC_BUF_DEFINE(packet, REPORT_BYTES);

static void pack(const report *r, uint8_t *bytes)
{
	bytes[0] = r->buttons;
	bytes[1] = (uint8_t)r->scroll;
	sys_put_le16((uint16_t)r->dx, &bytes[2]);
	sys_put_le16((uint16_t)r->dy, &bytes[4]);
}

static void on_ready(const struct device *dev, const bool is_ready)
{
	ARG_UNUSED(dev);
	atomic_set(&ready, is_ready);
	if (!is_ready) {
		atomic_set(&dropped, 1);
	}
	LOG_INF("USB %s", is_ready ? "connected" : "disconnected");
}

/* Also called when a report is thrown away because USB went down. */
static void on_sent(const struct device *dev, const uint8_t *const sent)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(sent);
	atomic_clear(&sending);
}

static int on_get_report(const struct device *dev, const uint8_t type,
			 const uint8_t id, const uint16_t size,
			 uint8_t *const bytes)
{
	const report still = {.buttons = (uint8_t)atomic_get(&buttons_now)};

	ARG_UNUSED(dev);
	if (type != HID_REPORT_TYPE_INPUT || id != 0 || size < REPORT_BYTES) {
		return -ENOTSUP;
	}
	pack(&still, bytes);
	return REPORT_BYTES;
}

static const struct hid_device_ops callbacks = {
	.iface_ready = on_ready,
	.get_report = on_get_report,
	.input_report_done = on_sent,
};

int usb_start(void)
{
	struct usbd_desc_node *const strings[] = {&language, &manufacturer,
						  &product};
	int err = hid_device_register(mouse, descriptor, sizeof(descriptor),
				      &callbacks);

	for (size_t i = 0; i < ARRAY_SIZE(strings) && !err; i++) {
		err = usbd_add_descriptor(&usb, strings[i]);
	}
	if (!err) {
		err = usbd_add_configuration(&usb, USBD_SPEED_FS, &configuration);
	}
	if (!err) {
		err = usbd_register_all_classes(&usb, USBD_SPEED_FS, 1, NULL);
	}
	if (!err) {
		err = usbd_init(&usb);
	}
	if (!err) {
		err = usbd_enable(&usb);
	}
	return err;
}

bool usb_awake(void)
{
	/* USB can drop and return within a millisecond. That counts too. */
	awake = !atomic_clear(&dropped) && atomic_get(&ready) &&
		!usbd_is_suspended(&usb);
	return awake;
}

void usb_send(const pf_output *out)
{
	const report next = {
		.buttons = (out->left ? LEFT : 0) | (out->right ? RIGHT : 0),
		.scroll = out->scroll,
		.dx = out->dx,
		.dy = out->dy,
	};
	report r;

	atomic_set(&buttons_now, next.buttons);

	if (!awake) {
		restarted = false;
		return;
	}
	/* The computer may still think a button is down from before it slept. */
	if (!restarted) {
		reports_restart(&queue);
		restarted = true;
	}

	reports_add(&queue, &next);
	if (atomic_get(&sending) || !reports_take(&queue, &r)) {
		return;
	}
	pack(&r, packet);
	atomic_set(&sending, 1);
	if (hid_device_submit_report(mouse, REPORT_BYTES, packet) != 0) {
		/* USB went down just now. Coming back starts over. */
		atomic_clear(&sending);
		restarted = false;
	}
}
