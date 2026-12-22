/* SPDX-License-Identifier: MIT */
#include "powerfinger.h"

#include <math.h>

#define COUNTS_PER_MM (3200.0f / 25.4f)

#define DIAL_OFF 0.05f

#define STILL_MM_MIN 1.0f
#define STILL_MM_MAX 3.0f

/* Two equal low-pass stages. At full they pass 0.2 of a 6 Hz shake and
 * 0.97 of a 0.5 Hz movement, and lag by twice this, or 106 ms. */
#define STEADY_STAGE_MS_MAX 53.0f

#define PRESS_MS 8
#define RELEASE_MS 20
#define FREEZE_MS 300
#define LOCK_MS 1000
#define CLICK_MS 50
#define WAIT_MS_MAX 2000.0f
#define WAIT_MS_MIN 500.0f
#define SCROLL_MM 2.0f
#define RETRY_MS 1000
#define BLINK_ON_MS 500

static pf_vec add(pf_vec a, pf_vec b)
{
	return (pf_vec){a.x + b.x, a.y + b.y};
}

static bool farther_than(pf_vec v, float counts)
{
	return v.x * v.x + v.y * v.y > counts * counts;
}

/* Timers stop at the top instead of wrapping round. */
static void advance(uint32_t *ms, uint32_t elapsed)
{
	*ms = *ms > UINT32_MAX - elapsed ? UINT32_MAX : *ms + elapsed;
}

/* Dial travel above the off zone, from 0 to 1. */
static float above_off(uint16_t dial)
{
	float travel = (float)dial / PF_DIAL_MAX;

	return travel <= DIAL_OFF ? 0.0f : (travel - DIAL_OFF) / (1.0f - DIAL_OFF);
}

/* ---- Switches: rules 3 and 9 ---- */

static void debounce(pf_switch *sw, bool closed, uint32_t elapsed)
{
	if (closed == sw->down) {
		sw->changing = false;
		return;
	}
	if (!sw->changing) {
		sw->changing = true;
		sw->ms = 0;
		return;
	}
	advance(&sw->ms, elapsed);
	if (sw->ms >= (closed ? PRESS_MS : RELEASE_MS)) {
		sw->down = closed;
		sw->changing = false;
		sw->ignored = false;
	}
}

static void ignore_until_open(pf_switch *sw, bool closed)
{
	sw->down = sw->down || closed;
	sw->changing = sw->down != closed;
	sw->ignored = sw->down;
}

static bool pressed(const pf_switch *sw)
{
	return sw->down && !sw->ignored;
}

static bool closing(const pf_switch *sw)
{
	return sw->changing && !sw->down;
}

static bool left_pressed(const pf_core *core)
{
	return pressed(&core->puck) || pressed(&core->switch1);
}

static bool any_pressed(const pf_core *core)
{
	return left_pressed(core) || pressed(&core->switch2);
}

/* True if a contact has closed that may be about to count as a press. */
static bool press_coming(const pf_core *core)
{
	bool left = !left_pressed(core) &&
		    (closing(&core->puck) || closing(&core->switch1));
	bool right = closing(&core->switch2);

	return (left && core->winner != PF_RIGHT_SIDE) ||
	       (right && core->winner != PF_LEFT_SIDE);
}

/* ---- Steadying: rule 2 ---- */

/*
 * Exact for movement at an even speed during the call, so the result does not
 * depend on how often it is called. The stages hold what has not come out yet,
 * so nothing is lost when the dial turns.
 */
static float steady_axis(float in, float *lag1, float *lag2, float stage_ms,
			 float elapsed)
{
	float before = *lag1 + *lag2;

	if (stage_ms <= 0.0f) {
		*lag1 = 0.0f;
		*lag2 = 0.0f;
	} else {
		float t = elapsed / stage_ms;
		float keep = expf(-t);
		float entered = t > 0.0f ? in * -expm1f(-t) / t : in;

		*lag2 = *lag2 * keep + entered + (*lag1 * t - in) * keep;
		*lag1 = *lag1 * keep + entered;
	}
	return in + before - (*lag1 + *lag2);
}

static pf_vec steady(pf_core *core, const pf_input *in, float amount,
		     uint32_t elapsed)
{
	float stage_ms = STEADY_STAGE_MS_MAX * amount;
	float x = in->sensor_ok ? in->dx : 0.0f;
	float y = in->sensor_ok ? in->dy : 0.0f;

	return (pf_vec){
		steady_axis(x, &core->lag1.x, &core->lag2.x, stage_ms, (float)elapsed),
		steady_axis(y, &core->lag1.y, &core->lag2.y, stage_ms, (float)elapsed),
	};
}

/* ---- Freeze: rule 4 ---- */

static void freeze_here(pf_core *core)
{
	core->frozen = true;
	core->from_press = (pf_vec){0};
	core->held_back = (pf_vec){0};
	core->lag1 = (pf_vec){0};
	core->lag2 = (pf_vec){0};
}

/* ---- Presses and releases: rules 3, 5, 7, 8 and 9 ---- */

static void start_click(pf_core *core, pf_click click)
{
	core->click = click;
	core->click_ms = 0;
}

static void on_press(pf_core *core, pf_gesture gesture)
{
	freeze_here(core);
	core->click = PF_NO_CLICK;
	core->hold_ms = 0;
	core->gesture = core->locked ? PF_SPENT : gesture;
	core->locked = false;
}

static void on_release(pf_core *core)
{
	core->released_ms = 0;
	if (core->gesture == PF_RIGHT) {
		start_click(core, PF_RIGHT_CLICK);
	} else if (core->gesture == PF_SCROLL) {
		freeze_here(core);
	}
	core->gesture = PF_IDLE;
}

static void update_presses(pf_core *core)
{
	bool left = left_pressed(core);
	bool right = pressed(&core->switch2);
	bool held;

	if (!left && !right) {
		core->winner = PF_NOBODY;
	} else if (core->winner == PF_NOBODY) {
		core->winner = left ? PF_LEFT_SIDE : PF_RIGHT_SIDE;
	}

	held = core->winner == PF_LEFT_SIDE ? left : right;
	if (held && core->gesture == PF_IDLE) {
		on_press(core, core->winner == PF_LEFT_SIDE ? PF_LEFT : PF_RIGHT);
	} else if (!held && core->gesture != PF_IDLE) {
		on_release(core);
	}
}

static void update_lock(pf_core *core)
{
	if (!core->drag_lock.down) {
		core->locked = false;
		core->hold_ms = 0;
	} else if (core->gesture == PF_LEFT) {
		core->locked = core->hold_ms >= LOCK_MS;
	}
}

/* ---- Movement: rules 1, 4 and 8 ---- */

static int8_t scroll(pf_core *core, float dy)
{
	float steps;

	core->scroll_counts += dy;
	steps = truncf(core->scroll_counts / (SCROLL_MM * COUNTS_PER_MM));
	steps = fmaxf(-INT8_MAX, fminf(INT8_MAX, steps));
	core->scroll_counts -= steps * SCROLL_MM * COUNTS_PER_MM;
	return (int8_t)-steps;
}

static int16_t whole_counts(float counts, float *fraction)
{
	float total = counts + *fraction;
	float whole = truncf(fmaxf(-INT16_MAX, fminf(INT16_MAX, total)));

	*fraction = total - whole;
	return (int16_t)whole;
}

/* Moves while frozen: returns scroll steps, and thaws when it is time. */
static int8_t move_frozen(pf_core *core, pf_vec moved, float still)
{
	if (core->gesture == PF_SCROLL) {
		return scroll(core, moved.y);
	}

	core->from_press = add(core->from_press, moved);
	if (farther_than(core->from_press, still)) {
		if (core->gesture == PF_RIGHT) {
			core->gesture = PF_SCROLL;
			core->scroll_counts = 0.0f;
		} else {
			core->frozen = false;
		}
	} else if (core->gesture == PF_IDLE && core->released_ms >= FREEZE_MS) {
		/* Drop what is left of a knock, so none of it seeps out. */
		freeze_here(core);
		core->frozen = false;
	}
	return 0;
}

/* ---- Hold still to click: rule 6 ---- */

static void restart_wait(pf_core *core)
{
	core->from_spot = (pf_vec){0};
	core->still_ms = 0;
}

/*
 * The new spot is where the puck crossed the limit, not where this call found
 * it. Otherwise the wait would depend on how often this is called.
 */
static void move_spot(pf_core *core, float still)
{
	pf_vec v = core->from_spot;
	float distance = sqrtf(v.x * v.x + v.y * v.y);
	float past = fmodf(distance, still) / distance;

	restart_wait(core);
	core->from_spot = (pf_vec){v.x * past, v.y * past};
}

static void hold_still(pf_core *core, const pf_input *in, pf_vec moved,
		       float still, uint32_t elapsed)
{
	float amount = above_off(in->hold_still);
	float wait = WAIT_MS_MAX - (WAIT_MS_MAX - WAIT_MS_MIN) * amount;

	if (amount <= 0.0f || !in->sensor_ok || any_pressed(core) ||
	    core->locked || core->click != PF_NO_CLICK) {
		core->armed = false;
		restart_wait(core);
		return;
	}

	core->from_spot = add(core->from_spot, moved);
	if (farther_than(core->from_spot, still)) {
		core->armed = true;
		move_spot(core, still);
		return;
	}

	advance(&core->still_ms, elapsed);
	if (core->armed && !press_coming(core) && (float)core->still_ms >= wait) {
		start_click(core, PF_LEFT_CLICK);
	}
}

/* ---- Sensor failure ---- */

static void update_sensor(pf_core *core, bool ok, uint32_t elapsed,
			  pf_output *out)
{
	if (ok || !core->sensor_failed) {
		core->failed_ms = 0;
	} else {
		advance(&core->failed_ms, elapsed);
		out->retry_sensor = core->failed_ms >= RETRY_MS;
		core->failed_ms %= RETRY_MS;
	}
	core->sensor_failed = !ok;
}

/* ---- Whole device ---- */

void pf_init(pf_core *core)
{
	*core = (pf_core){0};
}

/* Used at power-up and for as long as USB is down. */
static void start_over(pf_core *core, const pf_input *in)
{
	pf_core fresh = {
		.puck = core->puck,
		.switch1 = core->switch1,
		.switch2 = core->switch2,
		.puck_click = {.down = in->puck_click},
		.drag_lock = {.down = in->drag_lock},
		.sensor_failed = core->sensor_failed,
		.failed_ms = core->failed_ms,
		.running = in->usb_ok,
	};

	ignore_until_open(&fresh.puck, in->puck);
	ignore_until_open(&fresh.switch1, in->switch1);
	ignore_until_open(&fresh.switch2, in->switch2);
	*core = fresh;
}

static void run(pf_core *core, const pf_input *in, uint32_t elapsed,
		pf_output *out)
{
	float steadiness = above_off(in->steady);
	float still = COUNTS_PER_MM *
		      (STILL_MM_MIN + (STILL_MM_MAX - STILL_MM_MIN) * steadiness);
	pf_vec moved = steady(core, in, steadiness, elapsed);
	bool clicking = core->click != PF_NO_CLICK;

	/* Timers move on before anything can start one, so none runs early. */
	advance(&core->hold_ms, elapsed);
	advance(&core->released_ms, elapsed);
	advance(&core->click_ms, elapsed);
	if (core->click_ms >= CLICK_MS) {
		core->click = PF_NO_CLICK;
	}

	core->held_back = add(core->held_back, moved);
	update_lock(core);
	update_presses(core);

	if (press_coming(core)) {
		moved = (pf_vec){0};
	} else {
		moved = core->held_back;
		core->held_back = (pf_vec){0};
	}

	hold_still(core, in, moved, still, elapsed);
	clicking = clicking || core->click != PF_NO_CLICK;

	if (core->frozen) {
		out->scroll = move_frozen(core, moved, still);
	} else if (!clicking) {
		float gain = powf(10.0f, (float)in->speed / PF_DIAL_MAX - 1.0f);

		out->dx = whole_counts(moved.x * gain, &core->fraction.x);
		out->dy = whole_counts(moved.y * gain, &core->fraction.y);
	}

	out->left = core->gesture == PF_LEFT || core->locked ||
		    core->click == PF_LEFT_CLICK;
	out->right = core->click == PF_RIGHT_CLICK;
}

pf_output pf_step(pf_core *core, const pf_input *in, uint16_t elapsed_ms)
{
	pf_output out = {0};

	debounce(&core->puck, in->puck, elapsed_ms);
	debounce(&core->switch1, in->switch1, elapsed_ms);
	debounce(&core->switch2, in->switch2, elapsed_ms);
	debounce(&core->puck_click, in->puck_click, elapsed_ms);
	debounce(&core->drag_lock, in->drag_lock, elapsed_ms);
	if (!core->puck_click.down) {
		ignore_until_open(&core->puck, in->puck);
	}
	update_sensor(core, in->sensor_ok, elapsed_ms, &out);

	if (core->running && in->usb_ok) {
		run(core, in, elapsed_ms, &out);
	} else {
		start_over(core, in);
	}

	out.light = core->sensor_failed ? core->failed_ms < BLINK_ON_MS
					: core->locked;
	return out;
}
