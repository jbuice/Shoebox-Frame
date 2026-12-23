// SPDX-License-Identifier: MIT
// Photo store: normal use, power cuts and wear.
#include "simflash.h"

static void basics(void)
{
    static store_t s;
    for (int i = 0; i < SIZE; i++) mem[i] = (uint8_t)rand();     // leftovers from the stock firmware
    assert(st_mount(&s, &FL) == ST_OK && s.slots == SLOTS && s.count == 0);
    uint32_t id[SLOTS + 1];
    for (uint32_t i = 0; i < SLOTS; i++) { st_meta_t m = meta(i + 1); assert(st_add(&s, &m, frame(i + 1), &id[i]) == ST_OK); }
    st_meta_t m = meta(99);
    assert(st_add(&s, &m, frame(99), &id[SLOTS]) == ST_ERR_FULL);
    assert(st_mount(&s, &FL) == ST_OK && s.count == SLOTS);
    for (uint32_t i = 0; i < SLOTS; i++) { assert(st_id_at(&s, (int)i) == id[i]); check(&s, id[i], i + 1); }

    assert(st_reorder(&s, (uint32_t[]){ id[5], id[2] }, 2) == ST_OK);
    assert(st_reorder(&s, (uint32_t[]){ id[5], id[5] }, 2) == ST_ERR_ARG);
    assert(st_reorder(&s, (uint32_t[]){ 777 }, 1) == ST_ERR_NOT_FOUND);
    assert(st_delete(&s, id[0]) == ST_OK && st_delete(&s, id[0]) == ST_ERR_NOT_FOUND);
    assert(st_mount(&s, &FL) == ST_OK && s.count == SLOTS - 1);
    assert(st_id_at(&s, 0) == id[5] && st_id_at(&s, 1) == id[2] && st_id_at(&s, 2) == id[1]);

    // ids are never reused, also not after deleting the newest photo and restarting
    assert(st_delete(&s, id[SLOTS - 1]) == ST_OK && st_mount(&s, &FL) == ST_OK);
    uint32_t neu;
    assert(st_add(&s, &m, frame(99), &neu) == ST_OK && neu > id[SLOTS - 1]);
    assert(st_clear(&s) == ST_OK && s.count == 0 && st_mount(&s, &FL) == ST_OK && s.count == 0 && s.to_scrub == SLOTS);
    assert(st_add(&s, &m, frame(99), &id[0]) == ST_OK && id[0] > neu);

    uint8_t b[4];
    assert(st_read(&s, id[0], ST_FRAME_BYTES - 4, b, 4) == ST_OK);
    assert(st_read(&s, id[0], ST_FRAME_BYTES - 3, b, 4) == ST_ERR_ARG);
    assert(st_read(&s, id[0], 0xFFFFFFFF, b, 4) == ST_ERR_ARG && st_read(&s, id[0], 4, b, 0xFFFFFFFE) == ST_ERR_ARG);
    // damaged picture data is noticed
    mem[ST_INDEX_BYTES + s.order[0] * ST_SLOT_BYTES + 1234] ^= 1;
    static uint8_t f[ST_FRAME_BYTES];
    assert(st_read_checked(&s, id[0], f) == ST_ERR_VERIFY);
}

// Three photos, then one operation cut off after `cut` bytes. After the restart every photo must be whole, nothing that
// was not touched may be missing, and the operation must be either done or not done.
static bool cut_test(int op, long cut)
{
    static store_t s;
    static uint8_t snap[4][SIZE];
    static bool have[4];
    static uint32_t id[3];
    if (!have[0]) {
        memset(mem, 0xFF, SIZE);
        assert(!st_mount(&s, &FL));
        for (uint32_t i = 0; i < 3; i++) { st_meta_t m = meta(i + 1); assert(!st_add(&s, &m, frame(i + 1), &id[i])); }
        assert(!st_reorder(&s, (uint32_t[]){ id[2], id[0], id[1] }, 3));
        memcpy(snap[0], mem, SIZE);
        have[0] = true;
    }
    memcpy(mem, snap[0], SIZE);
    assert(!st_mount(&s, &FL));
    budget = cut;
    st_meta_t m = meta(9);
    uint32_t nid = 0;
    st_err_t e = op == 0 ? st_add(&s, &m, frame(9), &nid) : op == 1 ? st_delete(&s, id[0])
               : op == 2 ? st_reorder(&s, (uint32_t[]){ id[0], id[1], id[2] }, 3) : st_clear(&s);
    bool finished = !dead;
    assert(finished == (e == ST_OK));
    budget = -1;
    dead = false;
    assert(st_mount(&s, &FL) == ST_OK);
    for (int i = 0; i < s.count; i++) {
        uint32_t x = st_id_at(&s, i);
        check(&s, x, x == id[0] ? 1 : x == id[1] ? 2 : x == id[2] ? 3 : 9);
    }
    if (op == 0) {
        assert(s.count == 3 || s.count == 4);
        assert(st_id_at(&s, 0) == id[2] && st_id_at(&s, 1) == id[0] && st_id_at(&s, 2) == id[1]);
        if (finished) assert(s.count == 4 && st_id_at(&s, 3) == nid);
    } else if (op == 1) {
        assert(st_index_of(&s, id[1]) >= 0 && st_index_of(&s, id[2]) >= 0 && s.count >= 2);
        if (finished) assert(s.count == 2 && !traces(1));
    } else if (op == 2) {
        assert(s.count == 3);
        bool old = st_id_at(&s, 0) == id[2] && st_id_at(&s, 1) == id[0], neu = st_id_at(&s, 0) == id[0] && st_id_at(&s, 1) == id[1];
        assert(old || neu);
        if (finished) assert(neu);
    } else {
        assert(s.count == 0 || (s.count == 3 && !finished));            // everything or nothing
        // whatever happened, a second cut during the erasing must not bring anything back or leave anything behind
        if (s.count == 0) {
            budget = rand() % 40000;
            while (st_has_work(&s)) if (st_scrub_step(&s)) break;
            budget = -1; dead = false;
            assert(st_mount(&s, &FL) == ST_OK && s.count == 0);
        }
    }
    // the unfinished erasing is completed: no deleted picture is left
    while (st_has_work(&s)) assert(st_scrub_step(&s) == ST_OK);
    if (op == 1) assert(traces(1) == (st_index_of(&s, id[0]) >= 0));
    if (op == 3 && s.count == 0) {
        assert(!traces(1) && !traces(2) && !traces(3));
        for (uint32_t i = ST_INDEX_BYTES; i < SIZE; i++) assert(mem[i] == 0xFF);
    }
    // and the store still works afterwards
    m = meta(9);
    assert(st_add(&s, &m, frame(9), &nid) == ST_OK);
    check(&s, nid, 9);
    return finished;
}

#define COPY (64 + 4044)         // what one copy of an index record takes: erasing counts as 64
#define PICTURE (2 * COPY)       // the first record, twice, comes before the picture
static long to_border(int op, long cut)      // how far is it to the next border between two steps, in either direction?
{
    long at[] = { 0, 64, COPY, COPY + 64, PICTURE, PICTURE + (op ? 520 : ST_FRAME_BYTES), PICTURE + ST_FRAME_BYTES + 100 }, best = 1000000;
    for (unsigned i = 0; i < sizeof at / sizeof at[0]; i++) if (labs(cut - at[i]) < best) best = labs(cut - at[i]);
    return best;
}
static void power_cuts(int first, int last)
{
    int runs = 0;
    for (int op = first; op <= last; op++) {
        long cut = 0;
        for (;; runs++) {
            if (cut_test(op, cut)) break;
            // every byte near the borders between the steps, coarser inside the picture and inside a record
            bool inside = op == 0 && cut > PICTURE && cut < PICTURE + ST_FRAME_BYTES;
            long far = to_border(op, cut);
            cut += far <= 200 ? 1 : !inside ? 7 : far > 1200 ? 997 : 200;
        }
    }
    printf("  %d power cuts survived\n", runs);
}

static void wear(void)
{
    static store_t s;
    memset(mem, 0xFF, SIZE);
    memset(erases, 0, sizeof erases);
    assert(!st_mount(&s, &FL));
    uint32_t id;
    for (uint32_t i = 0; i < 600; i++) {
        st_meta_t m = meta(i);
        assert(!st_add(&s, &m, frame(i), &id));
        if (s.count > 2) assert(!st_delete(&s, st_id_at(&s, 0)));
        if (i % 50 == 0) assert(!st_mount(&s, &FL));
    }
    uint32_t lo = ~0u, hi = 0;
    for (int i = 0; i < SLOTS; i++) { uint32_t e = erases[ST_INDEX_SECTORS + i * 8]; if (e < lo) lo = e; if (e > hi) hi = e; }
    uint32_t ilo = ~0u, ihi = 0;
    for (int i = 0; i < ST_INDEX_SECTORS; i++) { if (erases[i] < ilo) ilo = erases[i]; if (erases[i] > ihi) ihi = erases[i]; }
    printf("  wear after 600 uploads: slots %u..%u erases, index %u..%u\n", lo, hi, ilo, ihi);
    assert(hi - lo <= 3 && ihi - ilo <= 2);      // each of the 12 restarts erases the slot deleted just before once more: nobody had recorded yet that it is blank
}

// Emptied and restarted again and again: the first slots must not take all the wear.
static void wear_restart(void)
{
    static store_t s;
    memset(mem, 0xFF, SIZE);
    memset(erases, 0, sizeof erases);
    for (uint32_t i = 0; i < 240; i++) {
        assert(!st_mount(&s, &FL) && s.count == 0);
        st_meta_t m = meta(i);
        uint32_t id;
        assert(!st_add(&s, &m, frame(i), &id));
        assert(!(i & 1 ? st_clear(&s) : st_delete(&s, id)));
        while (st_has_work(&s)) assert(!st_scrub_step(&s));
    }
    uint32_t lo = ~0u, hi = 0;
    for (int i = 0; i < SLOTS; i++) { uint32_t e = erases[ST_INDEX_SECTORS + i * 8]; if (e < lo) lo = e; if (e > hi) hi = e; }
    printf("  wear after 240 times upload, empty, restart: slots %u..%u erases\n", lo, hi);
    assert(hi - lo <= 2);
}

// An upload whose answer got lost is recognised, also after a restart.
static void repeated_upload(void)
{
    static store_t s;
    memset(mem, 0xFF, SIZE);
    assert(!st_mount(&s, &FL));
    st_meta_t m = meta(7);
    uint32_t a, b;
    st_err_t e;
    m.tx = 0x1234;
    assert(!st_add(&s, &m, frame(7), &a));
    m.tx = 0x1235;
    assert(!st_add(&s, &m, frame(7), &b) && b != a);                    // the same picture sent on purpose
    assert(!st_mount(&s, &FL));
    uint32_t crc = crc32_update(0, frame(7), ST_FRAME_BYTES);
    assert(st_find_upload(&s, 0x1234, crc, 8, &e) == a && !e && st_find_upload(&s, 0x1235, crc, 8, &e) == b);
    assert(!st_find_upload(&s, 0x1234, crc, 9, &e) && !st_find_upload(&s, 0x1234, crc + 1, 8, &e) && !st_find_upload(&s, 0, crc, 8, &e) && !e);
}

// The order written by version 1.0 is still understood.
static void old_index(void)
{
    static store_t s;
    static struct { uint32_t magic, seq, next_id, count, ids[ST_MAX_SLOTS], crc; } r;
    memset(mem, 0xFF, SIZE);
    assert(!st_mount(&s, &FL));
    uint32_t id[3];
    for (uint32_t i = 0; i < 3; i++) { st_meta_t m = meta(i + 1); assert(!st_add(&s, &m, frame(i + 1), &id[i])); }
    r.magic = 0x31495050; r.seq = 5; r.next_id = 40; r.count = 3; r.ids[0] = id[2]; r.ids[1] = id[0]; r.ids[2] = id[1];
    r.crc = crc32_update(0, &r, sizeof r - 4);
    memset(mem, 0xFF, ST_INDEX_BYTES);
    memcpy(mem + 4 * ST_SECTOR, &r, sizeof r);
    assert(!st_mount(&s, &FL) && s.count == 3 && st_id_at(&s, 0) == id[2] && st_id_at(&s, 1) == id[0] && s.next_id == 40 && s.last_slot == 2);
    assert(!st_delete(&s, id[0]) && !st_mount(&s, &FL) && s.count == 2 && st_id_at(&s, 0) == id[2] && s.index_seq == 6);
}

int main(int c, char **v)
{
    srand(1);
    if (c > 1) { power_cuts(atoi(v[1]), atoi(v[1])); return 0; }      // one kind of operation: 0 add, 1 delete, 2 reorder, 3 clear
    basics();
    repeated_upload();
    old_index();
    wear_restart();
    wear();
    puts("store ok");
}
