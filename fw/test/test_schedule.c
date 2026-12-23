// SPDX-License-Identifier: MIT
#include "../main/schedule_core.h"
#include <assert.h>
#include <stdio.h>
#define S 1000000ull
#define H (3600 * S)

int main(void)
{
    // exactly these choices
    int n = 0;
    for (unsigned long s = 0; s <= 40 * 86400ul; s++) n += interval_ok(s);
    assert(n == 6 && interval_ok(0) && interval_ok(3600) && interval_ok(7200) && interval_ok(14400) && interval_ok(21600) && interval_ok(86400));

    local_time_t z = { .offset_min = 60 };
    assert(next_change(5 * H, 0, 0, 480, 0, &z) == 0);                        // off
    assert(next_change(5 * H, 0, 7200, 480, 0, &z) == 7 * H);                 // fresh start
    assert(next_change(7 * H, 7 * H, 7200, 480, 0, &z) == 9 * H);             // after firing
    assert(next_change(7 * H + 20 * S, 7 * H, 7200, 480, 0, &z) == 9 * H);    // a late change does not shift the rhythm
    assert(next_change(7 * H - 2 * S, 7 * H, 7200, 480, 0, &z) == 9 * H);     // an early timer does not change twice
    assert(next_change(30 * H + 1, 7 * H, 7200, 480, 0, &z) == 31 * H);       // long pause: next point of the rhythm
    assert(next_change(5 * H, 0, 86400, 480, 1000, &z) == 29 * H);            // daily with unknown clock: every 24 hours

    const int64_t day = 1767225600;                                           // 2026-01-01 00:00 UTC
    // 06:59:00 UTC = 07:59 local, change at 08:00
    assert(next_change(5 * H, 0, 86400, 480, day + 7 * 3600 - 60, &z) == 5 * H + 60 * S);
    assert(next_change(5 * H, 0, 86400, 480, day + 7 * 3600, &z) == 29 * H);  // exactly then: tomorrow
    assert(next_change(5 * H, 5 * H, 86400, 480, day + 7 * 3600, &z) == 29 * H);
    uint64_t e = next_change(5 * H - 300 * S, 5 * H, 86400, 480, day + 7 * 3600 - 300, &z);   // fired 5 minutes early
    assert(e >= 29 * H - 2 * S && e <= 29 * H);
    z.offset_min = -300;                                                      // west of Greenwich, local date is yesterday
    assert(next_change(0, 0, 86400, 0, day, &z) == 5 * H);                    // midnight local = 05:00 UTC
    assert(next_change(0, 0, 86400, 1439, day, &z) == 5 * H - 60 * S);
    // daylight saving: +60 to +120 at 01:00 UTC on 2026-03-29; 08:00 local moves from 07:00 to 06:00 UTC
    z = (local_time_t){ .offset_min = 60, .change_at = 1774746000, .offset_after_min = 120 };
    int64_t before = 1774746000 - 10 * 3600;                                  // 15:00 UTC the day before
    assert(next_change(0, 0, 86400, 480, before, &z) == 15 * H);              // 06:00 UTC
    assert(next_change(0, 0, 86400, 480, before + 15 * 3600, &z) == 24 * H);
    // any time of day and moment: always in the future, at most 25 hours away, and at the right local time
    for (int64_t t = before - 86400; t < before + 2 * 86400; t += 977)
        for (int m = 0; m < 1440; m += 37) {
            uint64_t w = next_change(0, 0, 86400, (uint16_t)m, t, &z) / S;
            assert(w > 0 && w <= 26 * 3600);
            int64_t u = t + (int64_t)w, l = (u + local_offset_s(&z, u)) % 86400;
            assert(l == m * 60 || (m >= 120 && m < 180 && l == m * 60 + 3600));   // 02:00-03:00 does not exist on that day: an hour later
        }

    // Three years away from any computer (Berlin, 2026-2029), one simulated day after the other: exactly one change per
    // local day and always at the right time, through gaps, repeated hours and several changes of the clocks.
    z = (local_time_t){ .offset_min = 60, .change_at = 1774746000, .offset_after_min = 120, .more = {
        { 1792890000, 60, 0 }, { 1806195600, 120, 0 }, { 1824944400, 60, 0 }, { 1837645200, 120, 0 }, { 1856394000, 60, 0 } } };
    assert(local_time_ok(&z));
    for (int m = 0; m < 1440; m += 30) {
        int64_t t = day, last = 0;
        int n2 = 0;
        while (t < day + 1090 * 86400ll) {
            t += (int64_t)(next_change(0, 0, 86400, (uint16_t)m, t, &z) / S);
            int64_t w = t + local_offset_s(&z, t);
            assert((w % 86400 == m * 60) || (m >= 120 && m < 180 && w % 86400 == m * 60 + 3600));
            assert(!last || w / 86400 == last + 1);                                // not twice when the hour repeats, no day left out
            last = w / 86400;
            n2++;
        }
        assert(n2 >= 1090);
    }
    // the first of the two 02:30 on 2026-10-25 is 00:30 UTC
    assert(next_change(0, 0, 86400, 150, 1792886400, &z) == 1800 * S);
    // lists that cannot be right
    local_time_t bad = z; bad.more[1].at = bad.more[0].at; assert(!local_time_ok(&bad));
    bad = z; bad.change_at = 0; assert(!local_time_ok(&bad));
    bad = z; bad.more[2].at = 0; assert(!local_time_ok(&bad));
    bad = z; bad.more[4].offset_min = 2000; assert(!local_time_ok(&bad));
    bad = (local_time_t){ .offset_min = 330 }; assert(local_time_ok(&bad));
    puts("schedule ok");
}
