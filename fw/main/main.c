// SPDX-License-Identifier: MIT
// PICPAK family firmware: shows photos received over USB. No radio code is linked.
#include "app.h"
#include "awake_core.h"
#include "battery.h"
#include "bench.h"
#include "board.h"
#include "commands.h"
#include "display.h"
#include "draw.h"
#include "guard.h"
#include "imu.h"
#include "input.h"
#include "kept_core.h"
#include "note.h"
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
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Not used, and so not in the program: the linker's map lists all names in alphabetical order, and this one shows check_no_radio.py that its end is not missing.
const char zzzz_end_of_the_map = 0;

static const char *TAG = "app";
#define SCRUB_MS 20000          // on battery: erase deleted photos for this long at most per waking period, about 0.3 s each
#define CALM_MS  10000          // the loader has been asked for in the middle of something: so long nothing new begins, and the next question finds the frame idle
_Static_assert(GUARD_PROOF_MS >= DISPLAY_MAX_MS + 15000, "the panel's watch and the task watchdog must have ended whatever hangs");
_Static_assert(AWAKE_END_MS >= AWAKE_MOST_MS + DISPLAY_MAX_MS + AWAKE_RECORD_MS + 20000, "the watchdog ends only what this program does not end itself; 20: the panel's way to sleep, and the clocks");

static bool s_safe;
static wake_t s_wake;
static show_t s_show;            // what to draw next, see show_core.h
static bool s_confirmed;         // this version is not, or no longer, on trial
static bool s_started;           // the store's records about the screen have been looked at after the start
static bool s_wanted;            // a person or a command wants something drawn: that is done once, also when nothing is drawn by itself any more
static uint32_t s_over_ms;       // when the last drawing had ended
static int64_t s_held_us, s_calm_us;     // until then the frame is held for the loader; until then nothing new begins. In 64 bits: at a computer it runs for months, and what is over must not come again
#define PLAN_MAGIC 0x504C4E39u
typedef struct { plan_t plan; show_keep_t show; } kept_t;
static RTC_NOINIT_ATTR uint64_t KK[KEPT_TWICE(kept_t)];
static kept_t K;                 // what is in there
static plan_t P;                 // the plan in use
static bool s_planned;           // it is the one from before this start

static uint32_t up_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
static bool host_now(void) { return !bench_battery() && transport_host_present(); }
static bool ahead(int64_t us) { return us > esp_timer_get_time(); }

static void plan_write(void)
{
    K.plan = P;
    if (s_show.st) show_keep(&s_show, &K.show);  // before that nothing is known but what is there already
    kept_put(KK, PLAN_MAGIC, guard_app(), &K, sizeof K);
}
static void plan_keep(void)
{
    uint64_t now = sleep_now_us();
    P.allow_ms = host_now() ? ALLOW_MOST_MS : allow_after_waking(P.allow_ms, now - P.seen_us);
    P.seen_us = now - (now - P.seen_us) % 1000;  // what is left of a millisecond counts the next time
    plan_write();
}
// It comes right after sleep_init, and for the same reason: nothing that may end this start changes what was before it. false: the next change has to be planned anew
static bool plan_recall(void)
{
    const uint64_t now = sleep_now_us(), slept = sleep_slept_us();
    const bool power_on = esp_reset_reason() == ESP_RST_POWERON;
    bool ok = !power_on && kept_get(KK, PLAN_MAGIC, guard_ran_last(), &K, sizeof K);
    if (!ok) memset(&K, 0, sizeof K);
    P = K.plan;
    if (ok && !sleep_remembers()) ok = plan_check(&P, now);          // how much of the time was sleep nobody knows then: it is neither taken nor given
    if (ok) { plan_settle(&P, now, slept, sleep_wake_reason() == WAKE_TIMER); ok = plan_check(&P, now); }
    if (!ok) P = plan_unknown(now, slept, power_on);
    plan_write();
    return ok;
}

bool app_safe_mode(void) { return s_safe; }
bool app_drawing(void) { return s_show.running; }
int app_battery_mv(void) { return battery_mv(); }
bool app_battery_locked(void) { return P.locked; }
uint32_t app_deferred(void) { return P.deferred; }
bool app_update_confirmed(void) { return s_confirmed; }
void app_set_due(uint32_t s) { if (s) { P.due_us = sleep_now_us() + (uint64_t)s * 1000000; P.day = 0; } }

uint32_t app_pending(void)
{
    if (s_show.running) return s_show.flight;
    return !s_wanted && show_gave_up(&s_show) ? 0 : show_pending(&s_show);      // given up: it is not going to happen by itself
}

void app_sleep_now(uint32_t s)
{
    app_set_due(s);
    P.wake_us = P.due_us;
    plan_keep();
    sleep_enter(P.wake_us, ON_PRESS, true);
    abort();
}

const char *app_wake_name(void)
{
    static const char *N[] = WAKE_NAMES;
    return N[s_wake];
}

static int32_t seconds_to(uint64_t us) { const uint64_t now = sleep_now_us(); return !us ? -1 : us > now ? (int32_t)((us - now) / 1000000) : 0; }
int32_t app_next_change_s(void) { return seconds_to(P.due_us); }
int32_t app_again_s(void) { return s_safe ? seconds_to(P.again_us) : -1; }        // (a start that is not in safe mode is such a try itself, or there is no row)
// A drawing that began before this start, and nobody has looked yet how it ended (look_back; a computer can ask before that, and a version on trial does not look): then nobody knows what is on the screen
uint32_t app_shown(void) { return g_store.glass.draw == DRAW_RUNNING && !s_show.running ? 0 : g_store.glass.shown; }

// Nothing but the timer itself, other settings, a clock correction or a power failure touches the plan: pressing the button, choosing a photo or a restart does not move the next
// automatic change. While nobody knows the settings nothing is planned by them: what was planned before stays, and when that has come the next one has to wait for them.
static void plan(plan_why_t why)
{
    const uint64_t now = sleep_now_us();
    const bool known = settings_loaded();
    if (!known && why != PLAN_NEXT) return;
    if (why != PLAN_CLOCK) P.made_us = why == PLAN_NEXT ? (int64_t)now : 0;
    if (known) P.due_us = next_change(why, now, P.due_us, P.made_us, &P.day, g_settings.interval_s, g_settings.daily_min, time(NULL), &g_settings.local);
    else P.due_us = P.day = 0;
    P.every = known ? g_settings.interval_s : PLAN_OPEN;
    P.daily_min = g_settings.daily_min;
}
void app_plan(bool clock)
{
    if (!settings_loaded()) { if (clock) P.every = PLAN_OPEN; return; }     // it will have to follow the new time as soon as they are known
    if (P.every != PLAN_OPEN && (P.every != g_settings.interval_s || P.daily_min != g_settings.daily_min)) plan(PLAN_NEW);
    else if (P.every == PLAN_OPEN || (clock && P.every == DAILY_S)) plan(PLAN_CLOCK);       // the change that was made last still counts
}

uint32_t app_held(void) { return ahead(s_held_us) ? (uint32_t)((s_held_us - esp_timer_get_time() + 999999) / 1000000) : 0; }
bool app_hold(uint32_t s)
{
    s_held_us = s_calm_us = 0;
    if (!s) return true;
    s_calm_us = esp_timer_get_time() + CALM_MS * 1000ll;
    // A record that cannot be written does not keep anybody from repairing the frame. A drawing does, always; and a version on trial has to decide first whether it stays
    if (display_busy() || (s_show.running && up_ms() - s_over_ms < AWAKE_RECORD_MS) || !(s_safe || s_confirmed)) return false;
    if (!s_safe && store_settle() && st_checkpoint(&g_store)) ESP_LOGE(TAG, "what has been erased cannot be written down");
    epd_rest();                                      // if the panel does not answer it is held in reset, that is off, too
    s_calm_us = 0;
    s_held_us = esp_timer_get_time() + s * 1000000ll;
    return true;
}

void app_show(uint32_t id) { show_photo(&s_show, id); s_wanted = true; }
void app_show_info(void) { show_info(&s_show); s_wanted = true; }
void app_step(int n) { if (n > 0) show_next(&s_show, true); else show_back(&s_show); s_wanted = true; }
void app_photos_changed(void) { show_settle(&s_show); }

// The end of a picture change counts when it is written down
// A drawing from before the start whose end nobody could write down any more. If the panel had finished it (display.c remembers that) it counts, or the photo would come once more
static void recall_end(void)
{
    const st_glass_t *g = &g_store.glass;
    if (!s_show.running && s_confirmed && store_works() && g->draw == DRAW_RUNNING && display_complete(g->no))
        show_kept(&s_show, &(show_keep_t){ .missed = s_show.missed, .drawn = g->flight, .no = g->no, .ok = true });
}
void app_record(void)
{
    recall_end();
    if (!s_show.running || !s_confirmed || display_busy()) return;       // (one from before the start can be left, and a version on trial does not write)
    if (!s_show.over) show_ended(&s_show, display_result().ok);
    if (show_record(&s_show, up_ms(), host_now())) guard_drawing(false);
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

// Instead of a photo that is due and cannot be read. The round waits for it (DESIGN.md, section 6), so the owner has to know which one it is
static void draw_notice(uint8_t *f)
{
    char t[64];
    const uint32_t id = st_blocked(&g_store);
    const int pos = id ? st_index_of(&g_store, id) : -1;
    draw_clear(f, COL_WHITE);
    draw_rect(f, 0, 0, EPD_W, 50, COL_YELLOW);
    if (pos >= 0) snprintf(t, sizeof t, "Photo %d of %u", pos + 1, g_store.count);
    else snprintf(t, sizeof t, "One photo");
    draw_text_center(f, 19, 2, COL_BLACK, t);
    draw_text_center(f, 70, 2, COL_BLACK, "The next photo cannot");
    draw_text_center(f, 92, 2, COL_BLACK, "be read right now.");
    draw_text_center(f, 124, 1, COL_BLACK, "The other photos are safe.");
    draw_rect(f, 60, 144, 280, 4, COL_YELLOW);
    const char *L[] = { "1. Plug me into the computer.", "2. Press my button once.", "3. Open the photo page." };
    for (int i = 0; i < 3; i++) draw_text(f, 40, 162 + i * 22, 1, COL_BLACK, L[i]);
    if (pos >= 0) snprintf(t, sizeof t, "4. Delete photo %d, or send it again.", pos + 1);
    else snprintf(t, sizeof t, "4. Delete that photo, or send it again.");
    draw_text(f, 40, 228, 1, COL_BLACK, t);
    draw_text_center(f, 262, 1, COL_BLACK, "I go on trying. If it can be read again,");
    draw_text_center(f, 276, 1, COL_BLACK, "the pictures go on by themselves.");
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
    const uint32_t s = g_settings.interval_s;
    if (!settings_loaded()) snprintf(t, sizeof t, "Settings unreadable");
    else if (!s) snprintf(t, sizeof t, "Changes  by button");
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
    if (!power_may_refresh(mv, host, g_store.glass.cut_off, &P.locked)) {
        P.deferred++;
        ESP_LOGW(TAG, "battery %d mV: picture change left out", mv);
        show_drop(&s_show);                      // if the screen needs a change it is still recorded, and tried again after some time
        P.planned = false;
        P.enough = true;
        if (*by_button) led_blink(3);
        *by_button = false;
        return;
    }
    uint8_t *f = display_buffer();
    uint32_t id;
    st_how_t how;
    switch (show_pick(&s_show, f, &id, &how)) {
    case PICK_WAIT: return;
    case PICK_LATER:
        // Not one of the photos left in this round can be read just now. The change stays due, for the next waking period.
        if (host) { show_later(&s_show, up_ms(), true); return; }
        P.planned = true;
        s_wanted = false;
        P.enough = true;
        if (*by_button) led_blink(2);            // noticed, but there is nothing to show
        *by_button = false;
        return;
    case PICK_NOTHING:
        P.planned = false;
        if (*by_button) led_blink(1);
        *by_button = false;
        return;
    case PICK_DRAW: break;
    }
    if (id == SHOWN_INFO) draw_info(f);
    else if (id == SHOWN_WELCOME) draw_welcome(f);
    else if (id == SHOWN_NOTICE) draw_notice(f);
    else {
        st_meta_t m;
        if (g_settings.battery_mark && mv >= 0 && mv < BATT_LOW_MV && !st_meta(&g_store, id, &m)) draw_battery_mark(f, m.orientation);
    }
    if (!show_begin(&s_show, id, how, up_ms(), host)) { ESP_LOGE(TAG, "photo memory takes no record: not drawing"); return; }
    guard_drawing(true);
    ESP_LOGI(TAG, "drawing %lu", (unsigned long)id);
    P.deferred = 0;
    P.planned = s_wanted = *by_button = false;   // from here on the photo memory's record brings it back if it does not succeed
    display_start(g_store.glass.no, !host);
}

// Once after the start, as soon as this version may change anything: how did the last picture change end?
static void look_back(void)
{
    if (!s_confirmed || !store_works()) return;
    recall_end();
    if (!s_show.running && g_store.glass.draw == DRAW_RUNNING) {
        st_cut_t why = CUT_CRASH;
        switch (guard_ended()) {
        case ESP_RST_BROWNOUT: case ESP_RST_POWERON: why = CUT_POWER; break;
        case ESP_RST_SW: case ESP_RST_USB: case ESP_RST_DEEPSLEEP: why = CUT_RESTART; break;     // DEEPSLEEP: it had ended, only the record was missing. The same in the last resort, where the watchdog is the alarm clock:
        default: if (sleep_was_last_resort()) why = CUT_RESTART;
        }
        if (st_draw_cut(&g_store, why)) return;  // the store gets mounted again, then once more
        if (why != CUT_RESTART) P.enough = true; // on battery not a second time in a row: a panel or a battery that cannot do it would never let the frame sleep
    }
    show_settle(&s_show);
    s_started = true;
}

// Erases photos that have been deleted. Not with a battery that is nearly empty or cannot be measured, and a press goes first.
static void erase_some(void)
{
    if (!st_has_work(&g_store) || input_battery_now() < BATT_CRITICAL_MV) return;
    for (uint32_t t = up_ms(); st_has_work(&g_store) && input_idle() && up_ms() - t < bench_scrub_ms(SCRUB_MS);) {
        esp_task_wdt_reset();
        vTaskDelay(1);                           // the idle task has a watchdog as well
        if (st_scrub_step(&g_store)) break;
    }
    if (st_checkpoint(&g_store)) ESP_LOGE(TAG, "what has been erased cannot be written down");
}

// Returns only if the button was pressed meanwhile.
static void go_to_sleep(bool over)
{
    uint16_t before = g_store.to_scrub;
    if (!over) {
        erase_some();
        if (!input_idle()) return;
    }
    esp_task_wdt_reset();
    epd_rest();                                  // before anything is counted: if this restarts the chip, the retry is still the same one
    if (!over && !input_idle()) return;          // a panel that does not answer has taken two seconds for that
    const st_glass_t *g = &g_store.glass;
    unfinished_t u = { .unread = settings_photos() != PHOTOS_IN_USE || !store_works(), .screen = show_wants(&s_show) || P.planned, .failed = g->draw != DRAW_IDLE,
                       .stuck = g->stuck, .cut_off = g->cut_off, .erase = g_store.to_scrub, .progress = g_store.to_scrub < before, .tries = P.tries };
    comeback_t c = come_back(&u);
    P.tries = c.tries;
    const uint64_t now = sleep_now_us();
    P.wake_us = wake_time(now, P.due_us, c);
    P.draw_us = draw_again(P.draw_us, now, g->stuck);
    if (P.draw_us && (!P.wake_us || P.draw_us < P.wake_us)) P.wake_us = P.draw_us;
    bench_sleep(&P.due_us, &P.wake_us);
    P.stuck = input_button_stuck();
    ESP_LOGI(TAG, "sleeping, next change in %ld s, next try in %lu s", (long)app_next_change_s(), (unsigned long)c.retry_s);
    plan_keep();
    sleep_enter(P.wake_us, P.stuck ? ON_RELEASE : ON_PRESS, true);
}

// After a row of crashes (awake_core.h). Nothing but the next normal start is planned then, by the timer or, at once, by the button
static bool hopeless(void)       // not even safe mode works. A computer might repair it, so with one it gets more tries; but not if there was no word from it for as long as the last watchdog waits
{
    const int n = guard_count();
    return n >= GUARD_DEAD && (n >= GUARD_DEAD_USB || esp_reset_reason() == ESP_RST_WDT || !sleep_computer_likely());
}
static void __attribute__((noreturn)) rest(button_wakes_t by)
{
    guard_rest();                                                    // from here on a crash is one on the way to rest
    row_look(&P, sleep_now_us(), guard_count(), s_planned);
    P.wake_us = bench_battery() ? 0 : P.again_us;                    // (on the bench a finger brings it back, see bench_last_chance)
    // Whoever still holds the button after a crash has pressed it before that. One press, one try: its release is not another one
    if (by == ON_PRESS && s_wake == WAKE_RESET && input_look()) by = ON_RELEASE;
    P.stuck = by == ON_RELEASE;
    plan_keep();
    // Every sleep sends the panel to sleep first. If the supply breaks down each time that happens, the panel has to be left alone, or this never ends. The same if nobody can count how often
    if (guard_rest_fails()) epd_leave_alone(true);
    sleep_enter(P.wake_us, by, false);
}

static void safe_mode(void)   // never returns; does not touch the photo store, and the panel only to switch it off
{
    awake_t a = { 0 };
    bool seen = false;
    row_look(&P, sleep_now_us(), guard_count(), s_planned);
    for (;;) {
        esp_task_wdt_reset();
        plan_keep();
        a.now = up_ms();
        a.here = host_now();
        if (a.here) { a.host = a.now; seen = true; sleep_watch_again(); }
        a.expected = !a.here && host_wait(sleep_usb_line_held(), seen, a.now, a.now - a.host);
        if (awake_why(&a) == SLEEP_NOW) rest(ON_PRESS);
        transport_poll(commands_handle, transport_send, pdMS_TO_TICKS(50));
    }
}

// On trial: the installer's note says what the version before had, and this one has to find it, or something newer (DESIGN.md, section 4). A first installation has no list of photos yet
static bool store_as_noted(void)
{
    const note_t *n = note_get();
    return n && (store_works() ? g_store.index_seq >= n->records : n->kind == NOTE_FIRST && store_is_new());
}

// Not the usual answer to a press: something is wrong. Once in each start
static void five_flashes(void) { static bool done; if (!done) input_flash(5); done = true; }

void app_main(void)
{
    const wake_t rested = guard_begin();         // first of all this start is counted. After a row of them that have come to nothing it goes on only if the button or the timer has ended the rest after that
    if (rested == WAKE_BUTTON) five_flashes();
    sleep_watch(LOADER_MS);                      // whatever happens from here on, this waking period has an end
    sleep_init();                                // then, before anything can fail or take long, the account of the time before it: the sleep, ...
    sleep_watch(bench_limit(AWAKE_END_MS));      // (from now on it is written down how long the watchdog waits)
    s_planned = plan_recall();                   // ... the plan and the allowance
    esp_task_wdt_add(NULL);                      // and nothing keeps the chip busy for more than 15 seconds without ending this start
    epd_start();
    guard_early();
    s_wake = sleep_wake_reason();
    bench_boot(&s_wake);
    sleep_simulate(s_wake);
    const uint64_t now = sleep_now_us();
    if (!guard_count() && guard_remembers() && P.again_us) { row_over(&P); plan_write(); }      // at once, like the count: or a crash in this start would begin the next row with the pause that the last one had come to
    row_look(&P, now, guard_count(), s_planned);
    const bool gave_up = guard_count() >= GUARD_LIMIT;       // a row of crashes: see rest
    if (gave_up) P.wake_us = P.again_us;
    // Nothing to do: a stuck button came free, the timer fired early (after the clock was put right, or to look at a stuck button), or the button
    // has been pressed far too often. Sleep on. (Not after the rest that guard_begin has made: its timer knows nothing of the plan, and maybe there is none yet)
    const bool likely = sleep_computer_likely();
    bool early = s_wake == WAKE_TIMER && rested == WAKE_RESET && (!bench_battery() || sleep_was_last_resort()) && (!P.wake_us || P.wake_us > now + WAKE_EARLY_US), looked = false;
    if (s_wake == WAKE_RELEASE || (early && P.stuck && !input_look())) P.stuck = false;
    // But if the button could not wake it, or is held down for good, nothing else ever tells it that somebody is there
    if (early && sleep_was_deaf() && !P.stuck && input_look()) { s_wake = WAKE_BUTTON; looked = true; }
    // A computer that may be there gets its seconds, or a frame that does not hear its button could not be connected. But not each minute: in the last resort there has to be a finger on the button
    if ((likely && !sleep_was_last_resort()) || looked) early = false;
    // The same with the allowance used up, now and then; also after a rest, in which nobody has heard the button, and after a reset, for which nobody has pressed it: maybe an installer has made that and looks for the frame
    const bool little = P.allow_ms < ALLOW_NEED_MS, spent = little && s_wake == WAKE_BUTTON, chance = (little || s_wake == WAKE_RELEASE) && likely && may_wait_for_it(now, P.waited_us);
    const bool too_much = spent && !chance, sleep_on = (s_wake == WAKE_RELEASE && !chance) || early || too_much;
    if (chance) P.waited_us = now;
    if (too_much) input_flash(1);
    if (gave_up && s_wake == WAKE_BUTTON && !too_much) {
        five_flashes();
        guard_try(true);
    } else if (gave_up && s_wake == WAKE_TIMER && (rested == WAKE_TIMER || row_due(&P, now))) {       // the rest of guard_begin was such a pause, too
        row_try(&P, now);                        // counted before it begins
        plan_keep();
        guard_try(false);
    } else if (gave_up ? sleep_on || hopeless() : sleep_on && s_planned) {
        if (!epd_waits()) epd_leave_alone(false);          // the last waking period has tried to send it to sleep. If it does not answer that takes two seconds, and a bad contact comes here all the time
        const button_wakes_t by = too_much ? AFTER_REST : P.stuck ? ON_RELEASE : ON_PRESS;
        if (gave_up) rest(by);
        plan_keep();
        sleep_enter(P.wake_us, by, sleep_in_order());
    }
    if (guard_settings()) settings_init();
    s_safe = guard_boot();
    if (s_safe && hopeless()) rest(ON_PRESS);    // (only the settings knew that)
    health_t health = { .settings = settings_loaded(), .usb = transport_init() };
#if BENCH && PICPAK_BENCH == 2
    esp_rom_printf("bench: a bad update, crashes before it is confirmed\n");
    vTaskDelay(pdMS_TO_TICKS(100));
    abort();
#endif
    ESP_LOGI(TAG, "PICPAK family firmware %s, start by %s", esp_app_get_description()->version, app_wake_name());
    show_init(&s_show, &g_store);
    show_kept(&s_show, &K.show);                 // maybe a drawing had ended, and nobody could write that down
    s_show.once = P.draw_us && now + WAKE_EARLY_US >= P.draw_us;
    if (s_safe) safe_mode();

    store_init();
    health.tasks = display_init() & input_init(s_wake == WAKE_BUTTON, P.stuck, looked || sleep_was_last_resort());
    if (!health.tasks || !health.usb) {          // cannot work at all: back to the previous version, or count it as a crash
        guard_give_up(health);
    }

    // The original software may have left it running. If it does not take the order it gets it again with every start.
    if (s_wake == WAKE_RESET || !sleep_info()->imu_off) {
        imu_state_t m = imu_power_down();
        sleep_info()->imu_id = m.id;
        sleep_info()->imu_off = m.off;
    }
    bool due = s_wake == WAKE_TIMER && (bench_battery() || (P.due_us && P.due_us <= sleep_now_us() + WAKE_EARLY_US));      // otherwise it is a retry
    if (due) { P.planned = true; plan(PLAN_NEXT); }
    app_plan(false);

    // On battery there is nothing to wait for: draw and sleep. Only while the data lines show that a computer is there does
    // the frame wait for it, a few seconds at most.
    bool may_wait = likely, seen = false, there = false, by_button = false, pressed = s_wake == WAKE_BUTTON;
    bool connect_press = s_wake == WAKE_BUTTON && may_wait;        // "plug in, press once" is meant for the computer
    uint32_t wait_from = 0, last_host = 0, press_ms = 0, line_ms = 0, last_press = 0;
    uint32_t tried = up_ms(), begun = tried - 5001, planned_at = tried;
    int presses = 0, not_held = may_wait ? 0 : 2;

    for (;;) {
        esp_task_wdt_reset();
        plan_keep();
        bool host = host_now();
        if (host) { last_host = up_ms(); seen = there = true; not_held = 0; P.enough = false; sleep_watch_again(); }
        else if ((seen || may_wait) && up_ms() - line_ms >= 50) { line_ms = up_ms(); not_held = sleep_usb_line_held() ? 0 : not_held + 1; }
        bool waiting = !host && host_wait(not_held < 2, seen, up_ms() - wait_from, up_ms() - last_host);
        // Battery mode light-sleeps during a refresh, which takes USB down: so first wait whether a computer shows up.
        bool undecided = waiting && !seen;
        // The computer has gone. Whatever was put off because it was there is done now, once, or left to the timer
        if (there && !host && !waiting) { there = false; s_held_us = s_calm_us = 0; show_unplugged(&s_show, up_ms()); }
        // USB is read only while a computer is there or may be. Otherwise the loop runs on only for the reasons in awake_core.h.
        if (host || waiting) transport_poll(commands_handle, transport_send, pdMS_TO_TICKS(20));
        else vTaskDelay(pdMS_TO_TICKS(20));
        if (app_held()) continue;                    // nothing below here happens then: button and timer have to wait

        // The cable may have been plugged in while the frame was changing its picture on battery. Then the next press does not wake it, but it means the same
        bool was_pressed = pressed;
        pressed = !input_idle();
        if (pressed && !was_pressed && !host && !waiting && sleep_usb_line_held()) {
            wait_from = up_ms(); not_held = 0; seen = false;
            may_wait = connect_press = waiting = undecided = true;
        }
        // The button's events stay in the queue until this version is confirmed, and until it is clear whether there is a computer.
        bool listening = s_started || (s_confirmed && !store_works());
        button_event_t b = listening && !undecided ? input_get(0) : BTN_NONE;
        if (b != BTN_NONE) {
            last_press = up_ms();
            if (connect_press && seen && b != BTN_VERY_LONG) b = BTN_NONE;       // it only connected the frame, the photo stays
            connect_press = false;
        } else if (!undecided && !pressed) connect_press = false;
        if (b == BTN_SHORT) { presses++; press_ms = up_ms(); }
        else if (b == BTN_LONG) { app_step(-1); by_button = true; }
        else if (b == BTN_VERY_LONG) { app_show_info(); by_button = true; }
        if (presses && up_ms() - press_ms > 500 && !input_button_down()) {       // several quick presses skip several photos
            if (!st_is_photo(g_store.glass.shown)) presses = 1;    // from the info page back to the photo, not further
            for (; presses; presses--) app_step(1);
            by_button = true;
        }

        // The records, and what may be done with them
        if (!store_works()) store_recover();
        if (!settings_loaded() && up_ms() - tried > 5000) { tried = up_ms(); settings_retry(); }
        if (!s_confirmed) {
            health.store = store_as_noted();
            health.settings = settings_loaded();
            s_confirmed = guard_confirm_update(health, up_ms());
        }
        if (s_confirmed) { guard_adopt(); store_allow(true); }
        // No list of photos has ever been begun on this frame: the installer has written that down. No photo is taken before the settings say something else (DESIGN.md, section 5)
        if (s_confirmed && up_ms() - begun > 5000) {
            begun = up_ms();
            if (settings_photos() == PHOTOS_NONE_YET && (store_works() || (store_is_new() && store_begin() == ST_OK))) settings_photos_begun();
            store_keep_number(false);
        }
        if (s_confirmed && guard_proven(false, host, up_ms(), s_show.running)) { guard_healthy(); row_over(&P); }
        if (!s_started) look_back();
        bool ready = s_started && store_works();
        if (ready && settings_loaded() && g_store.shuffle != (g_settings.shuffle != 0)) { st_set_shuffle(&g_store, g_settings.shuffle); ready = store_works(); }

        // The plan. "Daily", and a computer keeps the frame awake for hours or days: the clock of the plan and the one that shows the time do not run at the same speed. The plan
        // follows the second one, every minute. (Not if it is for the day after tomorrow: next_change would have to find that out anew)
        const bool minute = P.day && up_ms() - planned_at > 60000 && app_next_change_s() < DAILY_S;
        if (minute) planned_at = up_ms();
        app_plan(minute);
        if (P.due_us && sleep_now_us() >= P.due_us) { P.planned = true; plan(PLAN_NEXT); }

        if (display_busy()) {
            display_low_power(!host && !waiting);
            s_over_ms = up_ms();
        } else app_record();

        if (ready && show_gave_up(&s_show)) P.planned = false;
        if (ready && P.planned && !s_show.running && s_show.rq == RQ_NONE) {
            show_next(&s_show, false);
            if (s_show.rq == RQ_NONE) P.planned = false;           // nothing to change
        }
        if (s_show.rq == RQ_NONE) s_wanted = false;
        awake_t a = { .now = up_ms(), .host = last_host, .press = last_press, .here = host, .expected = waiting, .spent = P.allow_ms <= 0 && !(chance && up_ms() < HOST_WAIT_MS) };
        bool over = awake_over(&a), by_itself = !P.enough && guard_remembers() && !show_gave_up(&s_show), calm = ahead(s_calm_us);
        bool may_draw = ready && !over && !calm && !s_show.running && (s_wanted || by_itself) && (host || s_show.failures < SHOW_TRIES);
        if (may_draw) show_settle(&s_show);
        const bool may_try = show_time(&s_show, up_ms(), sleep_now_us());        // false: a pause, after something that went wrong
        if (may_draw && may_try && s_show.rq != RQ_NONE && !presses && !undecided) draw_wanted(host, &by_button);
        else if (ready && host && !calm && !s_show.running && st_has_work(&g_store) && !bench_scrub_waits()) st_scrub_step(&g_store);

        a.now = up_ms();
        a.drawing = display_busy();
        a.recording = s_show.running && !a.drawing && a.now - s_over_ms < AWAKE_RECORD_MS;
        a.button = presses || (listening ? !input_idle() : input_button_down());        // a press nobody has looked at yet is something to do
        a.to_draw = may_draw && may_try && s_show.rq != RQ_NONE && (s_wanted || !P.enough);  // only what can be done at this moment
        // A version on trial does not sleep before it is decided whether it stays: that takes half a second, or ten if something is wrong.
        if (s_confirmed && (listening || over) && awake_why(&a) == SLEEP_NOW && !bench_stays()) go_to_sleep(over);
    }
}
