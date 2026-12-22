/* SPDX-License-Identifier: MIT */
#include "reports.h"

#include <string.h>

static int limited_sum(int a, int b, int limit)
{
	int sum = a + b;

	return sum > limit ? limit : sum < -limit ? -limit : sum;
}

static report *newest(report_queue *queue)
{
	return &queue->waiting[queue->count - 1];
}

static void append(report_queue *queue, uint8_t buttons)
{
	queue->waiting[queue->count++] = (report){.buttons = buttons};
	queue->buttons = buttons;
}

static bool moves(const report *r)
{
	return r->dx || r->dy || r->scroll;
}

/* Movement never shares a report with a button change. The computer could take
 * them in either order, and the click would miss. */
static void add_movement(report_queue *queue, const report *next)
{
	report *last;

	if (queue->count == 0 ||
	    (!moves(newest(queue)) && queue->count < REPORTS_MAX)) {
		append(queue, queue->buttons);
	}
	last = newest(queue);
	last->dx = (int16_t)limited_sum(last->dx, next->dx, INT16_MAX);
	last->dy = (int16_t)limited_sum(last->dy, next->dy, INT16_MAX);
	last->scroll = (int8_t)limited_sum(last->scroll, next->scroll, INT8_MAX);
}

void reports_restart(report_queue *queue)
{
	queue->count = 0;
	append(queue, 0);
}

void reports_add(report_queue *queue, const report *next)
{
	if (moves(next)) {
		add_movement(queue, next);
	}
	if (next->buttons == queue->buttons) {
		return;
	}
	if (queue->count < REPORTS_MAX) {
		append(queue, next->buttons);
	} else {
		/* Full. Keep what matters most: how the buttons are now. */
		newest(queue)->buttons = next->buttons;
		queue->buttons = next->buttons;
	}
}

bool reports_take(report_queue *queue, report *out)
{
	if (queue->count == 0) {
		return false;
	}
	*out = queue->waiting[0];
	queue->count--;
	memmove(&queue->waiting[0], &queue->waiting[1],
		(size_t)queue->count * sizeof(queue->waiting[0]));
	return true;
}
