/* SPDX-License-Identifier: MIT */
/* Lets JavaScript call core/. Everything is a 32-bit number. */
#include "powerfinger.h"

/* Bits of `pressed`. device.js uses the same order. */
enum {
	MOUSE_LEFT = 1,
	MOUSE_RIGHT = 2,
	SWITCH1 = 4,
	SWITCH2 = 8,
	SWITCH3 = 16,
	MOUSE_BUTTONS = 32,
	DRAG_LOCK = 64,
	COMPUTER_OK = 128,
};

void reset(void);
const int32_t *step(int32_t dx, int32_t dy, int32_t wheel, int32_t pressed,
		    int32_t speed, int32_t steady, int32_t hold_still,
		    int32_t elapsed_ms);

static pf_core core;

void reset(void)
{
	pf_init(&core);
}

/* Returns movement across, movement down, scroll steps, left, right, light. */
const int32_t *step(int32_t dx, int32_t dy, int32_t wheel, int32_t pressed,
		    int32_t speed, int32_t steady, int32_t hold_still,
		    int32_t elapsed_ms)
{
	static int32_t result[6];
	const pf_input in = {
		.dx = (int16_t)dx,
		.dy = (int16_t)dy,
		.wheel = (int8_t)wheel,
		.mouse_left = pressed & MOUSE_LEFT,
		.mouse_right = pressed & MOUSE_RIGHT,
		.switch1 = pressed & SWITCH1,
		.switch2 = pressed & SWITCH2,
		.switch3 = pressed & SWITCH3,
		.mouse_buttons = pressed & MOUSE_BUTTONS,
		.drag_lock = pressed & DRAG_LOCK,
		.speed = (uint16_t)speed,
		.steady = (uint16_t)steady,
		.hold_still = (uint16_t)hold_still,
		.mouse_ok = true,
		.computer_ok = pressed & COMPUTER_OK,
	};
	pf_output out = pf_step(&core, &in, (uint16_t)elapsed_ms);

	result[0] = out.dx;
	result[1] = out.dy;
	result[2] = out.scroll;
	result[3] = out.left;
	result[4] = out.right;
	result[5] = out.light;
	return result;
}
