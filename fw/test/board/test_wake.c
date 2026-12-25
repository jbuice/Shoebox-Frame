// SPDX-License-Identifier: MIT
// Waking up, crashes and time awake on battery, with the whole firmware (docs/DESIGN.md, section 8). What ends a start must not change what was before it: sleep does not become time awake, the plan stays, and
// what was due comes. After a row of crashes the frame tries again by itself, later and later, and a press does the same at once.
// link with: -Wl,--wrap=sleep_watch -Wl,--wrap=sleep_init -Wl,--wrap=sleep_slept_us -Wl,--wrap=epd_start -Wl,--wrap=sleep_computer_likely -Wl,--wrap=epd_pins_sleep -Wl,--wrap=store_init -Wl,--wrap=input_init -Wl,--wrap=settings_note_crashes
// usage: test_wake [-v] [-old] [STORY ...]. The words behind FAILS are what version 1.4.0 (0b73c45) does wrong in that story; with -old the program has to be made of its sources: build.sh OUTPUT MAIN
#include "story.h"

#define NEVER UINT64_MAX
#define MS 1000ull
#define CHILD (21 * SEC)                                          // somebody presses so often: each time just after a picture
static const start_t *from_(uint64_t t) { for (int i = 0; i < W->starts; i++) if (W->start[i].at >= t) return &W->start[i]; return NULL; }       // the first start from then on
static int starts(uint64_t from, uint64_t to) { int n = 0; for (int i = 0; i < W->starts; i++) n += W->start[i].at >= from && W->start[i].at < to; return n; }
static int crashes(uint64_t from, uint64_t to) { return sum(from, to).crashes; }
static void strike(uint64_t at, int end) { W->strike[W->strikes].at = at; W->strike[W->strikes++].end = end; }
static uint64_t next_after(uint64_t t)                             // the first picture that comes from then on, by whatever: when it is complete
{
    for (int i = 0; i < W->pics; i++) if (PHOTO(i) && W->pic[i].at >= t) return W->pic[i].at;
    return NEVER;
}
static double off(uint64_t a, uint64_t b) { return a == NEVER || b == NEVER ? 1e9 : fabs((double)a - (double)b) / 1e6; }

// ---- the places of a start ----
// Where a start comes to grief is given by what the program is doing, not by a number of milliseconds: how long it takes to a certain place changes with everything that is done before. The functions that are called there go
// through here (see "link with" above), and W->trap says which of them ends the start, and when. The last two are places that only a normal start comes to, safe mode does without them
enum { NOWHERE, WATCH, ACCOUNT, PLAN, PANEL, CABLE, TO_SLEEP, PLACES = TO_SLEEP, LIST, WORK };
static const char *const PLACE[] = { "", "before the watchdog is set,", "before the account of the time is settled,", "while the plan is recalled,", "at the panel's reset pin,", "after the count, at the look at the data lines,", "as the last thing before each sleep,",
    "when it looks for the list of photos,", "when it is about to go to work," };
static void trapped(int place)
{
    if (W->trap.place != place || W->now < W->trap.from || W->now >= W->trap.to || (W->trap.again && (W->reason == ESP_RST_DEEPSLEEP || W->reason == ESP_RST_POWERON))) return;
    if (W->trap.times && !--W->trap.times) W->trap.place = NOWHERE;
    if (W->verbose) printf("%12.3f  -- the trap: %s\n", (double)W->now / 1e6, PLACE[place]);
    if (W->trap.hangs) { esp_task_wdt_delete(NULL); vTaskDelay(portMAX_DELAY); }
    if (W->trap.end) end_now(W->trap.end);
    sim_abort();
}
#define HOOK(type, name, args, place, ...) extern type __real_##name args __attribute__((weak)); type __wrap_##name args; type __wrap_##name args { trapped(place); return __real_##name(__VA_ARGS__); }      // (weak: 1.4.0 has not got them all)
HOOK(void, sleep_watch, (uint32_t ms), WATCH, ms)
HOOK(void, sleep_init, (void), ACCOUNT)
HOOK(uint64_t, sleep_slept_us, (void), PLAN)
HOOK(void, epd_start, (void), PANEL)
HOOK(bool, sleep_computer_likely, (void), CABLE)
HOOK(void, epd_pins_sleep, (void), TO_SLEEP)
HOOK(int, store_init, (void), LIST)
HOOK(bool, input_init, (bool a, bool b, bool c), WORK, a, b, c)
static void trap(int place, uint64_t from, uint64_t to, int times) { memset(&W->trap, 0, sizeof W->trap); W->trap.place = place; W->trap.from = from; W->trap.to = to; W->trap.times = times; }

// ---- one failure just after waking up ----
// The moments, counted from the wake-up. Our program begins after 30 ms; what a start does before that is the loader's
static const double MOMENT[] = { 0.001, 1, 10, 20, 29.999, 30.0001, 30.001, 30.01, 30.05, 30.1, 30.2, 30.5, 31, 32, 33, 34, 35, 37, 40, 45, 50, 60, 70, 80, 100, 130, 160, 200, 250, 300, 500, 1000, 3000, 9000, 17000 };
enum { MOMENTS = sizeof MOMENT / sizeof MOMENT[0] };
static const struct { const char *what; int end, dips; } HOW[] = { { "it crashes", END_CRASH, 0 }, { "the task watchdog comes", END_WATCHDOG, 0 }, { "the supply breaks down for a moment", END_DIP, 1 }, { "a reset by the USB lines", END_RESET, 0 },
    { "the loader hangs, until its own watchdog comes", END_HANGS, 0 } };
enum { HOWS = sizeof HOW / sizeof HOW[0] };
static uint64_t N;                                                 // the next planned change
static void asleep_for_days(int n, const char *set)              // ... and nothing is due in the next hour
{
    begin(n, set); run_until_asleep(2 * DAY, 3 * DAY); if (W->wake_timer && W->wake_timer < W->now + HOUR) run_until_asleep(W->wake_timer + SEC, 3 * DAY);
    sound(); EXPECT(W->sleeping && (!W->wake_timer || W->wake_timer > W->now + HOUR), "the frame should sleep now"); N = W->wake_timer;
}

// Somebody presses the button after more than an hour of sleep, and that start comes to grief at once. One minute later they press again: the picture has to come. The next planned change comes at its time
static void one_failure(int how)
{
    asleep_for_days(5, "interval=7200"); world_keep(8); const uint64_t t = N - 1200 * SEC; double worst = 0; int bad = 0;
    for (int m = 0; m < MOMENTS && (how < 4 || MOMENT[m] < 30); m++) {          // (a watchdog that waits for twelve minutes is another story: hang)
        world_back(); press(t, 200000); W->dips = HOW[how].dips; strike(t + (uint64_t)(MOMENT[m] * 1000), HOW[how].end); press(t + 60 * SEC, 200000); run(N + 2 * HOUR + 100 * SEC); sound();
        const int second = pictures(t + 60 * SEC, t + 85 * SEC), planned = pictures(N, N + 25 * SEC); const start_t *s = from_(N - 10 * SEC); const double late = s ? off(s->at, N + 30 * MS) : 1e9; if (late > worst) worst = late;
        bad += second != 1; EXPECT(W->strike[0].at < W->now && from_(t)->end == (how == 4 ? END_LIMIT : HOW[how].end), "nothing has happened after %g ms: that start began %.6f s after the press and ends with %d", MOMENT[m], (double)(from_(t)->at - t) / 1e6, from_(t)->end);
        EXPECT(second == 1, "%s %g ms after waking up, and one minute later a press does not bring a picture", HOW[how].what, MOMENT[m]);
        EXPECT(planned == 1 && late < 1.5 && pictures(N + 2 * HOUR, N + 2 * HOUR + 25 * SEC) == 1, "%s %g ms after waking up, and the planned change comes %.0f s too early or too late", HOW[how].what, MOMENT[m], late); strict(0, NEVER, ALL(5));
    }
    SAID("  a press, and %s, at %d moments of the start: the next press brings a picture, the planned change is %.1f s off at most\n", HOW[how].what, how < 4 ? MOMENTS : 5, worst);
}
// The same in a start by the timer, with a change that is due, and the allowance used up before by somebody who has played with the button. That start has the time for one picture. It comes, and only once
static void one_failure_due(int how)
{
    asleep_for_days(5, "interval=7200"); world_keep(8); double worst = 0; const int played = 40 * 60 / 4;
    for (int m = 0; m < MOMENTS && (how < 4 || MOMENT[m] < 30); m++) {
        world_back(); const uint64_t t = N + (uint64_t)(MOMENT[m] * 1000); for (int i = 0; i < played; i++) press(N - (uint64_t)(played - i) * 4 * SEC - 60 * SEC, 200000);
        W->dips = HOW[how].dips; strike(t, HOW[how].end); run(N + 4 * HOUR + 100 * SEC); sound(); EXPECT(!pictures(N - 90 * SEC, N), "the allowance is not used up");
        const uint64_t at = next_after(N); const double wait = at == NEVER ? 1e9 : (double)(at - N) / 1e6; if (wait > worst) worst = wait;
        // After a tenth of a second the drawing has begun. It is not begun again at once then: on battery it comes after 15 minutes
        EXPECT(wait < (MOMENT[m] >= 130 ? 1000 : how == 4 ? 35 : 25), "%s %g ms after waking up, and the picture that was due does not come: %.0f s", HOW[how].what, MOMENT[m], wait); EXPECT(pictures(N, N + HOUR) == 1, "%d pictures for one change", pictures(N, N + HOUR));
        for (int k = 1; k < 3; k++) EXPECT(pictures(N + (uint64_t)k * 2 * HOUR, N + (uint64_t)k * 2 * HOUR + 25 * SEC) == 1, "%s %g ms after waking up, and the change after it does not come at its time", HOW[how].what, MOMENT[m]);
        strict(0, NEVER, ALL(5));
    }
    SAID("  a change is due, and %s, at %d moments of the start: it comes once, after %.0f s at most, and the next ones at their time\n", HOW[how].what, how < 4 ? MOMENTS : 5, worst);
}

// ---- the allowance loses the time awake, and nothing else ----
// How many pictures does somebody get who presses every 21 seconds, until the light only flashes? Without the failures it is all that half an hour is good for
static int played(uint64_t from) { for (int i = 0; i < 130; i++) press(from + (uint64_t)i * CHILD, 200000); run(from + 130 * CHILD); sound(); int n = 0; while (pictures(from + (uint64_t)n * CHILD, from + (uint64_t)(n + 1) * CHILD) == 1) n++; return n; }
static void allowance(int part)
{
    static const struct { double ms; int end, times; double awake; const char *what; } P[] = { { 5, END_CRASH, 1, 0.3, "one crash in the loader" }, { 30.001, END_CRASH, 1, 0.3, "one crash in the first moment of our program" }, { 45, END_CRASH, 1, 0.3, "one crash after 15 ms" },
        { 30.5, END_CRASH, 3, 1, "three crashes in a row, each in the first moment" }, { 12, END_HANGS, 1, 9, "the loader hangs, until its watchdog comes" }, { 0, END_LIMIT, 1, 720, "the program hangs, until the last watchdog comes" }, { 0, END_LIMIT, 2, 1440, "... twice, one press after the other" } };
    const typeof(P[0]) p = P[part]; asleep_for_days(5, "interval=0"); world_keep(8);
    const uint64_t t = W->now + HOUR, after = t + 1600 * SEC; const int all = played(after);      // (nothing is planned here: only presses)
    world_back(); press(t, 200000);
    if (p.ms) for (int i = 0; i < p.times; i++) strike(t + (uint64_t)(p.ms * 1000) + (uint64_t)i * 330 * MS, p.end); else { W->stuck_from = t; W->stuck_to = t + (uint64_t)(p.times - 1) * 750 * SEC + SEC; W->stuck_dog = true; if (p.times > 1) press(t + 750 * SEC, 200000); }
    const int n = played(after); const double lost = (all - n) * 18.6 + (1600 - p.awake) / 12;      // (in the meantime some of it has grown again)
    int hangs = 0; for (int i = 0; i < W->starts; i++) hangs += W->start[i].at >= t && W->start[i].end == (p.end == END_HANGS ? END_LIMIT : p.end); EXPECT(hangs == p.times, "it has happened %d times", hangs);
    SAID("  %-52s somebody who plays with it afterwards gets %3d pictures, without that %3d\n", p.what, n, all); EXPECT(all > 90, "only %d pictures", all);
    EXPECT(n >= all - 2 - (int)(p.awake / 18), "%s, and it costs %.0f s of the allowance, for %.0f s awake", p.what, lost, p.awake); EXPECT(p.awake < 100 || n < all - (int)(p.awake / 18.6 - 1600 / 12 / 18.6) + 4, "%.0f s awake, and they cost nothing", p.awake);
}

// ---- a row of crashes: later and later ----
// What makes a start crash? The list of photos: safe mode does without it. Or switching on USB: then safe mode crashes as well
enum { BY_LIST, BY_USB };
static const struct { const char *what; int by, cable, first; } ROW[] = { { "every start crashes, only safe mode works", BY_LIST, NOTHING, 4 }, { "every start crashes, safe mode as well", BY_USB, NOTHING, 8 },
    { "only safe mode works, at a hub", BY_LIST, HUB, 4 }, { "safe mode crashes as well, at a hub", BY_USB, HUB, 16 } };
enum { ROWS = sizeof ROW / sizeof ROW[0] };
static uint64_t B;                                                 // the row has begun: the first crash
static void broken_until(int row, uint64_t to) { if (ROW[row].by == BY_LIST) { for (int i = 0; i < W->lies; i++) W->lie[i].to = to; } else W->usb_to = to; }
static void row_of(int row, const char *set)                      // the frame sleeps, and from its next start on each one crashes
{
    begin(3, set); run(DAY); sound(); EXPECT(W->sleeping, "the frame should sleep now"); const uint64_t t = W->now + SEC;
    if (ROW[row].by == BY_LIST) world_lie(t, NEVER, PHOTOS_OFFSET, 0x10000, LIE_CRASH); else { W->usb_from = t; W->usb_to = NEVER; }
    if (ROW[row].cable) plug(t, 400 * DAY, ROW[row].cable);
    B = W->wake_timer; if (!B) { B = t + 10 * SEC; press(B, 200000); }
}
// Nobody is there, and the reason stays for two weeks, then it is gone. How often it is tried, and that the frame comes back
static const double TRY[] = { 900, 4500, 26100, 112500, 198900, 285300, 371700, 458100, 544500, 630900, 717300, 803700, 890100, 976500, 1062900, 1149300 };       // 15 minutes, 1 hour, 6 hours, then a day, one after the other
static void later(int row)
{
    row_of(row, "interval=3600"); const uint64_t end = B + 14 * DAY; broken_until(row, end); run(end + 2 * DAY); sound();
    EXPECT(crashes(B, B + 600 * SEC) == ROW[row].first, "%d crashes at first", crashes(B, B + 600 * SEC)); int week = starts(B, B + 7 * DAY), k = 0; uint64_t at = 0; const sum_t s = sum(B, end), day = sum(B, B + DAY);
    for (int i = 0; i < W->starts; i++) {                         // each try is one crash, and there is no other one
        const start_t *t = &W->start[i]; if (t->at < B + 600 * SEC || t->at >= end || t->end != END_CRASH) continue;
        const double is = (double)(t->at - B) / 1e6; EXPECT(k < 16 && fabs(is - TRY[k]) < 60 + is / 1000, "try %d comes %.0f s after the first crash, it should be %.0f s", k + 1, is, k < 16 ? TRY[k] : 0); k++;
    }
    for (int i = 0; i < W->pics && !at; i++) if (PHOTO(i) && W->pic[i].at > end) at = W->pic[i].at;
    SAID("  %-46s %2d crashes, then %2d tries in 14 days, %3d starts in the first week; awake %4.1f s at most, %4.1f s on the first day, %5.1f s in all; works again: %4.1f h later a picture\n", ROW[row].what, ROW[row].first, k, week, s.longest, day.awake, s.awake, at ? (double)(at - end) / 3.6e9 : 999.0);
    EXPECT(k >= 15, "only %d tries in 14 days, and the frame gives up", k); EXPECT(week <= ROW[row].first + 21, "%d starts in a week", week); EXPECT(s.longest < 6 && day.awake < 60, "awake for %.0f s at a time, %.0f s on the first day", s.longest, day.awake);
    EXPECT(at && at < end + DAY + 60 * SEC && pictures(at, at + 23 * HOUR) >= 22, "the reason is gone, and the frame does not go on as before: %d pictures", pictures(end, end + 2 * DAY)); strict(0, NEVER, ALL(3));
}
// The reason is gone after some minutes, hours or days. The next try ends the row, and everything is as before: the next row begins with 15 minutes again
static void recovers(int row)
{
    static const double GONE[] = { 60, 1000, 5000, 30000, 200000 };
    for (int g = 0; g < 5; g++) {
        row_of(row, "interval=3600"); const uint64_t gone = B + (uint64_t)(GONE[g] * 1e6); broken_until(row, gone); int k = 0; while (TRY[k] < GONE[g]) k++;
        const uint64_t back = B + (uint64_t)(TRY[k] * 1e6), again = back + 10 * HOUR; run(again); sound(); const uint64_t first = next_after(gone);
        EXPECT(off(first, back) < 60 + TRY[k] / 1000, "gone after %.0f s, and the first picture comes at %.0f s, not at %.0f s", GONE[g], first == NEVER ? -1 : (double)(first - B) / 1e6, TRY[k]); EXPECT(crashes(gone, W->now) == 0 && pictures(gone, W->now) >= 10, "%d pictures", pictures(gone, W->now));
        run_until_asleep(W->now, W->now + HOUR); const uint64_t t = W->wake_timer; if (ROW[row].by == BY_LIST) W->lie[0].from = t - SEC, W->lie[0].to = t + 600 * SEC; else W->usb_from = t - SEC, W->usb_to = t + 600 * SEC;
        run(t + 2 * HOUR); sound(); EXPECT(crashes(t, t + 600 * SEC) == ROW[row].first && off(next_after(t), t + 900 * SEC) < 60, "after the next row of %d crashes the first picture comes at %.0f s", crashes(t, t + 600 * SEC), next_after(t) == NEVER ? -1 : (double)(next_after(t) - t) / 1e6);
    }
    SAID("  %-46s the reason is gone after 1 min to 55 h: the next try brings a picture, and the next row begins with 15 minutes again\n", ROW[row].what);
}
// A press during the rest: five flashes, so that it is no usual answer, and a normal start at once. If it still crashes the next try by the timer comes when it would have come. If not, everything goes on
static void at_once(int row)
{
    static const double PRESS[] = { 30, 3000, 20000, 90000 }; const bool safe = ROW[row].by == BY_LIST;
    for (int k = 0; k < 4; k++) for (int gone = 0; gone < 2; gone++) for (int held = 0; held < 2; held++) {
        row_of(row, "interval=3600"); const uint64_t t = B + (uint64_t)(PRESS[k] * 1e6); press(t, held ? 2 * SEC : 200000); int n = 0; while (TRY[n] < PRESS[k]) n++;
        broken_until(row, gone ? t : B + (uint64_t)(TRY[n] * 1e6) - 60 * SEC); run(B + 3 * DAY); sound(); const start_t *s = from_(t); EXPECT(s && s->at < t + SEC && (s->flashes == 5 || (held && gone && s->flashes == 6)), "a press %.0f s after the beginning of a row, and the light flashes %d times", PRESS[k], s ? s->flashes : -1);
        if (gone) EXPECT(off(next_after(t), t) < 25 && crashes(t, W->now) == 0 && W->pics && pictures(t, W->now) >= 40, "a press %.0f s after the beginning of a row, the reason is gone, and the picture comes at %.0f s", PRESS[k], next_after(t) == NEVER ? -1 : (double)(next_after(t) - t) / 1e6);
        else {
            const int c = crashes(t, t + 20 * SEC); EXPECT(c == (safe ? 1 : ROW[row].cable ? 13 : 5), "%d crashes after a press", c);
            EXPECT(off(next_after(t), B + (uint64_t)(TRY[n] * 1e6)) < 60 + TRY[n] / 1000, "a press %.0f s after the beginning of a row, and the next try comes at %.0f s, not at %.0f s", PRESS[k], next_after(t) == NEVER ? -1 : (double)(next_after(t) - B) / 1e6, TRY[n]);
        }
    }
    SAID("  %-46s a press during the rest: five flashes and a normal start at once; the next try by the timer stays where it was\n", ROW[row].what);
}

// A row that has come to its pause of a day, then one good start by a press, and the one after it crashes before it has come far. That is a new row, and it begins with 15 minutes
static void new_row(int part)
{
    const int place = part ? WORK : LIST; begin(3, "interval=3600"); run(DAY); sound(); const uint64_t t = W->wake_timer, good = t + 26 * HOUR; trap(place, t, good, 0); press(good + 60 * SEC, 200000); run(good + 120 * SEC); sound();
    EXPECT(pictures(good, W->now) >= 1 && W->sleeping, "the reason is gone, and a press brings no picture"); const uint64_t again = W->wake_timer; trap(place, again, again + 600 * SEC, 0); run(again + 26 * HOUR); sound(); const double at = off(next_after(again), again);
    SAID("  a row of crashes for a day, one good start, and the next one crashes %-37s a new row, and the first picture after %.0f minutes\n", PLACE[place], at / 60); EXPECT(crashes(again, again + 600 * SEC) == 4 && at > 900 && at < 960, "%d crashes, and the frame tries again after %.0f s", crashes(again, again + 600 * SEC), at); strict(0, NEVER, ALL(3));
}

// Every start comes to grief so many milliseconds after our program has begun, whatever it is doing then, and that for a week. Wherever it hits it, the row is counted and has an end. From 10 ms on safe mode comes to its sleep before
// that, after 4 crashes; or after 5, if one of them has hit it while it was saving. Before that its way to the rest is cut off as well. So there are eight, and three more: for the rest as usual, for the one that leaves the panel alone,
// and for the last one, which waits for nothing when it is tried once more. At a computer safe mode is tried 16 times. Then the pauses: those after a row, and before them, from 165 ms on, those after a picture change that has come to
// nothing. A new row begins with 15 minutes again. (0 is a hundredth of a millisecond here: what ends sooner than that has done nothing yet)
// In between (143 to 157 ms on this board) there is a range in which a start out of the sleep has just begun its picture change, and one after a crash has not. There the picture changes come to nothing first, with their pauses, and when
// these have come to a day the crashes begin with their own. So one later day has up to 13 starts, one time only. And the pause before the next picture counts starts that have brought none: it can begin with an hour, if the one after
// the picture change has come to grief on its way to the sleep
static void any_moment(int part)
{
    static const struct { const char *what; int end; bool hub; } P[] = { { "it crashes", END_CRASH, false }, { "the supply breaks down", END_DIP, false }, { "it crashes, at a hub,", END_CRASH, true } }; const typeof(P[0]) p = P[part];
    begin(3, "interval=3600"); run(DAY); sound(); EXPECT(W->sleeping && W->wake_timer, "the frame should sleep now"); world_keep(4); const uint64_t t = W->wake_timer, end = t + 7 * DAY; int few = 0, many = 0, first_day = 0, a_day = 0; double awake = 0;
    for (int m = 0; m <= 120; m++) {
        int more = 0; const double ms = m <= 50 ? m * 0.5 : 25 + (m - 50) * 2.5; world_back(); W->crash_after = m ? (uint64_t)(ms * 1000) : 10; W->crash_end = p.end; W->crash_from = t - SEC; W->crash_to = end; if (p.hub) plug(t - SEC, 400 * DAY, HUB);
        run(end + 2 * DAY); sound(); const int first = crashes(t - SEC, t + 600 * SEC), most = (p.hub ? 16 : ms < 10 ? 8 : 5) + (ms < 10 ? 3 : 0), day = starts(t - SEC, t + DAY); const sum_t s = sum(t - SEC, end); const uint64_t back = next_after(end);
        if (ms < 10) { if (first > many) many = first; } else if (first > few) few = first;
        if (day > first_day) first_day = day;
        if (s.awake > awake) awake = s.awake;
        for (int d = 1; d < 7; d++) { const int n = starts(t + (uint64_t)d * DAY, t + (uint64_t)(d + 1) * DAY); if (n > 5) more++; if (n > a_day) a_day = n; EXPECT(n <= 13 && more < 2, "%s %g ms after each start, and there are %d starts on day %d", p.what, ms, n, d + 1); }
        EXPECT(first <= most, "%s %g ms after each start, and it rests only after %d of them", p.what, ms, first); EXPECT(day <= (p.hub ? 34 : 26) && s.awake < 8, "%s %g ms after each start: %d starts on the first day, awake for %.0f s in the week", p.what, ms, day, s.awake);
        EXPECT(back < end + DAY + 100 * SEC && pictures(back, end + 2 * DAY) >= (int)((end + 2 * DAY - back) / HOUR) - 1, "%s %g ms after each start, and when the reason is gone the frame does not go on as before", p.what, ms);
        run_until_asleep(W->now, W->now + HOUR); const uint64_t again = W->wake_timer; W->crash_from = again - SEC; W->crash_to = again + 600 * SEC; run(again + 2 * HOUR); sound(); const double at = off(next_after(again), again); const int row = crashes(again, again + 600 * SEC);
        EXPECT(at > 890 && at < (row < 4 ? 3700 : 960), "%s %g ms after each start, and in the row after that the frame tries again after %.0f s", p.what, ms, at); strict(0, NEVER, ALL(3));
    }
    SAID("  %-22s 0 to 200 ms after each start, for a week: %2d of them at most before it rests, %d from 10 ms on; %d starts at most on the first day, %d on another one, awake for %.1f s at most in the week\n", p.what, many, few, first_day, a_day, awake);
}

// ---- drawings without an end ----
// Three in a row, at the planned change, 15 minutes and an hour later. No planned change drives the panel then. But the frame has not given up: it draws once more by itself after 6 hours, then once a day, and when the
// reason is gone that brings the photo that was due. Other work of the timer, here the look after settings that cannot be read, once an hour, drives the panel no more often. A press draws at once, and moves nothing
static const char *const CUT[] = { "a crash in the middle of each drawing", "a crash just before the panel begins with it", "a panel that stays busy", "a crash in each drawing, and no settings" };
static bool drew(const start_t *s) { return s->draws || s->end == END_CRASH; }
static void without_end(int part)
{
    begin(3, "interval=3600"); run_until_asleep(10 * HOUR, 11 * HOUR); sound(); world_keep(6); const uint64_t t = W->wake_timer, end = t + 10 * DAY; uint64_t first = 0; int tries = 0; sum_t days = { 0 };
    #define UNTIL(to) do { if (part == 2) { W->busy_from = t; W->busy_to = to; } else { W->crash_after = part == 1 ? 500 * MS : 8 * SEC; W->crash_from = t; W->crash_to = to; } if (part == 3) { W->cfg_from = t; W->cfg_to = to; } } while (0)
    UNTIL(end); run(end + 3 * DAY); sound(); uint64_t last = t;
    for (int i = 0; i < W->starts; i++) { const start_t *s = &W->start[i]; if (s->at < t || s->at >= end || !drew(s)) continue; tries++; EXPECT(s->at - last < DAY + 180 * SEC, "%.1f h without a try", (double)(s->at - last) / 3.6e9); last = s->at; }
    EXPECT(end - last < DAY + 180 * SEC, "the frame gives up: %d drawings, and then none for %.1f days", tries, (double)(end - last) / DAY); EXPECT(tries <= 14, "%d drawings in 10 days", tries); days = sum(t + DAY, end); EXPECT((days.awake - days.light) / days.days < 40, "the processor runs for %.0f s a day", (days.awake - days.light) / days.days);
    first = next_after(end); EXPECT(first < end + DAY + 180 * SEC && pictures(first, first + 23 * HOUR) >= 22, "the reason is gone, and %d pictures come", pictures(end, W->now)); strict(0, NEVER, ALL(3));
    // Somebody presses four hours after it began. The reason is gone by then: a picture at once, and then each at its time. Or it is still there: one more drawing without an end, and the next one by itself comes when it would have come
    world_back(); UNTIL(t + 3 * HOUR); press(t + 4 * HOUR, 200000); run(t + 12 * HOUR); sound(); EXPECT(pictures(t + 4 * HOUR, t + 4 * HOUR + 40 * SEC) >= 1 && pictures(t + 4 * HOUR, W->now) >= 8, "a press, the reason is gone, and %d pictures come", pictures(t + 4 * HOUR, W->now));
    world_back(); UNTIL(t + 5 * HOUR); press(t + 4 * HOUR, 200000); run(t + 12 * HOUR); sound(); const double at = off(next_after(t), t) / 3600, due = part == 2 ? 7 : 7.25; EXPECT(fabs(at - due) < 0.1, "after a press that brought nothing the next drawing by itself comes %.2f h after the first one", at);
    SAID("  %-46s %2d drawings in 10 days, the processor runs for %4.1f s a day; the reason is gone: %4.1f h later a picture\n", CUT[part], tries, (days.awake - days.light) / days.days, (double)(first - end) / 3.6e9);
}

// ---- the two cases of the review of 1.4.0 (its probe wake.c) ----
// Presses after most of an hour of sleep, a minute later and two hours later. The first start crashes after 10 ms; or each start does that for seven seconds
static void review(int part)
{
    begin(3, "interval=7200"); const uint64_t t = 3400 * SEC; press(t, 200000); press(t + 60 * SEC, 200000); press(t + 2 * HOUR, 200000);
    W->crash_after = 10000; W->crash_from = t; W->crash_to = t + (part ? 7000000 : 100000); run(t + 12 * HOUR); sound(); const int n = crashes(t, W->now), got = pictures(t, W->now);
    SAID("  %-46s %d crash%s, and %d pictures in the twelve hours after it, of 9 without that\n", part ? "every start crashes for seven seconds" : "one crash after 10 ms", n, n == 1 ? "" : "es", got);
    EXPECT(n == (part ? 4 : 1), "%d crashes", n); EXPECT(pictures(t + 60 * SEC, t + 90 * SEC) == 1, "%s, and a press one minute later brings no picture", part ? "a row of crashes" : "one crash"); EXPECT(got == 8, "only %d pictures", got);
}

// ---- a hang that nothing but the last watchdog ends ----
// Twelve minutes awake, in a start by a press or by the timer; the watchdog takes nothing with it, the clock, or the clock and the memory. A press after that brings a picture, and the change that was due comes
static void hang(int part)
{
    const bool timer = part % 2; const int takes = part / 2; static const char *const TAKES[] = { "the clock", "the clock and the memory", "nothing" };
    asleep_for_days(5, "interval=7200"); W->limit_takes = takes; const uint64_t t = timer ? N : N - HOUR; W->stuck_from = t; W->stuck_to = t + SEC; W->stuck_dog = true; if (!timer) press(t, 200000); press(t + 800 * SEC, 200000); run(t + DAY); sound();
    const start_t *s = from_(t); EXPECT(s && s->end == END_LIMIT && fabs(s->awake / 1e6 - 720) < 4, "it does not hang for 720 s");
    const uint64_t back = next_after(t), next = N + (timer ? 2 * HOUR : 0); const double late = off(next_after(next - 60 * SEC), next + 18480 * MS); const sum_t day = sum(t, t + DAY);
    SAID("  a hang in a start by the %s, and the last watchdog takes %-24s the first picture %4.0f s after the start, the next planned change %.0f s off; on this day %d starts, awake for %.0f s\n", timer ? "timer:" : "button:", TAKES[takes], (double)(back - t) / 1e6, late, day.starts, day.awake);
    EXPECT(timer || takes == 1 || !pictures(t, t + 790 * SEC), "a picture that nobody has asked for"); EXPECT(!timer || back < t + 760 * SEC, "the picture that was due does not come"); EXPECT(pictures(t + 800 * SEC, t + 830 * SEC) == 1, "a press after that brings no picture");
    EXPECT(takes == 1 ? pictures(next, next + 2 * HOUR + 800 * SEC) >= 1 : late < 10, "the next planned change comes %.0f s too early or too late", late); EXPECT(pictures(t, t + DAY) >= 11 && day.awake < 1100, "%d pictures on this day, awake for %.0f s", pictures(t, t + DAY), day.awake); if (!timer || takes != 1) strict(0, NEVER, ALL(5));      // (with the memory gone nobody can say that this picture has been complete)
}

// ---- the memory that outlives a crash is lost ----
// At any point of a row: while it still sleeps as usual, after the first crash, while it rests, just after a try. The battery is out for a moment, the supply breaks down, or the memory says anything. Nobody
// knows then how long it has slept, how often it has crashed, or when it is to try again, except what the settings say. That must not be the end, nor a beginning anew each time
static const struct { const char *what; int end, dips; } LOSS[] = { { "the battery is out for a moment", END_CUT, 0 }, { "the supply breaks down, and the memory is lost", END_DIP, 2 }, { "the memory says anything", 0, 0 } };
static void any_memory(void) { for (size_t i = 0; i < sizeof W->rtc_noinit; i++) W->rtc_noinit[i] = (uint8_t)rand(); }
static void forgets(int part)
{
    const int row = part % ROWS, loss = part / ROWS; static const double AT[] = { -5, 0.1, 0.45, 1.5, 100, 899.5, 901, 5000, 30000 }; double slowest = 0; int most = 0;
    for (int a = 0; a < 9; a++) for (int gone = 0; gone < 2; gone++) {
        row_of(row, "interval=3600"); const uint64_t t = (uint64_t)((double)B + AT[a] * 1e6), end = gone ? t + 200 * SEC : t + 7 * DAY; broken_until(row, end);
        if (LOSS[loss].end) { run(t - 100 * MS); if (W->sleeping && LOSS[loss].end == END_DIP) press(t - 60 * MS, 1000); strike(t, LOSS[loss].end); W->dips = LOSS[loss].dips; } else { run_until_asleep(t, t + 60 * SEC); any_memory(); }
        const uint64_t at_most = (loss == 2 ? 2 : 1) * DAY + HOUR + 700 * SEC;      // (its timer was set for a day, and when it comes nobody knows any more what for)
        run(end + at_most + 100 * SEC); sound(); const int n = starts(t, t + 7 * DAY); const uint64_t back = next_after(end); const double wait = back == NEVER ? 1e9 : (double)(back - end) / 1e6; if (wait > slowest) slowest = wait; if (!gone && n > most) most = n;
        EXPECT(gone || n <= 60, "%s %.1f s after the beginning of a row, and then there are %d starts in a week", LOSS[loss].what, AT[a], n);
        EXPECT(wait < at_most / 1e6, "%s %.1f s after the beginning of a row, the reason is gone after %.0f h, and the frame does not come back", LOSS[loss].what, AT[a], (double)(end - t) / 3.6e9);
        EXPECT(pictures(back, back + 100 * SEC) == 1 && (pictures(back, back + HOUR + 100 * SEC) >= 2 || back + HOUR + 100 * SEC > W->now), "it does not go on");
    }
    SAID("  %-46s %-48s %2d starts in a week at most; after the reason is gone the first picture comes after %4.1f h at most\n", ROW[row].what, LOSS[loss].what, most, slowest / 3600);
}
// One wrong bit in it while the frame rests or sleeps, any one: nothing of what a crash needs is lost, not even the last word, because it is there twice. The next try comes when it would have come. The next change
// as well, and before it a press brings a picture: a third of the allowance was left, and if nobody knew any more that the frame has slept it would be gone
extern char __start_rtc_noinit[], __stop_rtc_noinit[];
static void one_bit(int part)
{
    const bool rests = part / 8; const int bits = (int)(__stop_rtc_noinit - __start_rtc_noinit) * 8; int n = 0;
    if (rests) { row_of(BY_LIST, "interval=3600"); run_until_asleep(B + 30 * SEC, B + 60 * SEC); } else { asleep_for_days(3, "interval=7200"); for (int i = 0; i < 70; i++) press(W->now + (uint64_t)i * CHILD, 200000); run_until_asleep(W->now + 70 * CHILD, N); }
    EXPECT(W->sleeping, "it should sleep now"); world_keep(8); const uint64_t next = rests ? B + 900 * SEC : N, t = W->now + 1500 * SEC; const int before = pictures(0, W->now);
    for (int b = part % 8; b < bits; b += 8, n++) {
        world_back(); W->rtc_noinit[b / 8] ^= (uint8_t)(1 << b % 8); if (rests) broken_until(0, next - 60 * SEC); else press(t, 200000);
        run(next + 30 * SEC); sound(); const uint64_t back = next_after(next - 100 * SEC); EXPECT(rests || pictures(t, t + 25 * SEC) == 1, "bit %d of the memory is wrong, and a press does not bring a picture", b);
        EXPECT(off(back, next + 18500 * MS) < 10 && pictures(0, W->now) == before + 1 + !rests, "bit %d of the memory is wrong, and the next picture comes %.0f s too early or too late", b, off(back, next));
    }
    SAID("  %d single wrong bits in the memory while the frame %s: %sthe next picture comes in time\n", n, rests ? "rests after four crashes" : "sleeps", rests ? "" : "a press brings a picture, and ");
}

// ---- the button while it rests ----
enum { BAD_CONTACT, HELD, DEAF, NO_TIMER, NEITHER };
static void finger(int part)
{
    static const char *const WHAT[] = { "a bad contact, down for 50 ms every 3 s, for 10 hours", "the button is held down for two days", "the button cannot wake it up, for two days", "the timer cannot, for two days, and a press ends that", "neither of them can, for two days" };
    const int row = part / 5 ? BY_USB : BY_LIST, k = part % 5; row_of(row, "interval=3600"); W->most = 20000; const uint64_t t = B + 300 * SEC, end = t + (k == BAD_CONTACT ? 10 * HOUR : 2 * DAY); run_until_asleep(B + 200 * SEC, t); EXPECT(W->sleeping, "it should sleep now");
    if (k == BAD_CONTACT) { W->contact_from = t; W->contact_to = end; W->contact_every = 3 * SEC; W->contact_for = 50 * MS; } else if (k == HELD) press(t, 2 * DAY);
    if (k == DEAF || k == NEITHER) { W->pin_from = t; W->pin_to = end; } if (k == NO_TIMER || k == NEITHER) { W->arm_from = t; W->arm_to = end; }
    if (k == DEAF || k == NO_TIMER || k == NEITHER) press(t - 10 * SEC, 200000);       // (it has to try once more to go to sleep to find out)
    broken_until(row, end); if (k == NO_TIMER) press(end + SEC, 200000); run(end + 26 * HOUR); sound();
    const sum_t s = sum(t, end), day = sum(t, t + (k == BAD_CONTACT ? 10 * HOUR : DAY)); int tried = 0; for (int i = 0; i < W->starts; i++) tried += W->start[i].at >= t && W->start[i].at < end && W->start[i].end == END_CRASH; const uint64_t back = next_after(end);
    SAID("  %-26s %-56s %4d starts, %4d of them crash; awake %4.1f s at most, %4.0f s on the first day, %3.0f s of it light sleep; when that is over the first picture after %4.1f h\n", row ? "safe mode crashes as well," : "safe mode works,", WHAT[k], s.starts, tried, s.longest, day.awake, day.light, back == NEVER ? 999 : (double)(back - end) / 3.6e9);
    EXPECT(day.awake - day.light < (k == BAD_CONTACT ? 1800 + 1800 * 1.0 / 12 * 20 : 60) && s.longest < (k == NEITHER ? 62 : 5), "awake for %.0f s, %.1f s at a time", day.awake, s.longest); EXPECT(k == BAD_CONTACT || tried <= 14, "%d tries in two days", tried);
    EXPECT(back < end + DAY + 700 * SEC && pictures(back, W->now) >= (int)((W->now - back) / HOUR), "when that is over the first picture comes after %.1f h, and then %d of them", back == NEVER ? 999 : (double)(back - end) / 3.6e9, pictures(back, W->now));
}

// ---- a computer comes while it rests ----
// It is in safe mode there for as long as the computer stays, and says when it will try again. A try that is overdue comes when the computer has gone. Then again after a press
static long said_[8][2]; static int asked_;
static void ask_again_s(void) { if (W->now < 1000 * SEC) { load(); return; } for (int i = 0; i < 2; i++) { EXPECT(!ask(1, NULL, 0), "no answer"); long *v = (long *)(void *)(W->own + 32 * (size_t)W->step); v[0] = number("again_s"); v[1] = shows("\"safe_mode\":true"); v[2] = number("crashes"); v[3] = (long)(W->now / SEC); W->step++; if (!i) pause_us(600 * SEC); } }
static void visitor(int part)
{
    static const struct { double from, to; const char *what; } P[] = { { 100, 1500, "for 20 minutes, and its time comes meanwhile" }, { 1000, 4000, "for 50 minutes, and its time does not come" }, { 100, 90000, "for a day" } }; const typeof(P[0]) p = P[part]; (void)said_; (void)asked_;
    row_of(BY_LIST, "interval=3600"); run_until_asleep(B + 20 * SEC, B + 60 * SEC); const uint64_t t = B + (uint64_t)(p.from * 1e6), end = B + (uint64_t)(p.to * 1e6); W->step = 0; computer = ask_again_s; plug(t, end, COMPUTER); press(t + SEC, 200000); int k = 0; while (TRY[k] < p.from) k++;
    broken_until(BY_LIST, NEVER); run(end + 100 * SEC); sound(); const long *v = (const long *)(const void *)W->own; EXPECT(W->step == 2, "the computer has got %d answers", W->step); const double left = B / 1e6 + TRY[k];
    EXPECT(v[1] == 1 && v[2] == 4 && fabs((double)(v[3] + v[0]) - left) < 30, "at a computer: again_s %ld, safe_mode %ld, crashes %ld", v[0], v[1], v[2]); EXPECT(v[5] == 1 && fabs((double)v[4] - fmax(0, left - (double)v[7])) < 30, "ten minutes later: again_s %ld", v[4]);
    const int n = crashes(end, end + 100 * SEC); const bool over = TRY[k] < p.to; EXPECT(n == over, "after the computer has gone it is tried %d times", n); const uint64_t next = over ? end + (uint64_t)((TRY[k + 1] - TRY[k]) * 1e6) : B + (uint64_t)(TRY[k] * 1e6);
    broken_until(BY_LIST, end + 200 * SEC); run(next + 2 * HOUR); sound(); const uint64_t back = next_after(end); EXPECT(off(back, next) < 60 + TRY[k + 1] / 1000, "the next try comes %.0f s after the computer has gone, it should be %.0f s", (double)(back - end) / 1e6, (double)(next - end) / 1e6);
    SAID("  a computer %-46s again_s says when it will be tried, first %ld s, then %ld s; when it has gone %s, and the next try comes %.0f s later\n", p.what, v[0], v[4], n ? "it is tried at once" : "it rests", (double)(back - end) / 1e6);
}

// ---- nothing can wake it, and it cannot count ----
// For a day neither the timer nor the button can be set, the last watchdog, which is the alarm clock then, takes the memory with it each time, and one start in two, three or six crashes in its first moments. So nobody
// knows how often it has been tried whether a restart or light sleep helps. That is no reason to try it again each minute
static void each_minute(int part)
{
    static const int ONE_IN[] = { 2, 3, 6 }; asleep_for_days(5, "interval=7200"); W->most = 20000; const uint64_t t = W->now + SEC, end = t + DAY; W->limit_takes = 1; W->arm_from = W->pin_from = t; W->arm_to = W->pin_to = end; press(t, 200000);
    W->early = ONE_IN[part]; W->early_rnd = 4711; run(end); sound(); W->early = 0; const sum_t s = sum(t, end); double loader = 0; for (int i = 0; i < W->starts; i++) if (W->start[i].at >= t && W->start[i].awake > 8 * SEC && W->start[i].awake < 10 * SEC) loader += W->start[i].awake / 1e6;       // (one of these crashes in eight is a loader that hangs)
    run(end + 2 * DAY); sound(); const int after = pictures(end + DAY, end + 2 * DAY);
    SAID("  nothing can wake it for a day, the watchdog takes the memory with it, and one start in %d crashes at once: %4d starts, %3d crashes; active for %3.0f s, and %4.0f s in a loader that hangs, in light sleep for %3.0f s; %d pictures on the second day after it\n", ONE_IN[part], s.starts, s.crashes, s.awake - s.light - loader, loader, s.light, after);
    EXPECT(s.light < 62, "in light sleep for %.0f s on this day", s.light); EXPECT(s.awake - s.light - loader < 300 && s.longest < 62, "awake for %.0f s, %.0f s at a time", s.awake - s.light - loader, s.longest); EXPECT(after >= 11, "%d pictures on the second day after it", after);
}

// ---- another watchdog than the last one ----
// The program stands still in its very first steps, before anything is written down about this start. Then the watchdog waits no longer than the one of the loader, for which the next start takes it. Nothing moves
static void first_steps(int part)
{
    asleep_for_days(5, "interval=7200"); const uint64_t t = part ? N : N - HOUR; W->first_from = t; W->first_to = t + SEC; if (!part) press(t, 200000); run(N + 7 * HOUR); sound(); const start_t *s = from_(t); double worst = 0;
    EXPECT(s->end == END_LIMIT, "nothing has happened"); for (int k = 1; k < 4; k++) { const uint64_t at = N + (uint64_t)k * 2 * HOUR; const double late = off(next_after(at - HOUR), at + 18500 * MS); if (late > worst) worst = late; }
    SAID("  a hang in the first steps of a start by the %s: over after %.0f s, and the next changes are %.1f s off at most\n", part ? "timer" : "button", (double)s->awake / 1e6, worst); EXPECT(worst < 1.5, "a hang in the first steps, and the next changes come %.0f s too early or too late", worst); strict(0, NEVER, ALL(5));
}
// A restart that hangs is ended by a watchdog of its own, after a second (esp_restart_noos in ESP-IDF). The next start says ESP_RST_WDT, as after the last watchdog, but the clock has gone on. A frame that has run for days
// must not put it ahead by all these days: each day at 8:00 there is a picture, and somebody who plays with the button gets as many as always
static void clock_goes_on(int part)
{
    static const uint64_t WHEN[] = { 100 * MS, 5 * SEC, 18 * SEC }; const uint64_t t = AT(3, 5, 0); begin(5, "interval=86400\ndaily_at=480"); computer = tells_the_time; W->limit_takes = 2; press(t, 200000); strike(t + WHEN[part], END_LIMIT); run(AT(5, 20, 0)); sound();
    EXPECT(from_(t)->end == END_LIMIT, "nothing has happened"); for (int d = 1; d < 6; d++) EXPECT(pictures(AT(d, 8, 0), AT(d, 8, 2)) == 1, "day %d: no picture at 8:00", d); strict(0, NEVER, ALL(5));
    begin(5, "interval=0"); W->limit_takes = 2; press(t, 200000); strike(t + WHEN[part], END_LIMIT); run(t + 60 * SEC); const int n = played(t + 60 * SEC); EXPECT(n >= 85, "somebody presses and presses, and gets only %d pictures", n);
    SAID("  a watchdog that leaves the clock alone, %4.1f s after a press on the fourth day: a picture at 8:00 each day, and %d for somebody who plays with the button\n", (double)WHEN[part] / 1e6, n);
}
// The supply fails two times in a row, and each time the clock of the chip begins anew, and with it the time of day; the memory stays. The second one comes while that clock says next to nothing, so it cannot be told by it: when the
// start after the first one looks for the list of photos, or as its last thing before it sleeps, or in the picture change of somebody who has pressed once more at once
static void clock_twice(int part)
{
    const uint64_t t = AT(3, 5, 0); begin(5, "interval=86400\ndaily_at=480"); computer = tells_the_time; W->dips = 5; press(t, 200000); strike(t + 5 * SEC, END_DIP);
    if (part < 2) { trap(part ? TO_SLEEP : LIST, t + 5 * SEC, NEVER, 1); W->trap.end = END_DIP; } else { press(t + 5400 * MS, 400 * MS); strike(t + 10300 * MS, END_DIP); }
    run(AT(5, 20, 0)); sound(); const start_t *s = from_(t); EXPECT(s->end == END_DIP && s[1].end == END_DIP, "nothing has happened");
    for (int d = 1; d < 6; d++) EXPECT(pictures(AT(d, 8, 0), AT(d, 8, 2)) == 1, "day %d: no picture at 8:00", d);
    const double wrong = (double)((int64_t)(W->now - W->power) + W->clock - (int64_t)W->now) / 1e6 - MIDNIGHT; EXPECT(wrong > -20 && wrong < 1, "the time of day is lost: it is wrong by %.0f s", wrong);
    SAID("  the clock begins anew two times, %.1f s after each other: a picture at 8:00 each day, and the time of day is %.1f s behind\n", (double)(s[1].at + s[1].awake - s->at - s->awake) / 1e6, -wrong);
}

// ---- a computer that asks at once ----
// A crash has ended a picture change, or it comes just after it, before anybody has written down how that went. The computer at the cable is quick, and asks in the first moments of the next start what is on the screen. The
// frame may say that it does not know (0), but it may not name a photo that is not there
typedef struct { int asked, unsure; } asks_t;
#define A ((asks_t *)(void *)W->own)
static void asks(void)
{
    if (W->now < ALONE) { load(); return; }
    for (int i = 0; i < 1500 && connected(); i++, pause_us(20 * MS)) if (!ask(1, NULL, 0) && memmem(answer, (size_t)answer_len, "\"busy\":false", 12) && ++A->asked) {
        const uint32_t shown = (uint32_t)number("shown"); if (!shown) { A->unsure++; continue; }
        int k = 1; while (k < 5 && id_of(k) != shown) k++;
        EXPECT(W->panel.screen == photo_number((uint32_t)k) && !W->panel.done, "%.0f ms after the start the frame says that photo %d is on the screen, but %s", (double)(W->now - W->boot) / 1e3, k, W->panel.done ? "another one is being drawn over it" : "that is not so");
    }
}
static void asked_at_once(int part)
{
    static const int AT[] = { 100, 1000, 5000, 17000, 18480, 18500, 18520, 18540, 18560, 18600, 18700, 19000 }; asleep_for_days(5, "interval=7200"); const uint64_t t = N; W->quick = part ? 30 * MS : 100 * MS; computer = asks; world_keep(8); int asked = 0, unsure = 0;
    for (size_t m = 0; m < sizeof AT / sizeof *AT; m++) {
        world_back(); memset(A, 0, sizeof *A); plug(t - 10 * SEC, t + 90 * SEC, COMPUTER); strike(t + (uint64_t)AT[m] * MS, END_CRASH); run(t + 300 * SEC); sound(); asked += A->asked; unsure += A->unsure;
        EXPECT(A->asked > 20, "only %d answers", A->asked); EXPECT(pictures(t, t + 100 * SEC) >= 1, "no picture comes any more");
    }
    SAID("  a computer that is there %.0f ms after the start, and a crash in or after a picture change: %d times the frame says what is on the screen, %d times that it does not know\n", (double)W->quick / 1e3, asked - unsure, unsure);
}

// ---- a computer comes when the allowance is used up, and nobody presses the button ----
// Three hangs, one press after the other, and during the last one somebody connects the frame to see what is wrong with it. The last watchdog ends that one as well, and the start after it is by nobody's finger.
// The computer gets its seconds all the same, and then nothing is counted any more
static void it_is_seen(void) { if (W->now < 1000 * SEC) load(); else if (!ask(1, NULL, 0) && memmem(answer, (size_t)answer_len, "\"safe_mode\":false", 17)) W->step = 1; }       // (not shows(): a program that hangs does not answer)
static void plugged_in(int part)
{
    asleep_for_days(5, "interval=0"); W->step = part; computer = it_is_seen; const uint64_t t = W->now + HOUR, end = t + 2600 * SEC; W->stuck_from = t; W->stuck_to = t + 1501 * SEC; W->stuck_dog = true; for (int i = 0; i < 3; i++) press(t + (uint64_t)i * 750 * SEC, 200000);
    plug(t + 1800 * SEC, end, COMPUTER); press(end + 60 * SEC, 200000); run(end + 100 * SEC); sound(); int hangs = 0; for (int i = 0; i < W->starts; i++) hangs += W->start[i].at >= t && W->start[i].end == END_LIMIT; EXPECT(hangs == 3, "%d hangs", hangs);
    EXPECT(W->step == 1, "the allowance is used up, the last watchdog comes, and the computer that is there does not see the frame"); EXPECT(pictures(end + 60 * SEC, end + 90 * SEC) == 1, "after that a press brings no picture");
    SAID("  three hangs use up the allowance, and in the last one a computer comes: after the watchdog it sees the frame, and when it has gone a press brings a picture\n");
}

// ---- crashes that nobody has counted ----
// The count of the crashes comes only after the watchdog, the account of the time, the plan and the panel's pin. What if a start crashes in one of these places, or after the count, on its way to the rest?

// One such crash alone changes nothing: after a press the next one brings a picture, a change that is due comes, and the planned ones come at their time
static void trapped_once(int part)
{
    const int place = part + 1; asleep_for_days(5, "interval=7200"); world_keep(8); const uint64_t t = N - 1200 * SEC;
    press(t, 200000); trap(place, t, NEVER, 1); press(t + 60 * SEC, 200000); run(N + 100 * SEC); sound(); EXPECT(crashes(t, W->now) == 1, "%d crashes", crashes(t, W->now));
    EXPECT(pictures(t + 60 * SEC, t + 85 * SEC) == 1, "one crash %s and one minute later a press does not bring a picture", PLACE[place]); double late = off(next_after(N), N + 18480 * MS);
    EXPECT(late < 1.5, "one crash %s and the planned change comes %.0f s too early or too late", PLACE[place], late); strict(0, NEVER, ALL(5));
    world_back(); trap(place, N - SEC, NEVER, 1); run(N + 4 * HOUR + 100 * SEC); sound(); EXPECT(crashes(N - SEC, W->now) == 1, "%d crashes", crashes(N - SEC, W->now)); late = off(next_after(N), N + 18480 * MS);
    EXPECT(late < 1.5 && pictures(N, W->now) == 3, "one crash %s and the change that is due comes %.0f s too late, %d of 3 pictures", PLACE[place], late, pictures(N, W->now)); strict(0, NEVER, ALL(5));
    SAID("  one crash %-50s a press one minute later brings a picture, and what was due or planned comes %.1f s off\n", PLACE[place], late);
}
// Every start does it, for a week, and nobody is there. Then the reason is gone, and the planned picture comes without a press
static void trapped_always(int part)
{
    const int place = part + 1; asleep_for_days(5, "interval=7200"); const uint64_t end = N + 7 * DAY; trap(place, N - SEC, end, 0); run(end + 2 * DAY + HOUR); sound();
    const int first = starts(N - SEC, N + 600 * SEC), week = starts(N - SEC, end); const sum_t all = sum(N - SEC, end), day = sum(N - SEC, N + DAY); const uint64_t back = next_after(end); int most = 0;
    for (int d = 1; d < 7; d++) { const int n = starts(N + (uint64_t)d * DAY, N + (uint64_t)(d + 1) * DAY); if (n > most) most = n; }
    SAID("  every start crashes %-50s %2d starts at first, %2d on the first day, then %2d a day at most, %3d in a week; our program runs for %4.1f s on the first day, %4.1f s in the week, %4.1f s at a time; works again: %4.1f h later a picture\n", PLACE[place], first,
        starts(N - SEC, N + DAY), most, week, day.awake, all.awake, all.longest, back == NEVER ? 999.0 : (double)(back - end) / 3.6e9);
    EXPECT(first <= (place == TO_SLEEP ? 11 : 9), "%d starts before it rests", first); EXPECT(most <= (place == TO_SLEEP ? 5 : 2) && week <= (place == TO_SLEEP ? 60 : 30), "%d starts on one day, %d in a week", most, week);
    EXPECT(place == TO_SLEEP || (day.awake < 8 && all.awake < 16), "awake for %.0f s on the first day, %.0f s in the week", day.awake, all.awake);
    EXPECT(back < end + DAY + 100 * SEC && pictures(back, back + DAY) >= 12, "the reason is gone, and the frame does not go on as before: the next picture after %.1f h, and %d on the next day", back == NEVER ? 999.0 : (double)(back - end) / 3.6e9, pictures(back, back + DAY)); strict(0, NEVER, ALL(5));
}
// That rest is sleep: whoever comes when the reason is gone has the whole allowance, and it was a part of the rest that was tried when it was over. Two rests, after 15 minutes and after one hour
static void trapped_account(int part)
{
    const int place = part + 1; asleep_for_days(5, "interval=0"); const uint64_t t = W->now + 2 * HOUR; press(t, 200000); trap(place, t, t + 1000 * SEC, 0); run(t + 4700 * SEC); sound(); EXPECT(starts(t + 4000 * SEC, W->now) == 1, "it is not tried after an hour");
    const int n = played(t + 4700 * SEC); SAID("  every start crashes %-50s for 1000 s, and it rests twice: somebody who plays with it afterwards gets %d pictures\n", PLACE[place], n); EXPECT(n > 88, "every start crashes %s it rests, and that is taken for time awake: only %d pictures afterwards", PLACE[place], n);
}
// A start can also stand still in such a place, until the last watchdog comes. That one takes the clock of the chip along, and with it the time of day. After eight of them it rests, and all of that is by the new clock. The time of
// day has to go on, without the hangs that nobody could write down, and the rest is sleep here as well. (Before the watchdog is set nothing would end it: that place is left out)
static double day_ahead(void) { return (double)((int64_t)(W->now - W->power) + W->clock - (int64_t)W->now) / 1e6; }
static void trapped_hang(int part)
{
    const int place = part + ACCOUNT; asleep_for_days(5, "interval=0"); const uint64_t t = W->now + 2 * HOUR; const double before = day_ahead(); press(t, 200000); trap(place, t, NEVER, 8); W->trap.hangs = true;
    run_until_asleep(t + SEC, t + 6000 * SEC); const sum_t s = sum(t, W->now); run(W->now + 1000 * SEC); sound(); const double wrong = day_ahead() - before, lost = place == ACCOUNT ? s.awake : 0; const int n = played(W->now + SEC);
    SAID("  eight starts stand still %-50s %d starts, awake for %5.0f s, then it rests: the time of day is %6.1f s behind afterwards, and somebody who plays with it gets %d pictures\n", PLACE[place], s.starts, s.awake, -wrong, n);
    EXPECT(s.starts == 9 && s.longest > 8, "%d starts, %.1f s at a time", s.starts, s.longest); EXPECT(wrong < 1.5 && wrong > -lost - 5, "eight starts stand still %s and the time of day is wrong by %.0f s", PLACE[place], wrong);
    EXPECT(place != ACCOUNT || n > 88, "eight starts stand still %s it rests, and that is taken for time awake: only %d pictures afterwards", PLACE[place], n);
}
// Somebody presses while it rests: five flashes and one start each time, also if they hold the button for a while; the timer still tries it. The reason is gone: the picture comes at once
static void trapped_press(int part)
{
    const int place = part + 1; asleep_for_days(5, "interval=7200"); const uint64_t t = N + 100 * SEC, end = t + 500 * SEC; trap(place, N - SEC, end, 0);
    for (int i = 0; i < 4; i++) press(t + (uint64_t)i * 100 * SEC, i < 3 ? 200 * MS : 1450 * MS);       // (from 1.5 s on it would be another gesture)
    press(end + 60 * SEC, 200000); run(end + 2 * HOUR); sound();
    for (int i = 0; i < 4; i++) {
        const uint64_t at = t + (uint64_t)i * 100 * SEC; const start_t *s = from_(at); const int n = crashes(at, at + 90 * SEC);
        EXPECT(s && s->at < at + SEC && s->flashes == 5, "every start crashes %s somebody presses, and the light flashes %d times", PLACE[place], s ? s->flashes : -1); EXPECT(n <= (place == TO_SLEEP ? 14 : i < 3 ? 1 : 2), "%d crashes after a press", n);
    }
    EXPECT(pictures(end + 60 * SEC, end + 85 * SEC) == 1, "every start crashes %s the reason is gone, and a press does not bring a picture", PLACE[place]); EXPECT(pictures(end + 60 * SEC, W->now) >= 1, "nothing is planned any more"); strict(0, NEVER, ALL(5));
    SAID("  every start crashes %-50s a press while it rests: five flashes and one start each time; when the reason is gone it brings a picture\n", PLACE[place]);
}
// What else can be wrong at the same time: the panel is in the middle of a picture change when it begins, and its high voltage must not stay on; neither the timer nor the button can be set; a bad contact at the button; the memory
// is lost while it rests; the battery is out for a moment
enum { DRAWING, NO_WAY, CONTACT, FORGETS, BATTERY_OUT, WORSE };
static void trapped_worse(int part)
{
    static const struct { const char *what; int starts; double awake; } P[] = { { "since the middle of a picture change", 40, 30 }, { "and for five hours neither timer nor button can wake it", 400, 120 }, { "and a bad contact is down for 50 ms every 3 s", 1000, 900 },
        { "and the memory says anything after 1000 s", 40, 20 }, { "and the battery is out for a moment after 1000 s", 40, 20 } };
    const int k = part % WORSE, place = part / WORSE + 1; asleep_for_days(5, "interval=7200"); W->most = 5000; const uint64_t t = N, end = t + 10 * HOUR; trap(place, k == DRAWING ? t + 5 * SEC : t - SEC, end, 0);
    if (k == DRAWING) strike(t + 5 * SEC, END_CRASH); else if (k == BATTERY_OUT) strike(t + 1000 * SEC, END_CUT);
    else if (k == NO_WAY) { W->arm_from = W->pin_from = t - SEC; W->arm_to = W->pin_to = t + 5 * HOUR; }
    else if (k == CONTACT) { W->contact_from = t + 100 * SEC; W->contact_to = end; W->contact_every = 3 * SEC; W->contact_for = 50 * MS; }
    else if (k == FORGETS) { run_until_asleep(t + 1000 * SEC, t + 1100 * SEC); EXPECT(W->sleeping, "it should rest now"); any_memory(); }
    run(end + 3 * DAY); sound(); const sum_t s = sum(t - SEC, end); const uint64_t back = next_after(end);
    SAID("  every start crashes %-42s %-56s %3d starts in ten hours, awake for %3.0f s, %4.1f s at a time; works again: %4.1f h later a picture\n", PLACE[place], P[k].what, s.starts, s.awake, s.longest, back == NEVER ? 999.0 : (double)(back - end) / 3.6e9);
    EXPECT(s.starts <= P[k].starts && s.awake < P[k].awake, "every start crashes %s %s: %d starts, awake for %.0f s", PLACE[place], P[k].what, s.starts, s.awake);
    EXPECT(back < end + DAY + 3 * HOUR && pictures(back, back + DAY) >= 11, "the reason is gone, and the frame does not go on: the next picture after %.1f h, and %d on the next day", back == NEVER ? 999.0 : (double)(back - end) / 3.6e9, pictures(back, back + DAY)); strict(0, NEVER, ALL(5));
}

// Each picture change ends in a crash after five seconds, or the supply breaks down then, and the starts after that crash before they are counted. After the rest one comes through, and it would draw again. That is a row as well: later
// and later, and it must not be forgotten why the picture change has ended
static void trapped_between(int part)
{
    const bool dip = part % 2; const int place = part / 2 ? PANEL : ACCOUNT; asleep_for_days(5, "interval=7200"); const uint64_t t = N, end = t + 7 * DAY; W->most = 5000; W->drawing_ends = dip ? END_DIP : END_CRASH; W->drawing_from = t; W->drawing_to = end; trap(place, t, end, 0); W->trap.again = true;
    run(end + 2 * DAY); sound(); const sum_t s = sum(t, end), day = sum(t, t + DAY), last = sum(end - DAY, end); const uint64_t back = next_after(end);
    SAID("  each picture change ends by %-32s and the starts after it crash %-46s %3d drawings begun on the first day, %2d on the seventh, %3d starts in the week, our program runs for %3.0f s; works again: %4.1f h later a picture\n", dip ? "a failure of the supply," : "a crash,", PLACE[place], day.draws, last.draws, s.starts, s.awake, back == NEVER ? 999.0 : (double)(back - end) / 3.6e9);
    EXPECT(day.draws <= 12 && last.draws <= 2 && s.awake < 200, "each picture change ends in a crash that nobody counts, and it is begun %d times on the first day, %d times on the seventh; awake for %.0f s", day.draws, last.draws, s.awake); (void)back;
}

// ---- a button that chatters costs no flash ----
// The settings have a copy of the count of the crashes, a reserve for the case that the memory gets lost which outlives a restart (guard_note). A bad contact presses again and again, for hours or for days, and each time something goes
// wrong. The count goes up and down with that, and a sector of the flash stands some ten thousand erases. So it is saved four times a day at most; and 21 times if the memory is lost each time as well. If one place of the settings takes
// nothing any more, each start may try one page there, and nothing else
extern bool __real_settings_note_crashes(const char *app, uint8_t n); bool __wrap_settings_note_crashes(const char *app, uint8_t n); uint32_t settings_generation(void);
bool __wrap_settings_note_crashes(const char *app, uint8_t n) { const uint32_t before = settings_generation(); const bool ok = __real_settings_note_crashes(app, n); if (settings_generation() != before) { W->notes++; W->noted = n; } return ok; }
static uint32_t worn_most(void) { uint32_t most = 0; for (int k = 0; k < 3; k++) if (W->wear[CFG_OFFSET / 4096 + k] > most) most = W->wear[CFG_OFFSET / 4096 + k]; return most; }
static const struct { const char *what; int dip; bool hangs, row; } FAULT[] = { { "every picture change crashes", 3, false, false }, { "the supply breaks down at every picture change", 1, false, false }, { "... and the memory is lost each time", 2, false, false },
    { "the panel hangs at every picture change", 0, true, false }, { "every start crashes, only safe mode works", 0, false, true } };
enum { FAULTS = sizeof FAULT / sizeof FAULT[0] };
static void chatters(int part)
{
    const typeof(FAULT[0]) f = FAULT[part % FAULTS]; const bool rare = part / FAULTS == 1, worn = part / FAULTS == 2; const int days = rare ? 3 : 1; asleep_for_days(5, "interval=7200"); W->most = 30000; const uint64_t t = W->now + SEC, end = t + (rare ? 3 * DAY : 6 * HOUR);
    W->contact_from = t; W->contact_to = end; W->contact_every = rare ? 300 * SEC : 20 * SEC; W->contact_for = 50 * MS; if (worn) { W->worn = CFG_OFFSET / 4096 + 1; W->worn_from = t; }
    if (f.dip) { W->dip = f.dip; W->dip_from = t; W->dip_to = end; } else if (f.hangs) { W->hang_from = t; W->hang_to = end; } else world_lie(t, end, PHOTOS_OFFSET, 0x10000, LIE_CRASH);
    const uint32_t notes = W->notes, work = W->cfg_work, wear = worn_most(); run(end); sound(); const sum_t s = sum(t, end); const uint32_t saved = W->notes - notes, commands = W->cfg_work - work, erased = worn_most() - wear;
    SAID("  a contact every %3d s for %2.0f h, %-46s%s %5d starts, %4d crashes; their count is saved %2u times, %4u commands to the flash for it, no sector erased more than %u times\n", rare ? 300 : 20, (double)(end - t) / 3.6e9, f.what,
        worn ? ", one place of the settings takes nothing:" : ":", s.starts, s.crashes, saved, commands, erased);
    EXPECT(s.crashes > 40, "only %d crashes", s.crashes); EXPECT(saved <= (uint32_t)days * (f.dip == 2 ? 21 : 4), "the count of the crashes is saved %u times in %.0f h", saved, (double)(end - t) / 3.6e9);
    EXPECT(commands <= 40 * saved + (worn ? (uint32_t)s.starts : 0) && erased <= 1 + saved / 4, "%u commands to the flash for %u savings, and one sector is erased %u times", commands, saved, erased);
}
// What that copy says after a row. The number stays there for a day, and goes when there has been nothing to save for so long. If the memory is lost sooner, the next crash counts on from it (DESIGN.md, section 10): safe mode comes at
// the first one, and the frame rests for an hour more. A press brings the picture at once. After that day it is a crash like any other: without that memory the plan begins anew in any case, and the next change is one interval later
static void reserve(int part)
{
    const int after = part ? 26 : 20; begin(3, "interval=3600"); run(DAY); sound(); const uint64_t t = W->wake_timer; const uint32_t notes = W->notes; EXPECT(t && !W->noted, "it has not crashed yet, and %d is noted", W->noted);
    world_lie(t - SEC, t + 600 * SEC, PHOTOS_OFFSET, 0x10000, LIE_CRASH); run(t + (part ? 23 : 19) * HOUR); sound(); EXPECT(crashes(t, W->now) == 4 && pictures(t, W->now) >= 17, "%d crashes, and %d pictures after that", crashes(t, W->now), pictures(t, W->now));
    EXPECT(W->notes - notes == 3 && W->noted == 4, "a row of four crashes: saved %u times, and %d is noted afterwards", W->notes - notes, W->noted); run(t + (uint64_t)after * HOUR - 100 * SEC); sound();
    EXPECT(W->notes - notes == (part ? 4 : 3) && W->noted == (part ? 0 : 4), "%d is noted after %d h, and it has been saved %u times", W->noted, after, W->notes - notes); const uint64_t at = W->wake_timer; EXPECT(W->sleeping && at, "it should sleep now"); world_keep(2);
    double came[2]; for (int pressed = 0; pressed < 2; pressed++) { world_back(); strike(at + 100 * MS, END_DIP); W->dips = 2; if (pressed) press(at + 60 * SEC, 200000); run(at + DAY); sound(); came[pressed] = off(next_after(at), at); EXPECT(crashes(at, W->now) == 1 && pictures(at, W->now) >= 21, "%d crashes and %d pictures on the day after that", crashes(at, W->now), pictures(at, W->now)); }
    SAID("  a row of four crashes; %d h later the supply breaks down at a planned change, and the memory is lost: %d is noted then, the picture comes %4.0f s later by itself, %2.0f s later if somebody presses after a minute\n", after, part ? 0 : 4, came[0], came[1]);
    EXPECT(fabs(came[0] - (part ? 3600 : 7200)) < 60 && came[1] < 90, "the picture comes after %.0f s, with a press after %.0f s", came[0], came[1]);
}

// The supply fails now and then, for an hour each time, and nothing is wrong in between. These crashes are not in a row, also if they take the memory with them that knows it. So as many pictures come on each day as if it stays
static void now_and_then(int part)
{
    static const int EVERY[] = { 5, 12, 23 }; enum { DAYS = 14 }; const int every = EVERY[part]; int n[2][DAYS]; char days[2][100];
    for (int lost = 0; lost < 2; lost++) {
        begin(5, "interval=3600"); run(DAY); sound(); W->most = 3000; const uint64_t t = W->now; W->dip = lost ? 2 : 1;
        for (int k = 0; k * every < DAYS * 24; k++) { run(t + (uint64_t)(k * every) * HOUR); W->dip_from = W->now + SEC; W->dip_to = W->now + 3500 * SEC; run(W->dip_to + SEC); }
        run(t + DAYS * DAY); sound(); for (int d = 0, o = 0; d < DAYS; d++) o += snprintf(days[lost] + o, sizeof days[lost] - (size_t)o, " %d", n[lost][d] = pictures(t + (uint64_t)d * DAY, t + (uint64_t)(d + 1) * DAY));
    }
    SAID("  a picture each hour, and the supply fails for one hour out of %2d. Pictures on each day:%s; if the memory is lost each time:%s\n", every, days[0], days[1]);
    for (int d = 0; d < DAYS; d++) EXPECT(n[1][d] >= n[0][d] - 1 && n[0][d] >= 18, "the supply fails for one hour out of %d: %d pictures on day %d, and %d if the memory is lost each time (%s)", every, n[0][d], d + 1, n[1][d], days[1]);
}

// ---- the first start of a new copy ----
// Every start crashes, and somebody puts the same program on the frame once more, which repairs it. The page starts it by the lines of the cable; or by the watchdog of the chip, if the frame was put into its loader with the button.
// What has been counted before is not the doing of this copy, wherever that is written. It confirms itself, there is no safe mode, and a press brings a picture. What it does later counts as always
static void after_repair(void) { if (W->now < 1000 * SEC) { load(); return; } long *v = (long *)(void *)W->own; pause_us(3 * SEC); if (!ask(1, NULL, 0)) { v[0]++; v[1] = number("crashes"); v[2] = !shows("\"safe_mode\":false"); } }
static void new_copy(int part)
{
    static const char *const KNOWN[] = { "eight crashes are counted", "eight crashes are counted, and only the settings know it", "eight starts have crashed before they were counted" }; const bool lines = part % 2 == 0; const int known = part / 2;
    if (known < 2) { row_of(1, "interval=3600"); run_until_asleep(B + 300 * SEC, B + 400 * SEC); } else { asleep_for_days(3, "interval=7200"); B = N; trap(ACCOUNT, N - SEC, N + 300 * SEC, 0); run_until_asleep(N + 300 * SEC, N + 400 * SEC); }
    sound(); EXPECT(W->sleeping && crashes(B - SEC, W->now) == 8, "it should rest after eight crashes, not %d", crashes(B - SEC, W->now)); if (known == 1) any_memory();
    const uint64_t t = W->now, out = t + 100 * SEC; W->usb_to = t; on_trial(); if (!lines) limit_reached(); computer = after_repair; plug(t, out, COMPUTER); press(out + 60 * SEC, 200000); run(out + 3 * HOUR); sound(); const long *v = (const long *)(const void *)W->own;
    EXPECT(W->ota == ESP_OTA_IMG_VALID && starts(t, out + 50 * SEC) == 1, "%s, and the same program once more, started by the %s: it does not confirm itself", KNOWN[known], lines ? "lines" : "watchdog");
    EXPECT(v[0] == 1 && !v[1] && !v[2], "%s, and the same program once more, started by the %s, is held responsible: crashes %ld, safe mode %ld (%ld answers)", KNOWN[known], lines ? "lines" : "watchdog", v[1], v[2], v[0]);
    EXPECT(pictures(out + 60 * SEC, out + 85 * SEC) == 1 && pictures(t, W->now) >= 2, "a press brings no picture"); run_until_asleep(W->now, W->now + HOUR); const uint64_t again = W->wake_timer; W->usb_from = again - SEC; W->usb_to = NEVER; run(again + 600 * SEC); sound();
    EXPECT(crashes(again, W->now) == 8, "later it crashes in each start, and rests after %d of them", crashes(again, W->now)); SAID("  %-56s then the same program once more, started by the %-9s it confirms itself, crashes 0; later it rests after eight crashes, as always\n", KNOWN[known], lines ? "lines:" : "watchdog:");
}
// But a copy that crashes on trial has had its one try. With a record that does not say for sure that it is the first start, the crash before it counts: that may have been its own. And if the loader can neither write down that a
// copy has failed nor start anything else, that copy comes again and again, and has to come to rest like any other
static void bad_copy(int part)
{
    static const struct { const char *what; int state; bool crashes, no_other, uncounted; } P[] = { { "crashes in its first start", ESP_OTA_IMG_PENDING_VERIFY, true, false, false }, { "is started by the watchdog, and its record still says NEW", ESP_OTA_IMG_NEW, false, false, false },
        { "is started by the watchdog, and its record is torn", 0x401, false, false, false }, { "crashes before the count, and its record is torn", 0x401, false, false, true }, { "crashes in each start, and there is nothing else", ESP_OTA_IMG_PENDING_VERIFY, true, true, false } };
    const typeof(P[0]) p = P[part]; asleep_for_days(3, "interval=7200"); const uint64_t t = W->now + SEC, end = t + 3 * DAY; run(t); on_trial(); limit_reached(); W->ota = p.state; W->no_other = p.no_other; if (p.crashes) { W->usb_from = t; W->usb_to = end; } if (p.uncounted) trap(ACCOUNT, t, end, 0);
    run(end + DAY + HOUR); sound(); const sum_t s = sum(t, end);
    SAID("  the same program once more, and it %-58s %s after %d start%s\n", p.what, W->ota == ESP_OTA_IMG_ABORTED ? "the loader takes the other one" : W->ota == ESP_OTA_IMG_INVALID ? "it goes back" : "it comes to rest", s.starts, p.no_other ? "s in three days, and works when the reason is gone" : s.starts > 1 ? "s" : "");
    if (p.no_other) EXPECT(s.starts <= 80 && s.awake < 60 && W->ota == ESP_OTA_IMG_VALID && pictures(end, W->now) >= 1, "%d starts in three days, awake for %.0f s, and then %d pictures", s.starts, s.awake, pictures(end, W->now)); else EXPECT(s.starts == (p.uncounted ? 9 : 1) && W->ota == (p.crashes ? ESP_OTA_IMG_ABORTED : ESP_OTA_IMG_INVALID), "%d starts, and the state %#x", s.starts, (unsigned)W->ota);
}

static const story_t STORY[] = { FAILS(one_failure, HOWS, "a press does not bring a picture"), FAILS(one_failure_due, HOWS, "the picture that was due does not come"), FAILS(allowance, 7, "s of the allowance"), FAILS(review, 2, "one minute later brings no picture"), TOLD(hang, 6),
    FAILS(later, ROWS, "the frame gives up"), FAILS(recovers, ROWS, "gone after"), FAILS(new_row, 2, "the frame tries again after"), FAILS(any_moment, 3, "it starts again and again"), FAILS(without_end, 4, "the frame gives up"), FAILS(first_steps, 2, "in the first steps, and the next changes come"), FAILS(clock_goes_on, 3, "no picture at 8:00"), FAILS(clock_twice, 3, "no picture at 8:00"), FAILS(at_once, ROWS, "the light flashes"), FAILS(forgets, 3 * ROWS, "the frame does not come back"), FAILS(one_bit, 16, "of the memory is wrong"), FAILS(finger, 10, "when that is over the first picture comes"), FAILS(visitor, 3, "at a computer: again_s"), FAILS(plugged_in, 1, "does not see the frame"), FAILS(asked_at_once, 2, "the frame says that photo"), FAILS(each_minute, 3, "in light sleep for"),
    FAILS(trapped_once, PLACES, "one crash"), FAILS(trapped_always, PLACES, "it starts again and again"), FAILS(trapped_account, PLACES, "it starts again and again"), FAILS(trapped_hang, 4, "eight starts stand still"), FAILS(trapped_press, PLACES, "it starts again and again"), FAILS(trapped_worse, 4 * WORSE, "it starts again and again"), FAILS(trapped_between, 4, "it starts again and again"), FAILS(chatters, 3 * FAULTS, "the count of the crashes is saved"), TOLD(reserve, 2), TOLD(now_and_then, 3), FAILS(new_copy, 6, "the same program once more"), TOLD(bad_copy, 5) };
int main(int n, char **v) { return tell(n, v, STORY, (int)(sizeof STORY / sizeof *STORY)); }
