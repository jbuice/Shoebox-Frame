// SPDX-License-Identifier: MIT
#include "guard.h"
#include "settings.h"
#include "sleep.h"
#include <string.h>
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"

#define MAGIC 0x47554152u
static RTC_NOINIT_ATTR struct { uint32_t magic, count, check; } R;    // survives crashes, not a power failure
static uint8_t s_count;
static bool s_confirmed;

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
    bool known = cfg_get("app", old, sizeof old), fresh = known ? memcmp(sha, old, sizeof sha) != 0 : settings_ok();
    uint8_t before = 0;
    cfg_get("crashes", &before, 1);
    uint8_t ram = kept();
    if (fresh && !cfg_set("app", sha, sizeof sha)) fresh = false;      // or every start would count as the first one
    guard_result_t r = guard_decide(ram > before ? ram : before, why, fresh);
    s_count = r.count;
    keep(s_count);
    // Written only when something changed, so normal wake-ups cost no flash wear.
    if (s_count != before) cfg_set("crashes", &s_count, 1);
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

bool guard_confirm_update(health_t h, uint32_t up_ms, bool going_to_sleep)
{
    if (s_confirmed) return true;
    const esp_partition_t *me = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(me, &st) != ESP_OK || (st != ESP_OTA_IMG_PENDING_VERIFY && st != ESP_OTA_IMG_NEW)) return s_confirmed = true;   // not on trial
    switch (update_decide(h, up_ms, going_to_sleep)) {
    case UPDATE_WAIT: return false;
    case UPDATE_GO_BACK:
        ESP_LOGE("guard", "store %d settings %d tasks %d usb %d: going back to the previous version", h.store, h.settings, h.tasks, h.usb);
        esp_ota_mark_app_invalid_rollback_and_reboot();        // returns only if there is no previous version
        return false;
    case UPDATE_KEEP: break;
    }
    if (esp_ota_mark_app_valid_cancel_rollback() != ESP_OK || esp_ota_get_state_partition(me, &st) != ESP_OK || st != ESP_OTA_IMG_VALID) {
        ESP_LOGE("guard", "confirming the update failed, trying again");
        return false;
    }
    ESP_LOGI("guard", "update confirmed");
    return s_confirmed = true;
}

void guard_healthy(void) { guard_clear(); }
uint8_t guard_count(void) { return s_count; }
