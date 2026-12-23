// SPDX-License-Identifier: MIT
// PICPAK family firmware: shows photos received over USB. No radio code is linked.
#include "app.h"
#include "battery.h"
#include "bench.h"
#include "board.h"
#include "commands.h"
#include "display.h"
#include "draw.h"
#include "guard.h"
#include "imu.h"
#include "input.h"
#include "power_core.h"
#include "settings.h"
#include "sleep.h"
#include "store.h"
#include "transport.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "app";
#define CONFIRM_MS    500
#define HEALTHY_MS    20000
#define SCRUB_MS      2000     // on battery: erase deleted photos for this long at most per wake-up

static bool s_safe;
static wake_t s_wake;
static uint32_t s_pending;                       // what to draw next, 0 = nothing
static bool s_force;
static bool s_confirmed;                         // this version is not, or no longer, on trial
static RTC_DATA_ATTR uint64_t s_due_us;          // next automatic change, 0 = off
static RTC_DATA_ATTR uint16_t s_pos;             // place of the photo on screen, in case it gets deleted
static RTC_DATA_ATTR bool s_locked;              // battery too low for picture changes
static RTC_DATA_ATTR bool s_stuck;               // something held the button down when the frame fell asleep
static RTC_DATA_ATTR uint32_t s_deferred;

static uint32_t up_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
static bool is_photo(uint32_t id) { return id && id < SHOWN_WELCOME; }
static bool host_now(void) { return !bench_battery() && transport_host_present(); }

bool app_safe_mode(void) { return s_safe; }
uint32_t app_pending(void) { return s_pending; }
int app_battery_mv(void) { return battery_mv(); }
bool app_battery_locked(void) { return s_locked; }
uint32_t app_deferred(void) { return s_deferred; }
bool app_update_confirmed(void) { return s_confirmed; }
bool app_replacing(void) { return g_store.ready && is_photo(g_shown.shown_id) && st_index_of(&g_store, g_shown.shown_id) < 0; }
void app_set_due(uint32_t s) { if (s) s_due_us = sleep_now_us() + (uint64_t)s * 1000000; }
void app_sleep_now(uint32_t s) { app_set_due(s); sleep_enter(s_due_us, false); }

const char *app_wake_name(void)
{
    static const char *N[] = WAKE_NAMES;
    return N[s_wake];
}

int32_t app_next_change_s(void)
{
    if (!s_due_us) return -1;
    uint64_t now = sleep_now_us();
    return s_due_us > now ? (int32_t)((s_due_us - now) / 1000000) : 0;
}

// Nothing but the timer itself, new settings, a clock correction or a restart touches the plan: pressing the button or
// choosing a photo does not move the next automatic change.
void app_plan_change(bool fresh)
{
    s_due_us = next_change(sleep_now_us(), fresh ? 0 : s_due_us, g_settings.interval_s, g_settings.daily_min, time(NULL), &g_settings.local);
}

void app_show(uint32_t id, bool force) { s_pending = id; s_force = force; }

void app_step(int n)
{
    int count = g_store.count;
    if (!g_store.ready) return;                  // the photos are there, only unreadable just now: leave the screen alone
    if (!count) { app_show(SHOWN_WELCOME, false); return; }
    uint32_t base = is_photo(s_pending) ? s_pending : g_shown.last_photo;
    int pos = st_index_of(&g_store, base);
    if (pos < 0) pos = g_shown.last_photo ? s_pos - (n > 0) : (n > 0 ? -1 : 0);
    else if (!is_photo(g_shown.shown_id) && !s_pending && !display_busy()) n = 0;   // info screen: back to the photo
    if (n > 0 && g_settings.shuffle && count > 1) n = 1 + (int)(esp_random() % (unsigned)(count - 1));
    pos = ((pos + n) % count + count) % count;
    app_show(st_id_at(&g_store, pos), false);
}

// Also called at every start: a deleted photo must leave the screen even if the frame was reset, or the battery was too low,
// before the next one could be drawn.
void app_photos_changed(void)
{
    if (!g_store.ready) return;
    if (s_pending && is_photo(s_pending) && st_index_of(&g_store, s_pending) < 0) s_pending = 0;
    uint32_t on = g_shown.shown_id;
    if (!is_photo(on)) return;
    int pos = st_index_of(&g_store, on);
    if (pos >= 0) { s_pos = (uint16_t)pos; return; }
    // The photo on the screen is gone: put the one that took its place there.
    if (!g_store.count) { app_show(SHOWN_WELCOME, false); return; }
    if (!s_pending) app_show(st_id_at(&g_store, s_pos < g_store.count ? s_pos : 0), false);
}

// ---- screens ----

static void draw_welcome(uint8_t *f)
{
    draw_clear(f, COL_WHITE);
    draw_rect(f, 0, 0, EPD_W, 56, COL_RED);
    draw_text_center(f, 16, 3, COL_WHITE, "Hello!");
    draw_text_center(f, 86, 2, COL_BLACK, "No photos here yet.");
    draw_rect(f, 60, 118, 280, 4, COL_YELLOW);
    const char *L[] = { "1. Plug me into the computer.", "2. Press my button once.", "3. Open the photo page:", "   picpak.html in Chrome.",
                        "4. Drop your photos on it." };
    for (int i = 0; i < 5; i++) draw_text(f, 40, 138 + i * 26, 1, COL_BLACK, L[i]);
    draw_text_center(f, 276, 1, COL_BLACK, "No internet. No account. Photos stay here.");
}

static void draw_info(uint8_t *f)
{
    char t[64];
    uint8_t mac[6];
    esp_efuse_mac_get_default(mac);
    draw_clear(f, COL_WHITE);
    draw_rect(f, 0, 0, EPD_W, 44, COL_BLACK);
    char name[24];
    snprintf(name, sizeof name, "%.23s", g_settings.name[0] ? g_settings.name : "Photo frame");
    draw_text_center(f, 14, 2, COL_WHITE, name);
    int y = 62, mv = app_battery_mv();
    if (mv >= 0) snprintf(t, sizeof t, "Battery  %d%% (%d.%02d V)", batt_percent(mv), mv / 1000, mv % 1000 / 10);
    else snprintf(t, sizeof t, "Battery  unknown");
    draw_text(f, 24, y, 2, mv >= 0 && mv < BATT_LOW_MV ? COL_RED : COL_BLACK, t); y += 30;
    snprintf(t, sizeof t, "Photos   %u of %u", g_store.count, g_store.slots);
    draw_text(f, 24, y, 2, COL_BLACK, t); y += 30;
    uint32_t s = g_settings.interval_s;
    if (!s) snprintf(t, sizeof t, "Changes  by button");
    else if (s == DAILY_S && time(NULL) >= CLOCK_MIN_S) snprintf(t, sizeof t, "Changes  daily, %02u:%02u", g_settings.daily_min / 60, g_settings.daily_min % 60);
    else if (s == DAILY_S) snprintf(t, sizeof t, "Changes  once a day");
    else if (s == 3600) snprintf(t, sizeof t, "Changes  every hour");
    else snprintf(t, sizeof t, "Changes  every %u hours", (unsigned)(s / 3600));
    draw_text(f, 24, y, 2, COL_BLACK, t); y += 38;
    draw_rect(f, 24, y, EPD_W - 48, 3, COL_YELLOW); y += 16;
    draw_text(f, 24, y, 1, COL_BLACK, "Button:  short press = next photo"); y += 16;
    draw_text(f, 24, y, 1, COL_BLACK, "         hold 2 seconds = previous photo"); y += 16;
    draw_text(f, 24, y, 1, COL_BLACK, "         hold 5 seconds = this page"); y += 24;
    draw_text(f, 24, y, 1, COL_BLACK, "New photos: plug in USB, press the button,"); y += 16;
    draw_text(f, 24, y, 1, COL_BLACK, "         then open picpak.html"); y += 20;
    snprintf(t, sizeof t, "Software %s   %02X:%02X:%02X:%02X:%02X:%02X", esp_app_get_description()->version,
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    draw_text(f, 24, y, 1, COL_BLACK, t);
}

// Start drawing s_pending. Called only while the panel is idle. false = not yet, ask again.
static bool draw_pending(bool host, bool by_button)
{
    uint32_t id = s_pending;
    if (id == g_shown.shown_id && !s_force) {
        s_pending = 0;
        if (by_button) led_blink(1);
        return true;
    }
    // On battery every refresh needs a voltage measured right now. A held button makes that impossible: wait for its release.
    int mv = app_battery_mv();
    if (!host) {
        mv = -1;
        for (int i = 0; i < 5 && mv < 0; i++) {
            if (input_button_down()) return false;
            if (i) vTaskDelay(pdMS_TO_TICKS(100));
            mv = input_battery_now();
        }
    }
    s_pending = 0;
    if (!power_may_refresh(mv, host, g_shown.cut_off, &s_locked)) {
        s_deferred++;
        ESP_LOGW(TAG, "battery %d mV: picture change left out", mv);
        if (by_button) led_blink(3);
        return true;
    }
    s_deferred = 0;
    uint8_t *f = display_buffer();
    if (id == SHOWN_INFO) draw_info(f);
    else if (id == SHOWN_WELCOME) draw_welcome(f);
    else {
        int pos = st_index_of(&g_store, id), n = g_store.count;
        st_err_t e = ST_ERR_NOT_FOUND;
        for (int i = 0; pos >= 0 && i < n; i++) {   // skip damaged photos
            id = st_id_at(&g_store, (pos + i) % n);
            if (!(e = st_read_checked(&g_store, id, f))) break;
            ESP_LOGE(TAG, "photo %lu unreadable (%d)", (unsigned long)id, e);
        }
        if (e) return true;
        s_pos = (uint16_t)st_index_of(&g_store, id);
        st_meta_t m;
        if (g_settings.battery_mark && mv >= 0 && mv < BATT_LOW_MV && !st_meta(&g_store, id, &m)) draw_battery_mark(f, m.orientation);
    }
    ESP_LOGI(TAG, "drawing %lu", (unsigned long)id);
    display_start(id, !host);
    return true;
}

static void safe_mode(void)   // never returns; touches neither panel nor photo store
{
    uint32_t last_host = 0;
    bool seen = false;
    for (;;) {
        transport_poll(commands_handle, transport_send, pdMS_TO_TICKS(50));
        if (host_now()) { last_host = up_ms(); seen = true; }
        // The button gives the normal start another try.
        else if (!host_wait(sleep_usb_line_held(), seen, up_ms(), up_ms() - last_host)) sleep_enter(0, false);
    }
}

void app_main(void)
{
    sleep_init();
    s_wake = sleep_wake_reason();
    bench_boot(&s_wake);
    sleep_simulate(s_wake);
    // Nothing to do: a stuck button came free, or the timer fired early (after the clock was put right, or to look at a
    // stuck button). Sleep on.
    if (s_wake == WAKE_RELEASE) sleep_enter(s_due_us, false);
    if (s_wake == WAKE_TIMER && !bench_battery() && (!s_due_us || s_due_us > sleep_now_us() + 500000)) sleep_enter(s_due_us, s_stuck);
    settings_init();
    s_safe = guard_boot();
    health_t health = { .settings = settings_ok(), .usb = transport_init() };
#if BENCH && PICPAK_BENCH == 2
    esp_rom_printf("bench: a bad update, crashes before it is confirmed\n");
    vTaskDelay(pdMS_TO_TICKS(100));
    abort();
#endif
    ESP_LOGI(TAG, "PICPAK family firmware %s, start by %s", esp_app_get_description()->version, app_wake_name());
    if (s_safe) safe_mode();

    esp_task_wdt_add(NULL);
    health.store = store_init() == ST_OK;
    health.tasks = display_init() & input_init(s_wake == WAKE_BUTTON, s_stuck);
    if (!health.tasks || !health.usb) {          // cannot work at all: back to the previous version, or count it as a crash
        guard_confirm_update(health, up_ms(), true);
        abort();
    }

    if (s_wake == WAKE_RESET) {
        imu_state_t m = imu_power_down();
        sleep_info()->imu_id = m.id;
        sleep_info()->imu_off = m.off;
        app_plan_change(true);
        if (g_shown.refreshing) {   // the last refresh never finished: draw that picture again
            esp_reset_reason_t r = esp_reset_reason();
            g_shown.refreshing = 0;
            if ((r == ESP_RST_BROWNOUT || r == ESP_RST_POWERON) && g_shown.cut_off < 255) g_shown.cut_off++;
            s_pending = g_shown.shown_id;
            g_shown.shown_id = 0;
            shown_save();
        }
        if (!s_pending && !g_shown.shown_id) app_step(1);          // first start: first photo or the welcome screen
        if (g_store.ready && is_photo(s_pending) && st_index_of(&g_store, s_pending) < 0) { s_pending = 0; app_step(1); }
    } else if (s_wake == WAKE_TIMER) {
        app_step(1);
        app_plan_change(false);
    }
    app_photos_changed();

    // On battery there is nothing to wait for: draw and sleep. Only while the data lines show that a computer is there does
    // the frame wait for it, a few seconds at most.
    bool may_wait = sleep_computer_likely(), seen = false, by_button = false;
    bool connect_press = s_wake == WAKE_BUTTON && may_wait;        // "plug in, press once" is meant for the computer
    uint32_t last_host = 0, press_ms = 0, looked = 0;
    int presses = 0, not_held = may_wait ? 0 : 2;

    for (;;) {
        esp_task_wdt_reset();
        transport_poll(commands_handle, transport_send, pdMS_TO_TICKS(20));

        bool host = host_now();
        if (host) { last_host = up_ms(); seen = true; not_held = 0; }
        else if ((seen || may_wait) && up_ms() - looked >= 50) { looked = up_ms(); not_held = sleep_usb_line_held() ? 0 : not_held + 1; }
        bool waiting = !host && host_wait(not_held < 2, seen, up_ms(), up_ms() - last_host);
        // Battery mode light-sleeps during a refresh, which takes USB down: so first wait whether a computer shows up.
        bool undecided = waiting && !seen;

        button_event_t b = input_get(0);
        if (b == BTN_SHORT) { presses++; press_ms = up_ms(); }
        else if (b == BTN_LONG && connect_press) { presses++; press_ms = up_ms(); }   // same purpose, just held longer
        else if (b == BTN_LONG) { app_step(-1); by_button = true; }
        else if (b == BTN_VERY_LONG) { app_show(SHOWN_INFO, true); by_button = true; connect_press = false; }
        if (connect_press && !undecided && presses) {
            if (seen) presses--;                                   // it only connected the frame, the photo stays
            connect_press = false;
        }
        if (presses && !connect_press && up_ms() - press_ms > 500 && !input_button_down()) {   // several quick presses skip several photos
            while (presses) { app_step(1); presses--; if (!is_photo(g_shown.shown_id)) presses = 0; }
            by_button = true;
        }

        if (s_due_us && sleep_now_us() >= s_due_us) { app_step(1); app_plan_change(false); }

        if (!g_store.ready || g_store.suspect) {
            store_recover();
            if (g_store.ready) { app_photos_changed(); if (!g_shown.shown_id && !s_pending) app_step(1); }
        }
        health.store = g_store.ready && !g_store.suspect;
        health.settings = settings_ok();
        if (up_ms() > CONFIRM_MS) s_confirmed = guard_confirm_update(health, up_ms(), false);
        if (up_ms() > HEALTHY_MS) guard_healthy();

        if (s_pending && !display_busy() && !presses && !undecided && draw_pending(host, by_button)) by_button = false;
        if (s_confirmed && host && !display_busy() && (g_store.to_scrub || g_store.scrub_all)) st_scrub_step(&g_store);

        if (!host && !waiting && !display_busy() && !s_pending && !presses && !input_button_down()) {
            s_confirmed = guard_confirm_update(health, up_ms(), true);
            guard_healthy();
            for (uint32_t t = up_ms(); s_confirmed && (g_store.to_scrub || g_store.scrub_all) && up_ms() - t < SCRUB_MS;) if (st_scrub_step(&g_store)) break;
            s_due_us = bench_due(s_due_us);
            s_stuck = input_button_stuck();
            ESP_LOGI(TAG, "sleeping, next change in %ld s", (long)app_next_change_s());
            sleep_enter(s_due_us, s_stuck);
        }
    }
}
