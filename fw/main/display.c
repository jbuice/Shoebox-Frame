// SPDX-License-Identifier: MIT
#include "display.h"
#include "bench.h"
#include "board.h"
#include "sleep.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdlib.h>

static uint8_t *s_buf;
static TaskHandle_t s_task;
static volatile bool s_busy;
static volatile bool s_low_power;
static esp_timer_handle_t s_watch;
static RTC_DATA_ATTR display_result_t s_res;   // kept over deep sleep, so that INFO can report battery refreshes

static void too_late(void *arg)
{
    if (!s_busy) return;
    epd_emergency_off();
    esp_rom_printf("display: no end of the refresh, restarting\n");
    abort();
}

static void task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        epd_stats_t st = { 0 };
        int fault = bench_panel();
        while (fault == 2) vTaskDelay(pdMS_TO_TICKS(1000));
        bool ok = epd_show(s_buf, &s_low_power, &st) == ESP_OK && !fault;
        esp_timer_stop(s_watch);
        sleep_add_draw();
        s_res = (display_result_t){ .ok = ok, .ever = true, .count = s_res.count + 1, .stats = st };
        s_busy = false;
    }
}

bool display_init(void)
{
    s_buf = heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_DMA);
    const esp_timer_create_args_t a = { .callback = too_late, .name = "panel" };
    return s_buf && !esp_timer_create(&a, &s_watch) && xTaskCreate(task, "display", 4096, NULL, 4, &s_task) == pdPASS;
}

bool display_busy(void) { return s_busy; }
uint8_t *display_buffer(void) { return s_buf; }
display_result_t display_result(void) { return s_res; }

void display_low_power(void) { s_low_power = true; }

void display_start(bool low_power)
{
    s_low_power = low_power;
    s_busy = true;
    if (esp_timer_start_once(s_watch, (EPD_MAX_MS + 10000) * 1000ull)) abort();      // never without the watch
    xTaskNotifyGive(s_task);
}
