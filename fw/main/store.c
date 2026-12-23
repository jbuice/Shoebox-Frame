// SPDX-License-Identifier: MIT
#include "store.h"
#include "bench.h"
#include "board.h"
#include "settings.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

store_t g_store;
static int64_t s_tried = -60000000;
static bool s_again, s_lost, s_allowed;

// Everything the store does ends up here, and none of it can leave the photo area.
static bool inside(uint32_t o, uint32_t n) { return o <= PHOTOS_SIZE && n <= PHOTOS_SIZE - o; }
static int rd(void *c, uint32_t o, void *b, uint32_t n) { return !inside(o, n) || bench_read_fails(o, n) ? -1 : esp_partition_read(c, o, b, n); }
static int wr(void *c, uint32_t o, const void *b, uint32_t n) { return s_allowed && inside(o, n) && !bench_write_fails(o) ? esp_partition_write(c, o, b, n) : -1; }
static int er(void *c, uint32_t o, uint32_t n) { return s_allowed && inside(o, n) && !bench_write_fails(o) ? esp_partition_erase_range(c, o, n) : -1; }

static bool photo_area(st_flash_t *f)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, "storage");   // original table
    if (!p) p = esp_partition_find_first(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, "photos");                   // version 1.0
    if (!p || p->address != PHOTOS_OFFSET || p->size < PHOTOS_SIZE) { ESP_LOGE("store", "no photo partition"); return false; }
    *f = (st_flash_t){ .read = rd, .write = wr, .erase = er, .ctx = (void *)p, .size = PHOTOS_SIZE, .used = settings_store_used(), .random = esp_random };
    return true;
}

bool store_has_list(void)
{
    st_flash_t f;
    uint32_t first;
    bool has = false;
    if (!photo_area(&f)) return false;
    for (uint32_t i = 0; i < ST_INDEX_SECTORS && !has; i++) has = !rd(f.ctx, i * ST_SECTOR, &first, sizeof first) && st_is_list(first);
    return has;
}

st_err_t store_init(void)
{
    st_flash_t f;
    if (!photo_area(&f)) return ST_ERR_ARG;
    st_err_t e = ST_ERR_FLASH;
    for (int i = 0; i < 3 && e; i++) {
        if (i) vTaskDelay(pdMS_TO_TICKS(20));
        e = st_mount(&g_store, &f);
    }
    s_tried = esp_timer_get_time();
    s_lost = e == ST_ERR_LOST;
    if (!e && g_store.first) {
        uint32_t shown, photo;
        settings_old_screen(&shown, &photo);
        st_import(&g_store, shown, photo);
    }
    if (e) ESP_LOGE("store", "photo memory cannot be read (%d): nothing will be changed", e);
    else ESP_LOGI("store", "%u photos, %u slots, %u to erase", g_store.count, g_store.slots, g_store.to_scrub);
    return e;
}

void store_recover(void)
{
    // At once, but not again and again: a flash that takes no record must not be worn out by trying.
    int64_t since = esp_timer_get_time() - s_tried;
    if (g_store.suspect ? since > (s_again ? 5000000 : 0) : !g_store.ready && since > 5000000) { s_again = since < 60000000; store_init(); }
}

bool store_works(void) { return g_store.ready && !g_store.suspect; }

bool store_settle(void)
{
    for (int i = 0; i < 2; i++) {                // the first new record may find the sector out that does not take any
        esp_task_wdt_reset();                    // up to 16 sectors to erase
        if (!store_works()) store_recover();
        if (!store_works() || st_settled(&g_store)) break;
        if (!s_allowed) return false;
        st_settle(&g_store);
    }
    return store_works();
}
bool store_lost(void) { return s_lost; }
void store_allow(bool on) { s_allowed = on; }

st_err_t store_start_over(void)
{
    st_flash_t f;
    if (!s_allowed) return ST_ERR_CLOSED;
    if (!photo_area(&f)) return ST_ERR_ARG;
    st_err_t e = st_start_over(&g_store, &f);
    s_tried = esp_timer_get_time();
    if (e) ESP_LOGE("store", "deleting everything has failed (%d)", e);
    else s_lost = false;                         // otherwise it stays as it was, and the owner can try again
    return e;
}
