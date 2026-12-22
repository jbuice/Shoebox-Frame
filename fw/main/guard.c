// SPDX-License-Identifier: MIT
#include "guard.h"
#include "settings.h"
#include "sleep.h"
#include <string.h>
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"

static uint8_t s_count;
static bool s_confirmed;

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
    cfg_get("app", old, sizeof old);
    bool fresh = memcmp(sha, old, sizeof sha) != 0;
    uint8_t before = 0;
    cfg_get("crashes", &before, 1);
    guard_result_t r = guard_decide(before, why, fresh);
    s_count = r.count;
    // Written only when something changed, so normal wake-ups cost no flash wear.
    if (fresh) cfg_set("app", sha, sizeof sha);
    if (s_count != before) cfg_set("crashes", &s_count, 1);
    if (s_count) ESP_LOGW("guard", "%u crash(es) in a row%s", s_count, r.safe ? ": SAFE MODE" : "");
    return r.safe;
}

void guard_clear(void)
{
    if (!s_count) return;
    s_count = 0;
    cfg_set("crashes", &s_count, 1);
}

void guard_confirm_update(void)
{
    if (s_confirmed) return;
    s_confirmed = true;
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        esp_ota_mark_app_valid_cancel_rollback();
        ESP_LOGI("guard", "update confirmed");
    }
}

void guard_healthy(void)
{
    guard_confirm_update();
    guard_clear();
}

uint8_t guard_count(void) { return s_count; }
