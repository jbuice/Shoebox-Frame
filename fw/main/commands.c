// SPDX-License-Identifier: MIT
#include "commands.h"
#include "app.h"
#include "board.h"
#include "battery.h"
#include "bench.h"
#include "display.h"
#include "guard.h"
#include "power_core.h"
#include "settings.h"
#include "show_core.h"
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
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define CLEAR_TOKEN "ERASE-ALL-PHOTOS"
#define RESET_TOKEN "RESET-SETTINGS"

static cmd_send_t s_send;
static const proto_frame_t *s_f;
static bool s_sure;                     // what is said about the photos now will hold (store_settle)
static uint8_t s_out[1 + 4 + PROTO_MAX_PAYLOAD - 8];

typedef struct { uint16_t tx; uint32_t crc, added; } ticket_t;      // what a sender calls its upload; tx 0 = without a name
static struct { bool active; st_meta_t meta; uint32_t got; uint8_t *buf; } s_up;
static bool same(ticket_t a, ticket_t b) { return a.tx && a.tx == b.tx && a.crc == b.crc && a.added == b.added; }
static ticket_t s_unsure[4];            // the last ones of which the frame could not say whether they are stored
static ticket_t *unsure(ticket_t t) { for (int i = 0; i < 4; i++) if (same(s_unsure[i], t)) return &s_unsure[i]; return NULL; }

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
    case ST_ERR_CLOSED:    fail(RSP_STORE, "photo memory cannot be read"); break;
    case ST_ERR_LOST:      fail(RSP_STORE, "the list of photos is damaged"); break;
    case ST_ERR_UNSURE:    fail(RSP_STORE, "cannot say: a photo cannot be read"); break;     // never RSP_CRC, which means "surely not stored"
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

// What does the other half of the flash hold? Its own description decides; whether all of that program is there nobody has looked
static const char *other_half(void)
{
    const esp_partition_t *o = esp_ota_get_next_update_partition(NULL);
    esp_app_desc_t d;
    uint32_t w[64];
    const esp_err_t e = o ? esp_ota_get_partition_description(o, &d) : ESP_FAIL;
    if (e == ESP_OK) return strncmp(d.project_name, esp_app_get_description()->project_name, sizeof d.project_name) ? "original" : "shoebox";
    if (e != ESP_ERR_NOT_FOUND || esp_partition_read(o, 0, w, sizeof w)) return "unknown";
    for (int i = 0; i < 64; i++) if (w[i] != 0xFFFFFFFF) return "unknown";
    return "none";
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
    const sleep_info_t *z = sleep_info();
    int mv = app_battery_mv();
    s_len = 0;
    add("{\"product\":\"picpak-family\",\"proto\":%d,\"fw\":\"%s\",\"build\":\"%s\",\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\"",
        PROTO_VERSION, esp_app_get_description()->version, sha, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    add(",\"width\":%d,\"height\":%d,\"frame_bytes\":%d", EPD_W, EPD_H, FRAME_BYTES);
    add(",\"battery_mv\":%d,\"battery_pct\":%d,\"battery_low\":%s,\"battery_locked\":%s", mv, batt_percent(mv),
        mv >= 0 && mv < BATT_LOW_MV ? "true" : "false", app_battery_locked() ? "true" : "false");
    add(",\"photos\":%u,\"slots\":%u,\"free\":%d,\"damaged\":%u", g_store.count, g_store.slots, g_store.ready ? st_free(&g_store) : 0, g_store.damaged);
    static const char *U[] = { "unknown", "trial", "confirmed" };
    // store "new": a first list of photos is about to be begun. settings_ok false: nobody knows the settings, so what they say is left out below. settings_places: of three
    add(",\"store\":\"%s\",\"erasing\":%u,\"settings_ok\":%s,\"settings_gen\":%lu,\"settings_places\":%d,\"update\":\"%s\"", store_works() ? "ok" : store_is_new() ? "new" : "error", g_store.to_scrub,
        settings_loaded() ? "true" : "false", (unsigned long)settings_generation(), settings_places(), U[guard_version()]);
    // lost: the photo list is damaged beyond doubt, only "delete all" helps. foreign: slots with bytes that belong to no photo in the list. unreadable: photos whose
    // picture could not be read when it was their turn. blocked: the one of them that keeps the round open. stuck: drawings in a row that the panel did not end
    add(",\"lost\":%s,\"foreign\":%d,\"unreadable\":%d,\"blocked\":%lu,\"stuck\":%u", store_lost() ? "true" : "false", st_foreign(&g_store), st_unreadable(&g_store),
        (unsigned long)st_blocked(&g_store), show_stuck(&g_store.glass));
    add(",\"held\":%lu,\"other\":\"%s\"", (unsigned long)app_held(), other_half());
    if (BENCH) add(",\"bench\":true");
    add(",\"shown\":%lu,\"pending\":%lu,\"busy\":%s", (unsigned long)app_shown(), (unsigned long)app_pending(),
        app_drawing() ? "true" : "false");
    add(",\"replacing\":%s,\"deferred\":%lu", g_store.glass.replace ? "true" : "false", (unsigned long)app_deferred());
    add(",\"round\":[%u,%u],\"records\":%lu", g_store.seen, g_store.count, (unsigned long)g_store.index_seq);
    if (settings_loaded()) {
        const local_time_t *l = &g_settings.local;
        add(",\"zone\":[%d", l->offset_min);
        if (l->change_at) add(",%lu,%d", (unsigned long)l->change_at, l->offset_after_min);
        for (int i = 0; i < TZ_CHANGES - 1 && l->more[i].at; i++) add(",%lu,%d", (unsigned long)l->more[i].at, l->more[i].offset_min);
        add("],\"name\":\"%s\",\"interval\":%lu,\"shuffle\":%u,\"battery_mark\":%u,\"daily_at\":%u", g_settings.name, (unsigned long)g_settings.interval_s, g_settings.shuffle,
            g_settings.battery_mark, g_settings.daily_min);
    }
    add(",\"next_change_s\":%ld", (long)app_next_change_s());
    add(",\"time\":%lld,\"uptime_s\":%lld", (long long)time(NULL), (long long)(esp_timer_get_time() / 1000000));
    add(",\"safe_mode\":%s,\"crashes\":%u,\"again_s\":%ld,\"reset\":\"%s\",\"wake\":\"%s\"", app_safe_mode() ? "true" : "false", guard_count(),
        (long)app_again_s(), reset_name(), app_wake_name());
    add(",\"partition\":\"%s\",\"heap\":%lu,\"bad_frames\":%lu", esp_ota_get_running_partition()->label,
        (unsigned long)esp_get_minimum_free_heap_size(), (unsigned long)transport_bad_frames());
    add(",\"panel\":{\"ever\":%s,\"ok\":%s,\"count\":%lu,\"power_on_ms\":%lu,\"refresh_ms\":%lu,\"total_ms\":%lu,\"rev\":\"%02x%02x%02x\"}",
        d.ever ? "true" : "false", d.ok ? "true" : "false", (unsigned long)d.count, (unsigned long)d.stats.power_on_ms,
        (unsigned long)d.stats.refresh_ms, (unsigned long)d.stats.total_ms, d.stats.rev[0], d.stats.rev[1], d.stats.rev[2]);
    static const char *N[] = WAKE_NAMES;
    // as it was at the last deep sleep
    add(",\"off\":{\"panel\":%s,\"imu\":%s,\"imu_id\":%u,\"wake\":%s}", !z->wakes || z->panel_off ? "true" : "false", z->imu_off ? "true" : "false", z->imu_id,
        !z->wakes || z->wake_ok ? "true" : "false");
    add(",\"sleep\":{\"lines\":%u,\"lines_driven\":%u,\"check_us\":%lu,\"boot_ms\":%lu,\"wakes\":%lu,\"arm_fails\":%lu,\"cal_sleep\":%lu,\"cal_cold\":%lu,\"fix_ms\":%ld,\"log\":[",
        z->lines, z->lines_driven, (unsigned long)z->check_us, (unsigned long)z->boot_ms, (unsigned long)z->wakes, (unsigned long)z->arm_fails, (unsigned long)z->cal_sleep,
        (unsigned long)z->cal_cold, (long)z->fix_ms);
    for (int i = 0; i < WAKE_LOG && (z->log[i].awake_ms || z->log[i].boot_ms); i++)
        add("%s[\"%s\",%u,%lu,%lu,%u]", i ? "," : "", N[z->log[i].why & 3], z->log[i].boot_ms, (unsigned long)z->log[i].awake_ms, (unsigned long)z->log[i].light_ms, z->log[i].draws);
    add("]}}");
    reply(RSP_OK, s_len);
}

// A version on trial must not touch photos or settings: the previous one may be back in a moment. The same goes for a version that cannot find out whether it is
// on trial. So whatever may change something is refused here, for all of them at once, until this version is confirmed; only what is named here is not. That
// is the first gate. The second one is in store.c and settings.c: before that moment they write nothing at all, whatever this program believes.
static bool only_reads(uint8_t type)
{
    switch (type) {
    case CMD_INFO: case CMD_LIST: case CMD_READ: case CMD_REBOOT: case CMD_LOADER:
    case CMD_UPLOAD_DATA: case CMD_UPLOAD_ABORT:                         // memory only, and an upload cannot have begun
    case CMD_UPLOAD_END: return true;                                    // asks whether a photo is there; what it may store comes after its own look at the gate
    default: return BENCH && type == CMD_BENCH;                          // also for commands that a later version adds
    }
}
static bool may_change(void)
{
    if (app_update_confirmed()) return true;
    fail(RSP_STATE, "still starting, try again in a few seconds");
    return false;
}

// No photo is taken before the settings say that there is a list of photos: only then a missing one is noticed as lost, and never as "nothing there yet"
static bool may_take_photos(void)
{
    if (settings_photos() == PHOTOS_IN_USE) return true;
    settings_photos_wanted();                    // somebody is waiting. main.c asks for it again within seconds
    fail(RSP_STATE, settings_loaded() ? "still starting, try again in a few seconds" : "the settings cannot be read, so no photo is taken now");
    return false;
}

static void upload_drop(void)
{
    free(s_up.buf);
    memset(&s_up, 0, sizeof s_up);
    g_store.begun = 0;
}

// Is this upload stored already? A photo whose header cannot be read may be the one: then the answer is ST_ERR_UNSURE, never "no". Only the upload that is
// running cannot be one of the photos that were there when it began.
static uint32_t upload_look(ticket_t t, st_err_t *e)
{
    uint32_t begun = g_store.begun;
    if (!s_up.active || !same(t, (ticket_t){ s_up.meta.tx, s_up.meta.crc, s_up.meta.added })) g_store.begun = 0;
    uint32_t id = st_find_upload(&g_store, t.tx, t.crc, t.added, e);
    g_store.begun = begun;
    return id;
}

// size u32 | crc u32 | taken u32 | added u32 | orientation u8 | flags u8 | title length u8 | title | tx u16 (may be left out)
static void cmd_upload_begin(void)
{
    const uint8_t *p = s_f->payload;
    if (!may_take_photos()) return;
    if (!s_sure) { fail_store(ST_ERR_CLOSED); return; }
    if (s_f->len < 19 || (s_f->len != 19 + p[18] && s_f->len != 21 + p[18]) || rd32(p) != FRAME_BYTES || p[16] > 3) { fail(RSP_BAD_REQUEST, "bad upload header"); return; }
    if (!st_free(&g_store)) { fail(RSP_FULL, "frame is full"); return; }
    ticket_t t = { s_f->len == 21 + p[18] ? rd16(p + 19 + p[18]) : 0, rd32(p + 4), rd32(p + 12) };
    s_up.active = false;                         // whatever was running is over
    st_err_t e = ST_OK;
    uint32_t there = t.tx ? upload_look(t, &e) : 0;
    // Not sure: a new upload is none of the photos that are there. But its sender may only believe that it is new. It was told so before if END could not
    // answer, and as long as that is so, storing it now might be the second time.
    if (e && (e != ST_ERR_UNSURE || unsure(t))) { fail_store(e); return; }
    if (!s_up.buf) s_up.buf = malloc(FRAME_BYTES);
    if (!s_up.buf) { fail(RSP_STATE, "out of memory"); return; }
    if (there) g_store.begun = 0; else st_upload_begins(&g_store);
    s_up.active = true;
    s_up.got = 0;
    s_up.meta = (st_meta_t){ .crc = t.crc, .taken = rd32(p + 8), .added = t.added, .orientation = p[16], .flags = p[17], .tx = t.tx };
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

// tx u16 | crc u32 | added u32 -> id u32 | crc u32. May be repeated when its answer got lost, also after a restart and with no upload
// running: a photo that is already stored is found again and never stored twice. The three numbers must be those of the upload
// that is running, or nothing gets stored. Empty: only for an upload that began without a tx.
static void cmd_upload_end(void)
{
    const uint8_t *p = s_f->payload;
    if ((s_f->len && s_f->len != 10) || (s_f->len && !rd16(p))) { fail(RSP_BAD_REQUEST, "bad upload end"); return; }
    if (!s_sure) { fail_store(ST_ERR_CLOSED); return; }                  // whether it is there cannot be said now
    ticket_t t = { 0 };
    if (s_f->len) t = (ticket_t){ rd16(p), rd32(p + 2), rd32(p + 6) };
    uint32_t id = 0, crc = t.crc;
    st_err_t e = ST_OK;
    bool mine = s_up.active && (t.tx ? same(t, (ticket_t){ s_up.meta.tx, s_up.meta.crc, s_up.meta.added }) : !s_up.meta.tx);
    if (t.tx) {
        id = upload_look(t, &e);
        static unsigned next;
        if (e == ST_ERR_UNSURE && !unsure(t)) s_unsure[next++ % 4] = t;
        if (!e && unsure(t)) unsure(t)->tx = 0;                  // the doubt is over, whatever the answer is
        if (e) { fail_store(e); return; }
    }
    if (!id) {
        if (!s_up.active) { fail(RSP_STATE, "no upload running"); return; }
        if (!mine) { fail(RSP_STATE, "another upload is running"); return; }
        if (!may_change() || !may_take_photos()) return;
        if (s_up.got != FRAME_BYTES) { fail(RSP_STATE, "upload incomplete"); return; }
        if (crc32_update(0, s_up.buf, FRAME_BYTES) != s_up.meta.crc) { upload_drop(); fail(RSP_CRC, "picture arrived damaged"); return; }
        e = st_add(&g_store, &s_up.meta, s_up.buf, &id);
        crc = s_up.meta.crc;
    }
    if (mine) upload_drop();
    if (e) { fail_store(e); return; }
    wr32(s_out + 1, id);
    wr32(s_out + 5, crc);   // checked by reading the flash back
    reply(RSP_OK, 8);
}

// start u16 -> total u16 | start u16 | n u8 | n * (id u32, crc u32, taken u32, added u32, orientation u8, flags u8, title length u8, title)
static void cmd_list(void)
{
    if (s_f->len != 2) { fail(RSP_BAD_REQUEST, "bad list request"); return; }
    if (!s_sure) { fail_store(ST_ERR_CLOSED); return; }              // never an empty list, or one that may not last, instead of an error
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
    if (!s_sure) { fail_store(ST_ERR_CLOSED); return; }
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
    app_photos_changed();
    if (e) fail_store(e); else reply(RSP_OK, 0);
}

// Also the only way out when the list of photos is damaged beyond doubt, or cannot be read for whatever reason: nothing that is there is trusted then, and
// everything gets erased. A photo that is only half here is not going to be stored afterwards either.
static void cmd_clear(void)
{
    if (s_f->len != strlen(CLEAR_TOKEN) || memcmp(s_f->payload, CLEAR_TOKEN, s_f->len)) { fail(RSP_BAD_REQUEST, "confirmation missing"); return; }
    upload_drop();
    st_err_t e = s_sure ? st_clear(&g_store) : store_start_over();
    if (!e) store_keep_number(true);             // so that no older list counts ever again. If the settings do not take it now, what was asked for has been done all the same: main.c goes on trying
    app_photos_changed();
    if (e) fail_store(e); else reply(RSP_OK, 0);
}

// what u8 (0 = photo id, 1 = next, 2 = previous, 3 = info screen) | id u32
static void cmd_show(void)
{
    if (s_f->len != 5 || s_f->payload[0] > 3) { fail(RSP_BAD_REQUEST, "bad show request"); return; }
    uint32_t id = rd32(s_f->payload + 1);
    if (!s_sure && s_f->payload[0] != 3) { fail_store(ST_ERR_CLOSED); return; }
    switch (s_f->payload[0]) {
    case 0:
        if (st_index_of(&g_store, id) < 0) { fail(RSP_NOT_FOUND, "no such photo"); return; }
        app_show(id);
        break;
    case 1: app_step(1); break;
    case 2: app_step(-1); break;
    case 3: app_show_info(); break;
    }
    reply(RSP_OK, 0);
}

// Saving has failed. That does not mean that nothing has changed: g_settings is what is in force now, the old values, the new ones, or not known. The computer asks INFO.
static void not_confirmed(const char *what) { app_plan(false); fail(RSP_FLASH, what); }

// text lines "key=value"; all or nothing. Answer: like INFO.
static void cmd_settings(void)
{
    static char text[256];
    if (s_f->len >= sizeof text) { fail(RSP_BAD_REQUEST, "settings too long"); return; }
    if (!settings_loaded()) { fail(RSP_STATE, "the settings cannot be read"); return; }      // nor can one of them be changed
    memcpy(text, s_f->payload, s_f->len);
    text[s_f->len] = 0;
    const settings_t old = g_settings;
    char *save;
    for (char *line = strtok_r(text, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        char *eq = strchr(line, '=');
        if (eq) *eq = 0;
        if (!eq || !settings_set(line, eq + 1)) { g_settings = old; fail(RSP_BAD_REQUEST, "unknown setting or value"); return; }
    }
    if (memcmp(&old, &g_settings, sizeof old) && !settings_save()) { not_confirmed("not confirmed: the settings could not be saved"); return; }
    app_plan(false);
    cmd_info();
}

// UTC seconds u32 | minutes east of UTC i16 | then 1 to 8 times: UTC seconds of a daylight saving change u32 (0 = none) | minutes east after it i16
static void cmd_time(void)
{
    const uint8_t *p = s_f->payload;
    int n = (s_f->len - 6) / 6;
    if (s_f->len < 12 || s_f->len % 6 || n > TZ_CHANGES) { fail(RSP_BAD_REQUEST, "bad time"); return; }
    local_time_t z = { .offset_min = (int16_t)rd16(p + 4), .change_at = rd32(p + 6), .offset_after_min = (int16_t)rd16(p + 10) };
    for (int i = 1; i < n; i++) z.more[i - 1] = (tz_change_t){ .at = rd32(p + 6 + 6 * i), .offset_min = (int16_t)rd16(p + 10 + 6 * i) };
    if (rd32(p) < CLOCK_MIN_S || !local_time_ok(&z)) { fail(RSP_BAD_REQUEST, "bad time"); return; }
    int64_t drift = (int64_t)time(NULL) - rd32(p);
    settimeofday(&(struct timeval){ .tv_sec = rd32(p) }, NULL);
    bool saved = settings_loaded();
    if (saved && memcmp(&z, &g_settings.local, sizeof z)) { g_settings.local = z; saved = settings_save(); }
    app_plan(true);
    if (!saved) { not_confirmed("clock set, time zone not confirmed: it could not be saved"); return; }
    wr32(s_out + 1, (uint32_t)(int32_t)(drift > 0x7FFFFFFF ? 0x7FFFFFFF : drift < -0x7FFFFFFF ? -0x7FFFFFFF : drift));   // how far the clock was off
    reply(RSP_OK, 4);
}

static void cmd_settings_reset(void)
{
    if (s_f->len != strlen(RESET_TOKEN) || memcmp(s_f->payload, RESET_TOKEN, s_f->len)) { fail(RSP_BAD_REQUEST, "confirmation missing"); return; }
    if (app_drawing()) { fail(RSP_STATE, "picture change in progress"); return; }
    if (!settings_reset()) { not_confirmed("not confirmed: the settings could not be saved"); return; }
    app_plan(false);
    cmd_info();
}

// seconds u8: 1 to 60, 0 = let go. The way into the chip's loader, see app_hold
static void cmd_loader(void)
{
    if (s_f->len != 1 || s_f->payload[0] > 60) { fail(RSP_BAD_REQUEST, "bad loader request"); return; }
    if (!app_hold(s_f->payload[0])) { fail(RSP_STATE, app_drawing() ? "picture change in progress" : "still starting, try again in a few seconds"); return; }
    if (s_f->payload[0]) upload_drop();         // whoever sent half a photo has gone on to something else. Nothing of it is in the flash
    reply(RSP_OK, 0);
}

static void cmd_reboot(void)
{
    if (s_f->len != 1 || s_f->payload[0]) { fail(RSP_BAD_REQUEST, "bad reboot request"); return; }
    if (app_drawing()) { fail(RSP_STATE, "picture change in progress"); return; }
    guard_clear();
    reply(RSP_OK, 0);
    transport_flush();
    vTaskDelay(pdMS_TO_TICKS(50));
    esp_restart();
}

#ifdef PICPAK_BENCH
static bool s_acked;
static void bench_ack(void) { reply(RSP_OK, 0); transport_flush(); vTaskDelay(pdMS_TO_TICKS(30)); s_acked = true; }   // before something that never returns
#endif

void commands_handle(void *send, const proto_frame_t *f)
{
    esp_task_wdt_reset();                   // one command is a bounded piece of work, however many arrive at once
    s_send = (cmd_send_t)send;
    s_f = f;
    if (f->type & PROTO_RESPONSE) return;   // an echo, not a request
    if (f->version != PROTO_VERSION) { fail(RSP_VERSION, "other protocol version"); return; }
    const bool way_out = f->type == CMD_INFO || f->type == CMD_LOADER;       // always answered: what is needed to repair the frame
    if (app_safe_mode() && !way_out && f->type != CMD_REBOOT) { fail(RSP_SAFE_MODE, "safe mode: only info, loader and reboot"); return; }
    if (app_held() && !way_out && f->type != CMD_LIST && f->type != CMD_READ) { fail(RSP_STATE, "held for the loader"); return; }
    if (!only_reads(f->type)) {
        if (!may_change()) return;
        if (store_settle()) app_record();   // a drawing that is over goes first: a new order begins a new round, and that photo was on the screen before
    }
    s_sure = !app_safe_mode() && f->type != CMD_REBOOT && f->type != CMD_LOADER && (app_held() ? store_works() : store_settle());        // held: it was settled before, and nothing is written now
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
    case CMD_TIME:         cmd_time(); break;
    case CMD_SETTINGS_RESET: cmd_settings_reset(); break;
    case CMD_REBOOT:       cmd_reboot(); break;
    case CMD_LOADER:       cmd_loader(); break;
#ifdef PICPAK_BENCH
    case CMD_BENCH: {
        bool ok = false;
        s_len = 0;
        if (!bench_command(f, add, bench_ack, &ok)) fail(RSP_UNKNOWN, "unknown command");
        else if (!ok) fail(RSP_BAD_REQUEST, "bad test");
        else if (!s_acked) reply(RSP_OK, s_len);
        s_acked = false;
        break;
    }
#endif
    default: fail(RSP_UNKNOWN, "unknown command"); break;
    }
}
