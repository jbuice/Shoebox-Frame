// SPDX-License-Identifier: MIT
#include "guard.h"
#include "bench.h"
#include "settings.h"
#include "sleep.h"
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"

#define MAGIC 0x47554152u
static RTC_NOINIT_ATTR struct { uint32_t magic, count, check; } R;    // survives crashes, not a power failure
static uint8_t s_count;
static version_t s_version;

static void keep(uint8_t n) { R.magic = MAGIC; R.count = n; R.check = ~(MAGIC + n); }
static uint8_t kept(void) { return R.magic == MAGIC && R.count < 256 && R.check == ~(MAGIC + R.count) ? (uint8_t)R.count : 0; }

bool guard_boot(void)
{
    guard_reason_t why = BOOT_NORMAL;
    switch (esp_reset_reason()) {
    case ESP_RST_PANIC: case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: case ESP_RST_BROWNOUT:
    case ESP_RST_CPU_LOCKUP:
        why = BOOT_CRASH; break;
    case ESP_RST_POWERON: why = BOOT_POWER_ON; break;
    case ESP_RST_DEEPSLEEP: if (sleep_wake_reason() == WAKE_BUTTON) why = BOOT_POWER_ON; break;   // the owner tries again
    default: break;
    }
    char sha[17] = "", old[17] = "";
    esp_app_get_elf_sha256(sha, sizeof sha);
    cfg_t known = cfg_get("app", old, sizeof old, NULL);
    // Only "never written" and "another one" mean a new version. If it cannot be read, the crashes counted so far stay.
    bool fresh = known == CFG_ABSENT || (known == CFG_OK && memcmp(sha, old, sizeof sha));
    uint8_t before = 0;
    cfg_t counted = cfg_get("crashes", &before, 1, NULL);
    uint8_t ram = kept();
    if (fresh && !cfg_set("app", sha, sizeof sha)) fresh = false;      // or every start would count as the first one
    guard_result_t r = guard_decide(ram > before ? ram : before, why, fresh);
    s_count = r.count;
    keep(s_count);
    // Written only when something changed, so normal wake-ups cost no flash wear.
    if (s_count != before || counted == CFG_FAIL) cfg_set("crashes", &s_count, 1);
    if (s_count) ESP_LOGW("guard", "%u crash(es) in a row%s", s_count, r.safe ? ": SAFE MODE" : "");
    return r.safe;
}

void guard_clear(void)
{
    if (!s_count) return;
    s_count = 0;
    keep(0);
    cfg_set("crashes", &s_count, 1);
}

version_t guard_version(void)
{
    if (s_version == VERSION_CONFIRMED) return s_version;
    esp_ota_img_states_t st;
    const esp_partition_t *me = esp_ota_get_running_partition();
    esp_err_t e = ESP_FAIL;
    for (int i = 0; i < 3 && e; i++) e = !me || bench_ota_fails() ? ESP_FAIL : esp_ota_get_state_partition(me, &st);
    if (e) return s_version = VERSION_UNKNOWN;
    return s_version = st == ESP_OTA_IMG_VALID ? VERSION_CONFIRMED : st == ESP_OTA_IMG_PENDING_VERIFY || st == ESP_OTA_IMG_NEW ? VERSION_TRIAL : VERSION_UNKNOWN;
}

bool guard_confirm_update(health_t h, uint32_t up_ms, bool going_to_sleep)
{
    bool last = up_ms > TRIAL_MAX_MS || going_to_sleep;
    switch (guard_version()) {
    case VERSION_CONFIRMED: return true;
    case VERSION_UNKNOWN:
        if (last) { ESP_LOGE("guard", "cannot find out whether this version is on trial: restarting"); abort(); }
        return false;
    case VERSION_TRIAL: break;
    }
    update_t what = update_decide(h, up_ms, going_to_sleep);
    // Before it stays, the storage must take something new and give it back.
    uint32_t proof = esp_random();
    if (what == UPDATE_KEEP && !cfg_set("proof", &proof, sizeof proof)) {
        h.settings = false;
        what = update_decide(h, up_ms, going_to_sleep);
    }
    if (what == UPDATE_WAIT) return false;
    if (what == UPDATE_KEEP) {
        if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK && guard_version() == VERSION_CONFIRMED) {
            ESP_LOGI("guard", "update confirmed");
            return true;
        }
        ESP_LOGE("guard", "confirming the update failed");
        if (!last) return false;                               // once more in the next round
    }
    ESP_LOGE("guard", "store %d settings %d tasks %d usb %d: going back to the previous version", h.store, h.settings, h.tasks, h.usb);
    esp_ota_mark_app_invalid_rollback_and_reboot();            // returns only if there is no previous version, or on an error:
    abort();                                                   // then the loader decides, and the crash count leads to safe mode
}

void guard_healthy(void) { guard_clear(); }
uint8_t guard_count(void) { return s_count; }
