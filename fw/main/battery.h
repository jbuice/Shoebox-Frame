// SPDX-License-Identifier: MIT
#pragma once
// Battery voltage in mV (the last good reading), or -1. The pin is shared with the button, so only input.c calls
// battery_measure, and only while the button is up.
int battery_measure(void);
int battery_mv(void);
