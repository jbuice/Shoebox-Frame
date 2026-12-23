// SPDX-License-Identifier: MIT
#pragma once
// Battery voltage in mV, or -1 = unknown. The pin is shared with the button, so only input.c calls battery_measure, and only
// while the button is up. Everybody else: battery_mv (at most 90 s old, for display) or input_battery_now (before a refresh).
int battery_measure(void);
int battery_mv(void);
