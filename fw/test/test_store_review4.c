// SPDX-License-Identifier: MIT
// The counterexamples of the fourth review on the photo store and the rounds, one part each. The same program runs on the code of version 1.3.0 (-DV13), where each part has to fail and to say
// why in a line that begins with REASON, and on the present one, where all have to pass: tests/old/round4_store.sh. It uses what both have, and the raw bytes of the flash.
// test_store_review4 [PART]
#include "simflash.h"
#include "../main/show_core.h"
#include <stdarg.h>

static store_t s;
static show_t w;
static uint8_t buf[ST_FRAME_BYTES];
static uint32_t now, known;                      // milliseconds since the start; the number that the list must have at least, as the updater has noted it
static uint64_t rtc;                             // microseconds, goes on in deep sleep
static void passes(uint32_t ms) { now += ms; rtc += ms * 1000ull; }
static uint32_t any(void) { return (uint32_t)rand() << 16 ^ (uint32_t)rand(); }

__attribute__((format(printf, 2, 3))) static void must(bool ok, const char *what, ...)
{
    if (ok) return;
    va_list a;
    va_start(a, what);
    printf("REASON ");
    vprintf(what, a);
    puts("");
    exit(1);
}

// ---- the frame: what store.c and main.c of each version do ----
static st_err_t start(bool settings)             // settings: whether they can be read this time
{
    st_flash_t f = FL;
    st_err_t e = ST_ERR_FLASH;
    f.random = any;
#ifdef V13
    f.used = settings;                           // it found out there, and in the list itself, whether there has been a list before
#else
    f.at_least = settings ? known : 0;
#endif
    for (int i = 0; i < 3 && e; i++) e = st_mount(&s, &f);
#ifdef V13
    if (!e && s.first) st_import(&s, 0, 0);
#endif
    show_init(&w, &s);
    now = 0;
    return e;
}
static void sleeps(void) { if (s.ready) st_checkpoint(&s); passes(1000); }
static void rests(st_err_t e)                    // it is awake and nobody wants anything: it does what is left to do
{
    if (!e) e = st_settle(&s);
    for (int i = 0; !e && st_has_work(&s); i++) { assert(i < 99); e = st_scrub_step(&s); }
    sleeps();
}
static uint32_t wake(void)                       // by the button, on battery. What it draws, 0 = nothing
{
    uint32_t id = 0;
    st_how_t how;
    pick_t p;
    assert(!start(true));
    show_settle(&w);
    show_next(&w, true);
    do {
#ifdef V13
        assert(show_time(&w, now));
#else
        assert(show_time(&w, now, rtc));
#endif
        p = show_pick(&w, buf, &id, &how);
    } while (p == PICK_WAIT);
    if (p == PICK_DRAW) {
        assert(show_begin(&w, id, how, now, false));
        passes(18000);
        show_ended(&w, true);
        assert(show_record(&w, now, false));
    }
    sleeps();
    return p == PICK_DRAW ? id : 0;
}
static uint32_t next_photo(void) { uint32_t id = wake(); return st_is_photo(id) ? id : wake(); }          // the page that says that one cannot be read may come before it, once
static void stock(uint32_t n)                    // photos 1 to n, in places 0 to n - 1
{
    heal();
    memset(mem, 0xFF, SIZE);
    known = 0;
    assert(!sim_first(&s));
    for (uint32_t i = 1; i <= n; i++) { st_meta_t m = meta(i); uint32_t id; assert(!st_add(&s, &m, frame(i), &id) && id == i && slot_holds((int)i - 1, i)); }
}
static int whole(uint32_t n) { int k = 0; st_meta_t m; for (uint32_t i = 1; i <= n; i++) k += st_index_of(&s, i) >= 0 && !st_meta(&s, i, &m) && !st_read_checked(&s, i, buf) && !memcmp(buf, frame(i), ST_FRAME_BYTES); return k; }

// ---- lists of 1.1 and 1.2, from their description. Photo x lies in place x - 1 ----
static struct { uint32_t magic, seq, next_id, count, next_seq, floor_id; uint16_t cursor, flags; uint32_t ids[ST_MAX_SLOTS], crc; } o2;
static struct {
    uint32_t magic, seq, next_id, next_seq;
    uint16_t count, seen, cursor, flags;
    uint32_t alloc_id;
    uint16_t alloc_slot, hist_len;
    uint32_t shown, photo, flight;
    uint8_t draw, how, replace, cut_off;
    uint16_t hist[16];
    uint32_t id[ST_MAX_SLOTS];
    uint8_t state[ST_MAX_SLOTS / 2];
    uint16_t order[ST_MAX_SLOTS], round[ST_MAX_SLOTS], pad;
    uint32_t crc;
} o3;
static void old_list(uint32_t seq, const void *r, size_t n) { memset(mem + (seq - 1) % 16 * ST_SECTOR, 0xFF, ST_SECTOR); memcpy(mem + (seq - 1) % 16 * ST_SECTOR, r, n); }
static void list_12(uint32_t seq, int n, int used)            // n photos; after that, places that have to be erased
{
    memset(&o3, 0, sizeof o3);
    o3.magic = 0x33495050; o3.seq = seq; o3.next_id = o3.next_seq = (uint32_t)used + 1; o3.count = (uint16_t)n; o3.cursor = (uint16_t)(used - 1); o3.alloc_slot = 0xFFFF;
    for (int i = 0; i < SLOTS; i++) o3.state[i / 2] |= (uint8_t)((i < n ? SL_LIVE : i < used ? SL_DIRTY : SL_FOREIGN) << i % 2 * 4);
    for (int i = 0; i < n; i++) { o3.id[i] = (uint32_t)i + 1; o3.order[i] = o3.round[i] = (uint16_t)i; }
    o3.crc = crc32_update(0, &o3, sizeof o3 - 4);
    old_list(seq, &o3, sizeof o3);
}
static void list_11(uint32_t seq, int n, bool erasing)
{
    memset(&o2, 0, sizeof o2);
    o2.magic = 0x32495050; o2.seq = seq; o2.next_id = o2.next_seq = (uint32_t)n + 1; o2.count = (uint32_t)n; o2.cursor = (uint16_t)n; o2.flags = erasing;
    for (int i = 0; i < n; i++) o2.ids[i] = (uint32_t)i + 1;
    o2.crc = crc32_update(0, &o2, sizeof o2 - 4);
    old_list(seq, &o2, sizeof o2);
}

// ---- Q1: a deleted photo never comes back ----
// "Delete all" was answered with OK. At the next start all of the list reads as blank for a moment, without an error, and so do the settings
static void cleared(void)
{
    stock(3);
    assert(!st_clear(&s));
    sim_bad.kind = BAD_BLANK; sim_bad.from = 0; sim_bad.to = ST_INDEX_BYTES;
    st_err_t e = start(false);
    heal();
    rests(e);
    e = start(true);
    must(!e && !s.count, "three photos deleted, then one start at which the list read as blank: %d of them are in the list again, %d as they were", s.count, whole(3));
    rests(e);
    for (int i = 0; i < SLOTS; i++) must(slot_blank(i), "something is left in place %d", i);
    puts("  all deleted, and at one start the list reads as blank: the next one finds an empty list, and everything gets erased");
}
// The same with a frame that comes from 1.2, and only the place of its newest record reads as blank, while the update begins
static void cleared_12(void)
{
    stock(6);
    memset(mem, 0xFF, ST_INDEX_BYTES);
    for (uint32_t k = 5; k < 20; k++) list_12(k, 6, 6);
    list_12(20, 0, 6);
    known = 20;
    sim_bad.kind = BAD_BLANK; sim_bad.from = 3 * ST_SECTOR; sim_bad.to = 4 * ST_SECTOR;
    st_err_t e = start(true);
    heal();
    rests(e);
    e = start(true);
    must(!e && !s.count, "version 1.2 had deleted six photos, and its newest list read as blank once: %d of them are in the list again, %d as they were", s.count, whole(6));
    puts("  the same with the newest list of version 1.2: never an older one");
}

// ---- Q2: no photo a second time before all have been shown ----
static void quick(void)
{
    stock(3);
    assert(wake() == 1 && wake() == 2);
    sim_fault[0] = (sim_fault_t){ .at = ST_INDEX_BYTES + 2 * ST_SLOT_BYTES, .n = 1, .error = true, .times = -1 };
    for (int i = 0; i < 3; i++) { uint32_t id = wake(); must(!st_is_photo(id), "while photo 3 cannot be read photo %u comes a second time", id); }
    heal();
    uint32_t id = next_photo();
    must(id == 3, "photo 3 could not be read when the button was pressed three times within a minute. Then it can, but photo %u comes a second time before it", id);
    puts("  three quick presses while the last photo of the round cannot be read, and then it can: it comes next");
}

// ---- Q10: a new order from the owner begins the round in this order, also if rounds are mixed ----
static void order(void)
{
    stock(4);
    assert(!st_set_shuffle(&s, true));
    const uint32_t before = wake(), on = wake();
    const uint32_t due = s.id[s.round[2]], last = s.id[s.round[3]], will[] = { last, due, on, before };
    assert(!start(true) && !st_reorder(&s, will, 4));
    show_settle(&w);
    sleeps();
    for (int i = 0; i < 4; i++) {
        uint32_t id = wake();
        must(id == will[i], "rounds are mixed, and the owner has sent the order %u %u %u %u: photo number %d of it is %u", last, due, on, before, i + 1, id);
    }
    puts("  mixed rounds, and a new order: it is shown in this order");
}

// ---- Q11: a number belongs to one photo for ever ----
static void number(void)
{
    uint32_t id[3];
    stock(1);
    for (int i = 0; i < 3; i++) {
        memset(mem, 0xFF, ST_INDEX_BYTES);       // the list is lost
        assert(start(true) == ST_ERR_LOST);
        st_flash_t f = FL;
        f.random = any;
        assert(!st_start_over(&s, &f));
        rests(ST_OK);
        assert(!start(true));
        st_meta_t m = meta((uint32_t)i + 10);
        assert(!st_add(&s, &m, frame((uint32_t)i + 10), &id[i]));
        for (int k = 0; k < i; k++) must(id[k] != id[i], "the list was lost, everything deleted, and again: photo %d and photo %d have got the same number, %u", k + 1, i + 1, id[i]);
        assert(!st_delete(&s, id[i]));
        rests(ST_OK);
    }
    puts("  three times a lost list and a new beginning: the photos have different numbers");
}
// ---- Q11: a list of version 1.1, with a photo in the flash that is not in it, because its upload was cut off before the last record. At one start its header reads as blank
static void header(void)
{
    stock(5);
    memset(mem, 0xFF, ST_INDEX_BYTES);
    for (uint32_t k = 5; k < 20; k++) list_11(k, 4, false);
    list_11(20, 4, true);
    sim_bad.kind = BAD_BLANK; sim_bad.from = ST_INDEX_BYTES + 4 * ST_SLOT_BYTES + ST_HDR_OFF; sim_bad.to = sim_bad.from + 256;
    st_err_t e = start(true);
    heal();
    rests(e);
    rests(start(true));
    must(slot_holds(4, 5), "the header of a photo read as blank once, and the photo has been erased, although nobody has deleted it");
    puts("  a list of version 1.1, and a photo that is not in it: nothing is erased before the owner has everything deleted");
}

int main(int c, char **v)
{
    static const part_t P[] = { PART(cleared, cleared), PART(cleared_12, cleared_12), PART(quick, quick), PART(order, order), PART(number, number), PART(header, header) };
    return sim_parts(c, v, P, sizeof P / sizeof *P);
}
