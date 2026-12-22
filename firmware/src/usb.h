/* SPDX-License-Identifier: MIT */
/* An ordinary two-button USB mouse with a wheel. */
#ifndef USB_H
#define USB_H

#include <stdbool.h>

#include "powerfinger.h"

int usb_start(void);

/* Call once every millisecond, before usb_send(). Returns false while USB is
 * disconnected or asleep, and at least once after any interruption. */
bool usb_awake(void);

/* Then call this with what the core returned. It never waits. */
void usb_send(const pf_output *out);

#endif
