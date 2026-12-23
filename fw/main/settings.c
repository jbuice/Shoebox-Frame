// SPDX-License-Identifier: MIT
#include "settings.h"
#include "bench.h"
#include "board.h"
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "esp_partition.h"
#include "nvs.h"
#include "nvs_flash.h"

#define PART "cfg"
#define DEFAULTS { .interval_s = DAILY_S, .shuffle = 0, .battery_mark = 1, .name = "", .daily_min = 8 * 60 }
settings_t g_settings = DEFAULTS;
shown_t g_shown;
static bool s_ok;

bool settings_ok(void) { return s_ok; }

bool cfg_get(const char *key, void *buf, size_t len)
{
    nvs_handle_t h;
    if (!s_ok || nvs_open_from_partition(PART, "picpak", NVS_READONLY, &h)) return false;
    size_t n = 0;
    bool ok = nvs_get_blob(h, key, NULL, &n) == ESP_OK && n <= len && nvs_get_blob(h, key, buf, &n) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool cfg_set(const char *key, const void *buf, size_t len)
{
    nvs_handle_t h;
    esp_err_t e = s_ok && !bench_nvs_fails() ? nvs_open_from_partition(PART, "picpak", NVS_READWRITE, &h) : ESP_ERR_INVALID_STATE;
    if (!e) {
        e = nvs_set_blob(h, key, buf, len);
        if (!e) e = nvs_commit(h);
        nvs_close(h);
    }
    if (e) ESP_LOGE("cfg", "saving %s: %s", key, esp_err_to_name(e));
    return !e;
}

// The original partition table has no entry for our settings: they live in a gap that the original software leaves empty.
static void find_partition(void)
{
    if (esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, PART)) return;
    esp_err_t e = esp_partition_register_external(NULL, CFG_OFFSET, CFG_SIZE, PART, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, NULL);
    if (e) ESP_LOGE("cfg", "partition: %s", esp_err_to_name(e));
}

static void load(void)
{
    cfg_get("settings", &g_settings, sizeof g_settings);
    g_settings.name[NAME_MAX_LEN - 1] = 0;
    if (!interval_ok(g_settings.interval_s)) g_settings.interval_s = DAILY_S;
    if (g_settings.daily_min >= 24 * 60) g_settings.daily_min = 8 * 60;
    if (!local_time_ok(&g_settings.local)) g_settings.local = (local_time_t){ 0 };
    cfg_get("shown", &g_shown, sizeof g_shown);
}

void settings_init(void)
{
    find_partition();
    esp_err_t e = nvs_flash_init_partition(PART);
    s_ok = !e;
    // Whatever is wrong, nothing is erased here: the frame runs with defaults, says so, and the owner decides (settings_reset).
    if (e) ESP_LOGE("cfg", "settings unavailable, using defaults: %s", esp_err_to_name(e));
    load();
}

bool settings_reset(void)
{
    nvs_flash_deinit_partition(PART);
    s_ok = nvs_flash_erase_partition(PART) == ESP_OK && nvs_flash_init_partition(PART) == ESP_OK;   // our own 12 KiB only
    g_settings = (settings_t)DEFAULTS;
    return s_ok && settings_save() && shown_save();
}

bool settings_save(void) { return cfg_set("settings", &g_settings, sizeof g_settings); }
bool shown_save(void) { return cfg_set("shown", &g_shown, sizeof g_shown); }

void sanitize_text(char *dst, const char *src, size_t cap)
{
    size_t n = 0;
    for (; *src && n + 1 < cap; src++) {
        unsigned char c = (unsigned char)*src;
        if (c >= 0x20 && c != 0x7F && c != '"' && c != '\\') dst[n++] = (char)c;
    }
    if (*src) {   // cut: do not leave half a character
        while (n && ((unsigned char)dst[n - 1] & 0xC0) == 0x80) n--;
        if (n && (unsigned char)dst[n - 1] >= 0xC0) n--;
    }
    memset(dst + n, 0, cap - n);
}

bool settings_set(const char *key, const char *value)
{
    if (!strcmp(key, "name")) { sanitize_text(g_settings.name, value, NAME_MAX_LEN); return true; }
    char *end;
    unsigned long v = strtoul(value, &end, 10);
    if (end == value || *end) return false;
    if (!strcmp(key, "interval")) {
        if (!interval_ok(v)) return false;
        g_settings.interval_s = v;
    } else if (!strcmp(key, "daily_at") && v < 24 * 60) {
        g_settings.daily_min = (uint16_t)v;
    } else if (!strcmp(key, "shuffle") && v < 2) {
        g_settings.shuffle = (uint8_t)v;
    } else if (!strcmp(key, "battery_mark") && v < 2) {
        g_settings.battery_mark = (uint8_t)v;
    } else {
        return false;
    }
    return true;
}
