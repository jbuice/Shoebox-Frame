// SPDX-License-Identifier: MIT
// Clock correction for deep sleep. No hardware access (host tested).
//
// In deep sleep only the chip's internal slow oscillator runs. ESP-IDF measures it just before the chip falls asleep, while
// the chip is still warm, and uses that value for the whole sleep; asleep and cold the oscillator runs about 0.5 % faster.
// So it is measured again right after the wake-up, still cold, and the difference is put right.
// "cal": microseconds per tick, fixed point with 19 fractional bits, as in ESP-IDF.
#pragma once
#include <stdbool.h>
#include <stdint.h>

static inline bool cal_sane(uint32_t used, uint32_t cold)   // more than 5 % apart: a measurement went wrong
{
    return used && cold && (used > cold ? used - cold : cold - used) < used / 20;
}
// What has to be added to the clock after `ticks` of sleep counted with `used` instead of `cold`.
static inline int64_t slept_fix_us(uint64_t ticks, uint32_t used, uint32_t cold)
{
    if (!cal_sane(used, cold)) return 0;
    int64_t d = (int64_t)cold - used, whole = (int64_t)(ticks >> 19), rest = (int64_t)(ticks & 0x7FFFF);
    return whole * d + rest * d / (1 << 19);
}
// Timer value to ask for, so that the chip sleeps for `us` although `used` is applied to it.
static inline uint64_t timer_request_us(uint64_t us, uint32_t used, uint32_t cold)
{
    if (!cal_sane(used, cold)) return us;
    return us / cold * used + us % cold * used / cold;
}
