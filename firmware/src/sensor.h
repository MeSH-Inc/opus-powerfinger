/* SPDX-License-Identifier: MIT */
/* The PMW3610 motion sensor. */
#ifndef SENSOR_H
#define SENSOR_H

#include <stdbool.h>
#include <stdint.h>

/* Starts or restarts the sensor. It takes about 75 ms, in the background. */
void sensor_start(void);

/*
 * Call every millisecond. Returns true while the sensor works, with the counts
 * since the last call: +x is right, +y is towards the person.
 */
bool sensor_read(int16_t *dx, int16_t *dy);

#endif
