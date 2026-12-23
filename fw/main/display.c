// SPDX-License-Identifier: MIT
#include "display.h"
#include "board.h"
#include "settings.h"
#include "sleep.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static uint8_t *s_buf;
static TaskHandle_t s_task;
static volatile bool s_busy;
static uint32_t s_id;
static bool s_low_power;
static RTC_DATA_ATTR display_result_t s_res;   // kept over deep sleep, so that INFO can report battery refreshes

static void task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        g_shown.refreshing = 1;
        g_shown.shown_id = s_id;
        if (s_id < SHOWN_WELCOME) g_shown.last_photo = s_id;
        shown_save();
        epd_stats_t st;
        bool ok = epd_show(s_buf, s_low_power, &st) == ESP_OK;
        g_shown.refreshing = 0;
        if (ok) g_shown.cut_off = 0;               // only a complete refresh proves that the battery can do it again
        g_shown.shown_id = ok ? s_id : 0;
        shown_save();
        sleep_add_draw();
        s_res = (display_result_t){ .ok = ok, .ever = true, .count = s_res.count + 1, .stats = st };
        s_busy = false;
    }
}

bool display_init(void)
{
    s_buf = heap_caps_malloc(FRAME_BYTES, MALLOC_CAP_DMA);
    return s_buf && xTaskCreate(task, "display", 4096, NULL, 4, &s_task) == pdPASS;
}

bool display_busy(void) { return s_busy; }
uint8_t *display_buffer(void) { return s_buf; }
display_result_t display_result(void) { return s_res; }

void display_start(uint32_t id, bool low_power)
{
    s_id = id;
    s_low_power = low_power;
    s_busy = true;
    xTaskNotifyGive(s_task);
}
