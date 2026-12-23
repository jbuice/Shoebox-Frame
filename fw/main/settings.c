// SPDX-License-Identifier: MIT
#include "settings.h"
#include "bench.h"
#include "board.h"
#include "proto_core.h"
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "nvs.h"
#include "nvs_flash.h"

#define PART "cfg"
#define SPACE "picpak"
#define DEFAULTS { .interval_s = DAILY_S, .shuffle = 0, .battery_mark = 1, .name = "", .daily_min = 8 * 60 }
settings_t g_settings = DEFAULTS;
static esp_partition_t *s_part;                         // read-only except inside put() and settings_reset()
static bool s_loaded, s_save_failed, s_used, s_allowed, s_proven;

bool settings_loaded(void) { return s_loaded; }
bool settings_ok(void) { return s_loaded && !s_save_failed; }
void settings_allow(bool on) { s_allowed = on; }

// ---- reading ----
// The values are kept by NVS, the storage library of ESP-IDF, but it is only used to change them. What it cannot read at the moment it erases, and
// calls it "never written" (nvs_page.cpp: findItem, readVariableLengthItemData; nvs_storage.cpp: eraseOrphanDataBlobs). Forbidden to write, it
// still says so after a disturbed reading. So reading is done here, from the raw sectors: it changes nothing, and "never written" is certain.
// Layout (ESP-IDF Programming Guide, NVS, "Internals"): a sector has a header, two bits of state for each of its 126 entries, then the entries of
// 32 bytes. A value is a data item with the bytes after it and an index item, written last. There is only one namespace here.
#define SECTOR    4096u
#define ENTRIES   126
#define VALUE_MAX 128u
#define NVS_CRC(crc, p, n) crc32_update(crc, p, n)      // begins with 0xFFFFFFFF
enum { ENTRY_ERASED = 0, ENTRY_WRITTEN = 2, ENTRY_FREE = 3 };
enum { ITEM_NAME = 0x01, ITEM_DATA = 0x42, ITEM_INDEX = 0x48 };
#define PAGE_ACTIVE 0xFFFFFFFEu
#define PAGE_FULL   0xFFFFFFFCu
#define PAGE_MOVING 0xFFFFFFF8u                         // being copied to another sector, then erased

static bool blank(const uint8_t *p, size_t n) { while (n && *p == 0xFF) { p++; n--; } return !n; }
static int entry(const uint8_t *page, int i) { return page[32 + i / 4] >> 2 * (i % 4) & 3; }

typedef struct {
    const uint8_t *index, *data[2];     // the newest value of the key. data: NVS writes a new value under the other one of two numbers
    bool doubt;                         // "never written" would not be certain
    bool disorder;                      // NVS must not run: it would take items in use for remains, and erase them
    bool named;                         // the name of our namespace is there; without it NVS, and so every earlier version, would find nothing
} scan_t;

// Looks at everything in an image of the storage. Doubt: a sector or an item in use cannot be read, or an index item with this key is left in whatever
// state (erasing only changes the two bits, the item stays until its sector is needed again; and one wrong bit makes an item look erased or free).
// A data item alone proves nothing: the first saving may have been cut off after it. Disorder is what no power cut can leave behind, only wrong bits.
static scan_t scan(const uint8_t *img, const char *key)
{
    scan_t r = { 0 };
    char name[16] = { 0 };
    const uint8_t *seen[16];
    uint32_t index_seq = 0, data_seq[2] = { 0, 0 };
    int n = 0;
    memcpy(name, key, strnlen(key, sizeof name - 1));
    for (const uint8_t *page = img; page < img + s_part->size; page += SECTOR) {
        uint32_t state = rd32(page), seq = rd32(page + 4);
        if ((state != PAGE_ACTIVE && state != PAGE_FULL && state != PAGE_MOVING) || page[8] != 0xFE || NVS_CRC(0xFFFFFFFF, page + 4, 24) != rd32(page + 28)) {
            r.doubt |= !blank(page + 32, SECTOR - 32);           // cut off while the header was written: there is nothing in it yet
            continue;
        }
        bool end = false;                                        // after the first free entry there can only be free ones
        int rest = 0;                                            // up to here: bytes of an erased item, which a power cut may have left in use
        for (int i = 0, span; i < ENTRIES; i += span) {
            const uint8_t *e = page + 64 + 32 * i;
            int st = entry(page, i), v = e[3] >> 7;
            bool mine = !memcmp(e + 8, name, sizeof name), whole = true;
            bool item = e[2] && e[2] <= ENTRIES - i && NVS_CRC(NVS_CRC(0xFFFFFFFF, e, 4), e + 8, 24) == rd32(e + 4);
            span = item && st == ENTRY_WRITTEN ? e[2] : 1;
            if (st != ENTRY_FREE && (end || st == 1 || (st == ENTRY_WRITTEN && !item && i >= rest))) r.disorder = true;
            for (int k = 0; k < span; k++) { whole &= entry(page, i + k) == ENTRY_WRITTEN; end |= entry(page, i + k) == ENTRY_FREE; }
            if (st != ENTRY_WRITTEN) r.doubt |= mine && e[1] == ITEM_INDEX;
            if (st == ENTRY_ERASED && item) rest = i + e[2];
            if (st != ENTRY_WRITTEN || !item) continue;
            r.named |= !e[0] && e[1] == ITEM_NAME && !strncmp((const char *)e + 8, SPACE, 16);
            if (mine && e[1] == ITEM_DATA && whole && !(e[3] & 0x7F) && seq >= data_seq[v]) { r.data[v] = e; data_seq[v] = seq; }
            if (e[1] != ITEM_INDEX) continue;
            if (mine && seq >= index_seq) { r.index = e; index_seq = seq; }
            if (state == PAGE_MOVING) continue;                  // its copies are in another sector
            for (int k = 0; k < n; k++) r.disorder |= !memcmp(seen[k] + 8, e + 8, 16) && seen[k][29] == e[29];
            if (n < 16) seen[n++] = e;
        }
    }
    r.doubt |= r.disorder;
    return r;
}

// The newest value of a key. CFG_ABSENT: certainly never written.
static cfg_t find(const uint8_t *img, const char *key, uint8_t *value, size_t *len)
{
    scan_t r = scan(img, key);
    if (!r.index) return r.doubt ? CFG_FAIL : CFG_ABSENT;
    const uint8_t *d = r.data[r.index[29] >> 7];
    uint32_t n = rd32(r.index + 24);
    if (!d || r.index[28] != 1 || n > VALUE_MAX || rd16(d + 24) != n || 32u * (d[2] - 1u) < n || NVS_CRC(0xFFFFFFFF, d + 32, n) != rd32(d + 28)) return CFG_FAIL;
    memcpy(value, d + 32, n);
    *len = n;
    return CFG_OK;
}

// The whole storage, read until two readings in a row agree. If it looks blank from end to end, the flash must show that it can say something else:
// our own program begins with E9.
static bool read_all(uint8_t *img)
{
    uint8_t again[256], first = 0;
    bool same = false;
    if (bench_nvs_fails(false)) return false;
    for (int tries = 0; tries < 5 && !same; tries++) {
        memset(img, 0, s_part->size);
        same = esp_partition_read(s_part, 0, img, s_part->size) == ESP_OK;
        for (size_t o = 0; o < s_part->size && same; o += sizeof again) {
            memset(again, ~img[o], sizeof again);
            same = esp_partition_read(s_part, o, again, sizeof again) == ESP_OK && !memcmp(img + o, again, sizeof again);
        }
    }
    if (!same || !blank(img, s_part->size)) return same;
    const esp_partition_t *me = esp_ota_get_running_partition();
    return me && esp_partition_read(me, 0, &first, 1) == ESP_OK && first == 0xE9;
}

static uint8_t *image(void)                             // NULL = cannot be read. To be freed
{
    uint8_t *img = s_part ? malloc(s_part->size) : NULL;
    if (img && read_all(img)) return img;
    free(img);
    return NULL;
}

cfg_t cfg_get(const char *key, void *buf, size_t cap, size_t *len)
{
    uint8_t *img = image(), v[VALUE_MAX];
    size_t n = 0;
    cfg_t r = img ? find(img, key, v, &n) : CFG_FAIL;
    free(img);
    if (r == CFG_OK && n > cap) r = CFG_FAIL;
    if (r != CFG_OK) return r;
    memcpy(buf, v, n);
    if (len) *len = n;
    return CFG_OK;
}

// The saved settings have a frame of their own around them. Versions 1.1 and 1.2 stored the bare 104 bytes, version 1.0 only 48 of them, without the
// later daylight saving changes.
typedef struct { uint32_t magic; uint16_t format, len; settings_t s; uint32_t crc; } record_t;
#define RECORD_MAGIC 0x53435050u                        // "PPCS"
#define LEN_V1_0 48
_Static_assert(sizeof(record_t) == 116 && sizeof(record_t) <= VALUE_MAX, "fits, no padding");

// false = not ours, damaged, or something that no version has ever saved. Nothing is corrected.
static bool unpack(const uint8_t *v, size_t n, settings_t *s)
{
    record_t r;
    char name[NAME_MAX_LEN];
    if (n == sizeof r) {
        memcpy(&r, v, n);
        if (r.magic != RECORD_MAGIC || r.format != 1 || r.len != sizeof r.s || r.crc != crc32_update(0, &r, offsetof(record_t, crc))) return false;
        *s = r.s;
    } else if (n == sizeof *s || n == LEN_V1_0) {
        *s = (settings_t)DEFAULTS;
        memcpy(s, v, n);
    } else return false;
    if (s->name[NAME_MAX_LEN - 1]) return false;
    sanitize_text(name, s->name, sizeof name);
    return interval_ok(s->interval_s) && s->shuffle <= 1 && s->battery_mark <= 1 && s->daily_min < 24 * 60 && local_time_ok(&s->local) && !memcmp(name, s->name, sizeof name);
}

static cfg_t saved(const uint8_t *img, settings_t *s)   // CFG_ABSENT: none have ever been saved, *s = the defaults
{
    uint8_t v[VALUE_MAX];
    size_t n = 0;
    cfg_t r = find(img, "settings", v, &n);
    if (r == CFG_ABSENT) *s = (settings_t)DEFAULTS;
    return r == CFG_OK && !unpack(v, n, s) ? CFG_FAIL : r;
}

// ---- writing ----
static const char *const KEYS[] = { "settings", "store", "app", "crashes", "shown", "proof" };      // all that any version has ever stored

static bool holds(const uint8_t *img, const char *key, const void *value, size_t len)
{
    uint8_t v[VALUE_MAX];
    size_t n = 0;
    return find(img, key, v, &n) == CFG_OK && n == len && !memcmp(v, value, n);
}

static bool same(const uint8_t *old, const uint8_t *now, const char *key)     // does the storage say the same about it as before?
{
    uint8_t v[VALUE_MAX];
    size_t n = 0;
    cfg_t was = find(old, key, v, &n);
    return was == CFG_FAIL || (was == CFG_OK ? holds(now, key, v, n) : find(now, key, v, &n) == CFG_ABSENT);
}

static void nvs_store(const char *key, const void *value, size_t len)
{
    nvs_handle_t h;
    esp_err_t e = nvs_flash_init_partition(PART);
    if (!e) e = nvs_open_from_partition(PART, SPACE, NVS_READWRITE, &h);
    if (!e) {
        e = nvs_set_blob(h, key, value, len);
        if (!e) e = nvs_commit(h);
        nvs_close(h);
    }
    nvs_flash_deinit_partition(PART);
    if (e) ESP_LOGE("cfg", "saving %s: %s", key, esp_err_to_name(e));
}

// The only place where a value is changed, and the only one where NVS runs. It writes more than it is asked to: on opening it finishes what a power cut
// has interrupted, moves values to other sectors, and erases what it cannot read just then. So it is let in only while everything is in order, and there
// is a copy from before. What NVS says about its work does not count, only what is read afterwards. If anything else has changed, the copy is put back.
static bool put(const char *key, const void *value, size_t len)
{
    uint8_t *old = image(), *now = s_part ? malloc(s_part->size) : NULL;
    settings_t s;
    bool ok = false;
    // Nothing is written next to settings that cannot be used: they may be readable again later, or the owner decides (settings_reset).
    bool may = old && now && len <= VALUE_MAX && !bench_nvs_fails(true) && saved(old, &s) != CFG_FAIL && !scan(old, key).disorder;
    if (may && !(ok = holds(old, key, value, len))) {
        // Free entries hold nothing: a bit that only reads wrong there must not be made a lasting one by putting the copy back.
        for (uint8_t *page = old; page < old + s_part->size; page += SECTOR)
            for (int i = 0; i < ENTRIES; i++) if (entry(page, i) == ENTRY_FREE) memset(page + 64 + 32 * i, 0xFF, 32);
        s_part->readonly = false;
        nvs_store(key, value, len);
        for (int tries = 0; tries < 3; tries++) {
            bool readable = read_all(now);
            scan_t r = readable ? scan(now, key) : (scan_t){ 0 };
            bool whole = r.named && !r.disorder;
            ok = whole && holds(now, key, value, len);
            for (size_t i = 0; i < sizeof KEYS / sizeof *KEYS && whole; i++) whole = (ok && !strcmp(KEYS[i], key)) || same(old, now, KEYS[i]);
            if (whole) break;
            ok = false;
            for (size_t o = 0; o < s_part->size; o += SECTOR)
                if ((!readable || memcmp(old + o, now + o, SECTOR)) && !esp_partition_erase_range(s_part, o, SECTOR)) esp_partition_write(s_part, o, old + o, SECTOR);
        }
        s_part->readonly = true;
    }
    free(old);
    free(now);
    return ok;
}

bool cfg_set(const char *key, const void *buf, size_t len)
{
    if (!s_allowed) return false;                       // a refusal, not a failure
    s_save_failed = !put(key, buf, len);
    if (s_save_failed) ESP_LOGE("cfg", "%s not saved", key);
    return !s_save_failed;
}

bool settings_prove(void)
{
    uint32_t proof = esp_random();
    settings_t s;
    if (s_proven || !s_loaded) return s_proven;
    uint8_t *img = put("proof", &proof, sizeof proof) ? image() : NULL;
    s_proven = img && saved(img, &s) != CFG_FAIL && !memcmp(&s, &g_settings, sizeof s);
    free(img);
    return s_proven;
}

// ---- the settings ----

void settings_init(void)
{
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, PART);     // table of version 1.0
    // The original partition table has no entry for our settings: they live in a gap that the original software leaves empty.
    esp_err_t e = p ? ESP_OK : esp_partition_register_external(NULL, CFG_OFFSET, CFG_SIZE, PART, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, &p);
    if (e) ESP_LOGE("cfg", "partition: %s", esp_err_to_name(e));
    s_part = e ? NULL : (esp_partition_t *)p;           // the entry that ESP-IDF itself looks at, in RAM: with this flag it refuses every write and erase
    if (s_part) s_part->readonly = true;
    // Whatever is wrong, nothing is erased here: the frame runs with defaults, says so, and the owner decides (settings_reset).
    for (int i = 0; i < 3 && !s_loaded; i++) settings_retry();
}

void settings_retry(void)
{
    if (s_loaded) return;
    uint8_t *img = image(), v[VALUE_MAX];
    size_t n;
    settings_t s;
    s_used = !img || find(img, "store", v, &n) != CFG_ABSENT;
    if (img && saved(img, &s) != CFG_FAIL) {
        g_settings = s;
        s_loaded = true;
        s_save_failed = false;
    }
    free(img);
}

bool settings_save(void)
{
    record_t r = { .magic = RECORD_MAGIC, .format = 1, .len = sizeof r.s, .s = g_settings };
    settings_t back;
    r.crc = crc32_update(0, &r, offsetof(record_t, crc));
    return s_loaded && unpack((const uint8_t *)&r, sizeof r, &back) && cfg_set("settings", &r, sizeof r);     // nothing that would not be accepted again
}

bool settings_reset(void)
{
    const uint8_t one = 1;
    bool used = s_used;
    if (!s_allowed || !s_part || bench_nvs_fails(true)) return false;
    s_part->readonly = false;
    esp_err_t e = esp_partition_erase_range(s_part, 0, s_part->size);      // our own 12 KiB only
    s_part->readonly = true;
    s_loaded = false;
    settings_retry();                                   // now none have ever been saved
    s_used = used;
    if (e || !s_loaded) return false;
    g_settings = (settings_t)DEFAULTS;
    s_used = used && cfg_set("store", &one, 1);         // if that fails main.c does it later
    return settings_save() && s_used == used;
}

bool settings_store_used(void) { return s_used; }
void settings_mark_store_used(void)
{
    uint8_t one = 1;
    if (!s_used && settings_loaded()) s_used = cfg_set("store", &one, 1);
}

void settings_old_screen(uint32_t *shown, uint32_t *photo)
{
    struct { uint32_t shown, photo; uint8_t refreshing, cut_off, pad[2]; } old = { 0 };
    size_t n = 0;
    *shown = *photo = 0;
    if (cfg_get("shown", &old, sizeof old, &n) != CFG_OK || n != sizeof old) return;
    *shown = old.refreshing ? 0 : old.shown;
    *photo = old.photo;
}

void sanitize_text(char *dst, const char *src, size_t cap)
{
    size_t n = 0;
    for (; *src && n + 1 < cap; src++) {
        unsigned char c = (unsigned char)*src;
        if (c >= 0x20 && c != 0x7F && c != '"' && c != '\\') dst[n++] = (char)c;
    }
    if (*src) {   // cut: do not leave half a character
        while (n && ((unsigned char)dst[n - 1] & 0xC0) == 0x80) n--;
        if (n && (unsigned char)dst[n - 1] >= 0xC0) n--;
    }
    memset(dst + n, 0, cap - n);
}

bool settings_set(const char *key, const char *value)
{
    if (!strcmp(key, "name")) { sanitize_text(g_settings.name, value, NAME_MAX_LEN); return true; }
    char *end;
    unsigned long v = strtoul(value, &end, 10);
    if (end == value || *end) return false;
    if (!strcmp(key, "interval")) {
        if (!interval_ok(v)) return false;
        g_settings.interval_s = v;
    } else if (!strcmp(key, "daily_at") && v < 24 * 60) {
        g_settings.daily_min = (uint16_t)v;
    } else if (!strcmp(key, "shuffle") && v < 2) {
        g_settings.shuffle = (uint8_t)v;
    } else if (!strcmp(key, "battery_mark") && v < 2) {
        g_settings.battery_mark = (uint8_t)v;
    } else {
        return false;
    }
    return true;
}
