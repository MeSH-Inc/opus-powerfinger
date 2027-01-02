/* SPDX-License-Identifier: MIT */
/* Tests for the numbered rules in SPEC.md. Run them with `make -C core`. */
#include "powerfinger.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846

/* The still distance S, and one scroll step, in pointer counts. */
#define STILL 20
#define SCROLL_STEP 40

/* The lowest Speed, where one pointer count is exactly four mouse counts. */
#define SLOWEST 0
#define MOUSE_PER_POINTER 4

/* Last dial position that is off, first that is not, and half way up. */
#define DIAL_LAST_OFF 3276
#define DIAL_FIRST_ON 3277
#define DIAL_HALF ((DIAL_FIRST_ON + PF_DIAL_MAX) / 2)

static int failures;
static const char *test_name;

#define CHECK(condition)                                                       \
	do {                                                                   \
		if (!(condition)) {                                            \
			failures++;                                            \
			printf("FAIL %s\n     line %d: %s\n", test_name,       \
			       __LINE__, #condition);                          \
		}                                                              \
	} while (0)

#define CHECK_NEAR(value, wanted, slack)                                       \
	do {                                                                   \
		double got_ = (value), want_ = (wanted);                       \
		if (!(fabs(got_ - want_) <= (slack))) {                        \
			failures++;                                            \
			printf("FAIL %s\n     line %d: %s is %g, not %g\n",    \
			       test_name, __LINE__, #value, got_, want_);      \
		}                                                              \
	} while (0)

/* ---- A pretend device ---- */

typedef struct {
	pf_core core;
	pf_input in;
	pf_output out;
	uint16_t dt;
	int now;
	/* A sideways shake added to everything the hand does. */
	double shake_size, shake_hz;
	int shaken;
	/* Totals since the last forget(). */
	int x, y, scroll;
	int left_clicks, right_clicks, wakes;
} rig;

static void step(rig *r)
{
	pf_output before = r->out;

	if (r->shake_size > 0) {
		int at;

		r->now += r->dt;
		at = (int)lround(MOUSE_PER_POINTER * r->shake_size *
				 sin(2 * PI * r->shake_hz * r->now / 1000));
		r->in.dx = (int16_t)(r->in.dx + at - r->shaken);
		r->shaken = at;
	}
	r->out = pf_step(&r->core, &r->in, r->dt);
	r->x += r->out.dx;
	r->y += r->out.dy;
	r->scroll += r->out.scroll;
	r->left_clicks += r->out.left && !before.left;
	r->right_clicks += r->out.right && !before.right;
	r->wakes += r->out.wake;
	r->in.dx = 0;
	r->in.dy = 0;
	r->in.wheel = 0;
}

static void run(rig *r, int ms)
{
	for (int t = 0; t < ms; t += r->dt) {
		step(r);
	}
}

static void forget(rig *r)
{
	r->x = r->y = r->scroll = 0;
	r->left_clicks = r->right_clicks = r->wakes = 0;
}

/* Slides evenly, in mouse counts. */
static void slide_mouse(rig *r, int x, int y, int ms)
{
	int steps = ms / r->dt;

	for (int i = 0; i < steps; i++) {
		r->in.dx = (int16_t)(x * (i + 1) / steps - x * i / steps);
		r->in.dy = (int16_t)(y * (i + 1) / steps - y * i / steps);
		step(r);
	}
}

/* Slides evenly, in pointer counts at the lowest Speed. */
static void slide(rig *r, int x, int y, int ms)
{
	slide_mouse(r, x * MOUSE_PER_POINTER, y * MOUSE_PER_POINTER, ms);
}

/* Everything off, nothing pressed, mouse and computer ready, not yet started. */
static rig cold_rig(void)
{
	rig r = {.dt = 1};

	r.in.speed = SLOWEST;
	r.in.mouse_buttons = true;
	r.in.mouse_ok = true;
	r.in.computer_ok = true;
	pf_init(&r.core);
	return r;
}

static rig new_rig(void)
{
	rig r = cold_rig();

	step(&r);
	return r;
}

static rig steady_rig(void)
{
	rig r = new_rig();

	r.in.steady = PF_DIAL_MAX;
	return r;
}

/* Long enough for any press to count, or any release. */
#define PRESS_TIME 21

static int release_time(const rig *r)
{
	return r->in.steady > DIAL_LAST_OFF ? 152 : 21;
}

static void close_switch(rig *r, bool *contact)
{
	*contact = true;
	run(r, PRESS_TIME);
}

static void open_switch(rig *r, bool *contact)
{
	*contact = false;
	run(r, release_time(r));
}

static void tap(rig *r, bool *contact)
{
	close_switch(r, contact);
	open_switch(r, contact);
}

/* ---- 1. Move ---- */

static void rule1_gain(void)
{
	rig r = new_rig();

	slide_mouse(&r, 1000, -1000, 100);
	CHECK(r.x == 250 && r.y == -250);

	forget(&r);
	r.in.speed = PF_DIAL_MAX;
	slide_mouse(&r, 1000, -1000, 100);
	CHECK(r.x == 4000 && r.y == -4000);

	forget(&r);
	r.in.speed = PF_DIAL_MAX / 2;
	slide_mouse(&r, 10000, -10000, 100);
	CHECK_NEAR(r.x, 10000, 1);
	CHECK_NEAR(r.y, -10000, 1);

	forget(&r);
	r.in.speed = PF_DIAL_MAX / 4;
	slide_mouse(&r, 10000, 0, 100);
	CHECK_NEAR(r.x, 5000, 1);
}

static void rule1_slow_movement_is_kept(void)
{
	rig r = new_rig();

	for (int i = 0; i < 20000; i++) {
		r.in.dx = 1;
		r.in.dy = -1;
		step(&r);
		run(&r, 3);
	}
	CHECK(r.x == 5000 && r.y == -5000);
}

static void rule1_no_acceleration(void)
{
	rig slow = new_rig(), fast = new_rig();

	slow.in.speed = fast.in.speed = 40000;
	slide_mouse(&slow, 5000, 0, 5000);
	slide_mouse(&fast, 5000, 0, 20);
	CHECK_NEAR(slow.x, fast.x, 1);
}

static void rule1_extreme_counts(void)
{
	rig r = new_rig();

	r.in.speed = PF_DIAL_MAX;
	r.in.dx = INT16_MIN;
	r.in.dy = INT16_MAX;
	step(&r);
	CHECK(r.out.dx == -INT16_MAX && r.out.dy == INT16_MAX);
	run(&r, 10);
	CHECK(r.x == 4 * INT16_MIN && r.y == 4 * INT16_MAX);
}

/* ---- 2. Steady ---- */

/* Shakes the mouse and returns how much of the shake reaches the pointer. */
static double shake_kept(uint16_t steady, double hz, uint16_t dt)
{
	rig r = new_rig();
	double biggest = 0;

	r.in.steady = steady;
	r.dt = dt;
	r.shake_size = 500;
	r.shake_hz = hz;
	run(&r, 5000);
	for (int t = 0; t < 5000; t += dt) {
		step(&r);
		biggest = fmax(biggest, abs(r.x));
	}
	return biggest / r.shake_size;
}

/* How long the pointer trails behind an even slide, in ms. */
static double lag_ms(uint16_t steady)
{
	rig r = new_rig();

	r.in.steady = steady;
	slide(&r, 20000, 0, 2000);
	return (20000 - r.x) / 10.0;
}

static void rule2_off_changes_nothing(void)
{
	rig r = new_rig();

	r.in.steady = DIAL_LAST_OFF;
	for (int i = -50; i < 50; i++) {
		slide(&r, i, -i, 1);
		CHECK(r.out.dx == i && r.out.dy == -i);
	}
}

static void rule2_full(void)
{
	const uint16_t intervals[] = {1, 5, 10};

	for (int i = 0; i < 3; i++) {
		CHECK(shake_kept(PF_DIAL_MAX, 6, intervals[i]) <= 0.25);
		CHECK(shake_kept(PF_DIAL_MAX, 0.5, intervals[i]) >= 0.90);
	}
	CHECK(lag_ms(PF_DIAL_MAX) <= 120);
	CHECK(lag_ms(PF_DIAL_MAX) >= 60);
}

static void rule2_in_between(void)
{
	CHECK(lag_ms(DIAL_FIRST_ON) < 1);
	CHECK_NEAR(lag_ms(DIAL_HALF), lag_ms(PF_DIAL_MAX) / 2, 1);
}

static void rule2_ends_in_the_same_place(void)
{
	rig r = steady_rig();

	slide(&r, 3000, -1234, 150);
	run(&r, 2000);
	CHECK_NEAR(r.x, 3000, 1);
	CHECK_NEAR(r.y, -1234, 1);

	/* Turning the dial while moving loses nothing either. */
	forget(&r);
	slide(&r, 3000, 0, 100);
	r.in.steady = 30000;
	slide(&r, 3000, 0, 100);
	r.in.steady = 0;
	slide(&r, 3000, 0, 100);
	CHECK_NEAR(r.x, 9000, 1);
}

/* ---- 3. Click ---- */

static void rule3_either_contact_is_left(void)
{
	rig r = new_rig();
	bool *contacts[] = {&r.in.mouse_left, &r.in.switch1};

	for (int i = 0; i < 2; i++) {
		forget(&r);
		close_switch(&r, contacts[i]);
		CHECK(r.out.left && !r.out.right);
		run(&r, 5000);
		CHECK(r.out.left);
		open_switch(&r, contacts[i]);
		CHECK(!r.out.left);
		CHECK(r.left_clicks == 1 && r.right_clicks == 0);
	}
}

static void rule3_both_together_are_one_click(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.mouse_left);
	close_switch(&r, &r.in.switch1);
	open_switch(&r, &r.in.mouse_left);
	CHECK(r.out.left);
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left && r.left_clicks == 1);
}

static void rule3_timing(void)
{
	const uint16_t dials[] = {DIAL_LAST_OFF, DIAL_HALF, PF_DIAL_MAX};
	const int releases[] = {20, 85, 150};

	for (int i = 0; i < 3; i++) {
		rig r = new_rig();

		/* The first call only notices the change. */
		r.in.steady = dials[i];
		r.in.switch1 = true;
		run(&r, 1 + 7);
		CHECK(!r.out.left);
		run(&r, 1);
		CHECK(r.out.left);

		/* Half way up the dial, rounding may take 1 ms off. */
		r.in.switch1 = false;
		run(&r, 1 + releases[i] - (i == 1 ? 2 : 1));
		CHECK(r.out.left);
		run(&r, i == 1 ? 2 : 1);
		CHECK(!r.out.left);
	}
}

static void rule3_bounce(void)
{
	rig r = new_rig();

	for (int i = 0; i < 20; i++) {
		r.in.switch1 = true;
		run(&r, 1 + 7);
		r.in.switch1 = false;
		run(&r, 1);
	}
	CHECK(r.left_clicks == 0);

	close_switch(&r, &r.in.switch1);
	for (int i = 0; i < 20; i++) {
		r.in.switch1 = false;
		run(&r, 1 + 19);
		r.in.switch1 = true;
		run(&r, 1);
	}
	CHECK(r.out.left && r.left_clicks == 1);
}

static void rule3_shaky_press(void)
{
	/* A 6 Hz shake on the switch: once with Steady full, three times without. */
	for (int full = 0; full < 2; full++) {
		rig r = full ? steady_rig() : new_rig();

		for (int i = 0; i < 3; i++) {
			r.in.switch1 = true;
			run(&r, 85);
			r.in.switch1 = false;
			run(&r, 80);
		}
		run(&r, 1000);
		CHECK(r.left_clicks == (full ? 1 : 3) && !r.out.left);
	}
}

static void rule3_one_reading_is_never_a_press(void)
{
	rig r = new_rig();

	r.dt = 10;
	r.in.switch1 = true;
	step(&r);
	r.in.switch1 = false;
	run(&r, 100);
	CHECK(r.left_clicks == 0);
}

static void rule3_mouse_buttons_off(void)
{
	rig r = new_rig();

	r.in.mouse_buttons = false;
	run(&r, 100);

	/* A resting hand does not click, scroll or hold up the pointer. */
	for (int i = 0; i < 200; i++) {
		r.in.mouse_left = i % 50 < 45;
		r.in.mouse_right = i % 40 < 35;
		r.in.wheel = 1;
		slide(&r, 7, 0, 1);
		CHECK(r.out.dx == 7);
	}
	r.in.mouse_left = r.in.mouse_right = true;
	run(&r, 1000);
	CHECK(r.left_clicks == 0 && r.right_clicks == 0 && r.scroll == 0);

	/* Everything else works with the hand still resting there. */
	close_switch(&r, &r.in.switch1);
	CHECK(r.out.left);
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left && r.left_clicks == 1);
	tap(&r, &r.in.switch2);
	CHECK(r.right_clicks == 1);
	r.in.hold_still = PF_DIAL_MAX;
	run(&r, 500);
	slide(&r, 1000, 0, 100);
	run(&r, 1000);
	CHECK(r.left_clicks == 2);
}

static void rule3_turning_mouse_buttons_on(void)
{
	/* The hand may have settled long before, or only just. */
	for (int rested = 0; rested <= 30; rested++) {
		rig r = new_rig();

		r.in.mouse_buttons = false;
		run(&r, 100);
		r.in.mouse_left = r.in.mouse_right = true;
		run(&r, rested);
		r.in.mouse_buttons = true;
		run(&r, 3000);
		open_switch(&r, &r.in.mouse_right);
		open_switch(&r, &r.in.mouse_left);
		CHECK(r.left_clicks == 0 && r.right_clicks == 0);

		close_switch(&r, &r.in.mouse_left);
		CHECK(r.out.left && r.left_clicks == 1);
	}
}

static void rule3_turning_mouse_buttons_off(void)
{
	rig r = new_rig();

	/* It lets go of a button that is held, but not of switch 1. */
	close_switch(&r, &r.in.mouse_left);
	r.in.mouse_buttons = false;
	run(&r, 1 + 19);
	CHECK(r.out.left);
	run(&r, 1);
	CHECK(!r.out.left);

	r = new_rig();
	close_switch(&r, &r.in.mouse_left);
	close_switch(&r, &r.in.switch1);
	r.in.mouse_buttons = false;
	run(&r, 1000);
	CHECK(r.out.left && r.left_clicks == 1);
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left);
}

/* ---- 4. Freeze ---- */

static void rule4_still_distance(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch1);
	slide(&r, STILL, 0, 100);
	run(&r, 2000);
	slide(&r, -2 * STILL, 0, 200);
	run(&r, 2000);
	slide(&r, STILL, STILL, 200);
	run(&r, 2000);
	CHECK(r.x == 0 && r.y == 0);

	/* A quarter of a count beyond S lets go. The next movement counts. */
	slide_mouse(&r, 0, 1, 1);
	run(&r, 2000);
	slide(&r, 40, 0, 10);
	CHECK(r.x == 40 && r.y == 0 && r.out.left);
}

static void rule4_still_distance_follows_the_pointer(void)
{
	/* At the top Speed, the same distance takes a sixteenth of the hand. */
	rig r = new_rig();

	r.in.speed = PF_DIAL_MAX;
	close_switch(&r, &r.in.switch1);
	slide_mouse(&r, STILL / 4, 0, 10);
	slide_mouse(&r, 0, 0, 100);
	CHECK(r.x == 0);
	slide_mouse(&r, 1, 0, 1);
	slide_mouse(&r, 10, 0, 10);
	CHECK(r.x == 40);
}

static void rule4_still_distance_with_steady_on(void)
{
	/* The same distance, once steadying has caught up. */
	for (int counts = STILL - 1; counts <= STILL + 1; counts += 2) {
		rig r = steady_rig();

		close_switch(&r, &r.in.switch1);
		slide(&r, counts, 0, 100);
		run(&r, 3000);
		forget(&r);
		slide(&r, 0, -100, 10);
		run(&r, 2000);
		CHECK_NEAR(r.y, counts < STILL ? 0 : -100, counts < STILL ? 85 : 1);
		CHECK((r.y == -100 || r.y == -99) == (counts > STILL));
	}
}

static void rule4_frozen_movement_is_thrown_away(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch1);
	slide(&r, 60, 0, 60);
	CHECK(r.x == 60 - (STILL + 1));
	open_switch(&r, &r.in.switch1);
	run(&r, 1000);
	CHECK(r.x == 60 - (STILL + 1));
}

static void rule4_thaws_after_release(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch1);
	r.in.switch1 = false;
	run(&r, 21);
	CHECK(!r.out.left);
	run(&r, 298);
	slide(&r, 5, 0, 1);
	CHECK(r.x == 0);
	slide(&r, 5, 0, 1); /* 300 ms: this call still belongs to the freeze */
	CHECK(r.x == 0);
	slide(&r, 5, 0, 1);
	CHECK(r.x == 5);
}

static void rule4_never_thaws_while_held(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch1);
	run(&r, 10000);
	slide(&r, STILL, 0, 100);
	CHECK(r.x == 0);
}

static void rule4_each_press_starts_again(void)
{
	rig r = new_rig();

	for (int i = 0; i < 5; i++) {
		close_switch(&r, &r.in.switch1);
		slide(&r, 15, 0, 20);
		open_switch(&r, &r.in.switch1);
		slide(&r, 15, 0, 20);
		run(&r, 200);
	}
	CHECK(r.left_clicks == 5 && r.x == 0);
}

static void rule4_knock_while_the_contact_closes(void)
{
	bool full[] = {false, true};

	for (int i = 0; i < 2; i++) {
		rig r = full[i] ? steady_rig() : new_rig();

		r.in.switch1 = true;
		slide(&r, 13, 13, 8);
		CHECK(r.x == 0 && r.y == 0);
		run(&r, 1000);
		CHECK(r.out.left && r.x == 0 && r.y == 0);

		/* A contact that opens again was not a press. Nothing is lost. */
		r = full[i] ? steady_rig() : new_rig();
		r.in.switch1 = true;
		slide(&r, 13, 13, 8);
		CHECK(r.x == 0);
		r.in.switch1 = false;
		step(&r);
		CHECK(full[i] || (r.x == 13 && r.y == 13));
		run(&r, 1000);
		CHECK_NEAR(r.x, 13, full[i]);
		CHECK_NEAR(r.y, 13, full[i]);
		CHECK(r.left_clicks == 0);
	}
}

/* Drags something with switch 1, and leaves it held. */
static void drag(rig *r)
{
	close_switch(r, &r->in.switch1);
	slide(r, 600, 0, 600);
	run(r, 1000);
	CHECK(r->out.left && r->x > 100);
	forget(r);
}

static void rule4_letting_go_of_a_drag(void)
{
	for (int full = 0; full < 2; full++) {
		rig r = full ? steady_rig() : new_rig();
		int release = full ? 150 : 20;

		/* A knock as the contact opens moves nothing, then or later. */
		drag(&r);
		r.in.switch1 = false;
		slide(&r, 13, 13, 15);
		CHECK(r.out.left && r.x == 0 && r.y == 0);
		run(&r, release - 15 + 1);
		CHECK(!r.out.left && r.x == 0);
		run(&r, 1000);
		CHECK(r.x == 0 && r.y == 0);
	}
}

static void rule4_a_flicker_in_a_drag_loses_nothing(void)
{
	for (int full = 0; full < 2; full++) {
		rig r = full ? steady_rig() : new_rig();

		drag(&r);
		r.in.switch1 = false;
		slide(&r, 60, 0, full ? 140 : 18);
		CHECK(r.x == 0);
		r.in.switch1 = true;
		slide(&r, 60, 0, 60);
		run(&r, 1000);
		CHECK(r.out.left && r.left_clicks == 0);
		CHECK_NEAR(r.x, 120, full);
	}
}

static void rule4_the_drop_does_not_glide(void)
{
	rig r = steady_rig();
	int dropped = 0;

	/* Let go before steadying has caught up. */
	drag(&r);
	slide(&r, 1000, 0, 100);
	r.in.switch1 = false;
	for (int i = 0; i < 2000; i++) {
		bool was = r.out.left;

		step(&r);
		if (was && !r.out.left) {
			dropped = r.x;
		}
	}
	CHECK(dropped > 100);
	CHECK_NEAR(r.x, dropped, 3);
}

static void rule4_click_straight_after_a_flick(void)
{
	/* What steadying still holds is not a drag, and does not come out. */
	for (int hold = 9; hold < 3000; hold += 300) {
		rig r = steady_rig();

		slide(&r, 3000, -1000, 100);
		r.in.switch1 = true;
		run(&r, 9);
		CHECK(r.out.left);
		forget(&r);
		run(&r, hold);
		CHECK(r.x == 0 && r.y == 0);
		open_switch(&r, &r.in.switch1);
		run(&r, 1000);
		CHECK_NEAR(r.x, 0, 12);
		CHECK_NEAR(r.y, 0, 4);
	}

	/* Moving somewhere else is still a drag. */
	rig r = steady_rig();

	slide(&r, 3000, 0, 100);
	close_switch(&r, &r.in.switch1);
	forget(&r);
	slide(&r, 0, 200, 200);
	run(&r, 1000);
	CHECK(r.out.left && r.y > 50);
}

/* The middle of the shake over the next second, and how far it swings. */
static double middle(rig *r, double *swing)
{
	double sum = 0, low = 1e9, high = -1e9;

	for (int i = 0; i < 1000; i++) {
		step(r);
		sum += r->x;
		low = fmin(low, r->x);
		high = fmax(high, r->x);
	}
	*swing = high - low;
	return sum / 1000;
}

static void rule4_shaking_while_clicking(void)
{
	const double hz[] = {4, 5, 6, 8, 10};

	/* A 10 mm shake with an ordinary mouse, clicking at every point in it. */
	for (int f = 0; f < 5; f++) {
		for (int wait = 0; wait < 250; wait += 7) {
			rig r = steady_rig();
			double swing, unused, before, after;
			int down;

			r.shake_size = 197;
			r.shake_hz = hz[f];
			run(&r, 2000);
			before = middle(&r, &swing);
			run(&r, wait);
			r.in.switch1 = true;
			run(&r, 9);
			CHECK(r.out.left);
			down = r.x;
			run(&r, 150);
			r.in.switch1 = false;
			run(&r, 152);
			CHECK(!r.out.left && r.x == down);
			run(&r, 1000);
			after = middle(&r, &unused);
			CHECK(fabs(after - before) <= swing + 2);
			CHECK(r.left_clicks == 1);
		}
		if (failures) {
			return;
		}
	}
}

/* ---- 5. Drag ---- */

static void rule5_hold_and_slide(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch1);
	slide(&r, 1000, 0, 1000);
	CHECK(r.out.left && r.x == 1000 - (STILL + 1));
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left && !r.out.light && r.left_clicks == 1);
}

/* Presses switch 1 and holds it until it has been down for `ms`. */
static void hold_switch1(rig *r, int ms)
{
	r->in.switch1 = true;
	run(r, 9);
	CHECK(r->out.left);
	run(r, ms);
}

static void rule5_lock_takes_one_second(void)
{
	rig r = new_rig();

	r.in.drag_lock = true;
	run(&r, 100);
	hold_switch1(&r, 999);
	CHECK(!r.out.light);
	run(&r, 1);
	CHECK(r.out.light);
	open_switch(&r, &r.in.switch1);
	run(&r, 5000);
	CHECK(r.out.left && r.out.light);
	slide(&r, 1000, 0, 100);
	CHECK(r.x == 1000 && r.left_clicks == 1);

	r = new_rig();
	r.in.drag_lock = true;
	run(&r, 100);
	hold_switch1(&r, 900);
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left && !r.out.light);
}

static void rule5_no_lock_without_the_slide_switch(void)
{
	rig r = new_rig();

	hold_switch1(&r, 5000);
	CHECK(!r.out.light);

	/* Only time with Drag lock on counts. */
	r.in.drag_lock = true;
	run(&r, 900);
	CHECK(!r.out.light);
	run(&r, 200);
	CHECK(r.out.light);
}

static rig locked_rig(void)
{
	rig r = new_rig();

	r.in.drag_lock = true;
	run(&r, 100);
	hold_switch1(&r, 1000);
	open_switch(&r, &r.in.switch1);
	run(&r, 500);
	CHECK(r.out.left && r.out.light);
	forget(&r);
	return r;
}

static void rule5_left_or_right_lets_go(void)
{
	for (int i = 0; i < 4; i++) {
		rig r = locked_rig();
		bool *contacts[] = {&r.in.mouse_left, &r.in.switch1,
				    &r.in.mouse_right, &r.in.switch2};

		*contacts[i] = true;
		run(&r, 8);
		CHECK(r.out.left);
		run(&r, 1);
		CHECK(!r.out.left && !r.out.light);

		/* It freezes the pointer, and does nothing else. */
		slide(&r, STILL, 0, 100);
		CHECK(r.x == 0);
		slide(&r, 0, 1000, 100);
		run(&r, 3000);
		CHECK(!r.out.light);
		open_switch(&r, contacts[i]);
		run(&r, 1000);
		CHECK(r.left_clicks == 0 && r.right_clicks == 0);
		CHECK(r.scroll == 0 && !r.out.left);

		/* The press after that is ordinary. */
		close_switch(&r, &r.in.switch1);
		CHECK(r.out.left);
	}
}

static void rule5_mouse_buttons_off_keeps_the_lock(void)
{
	rig r = locked_rig();

	/* A resting hand cannot let go of the drag. A switch still can. */
	r.in.mouse_buttons = false;
	run(&r, 100);
	close_switch(&r, &r.in.mouse_left);
	run(&r, 1000);
	CHECK(r.out.left && r.out.light);
	close_switch(&r, &r.in.switch2);
	CHECK(!r.out.left && !r.out.light);
}

static void rule5_turning_it_off_lets_go(void)
{
	rig r = locked_rig();

	r.in.drag_lock = false;
	run(&r, 21);
	CHECK(!r.out.left && !r.out.light);

	r = new_rig();
	r.in.drag_lock = true;
	run(&r, 100);
	hold_switch1(&r, 1500);
	r.in.drag_lock = false;
	run(&r, 100);
	CHECK(r.out.left && !r.out.light);
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left);
}

/* ---- 6. Hold still to click ---- */

static rig dwell_rig(uint16_t dial)
{
	rig r = new_rig();

	r.in.hold_still = dial;
	return r;
}

/* One count more than S, so that it counts as moving. */
static void hop(rig *r)
{
	slide(r, STILL + 1, 0, 1);
}

static void rule6_wait(void)
{
	const uint16_t dials[] = {DIAL_FIRST_ON, DIAL_HALF, PF_DIAL_MAX};
	const int waits[] = {2000, 1250, 500};

	for (int i = 0; i < 3; i++) {
		rig r = dwell_rig(dials[i]);

		hop(&r);
		run(&r, waits[i] - 1);
		CHECK(r.left_clicks == 0);
		run(&r, 1);
		CHECK(r.left_clicks == 1);
		run(&r, 10000);
		CHECK(r.left_clicks == 1 && !r.out.left);
	}
}

static void rule6_never_by_itself(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	run(&r, 10000);
	slide(&r, STILL, 0, 1);
	run(&r, 10000);
	CHECK(r.left_clicks == 0);

	r = dwell_rig(DIAL_LAST_OFF);
	slide(&r, 1000, 0, 100);
	run(&r, 10000);
	CHECK(r.left_clicks == 0);

	/* Turning the dial up is not a reason to click either. */
	r.in.hold_still = PF_DIAL_MAX;
	run(&r, 10000);
	CHECK(r.left_clicks == 0);
}

static void rule6_needs_new_movement_each_time(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	slide(&r, 1000, 0, 100);
	run(&r, 1000);
	CHECK(r.left_clicks == 1);
	slide(&r, STILL, 0, 1);
	run(&r, 5000);
	CHECK(r.left_clicks == 1);
	hop(&r);
	run(&r, 1000);
	CHECK(r.left_clicks == 2);
}

static void rule6_slow_movement(void)
{
	/* Drifting is never a reason to click, however far it goes. */
	const uint16_t dials[] = {DIAL_FIRST_ON, PF_DIAL_MAX};
	const int waits[] = {2000, 500};

	for (int i = 0; i < 2; i++) {
		rig r = dwell_rig(dials[i]);

		/* Nine tenths of S in each wait. */
		for (int n = 0; n < 4000; n++) {
			slide_mouse(&r, 1, 0, 1);
			run(&r, waits[i] * 10 / (STILL * MOUSE_PER_POINTER * 9));
		}
		CHECK(r.x == 1000 && r.left_clicks == 0);

		/* Nor is it stillness, once it is faster than that. */
		r = dwell_rig(dials[i]);
		hop(&r);
		slide(&r, 1000, 0, 45 * waits[i]);
		CHECK(r.left_clicks == 0);
		run(&r, waits[i] + 1);
		CHECK(r.left_clicks == 1);
	}
}

static void rule6_leaving_the_spot_starts_again(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	hop(&r);
	for (int i = 0; i < 10; i++) {
		run(&r, 490);
		slide(&r, STILL + 5, 0, 1);
	}
	CHECK(r.left_clicks == 0);

	/* Trembling around the spot does not. */
	for (int i = 0; i < 49; i++) {
		slide(&r, i % 2 ? 15 : -15, 0, 10);
	}
	CHECK(r.left_clicks == 0);
	run(&r, 20);
	CHECK(r.left_clicks == 1);
}

static void rule6_shaking(void)
{
	/* A 4 mm shake with an ordinary mouse still settles with Steady full,
	 * and does not click again by itself. */
	for (int hz = 4; hz <= 10; hz += 2) {
		rig r = dwell_rig(DIAL_HALF);

		r.in.steady = PF_DIAL_MAX;
		r.shake_size = 79;
		r.shake_hz = hz;
		run(&r, 5000);
		CHECK(r.left_clicks <= 1);
		slide(&r, 1000, 0, 500);
		forget(&r);
		run(&r, 2500);
		CHECK(r.left_clicks == 1);
		run(&r, 20000);
		CHECK(r.left_clicks == 1);
	}
}

static void rule6_not_around_presses(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	/* Nudges before and just after a click do not lead to another. */
	slide(&r, 15, 0, 10);
	tap(&r, &r.in.switch1);
	slide(&r, 15, 0, 10);
	run(&r, 3000);
	CHECK(r.left_clicks == 1);

	/* While pressed, or after it, until the pointer moves again. */
	close_switch(&r, &r.in.switch1);
	slide(&r, 1000, 0, 100);
	run(&r, 3000);
	open_switch(&r, &r.in.switch1);
	run(&r, 3000);
	CHECK(r.left_clicks == 2);

	/* Scrolling. */
	close_switch(&r, &r.in.switch2);
	slide(&r, 0, 1000, 100);
	run(&r, 3000);
	open_switch(&r, &r.in.switch2);
	run(&r, 3000);
	CHECK(r.left_clicks == 2 && r.right_clicks == 0);

	slide(&r, 1000, 0, 100);
	run(&r, 1000);
	CHECK(r.left_clicks == 3);

	/* A switch that lost under rule 9 is still held. */
	close_switch(&r, &r.in.switch1);
	close_switch(&r, &r.in.switch2);
	open_switch(&r, &r.in.switch1);
	run(&r, 1000);
	slide(&r, 1000, 0, 100);
	run(&r, 3000);
	CHECK(r.left_clicks == 4);
}

static void rule6_not_during_a_locked_drag(void)
{
	rig r = locked_rig();

	r.in.hold_still = PF_DIAL_MAX;
	slide(&r, 1000, 0, 100);
	run(&r, 3000);
	CHECK(r.out.left);
	r.in.drag_lock = false;
	run(&r, 3000);
	CHECK(r.left_clicks == 0 && !r.out.left);

	/* A wait does not carry on from inside the drag. */
	r = locked_rig();
	r.in.hold_still = PF_DIAL_MAX;
	slide(&r, 1000, 0, 100);
	run(&r, 300);
	r.in.drag_lock = false;
	run(&r, 3000);
	CHECK(r.left_clicks == 0 && !r.out.left);
}

static void rule6_not_just_before_a_press(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	hop(&r);
	run(&r, 495);
	r.in.switch1 = true;
	run(&r, 8);
	CHECK(!r.out.left);
	run(&r, 1);
	CHECK(r.out.left);
	open_switch(&r, &r.in.switch1);
	run(&r, 3000);
	CHECK(r.left_clicks == 1);
}

/* Holds still until the device clicks, then waits `ms` more. */
static rig clicked_rig(int ms)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	hop(&r);
	run(&r, 500);
	CHECK(r.out.left && r.left_clicks == 1);
	run(&r, ms);
	forget(&r);
	return r;
}

static void rule6_a_late_press_is_the_same_click(void)
{
	/* It takes 9 ms for the press to count. */
	for (int late = 50; late <= 290; late += 10) {
		rig r = clicked_rig(late);

		CHECK(!r.out.left);
		tap(&r, &r.in.switch1);
		run(&r, 1000);
		CHECK(r.left_clicks == 0 && r.x == 0);

		/* The next one is ordinary. */
		tap(&r, &r.in.switch1);
		CHECK(r.left_clicks == 1);
	}

	/* Only the first press belongs to it, however quick the next one is. */
	rig r = clicked_rig(60);

	tap(&r, &r.in.switch1);
	tap(&r, &r.in.switch1);
	CHECK(r.left_clicks == 1);
	r = clicked_rig(60);
	tap(&r, &r.in.switch2);
	run(&r, 60);
	tap(&r, &r.in.switch1);
	CHECK(r.left_clicks == 1 && r.right_clicks == 1);

	/* A press that comes later is a second click. So is moving first. */
	r = clicked_rig(300);

	tap(&r, &r.in.switch1);
	CHECK(r.left_clicks == 1);

	r = clicked_rig(60);
	hop(&r);
	tap(&r, &r.in.switch1);
	CHECK(r.left_clicks == 1);

	/* A right-click is never part of it. */
	r = clicked_rig(60);
	tap(&r, &r.in.switch2);
	CHECK(r.right_clicks == 1);

	/* Nor is a press after an ordinary click or right-click. */
	r = new_rig();
	tap(&r, &r.in.switch1);
	tap(&r, &r.in.switch1);
	CHECK(r.left_clicks == 2);
	tap(&r, &r.in.switch2);
	run(&r, 60);
	tap(&r, &r.in.switch1);
	CHECK(r.left_clicks == 3 && r.right_clicks == 1);
}

/* ---- 7. Right-click ---- */

static void rule7_right_click_on_release(void)
{
	rig r = new_rig();
	bool *contacts[] = {&r.in.mouse_right, &r.in.switch2};

	for (int i = 0; i < 2; i++) {
		forget(&r);
		close_switch(&r, contacts[i]);
		run(&r, 3000);
		CHECK(r.right_clicks == 0);
		open_switch(&r, contacts[i]);
		CHECK(r.out.right && !r.out.left);
		run(&r, 1000);
		CHECK(r.right_clicks == 1 && r.left_clicks == 0);
		CHECK(r.scroll == 0 && r.x == 0);
	}
}

static void rule7_a_slip_does_not_lose_it(void)
{
	/* Any slip either scrolls or right-clicks, and never does nothing. */
	for (int slip = -80; slip <= 80; slip++) {
		rig r = new_rig();
		int past = abs(slip) - (STILL + 1);

		close_switch(&r, &r.in.switch2);
		slide(&r, 0, slip, 80);
		open_switch(&r, &r.in.switch2);
		run(&r, 1000);
		CHECK((r.right_clicks == 1) == (r.scroll == 0));
		CHECK(abs(r.scroll) == (past >= SCROLL_STEP));
		CHECK(r.y == 0);
	}
}

/* ---- 8. Scroll ---- */

static void rule8_steps(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch2);
	slide(&r, 0, STILL + 1, 1); /* starts scrolling here */
	slide_mouse(&r, 0, SCROLL_STEP * MOUSE_PER_POINTER - 1, 100);
	CHECK(r.scroll == 0);
	slide_mouse(&r, 0, 1, 1);
	CHECK(r.scroll == -1); /* towards you is down */
	slide(&r, 0, 9 * SCROLL_STEP, 100);
	CHECK(r.scroll == -10);
	slide(&r, 0, -20 * SCROLL_STEP, 100);
	CHECK(r.scroll == 10);

	/* The pointer has not moved, and no right-click follows. */
	open_switch(&r, &r.in.switch2);
	run(&r, 1000);
	CHECK(r.x == 0 && r.y == 0);
	CHECK(r.left_clicks == 0 && r.right_clicks == 0);
}

static void rule8_sideways_does_nothing(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch2);
	slide(&r, 5000, 0, 500);
	CHECK(r.scroll == 0 && r.x == 0);
	open_switch(&r, &r.in.switch2);
	run(&r, 1000);
	CHECK(r.scroll == 0 && r.x == 0 && r.right_clicks == 1);
}

static void rule8_each_scroll_starts_from_zero(void)
{
	rig r = new_rig();

	for (int i = 0; i < 4; i++) {
		close_switch(&r, &r.in.switch2);
		slide(&r, 0, STILL + 1 + 30, 51);
		open_switch(&r, &r.in.switch2);
		run(&r, 400);
	}
	CHECK(r.scroll == 0);
}

static void rule8_shaking_does_not_scroll(void)
{
	for (int hz = 4; hz <= 10; hz += 2) {
		rig r = steady_rig();

		/* The shake helper is sideways, so turn the mouse. */
		r.in.switch2 = true;
		for (int t = 0, at = 0; t < 5000; t++) {
			int to = (int)lround(4 * 197 * sin(2 * PI * hz * t / 1000));

			r.in.dy = (int16_t)(to - at);
			at = to;
			step(&r);
		}
		open_switch(&r, &r.in.switch2);
		CHECK(r.scroll == 0 && r.right_clicks == 1);
	}
}

static void rule8_fast_scroll_loses_nothing(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch2);
	slide(&r, 100, 0, 10);
	r.in.dy = INT16_MIN; /* 204.8 steps, more than one report holds */
	step(&r);
	CHECK(r.out.scroll == INT8_MAX);
	step(&r);
	CHECK(r.scroll == 204);
}

static void rule8_freeze_after_scrolling(void)
{
	/* Coasting to a stop after release does not move the pointer. */
	rig r = steady_rig();

	close_switch(&r, &r.in.switch2);
	slide(&r, 0, 5000, 500);
	r.in.switch2 = false;
	run(&r, 152);
	forget(&r);
	slide(&r, 0, STILL, 50);
	run(&r, 1000);
	CHECK_NEAR(r.y, 0, 2);
	CHECK(r.scroll == 0);

	/* A knock as the contact opens does not scroll. */
	r = new_rig();
	close_switch(&r, &r.in.switch2);
	slide(&r, 0, 1000, 100);
	forget(&r);
	r.in.switch2 = false;
	slide(&r, 0, 500, 20);
	run(&r, 1000);
	CHECK(r.y == 0 && r.scroll == 0 && r.right_clicks == 0);

	/* The freeze ends once the pointer is more than S from the release. */
	r = new_rig();
	close_switch(&r, &r.in.switch2);
	slide(&r, 0, 1000, 100);
	open_switch(&r, &r.in.switch2);
	slide(&r, STILL, 0, 10);
	CHECK(r.x == 0);
	slide(&r, 1, 0, 1);
	slide(&r, 50, 0, 10);
	CHECK(r.x == 50);
}

static void rule8_wheel(void)
{
	rig r = new_rig();

	/* It passes straight through, even while the pointer is frozen. */
	r.in.wheel = 3;
	step(&r);
	CHECK(r.out.scroll == 3);
	close_switch(&r, &r.in.switch1);
	r.in.wheel = -2;
	step(&r);
	CHECK(r.out.scroll == -2 && r.out.left);
	open_switch(&r, &r.in.switch1);

	r.in.wheel = INT8_MIN;
	step(&r);
	CHECK(r.out.scroll == -INT8_MAX);
	step(&r);
	CHECK(r.out.scroll == -1);
	step(&r);
	CHECK(r.out.scroll == 0);
}

/* ---- 9. Overlap ---- */

static void rule9_left_first(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.mouse_left);
	close_switch(&r, &r.in.switch2);
	slide(&r, 0, 1000, 100);
	CHECK(r.out.left && r.scroll == 0 && r.y > 800);
	open_switch(&r, &r.in.mouse_left);
	CHECK(!r.out.left);

	/* The winner can be pressed again. The loser waits for both. */
	close_switch(&r, &r.in.switch1);
	CHECK(r.out.left);
	open_switch(&r, &r.in.switch2);
	close_switch(&r, &r.in.mouse_right);
	open_switch(&r, &r.in.switch1);
	open_switch(&r, &r.in.mouse_right);
	run(&r, 1000);
	CHECK(r.left_clicks == 2 && r.right_clicks == 0);

	tap(&r, &r.in.switch2);
	CHECK(r.right_clicks == 1);
}

static void rule9_right_first(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch2);
	close_switch(&r, &r.in.switch1);
	CHECK(!r.out.left);
	open_switch(&r, &r.in.switch2);
	CHECK(r.right_clicks == 1);
	run(&r, 1000);
	CHECK(!r.out.left);
	tap(&r, &r.in.mouse_right);
	CHECK(r.right_clicks == 2);
	open_switch(&r, &r.in.switch1);
	run(&r, 1000);
	CHECK(r.left_clicks == 0);
	close_switch(&r, &r.in.switch1);
	CHECK(r.out.left);
}

static void rule9_tie(void)
{
	rig r = new_rig();

	r.in.switch1 = r.in.switch2 = true;
	run(&r, 100);
	CHECK(r.out.left);
	r.in.switch1 = r.in.switch2 = false;
	run(&r, 1000);
	CHECK(r.left_clicks == 1 && r.right_clicks == 0);
}

static void rule9_extra_contacts_do_not_hold_up_the_pointer(void)
{
	rig r = new_rig();
	bool *contacts[] = {&r.in.switch2, &r.in.mouse_left};

	/* Neither the loser nor a second left contact changes anything. */
	close_switch(&r, &r.in.switch1);
	slide(&r, 500, 0, 50);
	for (int i = 0; i < 2; i++) {
		for (int t = 0; t < 60; t++) {
			*contacts[i] = t < 30;
			slide(&r, 7, 0, 1);
			CHECK(r.out.dx == 7);
		}
	}

	/* The same for a second right contact while scrolling. */
	r = new_rig();
	close_switch(&r, &r.in.switch2);
	slide(&r, 0, STILL + 1, 1);
	for (int t = 0; t < 60; t++) {
		r.in.mouse_right = t < 30;
		slide(&r, 0, SCROLL_STEP, 1);
		CHECK(r.out.scroll == -1);
	}
}

/* ---- 10. Reposition ---- */

static void rule10_the_hand_moves_and_the_pointer_does_not(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch3);
	slide(&r, 3000, -2000, 500);
	run(&r, 5000);
	slide(&r, 3000, -2000, 500);
	CHECK(r.x == 0 && r.y == 0 && r.scroll == 0);
	open_switch(&r, &r.in.switch3);
	run(&r, 1000);
	CHECK(r.x == 0 && r.y == 0);
	CHECK(r.left_clicks == 0 && r.right_clicks == 0);
	slide(&r, 100, 0, 100);
	CHECK(r.x == 100);
}

static void rule10_freezes_like_a_press(void)
{
	rig r = new_rig();

	/* A knock while it closes, and one after letting go. */
	r.in.switch3 = true;
	slide(&r, 80, 0, 8);
	run(&r, 100);
	slide(&r, 80, 0, 8);
	r.in.switch3 = false;
	slide(&r, 80, 0, 21);
	slide(&r, STILL, 0, 200);
	CHECK(r.x == 0);
	run(&r, 101);
	slide(&r, 5, 0, 1);
	CHECK(r.x == 5);

	/* A contact that opens again was not a press. */
	r = new_rig();
	r.in.switch3 = true;
	slide(&r, 80, 0, 8);
	CHECK(r.x == 0);
	r.in.switch3 = false;
	step(&r);
	CHECK(r.x == 80);

	/* The end of a quick return does not come out with Steady full. */
	r = steady_rig();
	close_switch(&r, &r.in.switch3);
	slide(&r, -2000, 0, 300);
	open_switch(&r, &r.in.switch3);
	run(&r, 1000);
	CHECK(r.x == 0);
}

static void rule10_works_in_a_drag(void)
{
	rig r = new_rig();

	drag(&r);
	close_switch(&r, &r.in.switch3);
	slide(&r, -1000, 0, 100);
	open_switch(&r, &r.in.switch3);
	run(&r, 400);
	CHECK(r.out.left && r.x == 0 && r.left_clicks == 0);
	slide(&r, 100, 0, 100);
	CHECK(r.x == 100);

	/* The same with a locked drag, which it does not let go. */
	r = locked_rig();
	close_switch(&r, &r.in.switch3);
	slide(&r, -1000, 0, 100);
	open_switch(&r, &r.in.switch3);
	run(&r, 400);
	CHECK(r.out.left && r.out.light && r.x == 0);
	slide(&r, 100, 0, 100);
	CHECK(r.x == 100);
}

static void rule10_works_in_a_scroll(void)
{
	for (int full = 0; full < 2; full++) {
		rig r = full ? steady_rig() : new_rig();

		/* Three short strokes add up to a long scroll. */
		close_switch(&r, &r.in.switch2);
		for (int i = 0; i < 3; i++) {
			slide(&r, 0, 420, 300);
			run(&r, 700);
			close_switch(&r, &r.in.switch3);
			slide(&r, 0, -420, 300);
			open_switch(&r, &r.in.switch3);
			run(&r, 700);
		}
		open_switch(&r, &r.in.switch2);
		run(&r, 1000);
		CHECK_NEAR(r.scroll, -30, 1 + full);
		CHECK(r.y == 0 && r.right_clicks == 0);
	}
}

static void rule10_buttons_carry_on(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch3);
	tap(&r, &r.in.switch1);
	CHECK(r.left_clicks == 1);
	tap(&r, &r.in.switch2);
	CHECK(r.right_clicks == 1);

	/* A click does not thaw the pointer while it is held. */
	run(&r, 1000);
	slide(&r, 1000, 0, 100);
	CHECK(r.x == 0);

	/* It is not part of rule 9. */
	open_switch(&r, &r.in.switch3);
	run(&r, 1000);
	close_switch(&r, &r.in.switch1);
	close_switch(&r, &r.in.switch3);
	CHECK(r.out.left);
	open_switch(&r, &r.in.switch1);
	close_switch(&r, &r.in.switch2);
	open_switch(&r, &r.in.switch2);
	CHECK(r.right_clicks == 2);
}

static void rule10_holding_still(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	hop(&r);
	run(&r, 100);
	close_switch(&r, &r.in.switch3);
	slide(&r, 1000, 0, 100);
	run(&r, 3000);
	open_switch(&r, &r.in.switch3);
	run(&r, 3000);
	CHECK(r.left_clicks == 0);
	hop(&r);
	run(&r, 1000);
	CHECK(r.left_clicks == 1);
}

/* ---- Clicks made by the device ---- */

static void own_click_lasts_50_ms(void)
{
	rig r = clicked_rig(0);

	slide(&r, 490, 0, 49);
	CHECK(r.out.left && r.x == 0);
	slide(&r, 10, 0, 1);
	CHECK(!r.out.left && r.x == 0);
	slide(&r, 10, 0, 1);
	CHECK(r.x == 10);

	r = new_rig();
	close_switch(&r, &r.in.switch2);
	r.in.switch2 = false;
	run(&r, 21);
	CHECK(r.out.right);
	slide(&r, 490, 0, 49);
	CHECK(r.out.right && r.x == 0);
	slide(&r, 10, 0, 1);
	CHECK(!r.out.right && r.x == 0);
}

static void own_click_freezes_like_a_release(void)
{
	rig r = clicked_rig(200);

	slide(&r, STILL, 0, 50);
	CHECK(r.x == 0);
	run(&r, 100);
	slide(&r, 5, 0, 1);
	CHECK(r.x == 5);
}

static void own_click_starts_with_the_pointer_still(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	hop(&r);
	run(&r, 499);
	slide(&r, 10, 0, 1);
	CHECK(r.out.left && r.out.dx == 0);
}

static void own_click_ends_at_a_new_press(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch2);
	r.in.switch2 = false;
	run(&r, 21);
	CHECK(r.out.right);
	r.in.switch1 = true;
	run(&r, 9);
	CHECK(!r.out.right && r.out.left);

	/* A left press takes over a hold-still click, so it stays one click. */
	r = clicked_rig(0);
	r.in.switch1 = true;
	run(&r, 500);
	CHECK(r.out.left && r.left_clicks == 0);
	slide(&r, 100, 0, 100);
	CHECK(r.x == 100 - (STILL + 1));
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left);
}

/* ---- When things go wrong ---- */

static void closed_at_power_up(void)
{
	for (int i = 0; i < PF_CONTACTS; i++) {
		rig r = cold_rig();
		bool *contacts[] = {&r.in.mouse_left, &r.in.mouse_right,
				    &r.in.switch1, &r.in.switch2, &r.in.switch3};
		bool *other = i == PF_SWITCH1 ? &r.in.mouse_left : &r.in.switch1;

		r.in.hold_still = PF_DIAL_MAX;
		*contacts[i] = true;
		run(&r, 5000);
		slide(&r, 0, 1000, 100);
		CHECK(r.y == 1000);
		CHECK(r.left_clicks == 0 && r.right_clicks == 0);

		/* The others work, and so does holding still. */
		run(&r, 1000);
		CHECK(r.left_clicks == 1);
		close_switch(&r, other);
		CHECK(r.out.left);
		open_switch(&r, other);
		run(&r, 1000);

		/* Once it has opened, it is an ordinary switch. */
		forget(&r);
		open_switch(&r, contacts[i]);
		CHECK(r.left_clicks == 0 && r.right_clicks == 0);
		close_switch(&r, contacts[i]);
		slide(&r, 15, 0, 15);
		CHECK(r.x == 0);
		open_switch(&r, contacts[i]);
		CHECK(r.left_clicks + r.right_clicks == (i != PF_SWITCH3));
	}
}

static void closed_at_power_up_while_asleep(void)
{
	for (int i = 0; i < PF_CONTACTS; i++) {
		rig r = cold_rig();
		bool *contacts[] = {&r.in.mouse_left, &r.in.mouse_right,
				    &r.in.switch1, &r.in.switch2, &r.in.switch3};

		r.in.computer_ok = false;
		*contacts[i] = true;
		run(&r, 1000);
		CHECK(r.wakes == 0);

		/* Once it opens, a fresh press wakes the computer. */
		open_switch(&r, contacts[i]);
		CHECK(r.wakes == 0);
		close_switch(&r, contacts[i]);
		CHECK(r.wakes == 1);
	}
}

static void flicker_at_power_up(void)
{
	/* Open for less than 20 ms does not count as open. */
	rig r = cold_rig();

	r.in.switch1 = true;
	step(&r);
	r.in.switch1 = false;
	run(&r, 1 + 19);
	r.in.switch1 = true;
	run(&r, 1000);
	CHECK(r.left_clicks == 0);
	r.in.switch1 = false;
	run(&r, 1 + 20);
	close_switch(&r, &r.in.switch1);
	CHECK(r.left_clicks == 1);
}

static void slide_switches_at_power_up(void)
{
	rig r = cold_rig();

	r.in.drag_lock = true;
	step(&r);
	hold_switch1(&r, 1000);
	CHECK(r.out.light);

	for (int on = 0; on < 2; on++) {
		r = cold_rig();
		r.in.mouse_buttons = on;
		step(&r);
		r.in.mouse_left = true;
		run(&r, 9);
		CHECK(r.out.left == (on == 1));
	}
}

static void computer_loss_releases_everything(void)
{
	rig r = locked_rig();

	r.in.computer_ok = false;
	slide(&r, 500, 0, 1);
	CHECK(!r.out.left && !r.out.light && r.out.dx == 0);
	r.in.wheel = 5;
	slide(&r, 500, 0, 100);
	r.in.computer_ok = true;
	run(&r, 1000);
	CHECK(!r.out.left && !r.out.light && r.x == 0 && r.scroll == 0);
	slide(&r, 500, 0, 100);
	CHECK(r.x == 500);
}

static void computer_loss_with_something_held(void)
{
	for (int i = 0; i < PF_SWITCH3; i++) {
		rig r = new_rig();
		bool *contacts[] = {&r.in.mouse_left, &r.in.mouse_right,
				    &r.in.switch1, &r.in.switch2};

		/* Held through the loss, or closed during it: not a press. */
		for (int during = 0; during < 2; during++) {
			if (!during) {
				close_switch(&r, contacts[i]);
			}
			r.in.computer_ok = false;
			run(&r, 100);
			*contacts[i] = true;
			run(&r, 2);
			r.in.computer_ok = true;
			forget(&r);
			run(&r, 2000);
			open_switch(&r, contacts[i]);
			CHECK(r.left_clicks == 0 && r.right_clicks == 0);
			tap(&r, contacts[i]);
			CHECK(r.left_clicks + r.right_clicks == 1);
			run(&r, 1000);
		}
	}
}

static void computer_loss_drops_steadied_movement_and_waits(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	r.in.steady = PF_DIAL_MAX;
	slide(&r, 3000, 0, 100);
	r.in.computer_ok = false;
	step(&r);
	r.in.computer_ok = true;
	forget(&r);
	run(&r, 3000);
	CHECK(r.x == 0 && r.left_clicks == 0);
}

static void waking_the_computer(void)
{
	for (int i = 0; i < PF_CONTACTS; i++) {
		rig r = new_rig();
		bool *contacts[] = {&r.in.mouse_left, &r.in.mouse_right,
				    &r.in.switch1, &r.in.switch2, &r.in.switch3};

		/* Something held as it falls asleep, or a movement, does not. */
		close_switch(&r, contacts[i]);
		CHECK(r.wakes == 0);
		r.in.computer_ok = false;
		run(&r, 1000);
		slide(&r, 1000, 0, 100);
		open_switch(&r, contacts[i]);
		CHECK(r.wakes == 0);

		/* A press does, once, and does nothing else. */
		*contacts[i] = true;
		run(&r, 1 + 7);
		CHECK(r.wakes == 0);
		run(&r, 1);
		CHECK(r.out.wake);
		run(&r, 1000);
		CHECK(r.wakes == 1);
		r.in.computer_ok = true;
		forget(&r);
		run(&r, 1000);
		open_switch(&r, contacts[i]);
		run(&r, 1000);
		CHECK(r.left_clicks == 0 && r.right_clicks == 0 && r.wakes == 0);
	}

	/* A hand resting on buttons that are turned off does not. */
	rig r = new_rig();

	r.in.mouse_buttons = false;
	run(&r, 100);
	r.in.computer_ok = false;
	run(&r, 100);
	tap(&r, &r.in.mouse_left);
	tap(&r, &r.in.mouse_right);
	CHECK(r.wakes == 0);
	tap(&r, &r.in.switch1);
	CHECK(r.wakes == 1);
}

static void no_mouse_keeps_switches_working(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	slide(&r, 1000, 0, 100);
	forget(&r);
	r.in.mouse_ok = false;
	r.in.wheel = 5;
	slide(&r, 1000, 1000, 100);
	CHECK(r.x == 0 && r.y == 0 && r.scroll == 0);
	run(&r, 3000);
	CHECK(r.left_clicks == 0);
	close_switch(&r, &r.in.switch1);
	CHECK(r.out.left);
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left);
	tap(&r, &r.in.switch2);
	CHECK(r.right_clicks == 1);

	/* Plugging one in is not a reason to click. Moving it is. */
	r.in.mouse_ok = true;
	run(&r, 3000);
	CHECK(r.left_clicks == 1);
	slide(&r, 1000, 0, 100);
	run(&r, 1000);
	CHECK(r.x == 1000 && r.left_clicks == 2);
}

static void no_mouse_lets_go_of_its_buttons(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.mouse_left);
	r.in.mouse_ok = false;
	step(&r);
	CHECK(!r.out.left);
	run(&r, 100);

	/* A button held while it is plugged in must open first. */
	r.in.mouse_ok = true;
	run(&r, 1000);
	CHECK(!r.out.left);
	open_switch(&r, &r.in.mouse_left);
	close_switch(&r, &r.in.mouse_left);
	CHECK(r.out.left && r.left_clicks == 2);

	/* Switch 1 holds on by itself. */
	close_switch(&r, &r.in.switch1);
	r.in.mouse_ok = false;
	run(&r, 1000);
	CHECK(r.out.left);
}

static void a_dead_wireless_mouse(void)
{
	/* Its receiver stays plugged in and never says that the button opened. */
	for (int lock = 0; lock <= 1; lock++) {
		rig r = new_rig();

		r.in.drag_lock = lock;
		run(&r, 100);
		close_switch(&r, &r.in.mouse_left);
		run(&r, 5000);
		tap(&r, &r.in.switch1);
		tap(&r, &r.in.switch2);
		CHECK(r.out.left && r.left_clicks == 1 && r.right_clicks == 0);

		/* This lets go, or leaves a locked drag for the next press to end. */
		r.in.mouse_buttons = false;
		run(&r, 21);
		CHECK(r.out.left == lock && r.out.light == lock);
		if (lock) {
			tap(&r, &r.in.switch1);
			CHECK(!r.out.left && !r.out.light && r.left_clicks == 1);
		}

		/* The switches work again, with the mouse still stuck. */
		close_switch(&r, &r.in.switch1);
		CHECK(r.out.left && r.left_clicks == 2);
		open_switch(&r, &r.in.switch1);
		CHECK(!r.out.left);
		tap(&r, &r.in.switch2);
		run(&r, 100);
		CHECK(r.right_clicks == 1);
	}
}

static void no_mouse_blinks(void)
{
	rig r = locked_rig();

	r.in.mouse_ok = false;
	for (int second = 0; second < 5; second++) {
		for (int ms = 0; ms < 1000; ms++) {
			step(&r);
			CHECK(r.out.light == (ms < 500));
		}
	}

	/* The drag is still locked. */
	r.in.mouse_ok = true;
	run(&r, 2000);
	CHECK(r.out.left && r.out.light);

	/* Losing it again starts a new blink. */
	r = new_rig();
	r.in.mouse_ok = false;
	run(&r, 700);
	CHECK(!r.out.light);
	r.in.mouse_ok = true;
	step(&r);
	CHECK(!r.out.light);
	r.in.mouse_ok = false;
	step(&r);
	CHECK(r.out.light);

	/* It stays dark while the computer is away. */
	r.in.computer_ok = false;
	for (int ms = 0; ms < 2000; ms++) {
		step(&r);
		CHECK(!r.out.light);
	}
}

/* ---- How often it is called ---- */

typedef struct {
	int at;
	char what;
} event;

typedef struct {
	event events[64];
	int count;
	int x, y, scroll;
} log_book;

/* Where the mouse is after `t` ms, in mouse counts along both axes. */
static int mouse_at(int t)
{
	/* Slides one pointer count a ms from the first time to the second. */
	static const int slides[][3] = {
		{503, 807, 1},	   {2411, 2749, -1},  {6013, 6411, 1},
		{9107, 9309, -1},  {11203, 11502, 1}, {15111, 15333, 1},
	};
	int at = 0;

	for (size_t i = 0; i < sizeof(slides) / sizeof(slides[0]); i++) {
		int from = slides[i][0], to = slides[i][1];
		int until = t < from ? from : t > to ? to : t;

		at += slides[i][2] * MOUSE_PER_POINTER * (until - from);
	}
	return at;
}

static bool between(int t, int from, int to)
{
	return t >= from && t < to;
}

static log_book play(uint16_t dt, uint16_t steady)
{
	rig r = new_rig();
	log_book book = {0};

	r.dt = dt;
	r.in.steady = steady;
	r.in.hold_still = 50000;
	for (int t = dt; t < 18000; t += dt) {
		pf_output was = r.out;

		r.in.dx = r.in.dy = (int16_t)(mouse_at(t) - mouse_at(t - dt));
		r.in.switch1 = between(t, 3203, 3291) || between(t, 5507, 7009) ||
			       between(t, 8001, 8077);
		r.in.switch2 = between(t, 4001, 4113) || between(t, 9001, 9804) ||
			       between(t, 14007, 14051);
		r.in.switch3 = between(t, 15053, 15403);
		r.in.drag_lock = between(t, 5101, 10003);
		step(&r);

		if (r.out.left != was.left) {
			book.events[book.count++] = (event){t, r.out.left ? 'L' : 'l'};
		}
		if (r.out.right != was.right) {
			book.events[book.count++] = (event){t, r.out.right ? 'R' : 'r'};
		}
		if (r.out.light != was.light) {
			book.events[book.count++] = (event){t, r.out.light ? 'O' : 'o'};
		}
	}
	book.x = r.x;
	book.y = r.y;
	book.scroll = r.scroll;
	return book;
}

static void call_rate_does_not_change_results(void)
{
	const uint16_t dials[] = {0, 30000, PF_DIAL_MAX};
	const char *wanted = "LlLlRrLOloLlRr";

	for (int d = 0; d < 3; d++) {
		log_book best = play(1, dials[d]);

		/* Worked out by hand from the times in play(): capitals are on,
		 * small letters off, for Left, Right and the light (O). */
		CHECK(best.count == (int)strlen(wanted));
		for (int i = 0; i < best.count && i < (int)strlen(wanted); i++) {
			CHECK(best.events[i].what == wanted[i]);
		}
		CHECK(best.scroll >= 2);
		for (uint16_t dt = 2; dt <= 10; dt++) {
			log_book got = play(dt, dials[d]);
			/* One interval to notice the switch, one to time it,
			 * and one to time the rule it starts. */
			int late = 3 * dt;

			CHECK(got.count == best.count);
			for (int i = 0; i < got.count && i < best.count; i++) {
				CHECK(got.events[i].what == best.events[i].what);
				CHECK(got.events[i].at >= best.events[i].at);
				CHECK(got.events[i].at <= best.events[i].at + late);
			}
			/* Two slides meet a freeze, at one count a ms. */
			CHECK_NEAR(got.x, best.x, 2 * late);
			CHECK_NEAR(got.scroll, best.scroll, 1);
			CHECK(got.x == got.y);
		}
	}
}

static void timers_do_not_wrap(void)
{
	rig r = new_rig();

	r.in.drag_lock = true;
	run(&r, 100);
	hold_switch1(&r, 1000);
	r.dt = UINT16_MAX;
	for (int i = 0; i < 70000; i++) { /* 53 days */
		step(&r);
		CHECK(r.out.left && r.out.light);
	}
}

static void no_time_passing_is_harmless(void)
{
	rig r = steady_rig();

	slide(&r, 1000, 0, 100);
	r.dt = 0;
	for (int i = 0; i < 100; i++) {
		r.in.dx = 10 * MOUSE_PER_POINTER;
		step(&r);
	}
	r.dt = 1;
	run(&r, 2000);
	CHECK_NEAR(r.x, 2000, 1);
}

/* ---- Anything can happen ---- */

static uint32_t random_state;

static uint32_t rnd(uint32_t below)
{
	random_state ^= random_state << 13;
	random_state ^= random_state >> 17;
	random_state ^= random_state << 5;
	return random_state % below;
}

static uint16_t random_dial(void)
{
	const uint16_t ends[] = {0, DIAL_LAST_OFF, DIAL_FIRST_ON, PF_DIAL_MAX};

	return rnd(2) ? ends[rnd(4)] : (uint16_t)rnd(PF_DIAL_MAX + 1u);
}

static void change_something(rig *r, int *vx, int *vy, bool plain)
{
	switch (rnd(plain ? 9 : 16)) {
	case 0:
		r->in.mouse_left = !r->in.mouse_left;
		break;
	case 1:
		r->in.mouse_right = !r->in.mouse_right;
		break;
	case 2:
		r->in.switch1 = !r->in.switch1;
		break;
	case 3:
		r->in.switch2 = !r->in.switch2;
		break;
	case 4:
	case 5:
		*vx = (int)rnd(61) - 30;
		*vy = (int)rnd(61) - 30;
		break;
	case 6:
		*vx = *vy = 0;
		break;
	case 7:
	case 8:
		r->in.mouse_left = r->in.mouse_right = false;
		r->in.switch1 = r->in.switch2 = false;
		break;
	case 9:
		r->in.drag_lock = !r->in.drag_lock;
		break;
	case 10:
		r->in.steady = random_dial();
		r->in.speed = random_dial();
		break;
	case 11:
		r->in.hold_still = random_dial();
		break;
	case 12:
		r->in.mouse_ok = rnd(3) != 0;
		break;
	case 13:
		r->in.computer_ok = rnd(3) != 0;
		break;
	case 14:
		r->in.mouse_buttons = !r->in.mouse_buttons;
		break;
	case 15:
		r->in.switch3 = !r->in.switch3;
		break;
	}
}

static void random_run(uint32_t seed)
{
	rig r = new_rig();
	int vx = 0, vy = 0, next = 0;
	int all_open_ms = 0, down_ms = 0, since_right = 1000;
	int mouse_off_ms = 0, switch3_ms = 0;
	bool switch3_works = true;
	/* Plain runs keep Steady, hold still and switch 3 off, so the test can
	 * work out for itself how far the pointer is from the last press. */
	bool plain = seed % 2;
	bool in_press = false;
	double px = 0, py = 0;

	random_state = seed * 2654435761u + 1;
	for (int t = 0; t < 60000; t += r.dt) {
		bool was_left = r.out.left, was_frozen = r.core.frozen;
		bool mouse_off, open;

		if (t >= next) {
			change_something(&r, &vx, &vy, plain);
			next = t + (int)(rnd(3) ? rnd(30) : rnd(1500));
		}
		r.dt = (uint16_t)(1 + rnd(10));
		r.in.dx = (int16_t)(vx * r.dt);
		r.in.dy = (int16_t)(vy * r.dt);
		px += r.in.dx / (double)MOUSE_PER_POINTER;
		py += r.in.dy / (double)MOUSE_PER_POINTER;
		step(&r);

		mouse_off = !r.in.mouse_buttons || !r.in.mouse_ok;
		mouse_off_ms = mouse_off ? mouse_off_ms + r.dt : 0;
		open = !r.in.switch1 && !r.in.switch2 &&
		       ((!r.in.mouse_left && !r.in.mouse_right) ||
			mouse_off_ms > 40);
		all_open_ms = open ? all_open_ms + r.dt : 0;
		since_right = r.in.mouse_right || r.in.switch2
				      ? 0
				      : since_right + r.dt;
		down_ms = r.out.left || r.out.right ? down_ms + r.dt : 0;

		CHECK(!(r.out.left && r.out.right));
		if (!r.in.computer_ok) {
			CHECK(!r.out.left && !r.out.right && !r.out.light);
			CHECK(!r.out.dx && !r.out.dy && !r.out.scroll);
		} else {
			CHECK(!r.out.wake);
		}
		if (was_frozen || r.core.frozen) {
			CHECK(!r.out.dx && !r.out.dy);
		}
		if (r.out.scroll) {
			CHECK(!r.out.dx && !r.out.dy && since_right <= 200);
		}

		/* Switch 3 stops everything that moves, whatever else happens. */
		if (!r.in.computer_ok) {
			switch3_works = false;
		} else if (!r.in.switch3) {
			switch3_works = switch3_works || switch3_ms < -200;
		}
		switch3_ms = r.in.switch3 ? (switch3_ms > 0 ? switch3_ms : 0) + r.dt
					  : (switch3_ms < 0 ? switch3_ms : 0) - r.dt;
		if (switch3_works && switch3_ms > 30) {
			CHECK(!r.out.dx && !r.out.dy && !r.out.scroll);
		}

		/* With everything open and no lock, only the device's own
		 * clicks hold a button, and only for 50 ms. */
		if (all_open_ms > 200 && !r.core.locked) {
			CHECK(down_ms <= 60 + 160);
			if (plain) {
				CHECK(!r.out.left && !r.out.right);
			}
		}

		if (plain) {
			if (r.out.left && !was_left) {
				in_press = true;
				px = py = 0;
			}
			if (!r.out.left || hypot(px, py) > STILL) {
				in_press = false;
			}
			if (in_press) {
				CHECK(!r.out.dx && !r.out.dy);
			}
		}
		if (failures > 20) {
			return;
		}
	}

	/* However it ends, letting go and pressing once frees every button. */
	r.in.mouse_left = r.in.mouse_right = false;
	r.in.switch1 = r.in.switch2 = r.in.switch3 = false;
	r.in.computer_ok = r.in.mouse_ok = true;
	r.in.hold_still = r.in.steady = r.in.speed = 0;
	r.dt = 1;
	run(&r, 500);
	tap(&r, &r.in.switch1);
	run(&r, 500);
	CHECK(!r.out.left && !r.out.right && !r.core.locked);
	forget(&r);
	slide(&r, 100, 0, 100);
	CHECK(r.x == 100 || r.x == 99);
}

static void random_input(void)
{
	for (uint32_t seed = 1; seed <= 400 && !failures; seed++) {
		random_run(seed);
		if (failures) {
			printf("     seed %u\n", seed);
		}
	}
}

/* ---- */

#define TEST(function, name) {function, name}

static const struct {
	void (*function)(void);
	const char *name;
} tests[] = {
	TEST(rule1_gain, "1 Move: gain at both ends and between"),
	TEST(rule1_slow_movement_is_kept, "1 Move: slow movement is kept"),
	TEST(rule1_no_acceleration, "1 Move: no acceleration"),
	TEST(rule1_extreme_counts, "1 Move: extreme counts"),
	TEST(rule2_off_changes_nothing, "2 Steady: off changes nothing"),
	TEST(rule2_full, "2 Steady: shake, slow movement and lag at full"),
	TEST(rule2_in_between, "2 Steady: lag rises evenly"),
	TEST(rule2_ends_in_the_same_place, "2 Steady: ends in the same place"),
	TEST(rule3_either_contact_is_left, "3 Click: mouse button and switch 1"),
	TEST(rule3_both_together_are_one_click, "3 Click: both make one click"),
	TEST(rule3_timing, "3 Click: 8 ms, and 20 to 150 ms"),
	TEST(rule3_bounce, "3 Click: bounce"),
	TEST(rule3_shaky_press, "3 Click: a shaky press is one click"),
	TEST(rule3_one_reading_is_never_a_press, "3 Click: one reading is not a press"),
	TEST(rule3_mouse_buttons_off, "3 Click: Mouse buttons off"),
	TEST(rule3_turning_mouse_buttons_on, "3 Click: turning Mouse buttons on"),
	TEST(rule3_turning_mouse_buttons_off, "3 Click: turning Mouse buttons off"),
	TEST(rule4_still_distance, "4 Freeze: just inside and just outside S"),
	TEST(rule4_still_distance_follows_the_pointer, "4 Freeze: S is pointer distance"),
	TEST(rule4_still_distance_with_steady_on, "4 Freeze: S with Steady full"),
	TEST(rule4_frozen_movement_is_thrown_away, "4 Freeze: movement is thrown away"),
	TEST(rule4_thaws_after_release, "4 Freeze: ends 300 ms after release"),
	TEST(rule4_never_thaws_while_held, "4 Freeze: lasts while held"),
	TEST(rule4_each_press_starts_again, "4 Freeze: each press and release starts again"),
	TEST(rule4_knock_while_the_contact_closes, "4 Freeze: knock while closing"),
	TEST(rule4_letting_go_of_a_drag, "4 Freeze: knock while letting go of a drag"),
	TEST(rule4_a_flicker_in_a_drag_loses_nothing, "4 Freeze: flicker in a drag"),
	TEST(rule4_the_drop_does_not_glide, "4 Freeze: no glide after a drop"),
	TEST(rule4_click_straight_after_a_flick, "4 Freeze: click straight after a flick"),
	TEST(rule4_shaking_while_clicking, "4 Freeze: clicking with a shaking hand"),
	TEST(rule5_hold_and_slide, "5 Drag: hold and slide"),
	TEST(rule5_lock_takes_one_second, "5 Drag: locks at 1 s"),
	TEST(rule5_no_lock_without_the_slide_switch, "5 Drag: needs Drag lock on"),
	TEST(rule5_left_or_right_lets_go, "5 Drag: left or right only lets go"),
	TEST(rule5_mouse_buttons_off_keeps_the_lock, "5 Drag: Mouse buttons off keeps the lock"),
	TEST(rule5_turning_it_off_lets_go, "5 Drag: turning Drag lock off"),
	TEST(rule6_wait, "6 Hold still: 2.0 s to 0.5 s"),
	TEST(rule6_never_by_itself, "6 Hold still: start-up, off and turning the dial"),
	TEST(rule6_needs_new_movement_each_time, "6 Hold still: needs new movement"),
	TEST(rule6_slow_movement, "6 Hold still: drift, and slow slides"),
	TEST(rule6_leaving_the_spot_starts_again, "6 Hold still: leaving the spot"),
	TEST(rule6_shaking, "6 Hold still: with a shaking hand"),
	TEST(rule6_not_around_presses, "6 Hold still: presses and scrolling"),
	TEST(rule6_not_during_a_locked_drag, "6 Hold still: locked drag"),
	TEST(rule6_not_just_before_a_press, "6 Hold still: contact closing"),
	TEST(rule6_a_late_press_is_the_same_click, "6 Hold still: a late press"),
	TEST(rule7_right_click_on_release, "7 Right-click: on release"),
	TEST(rule7_a_slip_does_not_lose_it, "7 Right-click: a slip does not lose it"),
	TEST(rule8_steps, "8 Scroll: 40-count steps, both ways"),
	TEST(rule8_sideways_does_nothing, "8 Scroll: sideways"),
	TEST(rule8_each_scroll_starts_from_zero, "8 Scroll: starts from zero"),
	TEST(rule8_shaking_does_not_scroll, "8 Scroll: a shake does not scroll"),
	TEST(rule8_fast_scroll_loses_nothing, "8 Scroll: very fast"),
	TEST(rule8_freeze_after_scrolling, "8 Scroll: freeze after release"),
	TEST(rule8_wheel, "8 Scroll: the mouse's own wheel"),
	TEST(rule9_left_first, "9 Overlap: left first"),
	TEST(rule9_right_first, "9 Overlap: right first"),
	TEST(rule9_tie, "9 Overlap: tie"),
	TEST(rule9_extra_contacts_do_not_hold_up_the_pointer, "9 Overlap: extra contacts"),
	TEST(rule10_the_hand_moves_and_the_pointer_does_not, "10 Reposition: pointer stays"),
	TEST(rule10_freezes_like_a_press, "10 Reposition: knocks and glides"),
	TEST(rule10_works_in_a_drag, "10 Reposition: during a drag"),
	TEST(rule10_works_in_a_scroll, "10 Reposition: during a scroll"),
	TEST(rule10_buttons_carry_on, "10 Reposition: buttons carry on"),
	TEST(rule10_holding_still, "10 Reposition: hold still"),
	TEST(own_click_lasts_50_ms, "Own clicks: 50 ms with the pointer still"),
	TEST(own_click_freezes_like_a_release, "Own clicks: freeze like a release"),
	TEST(own_click_starts_with_the_pointer_still, "Own clicks: start still"),
	TEST(own_click_ends_at_a_new_press, "Own clicks: end at a new press"),
	TEST(closed_at_power_up, "Failure: switch closed at power-up"),
	TEST(closed_at_power_up_while_asleep,
	     "Failure: switch closed at power-up while computer asleep"),
	TEST(flicker_at_power_up, "Failure: contact flickers at power-up"),
	TEST(slide_switches_at_power_up, "Failure: slide switches at power-up"),
	TEST(computer_loss_releases_everything, "Failure: computer loss lets go"),
	TEST(computer_loss_with_something_held, "Failure: computer loss while held"),
	TEST(computer_loss_drops_steadied_movement_and_waits,
	     "Failure: computer loss drops movement"),
	TEST(waking_the_computer, "Failure: a press wakes the computer"),
	TEST(no_mouse_keeps_switches_working, "Failure: no mouse, switches still work"),
	TEST(no_mouse_lets_go_of_its_buttons, "Failure: no mouse, its buttons let go"),
	TEST(a_dead_wireless_mouse, "Failure: a wireless mouse dies mid-press"),
	TEST(no_mouse_blinks, "Failure: no mouse, light blinks"),
	TEST(call_rate_does_not_change_results, "Software: 1 to 10 ms calls agree"),
	TEST(timers_do_not_wrap, "Software: timers do not wrap"),
	TEST(no_time_passing_is_harmless, "Software: a call with no time passing"),
	TEST(random_input, "Software: random input"),
};

int main(void)
{
	int count = (int)(sizeof(tests) / sizeof(tests[0]));

	for (int i = 0; i < count; i++) {
		test_name = tests[i].name;
		tests[i].function();
	}
	if (failures) {
		printf("%d checks failed\n", failures);
		return EXIT_FAILURE;
	}
	printf("%d tests passed\n", count);
	return EXIT_SUCCESS;
}
