// SPDX-License-Identifier: MIT
#pragma once
// Battery voltage in mV (the last good reading), or -1. The pin is shared with the button, so only input.c calls
// battery_measure, and only while the button is up.
int battery_measure(void);
int battery_mv(void);
// Bench only: which spare pins are connected to anything? Prints JSON through add().
void board_pin_report(void (*add)(const char *fmt, ...));
