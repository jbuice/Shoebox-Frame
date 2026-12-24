// SPDX-License-Identifier: MIT
#include "sleep.h"
#include "bench.h"
#include "board.h"
#include "clock_core.h"
#include "epd.h"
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
static RTC_DATA_ATTR uint64_t s_slept_ticks, s_woke_ticks;   // when the last deep sleep began and ended
static RTC_DATA_ATTR bool s_await_release, s_was_stuck;       // the button was down when the last sleep began
static RTC_DATA_ATTR bool s_rest;                             // it was AFTER_REST
static RTC_DATA_ATTR bool s_in_order;                         // set as the very last thing before a deep sleep; no other kind of restart leaves it set
// The clock goes on over a crash, so what belongs to it has to as well. fix_us: sum of all corrections, see clock_core.h
#define SLEEP_MAGIC 0x534C5033u
// fails: sleeps in a row for which the button, or the timer, could not be switched on. alarm: how the last start ended, if that was in last_resort
enum { NO_ALARM, ALARM, ALARM_STUCK, ALARM_PRESSED };        // the watchdog was the alarm clock; the same with a button that is held for good; the button has ended it
// set_us: when the watchdog below was set for limit_ms the last time, by the clock of the chip; day_us: how far the time of day was ahead of that clock then
static RTC_NOINIT_ATTR struct { uint32_t magic, fails[2], alarm; uint64_t seen_us; int64_t fix_us; uint64_t set_us; int64_t day_us; uint32_t limit_ms, check; } K;
static bool s_known, s_last_resort, s_deaf;                  // K has been looked at after this start; the last one ended in last_resort; see sleep_was_deaf
static uint32_t s_limit_ms;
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
    s_woke_ticks = rtc_cntl_ll_get_rtc_time();
    s_info.cal_sleep = REG_READ(RTC_SLOW_CLK_CAL_REG);    // the start-up code replaces it by a new measurement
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
static void limit_set(void)
{
    if (!s_known) return;                        // what the last start has left there is still needed
    K.set_us = esp_rtc_get_time_us();
    K.day_us = day_us() - (int64_t)K.set_us;
    K.limit_ms = s_limit_ms;
    KEPT_SEAL(K, SLEEP_MAGIC);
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
void sleep_init(void)
{
    esp_reset_reason_t r = esp_reset_reason();
    uint64_t now = esp_rtc_get_time_us();
    if (!KEPT_OK(K, SLEEP_MAGIC) || r == ESP_RST_POWERON || r == ESP_RST_BROWNOUT) memset(&K, 0, sizeof K);
    s_slept_in_order = s_in_order && r == ESP_RST_DEEPSLEEP;
    s_in_order = false;
    s_why = WAKE_RESET;
    // last_resort: no fault, but the alarm clock. With the timer it has in common that there may be nothing to do yet, and a finger on the button is a press
    if ((s_last_resort = K.alarm == ALARM_PRESSED && r == ESP_RST_SW)) s_why = WAKE_BUTTON;
    else if ((s_last_resort = K.alarm && r == ESP_RST_WDT)) s_why = K.alarm == ALARM && input_look() ? WAKE_BUTTON : WAKE_TIMER;
    if (r == ESP_RST_WDT && K.limit_ms && now < K.set_us + K.limit_ms * 500ull) {      // its clock has begun anew (half: far enough from both cases)
        const int64_t gone = (int64_t)(K.set_us + K.limit_ms * 1000ull);
        K.fix_us += gone;
        set_day((int64_t)now + gone + K.day_us);
    } else if (now < K.seen_us) K.fix_us = 0;             // it does with some other resets, too, and then nobody knows for how long the chip has been away
    K.alarm = NO_ALARM;
    s_deaf = K.fails[0];
    if (r == ESP_RST_DEEPSLEEP) {
        // A release after a button that was merely pressed at the moment of falling asleep counts as that press.
        bool timer = esp_sleep_get_wakeup_causes() & BIT(ESP_SLEEP_WAKEUP_TIMER);
        s_why = s_rest ? WAKE_RELEASE : timer ? WAKE_TIMER : s_await_release && s_was_stuck ? WAKE_RELEASE : WAKE_BUTTON;
        s_info.boot_ms = (uint32_t)(rtc_time_slowclk_to_us(rtc_time_get() - s_woke_ticks, esp_clk_slowclk_cal_get()) / 1000);
        s_info.wakes++;
        s_info.cal_cold = esp_clk_slowclk_cal_get();      // measured by the start-up code, some milliseconds after the wake-up
        int64_t fix = slept_fix_us(s_woke_ticks - s_slept_ticks, s_info.cal_sleep, s_info.cal_cold) + (int64_t)bench_slept_us();
        s_info.fix_ms = (int32_t)(fix / 1000);
        K.fix_us += fix;
        set_day(day_us() + fix);
    }
    s_why = bench_woke(s_why);
    K.seen_us = now;
    s_known = true;
    limit_set();                                          // app_main has set it a moment ago
    s_info.arm_fails = arm_fails();
}

wake_t sleep_wake_reason(void) { return s_why; }
bool sleep_was_last_resort(void) { return s_last_resort; }
bool sleep_was_deaf(void) { return s_deaf; }
bool sleep_in_order(void) { return s_slept_in_order; }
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
    return esp_reset_reason() == ESP_RST_DEEPSLEEP ? s_info.lines == 0 : sleep_usb_line_held();       // only after a deep sleep has wake_stub looked at them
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
    s_slept_ticks = rtc_time_get();
    s_in_order = in_order;
    bench_last_chance(in_order, K.alarm == NO_ALARM ? 0 : s_limit_ms);
    if (K.alarm == NO_ALARM) sleep_watch(0);     // the interrupt watchdog has an eye on the few steps that are left
    // Not esp_deep_sleep_try_to_start: that refuses when the button moves at this very moment. This one sleeps, wakes up at once
    // for that reason, and so neither the press nor the plan of the next picture change gets lost.
    esp_deep_sleep_start();
    abort();
}

// Nothing can be switched on that would end a deep sleep. Then the watchdog is the alarm clock: it restarts the chip every minute, sleep_init looks at the button, and if nothing is
// to be done the frame comes back here. Light sleep has a way of its own to wake up by the button, so before the first of these sleeps that gets three tries, within the same minute.
static void __attribute__((noreturn)) last_resort(bool stuck)
{
    bool first = K.fails[0] == 2 || K.fails[1] == 2;
    K.alarm = stuck ? ALARM_STUCK : ALARM;
    sleep_watch(bench_alarm(ALARM_MS));          // seals K as well
    for (int i = 0; first && !stuck && i < 3; i++) {
        vTaskDelay(pdMS_TO_TICKS(50));
        if (gpio_get_level(PIN_BUTTON) == 0 || gpio_wakeup_enable(PIN_BUTTON, GPIO_INTR_LOW_LEVEL) || esp_sleep_enable_gpio_wakeup() || !light()) continue;
        K.alarm = ALARM_PRESSED;
        KEPT_SEAL(K, SLEEP_MAGIC);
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
    KEPT_SEAL(K, SLEEP_MAGIC);
    s_info.arm_fails = arm_fails();
    // The first time in a row a restart may help. After that it sleeps with the one that works, however often: more restarts would only end in safe mode.
    if ((!button && K.fails[0] == 1) || (!timer && K.fails[1] == 1)) abort();
    if (!button && !timer) last_resort(by == ON_RELEASE);
    deep(in_order);                              // also if only one of the two works: the program has come to its end, and K.fails counts the rest
}
