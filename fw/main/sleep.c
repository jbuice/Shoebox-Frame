// SPDX-License-Identifier: MIT
#include "sleep.h"
#include "bench.h"
#include "board.h"
#include "clock_core.h"
#include "epd.h"
#include "guard.h"
#include "input.h"
#include "kept_core.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_private/esp_clk.h"
#include "esp_rom_sys.h"
#include "esp_cpu.h"
#include "esp_rtc_time.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "esp_wake_stub.h"
#include "hal/rtc_cntl_ll.h"
#include "hal/rwdt_ll.h"
#include "hal/wdt_hal.h"
#include "soc/gpio_reg.h"
#include "soc/io_mux_reg.h"
#include "rom/rtc.h"
#include "soc/rtc.h"
#include "soc/usb_serial_jtag_reg.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

static RTC_DATA_ATTR sleep_info_t s_info;
static RTC_DATA_ATTR bool s_await_release, s_was_stuck;       // the button was down when the last sleep began
static RTC_DATA_ATTR bool s_rest;                             // it was AFTER_REST
// The clock goes on over a crash, so what belongs to it has to as well. And whether the chip is asleep is written down, not concluded: the last word before a deep sleep says that it is, and since when (until
// when is in the plan, awake_core.h). The first thing that a start does, before anything that can fail or take long, is to settle the account of that sleep, and to write that it is awake now. So whatever ends
// this start, no crash turns sleep into time awake, nor the other way round.
#define SLEEP_MAGIC 0x534C5034u
enum { NO_ALARM, ALARM, ALARM_STUCK, ALARM_PRESSED };        // the watchdog was the alarm clock; the same with a button that is held for good; the button has ended it
typedef struct {
    uint32_t fails[2];         // sleeps in a row for which the button, or the timer, could not be switched on
    uint32_t alarm;            // how the last start ended, if that was in last_resort
    uint32_t limit_ms;         // the watchdog below was set for so long the last time, 0 = switched off, ...
    uint64_t set_us;           // ... and that was at this time by the clock of the chip
    int64_t fix_us;            // sleep_now_us() is so far ahead of that clock: the sum of all corrections (clock_core.h), and what was there before it began anew
    int64_t day_us;            // the time of day was so far ahead of sleep_now_us() then
    uint64_t asleep_ticks;     // asleep since then, in ticks of the slow clock. 0 = awake
    uint64_t asleep_us;        // the same by sleep_now_us()
    uint64_t slept_us;         // all the time asleep so far
    bool in_order, proof;      // that sleep was entered in order; one like that is over, and guard.c has not taken that down yet
    bool lost;                 // nobody knows how often they have failed: what was here before is gone, and not because somebody has put the battery in. Until both can be switched on
} kept_t;
static RTC_NOINIT_ATTR uint64_t KK[KEPT_TWICE(kept_t)];
static kept_t K;
// When the last deep sleep was over: wake_stub says that, before the loader begins. If the loader or the first steps of this program come to grief, the next start still knows it, also when the clock has begun anew
static RTC_NOINIT_ATTR struct { uint64_t ticks; uint32_t cal, check; } s_woke;
#define WOKE_CHECK ((uint32_t)s_woke.ticks ^ (uint32_t)(s_woke.ticks >> 32) ^ s_woke.cal ^ 0x574F4B45u)      // (the stub may not call anything that is in the flash)
// The beginning of a rest that K knows nothing of (sleep_blind), or of the first one of several: when that was, by the clock of the chip, and how the start before it had ended. The clock may have begun anew since the last
// word in K, more than once, so nobody can tell by the numbers alone which of the two is older. of: a sum over KK at that time. If it is another one now, a start has settled the account since then, and this is over
#define BLIND_MAGIC 0x424C4E32u
static RTC_NOINIT_ATTR struct { uint32_t magic, of; uint64_t ticks, us; uint32_t ended, check; } s_blind;
static bool s_remembers, s_settled;                          // K was there after this start; it has been settled
static bool s_last_resort, s_deaf;                           // the last start ended in last_resort; see sleep_was_deaf
static uint32_t s_limit_ms, s_alarm;                         // the time of the watchdog in this start; K.alarm as it was before it
static bool s_slept_in_order;
static uint32_t s_light_ms;
static uint8_t s_draws;
static wake_t s_why;

// Runs from RTC memory before anything else is up: registers and ROM functions only.
static void RTC_IRAM_ATTR probe_usb_lines(void)
{
    uint32_t conf = REG_READ(USB_SERIAL_JTAG_CONF0_REG), m18 = REG_READ(IO_MUX_GPIO18_REG), m19 = REG_READ(IO_MUX_GPIO19_REG);
    // Detach the USB block and its own 1.5 kOhm pull-up from the lines.
    REG_WRITE(USB_SERIAL_JTAG_CONF0_REG, (conf & ~(USB_SERIAL_JTAG_USB_PAD_ENABLE | USB_SERIAL_JTAG_DP_PULLUP | USB_SERIAL_JTAG_DP_PULLDOWN
              | USB_SERIAL_JTAG_DM_PULLUP | USB_SERIAL_JTAG_DM_PULLDOWN)) | USB_SERIAL_JTAG_PAD_PULL_OVERRIDE);
    REG_WRITE(GPIO_ENABLE_W1TC_REG, BIT(PIN_USB_DM) | BIT(PIN_USB_DP));
    uint32_t in = (1u << MCU_SEL_S) | FUN_IE | FUN_PU;    // plain GPIO input with the weak pull-up
    REG_WRITE(IO_MUX_GPIO18_REG, in);
    REG_WRITE(IO_MUX_GPIO19_REG, in);
    esp_rom_delay_us(100);                                // cable capacitance against 45 kOhm
    uint32_t v = REG_READ(GPIO_IN_REG);
    REG_WRITE(USB_SERIAL_JTAG_CONF0_REG, REG_READ(USB_SERIAL_JTAG_CONF0_REG) | USB_SERIAL_JTAG_DP_PULLUP);
    esp_rom_delay_us(20);
    uint32_t w = REG_READ(GPIO_IN_REG);
    REG_WRITE(IO_MUX_GPIO18_REG, m18);
    REG_WRITE(IO_MUX_GPIO19_REG, m19);
    REG_WRITE(USB_SERIAL_JTAG_CONF0_REG, conf);
    s_info.lines = (uint8_t)((v >> PIN_USB_DM & 1) | (v >> PIN_USB_DP & 1) << 1);
    s_info.lines_driven = (uint8_t)((w >> PIN_USB_DM & 1) | (w >> PIN_USB_DP & 1) << 1);
}

// Runs once per wake-up, before the bootloader, while the USB block has not yet announced itself to a computer.
static void RTC_IRAM_ATTR wake_stub(void)
{
    uint32_t c0 = esp_cpu_get_cycle_count();
    esp_default_wake_deep_sleep();
    s_woke.ticks = rtc_cntl_ll_get_rtc_time();
    s_woke.cal = REG_READ(RTC_SLOW_CLK_CAL_REG);          // the start-up code replaces it by a new measurement
    s_woke.check = WOKE_CHECK;
    probe_usb_lines();
    s_info.check_us = (esp_cpu_get_cycle_count() - c0) / esp_rom_get_cpu_ticks_per_us();
}

static uint32_t arm_fails(void) { return K.fails[0] > K.fails[1] ? K.fails[0] : K.fails[1]; }

// RWDT, the watchdog that runs on the slow clock of the chip and needs nothing of this program. What ESP-IDF v5.5.7 does with it on the ESP32-C3, looked up there:
//   loader       starts it for its own time (bootloader_init.c, bootloader_config_wdt); in the program esp_clk_init moves it along (port/soc/esp32c3/clk.c), and
//                init_disable_rtc_wdt (startup_funcs.c) switches it off as the last thing before app_main
//   light sleep  wdt_hal_init (wdt_hal_iram.c) makes it stand still while the chip sleeps: here that is taken back. esp_light_sleep_start (sleep_modes.c) has a
//                short one of its own, but leaves one that is on already as it is
//   deep sleep   deep_sleep_start (sleep_modes.c) does nothing about it. It would go on and restart the sleeping chip, so it is switched off before
//   crash        the panic handler (panic.c, esp_panic_handler_enable_rtc_wdt) and esp_restart (system_internal.c, esp_restart_noos) set it anew for their own few seconds
// It resets the RTC part of the chip as well (like the loader's): in deep sleep the rest has no power, and a reset of that alone would reach nobody. Measured on the test unit: it does
// end a deep sleep, the next start says ESP_RST_WDT, and the memory for deep sleep is kept. But the clock of the chip begins anew at 0, and with it the time of day. So whenever it is
// set, both clocks are written down: if it comes to that, exactly this time has passed since (sleep_init).
static int64_t day_us(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec * 1000000LL + t.tv_usec; }
static void set_day(int64_t us) { settimeofday(&(struct timeval){ .tv_sec = us / 1000000, .tv_usec = us % 1000000 }, NULL); }
static void keep(void) { kept_put(KK, SLEEP_MAGIC, guard_app(), &K, sizeof K); }
static void limit_set(void)
{
    if (!s_settled) return;                      // what the last start has left there is still needed
    K.set_us = esp_rtc_get_time_us();
    K.day_us = day_us() - (int64_t)K.set_us - K.fix_us;
    K.limit_ms = s_limit_ms;
    keep();
}
void sleep_watch(uint32_t ms)
{
    wdt_hal_context_t w = RWDT_HAL_CONTEXT_DEFAULT();
    if (ms) wdt_hal_init(&w, WDT_RWDT, 0, false);
    wdt_hal_write_protect_disable(&w);
    if (ms) {
        wdt_hal_config_stage(&w, WDT_STAGE0, (uint32_t)rtc_time_us_to_slowclk(ms * 1000ull, esp_clk_slowclk_cal_get()), WDT_STAGE_ACTION_RESET_RTC);
        rwdt_ll_set_pause_in_sleep_en(w.rwdt_dev, false);
        wdt_hal_enable(&w);
    } else wdt_hal_disable(&w);
    wdt_hal_write_protect_enable(&w);
    s_limit_ms = ms;
    limit_set();
}
void sleep_watch_again(void)
{
    wdt_hal_context_t w = RWDT_HAL_CONTEXT_DEFAULT();
    wdt_hal_write_protect_disable(&w);
    wdt_hal_feed(&w);
    wdt_hal_write_protect_enable(&w);
    limit_set();
}

#define ALARM_MS 60000
#define YOUNG_US 20000000ull   // a clock that has begun anew with this start says less here, even if the loader took all that time
// The account of the time since the last word in K, and then the new word: awake since now. Nothing in here can fail, and nothing comes before it but the watchdog
static int64_t settle(void)          // -> by how much the clock has been put right for the sleep that has just ended
{
    esp_reset_reason_t r = esp_reset_reason();
    uint64_t now = esp_rtc_get_time_us(), ticks = rtc_time_get(), rest = 0;
    const uint32_t cal = esp_clk_slowclk_cal_get();           // measured by the start-up code, some milliseconds after the start
    // After sleep_blind the account is settled as of the beginning of that rest, as the start would have done it that was there then. All the time since is sleep
    if (r != ESP_RST_POWERON && KEPT_OK(s_blind, BLIND_MAGIC) && s_blind.of == kept_sum(KK, sizeof KK) && s_blind.us < now) { rest = now - s_blind.us; now = s_blind.us; ticks = s_blind.ticks; r = (esp_reset_reason_t)s_blind.ended; }
    s_remembers = r != ESP_RST_POWERON && kept_get(KK, SLEEP_MAGIC, guard_ran_last(), &K, sizeof K);
    if (!s_remembers) { memset(&K, 0, sizeof K); K.lost = r != ESP_RST_POWERON; }
    const bool slept = K.asleep_ticks, woke = slept && s_woke.check == WOKE_CHECK && s_woke.ticks > K.asleep_ticks;
    // The clock of the chip begins anew when a watchdog like this one has come, and with failures of the supply. Half of the time is far enough from both cases: it can also be some thousandths behind,
    // if a reset has hit ESP-IDF while it was writing its own memory about that (esp_clk.c, esp_rtc_get_time_us). A watchdog that comes soon after K.set_us, by a clock that is not young any more, is another one: a
    // restart that hangs has one of a second, which leaves the clock alone (system_internal.c, esp_restart_noos). And of two failures in a row the second one comes while both numbers are small: then the time of day tells it,
    // which is lost together with that clock
    const bool anew = now < K.set_us / 2 || (r == ESP_RST_WDT && K.limit_ms && now < YOUNG_US && now < K.set_us + K.limit_ms * 500ull) || (K.day_us > (int64_t)YOUNG_US && day_us() - (int64_t)rest < (int64_t)YOUNG_US);
    // Was it ours? For time awake only the chip itself can say so. Of a sleep nothing else is known to end it like that: then a start in between has not come as far as this
    const bool limit = anew && K.limit_ms && (r == ESP_RST_WDT || (slept && r != ESP_RST_BROWNOUT));
    uint64_t awake = anew ? now : 0;                          // since the end of that sleep, as far as somebody can say it
    int64_t fix = 0;
    if (limit) K.fix_us += (int64_t)(K.set_us + K.limit_ms * 1000ull);        // exactly so much later than then
    else if (anew && woke) {                                  // it was the loader's own watchdog or, in the first steps of our program, ours, which waits for as long (LOADER_MS), or nobody knows what
        if (r == ESP_RST_WDT) awake += LOADER_MS * 1000ull;
        K.fix_us = (int64_t)(K.asleep_us + rtc_time_slowclk_to_us(s_woke.ticks - K.asleep_ticks, cal) + awake - now);
    } else if (anew || now < K.set_us) K.fix_us += (int64_t)(anew ? K.set_us : K.set_us - now);       // nobody knows for how long the chip has been away: it goes on from the last time that was written down
    else if (woke) {
        fix = slept_fix_us(s_woke.ticks - K.asleep_ticks, s_woke.cal, cal) + (r == ESP_RST_DEEPSLEEP ? (int64_t)bench_slept_us() : 0);
        K.fix_us += fix;
        awake = rtc_time_slowclk_to_us(ticks - s_woke.ticks, cal);
    }
    if (slept) {
        const uint64_t so_far = K.asleep_us + awake, t = now + (uint64_t)K.fix_us;
        if (t > so_far) K.slept_us += t - so_far;
        K.proof |= K.in_order;
    }
    K.slept_us += rest;
    s_slept_in_order = slept && K.in_order && r == ESP_RST_DEEPSLEEP;
    s_deaf = K.fails[0];
    s_alarm = K.alarm;
    K.asleep_ticks = 0;
    K.alarm = NO_ALARM;
    if (s_remembers && anew) set_day((int64_t)(now + rest) + K.fix_us + K.day_us); else if (fix) set_day(day_us() + fix);
    s_settled = true;
    limit_set();                                              // app_main has set the watchdog a moment ago
    s_blind.magic = 0;
    return fix;
}
void sleep_init(void)
{
    const int64_t fix = settle();
    const esp_reset_reason_t r = esp_reset_reason();
    // last_resort: no fault, but the alarm clock. With the timer it has in common that there may be nothing to do yet, and a finger on the button is a press
    s_why = WAKE_RESET;
    if ((s_last_resort = s_alarm == ALARM_PRESSED && r == ESP_RST_SW)) s_why = WAKE_BUTTON;
    else if ((s_last_resort = s_alarm && r == ESP_RST_WDT)) s_why = s_alarm == ALARM && input_look() ? WAKE_BUTTON : WAKE_TIMER;
    if (r == ESP_RST_DEEPSLEEP) {
        // A release after a button that was merely pressed at the moment of falling asleep counts as that press.
        bool timer = esp_sleep_get_wakeup_causes() & BIT(ESP_SLEEP_WAKEUP_TIMER);
        s_why = s_rest ? WAKE_RELEASE : timer ? WAKE_TIMER : s_await_release && s_was_stuck ? WAKE_RELEASE : WAKE_BUTTON;
        s_info.cal_cold = esp_clk_slowclk_cal_get();
        if (s_info.check_us) {                                // (after sleep_blind wake_stub has not run)
            s_info.cal_sleep = s_woke.cal;
            s_info.boot_ms = (uint32_t)(rtc_time_slowclk_to_us(rtc_time_get() - s_woke.ticks, s_info.cal_cold) / 1000);
        }
        s_info.wakes++;
        s_info.fix_ms = (int32_t)(fix / 1000);
    }
    s_why = bench_woke(s_why);
    s_info.arm_fails = arm_fails();
}

wake_t sleep_wake_reason(void) { return s_why; }
wake_t sleep_ended_by(void) { return esp_reset_reason() != ESP_RST_DEEPSLEEP ? WAKE_RESET : esp_sleep_get_wakeup_causes() & BIT(ESP_SLEEP_WAKEUP_TIMER) ? WAKE_TIMER : WAKE_BUTTON; }
bool sleep_was_last_resort(void) { return s_last_resort; }
bool sleep_was_deaf(void) { return s_deaf; }
bool sleep_in_order(void) { return s_slept_in_order; }
bool sleep_remembers(void) { return s_remembers; }
uint64_t sleep_slept_us(void) { return K.slept_us; }
bool sleep_proven(void) { return K.proof; }
void sleep_proof_taken(void) { if (K.proof) { K.proof = false; keep(); } }
void sleep_simulate(wake_t why) { s_why = why; }
sleep_info_t *sleep_info(void) { return &s_info; }
void sleep_add_draw(void) { s_draws++; }
uint64_t sleep_now_us(void) { return esp_rtc_get_time_us() + K.fix_us; }

bool sleep_usb_line_held(void)
{
    if (bench_battery()) return false;
    // D- with the weak pull-up added: 15 kOhm in a computer or hub win against it, nothing else pulls it down. D+ and the
    // USB block stay as they are. Traffic can lift the line for a moment, so the majority counts.
    uint32_t m = REG_READ(IO_MUX_GPIO18_REG);
    REG_WRITE(IO_MUX_GPIO18_REG, (m & ~FUN_PD) | FUN_IE | FUN_PU);
    int low = 0;
    esp_rom_delay_us(30);
    for (int i = 0; i < 15; i++) { esp_rom_delay_us(7); low += !(REG_READ(GPIO_IN_REG) >> PIN_USB_DM & 1); }
    REG_WRITE(IO_MUX_GPIO18_REG, m);
    return low > 7;
}

bool sleep_computer_likely(void)
{
    if (bench_battery()) return false;
    return esp_reset_reason() == ESP_RST_DEEPSLEEP && s_info.check_us ? s_info.lines == 0 : sleep_usb_line_held();       // only after a deep sleep has wake_stub looked at them, and not after sleep_blind
}

static bool light(void)                         // false = the chip has refused to sleep
{
    int64_t t = esp_timer_get_time();
    bool slept = !esp_light_sleep_start();
    s_light_ms += (uint32_t)((esp_timer_get_time() - t) / 1000);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    return slept;
}

void sleep_light(int pin)
{
    // While the button is down the chip stays awake: somebody has to see how long, or three short presses look like a long one. It stays awake too if one of the
    // things that are to wake it up cannot be switched on: nothing but the watchdog above would end that sleep in time.
    bool slept = input_idle() && !esp_sleep_enable_timer_wakeup(1000000) && !gpio_wakeup_enable(pin, GPIO_INTR_HIGH_LEVEL) &&
                 (input_button_stuck() || !gpio_wakeup_enable(PIN_BUTTON, GPIO_INTR_LOW_LEVEL)) && !esp_sleep_enable_gpio_wakeup() && light();
    gpio_wakeup_disable(PIN_BUTTON);
    gpio_wakeup_disable(pin);
    vTaskDelay(pdMS_TO_TICKS(slept ? 1 : 10));   // let the idle task feed its watchdog
}

// The last things before a deep sleep
static void __attribute__((noreturn)) deep(bool in_order)
{
    epd_pins_sleep();
    memmove(&s_info.log[1], &s_info.log[0], sizeof s_info.log - sizeof s_info.log[0]);
    s_info.log[0] = (wake_log_t){ .why = (uint8_t)s_why, .draws = s_draws, .boot_ms = s_why == WAKE_RESET ? 0 : (uint16_t)s_info.boot_ms,
                                  .awake_ms = (uint32_t)(esp_timer_get_time() / 1000), .light_ms = s_light_ms };
    esp_set_deep_sleep_wake_stub(&wake_stub);
    bench_last_chance(in_order, K.alarm == NO_ALARM ? 0 : s_limit_ms);
    s_woke.check = ~WOKE_CHECK;                  // that was the sleep before
    K.in_order = in_order;
    K.asleep_us = sleep_now_us();
    K.asleep_ticks = rtc_time_get();
    if (K.alarm == NO_ALARM) sleep_watch(0);     // the last word: it writes all that down. The interrupt watchdog has an eye on the few steps that are left
    else keep();
    guard_through();
    // Not esp_deep_sleep_try_to_start: that refuses when the button moves at this very moment. This one sleeps, wakes up at once
    // for that reason, and so neither the press nor the plan of the next picture change gets lost.
    esp_deep_sleep_start();
    abort();
}

// Nothing can be switched on that would end a deep sleep. Then the watchdog is the alarm clock: it restarts the chip every minute, sleep_init looks at the button, and if nothing is
// to be done the frame comes back here. Light sleep has a way of its own to wake up by the button, so before the first of these sleeps that gets three tries, within the same minute.
static void __attribute__((noreturn)) last_resort(bool stuck)
{
    // A start that the watchdog has made is never the first one, whatever the count says. Nor is it if nobody knows the count: if this memory were gone each time, the frame would be in light sleep for all of these minutes
    bool first = !K.lost && (K.fails[0] == 2 || K.fails[1] == 2) && esp_reset_reason() != ESP_RST_WDT;
    K.alarm = stuck ? ALARM_STUCK : ALARM;
    sleep_watch(bench_alarm(ALARM_MS));          // writes K down as well
    for (int i = 0; first && !stuck && i < 3; i++) {
        vTaskDelay(pdMS_TO_TICKS(50));
        if (gpio_get_level(PIN_BUTTON) == 0 || gpio_wakeup_enable(PIN_BUTTON, GPIO_INTR_LOW_LEVEL) || esp_sleep_enable_gpio_wakeup() || !light()) continue;
        K.alarm = ALARM_PRESSED;
        keep();
        esp_restart();
    }
    deep(false);
}

// It fails only if this program or its memory is damaged. Another try costs nothing.
static bool arm(bool timer, uint64_t us, esp_deepsleep_gpio_wake_up_mode_t level)
{
    for (int i = 0; i < 2; i++)
        if (!bench_arm_fails(timer) && !(timer ? esp_sleep_enable_timer_wakeup(us) : esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_BUTTON, level))) { K.fails[timer] = 0; return true; }
    K.fails[timer]++;
    ESP_LOGE("sleep", "the %s cannot be switched on for the wake-up", timer ? "timer" : "button");
    return false;
}

static bool arm_timer(uint64_t now, uint64_t wake_us)
{
    uint64_t us = wake_us > now ? timer_request_us(wake_us - now, rtc_clk_cal(RTC_CAL_RTC_MUX, 256), s_info.cal_cold) + 1000 : 0;
    return arm(true, us > 20000 ? us : 20000, 0);                                                     // never so short that it is over before the sleep begins
}

#define REST_US 5000000ull
#define LOOK_US 3600000000ull
void sleep_enter(uint64_t due_us, button_wakes_t by, bool in_order)
{
    esp_task_wdt_reset();
    s_info.panel_off = epd_rest();              // here, because every way to sleep leads through here
    gpio_config_t b = { .pin_bit_mask = 1ULL << PIN_BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE };
    gpio_config(&b);
    vTaskDelay(pdMS_TO_TICKS(5));
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    uint64_t now = sleep_now_us(), wake_us = due_us;
    s_rest = by == AFTER_REST && arm_timer(now, now + REST_US);              // if the timer does not work the button has to do
    // A button that is still down would wake the chip at once, again and again. Then its release is the signal, without the
    // internal pull-up, which would cost 70 uA all the time (the battery divider lifts the pin).
    s_await_release = !s_rest && (by == ON_RELEASE || gpio_get_level(PIN_BUTTON) == 0 || bench_button());
    s_was_stuck = by == ON_RELEASE;
    if (s_await_release) gpio_set_pull_mode(PIN_BUTTON, GPIO_FLOATING);
    bool button = s_rest || arm(false, 0, s_await_release ? ESP_GPIO_WAKEUP_GPIO_HIGH : ESP_GPIO_WAKEUP_GPIO_LOW);
    // If the release may be missed, or if there is only the timer, it has a look once an hour. The same if the panel still has to be sent to sleep.
    if ((s_await_release || !button || epd_waits()) && (!wake_us || wake_us > now + LOOK_US)) wake_us = now + LOOK_US;
    bool needed = !s_rest && wake_us, timer = !needed || arm_timer(now, wake_us);
    s_info.wake_ok = button && timer;
    if (button && timer) K.lost = false;
    keep();
    s_info.arm_fails = arm_fails();
    // The first time in a row a restart may help. After that it sleeps with the one that works, however often: more restarts would only end in safe mode. (Not after a start that the watchdog has made, that was a
    // restart; and not if nobody knows whether it is the first time: if K were gone each time, there would be one more every minute)
    if (((!button && K.fails[0] == 1) || (!timer && K.fails[1] == 1)) && !K.lost && esp_reset_reason() != ESP_RST_WDT) abort();
    if (!button && !timer) last_resort(by == ON_RELEASE);
    deep(in_order);                              // also if only one of the two works: the program has come to its end, and K.fails counts the rest
}

// Whatever a start does may be the reason, so nothing of it is used here: not the flash, not what K says, not the panel, and no wake_stub at the end of it. Only the panel's reset pin, because it may still be at work, and
// then its high voltage would stay on for all of the rest. again: this is where the last start has crashed, maybe only because it comes to grief so many milliseconds after it has begun, whatever it does. Then nothing is
// waited for either, and the button may look pressed. If so it wakes the chip at once, and is tried once more, up to BEGUN_PRESSES times (guard.c)
void sleep_blind(uint64_t us, bool button, bool again)
{
    const uint64_t now = esp_rtc_get_time_us();
    const uint32_t of = kept_sum(KK, sizeof KK);
    if (!KEPT_OK(s_blind, BLIND_MAGIC) || s_blind.of != of || s_blind.us > now) { s_blind.of = of; s_blind.ticks = rtc_time_get(); s_blind.us = now; s_blind.ended = esp_reset_reason(); KEPT_SEAL(s_blind, BLIND_MAGIC); }
    epd_blind_off();
    gpio_config(&(gpio_config_t){ .pin_bit_mask = 1ULL << PIN_BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE });
    if (!again) esp_rom_delay_us(5000);
    const bool down = gpio_get_level(PIN_BUTTON) == 0;                   // then its release, as in sleep_enter
    if (down) gpio_set_pull_mode(PIN_BUTTON, GPIO_FLOATING);
    const bool timer = !esp_sleep_enable_timer_wakeup(us);
    button = (button || !timer) && !esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_BUTTON, down ? ESP_GPIO_WAKEUP_GPIO_HIGH : ESP_GPIO_WAKEUP_GPIO_LOW);
    if (!timer && !button) sleep_watch(ALARM_MS);                        // as in last_resort: it restarts the chip every minute, and then this is tried again
    esp_deep_sleep_start();
    abort();
}
