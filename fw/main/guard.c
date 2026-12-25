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
enum { AT_SETTINGS = 1, AT_DRAWING = 2, AT_REST = 4 };      // what the program is doing
// A count belongs to the program that counted: a new version begins at 0, and the crash of a version on trial is not held against the one that comes back.
// Every version since 1.3 has this block, with this layout and this magic number. So it also says which of them has run last, if it lies at the same place in all of them. That depends on what else is in this
// memory: if another version has kept it elsewhere, there is here what this one has left itself, maybe long ago. Whoever reads something out of this memory has to get along with that as well
static RTC_NOINIT_ATTR struct { uint32_t magic, app, count, at, check; } R;
static uint8_t s_count;
static version_t s_version;
static int s_ram;                              // this program's count in R before this start, -1 = nothing is known there
static guard_reason_t s_why;
static trial_t s_trial;
static bool s_early, s_leave, s_stored, s_noted;        // guard_early has counted this start; see guard_settings; the storage has the count too, and gets every change; it has taken the last one
static bool s_try, s_rested;                   // see guard_try; the last start has crashed on its way to rest

uint32_t guard_app(void)
{
    static uint32_t id;
    if (!id) { char sha[17] = ""; esp_app_get_elf_sha256(sha, sizeof sha); id = kept_sum(sha, sizeof sha); }
    return id;
}
uint32_t guard_ran_last(void) { return KEPT_OK(R, MAGIC) ? R.app : guard_app(); }
static void keep(uint32_t at) { R.app = guard_app(); R.count = s_count; R.at = at; KEPT_SEAL(R, MAGIC); }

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
    // The proof that a start has come to its proper end is the end of that sleep, and it stays until it has been taken down here: whatever has become of the starts in between
    const bool valid = KEPT_OK(R, MAGIC), mine = valid && R.app == guard_app(), proven = guard_proven(sleep_proven(), false, 0, false), press = sleep_wake_reason() == WAKE_BUTTON;
    s_why = reason(mine && R.at & AT_DRAWING);
    if (valid && !mine && s_why != BOOT_POWER_ON) s_why = BOOT_NORMAL;
    s_ram = proven ? 0 : mine ? (int)R.count : -1;
    s_count = guard_decide(s_ram > 0 ? (uint8_t)s_ram : 0, press ? BOOT_NORMAL : s_why).count;       // a press lowers it as well, but not before main.c knows that it may do something (guard_try)
    s_leave = s_count >= GUARD_LIMIT && mine && R.at & AT_SETTINGS;
    s_rested = !mine || (s_why == BOOT_CRASH && R.at & AT_REST);
    s_early = true;
    s_stored = false;
    keep(0);
    sleep_proof_taken();
    // A new version has one try: after a crash the loader starts the one before. It does not if the record of the trial is torn, see below. Then it is done here
    if (mine && (s_why == BOOT_CRASH || s_why == BOOT_DRAWING) && guard_version() == VERSION_TRIAL) esp_ota_mark_app_invalid_rollback_and_reboot();      // returns if there is none
}

void guard_try(bool button)
{
    if (button) s_count = guard_decide(s_count, BOOT_POWER_ON).count; else s_try = true;
    s_leave = false;
    keep(R.at);
}
void guard_rest(void) { keep(AT_REST); }
bool guard_rest_fails(void) { return (s_count > GUARD_DEAD && s_rested) || !guard_remembers(); }

bool guard_settings(void)
{
    if (!s_leave) keep(AT_SETTINGS);
    return !s_leave;
}

// Written only when something has changed, so normal wake-ups cost no flash wear
static void store_count(void) { char sha[17] = ""; esp_app_get_elf_sha256(sha, sizeof sha); s_noted = settings_note_crashes(sha, s_count); }
void guard_adopt(void)
{
    settings_allow(true);
    if (s_stored || !settings_loaded()) return;         // not known yet: the crashes counted so far stay, and what the storage says comes later
    char sha[17] = "";
    esp_app_get_elf_sha256(sha, sizeof sha);
    if (s_ram < 0) { s_count = guard_decide(settings_crashes(sha), s_why).count; keep(R.at); }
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
    bool safe = s_count >= GUARD_LIMIT && !s_try;
    if (s_count) ESP_LOGW("guard", "%u crash(es) in a row%s", s_count, safe ? ": SAFE MODE" : s_try ? ": one more try" : "");
    return safe;
}

static void set_count(uint8_t n)
{
    s_ram = n;                                 // also for a guard_adopt still to come
    s_why = BOOT_NORMAL;
    if (s_count == n) return;
    s_count = n;
    keep(R.at);
    if (s_stored) store_count();
}
void guard_clear(void) { set_count(0); }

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
bool guard_remembers(void) { return s_ram >= 0 || s_noted; }
