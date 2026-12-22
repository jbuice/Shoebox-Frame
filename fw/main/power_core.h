// SPDX-License-Identifier: MIT
// Battery rules, no hardware access (host tested).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define BATT_LOW_MV      3500   // draw the low-battery mark
#define BATT_CRITICAL_MV 3350   // no picture change below this
#define BATT_RESUME_MV   3450   // picture changes again from here on
#define BATT_CUT_OFF_MV  3700   // needed after refreshes that were cut off by a power dip

// Typical single-cell Li-Po curve, resting voltage.
static inline int batt_percent(int mv)
{
    static const int16_t C[][2] = { { 3300, 0 }, { 3500, 4 }, { 3600, 8 }, { 3680, 14 }, { 3740, 22 }, { 3770, 32 }, { 3790, 42 },
                                    { 3820, 52 }, { 3870, 62 }, { 3920, 71 }, { 3980, 80 }, { 4060, 90 }, { 4160, 100 } };
    if (mv < 0) return -1;
    if (mv <= C[0][0]) return 0;
    for (unsigned i = 1; i < sizeof C / sizeof C[0]; i++)
        if (mv <= C[i][0]) return C[i - 1][1] + (mv - C[i - 1][0]) * (C[i][1] - C[i - 1][1]) / (C[i][0] - C[i - 1][0]);
    return 100;
}

// May the panel be refreshed? locked carries the hysteresis from one call to the next.
// mv < 0 means "could not measure" (button held): allowed unless already locked.
static inline bool power_may_refresh(int mv, bool usb_host, uint8_t cut_off, bool *locked)
{
    if (usb_host) { *locked = false; return true; }
    if (mv < 0) return !*locked;
    int need = *locked ? BATT_RESUME_MV : BATT_CRITICAL_MV;
    if (cut_off >= 2 && need < BATT_CUT_OFF_MV) need = BATT_CUT_OFF_MV;
    *locked = mv < need;
    return !*locked;
}
