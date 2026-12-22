/* SPDX-License-Identifier: MIT */
/*
 * PowerFinger behaviour. The rules are numbered in SPEC.md.
 *
 * No heap, no hardware and no clock: the caller passes in everything,
 * including how much time has gone by. Call pf_step() every 1 to 10 ms.
 */
#ifndef POWERFINGER_H
#define POWERFINGER_H

#include <stdbool.h>
#include <stdint.h>

#define PF_DIAL_MAX UINT16_MAX

typedef struct {
	/* Sensor counts since the last call. +x is right, +y is towards the person. */
	int16_t dx, dy;
	/* True while the contact is closed. */
	bool puck, switch1, switch2;
	/* Slide switches, true when on. */
	bool puck_click, drag_lock;
	/* Dial positions, 0 to PF_DIAL_MAX. */
	uint16_t speed, steady, hold_still;
	bool sensor_ok;
	/* False while USB is disconnected or asleep. */
	bool usb_ok;
} pf_input;

typedef struct {
	/* Pointer movement in USB directions: +x is right, +y is down. */
	int16_t dx, dy;
	/* Wheel steps. Positive scrolls up. */
	int8_t scroll;
	bool left, right;
	bool light;
	/* True on the one call in which the caller should restart the sensor. */
	bool retry_sensor;
} pf_output;

typedef struct {
	float x, y;
} pf_vec;

typedef struct {
	bool down;     /* after debouncing */
	bool changing; /* the contact disagrees with `down` */
	bool ignored;  /* treated as open until it opens */
	uint32_t ms;   /* how long it has disagreed */
} pf_switch;

/* What the switch being held is doing. */
typedef enum {
	PF_IDLE,
	PF_LEFT,
	PF_RIGHT,  /* switch 2, not yet moved far enough to scroll */
	PF_SCROLL,
	PF_SPENT,  /* this press let go of a locked drag and does nothing else */
} pf_gesture;

typedef enum { PF_NOBODY, PF_LEFT_SIDE, PF_RIGHT_SIDE } pf_side;
typedef enum { PF_NO_CLICK, PF_LEFT_CLICK, PF_RIGHT_CLICK } pf_click;

/* Private. Declared here so that the caller can place it without a heap. */
typedef struct {
	bool running;
	pf_switch puck, switch1, switch2, puck_click, drag_lock;

	pf_side winner; /* rule 9 */
	pf_gesture gesture;
	bool locked;
	uint32_t hold_ms;

	pf_click click; /* a click made by the device itself */
	uint32_t click_ms;

	bool frozen;
	pf_vec from_press;
	uint32_t released_ms;
	pf_vec held_back; /* movement since a contact closed, until it counts */

	pf_vec lag1, lag2; /* movement still inside the two steadying stages */
	pf_vec fraction;
	float scroll_counts;

	bool armed; /* rule 6: moved far enough since the last click */
	pf_vec from_spot;
	uint32_t still_ms;

	bool sensor_failed;
	uint32_t failed_ms;
} pf_core;

void pf_init(pf_core *core);
pf_output pf_step(pf_core *core, const pf_input *in, uint16_t elapsed_ms);

#endif
