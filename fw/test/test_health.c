// SPDX-License-Identifier: MIT
// Second review, R5: an update may only be confirmed when the settings have really been read and the storage really keeps what it is
// given. The real settings.c and guard.c, with one fault at every single access in turn.
// test_health [review|reads|lookup|saves|schemas|identity]; built with -DFIX1 inside the code of fix round 1 it is only "review", and has to fail
#include <assert.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
static void counted_restart(void) __attribute__((noreturn));
#define abort counted_restart
#include "../main/settings.c"
#include "../main/guard.c"
#undef abort

// ---- simulated storage ----
static struct { char key[16]; uint8_t v[128]; size_t n; bool used; } nvs[8], was[8];
static bool have_ns;
static long calls, bad = -1, lasting;             // the call that fails; lasting: this one and all later ones
static bool rubbish;                              // the failing one reports success but does not do it
static bool hit(void) { long c = calls++; return bad >= 0 && (c == bad || (lasting && c > bad)); }
static jmp_buf out;
static enum { RUNS, RESTARTED, WENT_BACK } end;
static bool no_reading;                           // the storage opens, but no value can be read
static esp_ota_img_states_t state; static bool lookup_fails, mark_fails, no_previous;
static char build[17]; static esp_reset_reason_t why;

static void counted_restart(void) { end = RESTARTED; longjmp(out, 1); }
const esp_partition_t *esp_partition_find_first(int a, int b, const char *l) { static esp_partition_t p = { "cfg" }; (void)a; (void)b; (void)l; return &p; }
esp_err_t esp_partition_register_external(void *c, size_t o, size_t s, const char *l, int t, int u, const esp_partition_t **p) { (void)c; (void)o; (void)s; (void)l; (void)t; (void)u; (void)p; return 0; }
esp_err_t nvs_flash_init_partition(const char *p) { (void)p; return hit() ? -1 : 0; }
esp_err_t nvs_flash_deinit_partition(const char *p) { (void)p; return 0; }
esp_err_t nvs_flash_erase_partition(const char *p) { (void)p; memset(nvs, 0, sizeof nvs); have_ns = false; return 0; }
esp_err_t nvs_open_from_partition(const char *p, const char *ns, int mode, nvs_handle_t *h)
{
    (void)p; (void)ns;
    if (hit()) return -1;
    if (!have_ns && mode == NVS_READONLY) return ESP_ERR_NVS_NOT_FOUND;
    have_ns = true; *h = 1;
    return 0;
}
static int at(const char *k) { for (int i = 0; i < 8; i++) if (nvs[i].used && !strcmp(nvs[i].key, k)) return i; return -1; }
esp_err_t nvs_get_blob(nvs_handle_t h, const char *k, void *o, size_t *n)
{
    (void)h;
    bool f = hit(); int i = at(k);
    if ((f && !rubbish) || no_reading) return -1;
    if (i < 0) return ESP_ERR_NVS_NOT_FOUND;
    if (nvs[i].n > *n) return 0x110c;
    memcpy(o, nvs[i].v, *n = nvs[i].n);
    if (f) ((uint8_t *)o)[0] ^= 1;
    return 0;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t n)
{
    (void)h;
    bool f = hit();
    if (f) return rubbish ? 0 : -1;
    int i = at(k);
    for (int j = 0; i < 0 && j < 8; j++) if (!nvs[j].used) i = j;
    assert(i >= 0 && n <= sizeof nvs[i].v && strlen(k) < 16);
    nvs[i].used = true; strcpy(nvs[i].key, k); memcpy(nvs[i].v, v, nvs[i].n = n);
    return 0;
}
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return hit() && !rubbish ? -1 : 0; }
void nvs_close(nvs_handle_t h) { (void)h; }
const esp_partition_t *esp_ota_get_running_partition(void) { static esp_partition_t p = { "ota_0" }; return &p; }
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *st) { (void)p; *st = state; return lookup_fails || hit() ? -1 : 0; }
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void) { if (mark_fails) return -1; if (hit()) return rubbish ? 0 : -1; state = ESP_OTA_IMG_VALID; return 0; }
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
static void power_up(void)                        // forgets everything that is only in memory
{
#ifdef FIX1
    s_ok = s_confirmed = false;
#else
    s_open = s_loaded = s_save_failed = s_used = false;
    s_version = VERSION_UNKNOWN;
#endif
    g_settings = (settings_t)DEFAULTS; s_count = 0;
    calls = 0; bad = -1; lasting = 0; rubbish = false; end = RUNS;
}
static const settings_t MINE = { .interval_s = 7200, .shuffle = 1, .battery_mark = 0, .name = "Grandma", .daily_min = 555, .local = { .offset_min = 60 } };
static void frame(void)                           // a frame in use, a new version on trial
{
    power_up();
    memset(nvs, 0, sizeof nvs); have_ns = false;
    strcpy(build, "00000000000000a1"); why = ESP_RST_SW; state = ESP_OTA_IMG_VALID; lookup_fails = mark_fails = no_previous = no_reading = false;
    settings_init(); g_settings = MINE; assert(settings_save()); settings_mark_store_used(); guard_boot();
    strcpy(build, "00000000000000b2"); state = ESP_OTA_IMG_PENDING_VERIFY;
    memset(&R, 0, sizeof R);
    power_up();
}
// main.c in short: start, then ask until something is decided
static bool confirmed;
static void run(bool store_ok)
{
    confirmed = false;
    if (setjmp(out)) return;
    settings_init();
    guard_boot();
    for (volatile uint32_t ms = 300; ms < 20000 && !confirmed; ms += 20) {
        if (!settings_loaded() && ms % 5000 == 0) settings_retry();
        confirmed = guard_confirm_update((health_t){ store_ok, settings_ok(), true, true }, ms, false);
    }
}

// The two cases of the second review: values that cannot be read, and a loader's record that cannot be read. Neither may be confirmed.
static void review(void)
{
    frame(); no_reading = true; run(true); assert(!confirmed && state != ESP_OTA_IMG_VALID);
    frame(); lookup_fails = true; run(false); assert(!confirmed && state != ESP_OTA_IMG_VALID);
}
#ifndef FIX1

static void reads(void)
{
    frame(); run(true); assert(confirmed && state == ESP_OTA_IMG_VALID && !memcmp(&g_settings, &MINE, sizeof MINE));
    long n = calls, back = 0, kept = 0;
    for (int kind = 0; kind < 3; kind++) for (long k = 0; k < n; k++) {
        frame(); memcpy(was, nvs, sizeof nvs);
        bad = k; lasting = kind == 1; rubbish = kind == 2;
        run(true);
        // Confirmed means: the loader's record says so, the owner's settings are in use, and the storage has just kept a new value.
        if (confirmed) { kept++; assert(state == ESP_OTA_IMG_VALID && settings_ok() && at("proof") >= 0); if (kind < 2) assert(!memcmp(&g_settings, &MINE, sizeof MINE)); }
        // (Marked, and only the look at the mark failed: everything had been proven before. It restarts and looks again.)
        else { back++; assert(end != RUNS && (state != ESP_OTA_IMG_VALID || (at("proof") >= 0 && end == RESTARTED))); }
        int i = at("settings");                  // and whatever failed, the owner's settings are still stored as they were
        assert(i >= 0 && nvs[i].n == sizeof MINE && !memcmp(nvs[i].v, &MINE, sizeof MINE));
    }
    printf("  a fault at each of %ld accesses during a trial, three kinds: %ld confirmed after a retry, %ld went back or restarted; settings never lost\n", n, kept, back);
    // the reviewer's case: the storage opens, but both values cannot be read
    frame(); no_reading = true; run(true); assert(!confirmed && end == WENT_BACK && state != ESP_OTA_IMG_VALID);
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

static void saves(void)
{
    // each access of one saving fails in turn: it is reported, and a repetition saves
    for (int kind = 0; kind < 2; kind++) for (long k = 0; k < 6; k++) {
        frame(); settings_init(); g_settings.daily_min = 1; calls = 0; bad = k; rubbish = kind;
        bool ok = settings_save();
        settings_t in; size_t n; bad = -1;
        bool there = cfg_get("settings", &in, sizeof in, &n) == CFG_OK && in.daily_min == 1;
        assert(!ok || there); assert(ok == settings_ok());
        assert(settings_save() && settings_ok());
    }
    // settings that are there but unreadable are not written over by defaults
    frame(); bad = 1; lasting = 1; settings_init(); bad = -1; lasting = 0;
    assert(!settings_loaded() && !settings_save()); settings_retry(); assert(settings_ok() && g_settings.daily_min == 555);
    puts("  a failed or silently lost saving is noticed; unreadable settings are never written over");
}

static void schemas(void)
{
    frame(); memset(nvs, 0, sizeof nvs); have_ns = false; run(true); assert(confirmed && g_settings.interval_s == DAILY_S);      // first installation
    for (size_t n = 1; n <= 110; n++) {
        frame(); nvs[at("settings")].n = n; run(true);
        bool known = n == 48 || n == sizeof(settings_t);
        assert(confirmed == known && (!known || g_settings.interval_s == 7200));
        if (!known) assert(end == WENT_BACK);
    }
    frame(); assert(settings_store_used() == false); settings_init(); assert(settings_store_used());
    frame(); bad = 1; lasting = 1; settings_init(); assert(settings_store_used());                                             // unreadable = yes
    puts("  no settings yet, settings of version 1.0 and of today are accepted; any other length is not");
}

static void identity(void)
{
    // three crashes; then the stored name of the program cannot be read: that is no new program, the count goes on
    frame(); run(true); why = ESP_RST_PANIC;
    for (int i = 0; i < 3; i++) { power_up(); settings_init(); assert(!guard_boot() && guard_count() == i + 1); }
    power_up(); settings_init(); lasting = 1; bad = calls; assert(guard_boot() && guard_count() == 4);
    puts("  an unreadable program identity does not reset the crash count");
}

#endif
int main(int c, char **v)
{
    const char *p = c > 1 ? v[1] : "";
    if (!*p || !strcmp(p, "review")) review();
#ifndef FIX1
    if (!*p || !strcmp(p, "reads")) reads();
    if (!*p || !strcmp(p, "lookup")) lookup();
    if (!*p || !strcmp(p, "saves")) saves();
    if (!*p || !strcmp(p, "schemas")) schemas();
    if (!*p || !strcmp(p, "identity")) identity();
#endif
    puts("health ok");
}
