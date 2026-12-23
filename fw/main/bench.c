// SPDX-License-Identifier: MIT
#include "bench.h"
#include "app.h"
#include "battery.h"
#include "board.h"
#include "epd.h"
#include "guard.h"
#include "transport.h"
#include <stdlib.h>
#include <string.h>
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_timer.h"

#define TOKEN "PICPAK-TEST"
#define MAGIC 0xBE4C4002u
enum { T_CRASH = 1, T_SLEEP = 2, T_HANG = 3, T_ADC = 5, T_PINS = 6, T_DUE = 7, T_BUTTON = 9, T_RUN = 10, T_READ_FAIL = 12, T_NVS_FAIL = 14, T_PANEL_SLEEP = 15 };

// Survives deep sleep and software resets, not a power failure.
static RTC_NOINIT_ATTR struct {
    uint32_t magic;
    uint32_t next;                 // the next start is a simulated one: 1 + wake_t, 0 = normal
    uint32_t comeback_s, hold_ms;
    int32_t adc_mv;                // 0 = real, -1 = fails
    uint32_t adc_fails;            // so many measurements fail first
    uint32_t read_fail;            // the n-th read of the photo store at the next start fails, 0 = none
    uint32_t read_fail_ms;         // every read of the photo store fails for this long after the next start
} B;
static bool s_battery, s_nvs_fails;
static uint32_t s_comeback, s_read_fail, s_read_fail_ms;
static int64_t s_down_from, s_down_to;

void bench_boot(wake_t *why)
{
    if (B.magic != MAGIC) { memset(&B, 0, sizeof B); B.magic = MAGIC; }
    s_read_fail = B.read_fail;
    s_read_fail_ms = B.read_fail_ms;
    B.read_fail = B.read_fail_ms = 0;
    if (!B.next) return;
    *why = (wake_t)(B.next - 1);
    B.next = 0;
    s_battery = true;
    s_comeback = B.comeback_s;
    s_down_to = (int64_t)B.hold_ms * 1000;
    if (*why == WAKE_BUTTON) app_set_due(3600);     // the timer that ended the sleep stands for a finger, not for a planned change
    esp_rom_printf("bench: simulated start, wake %d\n", *why);
}
bool bench_battery(void) { return s_battery; }
bool bench_button(void) { int64_t t = esp_timer_get_time(); return t >= s_down_from && t < s_down_to; }
int bench_adc(int mv)
{
    if (B.adc_fails) { B.adc_fails--; return -1; }
    return B.adc_mv ? B.adc_mv : mv;
}
bool bench_nvs_fails(void) { return s_nvs_fails; }
bool bench_read_fails(void) { return esp_timer_get_time() < s_read_fail_ms * 1000ll || (s_read_fail && --s_read_fail == 0); }
uint64_t bench_due(uint64_t due_us) { return s_battery ? sleep_now_us() + s_comeback * 1000000ull : due_us; }

// Which spare pins are connected to anything? 0 and 1 are the only wake-up capable ones without a known function.
static void pins(void (*add)(const char *fmt, ...))
{
    static const int PINS[] = { 0, 1, 5 };
    add("{");
    for (int i = 0; i < 3; i++) {
        int p = PINS[i], up, down, raw = -1;
        gpio_config_t c = { .pin_bit_mask = 1ULL << p, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE };
        gpio_config(&c);
        esp_rom_delay_us(2000); up = gpio_get_level(p);
        gpio_set_pull_mode(p, GPIO_PULLDOWN_ONLY);
        esp_rom_delay_us(2000); down = gpio_get_level(p);
        gpio_set_pull_mode(p, GPIO_FLOATING);
        adc_oneshot_unit_handle_t adc;
        adc_oneshot_unit_init_cfg_t uc = { .unit_id = ADC_UNIT_1 };
        if (p < 5 && !adc_oneshot_new_unit(&uc, &adc)) {
            adc_oneshot_chan_cfg_t cc = { .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT };
            adc_oneshot_config_channel(adc, p, &cc);
            adc_oneshot_read(adc, p, &raw);
            adc_oneshot_del_unit(adc);
        }
        gpio_reset_pin(p);
        gpio_set_pull_mode(p, GPIO_FLOATING);
        add("%s\"gpio%d\":{\"pull_up\":%d,\"pull_down\":%d,\"adc_raw\":%d}", i ? "," : "", p, up, down, raw);
    }
    add(",\"usb_line_held\":%s}", sleep_usb_line_held() ? "true" : "false");
}

bool bench_command(const proto_frame_t *f, void (*add)(const char *fmt, ...), void (*ack)(void), bool *ok)
{
    size_t t = strlen(TOKEN);
    if (f->len < t + 5 || (f->len - t - 1) % 4 || memcmp(f->payload, TOKEN, t)) return false;
    uint32_t a[4] = { 0 };
    for (size_t i = 0; i < 4 && t + 1 + 4 * i + 4 <= f->len; i++) a[i] = rd32(f->payload + t + 1 + 4 * i);
    *ok = true;
    switch (f->payload[t]) {
    case T_CRASH: ack(); abort();
    case T_HANG: ack(); for (;;) { }
    case T_SLEEP:                             // never without a timer: only a button press would end it
        if (!a[0]) { *ok = false; break; }
        guard_healthy();
        ack();
        app_sleep_now(a[0]);
    case T_ADC: B.adc_mv = (int32_t)a[0]; B.adc_fails = a[1]; break;
    case T_PINS: pins(add); break;
    case T_DUE: app_set_due(a[0]); break;
    case T_BUTTON: s_down_from = esp_timer_get_time(); s_down_to = s_down_from + (int64_t)a[0] * 1000; break;
    case T_RUN:                               // kind, seconds until it comes back, button held for so many ms
        if (a[0] > WAKE_TIMER || a[1] < 5) { *ok = false; break; }
        B.next = 1 + a[0]; B.comeback_s = a[1]; B.hold_ms = a[2];
        guard_healthy();
        ack();
        if (a[0] == WAKE_RESET) esp_restart();
        app_sleep_now(1);
    case T_READ_FAIL: B.read_fail = a[0]; B.read_fail_ms = a[1]; ack(); esp_restart();
    case T_NVS_FAIL: s_nvs_fails = a[0]; break;
    case T_PANEL_SLEEP: { bool awake, asleep; epd_bench_sleep(&awake, &asleep); add("{\"reacts_awake\":%s,\"reacts_asleep\":%s}", awake ? "true" : "false", asleep ? "true" : "false"); break; }
    default: *ok = false;
    }
    return true;
}
