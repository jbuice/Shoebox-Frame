// SPDX-License-Identifier: MIT
// An update may only be confirmed when the owner's settings are in force and the storage really keeps what it is given; and whatever goes wrong, the owner's
// settings are never lost and never silently replaced. The real settings.c and guard.c on a simulated flash with a fault at every single access in turn
// (stubs/simnvs.h). nvs.sh builds the same tests with ESP-IDF's original storage library in the place of the versions before.
// test_health [PART]: see the list at the end. ALL=1: every single bit in "bits" instead of a sample; STEP=n: every n-th one in "mends". PAST=n: only this one of the frames with a past.
// Inside the code of an earlier fix round, with -DFIX1 (only "review") or -DFIX2, it has to fail.
#include <assert.h>
#include <limits.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#if __has_include("fast_crc.c")                   // the same checksum, only faster; it compares itself with the one of the firmware
#define crc32_update crc32_shipped
#include "../main/proto_core.c"
#undef crc32_update
#include "fast_crc.c"
#else                                             // a copy of this test inside old code
#include "../main/proto_core.c"
#endif
static void counted_restart(void) __attribute__((noreturn));
#define abort counted_restart
#include "../main/settings.c"
#include "../main/guard.c"
#undef abort
#include "simnvs.h"

// ---- the loader's records ----
static jmp_buf out;
static enum { RUNS, RESTARTED, WENT_BACK } end;
static esp_ota_img_states_t state; static bool lookup_fails, mark_fails, no_previous, other_next;      // other_next: the loader's newest record is not ours
static char build_id[17]; static esp_reset_reason_t why;
static bool watching; static void at_confirmation(void);
static bool list;                                 // the photo memory has a list of ours, and this is not a first installation: see settings_expect
static bool stock_before;                         // the program in the other half is the original one

static void counted_restart(void) { end = RESTARTED; longjmp(out, 1); }
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *st) { *st = state; return lookup_fails || fate(8) != FINE ? -1 : 0; }
const esp_partition_t *esp_ota_get_boot_partition(void) { return other_next ? NULL : &APP; }
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void)
{
    if (watching) at_confirmation();
    int f = mark_fails ? FAILS : fate(8);
    if (f == FINE) state = ESP_OTA_IMG_VALID;
    return f == FINE || f == LIES ? 0 : -1;
}
const esp_app_desc_t *esp_app_get_description(void) { static const esp_app_desc_t d = { "1.3.0", "picpak_family" }; return &d; }
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *from) { static const esp_partition_t p = { .address = 0x1D0000, .size = 0x180000, .label = "ota_1" }; assert(!from); return &p; }
esp_err_t esp_ota_get_partition_description(const esp_partition_t *p, esp_app_desc_t *d) { assert(p->address == 0x1D0000); *d = *esp_app_get_description(); if (stock_before) strcpy(d->project_name, "stock"); return lookup_fails; }
esp_err_t esp_ota_mark_app_invalid_rollback_and_reboot(void) { if (no_previous) return -1; end = WENT_BACK; longjmp(out, 1); }
int esp_app_get_elf_sha256(char *d, size_t n) { memcpy(d, build_id, n); return 16; }
uint32_t esp_random(void) { return (uint32_t)rand() * 2654435761u; }
esp_reset_reason_t esp_reset_reason(void) { return why; }
wake_t sleep_wake_reason(void) { return WAKE_RESET; }

#ifdef FIX1
static bool settings_loaded(void) { return settings_ok(); }
static void settings_retry(void) { }
static void settings_mark_store_used(void) { }
static void at_confirmation(void) { }
#endif
#if !defined FIX1 && !defined FIX2
static bool settings_ok(void) { return settings_loaded(); }       // what INFO says; until 1.2.0 it stayed false after a saving that had failed
#endif
#ifdef FIX2
#define OURS   0x31435050u
#define IN_USE 0xFFFFFFFEu
static bool blank(const uint8_t *p, size_t n) { while (n && *p == 0xFF) p++, n--; return !n; }
static bool settings_prove(void) { uint32_t any = esp_random(); return cfg_set("proof", &any, sizeof any); }
static bool guard_first(void) { return false; }
#endif
#if defined FIX1 || defined FIX2                  // before the third review some things did not exist
static void settings_allow(bool on) { }
static void guard_early(void) { }
static bool guard_settings(void) { return true; }
static void guard_adopt(void) { }
static __attribute__((noinline)) bool ask(health_t h, uint32_t ms) { return guard_confirm_update(h, ms, false); }
#else
static __attribute__((noinline)) bool ask(health_t h, uint32_t ms) { return guard_confirm_update(h, ms); }
#endif
static void power_up(void)                        // forgets everything that is only in memory
{
    sim_restart();
#ifdef FIX1
    s_ok = s_confirmed = false;
#else
#ifdef FIX2
    s_open = s_save_failed = false;
#else
    s_part = NULL; s_allowed = s_remains = s_sick = s_renewed = s_tidied = false; s_failed = 0; settings_expect(list); memset(&s_saved, 0, sizeof s_saved);
    s_ram = 0; s_why = BOOT_NORMAL; s_trial = (trial_t){ 0 }; s_early = s_leave = s_stored = false;
#endif
    s_loaded = s_used = false;
    s_version = VERSION_UNKNOWN;
#endif
    g_settings = (settings_t)DEFAULTS; s_count = 0; end = RUNS;
}
static const settings_t MINE = { .interval_s = 7200, .shuffle = 1, .battery_mark = 0, .name = "Grandma", .daily_min = 555, .local = { .offset_min = 60 } };
static const settings_t USUAL = DEFAULTS;
static bool same(const settings_t *a, const settings_t *b) { return !memcmp(a, b, sizeof *a); }
static bool mine(void) { return same(&g_settings, &MINE); }
static settings_t theirs;                         // what the owner has saved last
static uint8_t start_with[sizeof cfg]; static bool had_list;       // the flash when the trial began
static void on_trial(void) { memcpy(start_with, cfg, sizeof cfg); had_list = list; strcpy(build_id, "00000000000000b2"); state = ESP_OTA_IMG_PENDING_VERIFY; why = ESP_RST_SW; memset(&R, 0, sizeof R); power_up(); }
static void first_frame(void)                     // with nothing in its settings area
{
    old_table = unsteady = at_once = hanging = list = stock_before = false; P.size = 0x3000; memset(weak, 0, sizeof weak); memset(cfg, 0xFF, sizeof cfg);
    power_up();
    strcpy(build_id, "00000000000000a1"); why = ESP_RST_SW; state = ESP_OTA_IMG_VALID; lookup_fails = mark_fails = no_previous = other_next = false; memset(&R, 0, sizeof R);
}
static void frame(void)                           // a frame in use, a new version on trial
{
    first_frame();
    settings_init(); settings_allow(true); g_settings = theirs = MINE; assert(settings_save()); settings_mark_store_used(); guard_boot();
    list = true;
    on_trial();
}
// main.c in short: start, then ask until something is decided
static bool confirmed;
static uint32_t begin = 300;                      // tests that repeat this thousands of times begin later: fewer rounds until the time is over
static void run(bool store_ok)
{
    confirmed = false;
    if (setjmp(out)) return;
    guard_early();
    if (guard_settings()) settings_init();
    guard_boot();
    for (volatile uint32_t ms = begin; ms < 20000 && !confirmed; ms += 20) {
        if (!settings_loaded() && (ms % 5000 == 0 || ms == begin + 400)) settings_retry();
        confirmed = ask((health_t){ store_ok, settings_ok(), true, true }, ms);
    }
    if (confirmed) guard_adopt();
    if (confirmed && !dead) list = true;          // from now on photos may be stored, whether something could be noted here or not
}

// The two cases of the second review: values that cannot be read, and a loader's record that cannot be read. Neither may be confirmed.
static void review(void)
{
    frame(); no_reading = true; run(true); assert(!confirmed && state != ESP_OTA_IMG_VALID);
    frame(); lookup_fails = true; run(false); assert(!confirmed && state != ESP_OTA_IMG_VALID);
}
#ifndef FIX1

// The case of the third review: one reading during the trial delivers something wrong, and nobody says so.
static void silent(void)
{
    frame(); run(true); assert(confirmed && mine()); long n = calls, kept = 0;
    for (long k = 0; k < n; k++) for (int w = 0; w < WAYS; w++) {
        frame(); bad = k; rubbish = true; way = w; scope = 1; run(true);
        if (confirmed && !mine()) { printf("  WRONG: reading %ld, way %d: confirmed with interval %u instead of %u, settings_ok %d\n", k, w, g_settings.interval_s, MINE.interval_s, settings_ok()); assert(!"a confirmed version uses the owner's settings"); }
        kept += confirmed;
    }
    printf("  one wrong reading, %ld times: %ld confirmed, always with the owner's settings\n", n * WAYS, kept);
}

// ---- frames with a past ----
static bool nvs_way(const char *key, const void *v, size_t n)      // as versions 1.0 to 1.2 saved a value: the storage library
{
    nvs_handle_t h; const esp_partition_t *p;
    if (!registered && !old_table) esp_partition_register_external(NULL, P.address, P.size, "cfg", 1, 2, &p);
    esp_err_t e = nvs_flash_init_partition("cfg");
    if (!e) e = nvs_open_from_partition("cfg", "picpak", NVS_READWRITE, &h);
    if (!e) { e = nvs_set_blob(h, key, v, n); if (!e) e = nvs_commit(h); nvs_close(h); }
    nvs_flash_deinit_partition("cfg");
    return !e;
}
static bool looking_changes;                      // the library has written something when it was only asked
static size_t nvs_reads(const char *key, void *v, size_t n)        // what the version before would find; 0 = nothing. On a copy
{
    static uint8_t keep[sizeof cfg]; nvs_handle_t h; const esp_partition_t *p; bool was = unsteady;
    memcpy(keep, cfg, sizeof cfg); unsteady = false;
    if (!registered && !old_table) esp_partition_register_external(NULL, P.address, P.size, "cfg", 1, 2, &p);
    esp_err_t e = nvs_flash_init_partition("cfg");
    if (!e) e = nvs_open_from_partition("cfg", "picpak", NVS_READONLY, &h);
    if (!e) { e = nvs_get_blob(h, key, v, &n); nvs_close(h); }
    nvs_flash_deinit_partition("cfg");
    looking_changes = memcmp(keep, cfg, sizeof cfg);
    memcpy(cfg, keep, sizeof cfg); unsteady = was;
    return e ? 0 : n;
}
static const char *const PAST[] = { "new", "saved by version 1.2", "saved by version 1.0", "often changed", "in two sectors", "a sector change later", "a saving cut off", "a sector change cut off",
                                    "taken over from 1.2", "back to 1.2 for a while", "a saving of ours cut off", "with the table of version 1.0", "never saved with 1.2", "never used" };
enum { PASTS = sizeof PAST / sizeof *PAST, NEVER_USED = PASTS - 1, NEVER_SAVED = PASTS - 2 };
static void again(void) { memcpy(cfg, start_with, sizeof cfg); list = had_list; memset(weak, 0, sizeof weak); on_trial(); }
static bool sector_used(size_t p) { return p < P.size / 4096 && memcmp(cfg + p * 4096, "\xFF\xFF\xFF\xFF", 4); }
static int sectors(void) { return sector_used(0) + 2 * sector_used(1) + 4 * sector_used(2) + 8 * sector_used(3); }
static void past(int n)                           // everything as if this had happened before; then a new version on trial
{
    uint8_t one = 1, none = 0, count = 0;
    frame();
    if (n) first_frame();
    if (n == 11) { old_table = true; P.size = 0x4000; }
    if (n == 2) memset(&theirs.local.more, 0, sizeof theirs.local.more);
    if (n && n != NEVER_USED) assert(nvs_way("app", "00000000000000a1", 17) && nvs_way("crashes", &none, 1) && (n == NEVER_SAVED || nvs_way("settings", &theirs, n == 2 ? 48 : 104)));
    if (n == 2) assert(nvs_way("shown", &theirs, 12)); else if (n && n < NEVER_SAVED) assert(nvs_way("store", &one, 1) && nvs_way("proof", &theirs, 4));
    for (int i = 0; n == 3 ? i < 4 : n == 4 ? !sector_used(1) : ((n >= 5 && n <= 8) || n == 11) && i < 74; i++) {
        settings_t s = theirs; s.daily_min = (uint16_t)i; count = (uint8_t)(i + 1);
        assert(nvs_way("settings", &s, sizeof s) && nvs_way("crashes", &count, 1) && nvs_way("settings", &theirs, sizeof theirs));
    }
    if (n == 6) { calls = 0; count++; memcpy(start_with, cfg, sizeof cfg); assert(nvs_way("crashes", &count, 1)); long all = calls; memcpy(cfg, start_with, sizeof cfg); power_up(); cut = all - 3; nvs_way("crashes", &count, 1); assert(dead); }
    if (n == 7) {                                 // cut off in the middle of the copying
        int before; long all;
        do { memcpy(start_with, cfg, sizeof cfg); before = sectors(); count++; calls = 0; assert(nvs_way("crashes", &count, 1)); all = calls; } while (sectors() == before && count < 250);
        assert(count < 250); memcpy(cfg, start_with, sizeof cfg); power_up(); cut = all - all / 5; nvs_way("crashes", &count, 1); assert(dead);
    }
    if (n >= 8 && n <= 10) {
        settings_init(); settings_allow(true); assert(same(&g_settings, &theirs)); g_settings.daily_min = 5; assert(settings_save()); g_settings = theirs; assert(settings_save());
    }
    if (n == 9) { settings_t s = theirs; s.shuffle = 0; assert(nvs_way("crashes", &one, 1) && nvs_way("settings", &s, sizeof s) && nvs_way("proof", &one, 1) && nvs_way("settings", &theirs, sizeof theirs)); }
    if (n == 10) {                                // while the new sector is being written
        long k = 0; g_settings.daily_min = 5; calls = 0; assert(settings_save()); for (int w = 0; w < 2; k++) w += did[k] == 2;
        g_settings = theirs; assert(settings_save()); g_settings.daily_min = 5; calls = 0; cut = k - 1; assert(!settings_save() && dead);
    }
    if (n >= NEVER_SAVED) theirs = USUAL;
    list = n != NEVER_USED;
    on_trial();
}
#define EACH_PAST(h) const char *only_ = getenv("PAST"); for (int h = only_ ? atoi(only_) : 0; h < (only_ ? atoi(only_) + 1 : PASTS); h++)

// A version on trial changes no value: every sector that has any in use is the same, byte for byte.
static uint32_t sum(const void *a, size_t n, const void *b, size_t m) { return crc32_update(crc32_update(0xFFFFFFFF, a, n), b, m); }
static bool used_item(const uint8_t *page, int i)                   // whole, and all of it in use
{
    const uint8_t *e = page + 64 + 32 * i;
    if (!e[2] || e[2] > 126 - i || sum(e, 4, e + 8, 24) != rd32(e + 4)) return false;
    for (int k = i; k < i + e[2]; k++) if ((page[32 + k / 4] >> 2 * (k % 4) & 3) != 2) return false;
    return true;
}
static bool in_use(const uint8_t *page) { return rd32(page) != 0xFFFFFFFF && rd32(page) >= 0xFFFFFFF8 && sum(page + 4, 24, page, 0) == rd32(page + 28) && !blank(page + 32, 4064); }
static bool has_values(const uint8_t *page)
{
    for (int i = 0; in_use(page) && i < 126; i++) if (used_item(page, i)) return true;
    return false;
}
static void untouched(const char *what)
{
    for (size_t s = 0; s < P.size; s += 4096) {
        if (!memcmp(cfg + s, start_with + s, 4096) || !has_values(start_with + s)) continue;
        printf("  CHANGED (%s): sector %zu\n", what, s / 4096); assert(!"a version on trial changes no value");
    }
}

// The original library may leave all sectors in use, when the power fails in the middle of a sector change. Then there is no room for the proof: the new version
// goes back and has not changed a byte. The library puts it right at the next start of the version before, and then a trial succeeds.
static bool room(void) { for (size_t s = 0; s < P.size; s += 4096) if (!in_use(start_with + s)) return true; return false; }
static void succeeds(void)
{
    on_trial(); run(true);
    if (!room()) {
        assert(!confirmed && end == WENT_BACK && !memcmp(cfg, start_with, sizeof cfg));
        power_up(); const esp_partition_t *p; if (!old_table) esp_partition_register_external(NULL, P.address, P.size, "cfg", 1, 2, &p);
        assert(!nvs_flash_init_partition("cfg")); on_trial(); run(true);
    }
    assert(confirmed && state == ESP_OTA_IMG_VALID && settings_ok());
}

// Confirmed means: the owner's settings are in force, the storage has just kept a new value and given it back, and nothing else has been changed.
static void at_confirmation(void)
{
    if (!settings_ok() || !same(&g_settings, &theirs)) { printf("  WRONG: confirmed with interval %u instead of %u, settings_ok %d\n", g_settings.interval_s, theirs.interval_s, settings_ok()); assert(!"a confirmed version uses the owner's settings"); }
    assert(proofs || at("proof") >= 0);
    untouched("at the moment of the confirmation");
}

// ... and its library still finds every value.
static const char *const VALUES[] = { "settings", "store", "app", "crashes", "shown", "proof" };
typedef struct { size_t n[6]; uint8_t v[6][256]; } library_t;
static library_t before;
static void library_finds(library_t *l) { memset(l, 0, sizeof *l); for (int i = 0; i < 6; i++) l->n[i] = nvs_reads(VALUES[i], l->v[i], sizeof l->v[i]); }
static void went_back(const char *what)
{
    library_t now; untouched(what); power_up(); library_finds(&now);
    for (int i = 0; i < 6; i++) if (now.n[i] != before.n[i] || memcmp(now.v[i], before.v[i], now.n[i])) { printf("  LOST for the version before (%s): %s, %zu bytes instead of %zu\n", what, VALUES[i], now.n[i], before.n[i]); assert(!"after going back everything is still there"); }
}

// Version 1.2 loses values that are in two sectors at the same time. With one old sector it never comes to that. With more there is a moment that cannot be
// avoided, between two writings of four bytes: ours is in force, the first of the old ones is retired and the last one not yet. Only then may its library find
// something else, and it is counted.
static long gaps;
static bool in_the_gap(void)
{
    int old = 0, then = 0; bool ours = false;
    for (size_t p = 0; p < P.size; p += 4096) {
        then += has_values(start_with + p); if (!has_values(cfg + p)) continue;
        if (rd32(cfg + p) == IN_USE && rd32(cfg + p + 12) == OURS) ours = true; else old++;
    }
    return ours && old && old < then;
}

// Whatever it was, it is over, and the frame starts again: the owner's settings are in force, the version before would find the same ones, and new ones can be
// saved. After that one sector is in use and all others are blank: there is always a place for the next change. `or_these`: a saving was cut off, or the flash
// has stopped working in the middle of it. Then the two versions may disagree whether it had already happened, until this one has tidied up.
// `damaged`: a bit in the flash is wrong. Until this version has written, that one finds what it would have found without us.
static bool damaged;
static bool fits(const settings_t *s, const uint8_t *v, size_t n) { return n ? (n == 48 || n == 104) && !memcmp(v, s, n) : same(s, &USUAL); }      // n = 0: nothing found
static void unharmed(const char *what, const settings_t *want, const settings_t *or_these)
{
    uint8_t v[256]; settings_t s = *want; int blanks = 0;
    power_up(); why = ESP_RST_POWERON; settings_init();
    if (!settings_loaded() || !same(&g_settings, want)) { printf("  LOST (%s): loaded %d, interval %u, daily_min %u\n", what, settings_loaded(), g_settings.interval_s, g_settings.daily_min); assert(!"the owner's settings are still there"); }
    size_t n = nvs_reads("settings", v, sizeof v); bool found = fits(want, v, n);
    if (!found && or_these && fits(or_these, v, n)) { settings_allow(true); found = fits(want, v, n = nvs_reads("settings", v, sizeof v)); }
    if (!found && in_the_gap()) { gaps++; found = true; }
    if (!found && !(damaged && n == before.n[0] && !memcmp(v, before.v[0], n))) { printf("  GONE (%s): the library finds %zu bytes\n", what, n); assert(!"the version before finds them too"); }
    settings_allow(true); g_settings.daily_min = s.daily_min = 77;
    if (!settings_save()) { printf("  STUCK (%s)\n", what); assert(!"new settings can be saved"); }
    for (size_t i = 0; i < P.size; i += 4096) blanks += blank(cfg + i, 4096);
    if (blanks != (int)(P.size / 4096) - 1) { printf("  FULL (%s): %d blank sectors\n", what, blanks); assert(!"one sector in use, the others blank"); }
    power_up(); settings_init(); assert(settings_ok() && same(&g_settings, &s) && nvs_reads("settings", v, sizeof v) == sizeof s && !memcmp(v, &s, sizeof s) && !looking_changes);
}

// The faults: an access fails, or it reports success and does not do it rightly (`way`); once or from then on; from then on also only readings or only
// writings. next_fault sets the next one; those that would be the same as another one are left out.
typedef struct { int kind, way, scope; long k, n; } fault_t;
static uint8_t was[sizeof did];
static fault_t faults(void) { memcpy(was, did, sizeof was); assert(calls <= (long)sizeof was); return (fault_t){ .k = -1, .n = calls }; }      // after a run without a fault
static bool next_fault(fault_t *f, char *text, size_t cap, const char *what)
{
    for (;;) {
        if (++f->k >= f->n) {
            f->k = 0;
            if (!(f->kind & 1) || ++f->scope > 2) { f->scope = 0; if (f->kind < 2 || ++f->way >= WAYS) { f->way = 0; if (++f->kind > 3) return false; } }
        }
        int sc = f->kind & 1 ? (const int[]){ 15, 1, 6 }[f->scope] : 15, ways = f->kind < 2 ? 1 : was[f->k] == 1 || f->kind & 1 ? WAYS : was[f->k] == 2 ? 3 : 1;
        if (!(was[f->k] & sc) || f->way >= ways) continue;
        bad = f->k; lasting = f->kind & 1; rubbish = f->kind > 1; way = f->way; scope = sc;
        snprintf(text, cap, "%s; access %ld %s%s, way %d, scope %d", what, f->k, rubbish ? "lies" : "fails", lasting ? " from then on" : "", way, sc);
        return true;
    }
}

// One thing goes wrong during a trial, at every single access in turn.
static void one_fault(void)
{
    begin = 8600; watching = true;
    EACH_PAST(h) {
        past(h); succeeds(); assert(same(&g_settings, &theirs)); unharmed(PAST[h], &theirs, NULL); past(h);
        again(); library_finds(&before); run(true); long tries = 0, back = 0, kept = 0, unread = 0; char t[160]; fault_t f = faults();
        for (;;) {
            again();
            if (!next_fault(&f, t, sizeof t, PAST[h])) break;
            run(true); tries++;
            if (confirmed) settings_mark_store_used();       // main.c notes that there is a list of photos some seconds after the first one has come
            // (Marked, and only the look at the mark failed: everything had been proven before. It restarts and looks again.)
            if (confirmed) { kept++; assert(state == ESP_OTA_IMG_VALID && same(&g_settings, &theirs)); }
            else { back++; assert(end != RUNS && (state != ESP_OTA_IMG_VALID || end == RESTARTED)); went_back(t); }
            // A new frame whose storage takes nothing any more once the version is confirmed: photos can be stored, but nothing here shows that settings never were. So the
            // next start says that it cannot read them. The usual ones are in use, which are the right ones, and a reset ends it as soon as something can be written.
            if (h == NEVER_USED && confirmed && lasting) {
                power_up(); why = ESP_RST_POWERON; settings_init(); assert(same(&g_settings, &USUAL));
                if (!settings_loaded()) { unread++; settings_allow(true); assert(!settings_save() && settings_reset()); }
            }
            unharmed(t, &theirs, NULL);
        }
        printf("  %-29s a fault at each of %ld accesses during a trial, %ld in all: %ld confirmed, %ld went back or restarted; settings never lost, never wrong ones confirmed", PAST[h], f.n, tries, kept, back);
        if (unread) printf(" (%ld times the storage of a new frame took nothing any more: unreadable, and said so)", unread);
        puts("");
    }
    frame(); no_reading = true; run(true); assert(!confirmed && end == WENT_BACK && state != ESP_OTA_IMG_VALID);
}

// One bit reads wrong for as long as the frame runs, from the start or from some moment on, or it really is wrong in the flash; on trial, and in a confirmed
// version that has something to save.
static void bits(void)
{
    static uint8_t good[sizeof cfg]; const bool all = getenv("ALL") != NULL; long tries = 0, kept = 0, done = 0, unread = 0;
    begin = 8600; watching = true;
    EACH_PAST(h) {
        past(h); run(true); long n = calls; memcpy(good, start_with, sizeof good);
        for (long b = rand() % 29; b < (long)P.size * 8; b += all ? 1 : good[b / 8] == 0xFF ? 331 : 29) for (int from = 0; from < 3; from++) for (int trial = 0; trial < 2; trial++) {
            char t[160]; const bool lasts = from == 2; tries++;
            memcpy(cfg, good, sizeof cfg); list = h != NEVER_USED; if (lasts) cfg[b / 8] ^= (uint8_t)(1 << b % 8);
            on_trial(); if (!trial) state = ESP_OTA_IMG_VALID;
            damaged = lasts; if (lasts) library_finds(&before);
            if (!lasts) { flip = b; flip_from = from ? rand() % n : 0; flip_to = LONG_MAX; }
            snprintf(t, sizeof t, "%s; bit %ld of byte 0x%lx wrong %s %ld%s", PAST[h], b % 8, b / 8, lasts ? "in the flash" : "from access", flip_from, trial ? ", on trial" : "");
            run(true); kept += confirmed && trial;
            if ((trial ? confirmed : settings_loaded()) && !same(&g_settings, &theirs)) { printf("  WRONG (%s): interval %u, daily_min %u\n", t, g_settings.interval_s, g_settings.daily_min); assert(!"wrong settings are never called right"); }
            if (trial && !confirmed) untouched(t);
            settings_t want = theirs;
            if (!trial) { g_settings.daily_min = 78; if (settings_save()) { want.daily_min = 78; done++; } }
            if (lasts) {                          // it may make the settings unreadable. But then the frame says so, and leaves them alone until the owner resets them
                power_up(); settings_init(); assert(!settings_loaded() || same(&g_settings, &want));
                if (!settings_loaded()) { unread++; assert(h && h != 8 && h != 10); assert(!memcmp(cfg, start_with, sizeof cfg) && !settings_ok()); settings_allow(true); assert(!settings_save() && settings_reset() && settings_ok()); }
                if (trial && !confirmed) continue;            // (the version before may see it in another way)
            }
            if (!lasts || settings_loaded()) unharmed(t, same(&g_settings, &USUAL) && lasts ? &USUAL : &want, NULL);
        }
    }
    damaged = false;
    printf("  %ld times one bit was wrong (%ld trials confirmed, %ld savings done, %ld times the settings were unreadable, and said so): never wrong settings called right, nothing lost, saving works afterwards\n", tries, kept, done, unread);
}

// The third fix round: a bit of our own sector has changed for good. A single one, wherever it is, does no harm: all values are right at every start, and as soon as
// something may be written the sector is written anew. With two of them no value is ever wrong, but the settings may be unreadable; then the frame says so.
#ifndef FIX2                                      // version 1.2 had no sector of its own to mend
static void mends(void)
{
    static uint8_t good[sizeof cfg]; const int step = getenv("STEP") ? atoi(getenv("STEP")) : 7; long single = 0, twos = 0, lost = 0;
    EACH_PAST(h) {
        begin = 8600; past(h); succeeds(); assert(in_use(cfg) + in_use(cfg + 4096) + in_use(cfg + 8192) + in_use(cfg + 12288) == 1);
        const size_t s = in_use(cfg) ? 0 : in_use(cfg + 4096) ? 4096 : in_use(cfg + 8192) ? 8192 : 12288; assert(rd32(cfg + s + 12) == OURS);
        memcpy(good, cfg, sizeof good); library_t is = { 0 }; for (int i = 0; i < 4; i++) if (cfg_get(KEYS[i], is.v[i], VALUE_MAX, &is.n[i]) != CFG_OK) is.n[i] = 0;
        for (long k = 0; k < 32768 + 56000 / step; k++) {
            const long a = k < 32768 ? k : rand() % 32768, b = k < 32768 ? a : rand() % 3 ? a / 8 * 8 + rand() % 200 : rand() % 32768; const bool two = a != b && b < 32768;
            if (k < 32768 && k % step && (step > 7 || (k >= 512 && good[s + (size_t)k / 8] == 0xFF))) continue;
            memcpy(cfg, good, sizeof cfg); cfg[s + (size_t)a / 8] ^= (uint8_t)(1 << a % 8); if (two) cfg[s + (size_t)b / 8] ^= (uint8_t)(1 << b % 8);
            char t[100]; snprintf(t, sizeof t, "%s; bit %ld%s", PAST[h], a, two ? " and another one" : ""); if (two) twos++; else single++;
            for (int start = 0; start < 3; start++) {
                power_up(); settings_init(); if (start) settings_allow(true);
                if (two && !settings_loaded()) {
                    if (!start) lost++;
                    if (!same(&g_settings, &USUAL)) { printf("  LOST LATER (%s, start %d): bits %ld and %ld\n", t, start, a, b); assert(!"unreadable from the beginning, or not at all"); }
                    continue;
                }
                if (!settings_ok() || !same(&g_settings, &theirs)) { printf("  LOST (%s): loaded %d, interval %u\n", t, settings_loaded(), g_settings.interval_s); assert(!"one wrong bit costs nothing"); }
                for (int i = 1; i < 4; i++) {
                    uint8_t v[VALUE_MAX]; size_t n = 0; cfg_t r = cfg_get(KEYS[i], v, sizeof v, &n);
                    if (!(two && r == CFG_FAIL) && (n != is.n[i] || memcmp(v, is.v[i], n) || r == CFG_FAIL)) { printf("  WRONG (%s): %s, answer %d, %zu bytes\n", t, KEYS[i], r, n); assert(!"all values are right"); }
                }
            }
            if (!settings_loaded()) continue;
            int blanks = 0; for (size_t i = 0; i < P.size; i += 4096) blanks += blank(cfg + i, 4096);
            uint8_t *img = image(); force_t f = in_force(img, NULL);
            if (!two && (!f.whole || sick(&f) || blanks != (int)(P.size / 4096) - 1)) { printf("  NOT WRITTEN ANEW (%s): %d blank sectors\n", t, blanks); assert(!"one intact sector"); }
            free(img);
        }
        // There is no other place that takes it: tried once, and then left alone until the next restart. The settings go on working
        memcpy(cfg, good, sizeof cfg); cfg[s + 500] ^= 4; memset(erased, 0, sizeof erased);
        for (int start = 0; start < 5; start++) {
            power_up(); s_renewed = start; settings_init(); assert(settings_ok() && same(&g_settings, &theirs));
            bad = calls; lasting = 1; scope = 2; settings_allow(true); no_faults();
        }
        for (int i = 0; i < 4; i++) assert(erased[i] <= 4);
        settings_retry(); power_up(); settings_init(); assert(settings_ok() && same(&g_settings, &theirs));
    }
    printf("  one bit of our sector is wrong for good, %ld times: all values right, and the sector written anew; two of them, %ld times: never a wrong value, %ld times the settings unreadable, and said so\n", single, twos, lost);
}
#else
static void mends(void) { }
#endif

// The power fails at every single access: of a trial, of a saving, of a reset. Then once more, while the next start puts things right; or what was being written
// or erased reads differently each time, until it is written or erased again. Then it is settled at the first start that may write, whether something is saved there
// or not (that alone would settle it, too), and also if the settings can only be read when writing is allowed already.
static void saves_something(void) { const uint8_t c = 9; for (int i = 0; i < 9 && !dead && !cfg_set("crashes", &c, 1); i++) settings_retry(); }
static void cuts(void)
{
    static const char *const WHAT[] = { "trial", "saving", "reset" }, *const THEN[] = { "", ", twice", ", unsteady", ", unsteady, nothing saved since", ", unsteady until erased, read late" }; long tries = 0;
    begin = 8600; watching = true;
    EACH_PAST(h) for (int what = 0; what < 3; what++) for (long k = 0, n = 1; k < n; k++) for (int then = 0; then < 5; then++) {
        char t[160]; const settings_t neu = { .interval_s = 3600, .name = "New", .daily_min = 5 };
        if (!k && !then) { past(h); library_finds(&before); } else again();
        tries++; if (what) state = ESP_OTA_IMG_VALID;
        at_once = then > 2; hanging = then == 4;
        snprintf(t, sizeof t, "%s; %s cut off at access %ld%s", PAST[h], WHAT[what], k, THEN[then]);
        if (!what) { cut = k; run(true); }
        else { settings_init(); settings_allow(true); calls = 0; cut = k; if (what == 1) { g_settings = neu; settings_save(); } else settings_reset(); }
        if (!dead) { n = 0; continue; }
        if (!what && state != ESP_OTA_IMG_VALID) went_back(t);
        n = k + 2; unsteady = then > 1;
        if (then == 1) { power_up(); settings_init(); calls = 0; cut = rand() % 130; settings_allow(true); saves_something(); }
        power_up(); if (then == 4) { no_reading = true; settings_init(); settings_allow(true); no_reading = false; } else settings_init();
        for (int i = 0; i < 50 && !settings_loaded(); i++) settings_retry();
        if (!settings_loaded()) { printf("  UNREADABLE (%s)\n", t); assert(!"readable after a power cut"); }
        settings_t now = g_settings;
        if (!(same(&now, &theirs) || (what == 1 && same(&now, &neu)) || (what == 2 && same(&now, &USUAL)))) { printf("  WRONG (%s): interval %u, daily_min %u\n", t, now.interval_s, now.daily_min); assert(!"the old settings or the new ones"); }
        // Unsteady bits may decide between old and new at each start, but only until this version is confirmed and tidies up. (If there was no sector of its own, or if
        // version 1.2 has written into it since, until it saves something. That is its own name, at the first start.)
        bool ours = false; for (const uint8_t *s = start_with; s < start_with + P.size; s += 4096) ours |= in_use(s) && rd32(s + 16) == sum(s + 32, 4064, s, 0);
        if (then > 1) { settings_allow(true); if (then == 2 || !ours) saves_something(); settings_retry(); now = g_settings; }
        for (int i = 0; then > 1 && i < 5; i++) { power_up(); settings_init(); if (!settings_ok() || !same(&g_settings, &now)) { printf("  UNSTEADY (%s)\n", t); assert(!"settled for good"); } }
        for (size_t p = 0; then > 1 && p < P.size; p += 4096) if (in_use(cfg + p) && weak[p] & 1) { printf("  WEAK (%s): the bit that puts the settings into force still reads differently each time\n", t); assert(!"firm since the first start"); }
        if (then > 2) { settings_allow(true); saves_something(); }        // for version 1.2 bits may still be unsteady that mean nothing to this one
        unharmed(t, &now, what == 1 ? same(&now, &neu) ? &theirs : &neu : what == 2 ? same(&now, &USUAL) ? &theirs : &USUAL : NULL);
    }
    printf("  the power failed at %ld moments of trials, savings and resets: afterwards the old settings or the new ones (%ld times between two old sectors)\n", tries, gaps);
}

static void saves(void)
{
    // each access of one saving goes wrong in turn: success is only reported when it is true, otherwise the old settings stay, and a repetition saves
    long good = 0, no = 0, unsure = 0;
    EACH_PAST(h) {
        past(h); state = ESP_OTA_IMG_VALID; settings_init(); settings_allow(true); g_settings.daily_min = 1; calls = 0; assert(settings_save());
        char t[160]; fault_t f = faults();
        for (;;) {
            again(); state = ESP_OTA_IMG_VALID; settings_init(); settings_allow(true); g_settings.daily_min = 1; calls = 0;
            if (!next_fault(&f, t, sizeof t, PAST[h])) break;
            bool ok = settings_save(), either = !ok && !settings_loaded();
            settings_t want = theirs, neu = theirs; neu.daily_min = 1; if (ok) want = neu;
            assert(!ok || settings_ok()); if (ok) good++; else no++;
            // "not sure" is only for a flash that cannot be read any more; or on a new frame, where a sector without its last bit is the only one there is
            assert(!either || (lasting && (scope & 1 || h == NEVER_USED)));
            // A saving that failed leaves no mark: when the flash works again the settings are in order without having been saved, and the next saving works
            if (!lasting) { no_faults(); if (!ok) { settings_retry(); if (!settings_ok()) { printf("  STILL BROKEN (%s): the flash works again, the settings are called unusable\n", t); assert(!"a saving that failed leaves no mark"); } g_settings = neu; assert(settings_save() && settings_ok()); } want = neu; }
            else if (either) {                    // the flash has stopped working right after the deciding bit: the frame says that it does not know
                unsure++; power_up(); settings_init(); if (same(&g_settings, &neu)) want = neu;
            }
            unharmed(t, &want, lasting && ok ? &theirs : either ? same(&want, &neu) ? &theirs : &neu : NULL);
        }
    }
    // settings that are there but unreadable are not written over by defaults, and come back
    frame(); no_reading = true; settings_init(); settings_allow(true); no_reading = false;
    assert(!settings_loaded() && !settings_save() && !settings_ok()); settings_retry(); assert(settings_ok() && mine());
    printf("  a saving that fails or is silently lost is noticed (%ld done, %ld refused, %ld of them not sure), and the old settings stay; unreadable ones are never written over (%ld times it stopped between two old sectors)\n", good, no, unsure, gaps);
}

// Kept are only versions in which everything works for half a second without a break, and is looked at ten times or more in that time.
static bool stays(int what, uint32_t step, uint32_t gap)      // one of the four things fails for one round in every `gap` ms
{
    frame(); confirmed = false;
    if (setjmp(out)) return false;
    settings_init(); guard_boot();
    for (volatile uint32_t ms = 300; ms < 20000 && !confirmed; ms += step) {
        bool h[4] = { true, true, true, true }; h[what] = (ms - 300) % gap >= step;
        confirmed = ask((health_t){ h[0], h[1] && settings_ok(), h[2], h[3] }, ms);
    }
    return confirmed;
}
static void trial(void)
{
    watching = true;
    for (int what = 0; what < 4; what++) {
        assert(!stays(what, 20, 500) && end == WENT_BACK && state != ESP_OTA_IMG_VALID && !memcmp(cfg, start_with, sizeof cfg));    // comes and goes: never kept
        assert(stays(what, 20, 540) && state == ESP_OTA_IMG_VALID && mine());
        assert(!stays(what, 100, 1000) && end == WENT_BACK);                                                                       // a loop that hardly gets round
        assert(stays(what, 100, 1100));
    }
    puts("  health that comes and goes never confirms, whichever of the four things it is; half a second without a break does");
}

static bool asks(uint32_t from, uint32_t to) { bool ok = false; for (uint32_t ms = from; ms < to && !ok; ms += 20) ok = ask((health_t){ true, settings_ok(), true, true }, ms); return ok; }
static void lookup(void)
{
    // the reviewer's second case: the loader's record cannot be read and the photo memory does not work
    for (int store_ok = 0; store_ok < 2; store_ok++) { frame(); lookup_fails = true; run(store_ok); assert(!confirmed && guard_version() == VERSION_UNKNOWN && end == RESTARTED); }
    // A record that says no is believed. One that says something nobody ever writes was torn by a power cut: this version is still on trial, if it is the record that
    // counts. It proves itself and has an orderly record then, or goes back.
    const esp_ota_img_states_t odd[] = { ESP_OTA_IMG_INVALID, ESP_OTA_IMG_ABORTED, ESP_OTA_IMG_UNDEFINED, (esp_ota_img_states_t)77 };
    for (int i = 0; i < 4; i++) for (int other = 0; other < 2; other++) for (int store_ok = 0; store_ok < 2; store_ok++) {
        frame(); state = odd[i]; other_next = other; run(store_ok);
        if (i < 2 || other) assert(!confirmed && end == RESTARTED && state == odd[i]);
        else assert(store_ok ? confirmed && state == ESP_OTA_IMG_VALID && settings_ok() && mine() : !confirmed && end == WENT_BACK);
    }
    // four such restarts lead to safe mode, where nothing is changed and USB works
    frame(); lookup_fails = true;
    for (int i = 0; i < GUARD_LIMIT; i++) { run(true); assert(end == RESTARTED); why = ESP_RST_PANIC; power_up(); }
    settings_init(); assert(guard_boot());
    // the record becomes readable in time
    frame(); lookup_fails = true; settings_init(); guard_boot(); assert(!asks(300, 900)); lookup_fails = false; assert(asks(900, 1500));
    // confirming does not work: not confirmed, goes back; without a previous version: restart, counted
    frame(); mark_fails = true; run(true); assert(!confirmed && end == WENT_BACK);
    frame(); mark_fails = no_previous = true; run(true); assert(!confirmed && end == RESTARTED);
    frame(); run(false); assert(!confirmed && end == WENT_BACK);
    puts("  loader record unreadable, odd or torn, confirming fails, photo memory broken: never taken for confirmed");
}

// Exactly the formats that have ever been saved are accepted, with nothing in them that cannot have been saved. Everything else is there, but not usable:
// not confirmed, not corrected, not written over, until the owner resets it.
static void refused(const char *what)
{
    on_trial(); run(true); if (confirmed || settings_ok() || settings_loaded()) { printf("  ACCEPTED: %s\n", what); assert(!"settings that make no sense are not accepted"); }
    assert(end == WENT_BACK && !memcmp(start_with, cfg, sizeof cfg));
    state = ESP_OTA_IMG_VALID; power_up(); settings_init(); settings_allow(true); uint8_t c = 3;
    assert(same(&g_settings, &USUAL));            // the usual ones meanwhile
    assert(!settings_save() && !cfg_set("crashes", &c, 1) && !memcmp(start_with, cfg, sizeof cfg));
    assert(settings_reset() && settings_ok() && same(&g_settings, &USUAL));
    power_up(); settings_init(); assert(settings_ok() && same(&g_settings, &USUAL) && settings_store_used());
}
static void with(const char *what, const settings_t *s)      // with right checksums, in a sector of version 1.2 and in one of ours
{
    past(1); assert(nvs_way("settings", s, sizeof *s)); refused(what);
    past(0); assert(nvs_way("settings", s, sizeof *s)); refused(what);
}
static void values(void)
{
#define WITH(change) { settings_t s = MINE; change; with(#change, &s); }
    WITH(s.interval_s = 0x15181) WITH(s.shuffle = 2) WITH(s.battery_mark = 255) WITH(s.daily_min = 1440) WITH(s.local.offset_min = 901) WITH(s.local.more[2].at = 5)
    WITH(memset(s.name, 'x', sizeof s.name)) WITH(s.name[3] = '"') WITH(s.name[2] = 0) WITH(s.name[31] = 1)
    puts("  settings that make no sense are neither corrected nor written over nor confirmed, until the owner resets them");
}
static void schemas(void)
{
    frame(); memset(cfg, 0xFF, sizeof cfg); list = false; on_trial(); run(true); assert(confirmed && g_settings.interval_s == DAILY_S);      // first installation
    uint8_t v[128]; memset(v, 0, sizeof v);
    for (size_t n = 1; n <= 128; n++) if (n != 48 && n != 104) { past(1); memcpy(v, &MINE, sizeof MINE); assert(nvs_way("settings", v, n)); char t[40]; snprintf(t, sizeof t, "%zu bytes", n); refused(t); }
    // and what the settings themselves are written with is always accepted again
    for (int i = 0; i < 3000; i++) {
        char text[80]; int n = rand() % 60; frame(); settings_init(); settings_allow(true);
        for (int k = 0; k < n; k++) text[k] = (char)(1 + rand() % 255);
        text[n] = 0; assert(settings_set("name", text) && settings_save()); settings_t s = g_settings; power_up(); settings_init(); assert(settings_ok() && same(&g_settings, &s));
    }
    frame(); assert(settings_store_used() == true); settings_init(); assert(settings_store_used());                // before anything is read the answer is yes
    first_frame(); settings_init(); assert(settings_loaded() && !settings_store_used());
    frame(); no_reading = true; settings_init(); assert(settings_store_used());                                     // unreadable = yes
    puts("  settings of versions 1.0, 1.1, 1.2 and of today are accepted; those of any other length are not, until the owner resets them");
}

// "Never saved" is certain, or it is not said.
static void library_loses(long bit)               // one bit reads wrong while the storage library of version 1.2 has something to do
{
    uint8_t one = 1, v[256]; flip = bit; flip_to = LONG_MAX;
    assert(nvs_way("crashes", &one, 1)); nvs_handle_t h; size_t n = sizeof v;
    assert(!nvs_flash_init_partition("cfg") && !nvs_open_from_partition("cfg", "picpak", NVS_READONLY, &h) && nvs_get_blob(h, "settings", v, &n) == ESP_ERR_NVS_NOT_FOUND);
    no_faults(); nvs_flash_deinit_partition("cfg"); assert(!nvs_reads("settings", v, sizeof v));
}
static void absent(void)
{
    uint8_t one = 1, none = 0;
    first_frame(); on_trial(); run(true); assert(confirmed && settings_ok() && g_settings.interval_s == DAILY_S);
    // a frame with version 1.2 whose owner has never saved any settings
    first_frame(); assert(nvs_way("app", "00000000000000a1", 17) && nvs_way("crashes", &none, 1) && nvs_way("store", &one, 1) && nvs_way("proof", &MINE, 4));
    on_trial(); run(true); assert(confirmed && settings_ok() && g_settings.interval_s == DAILY_S);
    // Version 1.2 has lost the settings: after one disturbed reading its library has erased them, and says they never existed. But they are still there, and it
    // is certain that they were the last ones: they are back.
    for (int b = 0; b < 2; b++) {
        past(1); const uint8_t *e = live("settings"); assert(e); library_loses((e - cfg + (b ? 12 : -40)) * 8);      // in the name in its index item; in the value
        on_trial(); run(true);
        if (!mine()) { printf("  LOST: one bit was read wrong once by version 1.2, and the interval is %u instead of %u. settings_ok %d\n", g_settings.interval_s, MINE.interval_s, settings_ok()); assert(!"the owner's settings are still there"); }
        assert(confirmed && settings_ok());
    }
    // Something else has been written since, but not the settings: the same. If it cannot be certain any more, they are unreadable, not "never saved".
    past(1); const uint8_t *e = live("settings"); library_loses((e - cfg - 40) * 8); assert(nvs_way("crashes", &none, 1)); on_trial(); run(true); assert(confirmed && mine());
    past(1); e = live("settings"); library_loses((e - cfg - 40) * 8); cfg[e - cfg - 40] ^= 1; refused("a value that was erased, and is damaged");
    past(3); e = live("settings"); library_loses((e - cfg + 12) * 8); cfg[e - cfg + 12] ^= 1; refused("an index item that was erased, and is damaged. There are older ones");
    past(3); e = live("settings"); cfg[e - cfg + 12] ^= 1; refused("an index item in use that is damaged. There are older ones");
    past(1); e = live("settings"); library_loses((e - cfg - 40) * 8);
    for (int i = 0; !sector_used(1) && i < 200; i++) { one = (uint8_t)i; assert(nvs_way("crashes", &one, 1)); }      // the rest is in another sector
    on_trial(); run(true); assert(!confirmed || settings_ok());
#ifdef REAL_NVS
    refused("settings in an older sector");       // (the short library has erased that one)
#endif
    // The library did not recognise its sector any more, one bit in the header was wrong, and began anew in another one. The settings still lie there.
    past(1); for (size_t i = 0; i < 3; i++) if (sector_used(i)) { if (i) continue; memcpy(cfg + 4096, cfg, 4096); memset(cfg, 0xFF, 4096); cfg[4096 + 9] &= 0xFE; break; }
    assert(nvs_way("crashes", &none, 1) && nvs_way("app", "00000000000000a1", 17) && sector_used(0) && sector_used(1)); refused("a sector that the library did not recognise");
    // the only sector cannot be recognised any more
    past(1); for (size_t i = 0; i < 3; i++) if (sector_used(i)) cfg[i * 4096 + 9] &= 0xFE;
    refused("an unreadable sector");
    past(1); memset(cfg, 0, 4); refused("a sector whose state is lost");
    past(1); memset(cfg, 0, 32); refused("a sector whose header is lost");
    past(1); memset(cfg, 0, 4096); refused("nothing but zeros");
    past(1); for (int i = 0; i < 4096; i++) cfg[i] = (uint8_t)rand(); refused("rubbish");
    // the flash delivers nothing but ones: that looks like a new frame
    frame(); bad = 0; lasting = 1; rubbish = true; way = 3; scope = 1; run(true); assert(!confirmed && !settings_loaded());
    puts("  a new frame and one without saved settings start with the usual ones; lost or unreadable settings are never taken for \"never saved\"");
}

// A version on trial cannot change anything, whatever it calls: the storage refuses, not only the command layer. The reviewer's case: a reset.
static void gate(void)
{
    uint8_t c = 7;
    EACH_PAST(h) for (int unknown = 0; unknown < 2; unknown++) {
        past(h); lookup_fails = unknown; settings_init(); guard_boot();
        if (memcmp(start_with, cfg, sizeof cfg)) { puts("  CHANGED by the start"); assert(!"a version that is not confirmed changes no byte of the settings"); }
        g_settings.interval_s = 0;
        bool a = settings_save(), b = settings_reset(), d = cfg_set("crashes", &c, 1);
        settings_mark_store_used(); s_count = 3; guard_clear(); settings_retry();
        if (a || b || d || memcmp(start_with, cfg, sizeof cfg)) { printf("  CHANGED: saved %d, reset %d, set %d\n", a, b, d); assert(!"a version that is not confirmed changes no byte of the settings"); }
        settings_allow(true); assert(settings_reset() && settings_ok() && same(&g_settings, &USUAL));
    }
    puts("  before the version is confirmed neither saving nor resetting nor counting changes a byte");
}

// Safe mode may have to do without the settings, because the crashes come from there: then nothing has been read. Nothing may be written, or called certain.
static void without(void)
{
    uint8_t v[128]; size_t n;
    frame(); state = ESP_OTA_IMG_VALID; guard_boot(); settings_retry();
    assert(!settings_loaded() && !settings_ok() && settings_store_used() && cfg_get("app", v, sizeof v, &n) == CFG_FAIL && !settings_prove());
    settings_allow(true); settings_mark_store_used(); assert(!settings_save() && !cfg_set("crashes", v, 1) && !memcmp(start_with, cfg, sizeof cfg));
    assert(settings_reset() && settings_ok() && settings_store_used());                                             // the owner may still ask for it
    puts("  without having been read the settings are neither used nor written; a reset is possible");
}

// Random histories: the version before and this one write in turn, and sometimes the power fails. Then both must find the last value of each key. Where the
// power failed it may also be the one before.
static void mixed(void)
{
    static const char *const K[] = { "settings", "store", "app", "crashes", "shown" };
    typedef struct { uint8_t v[128]; size_t n; } val_t;
    int first = getenv("SEED") ? atoi(getenv("SEED")) : 0, count = getenv("SEEDS") ? atoi(getenv("SEEDS")) : 30; long steps = 0, failed = 0, stuck = 0;
    for (int seed = first; seed < first + count; seed++) {
        val_t may[5][8]; int n[5] = { 1, 1, 1, 1, 1 }; memset(may, 0, sizeof may);      // what each key can be, at first nothing
        srand((unsigned)seed); first_frame(); if (seed % 4 == 3) { old_table = true; P.size = 0x4000; }
        int ours_of = (const int[]){ 0, 5, 50, 20 }[seed / 4 % 4]; bool gap = false;      // so many of a hundred are written by this version
        for (int step = 0; step < 200; step++) {
            int k = rand() % 5; val_t v = { .n = k ? 1 + (size_t)rand() % 40 : 104 }; settings_t s = MINE;
            for (size_t i = 0; i < v.n; i++) v.v[i] = (uint8_t)rand();
            s.daily_min = (uint16_t)(rand() % 1440); s.shuffle = rand() & 1; if (!k) memcpy(v.v, &s, sizeof s);
            bool ours = rand() % 100 < ours_of || gap, ok; power_up(); steps++; memcpy(start_with, cfg, sizeof cfg);
            if (rand() % 8 == 0) cut = rand() % (ours ? 100 : 60);
            if (ours) { settings_init(); settings_allow(true); if (!k) g_settings = s; ok = k ? cfg_set(K[k], v.v, v.n) : settings_save(); }
            else ok = nvs_way(K[k], v.v, v.n);
            failed += dead; if (!ok && !dead) { stuck++; assert(!ours); }       // the library can get stuck when the power fails in the middle of a change of sectors
            if (ok) { n[k] = 0; list = true; }          // from now on there is always something: it can never look as if there were nothing
            if (ok || dead) may[k][n[k]++] = v;
            if (ours && !may[0][0].n) { may[0][n[0]].n = sizeof USUAL; memcpy(may[0][n[0]++].v, &USUAL, sizeof USUAL); }   // we always write the settings too
            power_up(); settings_init(); gap = in_the_gap();            // (then this version comes next: the other one only if the loader goes back at that very moment)
            for (int i = 0; i < 5; i++) {
                val_t got = { .n = 0 }, lib = { .n = 0 }; cfg_t r = cfg_get(K[i], got.v, sizeof got.v, &got.n); lib.n = nvs_reads(K[i], lib.v, sizeof lib.v); bool a = false, b = !ok && !dead;
                for (int m = 0; m < n[i]; m++) { a |= got.n == may[i][m].n && !memcmp(got.v, may[i][m].v, got.n); b |= lib.n == may[i][m].n && !memcmp(lib.v, may[i][m].v, lib.n); }
                if (r == CFG_FAIL || !a || (!b && !stuck && !(gap && ++gaps))) { printf("  seed %d step %d, %s written by %s%s: %s is %zu bytes (answer %d), the library finds %zu\n", seed, step, K[k], ours ? "us" : "the library", dead ? ", cut off" : "", K[i], got.n, r, lib.n); assert(!"both find the last value"); }
                if (!i) assert(settings_loaded() && (r != CFG_OK || !memcmp(&g_settings, got.v, sizeof g_settings)));
                may[i][0] = got; n[i] = 1; if (b) may[i][n[i]++] = lib;                            // nothing else can come out of it later
            }
        }
    }
    printf("  %ld savings in %d random histories, %ld of them cut off: every value is the last one that was saved (the library got stuck %ld times; %ld times between two old sectors)\n", steps, count, failed, stuck, gaps);
}

// The library of the versions before is cut off at every access of a saving, whatever had happened until then; and then version 1.2 has perhaps started once more,
// and its library has put in order what it found, before ours comes. (There it sometimes erases the old value and the new one, see stubs/simnvs.h. They are
// still there, only marked as erased.) We find all values, the new one or the one before; at once, and after they have been taken over.
static void nvs_starts(void)
{
    nvs_handle_t h; const esp_partition_t *p; uint8_t v[256]; power_up();
    if (!old_table) esp_partition_register_external(NULL, P.address, P.size, "cfg", 1, 2, &p);
    if (!nvs_flash_init_partition("cfg") && !nvs_open_from_partition("cfg", "picpak", NVS_READONLY, &h)) for (int i = 0; i < 6; i++) { size_t n = sizeof v; nvs_get_blob(h, VALUES[i], v, &n); }
    nvs_flash_deinit_partition("cfg");
}
static void library(void)
{
    static uint8_t good[sizeof cfg]; long tries = 0, fresh = 0, lost = 0; uint8_t v[256]; size_t n;
    begin = 8600;
    EACH_PAST(h) for (int key = 0; key < 5; key++) for (long k = 0, more = 1; more; k++) for (int once = 0; once < 2; once++) {
        settings_t neu = MINE; neu.interval_s = 3600; const void *value = key ? (const void *)"another value" : &neu; size_t len = key ? 13 : sizeof neu;
        if (!k && !once) { past(h); library_finds(&before); memcpy(good, start_with, sizeof good); }
        memcpy(cfg, good, sizeof cfg); list = h != NEVER_USED; power_up(); cut = k; nvs_way(VALUES[key], value, len); if (!dead) { more = 0; break; }
        if (once) { nvs_starts(); lost += h < NEVER_SAVED && !nvs_reads("settings", v, sizeof v); }
        tries++; on_trial(); settings_init();
        for (int over = 0; over < 2; over++) {
            if (over) succeeds();
            bool ok = settings_ok() && (same(&g_settings, &theirs) || (!key && same(&g_settings, &neu)));
            for (int i = 1; i < 5 && ok; i++) {
                cfg_t r = cfg_get(VALUES[i], v, sizeof v, &n); if (r != CFG_OK) n = 0;
                bool is_new = i == key && n == len && !memcmp(v, value, n); fresh += is_new && !over;
                ok = is_new || (n == before.n[i] && !memcmp(v, before.v[i], n) && (r != CFG_FAIL || !n));      // (one that was never there may have become uncertain)
                if (over && i == 2) ok = n == 17 && !strcmp((char *)v, build_id);                    // now it is the name of this version,
                if (over && i == 3) ok = r != CFG_FAIL && (!n ? !before.n[i] : n == 1 && !v[0]);       // and its count
                if (!ok) printf("  %s: answer %d, %zu bytes\n", VALUES[i], r, n);
            }
            if (!ok) { printf("  WRONG (%s, saving %s cut off at access %ld%s%s): loaded %d, interval %u\n", PAST[h], VALUES[key], k, once ? ", 1.2 started again" : "", over ? ", taken over" : "", settings_loaded(), g_settings.interval_s); assert(!"what the version before has written is read rightly"); }
        }
    }
    printf("  the library was cut off at %ld moments: all values were found and taken over (%ld times the new one of a small value; %ld times version 1.2 had lost the settings itself)\n", tries, fresh, lost);
}

// Wear: one erasing for each change, and two sectors take turns.
static void wear(void)
{
    enum { N = 1000 };
    EACH_PAST(h) {
        past(h); state = ESP_OTA_IMG_VALID; settings_init(); settings_allow(true); g_settings.daily_min = N; assert(settings_save());      // takes over what is there
        memset(erased, 0, sizeof erased);
        for (int i = 0; i < N; i++) { g_settings.daily_min = (uint16_t)i; assert(settings_save()); }
        long all = 0; for (int s = 0; s < 4; s++) { all += erased[s]; assert(erased[s] <= N / 2); }
        assert(all == N);
        for (int i = 0; i < N; i++) assert(settings_save());
        for (int s = 0; s < 4; s++) all -= erased[s];
        assert(!all);
    }
    printf("  %d changes erase %d sectors, none of them more than %d times; saving what is already there erases nothing\n", N, N, N / 2);
}
// One cell stays 0 for good, in the sector that was in force until the last change or in one that was blank. After a restart it is tried to erase that sector, and then
// it is left alone until the next one, however often the frame wakes up from deep sleep meanwhile.
static void worn(void)
{
#ifndef FIX2
    enum { STARTS = 50 }; long most[2] = { 0 };
    for (int n = 0; n < 240; n++) {
        const int restarts = n & 1, was_blank = n >> 1 & 1;
        frame(); state = ESP_OTA_IMG_VALID; settings_init(); settings_allow(true);
        for (broken = 0; was_blank ? !blank(cfg + broken * 4096, 4096) : !in_use(cfg + broken * 4096);) broken++;
        breakdown = STAYS_0; spot = (size_t)broken * 32768 + (size_t)rand() % (n % 3 ? 2048 : 32768);
        if (was_blank) cfg[spot / 8] &= (uint8_t)~(1 << spot % 8);
        g_settings.daily_min = 1; assert(settings_save()); memset(erased, 0, sizeof erased); long all = 0;
        for (int i = 0; i < STARTS; i++) {
            const bool renewed = s_renewed, tidied = s_tidied;
            power_up(); if (i && !restarts) { s_renewed = renewed; s_tidied = tidied; }        // the RTC memory
            settings_init(); settings_allow(true); assert(settings_ok() && g_settings.daily_min == 1);
        }
        for (int s = 0; s < 4; s++) all += erased[s];
        if (all > most[restarts]) most[restarts] = all;
        if (all > 6 * (restarts ? STARTS : 1)) { printf("  WORN OUT (bit %zu of sector %d, %s): %ld erasures in %d %s\n", spot % 32768, broken, was_blank ? "it was blank" : "it was in force", all, STARTS, restarts ? "restarts" : "wake-ups"); assert(!"nothing is erased at every start"); }
        broken = -1;
    }
    printf("  a cell that stays 0 for good costs %ld erasures at the first of %d wake-ups, and at most %ld in %d restarts\n", most[0], STARTS, most[1], STARTS);
    // Nothing can be saved any more, both other sectors have such a cell. The frame has its own name to note, and every five seconds that there are photos now
    for (int restarts = 0; restarts < 2; restarts++) {
        first_frame(); settings_init(); settings_allow(true); g_settings = MINE; assert(settings_save());
        for (broken = 0; !in_use(cfg + broken * 4096);) broken++;
        others = true; spot = (size_t)rand() % 32768; for (int s = 0; s < 3; s++) if (s != broken) cfg[s * 4096 + spot / 8] &= (uint8_t)~(1 << spot % 8);
        memset(erased, 0, sizeof erased); long all = 0;
        for (int i = 0; i < STARTS; i++) {
            const bool renewed = s_renewed, tidied = s_tidied; const unsigned failed = s_failed;
            power_up(); if (i && !restarts) { s_renewed = renewed; s_tidied = tidied; s_failed = failed; }
            settings_init(); guard_boot(); for (int k = 0; k < 12; k++) settings_mark_store_used();
            assert(settings_ok() && mine() && !settings_store_used());
        }
        for (int s = 0; s < 4; s++) all += erased[s];
        if (all > 30 * (restarts ? STARTS : 1)) { printf("  WORN OUT (nothing can be saved): %ld erasures in %d %s\n", all, STARTS, restarts ? "restarts" : "wake-ups"); assert(!"the frame does not try for ever"); }
        printf("  ... and if nothing can be saved: %ld in %d %s, while the frame has something to note every five seconds\n", all, STARTS, restarts ? "restarts" : "wake-ups");
        // The owner may try as often as he likes, and as soon as it works all the rest is noted as well
        g_settings.daily_min = 1; for (int i = 0; i < 5; i++) assert(!settings_save() && settings_ok());
        broken = -1; others = false; assert(settings_save()); settings_mark_store_used(); assert(settings_store_used());
    }
    // A sector takes nothing any more, neither writing nor erasing, and says so to nobody: the one in force when new settings are saved, or an older one. So the old settings in it can never be
    // put away. The saving is cut off at every access in turn, and what was being written then reads differently each time: until it is written once more, or until it is erased. What the
    // first start finds is settled for good, whatever comes after it; it costs little, and the owner can go on saving.
    enum { ONCE_MORE = 40 }; long moments = 0, worst = 0; memset(most, 0, sizeof most);
    for (int n = 0; n < 8; n++) for (long k = 0, more = 1, again = 0; more; k += !again) {
        const int restarts = n & 1, older = n >> 2; char t[200]; settings_t was, now = MINE; long all = 0;
        frame(); state = ESP_OTA_IMG_VALID; settings_init(); settings_allow(true);
        breakdown = TAKES_NOTHING; for (broken = 0; !in_use(cfg + broken * 4096);) broken++;
        if (older) { g_settings.daily_min = 9; assert(settings_save()); power_up(); settings_init(); settings_allow(true); }
        was = g_settings; at_once = unsteady = true; hanging = n >> 1 & 1;
        g_settings.daily_min = 1; calls = 0; cut = k; settings_save(); more = dead; moments += more;
        bool decides = false; for (size_t p = 0; p < P.size; p += 4096) decides |= more && weak[p] & 1 && (int)(p / 4096) != broken;
        again = decides ? (again + 1) % ONCE_MORE : 0;                                      // the moment that matters: the last bit
        snprintf(t, sizeof t, "%s takes nothing any more; %s%s", older ? "an old sector" : "the sector in force", more ? "saving cut off, unsteady" : "saving complete", more && hanging ? " until erased" : "");
        for (int i = 0; i < (!more ? STARTS : decides ? 12 : 3); i++) {
            const bool renewed = s_renewed, tidied = s_tidied; if (i < 2) memset(erased, 0, sizeof erased);
            power_up(); if (i && !restarts) { s_renewed = renewed; s_tidied = tidied; }     // the RTC memory
            settings_init(); settings_allow(true);
            if (!i) { now = g_settings; assert(settings_ok() && (now.daily_min == 1 || (more && same(&now, &was)))); for (int s = 0; s < 3; s++) all += erased[s]; if (all > worst) worst = all; all = 0; }
            if (!settings_ok() || !same(&g_settings, &now)) {
                printf("  UNSTEADY (%s, at access %ld): daily_min %u was settled at the first start, %u is in force at start %d\n", t, k, now.daily_min, g_settings.daily_min, i + 1); assert(!"settled for good");
            }
        }
        for (int s = 0; s < 3; s++) all += erased[s];
        if (!more && all > most[restarts]) most[restarts] = all;
        g_settings.daily_min = 2; assert(settings_save()); power_up(); settings_init(); assert(settings_ok() && g_settings.daily_min == 2);
        broken = -1;
    }
    if (worst > 6 || most[0] || most[1] > 3 * STARTS) { printf("  WORN OUT (a sector that takes nothing any more): %ld erasures at the first start, %ld in %d wake-ups, %ld in %d restarts\n", worst, most[0], STARTS - 1, most[1], STARTS - 1); assert(!"it is not tried for ever"); }
    printf("  a sector with old settings that takes nothing any more, new ones cut off at %ld moments: settled at the first start, with at most %ld erasures; then %ld in %d wake-ups, %ld in %d restarts\n", moments, worst, most[0], STARTS - 1, most[1], STARTS - 1);
#endif
}

// One sector fails for good, while everything else works. On trial, and in a version in use that is started eight times and has something to save each time.
// Whatever it is: the settings in force are the owner's, or the frame says that it cannot read them.
static struct { long trials, kept, starts, unread, done, unsure; } E;
static void endures(const char *what, const uint8_t *good, bool listed, int s)      // in the way that `breakdown` and `spot` say
{
    char t[120]; snprintf(t, sizeof t, "%s; sector %d", what, s);
    broken = -1; memcpy(cfg, good, sizeof cfg); list = listed; on_trial(); broken = s; run(true); E.trials++; E.kept += confirmed;
    if (confirmed && (!settings_loaded() || !same(&g_settings, &theirs))) { printf("  WRONG (%s): confirmed with interval %u instead of %u\n", t, g_settings.interval_s, theirs.interval_s); assert(!"a confirmed version uses the owner's settings"); }
    broken = -1; memcpy(cfg, good, sizeof cfg); list = listed; on_trial(); state = ESP_OTA_IMG_VALID; broken = s;
    settings_t now = theirs, maybe = theirs;                       // what is saved; or this, if a saving ended without a clear answer
    for (int i = 0; i < 8; i++) {
        power_up(); settings_init(); settings_allow(true); E.starts++;
        if (!settings_loaded()) { E.unread++; assert(!settings_ok()); continue; }
        if (same(&g_settings, &maybe)) now = maybe;
        if (!same(&g_settings, &now)) { printf("  WRONG (%s), start %d: interval %u, daily_min %u instead of %u, %u\n", t, i, g_settings.interval_s, g_settings.daily_min, now.interval_s, now.daily_min); assert(!"the owner's settings, or none"); }
        maybe = now; maybe.daily_min = (uint16_t)(100 + i); g_settings = maybe;
        if (settings_save()) { E.done++; now = maybe; } else if (settings_loaded()) maybe = now; else E.unsure++;
    }
    broken = -1;
}
static void stuck(void)
{
    static const char *const HOW[] = { "cannot be read", "reads as zeros", "looks erased", "reads as rubbish, new each time", "cannot be written", "takes nothing and does not say so", "cannot be erased",
                                       "is not erased and does not say so", "takes nothing and cannot be erased", "has a bit that stays 0", "has a bit that stays 1" };
    static uint8_t good[sizeof cfg]; uint8_t c = 0; begin = 8600;
    for (int how = 0; how < BREAKDOWNS; how++) {
        memset(&E, 0, sizeof E);
        EACH_PAST(h) for (int older = 0; older < (h == 1 ? 2 : 1); older++) {
            char t[80]; snprintf(t, sizeof t, "%s%s %s", PAST[h], older ? ", other values since, which are in the next sector" : "", HOW[how]);
            past(h); for (int i = 0; older && !sector_used(1); i++) { c = (uint8_t)i; assert(i < 200 && nvs_way("crashes", &c, 1)); }
            memcpy(good, cfg, sizeof good);
            for (int s = 0; s < (int)(P.size / 4096); s++) for (int n = 0; n < (how >= STAYS_0 || how == READS_RUBBISH ? 60 : 4); n++) {
                breakdown = how; spot = (size_t)s * 32768 + (n % 3 ? (size_t)rand() % 2048 : (size_t)rand() % 32768);
                endures(t, good, h != NEVER_USED, s);
            }
        }
        printf("  a sector that %-34s %5ld trials, %5ld confirmed; %6ld starts in use, %5ld times unreadable, and said so; %5ld savings, %ld not sure\n", HOW[how], E.trials, E.kept, E.starts, E.unread, E.done, E.unsure);
    }
    // Nothing in the settings, but a list of ours in the photo memory. That is no fault if the original program is in the other half: the installation is repeated, and
    // the installer has erased them. Otherwise it is one, on trial and in use, until the owner resets them; whatever had looked erased never counts again after that.
    static uint8_t old[4096]; past(1); memcpy(old, cfg, sizeof old); on_trial(); stock_before = true; assert(guard_first()); lookup_fails = true; assert(!guard_first()); lookup_fails = false;
    state = ESP_OTA_IMG_VALID; assert(!guard_first()); state = ESP_OTA_IMG_PENDING_VERIFY; stock_before = false; power_up(); assert(!guard_first());
    memset(cfg, 0xFF, sizeof cfg); list = false; on_trial(); run(true); assert(confirmed && settings_ok() && same(&g_settings, &USUAL));
    memset(cfg, 0xFF, sizeof cfg); refused("nothing at all, although there is a list of photos");
    for (int s = 0; s < 3; s++) if (blank(cfg + 4096 * s, 4096)) { memcpy(cfg + 4096 * s, old, sizeof old); break; }
    power_up(); settings_init(); assert(settings_ok() && same(&g_settings, &USUAL)); settings_allow(true); power_up(); settings_init(); assert(settings_ok() && same(&g_settings, &USUAL));
    puts("  one sector fails for good: the owner's settings are in force, or the frame says that it cannot read them");
}

static void identity(void)
{
    // three crashes; then the stored name of the program cannot be read: that is no new program, the count goes on
    frame(); run(true); why = ESP_RST_PANIC;
    for (int i = 0; i < 3; i++) { power_up(); settings_init(); assert(!guard_boot() && guard_count() == i + 1); }
    power_up(); settings_init(); no_reading = true; assert(guard_boot() && guard_count() == 4);
    // the count also outlives a power failure, but not another program
    frame(); run(true); why = ESP_RST_PANIC; for (int i = 0; i < 3; i++) { power_up(); settings_init(); guard_boot(); }
    memset(&R, 0, sizeof R); why = ESP_RST_POWERON; power_up(); settings_init(); assert(!guard_boot() && guard_count() == 3);
    memset(&R, 0, sizeof R); strcpy(build_id, "00000000000000c3"); power_up(); settings_init(); assert(!guard_boot() && guard_count() == 0);
    puts("  an unreadable program identity does not reset the crash count");
}

#endif
int main(int c, char **v)
{
    const char *p = c > 1 ? v[1] : "";
    bool ran = !*p || !strcmp(p, "review");
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (ran) review();
#ifndef FIX1
    static const struct { const char *name; void (*test)(void); } T[] = { { "silent", silent }, { "reads", one_fault }, { "bits", bits }, { "mends", mends }, { "cuts", cuts }, { "saves", saves }, { "trial", trial },
        { "lookup", lookup }, { "schemas", schemas }, { "values", values }, { "absent", absent }, { "gate", gate }, { "without", without }, { "library", library }, { "mixed", mixed }, { "wear", wear }, { "worn", worn }, { "stuck", stuck }, { "identity", identity } };
    for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (!*p || !strcmp(p, T[i].name)) { ran = true; begin = 300; watching = false; gaps = 0; T[i].test(); }
#endif
    if (!ran) { fprintf(stderr, "no such part: %s\n", p); return 2; }
    puts("health ok");
}
