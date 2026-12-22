// SPDX-License-Identifier: MIT
#include "store.h"
#include "esp_log.h"
#include "esp_partition.h"

store_t g_store;

static int rd(void *c, uint32_t o, void *b, uint32_t n) { return esp_partition_read(c, o, b, n); }
static int wr(void *c, uint32_t o, const void *b, uint32_t n) { return esp_partition_write(c, o, b, n); }
static int er(void *c, uint32_t o, uint32_t n) { return esp_partition_erase_range(c, o, n); }

st_err_t store_init(void)
{
    const esp_partition_t *p = esp_partition_find_first(0x41, 0x00, "photos");
    if (!p) { ESP_LOGE("store", "no photo partition"); return ST_ERR_ARG; }
    st_flash_t f = { .read = rd, .write = wr, .erase = er, .ctx = (void *)p, .size = p->size };
    st_err_t e = st_mount(&g_store, &f);
    ESP_LOGI("store", "%u photos, %u slots, err %d", g_store.count, g_store.slots, e);
    return e;
}
