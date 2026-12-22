/* SPDX-License-Identifier: MIT */
/* Tests for the numbered rules in SPEC.md. Run them with `make -C core`. */
#include "powerfinger.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979323846
#define COUNTS_PER_MM (3200.0 / 25.4)

/* Largest whole counts inside S, with Steady off (1 mm) and full (3 mm). */
#define INSIDE_1MM 125
#define INSIDE_3MM 377

/* Last dial position that is off, and first that is not. */
#define DIAL_LAST_OFF 3276
#define DIAL_FIRST_ON 3277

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
	/* Totals since the last forget(). */
	int x, y, scroll;
	int left_clicks, right_clicks, retries;
} rig;

static void step(rig *r)
{
	pf_output before = r->out;

	r->out = pf_step(&r->core, &r->in, r->dt);
	r->x += r->out.dx;
	r->y += r->out.dy;
	r->scroll += r->out.scroll;
	r->left_clicks += r->out.left && !before.left;
	r->right_clicks += r->out.right && !before.right;
	r->retries += r->out.retry_sensor;
	r->in.dx = 0;
	r->in.dy = 0;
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
	r->left_clicks = r->right_clicks = r->retries = 0;
}

/* Slides evenly, in sensor counts. */
static void slide(rig *r, int x, int y, int ms)
{
	int steps = ms / r->dt;

	for (int i = 0; i < steps; i++) {
		r->in.dx = (int16_t)(x * (i + 1) / steps - x * i / steps);
		r->in.dy = (int16_t)(y * (i + 1) / steps - y * i / steps);
		step(r);
	}
}

/* Top speed, everything else off, nothing pressed, already started. */
static rig new_rig(void)
{
	rig r = {.dt = 1};

	r.in.speed = PF_DIAL_MAX;
	r.in.puck_click = true;
	r.in.sensor_ok = true;
	r.in.usb_ok = true;
	pf_init(&r.core);
	step(&r);
	return r;
}

/* Long enough for any press or release to count, and too short to matter. */
#define SETTLE 21

static void close_switch(rig *r, bool *contact)
{
	*contact = true;
	run(r, SETTLE);
}

static void open_switch(rig *r, bool *contact)
{
	*contact = false;
	run(r, SETTLE);
}

/* ---- 1. Move ---- */

static void rule1_gain(void)
{
	rig r = new_rig();

	slide(&r, 1000, -1000, 100);
	CHECK(r.x == 1000 && r.y == -1000);

	forget(&r);
	r.in.speed = 0;
	slide(&r, 1000, -1000, 100);
	CHECK_NEAR(r.x, 100, 1);
	CHECK_NEAR(r.y, -100, 1);

	forget(&r);
	r.in.speed = PF_DIAL_MAX / 2;
	slide(&r, 10000, 0, 100);
	CHECK_NEAR(r.x, 3162, 2);
}

static void rule1_slow_movement_is_kept(void)
{
	rig r = new_rig();

	r.in.speed = 0;
	for (int i = 0; i < 20000; i++) {
		r.in.dx = 1;
		r.in.dy = -1;
		step(&r);
		run(&r, 9);
	}
	CHECK_NEAR(r.x, 2000, 1);
	CHECK_NEAR(r.y, -2000, 1);
}

static void rule1_no_acceleration(void)
{
	rig slow = new_rig(), fast = new_rig();

	slow.in.speed = fast.in.speed = 20000;
	slide(&slow, 5000, 0, 5000);
	slide(&fast, 5000, 0, 20);
	CHECK_NEAR(slow.x, fast.x, 1);
}

static void rule1_extreme_counts(void)
{
	rig r = new_rig();

	r.in.dx = INT16_MIN;
	r.in.dy = INT16_MAX;
	step(&r);
	CHECK(r.out.dx == -INT16_MAX && r.out.dy == INT16_MAX);
	step(&r);
	CHECK(r.out.dx == -1 && r.out.dy == 0);
}

/* ---- 2. Steady ---- */

/* Shakes the puck and returns how much of the shake reaches the pointer. */
static double shake_kept(uint16_t steady, double hz, uint16_t dt)
{
	const double size = 2000;
	rig r = new_rig();
	double biggest = 0;
	int sent = 0;

	r.in.steady = steady;
	r.dt = dt;
	for (int t = dt; t <= 10000; t += dt) {
		int at = (int)lround(size * sin(2 * PI * hz * t / 1000));

		r.in.dx = (int16_t)(at - sent);
		sent = at;
		step(&r);
		if (t > 5000) {
			biggest = fmax(biggest, abs(r.x));
		}
	}
	return biggest / size;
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
		r.in.dx = (int16_t)i;
		step(&r);
		CHECK(r.out.dx == i);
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
	uint16_t half = (DIAL_FIRST_ON + PF_DIAL_MAX) / 2;

	CHECK(lag_ms(DIAL_FIRST_ON) < 1);
	CHECK_NEAR(lag_ms(half), lag_ms(PF_DIAL_MAX) / 2, 1);
}

static void rule2_ends_in_the_same_place(void)
{
	rig r = new_rig();

	r.in.steady = PF_DIAL_MAX;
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

static void rule3_either_switch_is_left(void)
{
	rig r = new_rig();
	bool *contacts[] = {&r.in.puck, &r.in.switch1};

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

	close_switch(&r, &r.in.puck);
	close_switch(&r, &r.in.switch1);
	open_switch(&r, &r.in.puck);
	CHECK(r.out.left);
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left && r.left_clicks == 1);
}

static void rule3_timing(void)
{
	rig r = new_rig();

	/* The first call only notices the change. */
	r.in.switch1 = true;
	run(&r, 1 + 7);
	CHECK(!r.out.left);
	run(&r, 1);
	CHECK(r.out.left);

	r.in.switch1 = false;
	run(&r, 1 + 19);
	CHECK(r.out.left);
	run(&r, 1);
	CHECK(!r.out.left);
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

static void rule3_puck_click_off(void)
{
	rig r = new_rig();

	r.in.puck_click = false;
	run(&r, 100);

	/* A resting hand does not click, or hold up the pointer. */
	for (int i = 0; i < 200; i++) {
		r.in.puck = i % 50 < 45;
		slide(&r, 7, 0, 1);
		CHECK(r.out.dx == 7);
	}
	r.in.puck = true;
	run(&r, 1000);
	CHECK(r.left_clicks == 0);

	/* Everything else works with the hand still resting there. */
	close_switch(&r, &r.in.switch1);
	CHECK(r.out.left);
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left && r.left_clicks == 1);
	close_switch(&r, &r.in.switch2);
	open_switch(&r, &r.in.switch2);
	CHECK(r.right_clicks == 1);
	r.in.hold_still = PF_DIAL_MAX;
	run(&r, 100);
	slide(&r, 1000, 0, 100);
	run(&r, 1000);
	CHECK(r.left_clicks == 2);
}

static void rule3_turning_puck_click_on(void)
{
	/* The hand may have settled long before, or only just. */
	for (int rested = 0; rested <= 30; rested++) {
		rig r = new_rig();

		r.in.puck_click = false;
		run(&r, 100);
		r.in.puck = true;
		run(&r, rested);
		r.in.puck_click = true;
		run(&r, 3000);
		CHECK(r.left_clicks == 0);

		open_switch(&r, &r.in.puck);
		CHECK(r.left_clicks == 0);
		close_switch(&r, &r.in.puck);
		CHECK(r.out.left && r.left_clicks == 1);
	}
}

static void rule3_turning_puck_click_off(void)
{
	rig r = new_rig();

	/* It lets go of a puck that is held, but not of switch 1. */
	close_switch(&r, &r.in.puck);
	r.in.puck_click = false;
	run(&r, 1 + 19);
	CHECK(r.out.left);
	run(&r, 1);
	CHECK(!r.out.left);

	r = new_rig();
	close_switch(&r, &r.in.puck);
	close_switch(&r, &r.in.switch1);
	r.in.puck_click = false;
	run(&r, 1000);
	CHECK(r.out.left && r.left_clicks == 1);
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left);
}

/* ---- 4. Freeze ---- */

static void rule4_still_distance(void)
{
	bool full[] = {false, true};

	for (int i = 0; i < 2; i++) {
		int inside = full[i] ? INSIDE_3MM : INSIDE_1MM;
		rig r = new_rig();

		r.in.steady = full[i] ? PF_DIAL_MAX : 0;
		close_switch(&r, &r.in.switch1);
		slide(&r, inside, 0, 100);
		run(&r, 2000);
		slide(&r, -2 * inside, 0, 200);
		run(&r, 2000);
		slide(&r, inside, inside, 200);
		run(&r, 2000);
		CHECK(r.x == 0 && r.y == 0);

		/* One count beyond S lets go. The next movement counts. */
		slide(&r, 0, 1, 1);
		run(&r, 2000);
		forget(&r);
		slide(&r, 40, 0, 10);
		run(&r, 2000);
		CHECK_NEAR(r.x, 40, 1);
		CHECK(r.out.left);
	}
}

static void rule4_still_distance_grows_evenly(void)
{
	/* 2 mm half way, so 251 counts hold and 252 let go. */
	for (int counts = 251; counts <= 252; counts++) {
		rig r = new_rig();

		r.in.steady = (DIAL_FIRST_ON + PF_DIAL_MAX) / 2;
		close_switch(&r, &r.in.puck);
		slide(&r, counts, 0, 100);
		run(&r, 2000);
		forget(&r);
		slide(&r, -100, 0, 10);
		run(&r, 2000);
		CHECK_NEAR(r.x, counts == 251 ? 0 : -100, 1);
	}
}

static void rule4_frozen_movement_is_thrown_away(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.puck);
	slide(&r, 200, 0, 200);
	CHECK(r.x == 200 - (INSIDE_1MM + 1));
	open_switch(&r, &r.in.puck);
	run(&r, 1000);
	CHECK(r.x == 200 - (INSIDE_1MM + 1));
}

static void rule4_thaws_after_release(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.puck);
	r.in.puck = false;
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

static void rule4_each_press_starts_again(void)
{
	rig r = new_rig();

	for (int i = 0; i < 5; i++) {
		close_switch(&r, &r.in.switch1);
		slide(&r, 100, 0, 20);
		open_switch(&r, &r.in.switch1);
		run(&r, 200);
	}
	CHECK(r.left_clicks == 5 && r.x == 0);
}

static void rule4_knock_while_the_contact_closes(void)
{
	rig r = new_rig();

	r.in.switch1 = true;
	slide(&r, 80, 80, 8);
	CHECK(r.x == 0 && r.y == 0);
	run(&r, 500);
	CHECK(r.out.left && r.x == 0 && r.y == 0);

	/* A contact that opens again was not a press. Nothing is lost. */
	r = new_rig();
	r.in.switch1 = true;
	slide(&r, 80, 80, 8);
	CHECK(r.x == 0);
	r.in.switch1 = false;
	step(&r);
	CHECK(r.left_clicks == 0 && r.x == 80 && r.y == 80);
}

static void rule4_steadying_lets_nothing_through(void)
{
	rig r = new_rig();

	r.in.steady = PF_DIAL_MAX;
	slide(&r, 3000, 0, 100);
	r.in.puck = true;
	run(&r, 9);
	CHECK(r.out.left);
	forget(&r);
	run(&r, 1000);
	CHECK(r.x == 0);
	open_switch(&r, &r.in.puck);
	run(&r, 1000);
	CHECK(r.x == 0);
}

/* ---- 5. Drag ---- */

static void rule5_hold_and_slide(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch1);
	slide(&r, 1000, 0, 100);
	CHECK(r.out.left && r.x > 800);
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

static void rule5_any_press_lets_go(void)
{
	for (int i = 0; i < 3; i++) {
		rig r = locked_rig();
		bool *contacts[] = {&r.in.puck, &r.in.switch1, &r.in.switch2};

		*contacts[i] = true;
		run(&r, 8);
		CHECK(r.out.left);
		run(&r, 1);
		CHECK(!r.out.left && !r.out.light);

		/* It freezes the pointer, and does nothing else. */
		slide(&r, INSIDE_1MM, 0, 100);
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

static void rule5_puck_click_off_keeps_the_lock(void)
{
	rig r = locked_rig();

	/* A resting hand cannot let go of the drag. A switch still can. */
	r.in.puck_click = false;
	run(&r, 100);
	close_switch(&r, &r.in.puck);
	run(&r, 1000);
	CHECK(r.out.left && r.out.light);
	close_switch(&r, &r.in.switch2);
	CHECK(!r.out.left && !r.out.light);
}

static void rule5_turning_it_off_lets_go(void)
{
	rig r = locked_rig();

	r.in.drag_lock = false;
	run(&r, SETTLE);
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

static void rule6_wait(void)
{
	const uint16_t dials[] = {DIAL_FIRST_ON, (DIAL_FIRST_ON + PF_DIAL_MAX) / 2,
				  PF_DIAL_MAX};
	const int waits[] = {2000, 1250, 500};

	for (int i = 0; i < 3; i++) {
		rig r = dwell_rig(dials[i]);

		slide(&r, INSIDE_1MM + 1, 0, 1);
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
	slide(&r, INSIDE_1MM, 0, 100);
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
	slide(&r, INSIDE_1MM, 0, 100);
	run(&r, 3000);
	CHECK(r.left_clicks == 1);
	slide(&r, 1, 0, 1);
	run(&r, 1000);
	CHECK(r.left_clicks == 2);
}

static void rule6_movement_before_a_click_does_not_count(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	/* Before a click with a switch. */
	slide(&r, 100, 0, 10);
	close_switch(&r, &r.in.switch1);
	open_switch(&r, &r.in.switch1);
	slide(&r, 100, 0, 10);
	run(&r, 3000);
	CHECK(r.left_clicks == 1);

	/* During one of the device's own clicks. */
	slide(&r, 1000, 0, 100);
	run(&r, 480);
	CHECK(!r.out.left);
	for (int i = 0; i < 100 && !r.out.left; i++) {
		step(&r);
	}
	CHECK(r.out.left);
	slide(&r, 100, 0, 40);
	run(&r, 100);
	slide(&r, 100, 0, 10);
	run(&r, 3000);
	CHECK(r.left_clicks == 2);
}

static void rule6_leaving_the_spot_starts_again(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	slide(&r, INSIDE_1MM + 1, 0, 1);
	for (int i = 0; i < 10; i++) {
		run(&r, 490);
		slide(&r, i % 2 ? 130 : -130, 0, 1);
	}
	CHECK(r.left_clicks == 0);

	/* Trembling around the spot does not. */
	for (int i = 0; i < 49; i++) {
		slide(&r, i % 2 ? 60 : -60, 0, 10);
	}
	CHECK(r.left_clicks == 0);
	run(&r, 20);
	CHECK(r.left_clicks == 1);
}

static void rule6_not_around_switches(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	/* While a switch is held, or after it, until the puck moves again. */
	close_switch(&r, &r.in.switch1);
	slide(&r, 1000, 0, 100);
	run(&r, 3000);
	open_switch(&r, &r.in.switch1);
	run(&r, 3000);
	CHECK(r.left_clicks == 1);

	/* Scrolling. */
	close_switch(&r, &r.in.switch2);
	slide(&r, 0, 1000, 100);
	run(&r, 3000);
	open_switch(&r, &r.in.switch2);
	run(&r, 3000);
	CHECK(r.left_clicks == 1 && r.right_clicks == 0);

	slide(&r, 1000, 0, 100);
	run(&r, 1000);
	CHECK(r.left_clicks == 2);

	/* A switch that lost under rule 9 is still held. */
	close_switch(&r, &r.in.switch1);
	close_switch(&r, &r.in.switch2);
	open_switch(&r, &r.in.switch1);
	slide(&r, 1000, 0, 100);
	run(&r, 3000);
	CHECK(r.left_clicks == 3);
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

	slide(&r, INSIDE_1MM + 1, 0, 1);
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

/* ---- 7. Right-click ---- */

static void rule7_right_click_on_release(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch2);
	slide(&r, INSIDE_1MM, 0, 100);
	run(&r, 3000);
	CHECK(r.right_clicks == 0);
	open_switch(&r, &r.in.switch2);
	CHECK(r.out.right && !r.out.left);
	run(&r, 1000);
	CHECK(r.right_clicks == 1 && r.left_clicks == 0 && r.scroll == 0);
	CHECK(r.x == 0);

	forget(&r);
	close_switch(&r, &r.in.switch2);
	slide(&r, INSIDE_1MM + 1, 0, 100);
	open_switch(&r, &r.in.switch2);
	run(&r, 1000);
	CHECK(r.right_clicks == 0);
}

/* ---- 8. Scroll ---- */

static void rule8_steps(void)
{
	rig r = new_rig();
	const int two_mm = 252; /* 251.97 counts */

	close_switch(&r, &r.in.switch2);
	slide(&r, 0, INSIDE_1MM + 1, 1); /* starts scrolling here */
	slide(&r, 0, two_mm - 1, 100);
	CHECK(r.scroll == 0);
	slide(&r, 0, 1, 1);
	CHECK(r.scroll == -1); /* towards you is down */
	slide(&r, 0, 9 * two_mm, 100);
	CHECK(r.scroll == -10);
	slide(&r, 0, -20 * two_mm, 100);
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
	open_switch(&r, &r.in.switch2);
	run(&r, 1000);
	CHECK(r.scroll == 0 && r.x == 0 && r.right_clicks == 0);
}

static void rule8_each_scroll_starts_from_zero(void)
{
	rig r = new_rig();

	for (int i = 0; i < 4; i++) {
		close_switch(&r, &r.in.switch2);
		slide(&r, 0, INSIDE_1MM + 1 + 200, 100);
		open_switch(&r, &r.in.switch2);
		run(&r, 400);
	}
	CHECK(r.scroll == 0);
}

static void rule8_fast_scroll_loses_nothing(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch2);
	slide(&r, 200, 0, 10);
	r.in.dy = INT16_MIN; /* 130.05 steps, more than one report holds */
	step(&r);
	CHECK(r.out.scroll == INT8_MAX);
	step(&r);
	CHECK(r.scroll == 130);
}

static void rule8_freeze_after_scrolling(void)
{
	/* Coasting to a stop after release does not move the pointer. */
	rig r = new_rig();

	r.in.steady = PF_DIAL_MAX;
	close_switch(&r, &r.in.switch2);
	slide(&r, 0, 5000, 500);
	r.in.switch2 = false;
	run(&r, 21);
	slide(&r, 0, INSIDE_3MM, 100);
	run(&r, 1000);
	CHECK(r.y == 0);

	/* It ends once the puck is more than S from the release. */
	r = new_rig();
	close_switch(&r, &r.in.switch2);
	slide(&r, 0, 1000, 100);
	open_switch(&r, &r.in.switch2);
	slide(&r, INSIDE_1MM, 0, 10);
	CHECK(r.x == 0);
	slide(&r, 1, 0, 1);
	slide(&r, 50, 0, 10);
	CHECK(r.x == 50);
}

/* ---- 9. Overlap ---- */

static void rule9_left_first(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.puck);
	close_switch(&r, &r.in.switch2);
	slide(&r, 0, 1000, 100);
	CHECK(r.out.left && r.scroll == 0 && r.y > 800);
	open_switch(&r, &r.in.puck);
	CHECK(!r.out.left);

	/* The winner can be pressed again. The loser waits for both. */
	close_switch(&r, &r.in.puck);
	CHECK(r.out.left);
	open_switch(&r, &r.in.switch2);
	close_switch(&r, &r.in.switch2);
	open_switch(&r, &r.in.puck);
	open_switch(&r, &r.in.switch2);
	run(&r, 1000);
	CHECK(r.left_clicks == 2 && r.right_clicks == 0);

	close_switch(&r, &r.in.switch2);
	open_switch(&r, &r.in.switch2);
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
	close_switch(&r, &r.in.switch2);
	open_switch(&r, &r.in.switch2);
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

static void rule9_loser_does_not_hold_up_the_pointer(void)
{
	rig r = new_rig();

	close_switch(&r, &r.in.switch1);
	slide(&r, 500, 0, 50);
	forget(&r);
	r.in.switch2 = true;
	for (int i = 0; i < 30; i++) {
		slide(&r, 7, 0, 1);
		CHECK(r.out.dx == 7);
	}
}

/* ---- Clicks made by the device ---- */

static void own_click_lasts_50_ms(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	slide(&r, INSIDE_1MM + 1, 0, 1);
	run(&r, 500);
	CHECK(r.out.left);
	forget(&r);
	slide(&r, 490, 0, 49);
	CHECK(r.out.left);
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

static void own_click_starts_with_the_pointer_still(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	slide(&r, INSIDE_1MM + 1, 0, 1);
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
	r = dwell_rig(PF_DIAL_MAX);
	slide(&r, INSIDE_1MM + 1, 0, 1);
	run(&r, 500);
	CHECK(r.out.left);
	r.in.switch1 = true;
	run(&r, 500);
	CHECK(r.out.left && r.left_clicks == 1);
	open_switch(&r, &r.in.switch1);
	CHECK(!r.out.left);
}

/* ---- When things go wrong ---- */

static void closed_at_power_up(void)
{
	for (int i = 0; i < 3; i++) {
		rig r = {.dt = 1};
		bool *contacts[] = {&r.in.puck, &r.in.switch1, &r.in.switch2};

		r.in.speed = PF_DIAL_MAX;
		r.in.hold_still = PF_DIAL_MAX;
		r.in.puck_click = r.in.sensor_ok = r.in.usb_ok = true;
		*contacts[i] = true;
		pf_init(&r.core);
		run(&r, 5000);
		slide(&r, 0, 1000, 100);
		CHECK(r.y == 1000);
		CHECK(r.left_clicks == 0 && r.right_clicks == 0);

		/* The others work, and so does holding still. */
		run(&r, 1000);
		CHECK(r.left_clicks == 1);
		close_switch(&r, contacts[(i + 1) % 2]);
		CHECK(r.out.left);
		open_switch(&r, contacts[(i + 1) % 2]);

		/* Once it has opened, it is an ordinary switch. */
		forget(&r);
		open_switch(&r, contacts[i]);
		CHECK(r.left_clicks == 0 && r.right_clicks == 0);
		close_switch(&r, contacts[i]);
		open_switch(&r, contacts[i]);
		CHECK(r.left_clicks + r.right_clicks == 1);
	}
}

static void flicker_at_power_up(void)
{
	/* Open for less than 20 ms does not count as open. */
	rig r = {.dt = 1};

	r.in.sensor_ok = r.in.usb_ok = true;
	r.in.switch1 = true;
	pf_init(&r.core);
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

static void drag_lock_on_at_power_up(void)
{
	rig r = {.dt = 1};

	r.in.drag_lock = r.in.sensor_ok = r.in.usb_ok = true;
	pf_init(&r.core);
	step(&r);
	hold_switch1(&r, 1000);
	CHECK(r.out.light);
}

static void puck_click_at_power_up(void)
{
	for (int on = 0; on < 2; on++) {
		rig r = {.dt = 1};

		r.in.puck_click = on;
		r.in.sensor_ok = r.in.usb_ok = true;
		pf_init(&r.core);
		step(&r);
		r.in.puck = true;
		run(&r, 9);
		CHECK(r.out.left == (on == 1));
	}
}

static void usb_loss_releases_everything(void)
{
	rig r = locked_rig();

	r.in.usb_ok = false;
	slide(&r, 500, 0, 1);
	CHECK(!r.out.left && !r.out.light && r.out.dx == 0);
	slide(&r, 500, 0, 100);
	r.in.usb_ok = true;
	run(&r, 1000);
	CHECK(!r.out.left && !r.out.light && r.x == 0);
	slide(&r, 500, 0, 100);
	CHECK(r.x == 500);
}

static void usb_loss_with_a_switch_held(void)
{
	for (int i = 0; i < 3; i++) {
		rig r = new_rig();
		bool *contacts[] = {&r.in.puck, &r.in.switch1, &r.in.switch2};

		/* Held through the loss, or closed during it: not a press. */
		for (int during = 0; during < 2; during++) {
			if (!during) {
				close_switch(&r, contacts[i]);
			}
			r.in.usb_ok = false;
			run(&r, 100);
			*contacts[i] = true;
			run(&r, 2);
			r.in.usb_ok = true;
			forget(&r);
			run(&r, 2000);
			open_switch(&r, contacts[i]);
			CHECK(r.left_clicks == 0 && r.right_clicks == 0);
			close_switch(&r, contacts[i]);
			open_switch(&r, contacts[i]);
			CHECK(r.left_clicks + r.right_clicks == 1);
			run(&r, 1000);
		}
	}
}

static void usb_loss_drops_steadied_movement_and_waits(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	r.in.steady = PF_DIAL_MAX;
	slide(&r, 3000, 0, 100);
	r.in.usb_ok = false;
	step(&r);
	r.in.usb_ok = true;
	forget(&r);
	run(&r, 3000);
	CHECK(r.x == 0 && r.left_clicks == 0);
}

static void sensor_failure_keeps_switches_working(void)
{
	rig r = dwell_rig(PF_DIAL_MAX);

	slide(&r, 1000, 0, 100);
	forget(&r);
	r.in.sensor_ok = false;
	slide(&r, 1000, 1000, 100);
	CHECK(r.x == 0 && r.y == 0);
	run(&r, 3000);
	CHECK(r.left_clicks == 0);
	close_switch(&r, &r.in.puck);
	CHECK(r.out.left);
	open_switch(&r, &r.in.puck);
	CHECK(!r.out.left);
	close_switch(&r, &r.in.switch2);
	open_switch(&r, &r.in.switch2);
	CHECK(r.right_clicks == 1);

	/* Recovering is not a reason to click. Moving again is. */
	r.in.sensor_ok = true;
	run(&r, 3000);
	CHECK(r.left_clicks == 1);
	slide(&r, 1000, 0, 100);
	run(&r, 1000);
	CHECK(r.x == 1000 && r.left_clicks == 2);
}

static void sensor_failure_retries_and_blinks(void)
{
	rig r = locked_rig();

	r.in.sensor_ok = false;
	step(&r);
	for (int second = 0; second < 5; second++) {
		CHECK(r.out.light);
		run(&r, 499);
		CHECK(r.out.light);
		run(&r, 1);
		CHECK(!r.out.light);
		run(&r, 499);
		CHECK(!r.out.light && r.retries == second);
		run(&r, 1);
		CHECK(r.out.retry_sensor && r.retries == second + 1);
	}

	/* The drag is still locked. */
	r.in.sensor_ok = true;
	run(&r, 2000);
	CHECK(r.out.left && r.out.light && r.retries == 5);

	/* A second failure starts its own second. */
	r = new_rig();
	r.in.sensor_ok = false;
	run(&r, 700);
	CHECK(!r.out.light);
	r.in.sensor_ok = true;
	run(&r, 10);
	r.in.sensor_ok = false;
	step(&r);
	CHECK(r.out.light);
	run(&r, 999);
	CHECK(r.retries == 0);
	run(&r, 1);
	CHECK(r.retries == 1);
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

/* Where the puck is after `t` ms, in counts along both axes. */
static int puck_at(int t)
{
	/* Slides at 40 mm/s from the first time to the second. */
	static const int slides[][3] = {
		{503, 807, 1},	   {2411, 2749, -1},  {6013, 6411, 1},
		{9107, 9309, -1},  {11203, 11502, 1}, {15111, 15333, 1},
	};
	double mm = 0;

	for (size_t i = 0; i < sizeof(slides) / sizeof(slides[0]); i++) {
		int from = slides[i][0], to = slides[i][1];

		mm += slides[i][2] * 0.040 * (fmin(fmax(t, from), to) - from);
	}
	return (int)lround(mm * COUNTS_PER_MM);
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

		r.in.dx = r.in.dy = (int16_t)(puck_at(t) - puck_at(t - dt));
		r.in.switch1 = between(t, 3203, 3291) || between(t, 5507, 7009) ||
			       between(t, 8001, 8077);
		r.in.switch2 = between(t, 4001, 4113) || between(t, 9001, 9404) ||
			       between(t, 14007, 14051);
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
	const char *wanted = "LlLlRrLOloLlRrLl";

	for (int d = 0; d < 3; d++) {
		log_book best = play(1, dials[d]);

		/* Worked out by hand from the times in play(): capitals are on,
		 * small letters off, for Left, Right and the light (O). */
		CHECK(best.count == (int)strlen(wanted));
		for (int i = 0; i < best.count; i++) {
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
			/* At most two of the slides start frozen, at 40 mm/s. */
			CHECK_NEAR(got.x, best.x, 2 * late * 0.040 * COUNTS_PER_MM);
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
	rig r = new_rig();

	r.in.steady = PF_DIAL_MAX;
	slide(&r, 1000, 0, 100);
	r.dt = 0;
	for (int i = 0; i < 100; i++) {
		r.in.dx = 10;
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
	switch (rnd(plain ? 7 : 13)) {
	case 0:
		r->in.puck = !r->in.puck;
		break;
	case 1:
		r->in.switch1 = !r->in.switch1;
		break;
	case 2:
		r->in.switch2 = !r->in.switch2;
		break;
	case 3:
	case 4:
		*vx = (int)rnd(61) - 30;
		*vy = (int)rnd(61) - 30;
		break;
	case 5:
		*vx = *vy = 0;
		break;
	case 6:
		r->in.puck = r->in.switch1 = r->in.switch2 = false;
		break;
	case 7:
		r->in.drag_lock = !r->in.drag_lock;
		break;
	case 8:
		r->in.steady = random_dial();
		r->in.speed = random_dial();
		break;
	case 9:
		r->in.hold_still = random_dial();
		break;
	case 10:
		r->in.sensor_ok = rnd(3) != 0;
		break;
	case 11:
		r->in.usb_ok = rnd(3) != 0;
		break;
	case 12:
		r->in.puck_click = !r->in.puck_click;
		break;
	}
}

static void random_run(uint32_t seed)
{
	rig r = new_rig();
	int vx = 0, vy = 0, next = 0;
	int all_open_ms = 0, down_ms = 0, since_switch2 = 1000;
	int puck_off_ms = 0;
	/* Plain runs keep Steady and hold still off, so the test can work out
	 * for itself how far the puck is from where it was pressed. */
	bool plain = seed % 2;
	bool in_press = false;
	double px = 0, py = 0;

	random_state = seed * 2654435761u + 1;
	for (int t = 0; t < 60000; t += r.dt) {
		bool was_left = r.out.left, was_frozen = r.core.frozen;
		bool open;

		if (t >= next) {
			change_something(&r, &vx, &vy, plain);
			next = t + (int)(rnd(3) ? rnd(30) : rnd(1500));
		}
		r.dt = (uint16_t)(1 + rnd(10));
		r.in.dx = (int16_t)(vx * r.dt);
		r.in.dy = (int16_t)(vy * r.dt);
		px += r.in.dx;
		py += r.in.dy;
		step(&r);

		puck_off_ms = r.in.puck_click ? 0 : puck_off_ms + r.dt;
		open = (!r.in.puck || puck_off_ms > 40) && !r.in.switch1 &&
		       !r.in.switch2;
		all_open_ms = open ? all_open_ms + r.dt : 0;
		since_switch2 = r.in.switch2 ? 0 : since_switch2 + r.dt;
		down_ms = r.out.left || r.out.right ? down_ms + r.dt : 0;

		CHECK(!(r.out.left && r.out.right));
		if (!r.in.usb_ok) {
			CHECK(!r.out.left && !r.out.right && !r.out.scroll);
			CHECK(!r.out.dx && !r.out.dy);
		}
		if (was_frozen || r.core.frozen) {
			CHECK(!r.out.dx && !r.out.dy);
		}
		if (r.out.scroll) {
			CHECK(!r.out.dx && !r.out.dy && since_switch2 <= 40);
		}
		/* With every switch open and no lock, only the device's own
		 * clicks hold a button, and only for 50 ms. */
		if (all_open_ms > 100 && !r.core.locked) {
			CHECK(down_ms <= 60 + 50);
			if (plain) {
				CHECK(!r.out.left && !r.out.right);
			}
		}

		if (plain) {
			if (r.out.left && !was_left) {
				in_press = true;
				px = py = 0;
			}
			if (!r.out.left || hypot(px, py) > INSIDE_1MM) {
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
	r.in.puck = r.in.switch1 = r.in.switch2 = false;
	r.in.usb_ok = true;
	r.in.hold_still = 0;
	r.dt = 1;
	run(&r, 500);
	close_switch(&r, &r.in.switch1);
	open_switch(&r, &r.in.switch1);
	run(&r, 100);
	CHECK(!r.out.left && !r.out.right && !r.core.locked);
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
	TEST(rule1_gain, "1 Move: gain at both ends and the middle"),
	TEST(rule1_slow_movement_is_kept, "1 Move: slow movement is kept"),
	TEST(rule1_no_acceleration, "1 Move: no acceleration"),
	TEST(rule1_extreme_counts, "1 Move: extreme counts"),
	TEST(rule2_off_changes_nothing, "2 Steady: off changes nothing"),
	TEST(rule2_full, "2 Steady: shake, slow movement and lag at full"),
	TEST(rule2_in_between, "2 Steady: lag rises evenly"),
	TEST(rule2_ends_in_the_same_place, "2 Steady: ends in the same place"),
	TEST(rule3_either_switch_is_left, "3 Click: puck and switch 1"),
	TEST(rule3_both_together_are_one_click, "3 Click: both make one click"),
	TEST(rule3_timing, "3 Click: 8 ms and 20 ms"),
	TEST(rule3_bounce, "3 Click: bounce"),
	TEST(rule3_one_reading_is_never_a_press, "3 Click: one reading is not a press"),
	TEST(rule3_puck_click_off, "3 Click: Puck click off"),
	TEST(rule3_turning_puck_click_on, "3 Click: turning Puck click on"),
	TEST(rule3_turning_puck_click_off, "3 Click: turning Puck click off"),
	TEST(rule4_still_distance, "4 Freeze: just inside and just outside S"),
	TEST(rule4_still_distance_grows_evenly, "4 Freeze: S rises evenly"),
	TEST(rule4_frozen_movement_is_thrown_away, "4 Freeze: movement is thrown away"),
	TEST(rule4_thaws_after_release, "4 Freeze: ends 300 ms after release"),
	TEST(rule4_each_press_starts_again, "4 Freeze: each press starts again"),
	TEST(rule4_knock_while_the_contact_closes, "4 Freeze: knock while closing"),
	TEST(rule4_steadying_lets_nothing_through, "4 Freeze: held-back movement is dropped"),
	TEST(rule5_hold_and_slide, "5 Drag: hold and slide"),
	TEST(rule5_lock_takes_one_second, "5 Drag: locks at 1 s"),
	TEST(rule5_no_lock_without_the_slide_switch, "5 Drag: needs Drag lock on"),
	TEST(rule5_any_press_lets_go, "5 Drag: any press only lets go"),
	TEST(rule5_puck_click_off_keeps_the_lock, "5 Drag: Puck click off keeps the lock"),
	TEST(rule5_turning_it_off_lets_go, "5 Drag: turning Drag lock off"),
	TEST(rule6_wait, "6 Hold still: 2.0 s to 0.5 s"),
	TEST(rule6_never_by_itself, "6 Hold still: start-up, off and turning the dial"),
	TEST(rule6_needs_new_movement_each_time, "6 Hold still: needs new movement"),
	TEST(rule6_movement_before_a_click_does_not_count,
	     "6 Hold still: movement before a click"),
	TEST(rule6_leaving_the_spot_starts_again, "6 Hold still: leaving the spot"),
	TEST(rule6_not_around_switches, "6 Hold still: switches and scrolling"),
	TEST(rule6_not_during_a_locked_drag, "6 Hold still: locked drag"),
	TEST(rule6_not_just_before_a_press, "6 Hold still: contact closing"),
	TEST(rule7_right_click_on_release, "7 Right-click: on release, inside S"),
	TEST(rule8_steps, "8 Scroll: 2 mm steps, both ways"),
	TEST(rule8_sideways_does_nothing, "8 Scroll: sideways"),
	TEST(rule8_each_scroll_starts_from_zero, "8 Scroll: starts from zero"),
	TEST(rule8_fast_scroll_loses_nothing, "8 Scroll: very fast"),
	TEST(rule8_freeze_after_scrolling, "8 Scroll: freeze after release"),
	TEST(rule9_left_first, "9 Overlap: left first"),
	TEST(rule9_right_first, "9 Overlap: switch 2 first"),
	TEST(rule9_tie, "9 Overlap: tie"),
	TEST(rule9_loser_does_not_hold_up_the_pointer, "9 Overlap: loser is ignored fully"),
	TEST(own_click_lasts_50_ms, "Own clicks: 50 ms with the pointer still"),
	TEST(own_click_starts_with_the_pointer_still, "Own clicks: start still"),
	TEST(own_click_ends_at_a_new_press, "Own clicks: end at a new press"),
	TEST(closed_at_power_up, "Failure: switch closed at power-up"),
	TEST(flicker_at_power_up, "Failure: contact flickers at power-up"),
	TEST(drag_lock_on_at_power_up, "Failure: Drag lock on at power-up"),
	TEST(puck_click_at_power_up, "Failure: Puck click at power-up"),
	TEST(usb_loss_releases_everything, "Failure: USB loss lets go"),
	TEST(usb_loss_with_a_switch_held, "Failure: USB loss with a switch held"),
	TEST(usb_loss_drops_steadied_movement_and_waits, "Failure: USB loss drops movement"),
	TEST(sensor_failure_keeps_switches_working, "Failure: sensor, switches still work"),
	TEST(sensor_failure_retries_and_blinks, "Failure: sensor, retry and blink"),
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
