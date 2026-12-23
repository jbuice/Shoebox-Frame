// SPDX-License-Identifier: MIT
#include "../main/clock_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#define DAY 86400000000ull

int main(void)
{
    const uint32_t cold = 3850000, warm = 3869250;                       // 136 kHz, 0.5 % apart
    for (uint64_t us = 2000000; us < 40 * DAY; us = us * 3 + 7) {
        uint64_t ticks = (uint64_t)((__uint128_t)us << 19) / cold;       // what the oscillator really does in that time
        int64_t counted = (int64_t)((__uint128_t)ticks * warm >> 19);
        assert(counted > (int64_t)us + (int64_t)(us / 250));             // uncorrected: more than 0.4 % ahead
        assert(llabs(counted + slept_fix_us(ticks, warm, cold) - (int64_t)us) < 20);
        uint64_t asked = timer_request_us(us, warm, cold), slept = (uint64_t)(((__uint128_t)asked << 19) / warm * cold >> 19);
        assert(llabs((int64_t)slept - (int64_t)us) < 20);
    }
    assert(slept_fix_us(1000000, cold, warm) > 0 && slept_fix_us(1000000, cold, cold) == 0);
    // unknown or absurd measurements change nothing
    assert(slept_fix_us(1u << 30, 0, cold) == 0 && slept_fix_us(1u << 30, cold, 0) == 0 && slept_fix_us(1u << 30, cold, cold * 2) == 0);
    assert(timer_request_us(DAY, warm, 0) == DAY && timer_request_us(DAY, 0, cold) == DAY && timer_request_us(DAY, warm, 9) == DAY);
    puts("clock ok");
    return 0;
}
