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
#include "show_core.h"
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
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "app";
#define HEALTHY_MS    20000
#define SCRUB_MS      2000     // on battery: erase deleted photos for this long at most per wake-up (and finish the step begun)
#define RECORD_MS     12000    // on battery: so long for writing down how a picture change ended
#define AWAKE_MAX_MS  240000   // on battery: after the last sign of a person or a computer nothing keeps the frame awake longer

static bool s_safe;
static wake_t s_wake;
static show_t s_show;                            // what to draw next, see show_core.h
static bool s_confirmed;                         // this version is not, or no longer, on trial
static bool s_started;                           // the store's records about the screen have been looked at after the start
static RTC_DATA_ATTR bool s_planned;             // an automatic change is due; stays so while the photo memory cannot be read
static bool s_no_power;                          // the battery did not allow a change: no further try before the next sleep
static uint32_t s_over_ms;
static RTC_DATA_ATTR uint64_t s_due_us;          // next automatic change, 0 = off
static RTC_DATA_ATTR uint64_t s_retry_us;        // next try to get the screen or the photo memory in order, 0 = nothing to do
static RTC_DATA_ATTR uint8_t s_tries;            // waking periods in a row that ended without success
static RTC_DATA_ATTR bool s_locked;              // battery too low for picture changes
static RTC_DATA_ATTR bool s_stuck;               // something held the button down when the frame fell asleep
static RTC_DATA_ATTR uint32_t s_deferred;

static uint32_t up_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
static uint64_t wake_at(void) { return !s_retry_us || (s_due_us && s_due_us < s_retry_us) ? s_due_us : s_retry_us; }
static bool host_now(void) { return !bench_battery() && transport_host_present(); }

bool app_safe_mode(void) { return s_safe; }
uint32_t app_pending(void) { return s_show.running ? s_show.flight : show_pending(&s_show); }
bool app_drawing(void) { return s_show.running; }
int app_battery_mv(void) { return battery_mv(); }
bool app_battery_locked(void) { return s_locked; }
uint32_t app_deferred(void) { return s_deferred; }
bool app_update_confirmed(void) { return s_confirmed; }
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

void app_show(uint32_t id) { show_photo(&s_show, id); }
void app_show_info(void) { show_info(&s_show); }
void app_step(int n) { if (n > 0) show_next(&s_show, true); else show_back(&s_show); }
void app_photos_changed(void) { show_settle(&s_show); }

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

// Start drawing what is wanted. Called only while the panel is idle and the store works.
static void draw_wanted(bool host, bool *by_button)
{
    // On battery every refresh needs a voltage measured right now. A held button makes that impossible: wait for its release.
    int mv = app_battery_mv();
    if (!host) {
        mv = -1;
        for (int i = 0; i < 5 && mv < 0; i++) {
            if (input_button_down()) return;
            if (i) vTaskDelay(pdMS_TO_TICKS(100));
            mv = input_battery_now();
        }
    }
    if (!power_may_refresh(mv, host, g_store.glass.cut_off, &s_locked)) {
        s_deferred++;
        ESP_LOGW(TAG, "battery %d mV: picture change left out", mv);
        show_drop(&s_show);                      // if the screen needs a change it is still recorded, and tried again after some time
        s_no_power = true;
        if (*by_button) led_blink(3);
        *by_button = false;
        return;
    }
    uint8_t *f = display_buffer();
    uint32_t id;
    st_how_t how;
    switch (show_pick(&s_show, f, &id, &how)) {
    case PICK_WAIT: return;
    case PICK_LATER: show_later(&s_show, up_ms(), host); return;
    case PICK_NOTHING:
        if (*by_button) led_blink(1);
        *by_button = false;
        return;
    case PICK_DRAW: break;
    }
    if (id == SHOWN_INFO) draw_info(f);
    else if (id == SHOWN_WELCOME) draw_welcome(f);
    else {
        st_meta_t m;
        if (g_settings.battery_mark && mv >= 0 && mv < BATT_LOW_MV && !st_meta(&g_store, id, &m)) draw_battery_mark(f, m.orientation);
    }
    if (!show_begin(&s_show, id, how, up_ms(), host)) { ESP_LOGE(TAG, "photo memory takes no record: not drawing"); return; }
    ESP_LOGI(TAG, "drawing %lu", (unsigned long)id);
    s_deferred = 0;
    *by_button = false;
    display_start(!host);
}

// Once after the start, as soon as this version may change anything: how did the last picture change end?
static void look_back(void)
{
    if (!s_confirmed || !store_works()) return;
    if (!s_show.running && g_store.glass.draw == DRAW_RUNNING) {
        esp_reset_reason_t r = esp_reset_reason();
        bool power = r == ESP_RST_BROWNOUT || r == ESP_RST_POWERON, asked = r == ESP_RST_SW || r == ESP_RST_USB;
        if (st_draw_cut(&g_store, power ? CUT_POWER : asked ? CUT_RESTART : CUT_CRASH)) return;       // the store gets mounted again, then once more
    }
    show_settle(&s_show);
    s_started = true;
}

static void go_to_sleep(void)
{
    guard_healthy();
    for (uint32_t t = up_ms(); st_has_work(&g_store) && up_ms() - t < SCRUB_MS;) if (st_scrub_step(&g_store)) break;
    // Something is still wrong or unfinished: come back by itself, after 15 minutes, then more and more seldom.
    s_retry_us = 0;
    if (show_wants(&s_show) || g_store.to_scrub || !settings_loaded()) {
        s_retry_us = sleep_now_us() + show_retry_s(s_tries) * 1000000ull;
        if (s_tries < 255) s_tries++;
    } else s_tries = 0;
    s_due_us = bench_due(s_due_us);
    s_stuck = input_button_stuck();
    ESP_LOGI(TAG, "sleeping, next change in %ld s%s", (long)app_next_change_s(), s_retry_us ? ", next try before that" : "");
    sleep_enter(wake_at(), s_stuck);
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
    if (s_wake == WAKE_RELEASE) sleep_enter(wake_at(), false);
    if (s_wake == WAKE_TIMER && !bench_battery() && (!wake_at() || wake_at() > sleep_now_us() + 500000)) sleep_enter(wake_at(), s_stuck);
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
    show_init(&s_show, &g_store);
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
    } else if (s_wake == WAKE_TIMER && (bench_battery() || (s_due_us && s_due_us <= sleep_now_us() + 500000))) {
        s_planned = true;                        // otherwise it is a retry
        app_plan_change(false);
    }

    // On battery there is nothing to wait for: draw and sleep. Only while the data lines show that a computer is there does
    // the frame wait for it, a few seconds at most.
    bool may_wait = sleep_computer_likely(), seen = false, by_button = false;
    bool connect_press = s_wake == WAKE_BUTTON && may_wait;        // "plug in, press once" is meant for the computer
    uint32_t last_host = 0, press_ms = 0, looked = 0, last_person = 0;
    uint32_t tried = up_ms(), marked = tried - 5001;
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

        // A version on trial leaves the button's events in the queue until it is confirmed.
        bool asked = s_started || (s_confirmed && !store_works());
        button_event_t b = asked ? input_get(0) : BTN_NONE;
        if (b != BTN_NONE) { s_no_power = false; last_person = up_ms(); }
        if (b == BTN_SHORT) { presses++; press_ms = up_ms(); }
        else if (b == BTN_LONG && connect_press) { presses++; press_ms = up_ms(); }   // same purpose, just held longer
        else if (b == BTN_LONG) { show_back(&s_show); by_button = true; }
        else if (b == BTN_VERY_LONG) { show_info(&s_show); by_button = true; connect_press = false; }
        if (connect_press && !undecided && presses) {
            if (seen) presses--;                                   // it only connected the frame, the photo stays
            connect_press = false;
        }
        if (presses && !connect_press && up_ms() - press_ms > 500 && !input_button_down()) {   // several quick presses skip several photos
            if (!st_is_photo(g_store.glass.shown)) presses = 1;    // from the info page back to the photo, not further
            for (; presses; presses--) show_next(&s_show, true);
            by_button = true;
        }

        if (s_due_us && sleep_now_us() >= s_due_us) { s_planned = true; app_plan_change(false); }

        // The records, and what may be done with them
        if (!store_works()) store_recover();
        if (!settings_loaded() && up_ms() - tried > 5000) {
            tried = up_ms();
            settings_retry();
            if (settings_loaded()) app_plan_change(true);
        }
        health.store = store_works();
        health.settings = settings_ok();
        if (!s_confirmed) s_confirmed = guard_confirm_update(health, up_ms(), false);
        if (s_confirmed) store_allow(true);
        if (s_confirmed && up_ms() > HEALTHY_MS) guard_healthy();
        if (!s_started) look_back();
        bool ready = s_started && store_works();
        if (ready && settings_loaded() && g_store.shuffle != (g_settings.shuffle != 0)) { st_set_shuffle(&g_store, g_settings.shuffle); ready = store_works(); }
        if (ready && !g_store.first && !settings_store_used() && up_ms() - marked > 5000) { marked = up_ms(); settings_mark_store_used(); }
        if (ready && s_planned) { show_next(&s_show, false); s_planned = false; s_no_power = false; }

        // The end of a picture change counts when it is written down
        if (display_busy()) {
            if (!host && !waiting) display_low_power();
            s_over_ms = up_ms();
        } else if (s_show.running) {
            if (!s_show.over) show_ended(&s_show, display_result().ok);
            show_record(&s_show, up_ms(), host);
        }
        if (host) s_no_power = false;
        bool may_draw = ready && !s_show.running && !s_no_power && (host || s_show.failures < SHOW_TRIES);
        if (may_draw) show_settle(&s_show);
        if (may_draw && s_show.rq != RQ_NONE && !presses && !undecided && (int32_t)(up_ms() - s_show.not_before) >= 0) draw_wanted(host, &by_button);
        else if (ready && host && !s_show.running && st_has_work(&g_store)) st_scrub_step(&g_store);

        bool unrecorded = s_show.running && (display_busy() || up_ms() - s_over_ms < RECORD_MS);
        bool to_draw = may_draw && !s_no_power && s_show.rq != RQ_NONE;
        bool too_long = !display_busy() && up_ms() - (last_person > last_host ? last_person : last_host) > AWAKE_MAX_MS;
        bool quiet = asked ? input_idle() : !input_button_down();       // a press nobody has looked at yet is something to do
        if (!host && !waiting && (too_long || (!unrecorded && !to_draw && !presses && quiet))) {
            // Nothing else to do for a version on trial: decide now. It stays and goes on, or does not come back.
            if (!s_confirmed) s_confirmed = guard_confirm_update(health, up_ms(), true);
            else if (asked) go_to_sleep();
        }
    }
}
