// SPDX-License-Identifier: MIT
#include "bench.h"
#include "app.h"
#include "battery.h"
#include "board.h"
#include "epd.h"
#include "guard.h"
#include "store.h"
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
#define MAGIC 0xBE4C4003u
enum { T_CRASH = 1, T_SLEEP = 2, T_HANG = 3, T_ADC = 5, T_PINS = 6, T_DUE = 7, T_BUTTON = 9, T_RUN = 10, T_READ_FAIL = 12, T_NVS_FAIL = 14, T_PANEL_SLEEP = 15, T_PANEL_FAIL = 16, T_INDEX = 17, T_START_FAIL = 18, T_ERASE = 19 };

// Survives deep sleep and software resets, not a power failure.
static RTC_NOINIT_ATTR struct {
    uint32_t magic;
    uint32_t next;                 // the next start is a simulated one: 1 + wake_t, 0 = normal
    uint32_t comeback_s, hold_ms;
    int32_t adc_mv;                // 0 = real, -1 = fails
    uint32_t adc_fails;            // so many measurements fail first
    uint32_t read_fail;            // the n-th read of the photo store at the next start fails, 0 = none
    uint32_t read_fail_ms;         // every read of the photo store fails for this long after the next start
    uint32_t nvs_read_ms, nvs_write_ms, ota_ms;    // the same for reading and saving settings, and for the loader's records
    uint32_t panel_fails;          // so many refreshes fail
} B;
static bool s_battery, s_nvs_fails;
static uint32_t s_comeback, s_read_fail, s_read_fail_ms, s_nvs_read_ms, s_nvs_write_ms, s_ota_ms;
static uint32_t s_index_at, s_index_how, s_erase_at, s_hangs;
static int64_t s_down_from, s_down_to;

void bench_boot(wake_t *why)
{
    if (B.magic != MAGIC) { memset(&B, 0, sizeof B); B.magic = MAGIC; }
    s_read_fail = B.read_fail;
    s_read_fail_ms = B.read_fail_ms;
    s_nvs_read_ms = B.nvs_read_ms; s_nvs_write_ms = B.nvs_write_ms; s_ota_ms = B.ota_ms;
    B.read_fail = B.read_fail_ms = B.nvs_read_ms = B.nvs_write_ms = B.ota_ms = 0;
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
static bool early(uint32_t ms) { return esp_timer_get_time() < ms * 1000ll; }
bool bench_nvs_fails(bool write) { return write ? s_nvs_fails || early(s_nvs_write_ms) : early(s_nvs_read_ms); }
bool bench_ota_fails(void) { return early(s_ota_ms); }
int bench_panel(void)
{
    if (s_hangs) { s_hangs = 0; return 2; }
    if (!B.panel_fails) return 0;
    B.panel_fails--;
    return 1;
}
static void cut(void *arg) { esp_restart(); }
bool bench_write_fails(uint32_t off)
{
    // Erasing the sector and writing the record are two accesses per change of the index.
    if (off < ST_INDEX_BYTES ? !(s_index_at && --s_index_at == 0) : !(s_erase_at && --s_erase_at == 0)) return false;
    if (off < ST_INDEX_BYTES && !s_index_how) return true;           // reported as failed
    static esp_timer_handle_t t;                                     // the chip restarts while the flash is busy with this access
    const esp_timer_create_args_t a = { .callback = cut, .name = "cut", .skip_unhandled_events = true };
    if (!esp_timer_create(&a, &t)) esp_timer_start_once(t, off < ST_INDEX_BYTES ? s_index_how : 3000);
    return false;
}
bool bench_read_fails(uint32_t off, uint32_t len) { (void)off; (void)len; return early(s_read_fail_ms) || (s_read_fail && --s_read_fail == 0); }
bool bench_arm_fails(bool timer) { (void)timer; return false; }
void bench_last_chance(void) { }
uint32_t bench_scrub_ms(uint32_t normal) { return normal; }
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
    case T_PANEL_FAIL: if (a[0] == 2) s_hangs = 1; else B.panel_fails = a[1]; break;      // 2 = hang once; 1, n = n refreshes fail
    case T_INDEX: s_index_at = a[0]; s_index_how = a[1]; break;      // the n-th access to the index: 0 = fails, else the chip restarts after so many us
    case T_ERASE: s_erase_at = a[0]; break;                          // the n-th write or erase of a photo slot: restart in the middle of it
    // milliseconds after the next start: reading settings, saving them, asking for the state of this version.
    case T_START_FAIL: B.nvs_read_ms = a[0]; B.nvs_write_ms = a[1]; B.ota_ms = a[2]; ack(); esp_restart();
    case T_PANEL_SLEEP: { bool awake, asleep; epd_bench_sleep(&awake, &asleep); add("{\"reacts_awake\":%s,\"reacts_asleep\":%s}", awake ? "true" : "false", asleep ? "true" : "false"); break; }
    default: *ok = false;
    }
    return true;
}
