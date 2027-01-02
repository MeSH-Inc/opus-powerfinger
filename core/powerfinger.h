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
	/* What the mouse sent since the last call. +x is right, +y is towards
	 * the person, and a positive wheel scrolls up. */
	int16_t dx, dy;
	int8_t wheel;
	/* True while pressed. */
	bool mouse_left, mouse_right, switch1, switch2, switch3;
	/* Slide switches, true when on. */
	bool mouse_buttons, drag_lock;
	/* Dial positions, 0 to PF_DIAL_MAX. */
	uint16_t speed, steady, hold_still;
	/* False while no working mouse is plugged in. */
	bool mouse_ok;
	/* False while the computer is disconnected or asleep. */
	bool computer_ok;
} pf_input;

typedef struct {
	/* Pointer movement in USB directions: +x is right, +y is down. */
	int16_t dx, dy;
	/* Wheel steps. Positive scrolls up. */
	int8_t scroll;
	bool left, right;
	bool light;
	/* True on the one call in which the caller should wake the computer. */
	bool wake;
} pf_output;

typedef struct {
	float x, y;
} pf_vec;

/* Movement still inside a two-stage low-pass filter. */
typedef struct {
	pf_vec first, second;
} pf_filter;

typedef struct {
	bool down;     /* after debouncing */
	bool changing; /* the contact disagrees with `down` */
	bool ignored;  /* treated as open until it opens */
	uint32_t ms;   /* how long it has disagreed */
} pf_switch;

enum {
	PF_MOUSE_LEFT,
	PF_MOUSE_RIGHT,
	PF_SWITCH1,
	PF_SWITCH2,
	PF_SWITCH3,
	PF_CONTACTS
};

/* What the press being held is doing. */
typedef enum {
	PF_IDLE,
	PF_LEFT,
	PF_RIGHT,  /* has not scrolled yet, so it is still a right-click */
	PF_SCROLL,
	PF_SPENT,  /* does nothing more until it is released */
} pf_gesture;

typedef enum { PF_NOBODY, PF_LEFT_SIDE, PF_RIGHT_SIDE } pf_side;
typedef enum { PF_NO_CLICK, PF_LEFT_CLICK, PF_RIGHT_CLICK } pf_click;

/* Private. Declared here so that the caller can place it without a heap. */
typedef struct {
	bool started;
	bool running;
	pf_switch contact[PF_CONTACTS];
	pf_switch mouse_buttons, drag_lock;

	pf_filter steadying; /* rule 2 */
	pf_filter calming;   /* the extra steadying for judging stillness */
	pf_vec fraction;

	pf_side winner; /* rule 9 */
	pf_gesture gesture;
	bool locked;
	uint32_t hold_ms;

	pf_click click; /* a click made by the device itself */
	uint32_t click_ms;
	bool echo; /* a hold-still click so recent that a press belongs to it */

	bool frozen;	   /* rule 4 */
	bool freeze_ends;  /* by itself, because it began with a release */
	uint32_t freeze_ms;
	pf_vec from_freeze;
	pf_vec to_come;	   /* what steadying still held when the freeze began */
	pf_vec held_back;  /* movement since a contact began to change */
	bool repositioning;

	float scroll_counts;
	int32_t wheel;

	bool armed; /* rule 6: has moved since the last click */
	pf_vec from_spot;
	uint32_t still_ms;

	uint32_t blink_ms;
} pf_core;

void pf_init(pf_core *core);
pf_output pf_step(pf_core *core, const pf_input *in, uint16_t elapsed_ms);

#endif
