// SPDX-License-Identifier: MIT
#include "store.h"
#include "bench.h"
#include "board.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

store_t g_store;
static int64_t s_tried;

// Everything the store does ends up here, and none of it can leave the photo area.
static bool inside(uint32_t o, uint32_t n) { return o <= PHOTOS_SIZE && n <= PHOTOS_SIZE - o; }
static int rd(void *c, uint32_t o, void *b, uint32_t n) { return !inside(o, n) || bench_read_fails() ? -1 : esp_partition_read(c, o, b, n); }
static int wr(void *c, uint32_t o, const void *b, uint32_t n) { return inside(o, n) ? esp_partition_write(c, o, b, n) : -1; }
static int er(void *c, uint32_t o, uint32_t n) { return inside(o, n) ? esp_partition_erase_range(c, o, n) : -1; }

static const esp_partition_t *photo_area(void)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, "storage");   // original table
    if (!p) p = esp_partition_find_first(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, "photos");                   // version 1.0
    return p && p->address == PHOTOS_OFFSET && p->size >= PHOTOS_SIZE ? p : NULL;
}

st_err_t store_init(void)
{
    const esp_partition_t *p = photo_area();
    if (!p) { ESP_LOGE("store", "no photo partition"); return ST_ERR_ARG; }
    st_flash_t f = { .read = rd, .write = wr, .erase = er, .ctx = (void *)p, .size = PHOTOS_SIZE };
    st_err_t e = ST_ERR_FLASH;
    for (int i = 0; i < 3 && e; i++) {
        if (i) vTaskDelay(pdMS_TO_TICKS(20));
        e = st_mount(&g_store, &f);
    }
    s_tried = esp_timer_get_time();
    if (e) ESP_LOGE("store", "photo memory cannot be read (%d): nothing will be changed", e);
    else ESP_LOGI("store", "%u photos, %u slots, %u to erase", g_store.count, g_store.slots, g_store.to_scrub);
    return e;
}

void store_recover(void)
{
    if (g_store.suspect || (!g_store.ready && esp_timer_get_time() - s_tried > 5000000)) store_init();
}
