// SPDX-License-Identifier: MIT
// awake_core.h: whatever happens on battery, the time awake has an end, and so has every row of retries. kept_core.h: what no crash may take along.
static void step(void);
#define KEPT_STEP() step()
#include "../main/awake_core.h"
#include "../main/kept_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SEC 1000000ull
#define HOUR (3600 * SEC)

// ---- the memory with two copies ----
typedef struct { uint64_t a; uint32_t b[5]; uint8_t c; } thing_t;
#define THING 0x54484E47u
#define WORDS KEPT_TWICE(thing_t)
static uint64_t M[WORDS], was[WORDS];
static thing_t old, new; static bool written, there; static long looks;
static bool same(const thing_t *x, const thing_t *y) { return x->a == y->a && !memcmp(x->b, y->b, sizeof x->b) && x->c == y->c; }
// The chip stops at any moment. Between two steps nobody knows in which order the words have been written: so all that are different now, one half of them or the other, only the first or the last ones, any of them
static void step(void)
{
    if (!written) { memcpy(was, M, sizeof M); return; }
    uint32_t *is = (uint32_t *)M, *before = (uint32_t *)was; int differ[WORDS * 2], n = 0;
    for (int i = 0; i < (int)WORDS * 2; i++) if (is[i] != before[i]) differ[n++] = i;
    for (int how = 0; how < 2 * n + 12; how++) {
        uint32_t m[WORDS * 2]; memcpy(m, before, sizeof m);
        for (int i = 0; i < n; i++) if (how < n ? i <= how : how < 2 * n ? i >= how - n : how < 2 * n + 2 ? i % 2 == how % 2 : rand() & 1) m[differ[i]] = is[differ[i]];
        uint64_t copy[WORDS]; memcpy(copy, m, sizeof copy);
        thing_t got; const bool ok = kept_get(copy, THING, 7, &got, sizeof got); looks++;
        assert(ok ? same(&got, &new) || (there && same(&got, &old)) : !there);        // what was there or what was to be there, never anything else, and never nothing if there was something
    }
    memcpy(was, M, sizeof M);
}
static void two_copies(void)
{
    for (int start = 0; start < 3; start++) {    // 0: random memory, as after a failure of the supply; 1: the block of another program; 2: only one copy is in order
        srand(5 + (unsigned)start); for (size_t i = 0; i < WORDS; i++) M[i] = (uint64_t)rand() << 33 ^ (uint64_t)rand();
        thing_t x, got; memset(&x, 0, sizeof x); memset(&new, 0, sizeof new); written = there = false;
        if (start) { x.a = 99; kept_put(M, THING, start == 1 ? 8 : 7, &x, sizeof x); assert(!kept_get(M, THING, 9, &got, sizeof got) && !kept_get(M, THING + 1, 7, &got, sizeof got)); }
        if (start == 2) { M[3] ^= 4; old = x; there = true; }
        assert(kept_get(M, THING, 7, &got, sizeof got) == there);
        for (int round = 0; round < 50; round++) {
            new.a = (uint64_t)rand() * (uint64_t)rand(); new.b[round % 5] = (uint32_t)rand(); new.c = (uint8_t)round;
            memcpy(was, M, sizeof M); written = true; kept_put(M, THING, 7, &new, sizeof new); step(); written = false;
            assert(kept_get(M, THING, 7, &got, sizeof got) && same(&got, &new)); old = new; there = true;
            // One wrong bit anywhere costs nothing, not even the last word: both copies have it. One in each of them: then nobody knows it, but nobody says anything wrong
            for (size_t bit = 0; round < 3 && bit < WORDS * 64; bit++) {
                M[bit / 64] ^= 1ull << bit % 64; assert(kept_get(M, THING, 7, &got, sizeof got) && same(&got, &new));
                const size_t other = (size_t)rand() % (WORDS * 64); M[other / 64] ^= 1ull << other % 64; assert(!kept_get(M, THING, 7, &got, sizeof got) || same(&got, &new)); M[other / 64] ^= 1ull << other % 64;
                M[bit / 64] ^= 1ull << bit % 64;
            }
        }
    }
    printf("kept memory: %ld states in which a crash can leave it, none of them loses what was there\n", looks);
}

// ---- the account of the time ----
static plan_t plan(int32_t allow, uint64_t seen, uint64_t slept) { return (plan_t){ .seen_us = seen, .slept_us = slept, .allow_ms = allow, .every = PLAN_OPEN, .enough = true }; }
static void account(void)
{
    // A sleep and the time awake after it, in one start or cut into several by crashes that come at any moment: it is the same to a few milliseconds, and what was sleep never counts as time awake
    static const uint64_t SLEPT[] = { 0, 20000, 5 * SEC, 900 * SEC, HOUR, 6 * HOUR, 24 * HOUR, 40 * 24 * HOUR }; static const int32_t LEFT[] = { ALLOW_LEAST_MS, -30000, 0, 20000, 600000, ALLOW_MOST_MS };
    for (int i = 0; i < 8; i++) for (int k = 0; k < 6; k++) for (int cut = 0; cut < 20; cut++) for (int timer = 0; timer < 2; timer++) {
        const uint64_t from = 77 * HOUR, before = 5 * HOUR; plan_t p = plan(LEFT[k], from, before); p.wake_us = from + SLEPT[i] + (timer ? 0 : 40 * HOUR);
        uint64_t now = from + SLEPT[i], awake = 0;
        int64_t want = LEFT[k] + (int64_t)(SLEPT[i] / 12000); if (want > ALLOW_MOST_MS) want = ALLOW_MOST_MS;
        for (int part = 0; part <= cut; part++) { const uint64_t us = 1000 * (uint64_t)(rand() % 200); now += us; awake += us; plan_settle(&p, now, before + SLEPT[i], false); assert(plan_check(&p, now)); }
        want -= (int64_t)awake / 1000; if (want < ALLOW_LEAST_MS) want = ALLOW_LEAST_MS;
        const int32_t first = timer && SLEPT[i] && want < ALLOW_NEED_MS ? ALLOW_NEED_MS : (int32_t)want;
        assert(p.allow_ms <= first && p.allow_ms >= (timer ? want : first) - 25 && p.enough == !SLEPT[i] && p.slept_us == before + SLEPT[i] && p.seen_us == now);
        if (!cut && timer && SLEPT[i]) assert(p.allow_ms >= ALLOW_NEED_MS);          // a start by the timer has the time for one picture, whoever says that it was the timer
    }
    plan_t p = plan(ALLOW_MOST_MS, HOUR, 0); plan_settle(&p, 9 * HOUR, 0, false); assert(p.allow_ms == ALLOW_MOST_MS - AWAKE_GAP_MS && p.enough);      // awake for longer than the last watchdog allows: that cannot have been
    p = plan(-5000, HOUR, 7); plan_settle(&p, HOUR + 5000, 7, true); assert(p.allow_ms == ALLOW_NEED_MS);
    p = plan(5000, HOUR, HOUR); plan_settle(&p, 2 * HOUR, 0, false); assert(p.slept_us == 0 && p.allow_ms < 5000);                              // the sum has begun anew: nothing of that is sleep
    p = plan(5000, HOUR, 0); plan_settle(&p, SEC, 30 * SEC, false); assert(p.allow_ms == 5000 && p.seen_us == HOUR && plan_check(&p, SEC));                 // the clock as well: nothing is taken, and nothing is given
    p = plan_unknown(HOUR, 5, true); assert(p.allow_ms == ALLOW_MOST_MS && p.every == PLAN_OPEN && !p.due_us && p.slept_us == 5 && plan_check(&p, HOUR));
    p = plan_unknown(HOUR, 5, false); assert(p.allow_ms == ALLOW_LOST_MS && p.allow_ms >= 20 * ALLOW_NEED_MS && p.allow_ms <= ALLOW_MOST_MS / 3 && p.every == PLAN_OPEN && !p.again_us);
}

// ---- after a row of crashes ----
static void after_crashes(void)
{
    for (unsigned n = 0; n < GUARD_LIMIT; n++) { plan_t p = plan(0, HOUR, 0); row_look(&p, HOUR, n, true); assert(!p.again_us && !row_due(&p, 1000 * HOUR)); }
    // The reason stays: after 15 minutes, 1 hour, 6 hours, then once a day
    plan_t p = plan(0, HOUR, 0); uint64_t now = HOUR; unsigned crashes = GUARD_LIMIT; int week = 0;
    static const uint64_t PAUSE[] = { 900 * SEC, HOUR, 6 * HOUR, 24 * HOUR, 24 * HOUR };
    for (int i = 0; i < 300; i++, crashes += crashes < 255) {
        row_look(&p, now, crashes, true); const uint64_t next = p.again_us; assert(next == now + PAUSE[i < 4 ? i : 4]);
        for (int look = 0; look < 5; look++) { row_look(&p, now + (uint64_t)look * SEC, crashes, look % 2); assert(p.again_us == next); }      // looking moves nothing
        assert(!row_due(&p, next - SEC) && row_due(&p, next - 1000) && row_due(&p, next + HOUR));
        now = next; row_try(&p, now); week += now < 169 * HOUR; assert(!row_due(&p, now + 800 * SEC) && p.again == (i < 254 ? i + 1 : 255));            // written down before it begins
    }
    assert(week == 9);
    row_over(&p); assert(!p.again_us && !p.again); row_look(&p, now, GUARD_LIMIT, true); assert(p.again_us == now + 900 * SEC);
    // Each try takes the memory along, and only the settings still know how many crashes there were: later and later all the same
    for (unsigned first = GUARD_LIMIT; first <= GUARD_DEAD_USB; first += first < GUARD_DEAD ? 4 : 8) {
        int tries = 0; crashes = first; now = 0;
        for (; now < 168 * HOUR; tries++, crashes++) { p = plan_unknown(now, 0, false); row_look(&p, now, crashes, false); assert(p.again_us >= now + HOUR && p.again_us <= now + 24 * HOUR); now = p.again_us; }
        assert(tries <= 15);
    }
    // ... and if each of them ends in a failure of the supply, after which the count begins anew as well: once an hour, not once every quarter of an hour
    p = plan_unknown(SEC, 0, true); row_look(&p, 2 * SEC, GUARD_LIMIT, true); assert(p.again_us == 2 * SEC + HOUR);
    // The clock begins anew: the distance stays
    p = plan(0, 50 * HOUR, 0); row_look(&p, 50 * HOUR, 9, true); assert(plan_check(&p, SEC) && p.again_us == 901 * SEC); p.again_us = 60 * HOUR; assert(!plan_check(&p, SEC));
}

int main(void)
{
    two_copies(); account(); after_crashes();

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
    enum { START = 45 };                         // what the shortest start takes: 30 ms until our program begins (measured), and the way into the sleep
    for (int pause = 0; pause < 200; pause += 7) for (int late = 0; late <= 76000; late += 19000) {
        int32_t left = ALLOW_MOST_MS; uint64_t t = 0, awake = 0, days = 864000000ull;
        while (t < days) {
            left = allow_after_sleep(left, (uint64_t)pause * 1000); t += (uint64_t)pause;
            uint32_t use = START + (left < ALLOW_NEED_MS ? 25 : (uint32_t)(left < 600000 ? left : 600000) + (uint32_t)late);       // refused; or awake until it is used up, and a bit longer
            left = allow_after_waking(left, use * 1000ull); t += use; awake += use;
            if (use == START + 25) { t += 5000 + START; awake += START; left = allow_after_waking(allow_after_sleep(left, 5000000), START * 1000); }      // then it rests for five seconds
        }
        assert(awake <= ALLOW_MOST_MS + days / ALLOW_GROWS + 76000);
    }
    // ... also if every press ends in a start that hangs, until the last watchdog comes
    { int32_t left = ALLOW_MOST_MS; uint64_t awake = 0; for (int hour = 0; hour < 240; hour++) if ((left = allow_after_sleep(left, 3600000000ull)) >= ALLOW_NEED_MS) { left = allow_after_waking(left, AWAKE_END_MS * 1000ull); awake += AWAKE_END_MS; }
      assert(awake <= ALLOW_MOST_MS + 864000000ull / ALLOW_GROWS + AWAKE_END_MS); }
    assert(allow_after_sleep(ALLOW_LEAST_MS, UINT64_MAX) == ALLOW_MOST_MS && allow_after_sleep(ALLOW_MOST_MS, 0) == ALLOW_MOST_MS && allow_after_sleep(1000, 12000 * 1000) == 2000 && allow_after_waking(5, 1000000) == -995 && allow_after_waking(5, UINT64_MAX) == ALLOW_LEAST_MS && allow_after_waking(ALLOW_LEAST_MS, 0) == ALLOW_LEAST_MS);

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
    // A panel that hangs: tried again after 15 minutes and 1 hour. The planned changes do not drive it, nor does anything here from the third time on: then it has a time of its own (draw_again)
    uint8_t tries = 0; uint64_t day = 86400 * 1000000ull, due = 3600 * 1000000ull, wakes[4];
    for (int n = 1; n <= 4; n++) {
        c = come_back(&(unfinished_t){ .screen = true, .failed = true, .stuck = (uint8_t)n, .tries = tries });
        tries = c.tries; wakes[n - 1] = wake_time(0, due, c); assert(c.only);
    }
    assert(wakes[0] == 900 * 1000000ull && wakes[1] == 3600 * 1000000ull && !wakes[2] && !wakes[3]);
    assert(!draw_again(0, day, 0) && !draw_again(day + due, day, SHOW_STUCK_MAX - 1));         // (a drawing has succeeded, or there have been only two)
    uint64_t next = 0, clock = day;
    for (unsigned n = SHOW_STUCK_MAX; n < 600; n++) {                                           // after 6 hours, then once a day, however many it have been: the count ends at 255. It stays until its time is over
        const uint8_t stuck = (uint8_t)(n < 255 ? n : 255); next = draw_again(next, clock, stuck); assert(next == clock + (n == SHOW_STUCK_MAX ? day / 4 : day)); assert(draw_again(next, clock + due, stuck) == next && draw_again(next, next - 1, 255) == next); clock = next;
    }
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
    p = q; p.draw_us = day + due; assert(plan_check(&p, 1000) && p.draw_us == 1000 + due); p.draw_us = p.seen_us - 5; assert(plan_check(&p, 500) && p.draw_us == 500); p.draw_us = 30 * day; assert(!plan_check(&p, 600));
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
