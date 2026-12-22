/* SPDX-License-Identifier: MIT */
/* Runs on a computer, without Zephyr. */
#include "../src/reports.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(ok) \
	do { \
		if (!(ok)) { \
			printf("%s:%d: %s\n", __FILE__, __LINE__, #ok); \
			exit(1); \
		} \
	} while (0)

static void add(report_queue *q, uint8_t buttons, int dx, int dy, int scroll)
{
	reports_add(q, &(report){.buttons = buttons, .dx = (int16_t)dx,
				 .dy = (int16_t)dy, .scroll = (int8_t)scroll});
}

static void takes(report_queue *q, uint8_t buttons, int dx, int dy, int scroll)
{
	report r;

	CHECK(reports_take(q, &r));
	CHECK(r.buttons == buttons && r.dx == dx && r.dy == dy);
	CHECK(r.scroll == scroll);
}

static void is_empty(report_queue *q)
{
	report r;

	CHECK(!reports_take(q, &r));
}

static report_queue empty(void)
{
	report_queue q;

	reports_restart(&q);
	takes(&q, 0, 0, 0, 0); /* every button up */
	is_empty(&q);
	return q;
}

static void nothing_new_sends_nothing(void)
{
	report_queue q = empty();

	add(&q, 0, 0, 0, 0);
	is_empty(&q);
	add(&q, 1, 0, 0, 0);
	add(&q, 1, 0, 0, 0);
	takes(&q, 1, 0, 0, 0);
	add(&q, 1, 0, 0, 0);
	is_empty(&q);
}

static void movement_adds_up(void)
{
	report_queue q = empty();

	add(&q, 0, 5, -3, 1);
	add(&q, 0, 7, -4, 1);
	takes(&q, 0, 12, -7, 2);
	is_empty(&q);
}

static void clicks_keep_their_place(void)
{
	report_queue q = empty();

	add(&q, 0, 5, 0, 0);
	add(&q, 1, 6, 0, 0); /* moved, then pressed */
	add(&q, 1, 7, 0, 0);
	add(&q, 0, 0, 0, 0);
	add(&q, 0, 8, 0, 0);
	takes(&q, 0, 11, 0, 0);
	takes(&q, 1, 0, 0, 0);
	takes(&q, 1, 7, 0, 0);
	takes(&q, 0, 0, 0, 0);
	takes(&q, 0, 8, 0, 0);
	is_empty(&q);
}

static void sums_stop_at_the_limit(void)
{
	report_queue q = empty();

	add(&q, 0, 32767, -32767, 127);
	add(&q, 0, 100, -100, 100);
	takes(&q, 0, 32767, -32767, 127);
	add(&q, 0, -32767, 32767, -127);
	add(&q, 0, -100, 100, -100);
	takes(&q, 0, -32767, 32767, -127);
}

static void restarting_forgets_everything(void)
{
	report_queue q = empty();

	add(&q, 3, 9, 9, 9);
	reports_restart(&q);
	add(&q, 1, 0, 0, 0);
	takes(&q, 0, 0, 0, 0);
	takes(&q, 1, 0, 0, 0);
	is_empty(&q);
}

/* However slow the computer is, it ends up with the right buttons. As long as
 * the queue has not filled up, it also gets every change and all movement. */
static void random_runs(void)
{
	srand(1);
	for (int run = 0; run < 20000; run++) {
		report_queue q = empty();
		uint8_t buttons = 0, seen = 0;
		int x = 0, seen_x = 0, changes = 0, seen_changes = 0;
		int slow = 1 + rand() % 12;
		bool filled = false;
		report r;

		for (int step = 0; step < 100; step++) {
			int dx = rand() % 3 ? 0 : rand() % 201 - 100;

			if (rand() % 4 == 0) {
				uint8_t next = (uint8_t)(rand() % 4);

				changes += next != buttons;
				buttons = next;
			}
			x += dx;
			add(&q, buttons, dx, 0, 0);
			CHECK(q.count <= REPORTS_MAX);
			filled |= q.count == REPORTS_MAX;
			if (rand() % slow == 0 && reports_take(&q, &r)) {
				seen_changes += r.buttons != seen;
				CHECK(filled || r.buttons == seen || !r.dx);
				seen = r.buttons;
				seen_x += r.dx;
			}
		}
		while (reports_take(&q, &r)) {
			seen_changes += r.buttons != seen;
			seen = r.buttons;
			seen_x += r.dx;
		}
		CHECK(seen == buttons);
		CHECK(seen_x == x);
		CHECK(filled || seen_changes == changes);
	}
}

int main(void)
{
	nothing_new_sends_nothing();
	movement_adds_up();
	clicks_keep_their_place();
	sums_stop_at_the_limit();
	restarting_forgets_everything();
	random_runs();
	printf("Report queue: all passed\n");
	return 0;
}
