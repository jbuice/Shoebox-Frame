// SPDX-License-Identifier: MIT
#include "sleep.h"
#include "board.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_private/esp_clk.h"
#include "esp_rom_sys.h"
#include "esp_cpu.h"
#include "esp_rtc_time.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_wake_stub.h"
#include "hal/rtc_cntl_ll.h"
#include "soc/gpio_reg.h"
#include "soc/io_mux_reg.h"
#include "soc/rtc.h"
#include "soc/usb_serial_jtag_reg.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static RTC_DATA_ATTR sleep_info_t s_info;
static RTC_DATA_ATTR uint64_t s_due_ticks;      // 0 = none
static RTC_DATA_ATTR uint32_t s_skip;           // checks still to ignore after false alarms
static RTC_DATA_ATTR uint8_t s_why;             // wake_t, set by the stub

// Runs from RTC memory before anything else is up: registers and ROM functions only.
static uint8_t RTC_IRAM_ATTR probe_usb_lines(void)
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
    REG_WRITE(IO_MUX_GPIO18_REG, m18);
    REG_WRITE(IO_MUX_GPIO19_REG, m19);
    REG_WRITE(USB_SERIAL_JTAG_CONF0_REG, conf);
    return (uint8_t)((v >> PIN_USB_DM & 1) | (v >> PIN_USB_DP & 1) << 1);
}

static void RTC_IRAM_ATTR wake_stub(void)
{
    uint32_t c0 = esp_cpu_get_cycle_count();
    esp_default_wake_deep_sleep();
    s_info.polls++;
    s_info.lines = probe_usb_lines();
    s_info.stub_us = (esp_cpu_get_cycle_count() - c0) / esp_rom_get_cpu_ticks_per_us();
    if (!(esp_wake_stub_get_wakeup_cause() & RTC_TIMER_TRIG_EN)) { s_why = WAKE_BUTTON; return; }
    if (s_due_ticks && rtc_cntl_ll_get_rtc_time() >= s_due_ticks) { s_why = WAKE_TIMER; return; }
    if (s_info.lines == 0) {                              // both lines held low: a host
        if (!s_skip) { s_why = WAKE_USB; return; }
        s_skip--;
    } else {
        s_info.false_alarms = 0;                          // the lines do go high, so the check can be trusted
        s_skip = 0;
    }
    esp_wake_stub_set_wakeup_time((uint64_t)USB_POLL_S * 1000000);
    esp_wake_stub_sleep(&wake_stub);
}

wake_t sleep_wake_reason(void)
{
    return esp_reset_reason() == ESP_RST_DEEPSLEEP ? (wake_t)s_why : WAKE_RESET;
}

sleep_info_t sleep_info(void) { return s_info; }
uint64_t sleep_now_us(void) { return esp_rtc_get_time_us(); }

void sleep_usb_result(bool found)
{
    if (found) { s_info.false_alarms = 0; s_skip = 0; return; }
    // Something holds the lines low without being a host, e.g. a computer that is switched off. Look less and less
    // often, down to every 10 minutes, so that this cannot empty the battery. The button always works.
    if (s_info.false_alarms < 7) s_info.false_alarms++;
    s_skip = 1u << s_info.false_alarms;
    if (s_skip > 600 / USB_POLL_S) s_skip = 600 / USB_POLL_S;
}

static void arm_button(void)
{
    gpio_config_t b = { .pin_bit_mask = 1ULL << PIN_BUTTON, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE };
    gpio_config(&b);
    vTaskDelay(pdMS_TO_TICKS(5));
    // A button that is held (or a full cell not yet pulled up again) would wake the chip at once.
    for (int i = 0; i < 300 && gpio_get_level(PIN_BUTTON) == 0; i++) vTaskDelay(pdMS_TO_TICKS(10));
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    esp_deep_sleep_enable_gpio_wakeup(1ULL << PIN_BUTTON, ESP_GPIO_WAKEUP_GPIO_LOW);
}

void sleep_enter(uint64_t due_us)
{
    arm_button();
    uint64_t now = esp_rtc_get_time_us();
    uint64_t wait = due_us > now ? due_us - now : 1000;
    s_due_ticks = due_us ? rtc_time_get() + rtc_time_us_to_slowclk(wait, esp_clk_slowclk_cal_get()) : 0;
    s_info.polls = 0;
    esp_sleep_enable_timer_wakeup((uint64_t)USB_POLL_S * 1000000);
    esp_set_deep_sleep_wake_stub(&wake_stub);
    esp_deep_sleep_start();
}

void sleep_plain(uint32_t seconds)
{
    arm_button();
    s_why = WAKE_TIMER;
    esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000);
    esp_set_deep_sleep_wake_stub(NULL);
    esp_deep_sleep_start();
}
