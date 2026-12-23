// SPDX-License-Identifier: MIT
#include "guard.h"
#include "bench.h"
#include "kept_core.h"
#include "settings.h"
#include "sleep.h"
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"

#define MAGIC 0x47554133u
enum { AT_SETTINGS = 1, AT_DRAWING = 2 };      // what the program is doing
// A count belongs to the program that counted: a new version begins at 0, and the crash of a version on trial is not held against the one that comes back.
static RTC_NOINIT_ATTR struct { uint32_t magic, app, count, at, check; } R;
static uint8_t s_count;
static version_t s_version;
static int s_ram;                              // this program's count in R before this start, -1 = nothing is known there
static guard_reason_t s_why;
static trial_t s_trial;
static bool s_early, s_leave, s_stored;        // guard_early has counted this start; see guard_settings; the storage has the count too, and gets every change

static uint32_t app_id(void) { char sha[17] = ""; esp_app_get_elf_sha256(sha, sizeof sha); return kept_sum(sha, sizeof sha); }
static void keep(uint32_t at) { R.app = app_id(); R.count = s_count; R.at = at; KEPT_SEAL(R, MAGIC); }

static guard_reason_t reason(bool drawing)
{
    switch ((int)esp_reset_reason()) {
    case 0:                                    // ESP_RST_UNKNOWN: a glitch of the clock or the supply
    case ESP_RST_PANIC: case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: case ESP_RST_CPU_LOCKUP: return drawing ? BOOT_DRAWING : BOOT_CRASH;
    case ESP_RST_BROWNOUT: return BOOT_CRASH;
    case ESP_RST_POWERON: return BOOT_POWER_ON;
    case ESP_RST_DEEPSLEEP: return sleep_wake_reason() == WAKE_BUTTON ? BOOT_POWER_ON : BOOT_NORMAL;      // the owner tries again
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

void guard_adopt(void)
{
    if (s_stored) return;
    char sha[17] = "", old[17] = "";
    uint8_t before = 0;
    esp_app_get_elf_sha256(sha, sizeof sha);
    cfg_t known = cfg_get("app", old, sizeof old, NULL), counted = cfg_get("crashes", &before, 1, NULL);
    // Only "never written" and "another one" mean a new version. If it cannot be read, the crashes counted so far stay.
    bool other = known == CFG_ABSENT || (known == CFG_OK && memcmp(sha, old, sizeof sha));
    if (s_ram < 0) { s_count = guard_decide(other ? 0 : before, s_why).count; keep(R.at); }
    settings_allow(true);
    // Written only when something changed, so normal wake-ups cost no flash wear. The count goes first: nobody may find the old one under the new name.
    bool ok = (s_count == before && counted != CFG_FAIL) || cfg_set("crashes", &s_count, 1);
    if (ok && other) cfg_set("app", sha, sizeof sha);
    s_stored = true;
}

bool guard_boot(void)
{
    if (!s_early) guard_early();
    s_early = false;
    keep(0);
    if (guard_version() == VERSION_CONFIRMED) guard_adopt();
    bool safe = s_count >= GUARD_LIMIT;
    if (s_count) ESP_LOGW("guard", "%u crash(es) in a row%s", s_count, safe ? ": SAFE MODE" : "");
    return safe;
}

static void set_count(uint8_t n)
{
    s_ram = n;                                 // also for a guard_adopt still to come
    s_why = BOOT_NORMAL;
    if (s_count == n) return;
    s_count = n;
    keep(R.at);
    if (s_stored) cfg_set("crashes", &s_count, 1);
}
void guard_clear(void) { set_count(0); }
void guard_retry(void) { set_count(guard_decide(s_count, BOOT_POWER_ON).count); }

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

bool guard_first(void)
{
    const esp_partition_t *other = guard_version() == VERSION_TRIAL ? esp_ota_get_next_update_partition(NULL) : NULL;
    esp_app_desc_t d;
    return other && esp_ota_get_partition_description(other, &d) == ESP_OK && strncmp(d.project_name, esp_app_get_description()->project_name, sizeof d.project_name);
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
    version_t v = guard_version();
    if (v == VERSION_CONFIRMED) { settings_allow(true); return true; }
    update_t what = v == VERSION_TRIAL ? update_decide(&s_trial, h, up_ms) : up_ms > TRIAL_MAX_MS ? UPDATE_GO_BACK : UPDATE_WAIT;
    if (what == UPDATE_KEEP) {
        // Before it stays, the storage must take something new and give it back.
        if (settings_prove() && esp_ota_mark_app_valid_cancel_rollback() == ESP_OK && guard_version() == VERSION_CONFIRMED) {
            ESP_LOGI("guard", "update confirmed");
            settings_allow(true);
            return true;
        }
        ESP_LOGE("guard", "the settings storage or the loader's record did not keep what was written");
        s_trial = (trial_t){ 0 };                              // once more after another half second, until the time is up
        if (up_ms > TRIAL_MAX_MS) what = UPDATE_GO_BACK;
    }
    if (what == UPDATE_GO_BACK) guard_give_up(h);
    return false;
}

void guard_healthy(void) { guard_clear(); }
uint8_t guard_count(void) { return s_count; }
