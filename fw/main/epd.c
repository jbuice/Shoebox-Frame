/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* Panel driver for the PICPAK 4.2" 400x300 black/white/yellow/red e-paper (UC81xx-class controller).
 * Derived from open-picpak firmware/main/epd.c, Copyright (c) 2026 Jan-Stefan Janetzky, MPL-2.0.
 * Changes: errors and timeouts are reported, optional light sleep while busy, controller revision readback, the panel is
 * reset when it does not switch off, every step has a time limit, its pins are isolated in deep sleep, it is held in reset or put to sleep whenever
 * no refresh is running, a bench test for its sleep, and the register values are the ones found in the init table of this unit's own stock firmware (V1.1.21). */
#include "epd.h"
#include "board.h"
#include "kept_core.h"
#include "sleep.h"
#include <string.h>
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "epd";
// Time limits in milliseconds. Normal values on the test unit: reset, init and off below 100, power on about 100, refresh about 17,000.
enum { T_SPI = 1000, T_RESET = 2000, T_INIT = 2000, T_ON = 5000, T_REFRESH = 45000, T_OFF = 4000, T_REST = 1000 };
_Static_assert(T_SPI + 2 * T_RESET + T_INIT + T_ON + T_REFRESH + 2 * T_OFF + T_REST <= EPD_MAX_MS, "the sum of all steps");
#define HOST SPI2_HOST
static spi_device_handle_t s_dev;
static const int KEEP[] = { PIN_EPD_SCLK, PIN_EPD_MOSI, PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST, PIN_EPD_BUSY, PIN_IMU_CS, PIN_LED };

// The panel does not notice when the chip restarts: in the middle of a refresh it goes on by itself, and then keeps its high voltage on for good. So it is
// always in one of these states: refreshing (display.c watches the time), in its own deep sleep, or held in reset, which switches the voltage off.
// Only the second one is worth remembering, as long as the supply lasts. Anything else means: reset, and to sleep before the chip sleeps.
#define PANEL_MAGIC 0x45504431u
enum { PANEL_AWAKE, PANEL_ASLEEP, PANEL_RESTING, PANEL_LATER };      // RESTING: epd_rest is talking to it. LATER: the next start has to send it to sleep, see s_dip
static RTC_NOINIT_ATTR struct { uint32_t magic; uint8_t state, mute, pad[2]; uint32_t check; } K;       // mute: a start has ended in epd_rest, by a crash or a dip of the supply

static bool s_silent;                                   // in this start epd_rest has tried it already, without an answer. The next picture change begins anew
// The supply has failed just before this start. Does the panel do that to it, each time that it is let out of its reset? Nobody could know: the memory is gone, and a power failure is no
// crash that would be counted. So in such a start only a picture change lets it out, because that is written down before. For the rest the frame comes back within an hour (sleep_enter)
static bool s_dip;

static void note(uint8_t state) { K.state = state; KEPT_SEAL(K, PANEL_MAGIC); }

spi_host_device_t epd_spi_host(void) { return HOST; }
bool epd_asleep(void) { return K.state == PANEL_ASLEEP; }
bool epd_waits(void) { return K.state == PANEL_LATER; }

static void hold(void)
{
    gpio_set_level(PIN_EPD_RST, 0);
    gpio_config(&(gpio_config_t){ .pin_bit_mask = 1ULL << PIN_EPD_RST, .mode = GPIO_MODE_OUTPUT });
}
void epd_blind_off(void) { if (!KEPT_OK(K, PANEL_MAGIC) || !epd_asleep()) hold(); }

void epd_start(void)
{
    esp_reset_reason_t r = esp_reset_reason();
    if (!KEPT_OK(K, PANEL_MAGIC)) memset(&K, 0, sizeof K);
    // Then the panel had none either, for a moment. It stays like that until the frame has slept: a crash or a restart in between is not the hour that this has to wait
    s_dip = r == ESP_RST_POWERON || r == ESP_RST_BROWNOUT || r == ESP_RST_UNKNOWN || (epd_waits() && r != ESP_RST_DEEPSLEEP && !sleep_was_last_resort());
    // Or the frame has been in the loader of the chip: there the page holds the panel in its reset, and that wakes it up. What ends such a visit is the page or the watchdog that it has set.
    // (Not where that is the alarm clock: then each minute would begin with the panel)
    const bool loader = r == ESP_RST_USB || (r == ESP_RST_WDT && !sleep_was_last_resort());
    if (epd_asleep() && (s_dip || loader)) K.state = PANEL_AWAKE;
    if (K.state == PANEL_RESTING && r != ESP_RST_USB) K.mute = 1;
    if (epd_asleep()) return;                    // a reset would only wake it up
    note(epd_waits() ? PANEL_LATER : PANEL_AWAKE);
    hold();
}

esp_err_t epd_bus_init(void)
{
    if (s_dev) return ESP_OK;
    gpio_set_level(PIN_EPD_RST, epd_asleep());   // as it is: asleep, or held in reset
    gpio_set_level(PIN_IMU_CS, 1);
    gpio_config_t out = { .pin_bit_mask = 1ULL << PIN_EPD_DC | 1ULL << PIN_EPD_RST | 1ULL << PIN_IMU_CS,
                          .mode = GPIO_MODE_OUTPUT };
    ESP_RETURN_ON_ERROR(gpio_config(&out), TAG, "out pins");
    gpio_config_t in = { .pin_bit_mask = 1ULL << PIN_EPD_BUSY, .mode = GPIO_MODE_INPUT };
    ESP_RETURN_ON_ERROR(gpio_config(&in), TAG, "busy pin");
    spi_bus_config_t bus = { .mosi_io_num = PIN_EPD_MOSI, .miso_io_num = PIN_EPD_MISO, .sclk_io_num = PIN_EPD_SCLK,
                             .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = FRAME_BYTES + 16 };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(HOST, &bus, SPI_DMA_CH_AUTO), TAG, "bus");
    spi_device_interface_config_t dev = { .clock_speed_hz = 1000000, .mode = 0, .spics_io_num = PIN_EPD_CS,
                                          .queue_size = 1, .flags = SPI_DEVICE_HALFDUPLEX };
    ESP_RETURN_ON_ERROR(spi_bus_add_device(HOST, &dev, &s_dev), TAG, "device");
    // By default the chip floats its pins in light sleep. A floating RST would abort a refresh.
    for (size_t i = 0; i < sizeof KEEP / sizeof KEEP[0]; i++) gpio_sleep_sel_dis(KEEP[i]);
    return ESP_OK;
}

void epd_emergency_off(void) { gpio_set_level(PIN_EPD_RST, 0); }

void epd_pins_sleep(void) { for (size_t i = 0; i < sizeof KEEP / sizeof KEEP[0]; i++) gpio_sleep_sel_en(KEEP[i]); }

// Short transfers wait for the end in place, long ones let other tasks (USB) run. Both have a time limit. If it is reached, the driver
// still owns the transfer and the memory behind it: there is no way back but a restart.
// Only the wait for the bus before a short transfer has none, the driver does not offer it; that is what the watch in display.c is for.
static esp_err_t transfer(spi_transaction_t *t, bool whole_task)
{
    spi_transaction_t *done;
    esp_err_t e = whole_task ? spi_device_queue_trans(s_dev, t, pdMS_TO_TICKS(T_SPI)) : spi_device_polling_start(s_dev, t, portMAX_DELAY);
    if (e) return e;
    e = whole_task ? spi_device_get_trans_result(s_dev, &done, pdMS_TO_TICKS(T_SPI)) : spi_device_polling_end(s_dev, pdMS_TO_TICKS(T_SPI));
    if (e == ESP_ERR_TIMEOUT) { epd_emergency_off(); abort(); }
    return e;
}

static esp_err_t send(uint8_t cmd, const void *data, size_t len)
{
    gpio_set_level(PIN_EPD_DC, 0);
    spi_transaction_t c = { .length = 8, .flags = SPI_TRANS_USE_TXDATA, .tx_data = { cmd } };
    ESP_RETURN_ON_ERROR(transfer(&c, false), TAG, "cmd %02x", cmd);
    if (!len) return ESP_OK;
    gpio_set_level(PIN_EPD_DC, 1);
    spi_transaction_t d = { .length = 8 * len };
    if (len <= 4) {
        d.flags = SPI_TRANS_USE_TXDATA;
        memcpy(d.tx_data, data, len);
    } else {
        d.tx_buffer = data;
    }
    return transfer(&d, len > 64);
}

static bool ready(void) { return gpio_get_level(PIN_EPD_BUSY) != 0; }

static esp_err_t wait_ready(const char *what, uint32_t timeout_ms, const volatile bool *low_power, uint32_t *took_ms)
{
    int64_t t0 = esp_timer_get_time();
    bool ok;
    while (!(ok = ready()) && esp_timer_get_time() - t0 < (int64_t)timeout_ms * 1000) {
        if (low_power && *low_power) sleep_light(PIN_EPD_BUSY);
        else vTaskDelay(pdMS_TO_TICKS(10));
    }
    uint32_t ms = (uint32_t)((esp_timer_get_time() - t0) / 1000);
    if (took_ms) *took_ms = ms;
    if (!ok) {
        ESP_LOGE(TAG, "%s: panel still busy after %lu ms", what, (unsigned long)ms);
        return ESP_ERR_TIMEOUT;
    }
    ESP_LOGI(TAG, "%s: %lu ms", what, (unsigned long)ms);
    return ESP_OK;
}

typedef struct { uint8_t cmd, len, data[8]; } reg_t;
static const reg_t INIT[] = {
    { 0x00, 2, { 0x07, 0x29 } },              // PSR   panel setting
    { 0x01, 2, { 0x07, 0x00 } },              // PWR   power setting
    { 0x03, 3, { 0x10, 0x54, 0x44 } },        // POFS  power-off sequence
    { 0x06, 3, { 0xC0, 0xC0, 0xC0 } },        // BTST  booster soft start
    { 0x30, 1, { 0x08 } },                    // PLL   frame rate
    { 0x41, 1, { 0x00 } },                    // TSE   temperature sensor: internal
    { 0x50, 1, { 0x37 } },                    // CDI   data interval
    { 0x61, 4, { EPD_W >> 8, EPD_W & 0xFF, EPD_H >> 8, EPD_H & 0xFF } },   // TRES  resolution
    { 0x65, 4, { 0, 0, 0, 0 } },              // GSST  start position
    { 0xE3, 1, { 0x22 } },                    // PWS   power saving
    { 0xE7, 1, { 0x1C } }, { 0xE9, 1, { 0x01 } }, { 0xFF, 1, { 0xA5 } },     // vendor registers from here on
    { 0xEF, 8, { 0x01, 0x32, 0x08, 0x32, 0x0A, 0x32, 0x0F, 0x19 } },
    { 0xFD, 1, { 0x01 } }, { 0xE8, 1, { 0x00 } }, { 0xDF, 1, { 0x3C } }, { 0xDC, 1, { 0x00 } },
    { 0xDD, 1, { 0x01 } }, { 0xDE, 1, { 0x14 } }, { 0xFF, 1, { 0xE3 } },
};

static void read_rev(uint8_t rev[3])
{
    gpio_set_level(PIN_EPD_DC, 1);
    spi_transaction_ext_t t = { .base = { .flags = SPI_TRANS_USE_RXDATA | SPI_TRANS_CS_KEEP_ACTIVE, .rxlength = 24 } };
    // Command and answer must share one chip-select window: hold the bus and keep CS low in between.
    if (spi_device_acquire_bus(s_dev, portMAX_DELAY)) return;
    gpio_set_level(PIN_EPD_DC, 0);
    spi_transaction_t c = { .length = 8, .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_CS_KEEP_ACTIVE, .tx_data = { 0x70 } };
    esp_err_t e = transfer(&c, false);
    gpio_set_level(PIN_EPD_DC, 1);
    t.base.flags = SPI_TRANS_USE_RXDATA;
    if (!e) e = transfer(&t.base, false);
    spi_device_release_bus(s_dev);
    if (!e) memcpy(rev, t.base.rx_data, 3);
}

static void hard_reset(uint8_t state)
{
    note(state);
    gpio_set_level(PIN_EPD_RST, 1); vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_EPD_RST, 0); vTaskDelay(pdMS_TO_TICKS(20));
    gpio_set_level(PIN_EPD_RST, 1); vTaskDelay(pdMS_TO_TICKS(20));
}

// High voltage off, then the controller's own deep sleep. A panel that is still at work (a drawing takes longer in the cold) takes no commands: "off" would be lost,
// and when it is ready at last that would look like the answer.
static esp_err_t off_and_sleep(void)
{
    esp_err_t e = ready() ? send(0x02, (const uint8_t[]){ 0x00 }, 1) : ESP_ERR_INVALID_STATE;
    vTaskDelay(pdMS_TO_TICKS(2));
    if (!e) e = wait_ready("power off", T_OFF, NULL, NULL);
    esp_err_t d = send(0x07, (const uint8_t[]){ 0xA5 }, 1);
    return e ? e : d;
}

// If it does not confirm the first time, a reset switches the high voltage off as well. If it does not after that either, it stays in reset.
static esp_err_t switch_off(void)
{
    esp_err_t e = off_and_sleep();
    if (e) {
        hard_reset(PANEL_AWAKE);
        e = wait_ready("reset", T_RESET, NULL, NULL);
        if (!e) e = off_and_sleep();
    }
    if (e) epd_emergency_off();
    else { K.mute = 0; note(PANEL_ASLEEP); }
    return e;
}

void epd_leave_alone(bool for_good) { s_silent = true; K.mute |= for_good; note(K.state); }

// While the chip sleeps nothing holds the reset line (sleep.c isolates all pins): a panel that was only reset would stand by all the time.
bool epd_rest(void)
{
    if (epd_asleep()) return true;
    bool ok = false;
    if (s_dip && !K.mute) note(PANEL_LATER);
    else if (!K.mute && !s_silent && !epd_bus_init()) {
        hard_reset(PANEL_RESTING);               // from the first moment: if it crashes here every time, the next start leaves this out
        ok = wait_ready("reset", T_RESET, NULL, NULL) == ESP_OK && off_and_sleep() == ESP_OK;
        note(ok ? PANEL_ASLEEP : PANEL_AWAKE);
        s_silent = !ok;
    }
    if (!ok) epd_emergency_off();
    return ok;
}

#ifdef PICPAK_BENCH
static bool reacts(void)   // a panel that listens to "power on" reports busy, then ready. Asleep it holds the line low for good.
{
    bool before = ready(), low = false;
    send(0x04, NULL, 0);
    for (int i = 0; i < 300 && !low; i++) { esp_rom_delay_us(100); low = !ready(); }
    bool done = low && wait_ready("bench power on", 1000, NULL, NULL) == ESP_OK;
    ESP_LOGI(TAG, "bench: ready before %d, went busy %d, done %d", before, low, done); return done;
}
void epd_bench_sleep(bool *awake, bool *asleep)
{
    *awake = false; *asleep = true;
    if (epd_bus_init()) return;
    hard_reset(PANEL_AWAKE);
    if (wait_ready("reset", T_RESET, NULL, NULL)) return;
    for (size_t i = 0; i < sizeof INIT / sizeof INIT[0]; i++) send(INIT[i].cmd, INIT[i].data, INIT[i].len);
    *awake = reacts();
    if (switch_off()) return;
    vTaskDelay(pdMS_TO_TICKS(50));
    *asleep = reacts();
    hard_reset(PANEL_AWAKE); switch_off();                  // whatever the test did, the panel ends switched off
}
#endif

static esp_err_t run(const uint8_t *frame, const volatile bool *low_power, epd_stats_t *st)
{
    hard_reset(PANEL_AWAKE);
    ESP_RETURN_ON_ERROR(wait_ready("reset", T_RESET, NULL, NULL), TAG, "reset");
    read_rev(st->rev);
    for (size_t i = 0; i < sizeof INIT / sizeof INIT[0]; i++)
        ESP_RETURN_ON_ERROR(send(INIT[i].cmd, INIT[i].data, INIT[i].len), TAG, "init");
    ESP_RETURN_ON_ERROR(wait_ready("init", T_INIT, NULL, NULL), TAG, "init busy");
    ESP_RETURN_ON_ERROR(send(0x10, frame, FRAME_BYTES), TAG, "data");
    ESP_RETURN_ON_ERROR(send(0x04, NULL, 0), TAG, "power on");
    vTaskDelay(pdMS_TO_TICKS(2));
    ESP_RETURN_ON_ERROR(wait_ready("power on", T_ON, NULL, &st->power_on_ms), TAG, "power on busy");
    ESP_RETURN_ON_ERROR(send(0x12, (const uint8_t[]){ 0x00 }, 1), TAG, "refresh");
    vTaskDelay(pdMS_TO_TICKS(2));
    return wait_ready("refresh", T_REFRESH, low_power, &st->refresh_ms);
}

esp_err_t epd_show(const uint8_t *frame, const volatile bool *low_power, void (*complete)(void), epd_stats_t *stats)
{
    epd_stats_t st = { 0 };
    int64_t t0 = esp_timer_get_time();
    s_silent = s_dip = false;
    esp_err_t e = epd_bus_init();
    if (!e) {
        e = run(frame, low_power, &st);
        // A picture change takes many seconds. "Done" almost at once means the panel never ran it.
        if (!e && st.refresh_ms < 1000) {
            ESP_LOGE(TAG, "refresh finished after only %lu ms: panel not responding", (unsigned long)st.refresh_ms);
            e = ESP_ERR_INVALID_RESPONSE;
        }
        if (!e && complete) complete();
        st.off = !switch_off();                  // always, also after an error. If it fails the picture is there all the same, and epd_rest tries it again
    }
    st.total_ms = (uint32_t)((esp_timer_get_time() - t0) / 1000);
    ESP_LOGI(TAG, "show: %s, %lu ms, rev %02x%02x%02x", esp_err_to_name(e), (unsigned long)st.total_ms,
             st.rev[0], st.rev[1], st.rev[2]);
    if (stats) *stats = st;
    return e;
}
