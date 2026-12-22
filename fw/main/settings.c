// SPDX-License-Identifier: MIT
#include "settings.h"
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#define PART "cfg"
settings_t g_settings = { .interval_s = DAILY_S, .shuffle = 0, .battery_mark = 1, .name = "", .daily_min = 8 * 60 };
shown_t g_shown;

void cfg_get(const char *key, void *buf, size_t len)
{
    nvs_handle_t h;
    if (nvs_open_from_partition(PART, "picpak", NVS_READONLY, &h)) return;
    size_t n = 0;
    if (nvs_get_blob(h, key, NULL, &n) == ESP_OK && n <= len) nvs_get_blob(h, key, buf, &n);
    nvs_close(h);
}

void cfg_set(const char *key, const void *buf, size_t len)
{
    nvs_handle_t h;
    esp_err_t e = nvs_open_from_partition(PART, "picpak", NVS_READWRITE, &h);
    if (!e) {
        e = nvs_set_blob(h, key, buf, len);
        if (!e) e = nvs_commit(h);
        nvs_close(h);
    }
    if (e) ESP_LOGE("cfg", "saving %s: %s", key, esp_err_to_name(e));
}

void settings_init(void)
{
    esp_err_t e = nvs_flash_init_partition(PART);
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase_partition(PART);   // our own 16 KiB only; the stock settings live elsewhere
        e = nvs_flash_init_partition(PART);
    }
    if (e) ESP_LOGE("cfg", "settings unavailable, using defaults: %s", esp_err_to_name(e));
    cfg_get("settings", &g_settings, sizeof g_settings);
    g_settings.name[NAME_MAX_LEN - 1] = 0;
    if (!interval_ok(g_settings.interval_s)) g_settings.interval_s = DAILY_S;
    if (g_settings.daily_min >= 24 * 60 || !local_time_ok(&g_settings.local)) { g_settings.daily_min = 8 * 60; g_settings.local = (local_time_t){ 0 }; }
    cfg_get("shown", &g_shown, sizeof g_shown);
}

void settings_save(void) { cfg_set("settings", &g_settings, sizeof g_settings); }
void shown_save(void) { cfg_set("shown", &g_shown, sizeof g_shown); }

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
