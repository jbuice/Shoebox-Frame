// SPDX-License-Identifier: MIT
#include "settings.h"
#include "bench.h"
#include "board.h"
#include "proto_core.h"
#include <stdlib.h>
#include <string.h>
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_random.h"

#define PART "cfg"
#define DEFAULTS { .interval_s = DAILY_S, .shuffle = 0, .battery_mark = 1, .name = "", .daily_min = 8 * 60 }
settings_t g_settings = DEFAULTS;
static settings_t s_saved;                              // what the storage says, valid while s_loaded
static const esp_partition_t *s_part;
static bool s_loaded, s_used, s_allowed;
static bool s_remains;                                  // a power cut has left something behind
static RTC_DATA_ATTR bool s_tidied;                     // ... and that has been put away. What is still there does not let itself be erased: not again before the next restart
static unsigned s_mended;                               // the sectors in which the last reading has put a wrong bit right, one bit for each
static bool s_sick;                                     // the one in force is among them
static RTC_DATA_ATTR bool s_renewed;                    // ... and has been written anew, or that did not work: not again before the next restart. See settle
static RTC_DATA_ATTR unsigned s_failed;                 // so many savings in a row have not worked, see cfg_set
static bool s_expected;                                 // something has been written here before, see settings_expect

void settings_expect(bool something) { s_expected = something; }
bool settings_loaded(void) { return s_loaded; }

// ---- the storage ----
// Versions 1.0 to 1.2 used NVS, the storage library of ESP-IDF. Its format stays: their values are taken over, and 1.1 and 1.2 can read ours if the loader
// ever has to go back to them. The library itself no longer runs: when it is opened it completes, moves and erases; and what it cannot read at the moment it
// erases, and calls it "never written" from then on (nvs_page.cpp: findItem, eraseEntryAndSpan; nvs_storage.cpp: readMultiPageBlob).
// Layout (ESP-IDF Programming Guide, NVS, "Internals"): a sector has a header, two bits of state for each of its 126 entries, then the entries of 32 bytes. A
// value is a data item with the bytes after it, then an index item. All items have checksums, the bits of state have none.
//
// Reading: from the raw sectors, and it changes nothing. "Never written" is only said when it is certain.
// Writing: a change is a complete new sector with all values, somewhere where nothing is needed. When all of it has been read back, one single bit puts it into
// force. Then the old ones are erased. So a power cut leaves the old values or the new ones. (One erasing for each change; the flash stands 100,000.)
#define SECTOR    4096u
#define SECTORS   4                                     // at most: the partition table of version 1.0 has four, the gap in the original one three
#define ENTRIES   126
#define VALUE_MAX 128u
enum { SEQ = 4, VERSION = 8, MARK = 12, SUM = 16, HEADER_CRC = 28, TABLE = 32, ENTRY0 = 64 };       // offsets in a sector. NVS does not use 9 to 27
#define OURS    0x31435050u                             // "PPC1" at MARK: a complete sector, written here. At SUM a checksum of everything after the header
#define IN_USE  0xFFFFFFFEu
#define RETIRED 0x54534150u                             // "PAST" as the state: nothing in this sector counts any more. For NVS it is a damaged one, which is free
enum { ENTRY_ERASED = 0, ENTRY_WRITTEN = 2, ENTRY_FREE = 3 };
enum { ITEM_SPACE = 0x01, ITEM_NUMBER = 0x04, ITEM_DATA = 0x42, ITEM_INDEX = 0x48 };
static const char *const KEYS[] = { "settings", "store", "app", "crashes", "shown" };               // all others are forgotten at the next change
#define KEY_COUNT (sizeof KEYS / sizeof *KEYS)

static uint32_t nvs_crc(const void *p, size_t n) { return crc32_update(0xFFFFFFFF, p, n); }
static int zeros(const uint8_t *p, size_t n)            // bits that have been written; counts no further than necessary
{
    int z = 0;
    for (; n && z < 2; n--) for (unsigned v = (uint8_t)~*p++; v; v &= v - 1) z++;
    return z;
}
static bool blank(const uint8_t *p, size_t n) { return !zeros(p, n); }
static int entry_state(const uint8_t *page, int i) { return page[TABLE + i / 4] >> 2 * (i % 4) & 3; }
static int ones(uint32_t v) { int n = 0; for (; v; v &= v - 1) n++; return n; }
static bool state_ok(uint32_t state) { return ones(state | 7) > 28; }           // the last three bits say how far it is. Of the others, which are never written, three may be wrong
static bool sealed(const uint8_t *e) { return crc32_update(nvs_crc(e, 4), e + 8, 24) == rd32(e + 4); }
static bool header_ok(const uint8_t *page) { return page[VERSION] == 0xFE && nvs_crc(page + SEQ, HEADER_CRC - SEQ) == rd32(page + HEADER_CRC); }

static void item(uint8_t *e, int type, int span, int chunk, const char *key, uint32_t a, uint32_t b)
{
    e[0] = type != ITEM_SPACE;                          // the number of our namespace
    e[1] = (uint8_t)type;
    e[2] = (uint8_t)span;
    e[3] = (uint8_t)chunk;
    memset(e + 8, 0, 16);
    memcpy(e + 8, key, strnlen(key, 15));
    wr32(e + 24, a);
    wr32(e + 28, b);
    wr32(e + 4, crc32_update(nvs_crc(e, 4), e + 8, 24));
}
static void index_item(uint8_t *e, const char *key, size_t len, int chunk) { item(e, ITEM_INDEX, 1, 0xFF, key, len, 0xFFFF0001 | (uint32_t)chunk << 8); }      // one piece

// What is in a sector? One wrong bit never makes something out of nothing, or nothing out of something in force.
typedef enum { NOTHING, STRANGE, READY, IN_FORCE } kind_t;
static kind_t kind(const uint8_t *page)
{
    uint32_t state = rd32(page);
    if (zeros(page + TABLE, SECTOR - TABLE) < 2) return NOTHING;                 // a header alone, whole or not, is nothing either
    if (!state_ok(state) && ones(RETIRED & ~state) < 2) return NOTHING;          // also when the retiring or the erasing after it was cut off
    if (!state_ok(state) || !header_ok(page)) return STRANGE;
    // One of ours without its last bit. It was cut off before the states of the entries were written, or it is complete. In a sector of NVS that bit is wrong:
    // there it is written together with the header.
    if (state & 1 && rd32(page + MARK) == OURS) return zeros(page + TABLE, 32) < 2 ? NOTHING : READY;
    return IN_FORCE;
}

// The sectors that count, the oldest first. whole = it is a single one of ours, and nothing has touched it since: then nothing else can mean anything, and what
// is not in it has never been written. full = the newest one that there must have been is missing. gap = an older one is.
typedef struct { const uint8_t *img, *page[SECTORS], *strange[SECTORS]; int n, strangers; bool sure, full, gap, whole; } force_t;
static force_t in_force(const uint8_t *img, const uint8_t *without)              // `without`: as if this sector were not there. NULL = all count
{
    force_t r = { .img = img };
    kind_t k[SECTORS], best = READY;
    for (size_t i = 0; i < s_part->size / SECTOR; i++) {
        k[i] = img + i * SECTOR == without ? NOTHING : kind(img + i * SECTOR);
        if (k[i] == IN_FORCE) best = IN_FORCE;
        if (k[i] == STRANGE) r.strange[r.strangers++] = img + i * SECTOR;
    }
    for (size_t i = 0; i < s_part->size / SECTOR; i++) {
        const uint8_t *p = img + i * SECTOR;
        if (k[i] != best) continue;
        int at = r.n++;
        for (; at && rd32(r.page[at - 1] + SEQ) > rd32(p + SEQ); at--) r.page[at] = r.page[at - 1];
        r.page[at] = p;
    }
    if (best == READY && r.strangers) r.n = 0;                                   // the one in force may be the strange one, and newer
    // One of ours has all values in it, so nothing older counts. Of those that are only ready the last one is meant.
    for (int i = r.n - 1; i > 0; i--) if (rd32(r.page[i] + MARK) == OURS) { r.n -= i; memmove(r.page, r.page + i, (size_t)r.n * sizeof *r.page); break; }
    if (!r.n) return r;
    const uint8_t *old = r.page[0], *new = r.page[r.n - 1];
    const bool ours = rd32(old + MARK) == OURS, untouched = rd32(new + MARK) == OURS && nvs_crc(new + TABLE, SECTOR - TABLE) == rd32(new + SUM);
    // NVS marks a sector as full just before it begins another one: that one is missing. Or it was us, see old_ones_first(). It was, if NVS has written nothing
    // else into it, for it is not full at all; or if our new sector is there.
    r.full = (rd32(new) & 6) == 4 && !untouched;
    for (const uint8_t *p = img; p < img + s_part->size; p += SECTOR) if (p != without && rd32(p + MARK) == OURS && header_ok(p) && rd32(p + SEQ) > rd32(new + SEQ)) r.full = false;
    r.whole = r.n == 1 && untouched;
    // sure = a strange one next to them has never counted, for no number is missing: the oldest is ours or the first there ever was, the newest is the last
    const bool all = (ours || !rd32(old + SEQ)) && rd32(new + SEQ) - rd32(old + SEQ) == (uint32_t)r.n - 1;
    r.sure = best == IN_FORCE && !r.full && all;
    // NVS gives back a sector only when it needs one, and then all but one are in use. If a number is missing and there are fewer, one of them only looks erased.
    r.gap = !without && best == IN_FORCE && !all && r.n < (int)(s_part->size / SECTOR) - 1;
    return r;
}

static bool belongs(const uint8_t *data, const uint8_t *index, uint32_t n)
{
    return data[1] == ITEM_DATA && data[2] == 1 + (n + 31) / 32 && data[3] == index[29] && !memcmp(data + 8, index + 8, 16) && rd16(data + 24) == n && sealed(data);
}

static bool mentions(const uint8_t *page, const char *name)                      // is there an item with this name? NULL = any item at all
{
    for (const uint8_t *e = page + ENTRY0; e < page + SECTOR; e += 32) if ((name ? !memcmp(e + 8, name, 16) : e[2] != 0) && sealed(e)) return true;
    return false;
}

// Something that is not a whole item: can it have been the index item of this key? `data`: the data item of the key in front of it, or NULL. Not if it was cut off
// while it was being written. Then nothing is written there that would not be in the end, and more than one bit is missing.
static bool was_index(const uint8_t *e, const char *name, const uint8_t *data)
{
    uint8_t x[32];
    memcpy(x, e, sizeof x);
    for (int b = 0; b < 256; b++) {                     // with one bit changed?
        x[b / 8] ^= (uint8_t)(1 << b % 8);
        if (!memcmp(x + 8, name, 16) && sealed(x)) return true;
        x[b / 8] ^= (uint8_t)(1 << b % 8);
    }
    if (!data) return false;
    index_item(x, name, rd16(data + 24), data[3]);
    for (int i = 0; i < 32; i++) if ((e[i] | x[i]) != e[i]) return true;
    return false;
}

// The value of a key. It counts by its index item, and the newest one in use is the right one. If none is in use, but there are some, then either one of the
// two bits is wrong, or a power cut came before they were written, or NVS has erased the item after a disturbed reading. The last one written is meant then, if
// it is certain that it was the last. A data item without an index item is the beginning of a saving that was cut off.
static cfg_t find(const force_t *f, const char *key, uint8_t *value, size_t *len)
{
    const uint8_t *used = NULL, *last = NULL, *data[2] = { NULL, NULL };
    bool odd = false, later = false;                    // something that may have been this value: anywhere; after `last`, so it was a newer one
    char name[16] = { 0 };
    memcpy(name, key, strnlen(key, sizeof name - 1));
    for (int p = 0; p < f->n; p++) {
        later = true;                                   // a newer sector. A newer item may have come and gone in between
        const uint8_t *begun = NULL;                    // the data item of this key that ends here, with a complete value: its index item comes next
        for (int i = 0, known = 0; i < ENTRIES; i++) {
            const uint8_t *e = f->page[p] + ENTRY0 + 32 * i;
            const int state = entry_state(f->page[p], i);
            if (!e[2] || e[2] > ENTRIES - i || !sealed(e)) {
                // One that is still free was cut off and never counted. At its next start NVS has marked such a one as erased.
                if (i >= known && state != ENTRY_FREE && (state != ENTRY_ERASED || was_index(e, name, i == known ? begun : NULL))) odd = later = true;
                continue;
            }
            if (i + e[2] > known) {                     // its data follow. They are looked at too: after a power cut NVS goes on right behind the item
                known = i + e[2];
                const size_t n = rd16(e + 24);
                begun = e[1] == ITEM_DATA && !memcmp(e + 8, name, sizeof name) && n <= 32u * (e[2] - 1u) && nvs_crc(e + 32, n) == rd32(e + 28) ? e : NULL;
            }
            if (memcmp(e + 8, name, sizeof name)) continue;
            bool whole = true;
            for (int k = 0; k < e[2]; k++) whole &= entry_state(f->page[p], i + k) == ENTRY_WRITTEN;
            if (e[1] == ITEM_DATA && whole) data[e[3] >> 7] = e;                 // the number changes with every new value
            if (e[1] != ITEM_INDEX) continue;
            last = e;
            later = false;
            if (whole) used = e;
        }
    }
    if (f->full || (s_expected && !f->n)) odd = later = true;
    // A gap counts for the settings only. If a power cut came at one certain moment of ours, and then NVS, it leaves a single sector with a higher number. The settings
    // are in it, for they are in every one of ours, but another value may really never have been written.
    if (f->gap && !strcmp(key, KEYS[0])) odd = true;
    for (int i = 0; i < f->strangers && !f->whole; i++) if (!f->sure || mentions(f->strange[i], name)) odd = later = true;
    const uint8_t *x = used || later ? used : last;
    if (!x) return last || odd ? CFG_FAIL : CFG_ABSENT;
    uint32_t n = rd32(x + 24);
    if (x[28] != 1 || n > VALUE_MAX) return CFG_FAIL;
    size_t back = 32 * (1 + (n + 31) / 32);
    const uint8_t *d = (size_t)(x - f->img) % SECTOR >= ENTRY0 + back && belongs(x - back, x, n) ? x - back : NULL;       // written right before it,
    if (!d && used) d = data[x[29] >> 7];                                        // or in the sector before, or moved since
    if (!d || !belongs(d, x, n) || nvs_crc(d + 32, n) != rd32(d + 28)) return CFG_FAIL;
    memcpy(value, d + 32, n);
    *len = n;
    return CFG_OK;
}

static bool reads(size_t at, const uint8_t *want)       // does the sector say exactly this now? NULL = blank
{
    uint8_t b[512];
    for (size_t o = 0; o < SECTOR; o += sizeof b) {
        for (size_t i = 0; i < sizeof b; i++) b[i] = want ? (uint8_t)~want[o + i] : 0;              // what is not delivered shall be noticed
        if (esp_partition_read(s_part, at + o, b, sizeof b) != ESP_OK || (want ? memcmp(b, want + o, sizeof b) : !blank(b, sizeof b))) return false;
    }
    return true;
}
static bool verify(size_t at, const uint8_t *want) { return reads(at, want) || reads(at, want) || reads(at, want); }

// A flash that delivers nothing but ones makes everything look blank. So "blank" is only believed if it can say something else: our own program begins with E9.
static bool speaks(void)
{
    const esp_partition_t *me = esp_ota_get_running_partition();
    uint8_t first = 0;
    for (int tries = 0; tries < 3 && me && first != 0xE9; tries++) if (esp_partition_read(me, 0, &first, 1) != ESP_OK) first = 0;
    return first == 0xE9;
}

// One sector: read until two readings in a row agree, in pieces of different size. After a power cut there may be bits that read differently each time, and it
// never comes to that. Then the majority of three counts: a single false reading is outvoted, and whichever way the unsteady bits fall, it is a state in which the
// writing may have been cut off. But if those three agree, and only the pieces say something else, then nothing is unsteady: the flash does not tell the truth.
static bool sector(size_t at, uint8_t *to)
{
    for (int tries = 0; tries < 5; tries++) if (esp_partition_read(s_part, at, to, SECTOR) == ESP_OK && reads(at, to)) return !blank(to, SECTOR) || speaks();
    uint8_t *b = malloc(2 * SECTOR);
    if (!b) return false;
    uint8_t *c = b + SECTOR;
    memset(to, 0, SECTOR);                              // what is not delivered shall not be what happened to be in the memory
    memset(b, 0xFF, SECTOR);
    memset(c, 0, SECTOR);
    bool ok = esp_partition_read(s_part, at, to, SECTOR) == ESP_OK && esp_partition_read(s_part, at, b, SECTOR) == ESP_OK && esp_partition_read(s_part, at, c, SECTOR) == ESP_OK
           && (memcmp(to, b, SECTOR) || memcmp(to, c, SECTOR));
    for (size_t i = 0; ok && i < SECTOR; i++) to[i] = (uint8_t)((to[i] & b[i]) | (to[i] & c[i]) | (b[i] & c[i]));
    free(b);
    return ok;
}

// All sectors. One that cannot be read is all zeros; then it is strange, see kind(), and nobody can say what is in it. NULL = no memory. To be freed
static bool unread(const uint8_t *page) { return !page[0] && !memcmp(page, page + 1, SECTOR - 1); }
// A bit can change for good while the frame lies around for months. The checksums of a sector of ours do not only notice that, they also say which one it was. That is
// certain: at this length CRC-32 never takes two or three wrong bits for a single one. So a single one does no harm, and settings_allow writes the sector anew.
static bool mend(uint8_t *page)
{
    const bool whole = header_ok(page);
    if (!whole && ones(rd32(page + MARK) ^ OURS) < 2)
        for (int b = 8 * SEQ; b < 8 * TABLE; b++) {
            page[b / 8] ^= (uint8_t)(1 << b % 8);
            if (header_ok(page)) break;
            page[b / 8] ^= (uint8_t)(1 << b % 8);
        }
    if (!header_ok(page) || rd32(page + MARK) != OURS) return false;
    const uint32_t wrong = nvs_crc(page + TABLE, SECTOR - TABLE) ^ rd32(page + SUM);
    uint32_t one = 1;                                   // what a wrong bit at the place b makes of the checksum
    for (int b = 8 * SECTOR - 1; wrong && b >= 8 * TABLE; b--) {
        one = one >> 1 ^ (one & 1 ? 0xEDB88320 : 0);
        if (one == wrong) { page[b / 8] ^= (uint8_t)(1 << b % 8); return true; }
    }
    return !whole;
}
static uint8_t *image(void)
{
    uint8_t *img = s_part && !bench_nvs_fails(false) ? malloc(s_part->size) : NULL;
    s_mended = 0;
    for (size_t at = 0; img && at < s_part->size; at += SECTOR) {
        if (!sector(at, img + at)) memset(img + at, 0, SECTOR);
        else if (mend(img + at)) s_mended |= 1u << at / SECTOR;
    }
    return img;
}
// The sector in force has a wrong bit (as the last image() has found), or one too many in its state
static bool sick(const force_t *f) { return f->whole && (s_mended >> (size_t)(f->page[0] - f->img) / SECTOR & 1 || (rd32(f->page[0]) & IN_USE) != IN_USE); }

cfg_t cfg_get(const char *key, void *buf, size_t cap, size_t *len)
{
    uint8_t *img = image(), v[VALUE_MAX];
    size_t n = 0;
    cfg_t r = CFG_FAIL;
    if (img) {
        force_t f = in_force(img, NULL);
        r = find(&f, key, v, &n);
    }
    free(img);
    if (r == CFG_OK && n > cap) r = CFG_FAIL;
    if (r != CFG_OK) return r;
    memcpy(buf, v, n);
    if (len) *len = n;
    return CFG_OK;
}

// ---- the settings in it ----
#define LEN_V1_0 48                                     // version 1.0 did not have the later daylight saving changes. From 1.1 on it is the whole structure

// false = not ours, or something that no version has ever saved. Nothing is corrected.
static bool unpack(const void *v, size_t n, settings_t *s)
{
    char name[NAME_MAX_LEN];
    if (n != sizeof *s && n != LEN_V1_0) return false;
    *s = (settings_t)DEFAULTS;
    memcpy(s, v, n);
    if (s->name[NAME_MAX_LEN - 1]) return false;
    sanitize_text(name, s->name, sizeof name);
    return interval_ok(s->interval_s) && s->shuffle <= 1 && s->battery_mark <= 1 && s->daily_min < 24 * 60 && local_time_ok(&s->local) && !memcmp(name, s->name, sizeof name);
}

static cfg_t saved(const force_t *f, settings_t *s)     // CFG_ABSENT: none have ever been saved, *s = the defaults
{
    uint8_t v[VALUE_MAX];
    size_t n = 0;
    cfg_t r = find(f, KEYS[0], v, &n);
    if (r == CFG_ABSENT) *s = (settings_t)DEFAULTS;
    return r == CFG_OK && !unpack(v, n, s) ? CFG_FAIL : r;
}
static bool says(const force_t *f, const settings_t *want) { settings_t s; return saved(f, &s) != CFG_FAIL && !memcmp(&s, want, sizeof s); }

// ---- writing ----

static void written(uint8_t *page, int *n, int span) { for (; span; span--, ++*n) page[TABLE + *n / 4] &= (uint8_t)~((ENTRY_FREE ^ ENTRY_WRITTEN) << 2 * (*n % 4)); }
static void add(uint8_t *page, int *n, const char *key, const void *value, size_t len)
{
    uint8_t *e = page + ENTRY0 + 32 * *n;
    const int span = 1 + (int)(len + 31) / 32;
    item(e, ITEM_DATA, span, 0, key, 0xFFFF0000 | len, nvs_crc(value, len));
    memcpy(e + 32, value, len);
    index_item(e + 32 * span, key, len, 0);
    written(page, n, span + 1);
}

// A complete sector: one new value, and all others as they are. The settings are always in it. What cannot be read is left out.
static void build(uint8_t *page, const force_t *f, const char *key, const void *value, size_t len)
{
    uint32_t seq = s_expected && !f->n ? 1000000 : 0;     // the owner starts anew, but the old ones may still be there and come to light again: never above this
    int n = 0;
    for (const uint8_t *p = f->img; p < f->img + s_part->size; p += SECTOR) if (header_ok(p) && rd32(p + SEQ) >= seq) seq = rd32(p + SEQ) + 1;
    memset(page, 0xFF, SECTOR);
    item(page + ENTRY0, ITEM_SPACE, 1, 0xFF, "picpak", 0xFFFFFF01, 0xFFFFFFFF);
    written(page, &n, 1);
    add(page, &n, key, value, len);
    for (size_t k = 0; k < KEY_COUNT; k++) {
        uint8_t v[VALUE_MAX] = { 1 };
        size_t m = 1;
        settings_t s;
        if (!strcmp(KEYS[k], key)) continue;
        cfg_t r = k ? find(f, KEYS[k], v, &m) : saved(f, &s);
        if (!k) add(page, &n, KEYS[k], &s, sizeof s);
        else if (r == CFG_OK || (r == CFG_FAIL && k == 1)) add(page, &n, KEYS[k], v, m);             // "store" cannot be read: then the answer is yes
    }
    // The last item means nothing: when NVS starts, it erases the item with the same name as the last one in an older sector, before it looks what is to be done.
    item(page + ENTRY0 + 32 * n, ITEM_NUMBER, 1, 0xFF, "end", 0, 0xFFFFFFFF);
    written(page, &n, 1);
    wr32(page + SEQ, seq);
    page[VERSION] = 0xFE;
    wr32(page + MARK, OURS);
    wr32(page + SUM, nvs_crc(page + TABLE, SECTOR - TABLE));
    wr32(page + HEADER_CRC, nvs_crc(page + SEQ, HEADER_CRC - SEQ));
}

#define TRIES 50                                        // for a bit that reads differently each time, until it has read rightly two or three times in a row
static bool retire(size_t at)
{
    const uint32_t past = RETIRED, upper = RETIRED | 0xFF;       // the lowest byte last: cut off within it, the word could be a state that NVS knows
    for (int tries = 0; tries < 3; tries++) {
        uint32_t now = 0;
        esp_partition_write(s_part, at, &upper, sizeof upper);
        esp_partition_write(s_part, at, &past, sizeof past);
        if (esp_partition_read(s_part, at, &now, sizeof now) == ESP_OK && now == RETIRED) return true;
    }
    return false;
}
static bool empty(size_t at) { return reads(at, NULL) && reads(at, NULL) && reads(at, NULL) && speaks(); }      // three times: no bit is only half erased
static bool drop(size_t at)                             // afterwards the sector is blank
{
    for (int tries = 0; tries < 3; tries++) {
        if (empty(at)) return true;
        // Retired first, so that nothing of it counts when the power fails during the erasing. If neither does anything, this sector takes nothing any more.
        if (!retire(at) && tries) break;
        esp_partition_erase_range(s_part, at, SECTOR);
    }
    return empty(at);
}

// Writes a complete sector, except for the bit that puts it into force. The order matters, see kind(). `vacant`: the sector looked blank. If it does not any more,
// then something was read wrongly, and it is left alone: only what is known not to be needed is ever erased.
static bool fill(size_t at, const uint8_t *page, bool vacant)
{
    if (!(vacant ? empty(at) : drop(at))) return false;
    bool ok = esp_partition_write(s_part, at + SEQ, page + SEQ, TABLE - SEQ) == ESP_OK
           && esp_partition_write(s_part, at + ENTRY0, page + ENTRY0, SECTOR - ENTRY0) == ESP_OK
           && esp_partition_write(s_part, at + TABLE, page + TABLE, ENTRY0 - TABLE) == ESP_OK && verify(at, page);
    if (!ok) drop(at);
    return ok;
}

// Puts it into force. Then everything is read once more: does it count, by the rules of the next start? If so, the others are erased; also because an old name
// has no business in the flash. If that fails, nothing is lost: they do not count any more. First all of them are retired, which is quick.
static bool enforce(size_t at, uint8_t *page)
{
    bool ok = false;
    wr32(page, rd32(page) & IN_USE);
    for (int tries = 0; tries < 3 && !ok; tries++) {
        esp_partition_write(s_part, at, page, sizeof(uint32_t));
        ok = verify(at, page);
    }
    uint8_t *now = ok ? image() : NULL;
    force_t f = now ? in_force(now, NULL) : (force_t){ 0 };
    ok = f.whole && f.page[0] == now + at;
    for (size_t o = 0; ok && o < s_part->size; o += SECTOR) if (o != at && !blank(now + o, SECTOR)) retire(o);
    for (size_t o = 0; ok && o < s_part->size; o += SECTOR) if (o != at && !blank(now + o, SECTOR)) drop(o);
    free(now);
    return s_tidied = ok;
}

// Do the first `keys` values read the same in both? What could not be read before does not matter, except for the settings and the mark of the photo memory.
#define IMPORTANT 2                                     // these two. The others are the count of crashes and what belongs to it
static bool alike(const force_t *before, const force_t *after, size_t keys)
{
    uint8_t a[VALUE_MAX], b[VALUE_MAX];
    size_t m = 0, n = 0;
    for (size_t k = 0; k < keys; k++) {
        cfg_t was = find(before, KEYS[k], a, &m), is = find(after, KEYS[k], b, &n);
        if (was == CFG_OK ? is != CFG_OK || n != m || memcmp(a, b, n) : k < IMPORTANT && is != was) return false;
    }
    return true;
}
// Version 1.2 finds the same value in two sectors and erases both. So as long as old sectors are there, NVS shall take those and nothing else. It does if one of
// them says "is just being copied into the newest one": then it erases the newest one and begins again. false = nobody can say what the old ones say now, for the
// flash cannot be read any more. (A bit that does not take is no reason to give up.)
static bool old_ones_first(const force_t *f)
{
    const uint8_t *newest = f->page[f->n - 1];
    const size_t at = (size_t)(newest - f->img);
    for (int i = 0; i < f->n - 1; i++) {
        if (rd32(f->page[i]) & 6) continue;
        // The power failed while NVS was doing just that. What it had copied goes, or it would find all of that twice.
        force_t less = in_force(f->img, newest);
        if (alike(f, &less, KEY_COUNT)) retire(at);
        return true;
    }
    uint32_t now = ~0u;                                 // Bit by bit, as far as it has really come, for in between it must be a state that NVS knows: "full"
    for (int tries = 0; tries < TRIES && now & 7; tries++) {
        now = 0;
        if (esp_partition_read(s_part, at, &now, sizeof now) != ESP_OK || !state_ok(now)) now = ~0u;       // that is no answer
        const uint32_t next = ~0u << (now & 1 ? 1 : now & 2 ? 2 : 3);
        if (now & 7) esp_partition_write(s_part, at, &next, sizeof next);
    }
    return !(now & 1);
}
static bool holds(const force_t *f, const char *key, const void *value, size_t len)
{
    uint8_t v[VALUE_MAX];
    size_t n = 0;
    return find(f, key, v, &n) == CFG_OK && n == len && !memcmp(v, value, n);
}

// Where can something new go? The best place that has not been `tried`, -1 = there is none. `most`: the last kind of place that may be taken.
// NOT_NEEDED: it has content, but nothing in it is in force. UNIMPORTANT: the settings and the mark of the photo memory can be read without this sector. It may be
// one that cannot be read or is not understood, or hold the count of crashes.
typedef enum { EMPTY, NOT_NEEDED, UNIMPORTANT, ANY } place_t;
static int place(const force_t *f, unsigned tried, place_t most)
{
    for (place_t kind_of = EMPTY; kind_of <= most; kind_of++)
        for (size_t at = 0; at < s_part->size; at += SECTOR) {
            const uint8_t *p = f->img + at;
            const kind_t k = kind(p);
            force_t less = in_force(f->img, p);
            const bool idle = k != IN_FORCE && !(k == STRANGE && (mentions(p, NULL) || unread(p)));
            const place_t is = blank(p, SECTOR) ? EMPTY : idle && alike(f, &less, KEY_COUNT) ? NOT_NEEDED : alike(f, &less, IMPORTANT) ? UNIMPORTANT : ANY;
            if (is == kind_of && !(tried >> at / SECTOR & 1)) return (int)at;
        }
    return -1;
}

// The only function that changes a value. ANEW: even if it is already there. RESET: whatever is there now. Before each attempt everything is read anew: one that
// failed may have cost a copy that the next one relies on; and a flash that fails may have taken the new value without being able to say so.
typedef enum { CHANGE, ANEW, RESET } how_t;
static bool put(const char *key, const void *value, size_t len, how_t how)
{
    uint8_t *img = NULL, *page = malloc(SECTOR);
    size_t known = 0;
    bool ok = false;
    while (known < KEY_COUNT && strcmp(KEYS[known], key)) known++;
    for (unsigned tried = 0; page && known < KEY_COUNT && len <= VALUE_MAX && !ok;) {
        free(img);
        img = image();
        force_t f = img ? in_force(img, NULL) : (force_t){ 0 };
        // Nothing is written next to settings that cannot be used, or are not those that were loaded. settings_retry reads them again, or the owner decides.
        if (how != RESET) s_loaded = img && says(&f, &s_saved);
        if (!img || !(how == RESET || s_loaded) || bench_nvs_fails(true)) break;
        if (how == CHANGE && !sick(&f) && (ok = holds(&f, key, value, len))) break;      // already there
        // Values are only given up, if only until the new sector counts, when there was no other place from the beginning. Not because a flash fails.
        const int at = place(&f, tried, how == RESET ? ANY : tried ? NOT_NEEDED : UNIMPORTANT);
        if (at < 0) break;
        tried |= 1u << (size_t)at / SECTOR;
        build(page, &f, key, value, len);
        if (!fill((size_t)at, page, blank(img + at, SECTOR))) continue;
        memcpy(img + at, page, SECTOR);
        f = in_force(img, NULL);
        // If something goes wrong from here on the new sector is not erased, only retired: it says who has marked the old one as full, see in_force().
        if (f.n && f.page[f.n - 1] != img + at && !old_ones_first(&f)) { retire((size_t)at); continue; }
        ok = enforce((size_t)at, page);
        if (!ok && !retire((size_t)at)) drop((size_t)at);
    }
    free(img);
    free(page);
    s_failed = ok ? 0 : s_failed + 1;
    return ok;
}

bool cfg_set(const char *key, const void *buf, size_t len)
{
    if (!s_allowed || !s_loaded) return false;          // a refusal, not a failure
    // Each try may cost some erasures, and the frame itself has something to note every few seconds or at every wake-up, until it has worked. So when three savings in a row
    // have failed, only the owner's orders are still tried, until one of them works again or the chip restarts.
    if (s_failed > 2 && strcmp(key, KEYS[0])) return false;
    const bool ok = put(key, buf, len, CHANGE);
    if (!ok) ESP_LOGE("cfg", "%s not saved", key);
    else if (!strcmp(key, KEYS[0])) memcpy(&s_saved, buf, sizeof s_saved);
    return ok;
}

bool settings_prove(void)
{
    const uint32_t proof = esp_random();
    uint8_t *img = NULL, *page = malloc(SECTOR), v[VALUE_MAX];
    size_t n;
    bool ok = false;
    for (unsigned tried = 0; page && s_loaded && !ok;) {
        free(img);
        img = image();
        force_t f = img ? in_force(img, NULL) : (force_t){ 0 };
        s_loaded = img && says(&f, &g_settings);
        const int at = s_loaded && !bench_nvs_fails(true) ? place(&f, tried, NOT_NEEDED) : -1;
        if (at < 0) break;
        tried |= 1u << (size_t)at / SECTOR;
        build(page, &f, "proof", &proof, sizeof proof);
        // Erasing is part of the proof. But a sector that was half erased when the power failed looks like anything. That does no harm where a value can be read;
        // where one has never been written, this could not be told with certainty any more. Then the sector is only retired, and goes with the next change.
        const bool erase = find(&f, KEYS[0], v, &n) == CFG_OK && find(&f, KEYS[1], v, &n) == CFG_OK;
        ok = fill((size_t)at, page, blank(img + at, SECTOR)) && (erase ? drop((size_t)at) : retire((size_t)at));
        // Would the next start find everything as it was, and nothing of the proof?
        uint8_t *now = ok ? image() : NULL;
        force_t g = now ? in_force(now, NULL) : (force_t){ 0 };
        ok = now && alike(&f, &g, KEY_COUNT) && !holds(&g, "proof", &proof, sizeof proof);
        free(now);
    }
    free(img);
    free(page);
    return ok;
}

// Whenever the settings have been loaded and something may be written, whichever comes last. An ordinary wake-up finds nothing to do here.
static void settle(void)
{
    if (!s_allowed || !s_loaded) return;
    bool anew = s_sick, ok = false;
    // The deciding bit may have been written so weakly that it reads differently each time. What this start has read shall count for good: that bit once more, and the
    // rest away. If the flash says something else whenever it is asked, settings_retry reads it again.
    // Nobody can say whether the bit is firm then. And an old sector that takes nothing any more cannot be put away: it would be in force again whenever the bit reads wrongly.
    // So if this one may have been cut off there, everything goes into another sector, with a bit that has been written completely.
    if (s_remains && !s_tidied) {
        for (int tries = 0; tries < TRIES && !s_tidied; tries++) {
            uint8_t *img = image();
            force_t f = img ? in_force(img, NULL) : (force_t){ 0 };
            s_loaded = f.whole && says(&f, &s_saved);
            const size_t at = s_loaded ? (size_t)(f.page[0] - img) : 0;
            for (size_t o = 0; s_loaded && o < s_part->size; o += SECTOR) {
                const int later = header_ok(img + o) ? (int)(rd32(img + o + SEQ) - rd32(img + at + SEQ)) : 0;
                if (later == -1) anew = true;                   // the one written just before it has not been erased yet
                if (later > 0) retire(o);                       // cut off, too, and newer. It goes first, or it could be in force at the next look
            }
            if (s_loaded) enforce(at, img + at);
            free(img);
        }
        s_tidied = s_loaded;
    }
    if (!s_loaded || !anew || s_renewed) return;
    s_renewed = true;
    for (int tries = 0; tries < TRIES && !ok && (!tries || !s_loaded); tries++) ok = put(KEYS[0], &s_saved, sizeof s_saved, ANEW);      // again only if it has read something else
    ESP_LOGW("cfg", "%s", ok ? "written anew" : "could not be written anew");
}
void settings_allow(bool on) { s_allowed = on; settle(); }

// ---- loading, saving ----

static bool attach(void)
{
    if (s_part) return true;
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, PART);     // table of version 1.0
    // The original partition table has no entry for our settings: they live in a gap that the original software leaves empty.
    esp_err_t e = p ? ESP_OK : esp_partition_register_external(NULL, CFG_OFFSET, CFG_SIZE, PART, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, &p);
    if (e) ESP_LOGE("cfg", "partition: %s", esp_err_to_name(e));
    if (!e && p->size <= SECTORS * SECTOR) s_part = p;
    return s_part;
}

// Whatever is wrong, nothing is erased here: the frame runs with defaults, says so, and the owner decides (settings_reset).
void settings_retry(void)
{
    if (s_loaded || !s_part) return;
    uint8_t *img = image(), v[VALUE_MAX];
    force_t f = img ? in_force(img, NULL) : (force_t){ 0 };
    size_t n;
    settings_t s;
    s_used = !img || find(&f, KEYS[1], v, &n) != CFG_ABSENT;
    if (img && saved(&f, &s) != CFG_FAIL) {
        g_settings = s_saved = s;
        s_loaded = true;
        s_sick = sick(&f);
        s_remains = f.whole && rd32(f.page[0]) != IN_USE;
        for (const uint8_t *p = img; p < img + s_part->size; p += SECTOR) s_remains |= f.whole && p != f.page[0] && !blank(p, SECTOR);
    }
    free(img);
    settle();
}
static void load(void) { for (int i = 0; i < 3 && !s_loaded; i++) settings_retry(); }
void settings_init(void) { if (attach()) load(); }

bool settings_save(void)
{
    settings_t s = g_settings, back;
    return unpack(&s, sizeof s, &back) && cfg_set(KEYS[0], &s, sizeof s);        // nothing that would not be accepted again
}

bool settings_reset(void)
{
    const settings_t usual = DEFAULTS;
    if (!s_allowed || !attach()) return false;
    const bool ok = put(KEYS[0], &usual, sizeof usual, RESET);
    s_loaded = false;
    load();                                             // what the storage says now
    return ok && s_loaded;
}

bool settings_store_used(void) { return s_used || !s_part; }
void settings_mark_store_used(void)
{
    uint8_t one = 1;
    if (!s_used && s_loaded) s_used = cfg_set(KEYS[1], &one, 1);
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
