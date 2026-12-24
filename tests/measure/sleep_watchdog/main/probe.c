// SPDX-License-Identifier: MIT
// A program that lives in RAM only (loaded by the chip's own loader, nothing is written to the flash) and answers one question about the ESP32-C3:
// does the RTC watchdog go on while the chip sleeps, and does it restart a chip in deep sleep? It uses the same calls as fw/main/sleep.c.
// It says "ready" until it gets a letter:
//   d  deep sleep,  watchdog 10 s that goes on in sleep, spare timer 40 s        p  the same with the watchdog as ESP-IDF sets it up (it stands still in sleep)
//   l  light sleep, watchdog 10 s that goes on in sleep, spare timer 40 s        q  the same as ESP-IDF sets it up
//   s  short light sleeps of 1 s one after another, watchdog 10 s that goes on, for 40 s at most
//   n  deep sleep with nothing at all to end it but the watchdog
// Before, it leaves a mark in a part of the RTC memory that the frame's software does not use, and the time of the slow clock.
#include <stdio.h>
#include <string.h>
#include "esp_clk_tree.h"
#include "esp_private/esp_clk.h"
#include "esp_rom_sys.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/rwdt_ll.h"
#include "hal/usb_serial_jtag_ll.h"
#include "hal/wdt_hal.h"
#include "soc/rtc.h"
#define MARK ((volatile uint32_t *)0x50001800)

static void watch(uint32_t ms, bool stands)
{
    wdt_hal_context_t w = RWDT_HAL_CONTEXT_DEFAULT();
    wdt_hal_init(&w, WDT_RWDT, 0, false);
    wdt_hal_write_protect_disable(&w);
    wdt_hal_config_stage(&w, WDT_STAGE0, (uint32_t)rtc_time_us_to_slowclk(ms * 1000ull, esp_clk_slowclk_cal_get()), WDT_STAGE_ACTION_RESET_RTC);
    if (!stands) rwdt_ll_set_pause_in_sleep_en(w.rwdt_dev, false);
    wdt_hal_enable(&w);
    wdt_hal_write_protect_enable(&w);
}

void app_main(void)
{
    uint8_t c = 0;
    for (int i = 0; !usb_serial_jtag_ll_rxfifo_data_available(); i++) { if (i % 50 == 0) { printf("ready\n"); fflush(stdout); } vTaskDelay(10); }
    usb_serial_jtag_ll_read_rxfifo(&c, 1);
    printf("mode %c, slow clock %lu Hz, watchdog %lu ticks\n", c, (unsigned long)(1000000ull * (1 << RTC_CLK_CAL_FRACT) / esp_clk_slowclk_cal_get()),
           (unsigned long)rtc_time_us_to_slowclk(10000 * 1000ull, esp_clk_slowclk_cal_get()));
    fflush(stdout);
    vTaskDelay(100);
    uint64_t t = rtc_time_get();
    MARK[0] = 0x4B52414D; MARK[1] = (uint32_t)t; MARK[2] = (uint32_t)(t >> 32); MARK[3] = esp_clk_slowclk_cal_get(); MARK[4] = c; MARK[5] = 0;
    watch(10000, c == 'p' || c == 'q');
    if (c != 'n') esp_sleep_enable_timer_wakeup(40000000ull);
    switch (c) {
    case 'd': case 'p': case 'n': esp_deep_sleep_start();
    case 'l': case 'q': MARK[5] = 1 + (uint32_t)esp_light_sleep_start(); break;
    case 's': for (int i = 0; i < 40; i++) { esp_sleep_enable_timer_wakeup(1000000); esp_light_sleep_start(); MARK[5] = i + 1; vTaskDelay(1); } break;
    }
    // only if the watchdog has not come
    wdt_hal_context_t w = RWDT_HAL_CONTEXT_DEFAULT();
    wdt_hal_write_protect_disable(&w); wdt_hal_disable(&w); wdt_hal_write_protect_enable(&w);
    MARK[4] = 'X';
    for (;;) { printf("no reset: %c\n", c); vTaskDelay(500); }
}
