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
#include "esp_flash.h"
#include "esp_partition.h"
#include "esp_rom_sys.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"

#define TOKEN "PICPAK-TEST"
#define MAGIC 0xBE4C4003u
enum { T_CRASH = 1, T_SLEEP = 2, T_HANG = 3, T_ADC = 5, T_PINS = 6, T_DUE = 7, T_BUTTON = 9, T_RUN = 10, T_READ_FAIL = 12, T_NVS_FAIL = 14, T_PANEL_SLEEP = 15, T_PANEL_FAIL = 16, T_INDEX = 17, T_START_FAIL = 18, T_ERASE = 19,
       T_HANGS = 20, T_ARM = 21, T_SCRUB = 22, T_MISS = 23, T_DAMAGE = 24, T_SETTINGS_DAMAGE = 25, T_PRESS = 26, T_HISTORY = 27, T_CABLE = 28 };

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
    uint32_t hangs;                // so many refreshes never end, whatever restarts come in between
    uint32_t arm_timer, arm_button;        // switching on this wake-up source fails so many times
    uint32_t scrub_ms;             // on battery: time for erasing per waking period, 0 = as in the release
    uint32_t miss_slot, misses;    // the picture in this slot cannot be read, so many times
    uint32_t press_every, press_down, press_for;       // in the next simulated waking period the finger presses again and again
    uint32_t cable_ms;             // so long after the next simulated start the cable is plugged in, 0 = never
    uint32_t starts;               // after the next one so many more starts are simulated as on battery, whatever causes them
    uint32_t n;                    // simulated waking periods so far, and how the last ones went
    struct { uint8_t why, draws, slept; uint32_t awake_ms; } history[16];
} B;
static bool s_battery, s_nvs_fails;
static uint32_t s_comeback, s_read_fail, s_read_fail_ms, s_nvs_read_ms, s_nvs_write_ms, s_ota_ms;
static uint32_t s_index_at, s_index_how, s_erase_at;
static uint32_t s_every_us, s_press_us;
static int64_t s_down_from, s_down_to, s_press_to, s_cable_us;
static bool s_no_timer;            // the program was told that the timer cannot be switched on

#define NOW (B.history[(B.n - 1) % 16])
static void watch(void *arg) { NOW.awake_ms = (uint32_t)(esp_timer_get_time() / 1000); }      // so that a waking period that ends in a crash is measured, too

void bench_boot(wake_t *why)
{
    if (B.magic != MAGIC) { memset(&B, 0, sizeof B); B.magic = MAGIC; }
    s_read_fail = B.read_fail;
    s_read_fail_ms = B.read_fail_ms;
    s_nvs_read_ms = B.nvs_read_ms; s_nvs_write_ms = B.nvs_write_ms; s_ota_ms = B.ota_ms;
    B.read_fail = B.read_fail_ms = B.nvs_read_ms = B.nvs_write_ms = B.ota_ms = 0;
    if (!B.next && !B.starts) return;
    if (B.next) {
        *why = (wake_t)(B.next - 1);
        s_down_to = (int64_t)B.hold_ms * 1000;
        s_every_us = B.press_every * 1000; s_press_us = B.press_down * 1000; s_press_to = B.press_for * 1000000ll;
        s_cable_us = B.cable_ms * 1000ll;
        B.press_every = B.cable_ms = 0;
    } else B.starts--;
    B.next = 0;
    s_battery = true;
    s_comeback = B.comeback_s;
    B.n++;
    memset(&NOW, 0, sizeof NOW);
    NOW.why = *why;
    static esp_timer_handle_t t;
    const esp_timer_create_args_t a = { .callback = watch, .name = "history", .skip_unhandled_events = true };
    if (!esp_timer_create(&a, &t)) esp_timer_start_periodic(t, 50000);
    if (*why == WAKE_BUTTON) app_set_due(3600);     // the timer that ended the sleep stands for a finger, not for a planned change
    esp_rom_printf("bench: simulated start, wake %d\n", *why);
}
bool bench_battery(void) { return s_battery && (!s_cable_us || esp_timer_get_time() < s_cable_us); }
bool bench_button(void)
{
    int64_t t = esp_timer_get_time();
    return (t >= s_down_from && t < s_down_to) || (s_every_us && t < s_press_to && t % s_every_us < s_press_us);
}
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
    if (s_battery) NOW.draws++;
    if (B.hangs) { B.hangs--; return 2; }
    if (!B.panel_fails) return 0;
    B.panel_fails--;
    return 1;
}
static void cut(void *arg) { esp_restart(); }
bool bench_write_fails(uint32_t off)
{
    // Every change of the index is four accesses: erase and write the first copy, then the second one.
    if (off < ST_INDEX_BYTES ? !(s_index_at && --s_index_at == 0) : !(s_erase_at && --s_erase_at == 0)) return false;
    if (off < ST_INDEX_BYTES && !s_index_how) return true;           // reported as failed
    static esp_timer_handle_t t;                                     // the chip restarts while the flash is busy with this access
    const esp_timer_create_args_t a = { .callback = cut, .name = "cut", .skip_unhandled_events = true };
    if (!esp_timer_create(&a, &t)) esp_timer_start_once(t, off < ST_INDEX_BYTES ? s_index_how : 3000);
    return false;
}
bool bench_read_fails(uint32_t off, uint32_t len)
{
    (void)len;
    if (B.misses && off >= ST_INDEX_BYTES + B.miss_slot * ST_SLOT_BYTES && off < ST_INDEX_BYTES + B.miss_slot * ST_SLOT_BYTES + ST_FRAME_BYTES) { B.misses--; return true; }
    return early(s_read_fail_ms) || (s_read_fail && --s_read_fail == 0);
}
bool bench_arm_fails(bool timer)
{
    uint32_t *n = timer ? &B.arm_timer : &B.arm_button;
    if (!s_battery) return false;              // only while a battery is simulated: the sleep that leads to it is in order
    if (timer) s_no_timer = *n;
    if (!*n) return false;
    --*n;
    return true;
}
void bench_last_chance(void)
{
    if (s_battery) { watch(NULL); NOW.slept = 1; }
    if (s_no_timer) esp_sleep_enable_timer_wakeup((s_comeback ? s_comeback : 30) * 1000000ull);
}
uint32_t bench_scrub_ms(uint32_t normal) { return B.scrub_ms ? B.scrub_ms : normal; }
bool bench_scrub_waits(void) { return B.scrub_ms; }
uint64_t bench_due(uint64_t due_us) { return s_battery ? sleep_now_us() + s_comeback * 1000000ull : due_us; }

// One bit of real damage in the flash chip: programming can only clear bits, so it needs no erasing. The first byte with a bit left counts.
static bool damage(uint32_t at, uint32_t n)
{
    uint8_t b[32];
    for (uint32_t o = 0; o < n; o += sizeof b) {
        if (esp_flash_read(NULL, b, at + o, sizeof b)) return false;
        for (uint32_t i = 0; i < sizeof b && o + i < n; i++)
            if (b[i] && b[i] != 0xFF) { b[i] &= b[i] - 1; return !esp_flash_write(NULL, &b[i], at + o + i, 1); }
    }
    return false;
}
// kind 1, 2, 3: the first, the second, both copies of the newest list of photos; 4, 5: picture, header of the photo at this position of the list
static bool damage_photos(uint32_t kind, uint32_t pos)
{
    uint32_t at = PHOTOS_OFFSET + (g_store.index_sector & ~1) * ST_SECTOR + 512;
    if (kind >= 1 && kind <= 3) return (!(kind & 1) || damage(at, 2048)) && (!(kind & 2) || damage(at + ST_SECTOR, 2048));
    if (kind < 4 || kind > 5 || pos >= g_store.count) return false;
    at = PHOTOS_OFFSET + ST_INDEX_BYTES + g_store.order[pos] * ST_SLOT_BYTES;
    return kind == 4 ? damage(at + 1000, 20000) : damage(at + ST_HDR_OFF + 8, 8);
}
// The saved settings, wherever the storage library has put them: an entry of 32 bytes with type (0x42 = data) and name, then the data.
static bool damage_settings(uint32_t bits)
{
    uint8_t e[32];
    int n = 0;
    for (uint32_t o = 0; o < CFG_SIZE - 32; o += 32)
        if (o % 0x1000 >= 64 && !esp_flash_read(NULL, e, CFG_OFFSET + o, 32) && e[1] == 0x42 && !strncmp((char *)e + 8, "settings", 16))
            for (uint32_t k = 0; k < bits; k++) n += damage(CFG_OFFSET + o + 32, 32);
    return n;
}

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
    case T_HANG: ack(); for (;;) esp_rom_delay_us(1000);
    case T_SLEEP:                             // never without a timer: only a button press would end it
        if (!a[0]) { *ok = false; break; }
        guard_healthy();
        ack();
        app_sleep_now(a[0]);
    case T_ADC: B.adc_mv = (int32_t)a[0]; B.adc_fails = a[1]; break;
    case T_PINS: pins(add); break;
    case T_DUE: app_set_due(a[0]); break;
    case T_BUTTON: s_down_from = esp_timer_get_time(); s_down_to = s_down_from + (int64_t)a[0] * 1000; break;
    case T_RUN:                               // kind, seconds until it comes back, button held for so many ms, so many more starts like this
        if (a[0] > WAKE_TIMER || a[1] < 5) { *ok = false; break; }
        B.next = 1 + a[0]; B.comeback_s = a[1]; B.hold_ms = a[2]; B.starts = a[3];
        guard_healthy();
        ack();
        if (a[0] == WAKE_RESET) esp_restart();
        app_sleep_now(1);
    case T_READ_FAIL: B.read_fail = a[0]; B.read_fail_ms = a[1]; ack(); esp_restart();
    case T_NVS_FAIL: s_nvs_fails = a[0]; break;
    case T_PANEL_FAIL: B.panel_fails = a[1]; break;                  // 1, n: so many refreshes report an error
    case T_INDEX: s_index_at = a[0]; s_index_how = a[1]; break;      // the n-th access to the index: 0 = fails, else the chip restarts after so many us
    case T_ERASE: s_erase_at = a[0]; break;                          // the n-th write or erase of a photo slot: restart in the middle of it
    // milliseconds after the next start: reading settings, saving them, asking for the state of this version.
    case T_START_FAIL: B.nvs_read_ms = a[0]; B.nvs_write_ms = a[1]; B.ota_ms = a[2]; ack(); esp_restart();
    case T_PANEL_SLEEP: { bool awake, asleep; epd_bench_sleep(&awake, &asleep); add("{\"reacts_awake\":%s,\"reacts_asleep\":%s}", awake ? "true" : "false", asleep ? "true" : "false"); break; }
    case T_HANGS: B.hangs = a[0]; break;
    case T_ARM: B.arm_timer = a[0]; B.arm_button = a[1]; break;
    case T_SCRUB: B.scrub_ms = a[0]; break;
    case T_MISS:                              // position in the list, so many times; the real picture stays as it is
        if (a[1] && a[0] >= g_store.count) { *ok = false; break; }
        B.misses = a[1]; B.miss_slot = a[1] ? g_store.order[a[0]] : 0;
        break;
    case T_DAMAGE:
        if (!damage_photos(a[0], a[1])) { *ok = false; break; }
        if (a[0] < 4) { ack(); esp_restart(); }                      // the list is read when starting
        break;
    case T_SETTINGS_DAMAGE: if (!damage_settings(a[0])) { *ok = false; break; } ack(); esp_restart();
    case T_PRESS: B.press_every = a[0]; B.press_down = a[1]; B.press_for = a[2]; break;       // ms, ms, s: for the next simulated waking period
    case T_CABLE: B.cable_ms = a[0]; break;                                                   // ms, for the next simulated waking period as well
    case T_HISTORY:                           // the simulated waking periods, oldest first: reason, ms awake, refreshes begun, 1 = ended in deep sleep
        add("[");
        for (uint32_t i = B.n > 16 ? B.n - 16 : 0, first = i; i < B.n; i++)
            add("%s[%u,%lu,%u,%u]", i == first ? "" : ",", B.history[i % 16].why, (unsigned long)B.history[i % 16].awake_ms, B.history[i % 16].draws, B.history[i % 16].slept);
        add("]");
        B.n = 0;
        break;
    default: *ok = false;
    }
    return true;
}
