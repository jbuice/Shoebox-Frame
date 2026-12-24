// SPDX-License-Identifier: MIT
// The settings partition on a simulated flash chip, where every single access can go wrong. And the storage library with which versions 1.0 to 1.2 wrote into
// it: ESP-IDF's own one (-DREAL_NVS, see ../nvs.sh), or, so that the tests also run without ESP-IDF, the part of it that is used here: the same bytes in the
// flash and the same habits. Above all: whatever cannot be read when it is looked at is erased and "not found" from then on. (Taken from reading ESP-IDF
// v5.5.7, nvs_page.cpp, nvs_pagemanager.cpp, nvs_storage.cpp.)
#pragma once
#include "idf.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
uint32_t crc32_update(uint32_t crc, const void *data, size_t len);

static uint8_t cfg[0x4000];                       // the raw sectors: three of them, or four on a frame with the partition table of version 1.0 (old_table)
static esp_partition_t P = { .type = ESP_PARTITION_TYPE_DATA, .subtype = ESP_PARTITION_SUBTYPE_DATA_NVS, .address = 0x4C000, .size = 0x3000, .erase_size = 4096, .label = "cfg" };
static const esp_partition_t APP = { .address = 0x50000, .size = 0x180000, .label = "ota_0" };
static bool registered, old_table;                // the partition is known since this start
static long calls, bad = -1, lasting;             // the access that fails; lasting: this one and all later ones
static bool rubbish;                              // the failing one reports success but does not do it, or not rightly: see `way`
static int way;                                   // reading: one wrong bit at the beginning, in the middle, at the end; all ones; all zeros; nothing delivered
                                                  // writing: nothing arrives; one bit does not take; the last bytes are missing. Erasing: nothing happens
#define WAYS 6
static int scope = 15;                            // which accesses can fail that way: 1 reading, 2 writing, 4 erasing, 8 the loader's records
static bool no_reading;                           // no value can be read
static long flip = -1, flip_from, flip_to;        // this bit reads wrong, from one access to another
static long cut = -1; static bool dead;           // the power fails in the middle of this access: nothing works from then on
static bool unsteady; static uint8_t weak[sizeof cfg];      // what was being written or erased then can read differently each time, until it is written or erased again
static bool at_once, hanging;                     // a writing is cut off within its first byte, not in the middle; what is unsteady stays so until it is erased
static int broken = -1; static size_t spot;      // this sector fails for good, in one of these ways; the two stuck bits are at `spot` (counted in bits)
static bool others;                               // not this one: all the others, at the same place in each of them
static enum { NO_READING, READS_ZEROS, READS_ONES, READS_RUBBISH, NO_WRITING, WRITES_NOTHING, NO_ERASING, ERASES_NOTHING, TAKES_NOTHING, STAYS_0, STAYS_1, BREAKDOWNS } breakdown;
static bool breaks(size_t o, int how) { return broken >= 0 && ((int)(o / 4096) == broken) != others && (int)breakdown == how; }
static uint8_t did[1 << 15];                      // what each access was, see scope
static int proofs;                                // how often a complete value named "proof" was in the flash when its sector was erased
static long erased[sizeof cfg / 4096];            // how often each sector has been erased
enum { FINE, FAILS, LIES, DIES };
static int fate(int what)
{
    long c = calls++;
    if (c < (long)sizeof did) did[c] = (uint8_t)what;
    if (dead) return FAILS;
    if (c == cut) { dead = true; return DIES; }
    return bad >= 0 && (scope & what) && (c == bad || (lasting && c > bad)) ? rubbish ? LIES : FAILS : FINE;
}
static void no_faults(void) { calls = proofs = 0; bad = cut = flip = -1; lasting = way = 0; scope = 15; rubbish = no_reading = dead = false; }

const esp_partition_t *esp_ota_get_running_partition(void) { return &APP; }
esp_err_t esp_partition_read(const esp_partition_t *p, size_t o, void *b, size_t n)
{
    int f = fate(1);
    uint8_t *d = b;
    if (f == FAILS || f == DIES || (no_reading && p == &P)) return -1;
    if (f == LIES && way == 5) return 0;
    if (p == &P) { assert(o + n <= P.size); memcpy(d, cfg + o, n); } else { memset(d, 0x55, n); if (!o) d[0] = 0xE9; }
    if (p == &P && unsteady) for (size_t i = 0; i < n; i++) d[i] ^= weak[o + i] & (uint8_t)rand();
    if (p == &P && broken >= 0 && breakdown <= READS_RUBBISH) for (size_t i = 0; i < n; i++) if ((int)((o + i) / 4096) == broken) {
        if (breakdown == NO_READING) return -1;
        d[i] = breakdown == READS_ZEROS ? 0 : breakdown == READS_ONES ? 0xFF : (uint8_t)rand();
    }
    if (p == &P && flip >= 0 && calls > flip_from && calls <= flip_to && (size_t)flip / 8 >= o && (size_t)flip / 8 < o + n) d[(size_t)flip / 8 - o] ^= (uint8_t)(1 << flip % 8);
    if (f == LIES && way < 3) d[(size_t)way * (n - 1) / 2] ^= (uint8_t)(1 << way * 3);
    if (f == LIES && way > 2) memset(d, way == 3 ? 0xFF : 0, n);
    return 0;
}
esp_err_t esp_partition_write(const esp_partition_t *p, size_t o, const void *b, size_t n)
{
    const uint8_t *s = b;
    assert(p == &P && o + n <= P.size);
    int f = fate(2);
    if (f == FAILS || breaks(o, NO_WRITING)) return -1;
    if (breaks(o, WRITES_NOTHING) || breaks(o, TAKES_NOTHING)) return 0;
    size_t m = f == DIES ? at_once ? 0 : n / 2 : f == LIES ? way % 3 == 0 ? 0 : way % 3 == 2 ? n - (n + 3) / 4 : n : n;
    bool soft = f == LIES && way % 3 == 1;
    for (size_t i = 0; i < m; i++) {
        uint8_t was = cfg[o + i], gone = was & (uint8_t)~s[i];
        if (soft && gone) { soft = false; gone &= (uint8_t)(gone - 1); }
        cfg[o + i] = was & (uint8_t)~gone;
        if (!hanging) weak[o + i] &= s[i];
    }
    if (breaks(spot / 8, STAYS_1) && spot / 8 >= o && spot / 8 < o + n) cfg[spot / 8] |= (uint8_t)(1 << spot % 8);
    for (size_t i = m; f == DIES && i < n && i < m + 16; i++) weak[o + i] |= cfg[o + i] & (uint8_t)~s[i];
    if (f == DIES) cfg[o + m] &= s[m] | (uint8_t)rand();
    return f == DIES ? -1 : 0;
}
static bool has_proof(const uint8_t *page)        // "proof" as a complete value: data item, data, index item, all checksums right
{
    for (const uint8_t *e = page + 64; e < page + 4096 - 64; e += 32) {
        uint32_t c, d; memcpy(&c, e + 4, 4); memcpy(&d, e + 28, 4);
        if (e[1] != 0x42 || strncmp((const char *)e + 8, "proof", 16) || crc32_update(crc32_update(0xFFFFFFFF, e, 4), e + 8, 24) != c || crc32_update(0xFFFFFFFF, e + 32, e[24]) != d) continue;
        memcpy(&c, e + 68, 4);
        if (e[65] == 0x48 && !strncmp((const char *)e + 72, "proof", 16) && crc32_update(crc32_update(0xFFFFFFFF, e + 64, 4), e + 72, 24) == c) return true;
    }
    return false;
}
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t o, size_t n)
{
    assert(p == &P && o % 4096 == 0 && n % 4096 == 0 && o + n <= P.size);
    for (size_t s = o; s < o + n; s += 4096) {
        int f = fate(4);
        if (breaks(s, TAKES_NOTHING)) { erased[s / 4096]++; if (f == FINE) continue; return -1; }        // what has been tried counts
        if (f == DIES) for (size_t i = s; i < s + 4096; i++) { cfg[i] |= (uint8_t)rand(); weak[i] = (uint8_t)~cfg[i] & (uint8_t)rand(); }
        if (f == DIES || f == FAILS || breaks(s, NO_ERASING)) return -1;
        if (breaks(s, ERASES_NOTHING)) continue;
        if (f == FINE) { proofs += has_proof(cfg + s); erased[s / 4096]++; memset(cfg + s, 0xFF, 4096); memset(weak + s, 0, 4096); }
        if (breaks(s, STAYS_0)) cfg[s + spot / 8 % 4096] &= (uint8_t)~(1 << spot % 8);
    }
    return 0;
}
const esp_partition_t *esp_partition_find_first(int type, int sub, const char *l) { (void)type; (void)sub; return (registered || old_table) && !strcmp(l, "cfg") ? &P : NULL; }
esp_err_t esp_partition_register_external(void *c, size_t o, size_t s, const char *l, int t, int u, const esp_partition_t **p)
{
    (void)c; (void)t; (void)u;
    assert(o == P.address && s == P.size && !strcmp(l, "cfg"));
    registered = true;
    if (p) *p = &P;
    return 0;
}
#ifdef REAL_NVS
esp_err_t esp_partition_read_raw(const esp_partition_t *p, size_t o, void *b, size_t n) { return esp_partition_read(p, o, b, n); }
esp_err_t esp_partition_write_raw(const esp_partition_t *p, size_t o, const void *b, size_t n) { return esp_partition_write(p, o, b, n); }
uint32_t esp_partition_get_main_flash_sector_size(void) { return 4096; }
uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t *b, uint32_t n) { return crc32_update(crc, b, n); }
#endif
static void sim_restart(void) { no_faults(); nvs_flash_deinit_partition("cfg"); registered = false; }     // forgets everything that is only in memory

static const uint8_t *live(const char *key)       // the index item in use of this key, whatever the software under test thinks; NULL = none
{
    char name[16] = { 0 }; const uint8_t *r = NULL;
    memcpy(name, key, strlen(key));
    for (size_t p = 0; p < P.size / 4096; p++) for (size_t i = 0; i < 126; i++) {
        const uint8_t *e = cfg + p * 4096 + 64 + 32 * i;
        if (e[1] == 0x48 && !memcmp(e + 8, name, 16) && (cfg[p * 4096 + 32 + i / 4] >> 2 * (i % 4) & 3) == 2) r = e;
    }
    return r;
}
static int at(const char *key) { const uint8_t *e = live(key); return e ? (int)(e - cfg) / 32 : -1; }

#ifndef REAL_NVS
// ---- the storage library in short: one namespace, values up to 128 bytes, one sector in use ----
typedef struct { uint8_t ns, type, span, chunk; uint32_t crc; char key[16]; union { struct { uint16_t size, r; uint32_t crc; } d; struct { uint32_t size; uint8_t count, start; uint16_t r; } x; uint8_t raw[8]; } u; } item_t;
static struct { uint32_t state, seq; uint8_t tab[32]; int next; } pg[4];                // what it knows in memory
static int cur; static bool nvs_up, nvs_ns;
#define PAGES ((int)(P.size / 4096))
static esp_err_t nvs_rd(int p, size_t o, void *b, size_t n) { return esp_partition_read(&P, (size_t)p * 4096 + o, b, n); }
static esp_err_t nvs_wr(int p, size_t o, const void *b, size_t n) { return esp_partition_write(&P, (size_t)p * 4096 + o, b, n); }
static uint32_t nvs_sum(const item_t *t) { return crc32_update(crc32_update(0xFFFFFFFF, t, 4), t->key, 24); }
static int nvs_st(int p, int i) { return pg[p].tab[i / 4] >> 2 * (i % 4) & 3; }
static esp_err_t nvs_mark(int p, int i, int n, int to)      // in memory first; then word by word, the last one first
{
    for (int k = i + n - 1; k >= i; k--) {
        pg[p].tab[k / 4] = (uint8_t)((pg[p].tab[k / 4] & ~(3 << 2 * (k % 4))) | to << 2 * (k % 4));
        esp_err_t e = k == i || k % 16 == 0 ? nvs_wr(p, 32 + (size_t)k / 16 * 4, pg[p].tab + k / 16 * 4, 4) : 0;
        if (e) return e;
    }
    return 0;
}
static esp_err_t nvs_drop(int p, int i)
{
    item_t t;
    esp_err_t e = nvs_rd(p, 64 + 32 * (size_t)i, &t, 32);
    int n = !e && nvs_sum(&t) == t.crc && t.span && t.span <= 126 - i ? t.span : 1;
    if (!e) e = nvs_mark(p, i, n, 0);
    if (i + n > pg[p].next) pg[p].next = i + n;
    return e;
}
static bool nvs_seek(int type, const char *key, int chunk, int *i, item_t *t)          // from *i on
{
    for (int span; *i < 126; *i += span) {
        span = 1;
        if (nvs_st(cur, *i) != 2) continue;
        if (nvs_rd(cur, 64 + 32 * (size_t)*i, t, 32)) return false;
        if (nvs_sum(t) != t->crc) { if (nvs_mark(cur, *i, 1, 0)) return false; continue; }
        span = t->span ? t->span : 1;
        if (t->type == type && (!key || !strncmp(t->key, key, 16)) && (chunk < 0 || t->chunk == chunk)) return true;
    }
    return false;
}
static esp_err_t nvs_page(int p, uint32_t seq)
{
    uint8_t h[32]; memset(h, 0xFF, sizeof h);
    esp_err_t e = pg[p].state == 0xFFFFFFFF ? 0 : esp_partition_erase_range(&P, (size_t)p * 4096, 4096);
    h[0] = 0xFE; h[8] = 0xFE; memcpy(h + 4, &seq, 4); uint32_t c = crc32_update(0xFFFFFFFF, h + 4, 24); memcpy(h + 28, &c, 4);
    if (!e) e = nvs_wr(p, 0, h, 32);
    if (e) return e;
    pg[p].state = 0xFFFFFFFE; pg[p].seq = seq; memset(pg[p].tab, 0xFF, 32); pg[p].next = 0; cur = p;
    return 0;
}
static esp_err_t nvs_put(int type, int chunk, const char *key, const void *v, size_t n)
{
    int i = pg[cur].next, span = type == 0x42 ? 1 + (int)(n + 31) / 32 : 1;
    item_t t = { .ns = type != 1, .type = (uint8_t)type, .span = (uint8_t)span, .chunk = (uint8_t)chunk };
    assert(i + span <= 126);
    memset(t.u.raw, 0xFF, 8); snprintf(t.key, sizeof t.key, "%s", key);
    if (type == 0x42) { t.u.d.size = (uint16_t)n; t.u.d.crc = crc32_update(0xFFFFFFFF, v, n); } else memcpy(t.u.raw, v, n);
    t.crc = nvs_sum(&t);
    esp_err_t e = nvs_wr(cur, 64 + 32 * (size_t)i, &t, 32);
    if (!e) e = nvs_mark(cur, i, 1, 2);
    size_t whole = type == 0x42 ? n / 32 * 32 : 0; uint8_t rest[32]; memset(rest, 0xFF, 32);
    if (!e && whole) { e = nvs_wr(cur, 64 + 32 * (size_t)(i + 1), v, whole); if (!e) e = nvs_mark(cur, i + 1, (int)whole / 32, 2); }
    if (!e && type == 0x42 && whole < n) { memcpy(rest, (const uint8_t *)v + whole, n - whole); e = nvs_wr(cur, 64 + 32 * (size_t)(i + span - 1), rest, 32); if (!e) e = nvs_mark(cur, i + span - 1, 1, 2); }
    if (!e) pg[cur].next = i + span;
    return e;
}
static esp_err_t nvs_move(void)                   // everything in use into the next sector, then the old one is erased
{
    int from = cur; const uint32_t moving = 0xFFFFFFF8;
    esp_err_t e = nvs_wr(from, 0, &moving, 4);
    if (!e) e = nvs_page((from + 1) % PAGES, pg[from].seq + 1);
    for (int i = 0, span; i < 126 && !e; i += span) {
        item_t t; uint8_t d[32];
        span = 1;
        if (nvs_st(from, i) != 2 || (e = nvs_rd(from, 64 + 32 * (size_t)i, &t, 32))) continue;
        span = t.span && t.span <= 126 - i ? t.span : 1;
        for (int k = 0; k < span && !e; k++) {
            e = k ? nvs_rd(from, 64 + 32 * (size_t)(i + k), d, 32) : 0;
            if (!e) e = nvs_wr(cur, 64 + 32 * (size_t)pg[cur].next, k ? (void *)d : &t, 32);
            if (!e) e = nvs_mark(cur, pg[cur].next++, 1, 2);
        }
    }
    if (!e) e = esp_partition_erase_range(&P, (size_t)from * 4096, 4096);
    if (!e) pg[from].state = 0xFFFFFFFF;
    return e;
}
esp_err_t nvs_flash_init_partition(const char *name)
{
    (void)name;
    if (nvs_up) return 0;
    static uint8_t all[4096]; item_t t, u; esp_err_t e; int moving = -1; nvs_ns = false; cur = -1;
    for (int p = 0; p < PAGES; p++) {             // a sector that cannot be read counts as free
        if ((e = nvs_rd(p, 0, all, 4096))) return e;
        memcpy(&pg[p].state, all, 4); memcpy(&pg[p].seq, all + 4, 4); memcpy(pg[p].tab, all + 32, 32); uint32_t c; memcpy(&c, all + 28, 4);
        if (pg[p].state == 0xFFFFFFFF) { for (int i = 0; i < 4096; i++) if (all[i] != 0xFF) pg[p].state = 0; continue; }
        if (c != crc32_update(0xFFFFFFFF, all + 4, 24) || (pg[p].state != 0xFFFFFFFE && pg[p].state != 0xFFFFFFFC && pg[p].state != 0xFFFFFFF8)) { pg[p].state = 0; continue; }
        if (pg[p].state == 0xFFFFFFF8) moving = p; else if (cur < 0 || pg[p].seq > pg[cur].seq) cur = p;
    }
    if (moving >= 0) {                            // a power cut has interrupted nvs_move: once more
        if (cur >= 0) { if ((e = esp_partition_erase_range(&P, (size_t)cur * 4096, 4096))) return e; pg[cur].state = 0xFFFFFFFF; }
        cur = moving; if ((e = nvs_move())) return e;
    }
    if (cur < 0 && (e = nvs_page(0, 0))) return e;
    int *n = &pg[cur].next; *n = 0;
    while (*n < 126 && nvs_st(cur, *n) != 3) ++*n;
    for (uint32_t w; *n < 126; ++*n) { if ((e = nvs_rd(cur, 64 + 32 * (size_t)*n, &w, 4))) return e; if (w == 0xFFFFFFFF) break; if ((e = nvs_mark(cur, *n, 1, 0))) return e; }     // half written
    int last = -1; item_t l;
    for (int i = 0, span; i < *n; i += span) {
        span = 1;
        if (nvs_st(cur, i) == 0) continue;
        if ((e = nvs_rd(cur, 64 + 32 * (size_t)i, &t, 32))) return e;
        bool whole = nvs_sum(&t) == t.crc && t.span && t.span <= 126 - i;
        for (int k = 1; whole && k < t.span; k++) whole = nvs_st(cur, i + k) == 2;
        last = whole ? i : -1; l = t;
        if (!whole) { if ((e = nvs_drop(cur, i))) return e; continue; }
        span = t.span;
        int j = 0;
        if (nvs_seek(t.type, t.key, t.chunk, &j, &u) && j < i && (e = nvs_drop(cur, j))) return e;    // the older one of two
    }
    // The last item once more, now without looking at the number of the chunk. So when the power fails between a new value and its index item, both are lost, the
    // old value and the new one (Page::mLoadEntryTable, "check that last item is not duplicate")
    int i = 0; if (last >= 0 && nvs_seek(l.type, l.key, -1, &i, &u) && i < last && (e = nvs_drop(cur, i))) return e;
    i = 0; nvs_ns = nvs_seek(1, "picpak", -1, &i, &t);
    for (i = 0; nvs_seek(0x48, NULL, -1, &i, &t); i++) { int j = 0; if (!nvs_seek(0x42, t.key, t.u.x.start, &j, &u) || u.u.d.size != t.u.x.size) nvs_drop(cur, i); }
    for (i = 0; nvs_seek(0x42, NULL, -1, &i, &t); i += t.span) { int j = 0; if (!nvs_seek(0x48, t.key, -1, &j, &u) || u.u.x.start != t.chunk) nvs_drop(cur, i); }
    nvs_up = true;
    return 0;
}
esp_err_t nvs_flash_deinit_partition(const char *p) { (void)p; nvs_up = false; return 0; }
esp_err_t nvs_flash_erase_partition(const char *p) { (void)p; nvs_up = false; return esp_partition_erase_range(&P, 0, P.size); }
esp_err_t nvs_open_from_partition(const char *p, const char *ns, int mode, nvs_handle_t *h)
{
    (void)p;
    if (!nvs_up) return 0x1101;
    if (!nvs_ns && mode == NVS_READONLY) return ESP_ERR_NVS_NOT_FOUND;
    uint8_t one = 1;
    esp_err_t e = nvs_ns ? 0 : nvs_put(1, 0xFF, ns, &one, 1);
    if (!e) { nvs_ns = true; *h = 1; }
    return e;
}
esp_err_t nvs_get_blob(nvs_handle_t h, const char *k, void *o, size_t *n)
{
    item_t x, d; int i = 0, j = 0; uint8_t v[256];
    (void)h;
    if (!nvs_seek(0x48, k, -1, &i, &x)) return ESP_ERR_NVS_NOT_FOUND;
    if (!nvs_seek(0x42, k, x.u.x.start, &j, &d)) { nvs_drop(cur, i); return ESP_ERR_NVS_NOT_FOUND; }
    if (x.u.x.size > *n) return ESP_ERR_NVS_INVALID_LENGTH;
    esp_err_t e = nvs_rd(cur, 64 + 32 * (size_t)(j + 1), v, d.u.d.size);
    if (e) return e;
    if (crc32_update(0xFFFFFFFF, v, d.u.d.size) != d.u.d.crc) return (e = nvs_drop(cur, j)) ? e : ESP_ERR_NVS_NOT_FOUND;      // the index item goes at the next start
    memcpy(o, v, *n = d.u.d.size);
    return 0;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *k, const void *v, size_t n)
{
    item_t x, d; int i = 0; uint8_t old[256]; size_t m = sizeof old;
    esp_err_t e;
    assert(n && n <= 128);
    if (!nvs_get_blob(h, k, old, &m) && m == n && !memcmp(old, v, n)) return 0;
    if (pg[cur].next + 2 + (int)(n + 31) / 32 > 126 && (e = nvs_move())) return e;
    bool had = nvs_seek(0x48, k, -1, &i, &x);
    memset(&d, 0xFF, sizeof d); d.u.x.size = (uint32_t)n; d.u.x.count = 1; d.u.x.start = had && !x.u.x.start ? 0x80 : 0;
    if ((e = nvs_put(0x42, d.u.x.start, k, v, n)) || (e = nvs_put(0x48, 0xFF, k, d.u.raw, 8)) || !had || (e = nvs_drop(cur, i))) return e;
    i = 0;
    return nvs_seek(0x42, k, x.u.x.start, &i, &d) ? nvs_drop(cur, i) : 0;
}
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return 0; }
void nvs_close(nvs_handle_t h) { (void)h; }
#endif
