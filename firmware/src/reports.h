/* SPDX-License-Identifier: MIT */
/*
 * Mouse reports waiting for the computer to collect them.
 *
 * The computer may be slow to ask. Movement then adds up, and button changes
 * wait in order, so no click is lost and none lands in the wrong place.
 */
#ifndef REPORTS_H
#define REPORTS_H

#include <stdbool.h>
#include <stdint.h>

#define REPORTS_MAX 16

typedef struct {
	uint8_t buttons;
	int8_t scroll;
	int16_t dx, dy;
} report;

typedef struct {
	report waiting[REPORTS_MAX];
	int count;
	uint8_t buttons; /* as of the newest report */
} report_queue;

/* Empties the queue, then tells the computer that every button is up. */
void reports_restart(report_queue *queue);
void reports_add(report_queue *queue, const report *next);
bool reports_take(report_queue *queue, report *out);

#endif
