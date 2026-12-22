// SPDX-License-Identifier: MIT
// When does the picture change by itself? No hardware access (host tested).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define DAILY_S      86400u
#define CLOCK_MIN_S  1735689600LL      // 2025-01-01: anything earlier means the clock was never set

// Off, every 1, 2, 4, 6 hours, daily. Nothing else.
static inline bool interval_ok(unsigned long s)
{
    return s == 0 || s == 3600 || s == 7200 || s == 14400 || s == 21600 || s == DAILY_S;
}

// Local time as told by the computer: minutes east of UTC now, and after the next daylight saving change.
typedef struct {
    int16_t offset_min, offset_after_min;
    uint32_t change_at;                // UTC seconds, 0 = no change known
} local_time_t;

static inline bool local_time_ok(const local_time_t *z)
{
    return z->offset_min >= -900 && z->offset_min <= 900 && z->offset_after_min >= -900 && z->offset_after_min <= 900;
}
static inline int32_t local_offset_s(const local_time_t *z, int64_t utc)
{
    return 60 * (z->change_at && utc >= z->change_at ? z->offset_after_min : z->offset_min);
}

// now_us: clock that runs through deep sleep. prev_us: the last planned change (0 = none, start afresh); the plan keeps
// its rhythm whatever else happens, for example photos chosen with the button. utc: seconds, < CLOCK_MIN_S = unknown.
// Returns the time of the next change on the now_us clock, 0 = never.
static inline uint64_t next_change(uint64_t now_us, uint64_t prev_us, uint32_t interval_s, uint16_t daily_min,
                                   int64_t utc, const local_time_t *z)
{
    if (!interval_s) return 0;
    if (interval_s == DAILY_S && utc >= CLOCK_MIN_S) {
        // A timer that fires a moment early must not lead to a second change at the planned time.
        if (prev_us > now_us && prev_us - now_us < 1800 * 1000000ull) { utc += (int64_t)((prev_us - now_us) / 1000000) + 1; now_us = prev_us; }
        int32_t off = local_offset_s(z, utc);
        int64_t wait = daily_min * 60 - (utc + off) % DAILY_S;
        if (wait <= 0) wait += DAILY_S;
        int64_t shifted = wait - (local_offset_s(z, utc + wait) - off);      // daylight saving starts or ends before that
        if (shifted > 0) wait = shifted;
        return now_us + (uint64_t)wait * 1000000;
    }
    uint64_t step = interval_s * 1000000ull;
    if (!prev_us) return now_us + step;
    if (prev_us > now_us) return prev_us + (prev_us - now_us < 60 * 1000000ull ? step : 0);   // fired a moment early
    return prev_us + ((now_us - prev_us) / step + 1) * step;
}
