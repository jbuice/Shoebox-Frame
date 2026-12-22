// SPDX-License-Identifier: MIT
// PICPAK family firmware: shows photos received over USB. No radio code is linked.
#include "app.h"
#include "battery.h"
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
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "app";
#define HOST_WAIT_MS  5000     // time a computer gets to recognise the frame after a start
#define HOST_LOST_MS  3000     // unplugged for this long = running on battery
#define CONFIRM_MS    1000
#define HEALTHY_MS    20000

static bool s_safe;
static wake_t s_wake;
static uint32_t s_pending;                       // what to draw next, 0 = nothing
static bool s_force;
static int s_fake_mv;                            // test only
static bool s_as_battery;                        // test only: behave as if no computer were connected
static RTC_DATA_ATTR uint64_t s_due_us;          // next automatic change, 0 = off
static RTC_DATA_ATTR uint16_t s_pos;             // place of the photo on screen, in case it gets deleted
static RTC_DATA_ATTR bool s_locked;              // battery too low for picture changes

static uint32_t up_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
static bool is_photo(uint32_t id) { return id && id < SHOWN_WELCOME; }
static bool host_now(void) { return !s_as_battery && transport_host_present(); }

bool app_safe_mode(void) { return s_safe; }
uint32_t app_pending(void) { return s_pending; }
int app_battery_mv(void) { return s_fake_mv ? s_fake_mv : battery_mv(); }
bool app_battery_locked(void) { return s_locked; }

const char *app_wake_name(void)
{
    static const char *N[] = { "reset", "button", "timer", "usb" };
    return N[s_wake];
}

int32_t app_next_change_s(void)
{
    if (!s_due_us) return -1;
    uint64_t now = sleep_now_us();
    return s_due_us > now ? (int32_t)((s_due_us - now) / 1000000) : 0;
}

void app_settings_changed(void)
{
    s_due_us = g_settings.interval_s ? sleep_now_us() + (uint64_t)g_settings.interval_s * 1000000 : 0;
}

void app_show(uint32_t id, bool force) { s_pending = id; s_force = force; }

void app_step(int n)
{
    int count = g_store.count;
    if (!count) { app_show(SHOWN_WELCOME, false); return; }
    uint32_t base = is_photo(s_pending) ? s_pending : g_shown.last_photo;
    int pos = st_index_of(&g_store, base);
    if (pos < 0) pos = g_shown.last_photo ? s_pos - (n > 0) : (n > 0 ? -1 : 0);
    else if (!is_photo(g_shown.shown_id) && !s_pending && !display_busy()) n = 0;   // info screen: back to the photo
    if (n > 0 && g_settings.shuffle && count > 1) n = 1 + (int)(esp_random() % (unsigned)(count - 1));
    pos = ((pos + n) % count + count) % count;
    app_show(st_id_at(&g_store, pos), false);
}

void app_photos_changed(void)
{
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
    const char *L[] = { "1. Plug me into the computer", "   with the USB cable.", "2. Open the photo page:", "   picpak.html in Chrome.",
                        "3. Drop your photos on it." };
    for (int i = 0; i < 5; i++) draw_text(f, 40, 138 + i * 26, 1, COL_BLACK, L[i]);
    draw_text_center(f, 276, 1, COL_BLACK, "No internet. No accounts. Your photos stay here.");
}

static void draw_info(uint8_t *f)
{
    char t[64];
    uint8_t mac[6];
    esp_efuse_mac_get_default(mac);
    draw_clear(f, COL_WHITE);
    draw_rect(f, 0, 0, EPD_W, 44, COL_BLACK);
    char name[25];
    snprintf(name, sizeof name, "%.24s", g_settings.name[0] ? g_settings.name : "Photo frame");
    draw_text_center(f, 14, 2, COL_WHITE, name);
    int y = 62, mv = app_battery_mv();
    if (mv >= 0) snprintf(t, sizeof t, "Battery  %d%% (%d.%02d V)", batt_percent(mv), mv / 1000, mv % 1000 / 10);
    else snprintf(t, sizeof t, "Battery  unknown");
    draw_text(f, 24, y, 2, mv >= 0 && mv < BATT_LOW_MV ? COL_RED : COL_BLACK, t); y += 30;
    snprintf(t, sizeof t, "Photos   %u of %u", g_store.count, g_store.slots);
    draw_text(f, 24, y, 2, COL_BLACK, t); y += 30;
    uint32_t s = g_settings.interval_s;
    if (!s) snprintf(t, sizeof t, "Changes  by button");
    else if (s % 86400 == 0) snprintf(t, sizeof t, "Changes  every %lu day%s", (unsigned long)(s / 86400), s == 86400 ? "" : "s");
    else if (s % 3600 == 0) snprintf(t, sizeof t, "Changes  every %lu h", (unsigned long)(s / 3600));
    else snprintf(t, sizeof t, "Changes  every %lu min", (unsigned long)(s / 60));
    draw_text(f, 24, y, 2, COL_BLACK, t); y += 38;
    draw_rect(f, 24, y, EPD_W - 48, 3, COL_YELLOW); y += 16;
    draw_text(f, 24, y, 1, COL_BLACK, "Button:  short press = next photo"); y += 16;
    draw_text(f, 24, y, 1, COL_BLACK, "         hold 2 seconds = previous photo"); y += 16;
    draw_text(f, 24, y, 1, COL_BLACK, "         hold 5 seconds = this page"); y += 24;
    draw_text(f, 24, y, 1, COL_BLACK, "To change photos: connect USB, open picpak.html"); y += 24;
    snprintf(t, sizeof t, "Software %s   %02X:%02X:%02X:%02X:%02X:%02X", esp_app_get_description()->version,
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    draw_text(f, 24, y, 1, COL_BLACK, t);
}

// Start drawing s_pending. Called only while the panel is idle.
static void draw_pending(bool host, bool by_button)
{
    uint32_t id = s_pending;
    s_pending = 0;
    if (id == g_shown.shown_id && !s_force) {
        if (by_button) led_blink(1);
        return;
    }
    if (!power_may_refresh(app_battery_mv(), host, g_shown.cut_off, &s_locked)) {
        ESP_LOGW(TAG, "battery %d mV too low to change the picture", app_battery_mv());
        if (by_button) led_blink(3);
        return;
    }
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
        if (e) return;
        s_pos = (uint16_t)st_index_of(&g_store, id);
        st_meta_t m;
        int mv = app_battery_mv();
        if (g_settings.battery_mark && mv >= 0 && mv < BATT_LOW_MV && !st_meta(&g_store, id, &m)) draw_battery_mark(f, m.orientation);
    }
    ESP_LOGI(TAG, "drawing %lu", (unsigned long)id);
    display_start(id, !host);
}

bool app_test(app_test_t what, uint32_t arg)
{
    switch (what) {
    case TEST_CRASH: abort();
    case TEST_HANG: for (;;) { }
    case TEST_SLEEP:
        if (arg) s_due_us = sleep_now_us() + (uint64_t)arg * 1000000;
        guard_healthy();
        sleep_enter(s_due_us);
    case TEST_BATTERY_CYCLE: s_as_battery = true; app_step(1); return true;
    case TEST_FAKE_MV: s_fake_mv = (int)arg; return true;
    }
    return false;
}

static void safe_mode(void)   // never returns; touches neither panel nor photo store
{
    uint32_t last_host = up_ms();
    for (;;) {
        transport_poll(commands_handle, transport_send, pdMS_TO_TICKS(50));
        if (transport_host_present()) last_host = up_ms();
        else if (up_ms() - last_host > 60000) sleep_plain(600);
    }
}

void app_main(void)
{
    settings_init();
    s_safe = guard_boot();
    s_wake = sleep_wake_reason();
    transport_init();
    ESP_LOGI(TAG, "PICPAK family firmware %s, start by %s", esp_app_get_description()->version, app_wake_name());
    if (s_safe) safe_mode();

    esp_task_wdt_add(NULL);
    store_init();
    display_init();
    input_init(s_wake == WAKE_BUTTON);

    if (s_wake == WAKE_RESET) {
        imu_power_down();
        app_settings_changed();
        if (g_shown.refreshing) {   // the last refresh never finished: draw that picture again
            esp_reset_reason_t r = esp_reset_reason();
            g_shown.refreshing = 0;
            if ((r == ESP_RST_BROWNOUT || r == ESP_RST_POWERON) && g_shown.cut_off < 255) g_shown.cut_off++;
            s_pending = g_shown.shown_id;
            g_shown.shown_id = 0;
            shown_save();
        }
        if (!s_pending && !g_shown.shown_id) app_step(1);          // first start: first photo or the welcome screen
        if (is_photo(s_pending) && st_index_of(&g_store, s_pending) < 0) { s_pending = 0; app_step(1); }
    } else if (s_wake == WAKE_TIMER) {
        app_step(1);
        app_settings_changed();
    }

    bool host_hint = s_wake != WAKE_RESET && sleep_info().lines == 0;
    bool may_wait = s_wake == WAKE_RESET || host_hint, seen = false, by_button = false;
    uint32_t last_host = up_ms(), press_ms = 0;
    int presses = 0;

    for (;;) {
        esp_task_wdt_reset();
        transport_poll(commands_handle, transport_send, pdMS_TO_TICKS(20));

        bool host = up_ms() > 100 && host_now();
        if (host) {
            last_host = up_ms();
            if (!seen) { seen = true; sleep_usb_result(true); }
        }

        button_event_t b = input_get(0);
        if (b == BTN_SHORT) { presses++; press_ms = up_ms(); }
        else if (b == BTN_LONG) { app_step(-1); by_button = true; }
        else if (b == BTN_VERY_LONG) { app_show(SHOWN_INFO, true); by_button = true; }
        if (presses && up_ms() - press_ms > 500 && !input_button_down()) {   // several quick presses skip several photos
            while (presses) { app_step(1); presses--; if (!is_photo(g_shown.shown_id)) presses = 0; }
            by_button = true;
        }

        if (s_due_us && sleep_now_us() >= s_due_us) { app_step(1); app_settings_changed(); }

        // Battery mode light-sleeps during a refresh, which takes USB down. So while a computer may still be about to
        // recognise the frame, wait for the outcome first.
        bool undecided = may_wait && !seen && !s_as_battery && up_ms() < HOST_WAIT_MS;
        if (s_pending && !display_busy() && !presses && !undecided) {
            if (by_button) app_settings_changed();   // a photo chosen by hand stays for the full interval
            draw_pending(host, by_button);
            by_button = false;
        }

        if (up_ms() > CONFIRM_MS) guard_confirm_update();
        if (up_ms() > HEALTHY_MS) guard_healthy();

        uint32_t grace = s_as_battery ? 0 : seen ? HOST_LOST_MS : may_wait ? HOST_WAIT_MS : 0;
        if (!host && up_ms() - last_host >= grace && !display_busy() && !s_pending && !presses && !input_button_down()) {
            if (!seen && host_hint) sleep_usb_result(false);
            guard_healthy();
            ESP_LOGI(TAG, "sleeping, next change in %ld s", (long)app_next_change_s());
            sleep_enter(s_due_us);
        }
    }
}
