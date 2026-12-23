// SPDX-License-Identifier: MIT
#include "settings.h"
#include "bench.h"
#include "board.h"
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "nvs.h"
#include "nvs_flash.h"

#define PART "cfg"
#define DEFAULTS { .interval_s = DAILY_S, .shuffle = 0, .battery_mark = 1, .name = "", .daily_min = 8 * 60 }
settings_t g_settings = DEFAULTS;
static bool s_open, s_loaded, s_save_failed, s_used, s_allowed;

bool settings_loaded(void) { return s_open && s_loaded; }
bool settings_ok(void) { return settings_loaded() && !s_save_failed; }

cfg_t cfg_get(const char *key, void *buf, size_t cap, size_t *len)
{
    nvs_handle_t h;
    if (!s_open || bench_nvs_fails(false)) return CFG_FAIL;
    esp_err_t e = nvs_open_from_partition(PART, "picpak", NVS_READONLY, &h);
    if (e == ESP_ERR_NVS_NOT_FOUND) return CFG_ABSENT;          // nothing has ever been saved
    if (e) return CFG_FAIL;
    uint8_t got[128];
    size_t n = sizeof got;
    e = nvs_get_blob(h, key, got, &n);
    nvs_close(h);
    if (e == ESP_ERR_NVS_NOT_FOUND) return CFG_ABSENT;
    if (e || n > cap) return CFG_FAIL;
    memcpy(buf, got, n);
    if (len) *len = n;
    return CFG_OK;
}

bool cfg_set(const char *key, const void *buf, size_t len)
{
    nvs_handle_t h;
    uint8_t back[128];
    size_t n = 0;
    esp_err_t e = s_open && len <= sizeof back && !bench_nvs_fails(true) ? nvs_open_from_partition(PART, "picpak", NVS_READWRITE, &h) : ESP_ERR_INVALID_STATE;
    if (!e) {
        e = nvs_set_blob(h, key, buf, len);
        if (!e) e = nvs_commit(h);
        nvs_close(h);
    }
    if (!e && (cfg_get(key, back, sizeof back, &n) != CFG_OK || n != len || memcmp(back, buf, len))) e = ESP_ERR_INVALID_RESPONSE;
    if (e) ESP_LOGE("cfg", "saving %s: %s", key, esp_err_to_name(e));
    s_save_failed = e != ESP_OK;
    return !e;
}

// The original partition table has no entry for our settings: they live in a gap that the original software leaves empty.
static void find_partition(void)
{
    if (esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, PART)) return;
    esp_err_t e = esp_partition_register_external(NULL, CFG_OFFSET, CFG_SIZE, PART, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, NULL);
    if (e) ESP_LOGE("cfg", "partition: %s", esp_err_to_name(e));
}

#define LEN_V1_0 48        // settings of version 1.0: without the later daylight saving changes

static void load(void)
{
    settings_t s = DEFAULTS;
    size_t n = 0;
    cfg_t r = cfg_get("settings", &s, sizeof s, &n);
    if (r == CFG_OK && n != sizeof s && n != LEN_V1_0) r = CFG_FAIL;       // written by a version that we do not know
    s_loaded = r != CFG_FAIL;
    uint8_t used;
    s_used = cfg_get("store", &used, 1, NULL) != CFG_ABSENT;
    if (r != CFG_OK) return;
    s.name[NAME_MAX_LEN - 1] = 0;
    if (!interval_ok(s.interval_s)) s.interval_s = DAILY_S;
    if (s.daily_min >= 24 * 60) s.daily_min = 8 * 60;
    if (!local_time_ok(&s.local)) s.local = (local_time_t){ 0 };
    g_settings = s;
}

void settings_init(void)
{
    find_partition();
    // Whatever is wrong, nothing is erased here: the frame runs with defaults, says so, and the owner decides (settings_reset).
    for (int i = 0; i < 3 && !settings_loaded(); i++) settings_retry();
}

void settings_retry(void)
{
    if (settings_loaded()) return;
    if (!s_open) {
        esp_err_t e = nvs_flash_init_partition(PART);
        if (e) ESP_LOGE("cfg", "settings unavailable, using defaults: %s", esp_err_to_name(e));
        s_open = !e;
    }
    load();
}

bool settings_reset(void)
{
    nvs_flash_deinit_partition(PART);
    s_open = nvs_flash_erase_partition(PART) == ESP_OK && nvs_flash_init_partition(PART) == ESP_OK;   // our own 12 KiB only
    if (!s_open) return false;
    s_loaded = true;
    g_settings = (settings_t)DEFAULTS;
    uint8_t one = 1;
    bool ok = !s_used || cfg_set("store", &one, 1);
    return settings_save() && ok;
}

bool settings_save(void) { return settings_loaded() && cfg_set("settings", &g_settings, sizeof g_settings); }

// ---- interfaces of version 1.3, not finished ----
void settings_allow(bool on) { s_allowed = on; }
bool settings_prove(void)
{
    uint32_t proof = esp_random();
    (void)s_allowed;
    return cfg_set("proof", &proof, sizeof proof);
}

bool settings_store_used(void) { return s_used; }
void settings_mark_store_used(void)
{
    uint8_t one = 1;
    if (!s_used && settings_loaded()) s_used = cfg_set("store", &one, 1);
}

void settings_old_screen(uint32_t *shown, uint32_t *photo)
{
    struct { uint32_t shown, photo; uint8_t refreshing, cut_off, pad[2]; } old = { 0 };
    size_t n = 0;
    *shown = *photo = 0;
    if (cfg_get("shown", &old, sizeof old, &n) != CFG_OK || n != sizeof old) return;
    *shown = old.refreshing ? 0 : old.shown;
    *photo = old.photo;
}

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
