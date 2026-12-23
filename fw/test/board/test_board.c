// SPDX-License-Identifier: MIT
// Stories: the whole firmware on the simulated board (board.c), for days, with one thing going wrong in each of them. What is checked is what an owner
// or a battery would notice: which pictures were on the screen, when, and how long the chip was awake. usage: board [-v] [STORY ...]
#define BOARD_ITSELF
#include "world.h"
#include "../../main/board.h"
#include <math.h>
#include <sys/wait.h>
#include <unistd.h>

#define EXPECT(ok, ...) do { if (!(ok)) { printf("REASON "); printf(__VA_ARGS__); printf("   [%s:%d: %s]\n", __FILE__, __LINE__, #ok); fflush(stdout); _exit(1); } } while (0)
#define SAID(...) do { printf(__VA_ARGS__); } while (0)

// ---- the computer's part ----
static bool verbose;
static int photos; static char settings[200];
static bool shows(const char *text) { return ask(1, NULL, 0) == 0 && memmem(answer, (size_t)answer_len, text, strlen(text)); }
static long number(const char *key)          // from the last INFO
{
    char k[40]; int n = snprintf(k, sizeof k, "\"%s\":", key);
    const char *p = memmem(answer, (size_t)answer_len, k, (size_t)n);
    return p ? strtol(p + n, NULL, 10) : -999;
}
static void wait_idle(void) { while (connected() && !shows("\"busy\":false")) pause_us(300000); }
static void load(void)                        // photos 1..n and the settings; then the cable comes out at the time the story says
{
    for (; W->step < photos; W->step++) EXPECT(upload((uint32_t)W->step + 1) == 0, "photo %d was not taken", W->step + 1);
    if (W->step == photos) { EXPECT(!ask(0x50, settings, (int)strlen(settings)), "settings were not taken"); W->step++; }
}
static void begin(int n, const char *set)     // a frame with n photos; from minute 10 on it is on its own
{
    world_new(); W->verbose = verbose; photos = n; snprintf(settings, sizeof settings, "%s", set);
    press(30 * SEC, 200000); plug(20 * SEC, 600 * SEC, COMPUTER); computer = load;
}
#define ALONE (600 * SEC)
#define PHOTO(i) ((W->pic[i].photo & 0xF0000000u) == 0x50000000u ? (int)(W->pic[i].photo & 0xFFFFFF) : 0)
static uint32_t photo_number(uint32_t n) { return 0x50000000u + n; }

// ---- what happened ----
typedef struct { double awake, light, panel, mah, days, longest; int starts, draws, crashes; } sum_t;
static sum_t sum(uint64_t from, uint64_t to)
{
    sum_t s = { .days = (double)(to - from) / DAY };
    for (int i = 0; i < W->starts; i++) {
        const start_t *t = &W->start[i];
        if (t->at < from || t->at >= to) continue;
        s.awake += t->awake / 1e6; s.light += t->light / 1e6; s.panel += t->panel / 1e6; s.starts++; s.draws += t->draws;
        s.crashes += t->end == END_CRASH || t->end == END_WATCHDOG;
        if (t->alone / 1e6 > s.longest) s.longest = t->alone / 1e6;
    }
    // the assumptions of tools/battery_estimate.py: processor 25 mA, light sleep 0.4 mA, panel 10 mA, deep sleep 0.03918 mA
    s.mah = ((s.awake - s.light) * 25 + s.light * 0.4 + s.panel * 10 + s.days * 86400 * 0.03918) / 3600 / s.days;
    return s;
}
static void report(const char *what, sum_t s) { SAID("  %-66s %4d starts, %3d refreshes, %2d crashes; per day %6.0f s awake, %5.2f mAh; longest %5.1f s\n", what, s.starts, s.draws, s.crashes, s.awake / s.days, s.mah, s.longest); }
static void sound(void)
{
    EXPECT(!*W->error, "%s", W->error);
}
static void rounds_complete(uint64_t from, int n)     // from then on: every photo once before any photo again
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
static int pictures(uint64_t from, uint64_t to) { int n = 0; for (int i = 0; i < W->pics; i++) n += W->pic[i].at >= from && W->pic[i].at < to && PHOTO(i); return n; }

// ---- stories ----
static void rotation(void)
{
    begin(5, "interval=3600"); run(5 * DAY); sound();
    sum_t s = sum(ALONE, 5 * DAY); report("a new picture every hour, nothing goes wrong", s);
    int want = (int)((5 * DAY - ALONE) / HOUR);
    EXPECT(pictures(ALONE, 5 * DAY) >= want - 1, "%d pictures in 5 days", pictures(ALONE, 5 * DAY));
    EXPECT(s.mah < 2.5 && s.longest < 20, "%.2f mAh a day, awake for %.1f s", s.mah, s.longest);
    rounds_complete(ALONE, 5);
    begin(5, "interval=0"); run(5 * DAY); sound(); s = sum(ALONE, 5 * DAY); report("rotation off", s);
    EXPECT(!s.starts, "%d starts although nothing is to be done", s.starts);
}
// The computer comes back at the end of a story, and somebody presses the button: does the frame say that all is well?
static void look(void)
{
    if (W->now < ALONE) { load(); return; }
    wait_idle(); W->step = 1000;
    EXPECT(shows("\"store\":\"ok\"") && shows("\"settings_ok\":true") && shows("\"safe_mode\":false") && number("photos") == photos,
           "with a computer again: store, settings, safe mode or the %ld photos are not in order: %.600s", number("photos"), answer);
}
static void and_look(uint64_t at) { plug(at - 20 * SEC, at + 300 * SEC, COMPUTER); press(at, 200000); computer = look; }
static void looked(void) { EXPECT(W->step == 1000, "the frame did not answer the computer at the end"); }
static void hang(void)
{
    begin(3, "interval=3600"); W->hang_from = ALONE; W->hang_to = 10 * DAY; and_look(10 * DAY + HOUR); run(10 * DAY + 2 * HOUR); sound(); looked();
    sum_t a = sum(ALONE, DAY), b = sum(DAY, 10 * DAY);
    report("the panel driver never comes back: first day", a); report("... the nine days after", b);
    EXPECT(a.awake < 1500 && b.awake / b.days < 120, "awake for %.0f s on the first day, then %.0f s a day", a.awake, b.awake / b.days);
    begin(3, "interval=3600"); W->busy_from = ALONE; W->busy_to = 100 * DAY; run(10 * DAY); sound();
    b = sum(DAY, 10 * DAY); report("the panel stays busy for good: after the first day", b);
    EXPECT(b.awake / b.days < 1500, "awake for %.0f s a day", b.awake / b.days);
}
static void timer(void)
{
    begin(3, "interval=3600"); W->arm_from = ALONE; W->arm_to = 5 * HOUR; press(6 * HOUR, 200000); run(6 * HOUR); sound();
    sum_t a = sum(ALONE, 6 * HOUR); report("the timer cannot be armed", a);
    EXPECT(a.awake < 200, "awake for %.0f s in six hours, %d starts", a.awake, a.starts);
}
static void crash(void)
{
    const double AFTER[] = { 1, 19, 21, 50, 77, 119, 200 };
    for (int i = 0; i < 7; i++) {
        begin(3, "interval=3600"); W->crash_after = (uint64_t)(AFTER[i] * 1e6); W->crash_from = ALONE; W->crash_to = 100 * DAY;
        // something keeps it awake long enough to crash each time: a panel that stays busy does
        W->busy_from = ALONE; W->busy_to = 100 * DAY;
        run(2 * DAY); sound();
        char t[80]; snprintf(t, sizeof t, "a crash %.0f s after every start", AFTER[i]);
        sum_t a = sum(ALONE, 2 * DAY); report(t, a);
        EXPECT(a.awake / a.days < 2000, "awake for %.0f s a day, %d crashes", a.awake / a.days, a.crashes);
    }
}
static void unreadable(void)
{
    begin(3, "interval=3600"); W->bad_photo = photo_number(3); W->bad_from = ALONE; W->bad_to = 4 * HOUR + ALONE; run(DAY); sound();
    report("one of three photos cannot be read for four hours", sum(ALONE, DAY));
    rounds_complete(ALONE, 3);
}

static char where[120];
static void ask_settings(void)
{
    if (W->now < ALONE) { load(); return; }
    wait_idle(); W->step = 1000;
    EXPECT(shows("\"settings_ok\":true") && number("interval") == 3600 && number("daily_at") == 481 && shows("\"name\":\"Oma\""),
           "%s: the owner's settings are gone: %.*s", where, answer_len, answer);
}
// One bit is read wrong, once, somewhere in the settings: at an ordinary start, and at the first start of a new version on trial. ESP-IDF's settings
// storage erases an entry whose checksum does not fit, for good, and then says that it never existed.
static void bit(void)
{
    begin(2, "interval=3600\nname=Oma\ndaily_at=481"); run(ALONE + 60 * SEC); sound();
    EXPECT(W->sleeping, "the frame should sleep now");
    world_keep(4);
    static uint8_t before[CFG_SIZE]; memcpy(before, W->flash + CFG_OFFSET, CFG_SIZE);
    int places = 0, back = 0, kept_ = 0;
    for (int trial = 0; trial < 2; trial++)
        for (uint32_t i = trial; i < CFG_SIZE * 8; i += 5) {
            if (before[i / 8] == 0xFF) continue;                                  // nothing is written there
            world_back();
            W->flip = CFG_OFFSET * 8 + i; W->flip_at = W->now;
            uint64_t t = W->now + 2 * HOUR;
            if (trial) { W->ota = ESP_OTA_IMG_PENDING_VERIFY; W->cut_at = W->now + SEC; }
            places++;
            run(t); sound();
            if (W->ota == ESP_OTA_IMG_VALID) {
                kept_ += trial;
                computer = NULL; W->step = 0; plug(t - 20 * SEC + 2 * HOUR, t + 3 * HOUR, COMPUTER); press(t + 2 * HOUR, 200000);
                snprintf(where, sizeof where, "bit %u of byte 0x%x was read wrong once%s", i % 8, i / 8, trial ? " while a new version was on trial, and it confirmed itself" : "");
                computer = ask_settings; run(t + 2 * HOUR + 30 * SEC); sound();
                EXPECT(W->step == 1000, "the frame did not answer");
            } else {
                back++;
                EXPECT(!memcmp(before, W->flash + CFG_OFFSET, CFG_SIZE), "the new version went back, but has changed the settings storage (bit %u of byte 0x%x read wrong once)", i % 8, i / 8);
            }
        }
    SAID("  %d single wrong bits in the settings storage: the owner's settings are in force afterwards (new versions: %d confirmed, %d went back)\n", places, kept_, back);
}

static const struct { const char *name; void (*run)(void); } STORY[] = { { "rotation", rotation }, { "hang", hang }, { "timer", timer }, { "crash", crash }, { "unreadable", unreadable }, { "bit", bit } };
int main(int n, char **v)
{
    int bad = 0, first = 1;
    if (n > 1 && !strcmp(v[1], "-v")) { verbose = true; first = 2; }
    for (size_t i = 0; i < sizeof STORY / sizeof STORY[0]; i++) {
        bool on = first == n;
        for (int k = first; k < n; k++) on |= !strcmp(v[k], STORY[i].name);
        if (!on) continue;
        printf("%s\n", STORY[i].name); fflush(stdout);
        pid_t p = fork(); int st;
        if (!p) { STORY[i].run(); fflush(stdout); _exit(0); }
        waitpid(p, &st, 0);
        if (st) { bad = 1; printf("  FAILED: %s\n", STORY[i].name); }
    }
    printf(bad ? "BOARD: FAILED\n" : "board: all stories passed\n");
    return bad;
}
