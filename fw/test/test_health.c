// SPDX-License-Identifier: MIT
// An update may only be confirmed when the owner's settings are in force and the storage really keeps what it is given; and whatever goes wrong, the owner's
// settings are never lost and never silently replaced. The real settings.c and guard.c on a simulated flash with a fault at every single access in turn
// (stubs/simnvs.h). nvs.sh builds the same tests on ESP-IDF's original storage library.
// test_health [review|reads|bits|cuts|saves|lookup|schemas|absent|gate|identity]; ALL=1: every single bit in "bits" instead of a sample.
// Inside the code of an earlier fix round, with -DFIX1 (only "review") or -DFIX2, it has to fail.
#include <assert.h>
#include <limits.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
static void counted_restart(void) __attribute__((noreturn));
#define abort counted_restart
#include "../main/proto_core.c"
#include "../main/settings.c"
#include "../main/guard.c"
#undef abort
#include "simnvs.h"

// ---- the loader's records ----
static jmp_buf out;
static enum { RUNS, RESTARTED, WENT_BACK } end;
static esp_ota_img_states_t state; static bool lookup_fails, mark_fails, no_previous;
static char build[17]; static esp_reset_reason_t why;

static void counted_restart(void) { end = RESTARTED; longjmp(out, 1); }
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *st) { *st = state; return lookup_fails || fate(8) != FINE ? -1 : 0; }
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void) { int f = mark_fails ? FAILS : fate(8); if (f == FINE) state = ESP_OTA_IMG_VALID; return f == FINE || f == LIES ? 0 : -1; }
esp_err_t esp_ota_mark_app_invalid_rollback_and_reboot(void) { if (no_previous) return -1; end = WENT_BACK; longjmp(out, 1); }
int esp_app_get_elf_sha256(char *d, size_t n) { memcpy(d, build, n); return 16; }
uint32_t esp_random(void) { return (uint32_t)rand() * 2654435761u; }
esp_reset_reason_t esp_reset_reason(void) { return why; }
wake_t sleep_wake_reason(void) { return WAKE_RESET; }

#ifdef FIX1
static bool settings_loaded(void) { return settings_ok(); }
static void settings_retry(void) { }
static void settings_mark_store_used(void) { }
#endif
#if defined FIX1 || defined FIX2
static void settings_allow(bool on) { }
#endif
static void power_up(void)                        // forgets everything that is only in memory
{
    sim_restart();
#ifdef FIX1
    s_ok = s_confirmed = false;
#else
#ifdef FIX2
    s_open = false;
#else
    s_part = NULL; s_allowed = s_proven = false;
#endif
    s_loaded = s_save_failed = s_used = false;
    s_version = VERSION_UNKNOWN;
#endif
    g_settings = (settings_t)DEFAULTS; s_count = 0; end = RUNS;
}
static const settings_t MINE = { .interval_s = 7200, .shuffle = 1, .battery_mark = 0, .name = "Grandma", .daily_min = 555, .local = { .offset_min = 60 } };
static bool mine(void) { return !memcmp(&g_settings, &MINE, sizeof MINE); }
static void on_trial(void) { strcpy(build, "00000000000000b2"); state = ESP_OTA_IMG_PENDING_VERIFY; why = ESP_RST_SW; memset(&R, 0, sizeof R); power_up(); }
static void frame(void)                           // a frame in use, a new version on trial
{
    power_up();
    memset(cfg, 0xFF, sizeof cfg);
    strcpy(build, "00000000000000a1"); why = ESP_RST_SW; state = ESP_OTA_IMG_VALID; lookup_fails = mark_fails = no_previous = false;
    settings_init(); settings_allow(true); g_settings = MINE; assert(settings_save()); settings_mark_store_used(); guard_boot();
    on_trial();
}
// main.c in short: start, then ask until something is decided. Writing is allowed as soon as the version is confirmed
static bool confirmed;
static void run(bool store_ok)
{
    confirmed = false;
    if (setjmp(out)) return;
    settings_init();
    if (guard_version() == VERSION_CONFIRMED) settings_allow(true);
    guard_boot();
    for (volatile uint32_t ms = 300; ms < 20000 && !confirmed; ms += 20) {
        if (!settings_loaded() && ms % 5000 == 0) settings_retry();
        confirmed = guard_confirm_update((health_t){ store_ok, settings_ok(), true, true }, ms, false);
    }
    if (confirmed) settings_allow(true);
}

// The two cases of the second review: values that cannot be read, and a loader's record that cannot be read. Neither may be confirmed.
static void review(void)
{
    frame(); no_reading = true; run(true); assert(!confirmed && state != ESP_OTA_IMG_VALID);
    frame(); lookup_fails = true; run(false); assert(!confirmed && state != ESP_OTA_IMG_VALID);
}
#ifndef FIX1

// ---- frames with a past ----
static bool nvs_way(const char *key, const void *v, size_t n)      // as versions 1.0 to 1.2 saved a value: the storage library alone
{
    nvs_handle_t h; bool ro = P.readonly; const esp_partition_t *p;
    if (!registered) esp_partition_register_external(NULL, P.address, P.size, "cfg", 1, 2, &p);
    P.readonly = false;
    esp_err_t e = nvs_flash_init_partition("cfg");
    if (!e) e = nvs_open_from_partition("cfg", "picpak", NVS_READWRITE, &h);
    if (!e) { e = n ? nvs_set_blob(h, key, v, n) : 0; if (!e) e = nvs_commit(h); nvs_close(h); }
    nvs_flash_deinit_partition("cfg");
    P.readonly = ro;
    return !e;
}
static size_t nvs_reads(const char *key, void *v, size_t n)        // what the previous version would find; 0 = nothing. On a copy: looking can erase
{
    static uint8_t keep[sizeof cfg]; nvs_handle_t h; bool ro = P.readonly; const esp_partition_t *p;
    memcpy(keep, cfg, sizeof cfg);
    if (!registered) esp_partition_register_external(NULL, P.address, P.size, "cfg", 1, 2, &p);
    P.readonly = false;
    esp_err_t e = nvs_flash_init_partition("cfg");
    if (!e) e = nvs_open_from_partition("cfg", "picpak", NVS_READONLY, &h);
    if (!e) { e = nvs_get_blob(h, key, v, &n); nvs_close(h); }
    nvs_flash_deinit_partition("cfg");
    P.readonly = ro;
    memcpy(cfg, keep, sizeof cfg);
    return e ? 0 : n;
}
static const char *const PAST[] = { "new", "saved by version 1.2", "saved by version 1.0", "often changed", "in two sectors", "a sector change later", "a saving cut off", "a sector change cut off" };
enum { PASTS = sizeof PAST / sizeof *PAST };
static uint8_t start_with[sizeof cfg];
static settings_t theirs;                         // what the owner has saved last
static void again(void) { memcpy(cfg, start_with, sizeof cfg); on_trial(); }
static bool sector_used(int p) { for (int i = 0; i < 4096; i++) if (cfg[p * 4096 + i] != 0xFF) return true; return false; }
static void past(int n)                           // everything as if this had happened before; then a new version on trial
{
    frame(); theirs = MINE;
    if (n == 1 || n == 2) {
        memset(cfg, 0xFF, sizeof cfg); uint8_t one = 1, none = 0;
        if (n == 2) memset(&theirs.local.more, 0, sizeof theirs.local.more);
        assert(nvs_way("app", "00000000000000a1", 17) && nvs_way("crashes", &none, 1) && nvs_way("settings", &theirs, n == 1 ? 104 : 48));
        assert(n == 1 ? nvs_way("store", &one, 1) && nvs_way("proof", &theirs, 4) : nvs_way("shown", &theirs, 12));
    }
    if (n >= 3) {
        settings_init(); settings_allow(true);
        for (int i = 0; n == 3 ? i < 7 : n == 4 ? !sector_used(1) : i < 34; i++) { g_settings.daily_min = (uint16_t)i; s_count = (uint8_t)i; assert(settings_save() && cfg_set("crashes", &s_count, 1)); }
        g_settings = MINE; assert(settings_save());
        for (int k = 0; n == 4 && k < 2; k++) { s_count++; assert(cfg_set("crashes", &s_count, 1)); }
    }
    if (n == 6) { calls = 0; uint8_t c = 99; cut = 1 << 20; assert(nvs_way("crashes", &c, 1)); long all = calls; past(5); calls = 0; cut = all - 3; nvs_way("crashes", &c, 1); assert(dead); }
    if (n == 7) {                                 // cut off in the middle of the copying
        static uint8_t keep[sizeof cfg]; int sectors = sector_used(0) + 2 * sector_used(1) + 4 * sector_used(2); uint8_t c = 100;
        do { memcpy(keep, cfg, sizeof cfg); c++; calls = 0; assert(nvs_way("crashes", &c, 1)); } while (sector_used(0) + 2 * sector_used(1) + 4 * sector_used(2) == sectors && c < 250);
        assert(c < 250); long all = calls; memcpy(cfg, keep, sizeof cfg); power_up(); cut = all - all / 5; nvs_way("crashes", &c, 1); assert(dead);
    }
    memcpy(start_with, cfg, sizeof cfg); again();
}

// Whatever it was, it is over, and the frame starts again: the owner's settings are in force, the previous version would find the same ones, and new
// ones can be saved.
static void unharmed(const char *what, const settings_t *want)
{
    uint8_t v[256]; settings_t s = *want;
    power_up(); why = ESP_RST_POWERON; settings_init();
    if (!settings_loaded() || memcmp(&g_settings, want, sizeof *want)) { printf("  LOST (%s): loaded %d, interval %u, daily_min %u\n", what, settings_loaded(), g_settings.interval_s, g_settings.daily_min); assert(!"the owner's settings are still there"); }
    size_t n = nvs_reads("settings", v, sizeof v);
    if (n != 48 && n != 104 && n != 116) { printf("  GONE (%s): %zu bytes\n", what, n); assert(!"the storage library finds them too"); }
    assert(!memcmp(v + (n == 116 ? 8 : 0), want, n == 116 ? 104 : n));
    settings_allow(true); g_settings.daily_min = s.daily_min = 77;
    if (!settings_save()) { printf("  STUCK (%s)\n", what); assert(!"new settings can be saved"); }
    power_up(); settings_init(); assert(settings_ok() && !memcmp(&g_settings, &s, sizeof s));
}

// One thing goes wrong during a trial, at every single access in turn: an error or wrong data that nobody reports, once or from then on, everywhere or
// only when reading or only when writing.
static void reads(void)
{
    for (int h = 0; h < PASTS; h++) {
        past(h); run(true); assert(confirmed && state == ESP_OTA_IMG_VALID && !memcmp(&g_settings, &theirs, sizeof theirs)); unharmed(PAST[h], &theirs);
        again(); run(true); long n = calls, back = 0, kept = 0;
        for (int kind = 0; kind < 4; kind++) for (int w = 0; w < (kind > 1 ? WAYS : 1); w++) for (int sc = 0; sc < 3; sc++) for (long k = 0; k < n; k++) {
            char t[120]; again();
            bad = k; lasting = kind & 1; rubbish = kind > 1; way = w; scope = (const int[]){ 15, 1, 6 }[sc];
            snprintf(t, sizeof t, "%s; access %ld %s%s, way %d, scope %d", PAST[h], k, rubbish ? "lies" : "fails", lasting ? " from then on" : "", w, scope);
            run(true);
            // Confirmed means: the loader's record says so, the owner's settings are in force, and the storage has just kept a new value.
            if (confirmed) {
                kept++;
                if (memcmp(&g_settings, &theirs, sizeof theirs)) { printf("  WRONG (%s): confirmed with interval %u\n", t, g_settings.interval_s); assert(!"a confirmed version uses the owner's settings"); }
                assert(state == ESP_OTA_IMG_VALID && settings_ok() && at("proof") >= 0);
            }
            // (Marked, and only the look at the mark failed: everything had been proven before. It restarts and looks again.)
            else { back++; assert(end != RUNS && (state != ESP_OTA_IMG_VALID || (at("proof") >= 0 && end == RESTARTED))); }
            unharmed(t, &theirs);
        }
        printf("  %-24s a fault at each of %ld accesses during a trial, 42 kinds: %ld confirmed, %ld went back or restarted; settings never lost, never wrong ones confirmed\n", PAST[h], n, kept, back);
    }
    frame(); no_reading = true; run(true); assert(!confirmed && end == WENT_BACK && state != ESP_OTA_IMG_VALID);
}

// One bit reads wrong for as long as the frame runs, from the start or from some moment on; on trial, and in a confirmed version that has something to save.
static void bits(void)
{
    const bool all = getenv("ALL") != NULL; long tries = 0, kept = 0, saved_ = 0;
    const char *only = getenv("PAST"); int part = getenv("PART") ? atoi(getenv("PART")) : 0, parts = getenv("PARTS") ? atoi(getenv("PARTS")) : 1;
    for (int h = only ? atoi(only) : 0; h < (only ? atoi(only) + 1 : PASTS); h++) {
        past(h); run(true); long n = calls;
        for (long b = part; b < (long)sizeof cfg * 8; b += parts * (all ? 1 : start_with[b / 8] == 0xFF ? 331 : 29)) for (int from = 0; from < 2; from++) for (int trial = 0; trial < 2; trial++) {
            char t[120]; again(); tries++;
            if (!trial) state = ESP_OTA_IMG_VALID;
            flip = b; flip_from = from ? rand() % n : 0; flip_to = LONG_MAX;
            snprintf(t, sizeof t, "%s; bit %ld of byte 0x%lx wrong from access %ld on%s", PAST[h], b % 8, b / 8, flip_from, trial ? ", on trial" : "");
            run(true);
            if (confirmed && memcmp(&g_settings, &theirs, sizeof theirs)) { if (settings_ok()) { printf("  WRONG (%s)\n", t); assert(!"wrong settings are never called right"); } }
            kept += confirmed && trial;
            if (trial && !confirmed && memcmp(cfg, start_with, sizeof cfg)) {
                // It may have finished what a power cut had begun, and tried to write its proof: but all values are as they were
                power_up(); settings_init(); if (!settings_loaded() || memcmp(&g_settings, &theirs, sizeof theirs)) { printf("  CHANGED (%s)\n", t); assert(!"a version that goes back changes no value"); }
            }
            settings_t want = theirs;
            if (!trial) { g_settings.daily_min = 78; if (settings_loaded() && settings_save()) { want.daily_min = 78; saved_++; } }
            unharmed(t, &want);
        }
    }
    printf("  %ld times one bit read wrong all the time (%ld trials confirmed, %ld savings done): never wrong settings called right, nothing lost, saving works afterwards\n", tries, kept, saved_);
}

// The power fails at every single access: of a trial, of a saving, of a reset, and once more while the next start puts things right.
static void cuts(void)
{
    long tries = 0;
    for (int h = 0; h < PASTS; h++) for (int what = 0; what < 3; what++) for (long k = 0, n = 1; k < n; k++) for (int twice = 0; twice < 2; twice++) {
        char t[120]; again(); tries++;
        if (!k && !twice) past(h);
        if (what) state = ESP_OTA_IMG_VALID;
        snprintf(t, sizeof t, "%s; %s cut off at access %ld%s", PAST[h], (const char *[]){ "trial", "saving", "reset" }[what], k, twice ? ", twice" : "");
        if (!what) { cut = k; run(true); }
        else { settings_init(); settings_allow(true); calls = 0; cut = k; if (what == 1) { g_settings.daily_min = 5; settings_save(); } else settings_reset(); }
        if (!dead) { n = 0; continue; }
        n = k + 2;
        if (twice) { power_up(); settings_init(); settings_allow(true); calls = 0; cut = rand() % 260; s_count++; cfg_set("crashes", &s_count, 1); }
        power_up(); settings_init(); assert(settings_loaded());
        settings_t now = g_settings, neu = theirs; neu.daily_min = 5;
        bool old = !memcmp(&now, &theirs, sizeof now), fresh = !memcmp(&now, &neu, sizeof now), none = !memcmp(&now, &(settings_t)DEFAULTS, sizeof now);
        if (!(old || (what == 1 && fresh) || (what == 2 && none))) { printf("  WRONG (%s): interval %u, daily_min %u\n", t, now.interval_s, now.daily_min); assert(!"the old settings or the new ones"); }
        if (what < 2 || at("settings") >= 0) unharmed(t, &now);
    }
    printf("  the power failed at %ld moments of trials, savings and resets: afterwards the old settings or the new ones\n", tries);
}

static void saves(void)
{
    // each access of one saving goes wrong in turn: success is only reported when it is true, otherwise the old settings stay, and a repetition saves
    long good = 0, no = 0;
    for (int h = 0; h < PASTS; h++) for (int kind = 0; kind < 4; kind++) for (int w = 0; w < (kind > 1 ? WAYS : 1); w++) for (int sc = 0; sc < 3; sc++) for (long k = 0, n = 1; k < n; k++) {
        char t[120];
        if (!k) past(h); else again();
        state = ESP_OTA_IMG_VALID; settings_init(); settings_allow(true); g_settings.daily_min = 1; calls = 0;
        bad = k; lasting = kind & 1; rubbish = kind > 1; way = w; scope = (const int[]){ 15, 1, 6 }[sc];
        snprintf(t, sizeof t, "%s; saving, access %ld %s%s, way %d, scope %d", PAST[h], k, rubbish ? "lies" : "fails", lasting ? " from then on" : "", w, scope);
        bool ok = settings_save(); n = calls > n ? calls : n;
        settings_t want = theirs; if (ok) want.daily_min = 1;
        assert(ok == settings_ok()); ok ? good++ : no++;
        if (!lasting) { no_faults(); if (!ok) assert(settings_save() && settings_ok()); want.daily_min = 1; }
        unharmed(t, &want);
    }
    // settings that are there but unreadable are not written over by defaults, and come back
    frame(); no_reading = true; settings_init(); settings_allow(true); no_reading = false;
    assert(!settings_loaded() && !settings_save() && !settings_ok()); settings_retry(); assert(settings_ok() && mine());
    printf("  a saving that fails or is silently lost is noticed (%ld done, %ld refused), and the old settings stay; unreadable ones are never written over\n", good, no);
}

static void lookup(void)
{
    // the reviewer's second case: the loader's record cannot be read and the photo memory does not work
    for (int store_ok = 0; store_ok < 2; store_ok++) { frame(); lookup_fails = true; run(store_ok); assert(!confirmed && guard_version() == VERSION_UNKNOWN && end == RESTARTED); }
    const esp_ota_img_states_t odd[] = { ESP_OTA_IMG_INVALID, ESP_OTA_IMG_ABORTED, ESP_OTA_IMG_UNDEFINED, (esp_ota_img_states_t)77 };
    for (int i = 0; i < 4; i++) { frame(); state = odd[i]; run(true); assert(!confirmed && end == RESTARTED); }
    // four such restarts lead to safe mode, where nothing is changed and USB works
    frame(); lookup_fails = true;
    for (int i = 0; i < GUARD_LIMIT; i++) { run(true); assert(end == RESTARTED); why = ESP_RST_PANIC; power_up(); }
    settings_init(); assert(guard_boot());
    // the record becomes readable in time
    frame(); lookup_fails = true; settings_init(); guard_boot();
    assert(!guard_confirm_update((health_t){ true, settings_ok(), true, true }, 900, false)); lookup_fails = false;
    assert(guard_confirm_update((health_t){ true, settings_ok(), true, true }, 1500, false));
    // confirming does not work: not confirmed, goes back; without a previous version: restart, counted
    frame(); mark_fails = true; run(true); assert(!confirmed && end == WENT_BACK);
    frame(); mark_fails = no_previous = true; run(true); assert(!confirmed && end == RESTARTED);
    frame(); run(false); assert(!confirmed && end == WENT_BACK);
    puts("  loader record unreadable or odd, confirming fails, photo memory broken: never taken for confirmed");
}

// Exactly the formats that have ever been saved are accepted, with nothing in them that cannot have been saved. Everything else is there, but not usable:
// not confirmed, not corrected, not written over, until the owner resets it.
static void refused(const char *what)
{
    static uint8_t before[sizeof cfg]; memcpy(before, cfg, sizeof cfg);
    run(true); if (confirmed || settings_ok() || settings_loaded()) { printf("  ACCEPTED: %s\n", what); assert(!"settings that make no sense are not accepted"); }
    assert(end == WENT_BACK && !memcmp(before, cfg, sizeof cfg));
    state = ESP_OTA_IMG_VALID; power_up(); settings_init(); settings_allow(true); uint8_t c = 3;
    assert(g_settings.interval_s == DAILY_S && !g_settings.name[0]);                      // the usual ones meanwhile
    assert(!settings_save() && !cfg_set("crashes", &c, 1) && !memcmp(before, cfg, sizeof cfg));
    assert(settings_reset() && settings_ok() && g_settings.interval_s == DAILY_S);
    power_up(); settings_init(); assert(settings_ok() && g_settings.interval_s == DAILY_S);
}
static void with(const char *what, const settings_t *s)      // as version 1.2 saved it, and as it is saved today, with the right checksum
{
    uint8_t raw[128];
    past(1); assert(nvs_way("settings", s, sizeof *s)); refused(what);
    past(0); size_t n = nvs_reads("settings", raw, sizeof raw);
    if (n != 116) return;
    memcpy(raw + 8, s, sizeof *s); wr32(raw + 112, crc32_update(0, raw, 112));
    assert(nvs_way("settings", raw, n)); refused(what);
}
static void schemas(void)
{
    frame(); memset(cfg, 0xFF, sizeof cfg); run(true); assert(confirmed && g_settings.interval_s == DAILY_S);      // first installation
    uint8_t v[128]; memset(v, 0, sizeof v);
    for (size_t n = 1; n <= 128; n++) if (n != 48 && n != 104) { past(1); memcpy(v, &MINE, sizeof MINE); assert(nvs_way("settings", v, n)); char t[40]; snprintf(t, sizeof t, "%zu bytes", n); refused(t); }
#define WITH(change) { settings_t s = MINE; change; with(#change, &s); }
    WITH(s.interval_s = 0x15181) WITH(s.shuffle = 2) WITH(s.battery_mark = 255) WITH(s.daily_min = 1440) WITH(s.local.offset_min = 901) WITH(s.local.more[2].at = 5)
    WITH(memset(s.name, 'x', sizeof s.name)) WITH(s.name[3] = '"') WITH(s.name[2] = 0) WITH(s.name[31] = 1)
    for (size_t i = 0; i < 116; i++) {            // the frame around the settings: every byte of it counts
        uint8_t raw[128]; past(0); size_t n = nvs_reads("settings", raw, sizeof raw);
        if (n != 116) { printf("  the settings are saved without a frame of their own (%zu bytes)\n", n); assert(!"saved with magic number, version, length and checksum"); }
        raw[i] ^= 0x40; assert(nvs_way("settings", raw, n)); char t[40]; snprintf(t, sizeof t, "byte %zu changed", i); refused(t);
    }
    frame(); assert(settings_store_used() == false); settings_init(); assert(settings_store_used());
    frame(); no_reading = true; settings_init(); assert(settings_store_used());                                     // unreadable = yes
    puts("  settings of versions 1.0, 1.1, 1.2 and of today are accepted; any other length, value or checksum is not, until the owner resets them");
}

// "Never saved" is certain, or it is not said.
static void absent(void)
{
    uint8_t one = 1, none = 0;
    frame(); memset(cfg, 0xFF, sizeof cfg); run(true); assert(confirmed && settings_ok() && g_settings.interval_s == DAILY_S);
    // a frame with version 1.2 whose owner has never saved any settings
    frame(); memset(cfg, 0xFF, sizeof cfg); assert(nvs_way("app", "00000000000000a1", 17) && nvs_way("crashes", &none, 1) && nvs_way("store", &one, 1) && nvs_way("proof", &MINE, 4));
    memcpy(start_with, cfg, sizeof cfg); again(); run(true); assert(confirmed && settings_ok() && g_settings.interval_s == DAILY_S);
    // one with settings that the storage library has erased after a disturbed reading: it says they never existed, and what it has erased tells otherwise
    for (int b = 0; b < 2; b++) {
        past(1); const uint8_t *e = live("settings"); assert(e);
        flip = (e - cfg + (b ? 12 : -40)) * 8;              // in the name in its index item; in the value
        flip_to = LONG_MAX; assert(nvs_way("crashes", &one, 1)); uint8_t v[256]; nvs_handle_t h; size_t n = sizeof v;
        assert(!nvs_flash_init_partition("cfg") && !nvs_open_from_partition("cfg", "picpak", NVS_READONLY, &h) && nvs_get_blob(h, "settings", v, &n) == ESP_ERR_NVS_NOT_FOUND);
        no_faults(); assert(at("settings") < 0); memcpy(start_with, cfg, sizeof cfg); again(); refused("settings that were lost");
    }
    // one whose sector cannot be recognised any more
    past(1); for (int i = 0; i < 3; i++) if (sector_used(i)) { cfg[i * 4096 + 9] &= 0xFE; } memcpy(start_with, cfg, sizeof cfg); again(); refused("an unreadable sector");
    // the flash delivers nothing but ones: that looks like a new frame
    frame(); bad = 0; lasting = 1; rubbish = true; way = 3; scope = 1; run(true); assert(!confirmed && !settings_loaded());
    puts("  a new frame and one without saved settings start with the usual ones; lost or unreadable settings are never taken for \"never saved\"");
}

// A version on trial cannot change anything, whatever it calls: the storage driver refuses, not only the command layer.
static void gate(void)
{
    static uint8_t before[sizeof cfg]; uint8_t c = 7;
    for (int h = 0; h < PASTS; h++) for (int unknown = 0; unknown < 2; unknown++) {
        past(h); lookup_fails = unknown; settings_init(); guard_boot(); memcpy(before, cfg, sizeof cfg);
        g_settings.interval_s = 0;
        bool a = settings_save(), b = settings_reset(), d = cfg_set("crashes", &c, 1);
        settings_mark_store_used(); s_count = 3; guard_clear(); settings_retry();
        if (a || b || d || memcmp(before, cfg, sizeof cfg)) { printf("  CHANGED: saved %d, reset %d, set %d\n", a, b, d); assert(!"a version that is not confirmed changes no byte of the settings"); }
        assert(P.readonly && esp_partition_write(&P, 0, "", 1) == ESP_ERR_NOT_ALLOWED && esp_partition_erase_range(&P, 0, 4096) == ESP_ERR_NOT_ALLOWED);
        settings_allow(true); assert(settings_reset() && P.readonly);
    }
    puts("  before the version is confirmed neither saving nor resetting nor counting changes a byte");
}

static void identity(void)
{
    // three crashes; then the stored name of the program cannot be read: that is no new program, the count goes on
    frame(); run(true); why = ESP_RST_PANIC;
    for (int i = 0; i < 3; i++) { power_up(); settings_init(); settings_allow(true); assert(!guard_boot() && guard_count() == i + 1); }
    power_up(); settings_init(); settings_allow(true); no_reading = true; assert(guard_boot() && guard_count() == 4);
    puts("  an unreadable program identity does not reset the crash count");
}

#endif
int main(int c, char **v)
{
    const char *p = c > 1 ? v[1] : "";
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (!*p || !strcmp(p, "review")) review();
#ifndef FIX1
    static const struct { const char *name; void (*test)(void); } T[] = { { "reads", reads }, { "bits", bits }, { "cuts", cuts }, { "saves", saves }, { "lookup", lookup }, { "schemas", schemas }, { "absent", absent }, { "gate", gate }, { "identity", identity } };
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (!*p || !strcmp(p, T[i].name)) T[i].test();
#endif
    puts("health ok");
}
