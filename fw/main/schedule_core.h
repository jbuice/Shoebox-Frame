// SPDX-License-Identifier: MIT
// When does the picture change by itself? No hardware access (host tested).
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define DAILY_S      86400u
#define CLOCK_MIN_S  1735689600LL      // 2025-01-01: anything earlier means the clock was never set
#define TZ_CHANGES   8                 // daylight saving changes kept: four years without a computer

// Off, every 1, 2, 4, 6 hours, daily. Nothing else.
static inline bool interval_ok(unsigned long s)
{
    return s == 0 || s == 3600 || s == 7200 || s == 14400 || s == 21600 || s == DAILY_S;
}

// Local time as told by the computer: minutes east of UTC now, and after each of the next daylight saving changes.
typedef struct { uint32_t at; int16_t offset_min, pad; } tz_change_t;     // at: UTC seconds, 0 = no change known
typedef struct {
    int16_t offset_min, offset_after_min;
    uint32_t change_at;                      // the first change
    tz_change_t more[TZ_CHANGES - 1];        // the following ones, in order (settings of version 1.0 end before this)
} local_time_t;

static inline bool tz_offset_ok(int m) { return m >= -900 && m <= 900; }
static inline bool local_time_ok(const local_time_t *z)
{
    if (!tz_offset_ok(z->offset_min) || !tz_offset_ok(z->offset_after_min)) return false;
    uint32_t last = z->change_at;
    for (int i = 0; i < TZ_CHANGES - 1; i++) {
        if (!z->more[i].at) { last = UINT32_MAX; continue; }              // after the end of the list nothing may follow
        if (!last || z->more[i].at <= last || !tz_offset_ok(z->more[i].offset_min)) return false;
        last = z->more[i].at;
    }
    return true;
}
static inline int32_t local_offset_s(const local_time_t *z, int64_t utc)
{
    int m = z->offset_min;
    if (z->change_at && utc >= z->change_at) m = z->offset_after_min;
    for (int i = 0; i < TZ_CHANGES - 1; i++) if (z->more[i].at && utc >= z->more[i].at) m = z->more[i].offset_min;
    return 60 * m;
}

// The moment (UTC) at which a clock on the wall shows `min` minutes after midnight on the local day `day` (days since
// 1970). When the clocks are put back and the time comes twice: the first one. When they are put forward and it does not
// come at all: as if they had not been, that is up to an hour later on the new clock.
static inline int64_t daily_moment(const local_time_t *z, int64_t day, int min)
{
    int64_t wall = day * DAILY_S + min * 60, best = 0, later = 0;
    for (int h = -30; h <= 30; h++) {                  // every offset in force around that day
        int32_t off = local_offset_s(z, wall + h * 3600);
        int64_t u = wall - off;
        if (local_offset_s(z, u) == off && (!best || u < best)) best = u;
        if (!later || u > later) later = u;
    }
    return best ? best : later;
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
        int64_t day = (utc + local_offset_s(z, utc)) / DAILY_S;
        for (int k = -1; k <= 3; k++) {
            int64_t u = daily_moment(z, day + k, daily_min);
            if (u > utc) return now_us + (uint64_t)(u - utc) * 1000000;
        }
        return now_us + DAILY_S * 1000000ull;          // cannot happen
    }
    uint64_t step = interval_s * 1000000ull;
    if (!prev_us) return now_us + step;
    if (prev_us > now_us) return prev_us + (prev_us - now_us < 60 * 1000000ull ? step : 0);   // fired a moment early
    return prev_us + ((now_us - prev_us) / step + 1) * step;
}
