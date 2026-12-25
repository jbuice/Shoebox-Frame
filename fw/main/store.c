// SPDX-License-Identifier: MIT
#include "store.h"
#include "bench.h"
#include "board.h"
#include "note.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

store_t g_store;
static int64_t s_tried = -60000000;
static bool s_again, s_allowed;
static st_err_t s_last = ST_ERR_CLOSED;         // what the last look has shown

// Everything the store does ends up here, and none of it can leave the photo area.
static bool inside(uint32_t o, uint32_t n) { return o <= PHOTOS_SIZE && n <= PHOTOS_SIZE - o; }
static int rd(void *c, uint32_t o, void *b, uint32_t n) { return !inside(o, n) || bench_read_fails(o, n) ? -1 : esp_partition_read(c, o, b, n); }
static int wr(void *c, uint32_t o, const void *b, uint32_t n) { return s_allowed && inside(o, n) && !bench_write_fails(o) ? esp_partition_write(c, o, b, n) : -1; }
// Erasing is what takes long here: up to 0.4 s for a sector, say the data sheets, and a new list in which one sector takes nothing any more needs up to 53 of them in a row (story slow_list). So the watchdog of the
// tasks, which waits for 15 s, is fed with each one, and nobody has to count them. All of the store runs in the main task, the one that it watches. A loop without an end is ended all the same, by the chip's own
// watchdog: that one is fed only in the loops of main.c, when a computer is there (sleep_watch_again), and waits for AWAKE_END_MS
static int er(void *c, uint32_t o, uint32_t n)
{
    esp_task_wdt_reset();
    return s_allowed && inside(o, n) && !bench_write_fails(o) ? esp_partition_erase_range(c, o, n) : -1;
}

static bool photo_area(st_flash_t *f)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, "storage");   // original table
    if (!p) p = esp_partition_find_first(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, "photos");                   // version 1.0
    if (!p || p->address != PHOTOS_OFFSET || p->size < PHOTOS_SIZE) { ESP_LOGE("store", "no photo partition"); return false; }
    const note_t *n = note_get();
    uint32_t least = settings_list_from();
    if (n && n->records > least) least = n->records;
    *f = (st_flash_t){ .read = rd, .write = wr, .erase = er, .ctx = (void *)p, .size = PHOTOS_SIZE,
                       .none_yet = settings_photos() == PHOTOS_NONE_YET, .at_least = least, .random = esp_random };
    return true;
}

static st_err_t seen(st_err_t e)
{
    s_last = e;
    s_tried = esp_timer_get_time();
    if (e == ST_ERR_NEW) ESP_LOGI("store", "no list of photos yet");
    else if (e) ESP_LOGE("store", "the photo list cannot be read (%d): nothing will be changed", e);
    else ESP_LOGI("store", "%u photos, %u slots, %u to erase", g_store.count, g_store.slots, g_store.to_scrub);
    return e;
}

st_err_t store_init(void)
{
    st_flash_t f;
    st_err_t e = ST_ERR_FLASH;
    for (int i = 0; i < 3 && e; i++) {
        if (i) vTaskDelay(pdMS_TO_TICKS(20));
        if (!photo_area(&f)) return seen(ST_ERR_ARG);
        e = st_mount(&g_store, &f);
    }
    return seen(e);
}

void store_recover(void)
{
    // At once, but not again and again: a flash that takes no record must not be worn out by trying.
    // (A list that is there, but older than the settings know by now, does not count any more. The right one, or none, is found by one more look)
    int64_t since = esp_timer_get_time() - s_tried;
    if (g_store.suspect ? since > (s_again ? 5000000 : 0) : g_store.ready || since > 5000000) { s_again = since < 60000000; store_init(); }
}

bool store_works(void) { return g_store.ready && !g_store.suspect && g_store.index_seq >= settings_list_from(); }
bool store_is_new(void) { return !store_works() && s_last == ST_ERR_NEW && settings_photos() == PHOTOS_NONE_YET; }
bool store_lost(void) { return !store_works() && s_last == ST_ERR_LOST && settings_photos() != PHOTOS_UNKNOWN; }

bool store_settle(void)
{
    for (int i = 0; i < 2; i++) {                // the first new record may find the sector out that does not take any
        if (!store_works()) store_recover();
        if (!store_works() || st_settled(&g_store)) break;
        if (!s_allowed) return false;
        st_settle(&g_store);
    }
    return store_works();
}
void store_allow(bool on) { s_allowed = on; }

static st_err_t anew(st_err_t (*how)(store_t *, const st_flash_t *))
{
    st_flash_t f;
    if (!s_allowed) return ST_ERR_CLOSED;
    if (!photo_area(&f)) return ST_ERR_ARG;
    return seen(how(&g_store, &f));              // if that has failed it can be tried again
}

st_err_t store_begin(void) { return anew(st_begin); }
st_err_t store_start_over(void) { return anew(st_start_over); }

void store_keep_number(bool asked)
{
    if (!store_works() || !(asked || st_begun_since(&g_store, settings_list_from()))) return;
    settings_list_begins(g_store.index_seq, asked);
}
