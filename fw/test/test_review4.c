// SPDX-License-Identifier: MIT
// The cases in which the fourth review has seen version 1.3.0 break the rules about settings and updates. The same stories run with the code of 1.3.0 (-DV13), where each has to fail and
// say why in a line that begins with REASON, and with the present one, where they have to pass: settings_old.sh. Only the frame at the beginning is made in the way of each version.
//   test_review4 PART    exit 0 = the rule holds, 1 = it is broken
#include "simcfg.h"
#include <stdarg.h>
#include "../main/guard.h"
#include "../main/settings.h"
#ifdef V13
void settings_expect(bool something);              // these went with 1.4
bool settings_store_used(void);
void settings_mark_store_used(void);
#else
#include "formats.h"
#endif

static __attribute__((noreturn, format(printf, 1, 2))) void reason(const char *f, ...) { va_list a; printf("REASON "); va_start(a, f); vprintf(f, a); va_end(a); puts(""); exit(1); }
static const settings_t MINE = { .interval_s = 7200, .shuffle = 1, .battery_mark = 0, .name = "Grandma", .daily_min = 555, .local = { .offset_min = 60 } };
static bool same(const settings_t *a, const settings_t *b) { return !memcmp(a, b, sizeof *a); }

// A frame whose owner has chosen MINE. The version on it is confirmed, or a new one is on its first start
static void look_at_settings(void)
{
#ifdef V13
    settings_expect(true);
#endif
    settings_init();
}
static bool with_list = true;                      // there are photos on it
static void frame(bool trial)
{
    calm(); weaks = 0; memset(chip, 0xFF, sizeof chip); forget(POWER_ON);
    record = ESP_OTA_IMG_VALID;
#ifdef V13
    settings_init(); settings_allow(true); g_settings = MINE;
    if (!settings_save()) { puts("the story cannot begin"); exit(2); }
    if (with_list) settings_mark_store_used();
    guard_boot();
    strcpy(build, "00000000000000b2");
#else
    fmt_settings_t s = { .interval = 7200, .shuffle = 1, .name = "Grandma", .daily_at = 555, .zone = 60 };
    for (int i = 0; i < 3; i++) format_settings(chip[i], &(fmt_record_t){ .generation = 4, .photos = 2, .settings = s });
    fmt_note_t n = { .kind = 2, .build = build, .records = 9, .spare = 255, .witness = 255, .settings_gen = 4, .settings = s };
    memcpy(n.mac, mac, 6);
    format_note(chip[NOTE], &n);
#endif
    if (trial) record = ESP_OTA_IMG_PENDING_VERIFY;
    calm(); forget(RESTARTS);
}
static void boot(void) { guard_early(); if (guard_settings()) look_at_settings(); guard_boot(); }

// Q5: two bits of the flash are wrong, one of them where it says what is in the sector. The settings are the owner's, or the frame says that it does not know them
static void bits(void)
{
    static uint8_t is[4][4096];
    static long tried;
    frame(false);
    memcpy(is, chip, sizeof is);
    for (int s = 0; s < 3; s++) {
#ifdef V13
        const int from = 32 * 8, to = 64 * 8, last = 64 * 8 + 24 * 32 * 8;     // the table with the state of each entry; the entries
#else
        const int from = 0, to = 16 * 8, last = 164 * 8;                       // what stands before the content; all of it
#endif
        for (int a = from; a < to; a++) for (int b = a + 1; b < last; b++) {
#ifdef V13
            if (is[s][a / 8] >> a % 8 & 1 || (b % 8 != 2 && b >= to)) continue;                  // (a sample of the pairs is enough to see it)
#endif
            memcpy(chip, is, sizeof chip);
            chip[s][a / 8] ^= (uint8_t)(1 << a % 8); chip[s][b / 8] ^= (uint8_t)(1 << b % 8);
            forget(POWER_ON); calm();
            if (!setjmp(out)) boot();
            tried++;
            if (settings_loaded() && !same(&g_settings, &MINE))
                reason("Q5: bits %d and %d of sector %d are wrong, and the frame takes interval %u, name \"%s\" for the owner's settings (they were 7200, \"Grandma\")", a, b, s, g_settings.interval_s, g_settings.name);
        }
    }
    printf("%ld pairs of wrong bits: never other settings\n", tried);
}

// Q6: a new version is looked at. It may only be kept after half a second in which every look was good, with never more than 250 ms between two looks, and not later than after 10 seconds
static uint32_t kept_at, first_good, last_look;    // when it was kept; the present time without a fault began; the last look
static bool look(uint32_t ms, bool healthy, bool readable)
{
    now_us = ms * 1000LL;
    if (!healthy || !readable || (last_look && ms - last_look > 250)) first_good = 0;
    if (healthy && readable && !first_good) first_good = ms;
    last_look = ms;
    wrong.from = 1; wrong.to = readable ? 0 : 1 << 30; wrong.what = LOADER; wrong.how = 0; wrong.where = 15;
    const bool kept = guard_confirm_update((health_t){ .store = healthy, .settings = settings_loaded(), .tasks = true, .usb = true }, ms);
    if (kept) kept_at = ms;
    return kept;
}
static bool watch(uint32_t bad_at, bool healthy, bool readable, uint32_t gap)         // every 20 ms; at one moment it is like that, and the next look comes after `gap` ms
{
    frame(true);
    kept_at = first_good = last_look = 0;
    if (setjmp(out)) return false;
    boot();
    for (volatile uint32_t ms = 300; ms < 20000; ms += ms == bad_at ? gap : 20) if (ms == bad_at ? look(ms, healthy, readable) : look(ms, true, true)) return true;
    return false;
}
static void streak(void)
{
    static const struct { bool healthy, readable; uint32_t gap; const char *text; } H[] = {
        { false, false, 20, "the store is broken and the loader's record cannot be read" }, { true, false, 20, "the loader's record cannot be read" }, { false, true, 20, "the store is broken" },
        { false, false, 2000, "nothing is known for 2 seconds" }, { true, true, 260, "nobody looks for 260 ms" }, { true, true, 3000, "nobody looks for 3 seconds" } };
    long tried = 0;
    uint32_t least = 500, where_at = 0, where_kept = 0;
    int why_not = 0;
    for (int how = 0; how < 6; how++) for (uint32_t at = 300; at < 1200; at += 20) {
        if (!watch(at, H[how].healthy, H[how].readable, H[how].gap)) { printf("after a fault at %u ms the version is not kept at all\n", at); exit(2); }
        tried++;
        if (kept_at > at && kept_at - first_good < least) { least = kept_at - first_good; where_at = at; where_kept = kept_at; why_not = how; }
    }
    if (least < 500) reason("Q6 streak: at %u ms %s, and the version is kept at %u ms, after %u ms without a fault instead of 500", where_at, H[why_not].text, where_kept, least);
    printf("%ld trials with a fault: half a second without one each time\n", tried);
}
static void late(void)
{
    // everything is good up to some moment, and the next look comes after 10 seconds
    for (uint32_t at = 460; at < 900; at += 20) if (watch(at, true, true, 10001 - at) && kept_at > 10000) reason("Q6 deadline: kept at %u ms, after 10 seconds and %u ms in which nobody has looked", kept_at, kept_at - at);
    puts("what comes after 10 seconds comes too late");
}
static void proof(void)
{
    with_list = false;                             // (then 1.3.0 did not need to erase anything for its proof)
    frame(true);
    boot();
    memset(&wrong, 0, sizeof wrong);
    bool kept = false;
    if (!setjmp(out)) for (volatile uint32_t ms = 300; ms < 20000 && !kept; ms += 20) {
        now_us = ms * 1000LL;
        calls = 0; wrong.from = 1; wrong.to = 1 << 30; wrong.what = ERASES; wrong.how = 0; wrong.where = 7;
        kept = guard_confirm_update((health_t){ .store = true, .settings = settings_loaded(), .tasks = true, .usb = true }, ms);
    }
    if (!kept) { if (end != WENT_BACK) exit(2); puts("a storage that cannot erase is no storage: the version goes back"); return; }
    int saved = 0;
    for (int i = 0; i < 5; i++) { const settings_t old = g_settings; g_settings.daily_min = (uint16_t)(55 + i); if (settings_save()) saved++; else g_settings = old; }
    if (saved < 5) reason("Q6 proof: no sector can be erased, and the version is kept. Of 5 changes of the owner %d are saved", saved);
    puts("the storage does work");
}

// Q7: a saving fails. The settings that the frame shows afterwards are the ones that it finds after the next start; or it shows none, because it does not know
static void refused(void)
{
    static long most = 1, failed, unknown;
    for (long from = 1; from <= most; from++) for (int how = 0; how < 3; how++) {
        frame(false);
        boot();
        if (!settings_loaded() || !same(&g_settings, &MINE)) { puts("the story cannot begin"); exit(2); }
        calls = 0; wrong.from = from; wrong.to = 1 << 30; wrong.what = how == 0 ? 15 : how == 1 ? WRITES | ERASES : WRITES; wrong.how = 0; wrong.where = 7;
        g_settings.interval_s = 3600;
        const bool ok = settings_save();
        if (from == 1 && most < calls) most = calls + 60;
#ifdef V13
        if (!ok) g_settings = MINE;                // what commands.c does then; and INFO shows them in any case
        const bool shown = true;
#else
        const bool shown = settings_loaded();      // INFO leaves them out otherwise
#endif
        const settings_t says = g_settings;
        calm(); forget(RESTARTS);
        boot();
        if (!settings_loaded()) { puts("nothing is known after the start"); exit(2); }
        if (ok) { if (g_settings.interval_s != 3600) reason("Q7: \"saved\" was not true"); continue; }
        failed++; unknown += !shown;
        if (shown && !same(&says, &g_settings))
            reason("Q7: the flash fails from access %ld of a saving on. It is said not to be saved, and the interval is shown as %u; after the next start it is %u", from, says.interval_s, g_settings.interval_s);
    }
    printf("%ld savings failed, %ld times the frame said that it does not know: whatever it showed was right\n", failed, unknown);
}

// Q1, the part of the settings: the flash looks as if there had never been anything. That is no proof that the frame is new
static void blank(void)
{
    frame(false);
    wrong.from = 1; wrong.to = 1 << 30; wrong.what = READS; wrong.how = 1; wrong.where = 7;
#ifdef V13
    guard_early(); settings_expect(false); settings_init(); guard_boot();      // (the photo list looks just as blank)
    const bool is_new = settings_loaded() && !settings_store_used();
#else
    boot();
    const bool is_new = settings_loaded() || settings_photos() != PHOTOS_UNKNOWN;
#endif
    if (is_new) reason("Q1 settings: every sector looks blank, and the frame says that its settings are in order and that it has never had a list of photos");
    puts("it says that it does not know");
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } PART[] = { { "blank", blank }, { "bits", bits }, { "streak", streak }, { "late", late }, { "proof", proof }, { "refused", refused } };
    for (size_t i = 0; argc == 2 && i < sizeof PART / sizeof *PART; i++) if (!strcmp(argv[1], PART[i].name)) { PART[i].run(); return 0; }
    puts("no such part");
    return 2;
}
