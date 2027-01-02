/* SPDX-License-Identifier: MIT */
#include "powerfinger.h"

#include <math.h>

#define DIAL_OFF 0.05f

#define GAIN_MIN 0.25f
#define GAIN_RANGE 16.0f

/* The still distance, S. */
#define STILL_COUNTS 20.0f

/* Both filters are two equal low-pass stages. At full, steadying passes 0.2 of
 * a 6 Hz shake and 0.97 of a 0.5 Hz movement, and lags by 106 ms. */
#define STEADY_STAGE_MS_MAX 53.0f
#define CALM_STAGE_MS_MAX 100.0f

#define PRESS_MS 8
#define RELEASE_MS_MIN 20
#define RELEASE_MS_MAX 150
#define FREEZE_MS 300
#define LOCK_MS 1000
#define CLICK_MS 50
#define WAIT_MS_MAX 2000.0f
#define WAIT_MS_MIN 500.0f
#define SCROLL_COUNTS 40.0f
#define BLINK_MS 1000
#define BLINK_ON_MS 500

static pf_vec add(pf_vec a, pf_vec b)
{
	return (pf_vec){a.x + b.x, a.y + b.y};
}

static pf_vec scale(pf_vec v, float by)
{
	return (pf_vec){v.x * by, v.y * by};
}

static float dot(pf_vec a, pf_vec b)
{
	return a.x * b.x + a.y * b.y;
}

static bool beyond_still(pf_vec v)
{
	return dot(v, v) > STILL_COUNTS * STILL_COUNTS;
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

/* Returns true on the call in which a press counts. */
static bool debounce(pf_switch *sw, bool closed, uint32_t release_ms,
		     uint32_t elapsed)
{
	if (closed == sw->down) {
		sw->changing = false;
		return false;
	}
	if (!sw->changing) {
		sw->changing = true;
		sw->ms = 0;
		return false;
	}
	advance(&sw->ms, elapsed);
	if (sw->ms < (closed ? PRESS_MS : release_ms)) {
		return false;
	}
	sw->down = closed;
	sw->changing = false;
	sw->ignored = false;
	return closed;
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

static bool firmly_pressed(const pf_switch *sw)
{
	return pressed(sw) && !sw->changing;
}

static bool either(const pf_core *core, pf_side side,
		   bool (*test)(const pf_switch *))
{
	return side == PF_LEFT_SIDE ? test(&core->contact[PF_MOUSE_LEFT]) ||
					      test(&core->contact[PF_SWITCH1])
				    : test(&core->contact[PF_MOUSE_RIGHT]) ||
					      test(&core->contact[PF_SWITCH2]);
}

/* True if a contact has closed that may be about to count as a press. */
static bool press_coming(const pf_core *core)
{
	bool left = !either(core, PF_LEFT_SIDE, pressed) &&
		    either(core, PF_LEFT_SIDE, closing);
	bool right = !either(core, PF_RIGHT_SIDE, pressed) &&
		     either(core, PF_RIGHT_SIDE, closing);

	return (left && core->winner != PF_RIGHT_SIDE) ||
	       (right && core->winner != PF_LEFT_SIDE) ||
	       closing(&core->contact[PF_SWITCH3]);
}

/* True if a contact has opened that may be about to count as a release. */
static bool release_coming(const pf_core *core)
{
	return core->winner != PF_NOBODY &&
	       either(core, core->winner, pressed) &&
	       !either(core, core->winner, firmly_pressed);
}

/* ---- Steadying: rule 2 ---- */

/*
 * Exact for movement at an even speed during the call, so the result does not
 * depend on how often it is called. The stages hold what has not come out yet,
 * so nothing is lost when the dial turns.
 */
static float filter_axis(float in, float *first, float *second, float stage_ms,
			 float elapsed)
{
	float before = *first + *second;

	if (stage_ms <= 0.0f) {
		*first = 0.0f;
		*second = 0.0f;
	} else {
		float t = elapsed / stage_ms;
		float keep = expf(-t);
		float entered = t > 0.0f ? in * -expm1f(-t) / t : in;

		*second = *second * keep + entered + (*first * t - in) * keep;
		*first = *first * keep + entered;
	}
	return in + before - (*first + *second);
}

static pf_vec filter(pf_filter *f, pf_vec in, float stage_ms, uint32_t elapsed)
{
	return (pf_vec){
		filter_axis(in.x, &f->first.x, &f->second.x, stage_ms, (float)elapsed),
		filter_axis(in.y, &f->first.y, &f->second.y, stage_ms, (float)elapsed),
	};
}

static pf_vec inside(const pf_filter *f)
{
	return add(f->first, f->second);
}

/* ---- Freeze: rule 4 ---- */

static void freeze(pf_core *core, bool ends)
{
	core->frozen = true;
	core->freeze_ends = ends;
	core->freeze_ms = 0;
	core->from_freeze = (pf_vec){0};
	core->to_come = add(inside(&core->steadying), inside(&core->calming));
	core->echo = false;
}

/*
 * When the freeze began, steadying may have been holding back the end of a
 * quick movement, or only a shake. The first will still come out and the second
 * will not, so anywhere between the two counts as not having moved.
 */
static bool moved_since_freeze(const pf_core *core)
{
	pf_vec path = core->to_come;
	float length = dot(path, path);
	float along = length > 0.0f ? dot(core->from_freeze, path) / length : 0.0f;

	along = fmaxf(0.0f, fminf(1.0f, along));
	return beyond_still(add(core->from_freeze, scale(path, -along)));
}

/* Returns true while movement should be thrown away. */
static bool stay_frozen(pf_core *core)
{
	if (!core->frozen) {
		return false;
	}
	if (!core->repositioning && core->click == PF_NO_CLICK &&
	    (moved_since_freeze(core) ||
	     (core->freeze_ends && core->freeze_ms >= FREEZE_MS))) {
		core->frozen = false;
		core->echo = false;
	}
	return true;
}

/* ---- Presses and releases: rules 3, 5, 7, 8, 9 and 10 ---- */

static void start_click(pf_core *core, pf_click click)
{
	freeze(core, true);
	core->click = click;
	core->click_ms = 0;
}

static void on_press(pf_core *core, pf_gesture gesture)
{
	bool echo = core->echo && core->click == PF_NO_CLICK && gesture == PF_LEFT;

	freeze(core, false);
	core->click = PF_NO_CLICK;
	core->hold_ms = 0;
	core->scroll_counts = 0.0f;
	core->gesture = core->locked || echo ? PF_SPENT : gesture;
	core->locked = false;
}

static void on_release(pf_core *core)
{
	freeze(core, true);
	if (core->gesture == PF_RIGHT) {
		start_click(core, PF_RIGHT_CLICK);
	}
	core->gesture = PF_IDLE;
}

static void update_presses(pf_core *core)
{
	bool left = either(core, PF_LEFT_SIDE, pressed);
	bool right = either(core, PF_RIGHT_SIDE, pressed);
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

static void update_repositioning(pf_core *core)
{
	bool held = pressed(&core->contact[PF_SWITCH3]);

	if (held != core->repositioning) {
		freeze(core, !held);
	}
	core->repositioning = held;
}

/* ---- Movement: rules 1 and 8 ---- */

static int16_t whole_counts(float counts, float *fraction)
{
	float total = counts + *fraction;
	float whole = truncf(fmaxf(-INT16_MAX, fminf(INT16_MAX, total)));

	*fraction = total - whole;
	return (int16_t)whole;
}

/* Sliding towards the person scrolls down. */
static void scroll(pf_core *core, float dy)
{
	float steps;

	core->scroll_counts += dy;
	steps = truncf(core->scroll_counts / SCROLL_COUNTS);
	core->scroll_counts -= steps * SCROLL_COUNTS;
	core->wheel -= (int32_t)steps;
	if (steps != 0.0f) {
		core->gesture = PF_SCROLL;
	}
}

static int8_t wheel_steps(pf_core *core)
{
	int32_t steps = core->wheel;

	steps = steps > INT8_MAX ? INT8_MAX : steps < -INT8_MAX ? -INT8_MAX : steps;
	core->wheel -= steps;
	return (int8_t)steps;
}

/* ---- Hold still to click: rule 6 ---- */

static void restart_wait(pf_core *core)
{
	core->from_spot = (pf_vec){0};
	core->still_ms = 0;
}

/*
 * The new spot is where the pointer crossed the limit, not where this call
 * found it. Otherwise the wait would depend on how often this is called.
 */
static void move_spot(pf_core *core)
{
	pf_vec v = core->from_spot;
	float distance = sqrtf(dot(v, v));

	restart_wait(core);
	core->from_spot = scale(v, fmodf(distance, STILL_COUNTS) / distance);
}

static void hold_still(pf_core *core, const pf_input *in, pf_vec calm,
		       uint32_t elapsed)
{
	float amount = above_off(in->hold_still);
	float wait = WAIT_MS_MAX - (WAIT_MS_MAX - WAIT_MS_MIN) * amount;

	if (amount <= 0.0f || !in->mouse_ok || core->frozen || core->locked ||
	    core->winner != PF_NOBODY) {
		core->armed = false;
		restart_wait(core);
		return;
	}

	if (!core->armed) {
		/* The spot creeps after the pointer, so drift is not movement. */
		core->from_spot = scale(core->from_spot,
					expf(-(float)elapsed / wait));
	}
	core->from_spot = add(core->from_spot, calm);
	if (beyond_still(core->from_spot)) {
		core->armed = true;
		move_spot(core);
		return;
	}

	advance(&core->still_ms, elapsed);
	if (core->armed && !press_coming(core) && (float)core->still_ms >= wait) {
		start_click(core, PF_LEFT_CLICK);
		core->echo = true;
	}
}

/* ---- Whole device ---- */

void pf_init(pf_core *core)
{
	*core = (pf_core){0};
}

/* Used at power-up and for as long as the computer is away. */
static void start_over(pf_core *core, const pf_input *in, const bool *closed)
{
	pf_core fresh = {
		.started = true,
		.mouse_buttons = {.down = in->mouse_buttons},
		.drag_lock = {.down = in->drag_lock},
		.running = in->computer_ok,
	};

	for (int i = 0; i < PF_CONTACTS; i++) {
		fresh.contact[i] = core->contact[i];
		if (!core->started || in->computer_ok) {
			ignore_until_open(&fresh.contact[i], closed[i]);
		}
	}
	*core = fresh;
}

static void run(pf_core *core, const pf_input *in, uint32_t elapsed,
		pf_output *out)
{
	float steadiness = above_off(in->steady);
	float gain = GAIN_MIN * powf(GAIN_RANGE, (float)in->speed / PF_DIAL_MAX);
	pf_vec raw = {0}, moved, calm;

	if (in->mouse_ok) {
		raw = (pf_vec){in->dx * gain, in->dy * gain};
	}
	moved = filter(&core->steadying, raw, STEADY_STAGE_MS_MAX * steadiness,
		       elapsed);
	calm = filter(&core->calming, moved, CALM_STAGE_MS_MAX * steadiness,
		      elapsed);

	/* Timers move on before anything can start one, so none runs early. */
	advance(&core->hold_ms, elapsed);
	advance(&core->freeze_ms, elapsed);
	advance(&core->click_ms, elapsed);
	if (core->click_ms >= CLICK_MS) {
		core->click = PF_NO_CLICK;
	}

	/* Movement up to now belongs to before anything that starts below. */
	core->held_back = add(core->held_back, moved);
	core->from_freeze = add(core->from_freeze, calm);
	update_lock(core);
	update_presses(core);
	update_repositioning(core);
	hold_still(core, in, calm, elapsed);

	/* While a contact changes, wait to see whether it counts. */
	if (stay_frozen(core)) {
		core->held_back = (pf_vec){0};
	} else if (!press_coming(core) && !release_coming(core)) {
		if (core->gesture == PF_RIGHT || core->gesture == PF_SCROLL) {
			scroll(core, calm.y);
		} else {
			out->dx = whole_counts(core->held_back.x, &core->fraction.x);
			out->dy = whole_counts(core->held_back.y, &core->fraction.y);
		}
		core->held_back = (pf_vec){0};
	}

	if (in->mouse_ok && core->mouse_buttons.down) {
		core->wheel += in->wheel;
	}
	out->scroll = wheel_steps(core);
	out->left = core->gesture == PF_LEFT || core->locked ||
		    core->click == PF_LEFT_CLICK;
	out->right = core->click == PF_RIGHT_CLICK;
	out->light = in->mouse_ok ? core->locked : core->blink_ms < BLINK_ON_MS;
	core->blink_ms = in->mouse_ok ? 0 : (core->blink_ms + elapsed) % BLINK_MS;
}

pf_output pf_step(pf_core *core, const pf_input *in, uint16_t elapsed_ms)
{
	const bool closed[PF_CONTACTS] = {
		[PF_MOUSE_LEFT] = in->mouse_left,
		[PF_MOUSE_RIGHT] = in->mouse_right,
		[PF_SWITCH1] = in->switch1,
		[PF_SWITCH2] = in->switch2,
		[PF_SWITCH3] = in->switch3,
	};
	uint32_t release_ms =
		RELEASE_MS_MIN + (uint32_t)((RELEASE_MS_MAX - RELEASE_MS_MIN) *
					    above_off(in->steady));
	bool new_press = false;
	pf_output out = {0};

	debounce(&core->mouse_buttons, in->mouse_buttons, RELEASE_MS_MIN, elapsed_ms);
	debounce(&core->drag_lock, in->drag_lock, RELEASE_MS_MIN, elapsed_ms);
	for (int i = 0; i < PF_CONTACTS; i++) {
		bool mouse = i == PF_MOUSE_LEFT || i == PF_MOUSE_RIGHT;
		bool counts = debounce(&core->contact[i], closed[i], release_ms,
				       elapsed_ms);

		if (mouse && !(core->mouse_buttons.down && in->mouse_ok)) {
			ignore_until_open(&core->contact[i], closed[i]);
		} else {
			new_press = new_press || counts;
		}
	}

	if (core->running && in->computer_ok) {
		run(core, in, elapsed_ms, &out);
	} else {
		start_over(core, in, closed);
		out.wake = !in->computer_ok && new_press;
	}
	return out;
}
