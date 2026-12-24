// SPDX-License-Identifier: MIT
#include "../main/schedule_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#define S 1000000ull
#define H (3600 * S)

static uint16_t day_;                      // the day in the plan
static int64_t made_;                      // its last change
static uint64_t fresh(uint64_t now, uint32_t every, uint16_t min, int64_t utc, const local_time_t *z) { made_ = 0; return next_change(PLAN_NEW, now, 0, made_, &day_, every, min, utc, z); }
static uint64_t after(uint64_t now, uint64_t prev, uint32_t every, uint16_t min, int64_t utc, const local_time_t *z) { made_ = (int64_t)now; return next_change(PLAN_NEXT, now, prev, made_, &day_, every, min, utc, z); }
static uint64_t clock_set(uint64_t now, uint64_t prev, uint32_t every, uint16_t min, int64_t utc, const local_time_t *z) { return next_change(PLAN_CLOCK, now, prev, made_, &day_, every, min, utc, z); }

// The frame's clock is wrong, by up to six hours, and every now and then a computer puts it right; besides, the clock that counts the plan runs up to 1 % faster or slower
// than the one that shows the time. Whatever happens: one change for each day of the calendar, none twice and none left out, and never further from its moment than the clock was wrong.
static void corrections(void)
{
    local_time_t z = { .offset_min = 60, .change_at = 1774746000, .offset_after_min = 120, .more = { { 1792890000, 60, 0 } } };
    long changes = 0, puts = 0, jumped = 0;
    for (int life = 0; life < 3000; life++) {
        srand((unsigned)life);
        const uint16_t min = (uint16_t)(rand() % 1440); const double rate = 1 + (rand() % 20001 - 10000) / 1e6;
        double t = 1774746000 - 10 * 86400 - rand() % 86400, now = 1e6, wrong = 0;      // t: the true time; now: seconds on the plan's clock; wrong: the shown time is t + wrong
        day_ = 0; uint64_t due = fresh((uint64_t)(now * 1e6), 86400, min, (int64_t)t, &z); int last = 0;
        for (int step = 0; step < 60; step++) {
            double wait = (double)due / 1e6 - now, visit = rand() % 3 ? 1e9 : rand() % 100000 / rate;
            if (wait < 0) wait = 0;
            assert(due && day_ && wait < 31.1 * 3600 && (!last || day_ == last + 1 || day_ == last));
            if (visit < wait / rate) {                                                  // a computer comes first
                t += visit; now += visit * rate; const double new_ = rand() % 4 ? 0 : rand() % 21000 - 10500;      // ... whose own clock may be wrong as well
                due = clock_set((uint64_t)(now * 1e6), due, 86400, min, (int64_t)(t + new_), &z);
                puts++; jumped += due <= (uint64_t)(now * 1e6); wrong = new_; assert(day_ && (!last || day_ == last + 1)); continue;
            }
            t += wait / rate; now += wait;                                               // the change for the day in the plan
            const double off = t - (double)daily_moment(&z, day_, min); assert(off > -21600 - 1000 && off < 21600 + 1000);
            assert(!last || day_ == last + 1); last = day_; changes++;
            due = after((uint64_t)(now * 1e6), due, 86400, min, (int64_t)(t + wrong), &z); assert(day_ == last + 1);
            if (rand() % 3 == 0) { wrong += rand() % 1201 - 600; if (wrong > 10500) wrong = 10500; if (wrong < -10500) wrong = -10500; }
        }
    }
    printf("daily: %ld changes, the clock put right %ld times (%ld times over the moment of a change): one for each day, none twice\n", changes, puts, jumped);
}

// The battery was empty: the frame does not know the time, and changes its picture every 24 hours from then on. Some days later, or on the same day, a computer tells it.
// From then on every day has its change at the chosen time. The day on which that happens has one, too: the one that it has had already, or the one at the chosen time if
// that is still to come. Never both.
static void reconnects(void)
{
    local_time_t z = { .offset_min = 60, .change_at = 1774746000, .offset_after_min = 120, .more = { { 1792890000, 60, 0 } } };
    long had = 0, comes = 0, gone = 0, longest = 0;
    for (int life = 0; life < 200000; life++) {
        srand((unsigned)life); z.offset_min = life % 3 ? 60 : (int16_t)(15 * (rand() % 97 - 48)); z.offset_after_min = (int16_t)(z.offset_min + 60); z.more[0].offset_min = z.offset_min;
        const uint16_t min = (uint16_t)(rand() % 1440); const double rate = 1 + (rand() % 20001 - 10000) / 1e6; const int days = rand() % 4;
        double t = (rand() % 2 ? 1774746000 : 1792890000) - rand() % (5 * 86400), now = 1e6;            // t: the true time; now: seconds on the plan's clock
        uint64_t due = fresh((uint64_t)(now * 1e6), 86400, min, (int64_t)now, &z); int64_t last = 0;
#define DAY_OF(u) (((int64_t)(u) + local_offset_s(&z, (int64_t)(u))) / 86400)
        for (int i = 0; i < days; i++) { t += ((double)due / 1e6 - now) / rate; now = (double)due / 1e6; due = after(due, due, 86400, min, (int64_t)now, &z); last = DAY_OF(t); assert(!day_); }
        const double visit = rand() % 86000; t += visit; now += visit * rate;
        if (days && DAY_OF(t - visit - 900) != DAY_OF(t - visit + 900)) continue;                         // the clock of the plan cannot tell on which side of midnight that was
        due = clock_set((uint64_t)(now * 1e6), due, 86400, min, (int64_t)t, &z);
        const int64_t today = DAY_OF(t), moment = daily_moment(&z, today, min), wait = (int64_t)(due / S) - (int64_t)now;
        const int64_t want = last == today ? today + 1 : moment > (int64_t)t ? today : today + 1;
        if (day_ != want) { printf("day %d after the battery was charged, minute %d of the day, change at minute %d, %s: the next one is planned for %s\n", days, (int)((int64_t)t + local_offset_s(&z, (int64_t)t)) % 86400 / 60, min,
                                   last == today ? "today has had one" : "today has had none", day_ == today ? "today" : day_ == today + 1 ? "tomorrow" : "another day"); assert(!"one change for each day"); }
        assert(llabs(wait - (daily_moment(&z, want, min) - (int64_t)t)) <= 1); if (wait > longest) longest = wait;
        if (last == today) had++; else if (want == today) comes++; else gone++;
        assert(clock_set((uint64_t)(now * 1e6), due, 86400, min, (int64_t)t, &z) / S == due / S && day_ == want);        // told twice: no difference
        if (wait < 25 * 3600) { due = after(due, due, 86400, min, (int64_t)t + wait, &z); assert(day_ == want + 1); }
    }
    assert(had > 20000 && comes > 20000 && longest > 47 * 3600 && longest * S < 50 * H);
    printf("the clock was lost, and a computer tells the time: %ld times this day had had its change, %ld times it was still to come, %ld times the chosen time had gone by\n", had, comes, gone);
}

int main(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    // exactly these choices
    int n = 0;
    for (unsigned long s = 0; s <= 40 * 86400ul; s++) n += interval_ok(s);
    assert(n == 6 && interval_ok(0) && interval_ok(3600) && interval_ok(7200) && interval_ok(14400) && interval_ok(21600) && interval_ok(86400));

    local_time_t z = { .offset_min = 60 };
    assert(fresh(5 * H, 0, 480, 0, &z) == 0);                        // off
    assert(fresh(5 * H, 7200, 480, 0, &z) == 7 * H);                 // fresh start
    assert(after(7 * H, 7 * H, 7200, 480, 0, &z) == 9 * H);             // after firing
    assert(after(7 * H + 20 * S, 7 * H, 7200, 480, 0, &z) == 9 * H);    // a late change does not shift the rhythm
    assert(after(7 * H - 2 * S, 7 * H, 7200, 480, 0, &z) == 9 * H);     // an early timer does not change twice
    assert(after(30 * H + 1, 7 * H, 7200, 480, 0, &z) == 31 * H);       // long pause: next point of the rhythm
    assert(fresh(5 * H, 86400, 480, 1000, &z) == 29 * H);            // daily with unknown clock: every 24 hours

    const int64_t day = 1767225600;                                           // 2026-01-01 00:00 UTC
    // 06:59:00 UTC = 07:59 local, change at 08:00
    assert(fresh(5 * H, 86400, 480, day + 7 * 3600 - 60, &z) == 5 * H + 60 * S);
    assert(fresh(5 * H, 86400, 480, day + 7 * 3600, &z) == 29 * H);  // exactly then: tomorrow
    fresh(0, 86400, 480, day + 2 * 3600, &z); assert(day_ == day / 86400);
    assert(after(5 * H, 5 * H, 86400, 480, day + 7 * 3600, &z) == 29 * H && day_ == day / 86400 + 1);
    fresh(0, 86400, 480, day + 2 * 3600, &z);
    assert(after(5 * H - 300 * S, 5 * H, 86400, 480, day + 7 * 3600 - 300, &z) == 29 * H);     // fired 5 minutes early: tomorrow, not once more today
    // the same change at its proper time, whatever was wrong; at once if its moment has gone by; from now on if the clock was more than six hours off
    assert(clock_set(5 * H, 9 * H, 86400, 480, day + 86400 + 6 * 3600, &z) == 6 * H && clock_set(5 * H, 9 * H, 86400, 480, day + 86400 + 12 * 3600, &z) == 5 * H);
    assert(clock_set(5 * H, 9 * H, 86400, 480, day + 86400 + 13 * 3600, &z) == 23 * H && day_ == day / 86400 + 2);
    assert(clock_set(5 * H, 9 * H, 86400, 480, day + 86400 + 2 * 3600, &z) == 34 * H && clock_set(5 * H, 9 * H, 86400, 480, day + 86400 - 3600, &z) == 13 * H && day_ == day / 86400 + 1);
    day_ = 0; made_ = 0; assert(clock_set(5 * H, 9 * H, 86400, 480, day + 6 * 3600, &z) == 6 * H && day_ == day / 86400);       // it was not known before
    // ... and today, at 06:30, the picture has changed already: tomorrow; or yesterday at 23:30: today. If the time was wrong by more than six hours: the same
    day_ = 0; made_ = 5 * H - 1800 * S; assert(clock_set(5 * H, 9 * H, 86400, 480, day + 6 * 3600, &z) == 30 * H && day_ == day / 86400 + 1);
    day_ = 0; made_ = 5 * H - 27000 * S; assert(clock_set(5 * H, 9 * H, 86400, 480, day + 6 * 3600, &z) == 6 * H && day_ == day / 86400);
    day_ = 0; made_ = -27000 * (int64_t)S; assert(clock_set(1, 9 * H, 86400, 480, day + 6 * 3600, &z) == H + 1 && day_ == day / 86400);     // before the clock began anew
    day_ = (uint16_t)(day / 86400 + 9); made_ = 5 * H - 1800 * S; assert(clock_set(5 * H, 9 * H, 86400, 480, day + 6 * 3600, &z) == 30 * H && day_ == day / 86400 + 1);
    day_ = 0; assert(after(5 * H, 5 * H, 86400, 480, day + 6 * 3600, &z) == 30 * H && day_ == day / 86400 + 1);       // nobody has told the plan that the time is known by now
    day_ = 0; assert(fresh(5 * H, 86400, 480, day + 6 * 3600, &z) == 6 * H && day_ == day / 86400);         // new settings are not a change: at the time that has just been chosen
    assert(clock_set(5 * H, 6 * H, 7200, 480, day, &z) == 6 * H && !day_ && clock_set(5 * H, 6 * H, 86400, 480, 1000, &z) == 6 * H);      // no difference for the other choices
    assert(!clock_set(5 * H, 6 * H, 0, 480, day, &z));
    z.offset_min = -300;                                                      // west of Greenwich, local date is yesterday
    assert(fresh(0, 86400, 0, day, &z) == 5 * H);                    // midnight local = 05:00 UTC
    assert(fresh(0, 86400, 1439, day, &z) == 5 * H - 60 * S);
    // daylight saving: +60 to +120 at 01:00 UTC on 2026-03-29; 08:00 local moves from 07:00 to 06:00 UTC
    z = (local_time_t){ .offset_min = 60, .change_at = 1774746000, .offset_after_min = 120 };
    int64_t before = 1774746000 - 10 * 3600;                                  // 15:00 UTC the day before
    assert(fresh(0, 86400, 480, before, &z) == 15 * H);              // 06:00 UTC
    assert(fresh(0, 86400, 480, before + 15 * 3600, &z) == 24 * H);
    // any time of day and moment: always in the future, at most 25 hours away, and at the right local time
    for (int64_t t = before - 86400; t < before + 2 * 86400; t += 977)
        for (int m = 0; m < 1440; m += 37) {
            uint64_t w = fresh(0, 86400, (uint16_t)m, t, &z) / S;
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
            t += (int64_t)(fresh(0, 86400, (uint16_t)m, t, &z) / S);
            int64_t w = t + local_offset_s(&z, t);
            assert((w % 86400 == m * 60) || (m >= 120 && m < 180 && w % 86400 == m * 60 + 3600));
            assert(!last || w / 86400 == last + 1);                                // not twice when the hour repeats, no day left out
            last = w / 86400;
            n2++;
        }
        assert(n2 >= 1090);
    }
    // the first of the two 02:30 on 2026-10-25 is 00:30 UTC
    assert(fresh(0, 86400, 150, 1792886400, &z) == 1800 * S);
    // lists that cannot be right
    local_time_t bad = z; bad.more[1].at = bad.more[0].at; assert(!local_time_ok(&bad));
    bad = z; bad.change_at = 0; assert(!local_time_ok(&bad));
    bad = z; bad.more[2].at = 0; assert(!local_time_ok(&bad));
    bad = z; bad.more[4].offset_min = 2000; assert(!local_time_ok(&bad));
    bad = (local_time_t){ .offset_min = 330 }; assert(local_time_ok(&bad));
    corrections();
    reconnects();
    puts("schedule ok");
}
