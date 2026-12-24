// SPDX-License-Identifier: MIT
// awake_core.h: whatever happens on battery, the time awake has an end, and so has every row of retries.
#include "../main/awake_core.h"
#include "../main/kept_core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    // Every combination of reasons, for 20 minutes without a computer. A drawing and its record are left out: they end by themselves (display.c, AWAKE_RECORD_MS)
    for (int k = 0; k < 16; k++) {
        bool expected = k & 1, button = k & 2, to_draw = k & 4, presses = k & 8;
        uint32_t asleep = 0;
        for (uint32_t t = 0; t < 1200000 && !asleep; t += 20) {
            awake_t a = { .now = t, .press = presses ? t : 0, .expected = expected, .button = button, .to_draw = to_draw };
            if (awake_why(&a) == SLEEP_NOW) asleep = t + 1;
        }
        assert(asleep && asleep <= (presses ? AWAKE_MOST_MS : AWAKE_QUIET_MS) + 1);
        assert(asleep == 1 || expected || button || to_draw);                    // without a reason: at once
    }
    awake_t busy = { .now = 5000000, .spent = true, .expected = true, .button = true, .to_draw = true };
    assert(awake_why(&busy) == SLEEP_NOW);
    busy.drawing = true; assert(awake_why(&busy) == AWAKE_DRAWING); busy.drawing = false;       // never in the middle of a refresh
    busy.here = true; assert(awake_why(&busy) == AWAKE_COMPUTER && !awake_over(&busy));

    // The allowance: whoever presses the button however often, over ten days the frame is awake for half an hour and a twelfth of the time at most. That includes the
    // starts themselves, and pictures that were begun with the last bit of it (up to 76 s, see display.h)
    for (int pause = 0; pause < 200; pause += 7) for (int late = 0; late <= 76000; late += 19000) {
        int32_t left = ALLOW_MOST_MS; uint64_t t = 0, awake = 0, days = 864000000ull;
        while (t < days) {
            left = allow_after_sleep(left, (uint64_t)pause * 1000, false); t += (uint64_t)pause;
            uint32_t use = left < ALLOW_NEED_MS ? 25 : (uint32_t)(left < 600000 ? left : 600000) + (uint32_t)late;       // refused; or awake until it is used up, and a bit longer
            left = allow_after_waking(left, use * 1000ull); t += use + ALLOW_START_MS; awake += use + ALLOW_START_MS;
            if (use == 25) { t += 5000 + ALLOW_START_MS; awake += ALLOW_START_MS; left = allow_after_sleep(left, 5000000, false); }      // then it rests for five seconds
        }
        assert(awake <= ALLOW_MOST_MS + days / ALLOW_GROWS + 76000);
    }
    // ... also if every press ends in a start that hangs, until the last watchdog comes
    { int32_t left = ALLOW_MOST_MS; uint64_t awake = 0; for (int hour = 0; hour < 240; hour++) if ((left = allow_after_sleep(left, 3600000000ull, false)) >= ALLOW_NEED_MS) { left = allow_after_waking(left, AWAKE_END_MS * 1000ull); awake += AWAKE_END_MS; }
      assert(awake <= ALLOW_MOST_MS + 864000000ull / ALLOW_GROWS + AWAKE_END_MS); }
    assert(allow_after_sleep(0, 0, true) == ALLOW_NEED_MS && allow_after_sleep(-50000, 0, true) == ALLOW_NEED_MS && allow_after_sleep(1000, 0, false) == 1000 - ALLOW_START_MS);     // a planned change always has the time for one picture
    assert(allow_after_sleep(ALLOW_MOST_MS, UINT64_MAX / 2, false) == ALLOW_MOST_MS && allow_after_waking(5, 1000000) == -995 && allow_after_waking(5, UINT64_MAX) == ALLOW_LEAST_MS && allow_after_waking(ALLOW_LEAST_MS, 0) == ALLOW_LEAST_MS);

    // Coming back. Nothing to do: no alarm at all, only the planned change
    comeback_t c = come_back(&(unfinished_t){ 0 });
    assert(!c.retry_s && !c.only && !c.tries && wake_time(1000, 5000, c) == 5000 && wake_time(1000, 0, c) == 0);
    // Every row of failures gets slower: after the third time once a day at most. Settings and the list of photos are looked at once an hour: that costs next to nothing
    for (int k = 1; k < 8; k++) {
        unfinished_t u = { .unread = k & 1, .screen = k & 2, .erase = k & 4, .failed = k & 2 };
        uint64_t t = 0; int starts = 0;
        for (; t < 30 * 86400 && starts < 100; starts++) { c = come_back(&u); u.tries = c.tries; assert(c.retry_s >= 900); t += c.retry_s; }
        assert(starts <= (u.unread ? 100 : 34) && (!u.unread || c.retry_s == READ_AGAIN_S));
    }
    // A panel that hangs: tried again after 15 minutes and 1 hour, then only on request. The planned changes do not drive it either
    uint8_t tries = 0; uint64_t day = 86400 * 1000000ull, due = 3600 * 1000000ull, wakes[4];
    for (int n = 1; n <= 4; n++) {
        c = come_back(&(unfinished_t){ .screen = true, .failed = true, .stuck = (uint8_t)n, .tries = tries });
        tries = c.tries; wakes[n - 1] = wake_time(0, due, c); assert(c.only);
    }
    assert(wakes[0] == 900 * 1000000ull && wakes[1] == 3600 * 1000000ull && !wakes[2] && !wakes[3]);
    // ... also when the count of tries was lost with the power
    c = come_back(&(unfinished_t){ .screen = true, .failed = true, .cut_off = 4 }); assert(c.retry_s == 86400);
    // The settings cannot be read as well: that is looked after without driving the panel
    c = come_back(&(unfinished_t){ .unread = true, .screen = true, .failed = true, .stuck = 9, .tries = 200 }); assert(c.retry_s == READ_AGAIN_S && c.only);
    c = come_back(&(unfinished_t){ .screen = true, .tries = 255 }); assert(c.tries == 255 && c.retry_s == 86400);
    // Erasing goes on soon as long as it gets anywhere
    c = come_back(&(unfinished_t){ .erase = true, .progress = true, .tries = 7 }); assert(c.retry_s == ERASE_AGAIN_S && !c.tries && !c.only);
    assert(wake_time(0, due, c) == ERASE_AGAIN_S * 1000000ull && wake_time(0, 60 * 1000000ull, c) == 60 * 1000000ull);

    // What outlives a restart: a clock that begins anew keeps the distances
    plan_t p = { .seen_us = day, .due_us = day + due, .wake_us = day + 900 * 1000000ull, .made_us = (int64_t)day - 60 * 1000000, .allow_ms = 5 }, q = p;
    assert(plan_check(&p, day + 5) && p.due_us == q.due_us && p.made_us == q.made_us && p.seen_us == day + 5);
    p = q; assert(plan_check(&p, 1000) && p.due_us == 1000 + due && p.wake_us == 1000 + 900 * 1000000ull && p.made_us == 1000 - 60 * 1000000);
    p = q; p.made_us = 0; assert(plan_check(&p, 1000) && !p.made_us); p.made_us = 2000; assert(!plan_check(&p, 1500));        // no change so far; one in the future
    p = q; p.due_us = day - 5; assert(plan_check(&p, 1000) && p.due_us == 1000);              // overdue stays due
    p = q; p.due_us = day + 30 * day; assert(!plan_check(&p, day));                           // senseless: planned anew
    p = q; p.allow_ms = ALLOW_MOST_MS + 1; assert(!plan_check(&p, day)); p.allow_ms = ALLOW_LEAST_MS - 1; assert(!plan_check(&p, day)); p.allow_ms = ALLOW_LEAST_MS; assert(plan_check(&p, day));
    // ... and one wrong bit anywhere in it is noticed
    struct { uint32_t magic; plan_t plan; uint32_t check; } k;
    memset(&k, 0, sizeof k); k.plan = q; KEPT_SEAL(k, 0x1234); assert(KEPT_OK(k, 0x1234) && !KEPT_OK(k, 0x1235));
    for (size_t bit = 0; bit < sizeof k * 8; bit++) {
        if (bit / 8 >= offsetof(__typeof__(k), check) + 4) break;
        ((uint8_t *)&k)[bit / 8] ^= (uint8_t)(1 << bit % 8); assert(!KEPT_OK(k, 0x1234)); ((uint8_t *)&k)[bit / 8] ^= (uint8_t)(1 << bit % 8);
    }
    puts("awake: every waking period and every row of retries has an end");
}
