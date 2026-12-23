// SPDX-License-Identifier: MIT
// What the stories on the simulated board (test_board.c, test_chance.c) have in common: the computer's part and the look back at what happened.
#pragma once
#define BOARD_ITSELF
#include "world.h"
#include "../../main/board.h"
#include "../../main/proto_core.h"
#include <math.h>
#include <sys/wait.h>
#include <unistd.h>

#define EXPECT(ok, ...) do { if (!(ok)) { printf("REASON "); printf(__VA_ARGS__); printf("   [%s:%d: %s]\n", __FILE__, __LINE__, #ok); fflush(stdout); _exit(1); } } while (0)
#define SAID(...) do { printf(__VA_ARGS__); } while (0)

// ---- the computer's part ----
static bool verbose;
static int photos; static char settings[200];
static inline bool shows(const char *text) { return ask(1, NULL, 0) == 0 && memmem(answer, (size_t)answer_len, text, strlen(text)); }
static inline long number(const char *key)          // from the last INFO
{
    char k[40]; int n = snprintf(k, sizeof k, "\"%s\":", key);
    const char *p = memmem(answer, (size_t)answer_len, k, (size_t)n);
    return p ? strtol(p + n, NULL, 10) : -999;
}
static inline void wait_idle(void) { while (connected() && !shows("\"busy\":false")) pause_us(300000); }
static inline void load(void)                        // photos 1..n and the settings; then the cable comes out at the time the story says
{
    for (; W->step < photos; W->step++) EXPECT(upload((uint32_t)W->step + 1) == 0, "photo %d was not taken", W->step + 1);
    if (W->step == photos) { EXPECT(!ask(0x50, settings, (int)strlen(settings)), "settings were not taken"); W->step++; }
}
static inline void begin(int n, const char *set)     // a frame with n photos; from minute 10 on it is on its own
{
    world_new(); W->verbose = verbose; photos = n; snprintf(settings, sizeof settings, "%s", set);
    press(30 * SEC, 200000); plug(20 * SEC, 600 * SEC, COMPUTER); computer = load;
}
#define ALONE (600 * SEC)
#define PHOTO(i) ((W->pic[i].photo & 0xFF000000u) == PHOTO_MARK ? (int)(W->pic[i].photo & 0xFFFFFF) : 0)
static inline uint32_t photo_number(uint32_t n) { return PHOTO_MARK + n; }

// ---- what happened ----
typedef struct { double awake, light, panel, mah, days, longest; int starts, draws, crashes; } sum_t;
static inline sum_t sum(uint64_t from, uint64_t to)
{
    sum_t s = { .days = (double)(to - from) / DAY };
    for (int i = 0; i < W->starts; i++) {
        const start_t *t = &W->start[i];
        if (t->at < from || t->at >= to) continue;
        s.awake += t->awake / 1e6; s.light += t->light / 1e6; s.panel += t->panel / 1e6; s.starts++; s.draws += t->draws;
        s.crashes += t->end == END_CRASH || t->end == END_WATCHDOG || t->end == END_DIP;
        if (t->alone / 1e6 > s.longest) s.longest = t->alone / 1e6;
    }
    // the assumptions of tools/battery_estimate.py: processor 25 mA, light sleep 0.4 mA, panel 10 mA, deep sleep 0.03918 mA
    s.mah = ((s.awake - s.light) * 25 + s.light * 0.4 + s.panel * 10 + s.days * 86400 * 0.03918) / 3600 / s.days;
    return s;
}
static inline void report(const char *what, sum_t s) { SAID("  %-66s %4d starts, %3d refreshes, %2d crashes; per day %6.0f s awake, %5.2f mAh; longest %5.1f s\n", what, s.starts, s.draws, s.crashes, s.awake / s.days, s.mah, s.longest); }
static inline void sound(void)
{
    EXPECT(!*W->error, "%s", W->error);
}
static inline void rounds_complete(uint64_t from, int n)     // from then on: every photo once before any photo again
{
    unsigned long long seen = 0; int k = 0, before = 0, complete = 0;
    for (int i = 0; i < W->pics; i++) {
        int p = PHOTO(i);
        if (!p) continue;
        if (W->pic[i].at < from) { before = p; continue; }
        EXPECT(!(seen >> p & 1), "photo %d came again before all %d had been shown (picture %d)", p, n, i);
        if (k == 0 && complete && n > 1) EXPECT(p != before, "photo %d twice in a row", p);
        seen |= 1ull << p; before = p;
        if (++k == n) { k = 0; seen = 0; complete++; }
    }
    EXPECT(complete > 0, "not one complete round");
}
static inline int pictures(uint64_t from, uint64_t to) { int n = 0; for (int i = 0; i < W->pics; i++) n += W->pic[i].at >= from && W->pic[i].at < to && PHOTO(i); return n; }
