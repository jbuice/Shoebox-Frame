// SPDX-License-Identifier: MIT
#include "transport.h"
#include <stdarg.h>
#include <stdio.h>
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static proto_parser_t s_parser;
static uint8_t s_tx[PROTO_MAX_FRAME];
static SemaphoreHandle_t s_lock;
static int64_t s_last_rx;

// Log text goes out whole lines at a time, never into the middle of a frame. Nobody reading = text is dropped.
static int log_out(const char *fmt, va_list ap)
{
    char line[200];
    int n = vsnprintf(line, sizeof line, fmt, ap);
    if (n > (int)sizeof line - 1) n = sizeof line - 1;
    if (n > 0 && xPortInIsrContext() == 0 && xSemaphoreTake(s_lock, pdMS_TO_TICKS(20))) {
        usb_serial_jtag_write_bytes(line, (size_t)n, 0);
        xSemaphoreGive(s_lock);
    }
    return n;
}

bool transport_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    usb_serial_jtag_driver_config_t c = { .rx_buffer_size = 8192, .tx_buffer_size = 8192 };
    if (!s_lock || usb_serial_jtag_driver_install(&c)) return false;
    esp_log_set_vprintf(log_out);
    return true;
}

void transport_poll(proto_handler_t h, void *ctx, TickType_t wait)
{
    static uint8_t buf[256];      // small: whatever is in it gets handled before the main loop has its turn again
    int64_t end = esp_timer_get_time() + pdTICKS_TO_MS(wait) * 1000 + 300000;
    int n;
    // Endless input must not keep the main loop from its other work, nor from resetting the watchdog.
    while (esp_timer_get_time() < end && (n = usb_serial_jtag_read_bytes(buf, sizeof buf, wait)) > 0) {
        // A frame that stops arriving halfway must not swallow the next one.
        if (esp_timer_get_time() - s_last_rx > 1000000) proto_reset(&s_parser);
        s_last_rx = esp_timer_get_time();
        proto_feed(&s_parser, buf, (size_t)n, h, ctx);
        wait = 0;
    }
}

bool transport_send(uint8_t type, uint16_t seq, const void *payload, size_t len)
{
    if (!xSemaphoreTake(s_lock, pdMS_TO_TICKS(1000))) return false;      // held by others only while they hand a line of text to the driver
    size_t n = proto_build(s_tx, sizeof s_tx, type, seq, payload, len), sent = 0;
    while (sent < n) {
        size_t part = n - sent > 1024 ? 1024 : n - sent;
        int w = usb_serial_jtag_write_bytes(s_tx + sent, part, pdMS_TO_TICKS(500));
        if (w <= 0) break;   // the computer stopped reading
        sent += (size_t)w;
    }
    xSemaphoreGive(s_lock);
    return n && sent == n;
}

// ESP-IDF says "connected" from the start on, until four milliseconds have passed without a sign of life (usb_serial_jtag_connection_monitor.c)
bool transport_host_present(void) { return xTaskGetTickCount() >= pdMS_TO_TICKS(10) && usb_serial_jtag_is_connected(); }
uint32_t transport_bad_frames(void) { return s_parser.bad_crc; }
void transport_flush(void) { usb_serial_jtag_wait_tx_done(pdMS_TO_TICKS(500)); }
