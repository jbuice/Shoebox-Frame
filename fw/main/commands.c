// SPDX-License-Identifier: MIT
#include "commands.h"
#include "app.h"
#include "board.h"
#include "battery.h"
#include "display.h"
#include "guard.h"
#include "power_core.h"
#include "settings.h"
#include "sleep.h"
#include "store.h"
#include "transport.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include "esp_app_desc.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define CLEAR_TOKEN "ERASE-ALL-PHOTOS"
#define TEST_TOKEN  "PICPAK-TEST"

static cmd_send_t s_send;
static const proto_frame_t *s_f;
static uint8_t s_out[1 + 4 + PROTO_MAX_PAYLOAD - 8];

static struct { bool active; st_meta_t meta; uint32_t got; uint8_t *buf; } s_up;

static void reply(uint8_t status, size_t len)   // len = bytes already placed at s_out + 1
{
    s_out[0] = status;
    s_send(s_f->type | PROTO_RESPONSE, s_f->seq, s_out, 1 + len);
}

static void fail(uint8_t status, const char *why)
{
    size_t n = strlen(why);
    memcpy(s_out + 1, why, n);
    reply(status, n);
}

static void fail_store(st_err_t e)
{
    switch (e) {
    case ST_ERR_NOT_FOUND: fail(RSP_NOT_FOUND, "no such photo"); break;
    case ST_ERR_FULL:      fail(RSP_FULL, "frame is full"); break;
    case ST_ERR_VERIFY:    fail(RSP_CRC, "data check failed"); break;
    case ST_ERR_ARG:       fail(RSP_BAD_REQUEST, "bad argument"); break;
    default:               fail(RSP_FLASH, "flash error"); break;
    }
}

static const char *reset_name(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power";     case ESP_RST_SW: return "software";
    case ESP_RST_PANIC: return "crash";       case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "watchdog";
    case ESP_RST_DEEPSLEEP: return "sleep";   case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_USB: return "usb";           default: return "other";
    }
}

static size_t s_len;
__attribute__((format(printf, 1, 2))) static void add(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf((char *)s_out + 1 + s_len, sizeof s_out - 1 - s_len, fmt, ap);
    va_end(ap);
    if (n > 0 && s_len + (size_t)n < sizeof s_out - 1) s_len += (size_t)n;
}

static void cmd_info(void)
{
    uint8_t mac[6];
    esp_efuse_mac_get_default(mac);
    char sha[17];
    esp_app_get_elf_sha256(sha, sizeof sha);
    display_result_t d = display_result();
    sleep_info_t z = sleep_info();
    int mv = app_battery_mv();
    s_len = 0;
    add("{\"product\":\"picpak-family\",\"proto\":%d,\"fw\":\"%s\",\"build\":\"%s\",\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\"",
        PROTO_VERSION, esp_app_get_description()->version, sha, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    add(",\"width\":%d,\"height\":%d,\"frame_bytes\":%d", EPD_W, EPD_H, FRAME_BYTES);
    add(",\"battery_mv\":%d,\"battery_pct\":%d,\"battery_low\":%s,\"battery_locked\":%s", mv, batt_percent(mv),
        mv >= 0 && mv < BATT_LOW_MV ? "true" : "false", app_battery_locked() ? "true" : "false");
    add(",\"photos\":%u,\"slots\":%u,\"free\":%d", g_store.count, g_store.slots, g_store.slots - g_store.count);
    add(",\"shown\":%lu,\"pending\":%lu,\"busy\":%s", (unsigned long)g_shown.shown_id, (unsigned long)app_pending(),
        display_busy() ? "true" : "false");
    add(",\"name\":\"%s\",\"interval\":%lu,\"shuffle\":%u,\"battery_mark\":%u,\"daily_at\":%u,\"next_change_s\":%ld", g_settings.name,
        (unsigned long)g_settings.interval_s, g_settings.shuffle, g_settings.battery_mark, g_settings.daily_min, (long)app_next_change_s());
    add(",\"time\":%lld,\"uptime_s\":%lld", (long long)time(NULL), (long long)(esp_timer_get_time() / 1000000));
    add(",\"safe_mode\":%s,\"crashes\":%u,\"reset\":\"%s\",\"wake\":\"%s\"", app_safe_mode() ? "true" : "false", guard_count(),
        reset_name(), app_wake_name());
    add(",\"partition\":\"%s\",\"heap\":%lu,\"bad_frames\":%lu", esp_ota_get_running_partition()->label,
        (unsigned long)esp_get_minimum_free_heap_size(), (unsigned long)transport_bad_frames());
    add(",\"panel\":{\"ever\":%s,\"ok\":%s,\"count\":%lu,\"power_on_ms\":%lu,\"refresh_ms\":%lu,\"total_ms\":%lu,\"rev\":\"%02x%02x%02x\"}",
        d.ever ? "true" : "false", d.ok ? "true" : "false", (unsigned long)d.count, (unsigned long)d.stats.power_on_ms,
        (unsigned long)d.stats.refresh_ms, (unsigned long)d.stats.total_ms, d.stats.rev[0], d.stats.rev[1], d.stats.rev[2]);
    add(",\"sleep\":{\"lines\":%u,\"lines_driven\":%u,\"check_us\":%lu,\"boot_ms\":%lu,\"awake_ms\":%lu,\"light_ms\":%lu,\"wakes\":%lu,\"cal_sleep\":%lu,\"cal_cold\":%lu,\"fix_ms\":%ld}}", z.lines,
        z.lines_driven, (unsigned long)z.check_us, (unsigned long)z.boot_ms, (unsigned long)z.awake_ms, (unsigned long)z.light_ms, (unsigned long)z.wakes,
        (unsigned long)z.cal_sleep, (unsigned long)z.cal_cold, (long)z.fix_ms);
    reply(RSP_OK, s_len);
}

// size u32 | crc u32 | taken u32 | added u32 | orientation u8 | flags u8 | title length u8 | title
static void cmd_upload_begin(void)
{
    const uint8_t *p = s_f->payload;
    if (s_f->len < 19 || s_f->len != 19 + p[18] || rd32(p) != FRAME_BYTES || p[16] > 3) { fail(RSP_BAD_REQUEST, "bad upload header"); return; }
    if (g_store.count >= g_store.slots) { fail(RSP_FULL, "frame is full"); return; }
    if (!s_up.buf) s_up.buf = malloc(FRAME_BYTES);
    if (!s_up.buf) { fail(RSP_STATE, "out of memory"); return; }
    s_up.active = true;
    s_up.got = 0;
    s_up.meta = (st_meta_t){ .crc = rd32(p + 4), .taken = rd32(p + 8), .added = rd32(p + 12), .orientation = p[16], .flags = p[17] };
    char title[256];
    memcpy(title, p + 19, p[18]);
    title[p[18]] = 0;
    sanitize_text(s_up.meta.title, title, ST_TITLE_MAX);
    reply(RSP_OK, 0);
}

// offset u32 | data. Sending a block again is fine; leaving a gap is not.
static void cmd_upload_data(void)
{
    if (!s_up.active) { fail(RSP_STATE, "no upload running"); return; }
    if (s_f->len < 5) { fail(RSP_BAD_REQUEST, "empty block"); return; }
    uint32_t off = rd32(s_f->payload), n = s_f->len - 4u;
    if (off > s_up.got || n > FRAME_BYTES || off > FRAME_BYTES - n) { fail(RSP_BAD_REQUEST, "block out of place"); return; }
    memcpy(s_up.buf + off, s_f->payload + 4, n);
    if (off + n > s_up.got) s_up.got = off + n;
    wr32(s_out + 1, s_up.got);
    reply(RSP_OK, 4);
}

static void upload_drop(void)
{
    free(s_up.buf);
    memset(&s_up, 0, sizeof s_up);
}

static void cmd_upload_end(void)
{
    if (!s_up.active) { fail(RSP_STATE, "no upload running"); return; }
    if (s_up.got != FRAME_BYTES) { fail(RSP_STATE, "upload incomplete"); return; }
    if (crc32_update(0, s_up.buf, FRAME_BYTES) != s_up.meta.crc) { upload_drop(); fail(RSP_CRC, "picture arrived damaged"); return; }
    uint32_t id;
    st_err_t e = st_add(&g_store, &s_up.meta, s_up.buf, &id);
    uint32_t crc = s_up.meta.crc;
    upload_drop();
    if (e) { fail_store(e); return; }
    wr32(s_out + 1, id);
    wr32(s_out + 5, crc);   // checked by reading the flash back
    reply(RSP_OK, 8);
}

// start u16 -> total u16 | start u16 | n u8 | n * (id u32, crc u32, taken u32, added u32, orientation u8, flags u8, title length u8, title)
static void cmd_list(void)
{
    if (s_f->len != 2) { fail(RSP_BAD_REQUEST, "bad list request"); return; }
    uint16_t start = rd16(s_f->payload);
    uint8_t *o = s_out + 1;
    size_t n = 5;
    uint8_t items = 0;
    for (int i = start; i < g_store.count && items < 255 && n + 19 + ST_TITLE_MAX < 4000; i++, items++) {
        st_meta_t m = { .id = st_id_at(&g_store, i) };
        uint32_t id = m.id;
        if (st_meta(&g_store, id, &m)) m = (st_meta_t){ .id = id };   // still listed, so that it can be deleted
        wr32(o + n, m.id); wr32(o + n + 4, m.crc); wr32(o + n + 8, m.taken); wr32(o + n + 12, m.added);
        size_t t = strlen(m.title);
        o[n + 16] = m.orientation; o[n + 17] = m.flags; o[n + 18] = (uint8_t)t;
        memcpy(o + n + 19, m.title, t);
        n += 19 + t;
    }
    wr16(o, g_store.count);
    wr16(o + 2, start);
    o[4] = items;
    reply(RSP_OK, n);
}

// id u32 | offset u32 | length u16 -> data
static void cmd_read(void)
{
    if (s_f->len != 10 || rd16(s_f->payload + 8) > 4096) { fail(RSP_BAD_REQUEST, "bad read request"); return; }
    uint16_t n = rd16(s_f->payload + 8);
    st_err_t e = st_read(&g_store, rd32(s_f->payload), rd32(s_f->payload + 4), s_out + 1, n);
    if (e) fail_store(e); else reply(RSP_OK, n);
}

static void cmd_delete(void)
{
    if (s_f->len != 4) { fail(RSP_BAD_REQUEST, "bad delete request"); return; }
    st_err_t e = st_delete(&g_store, rd32(s_f->payload));
    app_photos_changed();
    if (e) fail_store(e); else reply(RSP_OK, 0);
}

static void cmd_reorder(void)
{
    uint32_t n = s_f->len / 4u;
    static uint32_t ids[ST_MAX_SLOTS];
    if (s_f->len % 4 || n > ST_MAX_SLOTS) { fail(RSP_BAD_REQUEST, "bad order list"); return; }
    for (uint32_t i = 0; i < n; i++) ids[i] = rd32(s_f->payload + 4 * i);
    st_err_t e = st_reorder(&g_store, ids, n);
    if (e) fail_store(e); else reply(RSP_OK, 0);
}

static void cmd_clear(void)
{
    if (s_f->len != strlen(CLEAR_TOKEN) || memcmp(s_f->payload, CLEAR_TOKEN, s_f->len)) { fail(RSP_BAD_REQUEST, "confirmation missing"); return; }
    st_err_t e = st_clear(&g_store);
    app_photos_changed();
    if (e) fail_store(e); else reply(RSP_OK, 0);
}

// what u8 (0 = photo id, 1 = next, 2 = previous, 3 = info screen) | id u32
static void cmd_show(void)
{
    if (s_f->len != 5 || s_f->payload[0] > 3) { fail(RSP_BAD_REQUEST, "bad show request"); return; }
    uint32_t id = rd32(s_f->payload + 1);
    switch (s_f->payload[0]) {
    case 0:
        if (st_index_of(&g_store, id) < 0) { fail(RSP_NOT_FOUND, "no such photo"); return; }
        app_show(id, false);
        break;
    case 1: app_step(1); break;
    case 2: app_step(-1); break;
    case 3: app_show(SHOWN_INFO, true); break;
    }
    reply(RSP_OK, 0);
}

// text lines "key=value"; all or nothing. Answer: like INFO.
static void cmd_settings(void)
{
    static char text[256];
    if (s_f->len >= sizeof text) { fail(RSP_BAD_REQUEST, "settings too long"); return; }
    memcpy(text, s_f->payload, s_f->len);
    text[s_f->len] = 0;
    settings_t old = g_settings;
    char *save;
    for (char *line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        char *eq = strchr(line, '=');
        if (eq) *eq = 0;
        if (!eq || !settings_set(line, eq + 1)) { g_settings = old; fail(RSP_BAD_REQUEST, "unknown setting or value"); return; }
    }
    if (memcmp(&old, &g_settings, sizeof old)) settings_save();
    if (old.interval_s != g_settings.interval_s || old.daily_min != g_settings.daily_min) app_plan_change(true);
    cmd_info();
}

// UTC seconds u32 | minutes east of UTC i16 | UTC seconds of the next daylight saving change u32 (0 = none) | minutes after it i16
static void cmd_time(void)
{
    const uint8_t *p = s_f->payload;
    if (s_f->len != 12) { fail(RSP_BAD_REQUEST, "bad time"); return; }
    local_time_t z = { .offset_min = (int16_t)rd16(p + 4), .change_at = rd32(p + 6), .offset_after_min = (int16_t)rd16(p + 10) };
    if (rd32(p) < CLOCK_MIN_S || !local_time_ok(&z)) { fail(RSP_BAD_REQUEST, "bad time"); return; }
    int64_t drift = (int64_t)time(NULL) - rd32(p);
    settimeofday(&(struct timeval){ .tv_sec = rd32(p) }, NULL);
    if (memcmp(&z, &g_settings.local, sizeof z)) { g_settings.local = z; settings_save(); }
    if (g_settings.interval_s == DAILY_S) app_plan_change(true);
    wr32(s_out + 1, (uint32_t)(int32_t)(drift > 0x7FFFFFFF ? 0x7FFFFFFF : drift < -0x7FFFFFFF ? -0x7FFFFFFF : drift));   // how far the clock was off
    reply(RSP_OK, 4);
}

static void cmd_reboot(void)
{
    if (s_f->len != 1 || s_f->payload[0]) { fail(RSP_BAD_REQUEST, "bad reboot request"); return; }
    if (display_busy()) { fail(RSP_STATE, "picture change in progress"); return; }
    guard_clear();
    reply(RSP_OK, 0);
    transport_flush();
    vTaskDelay(pdMS_TO_TICKS(50));
    esp_restart();
}

void commands_handle(void *send, const proto_frame_t *f)
{
    s_send = (cmd_send_t)send;
    s_f = f;
    if (f->type & PROTO_RESPONSE) return;   // an echo, not a request
    if (f->version != PROTO_VERSION) { fail(RSP_VERSION, "other protocol version"); return; }
    if (app_safe_mode() && f->type != CMD_INFO && f->type != CMD_REBOOT) { fail(RSP_SAFE_MODE, "safe mode: only info and reboot"); return; }
    switch (f->type) {
    case CMD_INFO:         cmd_info(); break;
    case CMD_UPLOAD_BEGIN: cmd_upload_begin(); break;
    case CMD_UPLOAD_DATA:  cmd_upload_data(); break;
    case CMD_UPLOAD_END:   cmd_upload_end(); break;
    case CMD_UPLOAD_ABORT: upload_drop(); reply(RSP_OK, 0); break;
    case CMD_LIST:         cmd_list(); break;
    case CMD_READ:         cmd_read(); break;
    case CMD_DELETE:       cmd_delete(); break;
    case CMD_REORDER:      cmd_reorder(); break;
    case CMD_CLEAR:        cmd_clear(); break;
    case CMD_SHOW:         cmd_show(); break;
    case CMD_SETTINGS:     cmd_settings(); break;
    case CMD_TIME:
        cmd_time();
        break;
    case CMD_REBOOT:       cmd_reboot(); break;
    case CMD_TEST: {       // bench only: token | what u8 | arg u32
        size_t t = strlen(TEST_TOKEN);
        if (f->len != t + 5 || memcmp(f->payload, TEST_TOKEN, t)) { fail(RSP_UNKNOWN, "unknown command"); break; }
        if (f->payload[t] == TEST_PINS) { s_len = 0; board_pin_report(add); reply(RSP_OK, s_len); break; }
        reply(RSP_OK, 0);
        transport_flush();
        app_test(f->payload[t], rd32(f->payload + t + 1));
        break;
    }
    default: fail(RSP_UNKNOWN, "unknown command"); break;
    }
}
