// SPDX-License-Identifier: MIT
// The cases in which the fifth review has seen version 1.4.0 lose, hide or refuse the settings although only one of their three places was out of order. The same stories run with the code of 1.4.0,
// where each has to fail and say why in a line that begins with REASON, and with the present one, where they have to pass. They begin with a frame as 1.4.0 has left it, and it is told only from
// outside: what the frame says, what it says after the next start, and what has become of the flash.
//   test_review5 PART    exit 0 = the rule holds, 1 = it is broken
#include "simcfg.h"
#include "formats.h"
#include "../main/guard.h"
#include "../main/settings.h"
#include <stdarg.h>

static __attribute__((noreturn, format(printf, 1, 2))) void reason(const char *f, ...) { va_list a; printf("REASON "); va_start(a, f); vprintf(f, a); va_end(a); puts(""); exit(1); }
static __attribute__((noreturn)) void no_story(const char *why_not) { printf("the story cannot be told: %s\n", why_not); exit(2); }

static void frame(bool trial)                      // the owner has chosen 7200 s. The version on it is confirmed, or a new one is on its first start
{
    const fmt_settings_t s = { .interval = 7200, .shuffle = 1, .name = "Grandma", .daily_at = 555, .zone = 60 };
    calm(); weaks = 0; memset(chip, 0xFF, sizeof chip); memset(wear, 0, sizeof wear); forget(POWER_ON);
    for (int i = 0; i < 3; i++) format_settings(chip[i], &(fmt_record_t){ .generation = 4, .photos = 2, .settings = s });
    fmt_note_t n = { .kind = 2, .build = build, .records = 9, .spare = 255, .witness = 255, .settings_gen = 4, .settings = s };
    memcpy(n.mac, mac, 6);
    format_note(chip[NOTE], &n);
    record = trial ? ESP_OTA_IMG_PENDING_VERIFY : ESP_OTA_IMG_VALID;
}
static void boot(void)                             // as main.c does it; the first pass of its loop as well
{
    guard_early(); if (guard_settings()) settings_init();
    guard_boot();
    if (guard_version() != VERSION_TRIAL) settings_allow(true);
}
static const char *HOW[] = { "after a wake-up", "after a restart", "after a power failure" };
static void breaks(int s, int what, int how, long from) { wrong.from = from; wrong.to = 1 << 30; wrong.what = what; wrong.how = how; wrong.where = 1 << s; }
static uint32_t shown(void) { return settings_loaded() ? g_settings.interval_s : 1; }           // 1: it says that it does not know

// F1: one place stops answering at any access of a saving, and comes back later: with the next start, or not before the one after that. What the frame says after the saving is what it finds then
static void saving(void)
{
    long tried = 0, saved = 0, refused = 0;
    for (int s = 0; s < 3; s++) for (int start = 0; start < 3; start++) for (int late = 0; late < 2; late++) for (long at = 0, n = 0; at <= n; at++) {
        frame(false); boot();
        if (shown() != 7200) no_story("the frame does not know its settings");
        calm();
        if (at) breaks(s, READS | WRITES | ERASES, 0, at);
        g_settings.interval_s = 3600;
        const bool ok = settings_save();
        if (!at) n = calls;
        const uint32_t says = shown();
        if (says == 1 || (ok && says != 3600)) reason("F1: place %d stops answering at access %ld of a saving, that is said to be %s, and then the frame %s", s, at, ok ? "done" : "refused", says == 1 ? "does not know its settings" : "shows the old ones");
        for (int i = 0; i < 2 + late; i++) {
            const long from = wrong.from;
            calm();
            if (!i && late && from) breaks(s, READS | WRITES | ERASES, 0, 1);
            forget(i ? RESTARTS : (start_t)start); boot();
            if (shown() != says) reason("F1: place %d stops answering at access %ld of a saving, that is said to be %s, and the interval is shown as %u. %s it is %u", s, at, ok ? "done" : "refused", says, HOW[start], shown());
        }
        tried++; saved += ok; refused += !ok;
    }
    printf("%ld savings while a place stopped answering, %ld done, %ld refused: what the frame said was in force after every start\n", tried, saved, refused);
}

// F4: no place can be erased, and one of the three may have nothing in it. A version that cannot save anything there must not be kept
static bool on_trial(void)                         // true: it is kept
{
    if (setjmp(out)) return false;
    boot();
    for (volatile uint32_t ms = 300; ms < 20000; ms += 20) {
        now_us = ms * 1000LL;
        if (guard_confirm_update((health_t){ .store = true, .settings = settings_loaded(), .tasks = true, .usb = true }, ms)) return true;
    }
    return false;
}
static void quorum(void)
{
    int kept_ = 0, back = 0;
    for (int how = 0; how < 4; how++) for (int absent = -1; absent < 3; absent++) for (int fails = 0; fails < 2; fails++) {          // how: the erase says no; it says yes and does nothing; one cell stays; the end stays
        frame(true);
        if (absent >= 0) memset(chip[absent], 0xFF, 4096);
        if (fails) { wrong.from = 1; wrong.to = 1 << 30; wrong.what = ERASES; wrong.how = (int[]){ 0, 1, 4, 5 }[how]; wrong.where = 7; }
        const bool kept = on_trial();
        int saved = 0;
        for (int i = 0; kept && i < 40; i++) { const settings_t old = g_settings; g_settings.daily_min = (uint16_t)(55 + i); if (settings_save()) saved++; else g_settings = old; }
        if (kept && saved < 40) reason("F4: %s, %s; the new version is kept, and of 40 changes of the owner %d are saved", fails ? "no place can be erased" : "all places can be erased", absent < 0 ? "none is empty" : "one is empty", saved);
        if (!kept && !fails) reason("F4: every place works, %s, and the new version is not kept", absent < 0 ? "none is empty" : "one is empty");
        if (!kept && end != WENT_BACK) no_story("it neither stays nor goes back");
        if (kept) kept_++; else back++;
    }
    printf("%d trials kept, %d not: whatever was kept can save\n", kept_, back);
}

// F5: one place cannot be read, or not rightly, for one start. Nothing is written into it. Then it works again, and one bit of another place is wrong: with or without a wake-up in between
static void readgap(void)
{
    static uint8_t was[4096];
    long tried = 0;
    for (int s = 0; s < 3; s++) for (int how = 0; how < 8; how++) for (int between = 0; between < 2; between++) for (int start = 0; start < 3; start++) for (int o = 1; o < 3; o++) for (int bit = 0; bit < 164 * 8; bit += how == 0 ? 7 : 61) {
        frame(false);
        for (int i = 0; between && i < 2; i++) { boot(); calm(); forget(WAKES); }          // (and by then the frame has its settings in the present format)
        memcpy(was, chip[s], sizeof was);
        const long worn = wear[s];
        breaks(s, READS, how, 1);
        boot();
        if (shown() != 7200) reason("F5: place %d cannot be read (%d), nothing else is wrong, and the settings are not known", s, how);
        if (wear[s] != worn) reason("F5: place %d can only not be read (%d), and it is erased %ld times", s, how, wear[s] - worn);
        if (memcmp(was, chip[s], sizeof was)) reason("F5: place %d can only not be read (%d), and something is written into it", s, how);
        calm(); forget((start_t)start);
        chip[(s + o) % 3][bit / 8] ^= (uint8_t)(1 << bit % 8);
        boot();
        if (shown() != 7200) reason("F5: place %d could not be read (%d) for one start. Then bit %d of place %d is wrong, and %s the settings are %s", s, how, bit, (s + o) % 3, HOW[start], shown() == 1 ? "not known" : "others");
        tried++;
    }
    printf("%ld times a place could not be read for a while, and then a bit of another one was wrong: nothing was written into the first one, and the settings were there\n", tried);
}

// F8: one place is erased, and takes nothing. The next change is saved at once all the same, after whatever kind of start; and the place is not erased again and again, however often the frame starts
static void lasting(void)
{
    long most = 0;
    for (int s = 0; s < 3; s++) for (int start = 0; start < 3; start++) for (int how = 0; how < 3; how++) {           // how: writing says no; says yes; or erasing does not work either
        frame(false); boot(); calm(); memset(wear, 0, sizeof wear);
        breaks(s, how == 2 ? WRITES | ERASES : WRITES, how == 1, 1);
        for (int i = 0; i < 60; i++) {
            const uint32_t want = i % 2 ? 7200 : 3600;
            g_settings.interval_s = want;
            if (!settings_save()) reason("F8: place %d takes nothing (%d), nothing else is wrong, and change %d is refused %s", s, how, i + 1, i ? HOW[start] : "at once");
            forget((start_t)start); boot();
            if (shown() != want) reason("F8: place %d takes nothing (%d), change %d was saved, and it is not in force %s", s, how, i + 1, HOW[start]);
        }
        if (wear[s] > most) most = wear[s];
    }
    if (most > 20) reason("F8: a place that takes nothing is erased %ld times in 60 starts", most);
    printf("60 changes and 60 starts with a place that takes nothing: all saved, and it was erased %ld times at most\n", most);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } PART[] = { { "saving", saving }, { "quorum", quorum }, { "readgap", readgap }, { "lasting", lasting } };
    for (size_t i = 0; argc == 2 && i < sizeof PART / sizeof *PART; i++) if (!strcmp(argv[1], PART[i].name)) { PART[i].run(); return 0; }
    puts("no such part");
    return 2;
}
