// SPDX-License-Identifier: MIT
// Third review, S5: a computer sends commands that change the settings to a version that is not confirmed. The real dispatcher (commands.c), the real guard and
// settings storage, on a frame with every kind of past (fw/test/test_health.c), with ESP-IDF's own storage library for what the versions before had written.
// Every one is refused, and afterwards every byte of every value is still there. Compiled by round3_settings.sh with the code of version 1.2.0 and the present one.
#define main health_main
#include "test_health.c"
#undef main
#include "app.h"
#include "commands.h"
#include "display.h"
#include "store.h"
#include "transport.h"

// ---- what the dispatcher needs from the rest of the firmware ----
bool app_update_confirmed(void) { return guard_version() == VERSION_CONFIRMED; }
bool app_safe_mode(void) { return false; }
bool app_drawing(void) { return false; }
bool app_battery_locked(void) { return false; }
int app_battery_mv(void) { return 4000; }
uint32_t app_pending(void) { return 0; }
uint32_t app_deferred(void) { return 0; }
int32_t app_next_change_s(void) { return -1; }
const char *app_wake_name(void) { return "reset"; }
void app_plan_change(bool fresh) { }
void app_show(uint32_t id) { }
void app_show_info(void) { }
void app_step(int n) { }
void app_photos_changed(void) { }
display_result_t display_result(void) { return (display_result_t){ 0 }; }
sleep_info_t *sleep_info(void) { static sleep_info_t z; return &z; }
store_t g_store;
bool store_works(void) { return false; }
bool store_lost(void) { return false; }
st_err_t store_start_over(void) { return ST_ERR_CLOSED; }
uint32_t transport_bad_frames(void) { return 0; }
void transport_flush(void) { }
const esp_app_desc_t *esp_app_get_description(void) { static const esp_app_desc_t d = { "test" }; return &d; }
esp_err_t esp_efuse_mac_get_default(uint8_t *mac) { memset(mac, 0, 6); return 0; }
uint32_t esp_get_minimum_free_heap_size(void) { return 100000; }
int64_t esp_timer_get_time(void) { return 0; }
esp_err_t esp_task_wdt_reset(void) { return 0; }
void vTaskDelay(TickType_t t) { }
void esp_restart(void) { exit(1); }

static int status;
static bool answer(uint8_t type, uint16_t seq, const void *payload, size_t len) { status = *(const uint8_t *)payload; return true; }

int main(void)
{
    static const uint8_t clock[12] = { 0x00, 0xD2, 0x49, 0x6B, 120 };        // a time in 2027, two hours east
    static const struct { const char *name; uint8_t type; uint16_t len; const void *payload; } ASK[] = {
        { "SETTINGS_RESET", CMD_SETTINGS_RESET, 14, "RESET-SETTINGS" }, { "SETTINGS", CMD_SETTINGS, 13, "interval=3600" }, { "TIME", CMD_TIME, 12, clock } };
    int asked = 0, wrong = 0;
    for (int h = 0; h < PASTS; h++) for (int unknown = 0; unknown < 2; unknown++) for (size_t i = 0; i < sizeof ASK / sizeof *ASK; i++, asked++) {
        static uint8_t old[sizeof cfg];
        past(h); lookup_fails = unknown; settings_init(); guard_boot();
        const settings_t had = g_settings; memcpy(old, cfg, sizeof cfg); library_finds(&before);
        const proto_frame_t f = { .type = ASK[i].type, .version = PROTO_VERSION, .len = ASK[i].len, .payload = ASK[i].payload };
        status = -1; commands_handle(answer, &f);
        library_t now; library_finds(&now); char gone[80] = "";
        for (int k = 0; k < 6; k++) if (now.n[k] != before.n[k] || memcmp(now.v[k], before.v[k], now.n[k])) snprintf(gone + strlen(gone), sizeof gone - strlen(gone), " %s", VALUES[k]);
        if (status == RSP_STATE && same(&had, &g_settings) && !memcmp(old, cfg, sizeof cfg) && !*gone) continue;
        if (!wrong++) printf("REASON %s to a version %s was answered with %d, interval %u -> %u, changed or gone:%s (frame: %s)\n", ASK[i].name, unknown ? "whose state is unknown" : "on trial", status, had.interval_s, g_settings.interval_s, *gone ? gone : " nothing", PAST[h]);
    }
    // The same three do what they should as soon as the version is confirmed
    for (size_t i = 0; i < sizeof ASK / sizeof *ASK; i++) {
        frame(); state = ESP_OTA_IMG_VALID; settings_init(); settings_allow(true); guard_boot();
        const proto_frame_t f = { .type = ASK[i].type, .version = PROTO_VERSION, .len = ASK[i].len, .payload = ASK[i].payload };
        status = -1; commands_handle(answer, &f); assert(status == RSP_OK);
        power_up(); settings_init(); assert(settings_ok() && !same(&g_settings, &MINE));
    }
    printf("%d of %d commands to a version that is not confirmed were refused and changed nothing\n", asked - wrong, asked);
    return wrong != 0;
}
