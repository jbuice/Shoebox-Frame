// SPDX-License-Identifier: MIT
// The photo store: normal use, a full frame, a power cut in the middle of every change, a flash access that fails, worn sectors.
#include "simflash.h"

static store_t s;
static uint32_t id[SLOTS + 1];
static uint8_t before[SIZE];
static void fill(int n) { heal(); memset(mem, 0xFF, SIZE); first_list(&s); for (int i = 0; i < n; i++) assert(!add(&s, (uint32_t)i + 1, &id[i])); }
static uint32_t number(uint32_t x) { for (int i = 0; i < 3; i++) if (id[i] == x) return (uint32_t)i + 1; return 9; }
static void erase_all(void) { while (st_has_work(&s)) assert(!st_scrub_step(&s)); }

static void normal_use(void)
{
    for (int i = 0; i < SIZE; i++) mem[i] = (uint8_t)rand();                 // what the original software has left
    first_list(&s);
    assert(s.slots == SLOTS && !s.count);
    for (uint32_t i = 0; i < SLOTS; i++) assert(!add(&s, i + 1, &id[i]));
    assert(add(&s, 99, &id[SLOTS]) == ST_ERR_FULL && !st_free(&s));          // the frame is full: it says so, and nothing happens to the others
    assert(!st_mount(&s, &FL) && s.count == SLOTS);
    for (uint32_t i = 0; i < SLOTS; i++) { assert(st_id_at(&s, (int)i) == id[i]); whole(&s, id[i], i + 1); }
    assert(!st_reorder(&s, (uint32_t[]){ id[5], id[2] }, 2) && st_reorder(&s, (uint32_t[]){ id[5], id[5] }, 2) == ST_ERR_ARG && st_reorder(&s, (uint32_t[]){ 777 }, 1) == ST_ERR_NOT_FOUND);
    assert(!st_delete(&s, id[0]) && st_delete(&s, id[0]) == ST_ERR_NOT_FOUND && !traces(1) && traces(2));       // deleted is erased
    assert(!st_mount(&s, &FL) && s.count == SLOTS - 1 && st_id_at(&s, 0) == id[5] && st_id_at(&s, 1) == id[2] && st_id_at(&s, 2) == id[1]);
    uint32_t x, last = id[SLOTS - 1];
    assert(!st_delete(&s, last) && !st_mount(&s, &FL) && !add(&s, 99, &x) && x > last);                         // no number comes twice
    assert(!st_clear(&s) && !s.count && !st_mount(&s, &FL) && !s.count);
    erase_all();
    for (uint32_t i = ST_INDEX_BYTES; i < SIZE; i++) assert(mem[i] == 0xFF);
    assert(!add(&s, 7, &x));
    uint8_t b[4];
    assert(!st_read(&s, x, ST_FRAME_BYTES - 4, b, 4) && st_read(&s, x, ST_FRAME_BYTES - 3, b, 4) == ST_ERR_ARG && st_read(&s, x, 4, b, 0xFFFFFFFE) == ST_ERR_ARG);
    static uint8_t f[ST_FRAME_BYTES];
    mem[ST_INDEX_BYTES + s.order[0] * ST_SLOT_BYTES + 1234] ^= 1;
    assert(st_read_checked(&s, x, f) == ST_ERR_VERIFY);                      // a damaged picture is noticed
}

static void answer_lost(void)                                                // the page sends a photo again because it never got the answer. It is recognised, also after a restart
{
    fill(0);
    st_meta_t m = about(7);
    const uint32_t crc = crc32_update(0, picture(7), ST_FRAME_BYTES);
    uint32_t a, b;
    st_err_t e;
    m.tx = 0x1234; assert(!st_add(&s, &m, picture(7), &a));
    m.tx = 0x1235; assert(!st_add(&s, &m, picture(7), &b) && a != b);        // the same one sent on purpose
    assert(!st_mount(&s, &FL) && st_find_upload(&s, 0x1234, crc, 8, &e) == a && !e && st_find_upload(&s, 0x1235, crc, 8, &e) == b && !e);
    assert(!st_find_upload(&s, 0x1234, crc, 9, &e) && !st_find_upload(&s, 0x1234, crc + 1, 8, &e) && !e);
}

// Three photos, then one change, and the power fails after `cut` bytes: the change is done or not done, every photo is whole, and nothing of a deleted one stays behind
static bool power_cut(int op, long cut)
{
    heal();
    memcpy(mem, before, SIZE);
    assert(!st_mount(&s, &FL));
    budget = cut;
    uint32_t x = 0;
    const st_err_t e = op == 0 ? add(&s, 9, &x) : op == 1 ? st_delete(&s, id[0]) : op == 2 ? st_reorder(&s, (uint32_t[]){ id[2], id[1], id[0] }, 3) : st_clear(&s);
    const bool done = !dead;
    assert(done == !e);
    heal();
    assert(!st_mount(&s, &FL));
    for (int i = 0; i < s.count; i++) whole(&s, st_id_at(&s, i), number(st_id_at(&s, i)));
    if (op == 0) assert((s.count == 4 || (s.count == 3 && !done)) && st_id_at(&s, 0) == id[0] && st_id_at(&s, 2) == id[2]);
    if (op == 1) assert((s.count == 2 || (s.count == 3 && !done)) && st_index_of(&s, id[1]) >= 0 && st_index_of(&s, id[2]) >= 0);
    if (op == 2) assert(s.count == 3 && st_id_at(&s, 1) == id[1] && (st_id_at(&s, 0) == id[2] || (!done && st_id_at(&s, 0) == id[0])));
    if (op == 3) assert(!s.count || (s.count == 3 && !done));
    erase_all();
    for (int i = 0; i < 3; i++) assert(traces((uint32_t)i + 1) == (st_index_of(&s, id[i]) >= 0));
    assert(traces(9) == (s.count == 4) && !add(&s, 10, &x));                 // and it goes on
    whole(&s, x, 10);
    return done;
}
static void power_cuts(void)
{
    enum { COPY = 64 + 4044, PICTURE = 2 * COPY };                           // what one copy of the list takes, and where the picture begins
    int runs = 0;
    fill(3);
    memcpy(before, mem, SIZE);
    for (int op = 0; op < 4; op++) for (long cut = 0; !power_cut(op, cut); runs++) {
        const long in = cut % COPY;                                          // every byte where one step ends and the next begins, fewer in between
        cut += op == 0 && cut > PICTURE + 100 && cut < PICTURE + ST_FRAME_BYTES - 700 ? 599 : in < 70 || in > COPY - 6 ? 3 : 211;
    }
    printf("  %d power cuts: each change done or not done, no photo lost\n", runs);
}

// One access that fails, or three in a row, at any moment of any work: nothing is lost that was not deleted, and nothing comes twice
static void failing_flash(void)
{
    int runs = 0;
    fill(3);
    memcpy(before, mem, SIZE);
    for (int kind = 0; kind < 6; kind++) for (int op = 0; op < 5; op++) for (long k = 0; ; k++, runs++) {
        heal();
        memcpy(mem, before, SIZE);
        long *which = kind < 2 ? &bad_read : kind % 2 ? &bad_erase : &bad_write;
        if (op < 4) assert(!st_mount(&s, &FL));
        *which = k; rubbish = kind == 1; bad_run = kind < 4 ? 1 : 3;
        uint32_t x = 0;
        st_err_t e = op == 0 ? add(&s, 9, &x) : op == 1 ? st_delete(&s, id[0]) : op == 2 ? st_reorder(&s, (uint32_t[]){ id[1] }, 1) : op == 3 ? st_clear(&s) : st_mount(&s, &FL);
        const bool hit = *which < 0;
        if (op == 4 && e) assert(!s.count && add(&s, 9, &x) && st_clear(&s));                                    // closed: not "an empty frame"
        heal();
        assert(!st_mount(&s, &FL));
        for (int i = 0; i < s.count; i++) whole(&s, st_id_at(&s, i), number(st_id_at(&s, i)));
        if (op != 3) assert(st_index_of(&s, id[1]) >= 0 && st_index_of(&s, id[2]) >= 0 && (op == 1 || st_index_of(&s, id[0]) >= 0) && s.count <= 4);
        else assert(!s.count || s.count == 3);
        if (!e && op < 4) assert(op == 0 ? s.count == 4 : op == 1 ? s.count == 2 : op == 2 ? st_id_at(&s, 0) == id[1] : !s.count);
        erase_all();
        for (int i = 0; i < 3; i++) assert(traces((uint32_t)i + 1) == (st_index_of(&s, id[i]) >= 0));
        if (!hit) break;
    }
    printf("  %d times the flash failed for a moment: nothing lost\n", runs);
}

static void unreadable(void)                                                 // one photo cannot be read any more: it stays, its place is not free, and the others are not touched
{
    fill(3);
    sick_at = ST_INDEX_BYTES + ST_SLOT_BYTES + ST_HDR_OFF + 4; sick_n = 1;
    assert(!st_mount(&s, &FL) && s.count == 3);
    whole(&s, id[0], 1); whole(&s, id[2], 3);
    for (int i = 3; i < SLOTS; i++) assert(!add(&s, 20, NULL));
    assert(add(&s, 20, NULL) == ST_ERR_FULL);
    heal();
    assert(!st_mount(&s, &FL));
    whole(&s, id[1], 2);
}

static void wear(void)                                                       // all sectors wear alike, also if it is emptied and restarted again and again. And one that is worn out costs nothing
{
    fill(0);
    memset(erases, 0, sizeof erases);
    uint32_t x, lo = ~0u, hi = 0, ilo = ~0u, ihi = 0;
    for (uint32_t i = 0; i < 160; i++) {
        assert(!add(&s, i, &x) && !(i % 4 == 3 ? st_clear(&s) : s.count > 2 ? st_delete(&s, st_id_at(&s, 0)) : ST_OK));
        erase_all();
        if (i % 3 == 0) assert(!st_mount(&s, &FL));
    }
    for (int i = 0; i < SLOTS; i++) { const uint32_t e = erases[ST_INDEX_SECTORS + i * 8]; if (e < lo) lo = e; if (e > hi) hi = e; }
    for (int i = 0; i < ST_INDEX_SECTORS; i++) { if (erases[i] < ilo) ilo = erases[i]; if (erases[i] > ihi) ihi = erases[i]; }
    printf("  wear after 160 uploads: places %u to %u, list %u to %u\n", lo, hi, ilo, ihi);
    assert(hi - lo <= 3 && ihi - ilo <= 3);
    for (int sector = 0; sector < ST_INDEX_SECTORS + 8; sector += 3) {
        fill(3);
        worn = sector;
        for (uint32_t i = 0; i < 24; i++) {                                  // several times around the ring
            if (add(&s, 30 + i, &x)) { if (s.suspect || !s.ready) assert(!st_mount(&s, &FL)); continue; }
            whole(&s, x, 30 + i);
            if (s.count > 5) st_delete(&s, x);
            if (s.suspect) assert(!st_mount(&s, &FL));
        }
        assert(!st_mount(&s, &FL));
        for (int i = 0; i < 3; i++) whole(&s, id[i], (uint32_t)i + 1);
    }
}

int main(void) { normal_use(); answer_lost(); power_cuts(); failing_flash(); unreadable(); wear(); puts("photo store ok"); }
