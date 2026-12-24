// SPDX-License-Identifier: MIT
#include "guard.h"
#include "bench.h"
#include "kept_core.h"
#include "note.h"
#include "settings.h"
#include "sleep.h"
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"

#define MAGIC 0x47554133u
enum { AT_SETTINGS = 1, AT_DRAWING = 2 };      // what the program is doing
// A count belongs to the program that counted: a new version begins at 0, and the crash of a version on trial is not held against the one that comes back.
static RTC_NOINIT_ATTR struct { uint32_t magic, app, count, at, check; } R;
static uint8_t s_count;
static version_t s_version;
static int s_ram;                              // this program's count in R before this start, -1 = nothing is known there
static guard_reason_t s_why;
static trial_t s_trial;
static bool s_early, s_leave, s_stored, s_noted;        // guard_early has counted this start; see guard_settings; the storage has the count too, and gets every change; it has taken the last one
// A power failure is no crash, so nothing counts it. But what if the supply is gone each time that the panel is let out of its reset? So the storage has a flag beside the count: a start that has
// found nothing in the memory that outlives sleep, and has not come to its end yet. If the next one finds the flag, and again nothing in that memory, it leaves the panel alone
#define LOST 0x80
static bool s_lost, s_again;                   // this is such a start; the one before was, too

static uint32_t app_id(void) { char sha[17] = ""; esp_app_get_elf_sha256(sha, sizeof sha); return kept_sum(sha, sizeof sha); }
static void keep(uint32_t at) { R.app = app_id(); R.count = s_count; R.at = at; KEPT_SEAL(R, MAGIC); }

static guard_reason_t reason(bool drawing)
{
    // Woken up: from deep sleep, or by the watchdog that was the alarm clock (sleep.c, last resort). If it was the button, the owner tries again
    if (sleep_wake_reason() != WAKE_RESET) return sleep_wake_reason() == WAKE_BUTTON ? BOOT_POWER_ON : BOOT_NORMAL;
    switch ((int)esp_reset_reason()) {
    case 0:                                    // ESP_RST_UNKNOWN: a glitch of the clock or the supply
    case ESP_RST_PANIC: case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: case ESP_RST_CPU_LOCKUP: return drawing ? BOOT_DRAWING : BOOT_CRASH;
    case ESP_RST_BROWNOUT: return BOOT_CRASH;
    case ESP_RST_POWERON: return BOOT_POWER_ON;
    default: return BOOT_NORMAL;               // somebody has asked for it
    }
}

void guard_early(void)
{
    bool valid = KEPT_OK(R, MAGIC), mine = valid && R.app == app_id();
    s_why = reason(mine && R.at & AT_DRAWING);
    if (valid && !mine && s_why != BOOT_POWER_ON) s_why = BOOT_NORMAL;
    s_ram = mine ? (int)R.count : -1;
    s_count = guard_decide(mine ? (uint8_t)R.count : 0, s_why).count;
    s_leave = s_count >= GUARD_LIMIT && mine && R.at & AT_SETTINGS;
    s_early = true;
    s_stored = false;
    keep(0);
    // A new version has one try: after a crash the loader starts the one before. It does not if the record of the trial is torn, see below. Then it is done here
    if (mine && (s_why == BOOT_CRASH || s_why == BOOT_DRAWING) && guard_version() == VERSION_TRIAL) esp_ota_mark_app_invalid_rollback_and_reboot();      // returns if there is none
}

bool guard_settings(void)
{
    if (!s_leave) keep(AT_SETTINGS);
    return !s_leave;
}

// Written only when something has changed, so normal wake-ups cost no flash wear
static void store_count(void)
{
    char sha[17] = "";
    esp_app_get_elf_sha256(sha, sizeof sha);
    s_noted = settings_note_crashes(sha, (uint8_t)((s_count < LOST ? s_count : LOST - 1) | (s_lost ? LOST : 0)));
}
void guard_adopt(void)
{
    settings_allow(true);
    if (s_stored || !settings_loaded()) return;         // not known yet: the crashes counted so far stay, and what the storage says comes later
    char sha[17] = "";
    esp_app_get_elf_sha256(sha, sizeof sha);
    const uint8_t noted = settings_crashes(sha);
    s_lost = noted & LOST;                     // a crash since then is no end
    if (s_ram < 0) {
        s_count = guard_decide(noted & (LOST - 1), s_why).count;
        keep(R.at);
        const esp_reset_reason_t r = esp_reset_reason();         // else it is a new version, and what is in that memory belongs to the one before
        if (r == ESP_RST_POWERON || r == ESP_RST_BROWNOUT || r == ESP_RST_UNKNOWN) { s_again = s_lost; s_lost = true; }
    }
    s_stored = true;
    store_count();
}

bool guard_boot(void)
{
    if (!s_early) guard_early();
    s_early = false;
    // In here the settings are read for the first time. So up to the end of it a crash is their doing: see guard_settings
    if (guard_version() == VERSION_CONFIRMED) guard_adopt(); else settings_allow(false);
    keep(0);
    bool safe = s_count >= GUARD_LIMIT;
    if (s_count) ESP_LOGW("guard", "%u crash(es) in a row%s", s_count, safe ? ": SAFE MODE" : "");
    return safe;
}

static void set_count(uint8_t n)
{
    const bool same = s_count == n && !s_lost;
    s_ram = n;                                 // also for a guard_adopt still to come
    s_why = BOOT_NORMAL;
    s_lost = s_again = false;
    if (same) return;
    s_count = n;
    keep(R.at);
    if (s_stored) store_count();
}
void guard_clear(void) { set_count(0); }
void guard_rested(void) { if (s_lost) set_count(s_count); }

void guard_drawing(bool on) { keep(on ? AT_DRAWING : 0); }

// The loader notes "on trial" in the record of a new version when it starts it for the first time, and this version notes "valid" when it has proved itself. If the
// power fails in the middle of either, the record may have a state that nobody ever writes, and a checksum that is right, because it covers only the number. The loader
// would start this version for ever and never go back by itself. So it is still on trial: proving itself gives it an orderly record, and a crash ends the trial. Only if
// it is the record that counts: that is the one which would be written.
static bool torn(const esp_partition_t *me, esp_ota_img_states_t st)
{
    switch (st) {
    case ESP_OTA_IMG_NEW: case ESP_OTA_IMG_PENDING_VERIFY: case ESP_OTA_IMG_VALID: case ESP_OTA_IMG_INVALID: case ESP_OTA_IMG_ABORTED: return false;
    default: return esp_ota_get_boot_partition() == me;        // also ESP_OTA_IMG_UNDEFINED, which is what an erased state looks like
    }
}

version_t guard_version(void)
{
    if (s_version == VERSION_CONFIRMED) return s_version;
    // To go back is final, and the record has no checksum over the state. So it is believed when it says the same twice in a row; it is read from the flash each time
    esp_ota_img_states_t st = 0, again = 0;
    const esp_partition_t *me = esp_ota_get_running_partition();
    bool ok = false;
    for (int i = 0; i < 5 && me && !ok && !bench_ota_fails(); i++)
        ok = esp_ota_get_state_partition(me, &st) == ESP_OK && esp_ota_get_state_partition(me, &again) == ESP_OK && st == again;
    if (!ok) return s_version = VERSION_UNKNOWN;
    return s_version = st == ESP_OTA_IMG_VALID ? VERSION_CONFIRMED : st == ESP_OTA_IMG_PENDING_VERIFY || st == ESP_OTA_IMG_NEW || torn(me, st) ? VERSION_TRIAL : VERSION_UNKNOWN;
}

void guard_give_up(health_t h)
{
    if (guard_version() != VERSION_TRIAL) { ESP_LOGE("guard", "cannot find out whether this version is on trial, or it cannot work: restarting"); abort(); }
    ESP_LOGE("guard", "store %d settings %d tasks %d usb %d: going back to the previous version", h.store, h.settings, h.tasks, h.usb);
    esp_ota_mark_app_invalid_rollback_and_reboot();            // returns only if there is no previous version, or on an error:
    abort();                                                   // then the loader decides, and the crash count leads to safe mode
}

bool guard_confirm_update(health_t h, uint32_t up_ms)
{
    // Each look takes everything anew from the flash: the loader's record, the note
    const version_t v = guard_version();
    if (v == VERSION_CONFIRMED) { settings_allow(true); return true; }
    bool ok = false;
    switch (update_decide(&s_trial, v == VERSION_TRIAL && note_get() && h.store && h.settings && h.tasks && h.usb, up_ms)) {
    case UPDATE_WAIT: return false;
    case UPDATE_GO_BACK: guard_give_up(h);
    case UPDATE_PROVE: {                                       // the storage must take something and give it back
        const int64_t from = esp_timer_get_time();
        ok = settings_prove();
        if (ok) update_proven(&s_trial, up_ms + (uint32_t)((esp_timer_get_time() - from) / 1000));
        break;
    }
    case UPDATE_KEEP:
        ok = esp_ota_mark_app_valid_cancel_rollback() == ESP_OK && guard_version() == VERSION_CONFIRMED;
        if (!ok) break;
        ESP_LOGI("guard", "update confirmed");
        settings_allow(true);
        return true;
    }
    if (!ok) {
        ESP_LOGE("guard", "the settings storage or the loader's record did not keep what was written");
        s_trial = (trial_t){ 0 };                              // everything once more, until the time is up
    }
    return false;
}

void guard_healthy(void) { guard_clear(); }
uint8_t guard_count(void) { return s_count; }
bool guard_remembers(void) { return (s_ram >= 0 || s_noted) && !s_again; }
