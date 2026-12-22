// SPDX-License-Identifier: MIT
// Photo store on a simulated NOR flash: writes only clear bits, and power can fail at any point of any operation.
#include "../main/store_core.h"
#include "../main/proto_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLOTS 12
#define SIZE (ST_INDEX_BYTES + SLOTS * ST_SLOT_BYTES)
static uint8_t mem[SIZE];
static long budget = -1;          // bytes that may still be programmed/erased before the power fails; -1 = no limit
static uint32_t erases[SIZE / ST_SECTOR];
static bool dead;

static int f_read(void *c, uint32_t o, void *b, uint32_t n) { (void)c; if (dead) return -1; assert(o + n <= SIZE); memcpy(b, mem + o, n); return 0; }
static int f_write(void *c, uint32_t o, const void *b, uint32_t n)
{
    (void)c;
    if (dead) return -1;
    assert(o + n <= SIZE);
    for (uint32_t i = 0; i < n; i++) {
        if (budget == 0) { mem[o + i] &= ((const uint8_t *)b)[i] | (uint8_t)rand(); dead = true; return -1; }   // half-programmed byte
        if (budget > 0) budget--;
        mem[o + i] &= ((const uint8_t *)b)[i];
    }
    return 0;
}
static int f_erase(void *c, uint32_t o, uint32_t n)
{
    (void)c;
    if (dead) return -1;
    assert(o % ST_SECTOR == 0 && n % ST_SECTOR == 0 && o + n <= SIZE);
    for (uint32_t s = o; s < o + n; s += ST_SECTOR) {
        if (budget >= 0 && budget < 64) {                        // interrupted erase: sector contents undefined
            for (int i = 0; i < ST_SECTOR; i++) mem[s + i] |= (uint8_t)rand();
            dead = true;
            return -1;
        }
        if (budget > 0) budget -= 64;
        memset(mem + s, 0xFF, ST_SECTOR);
        erases[s / ST_SECTOR]++;
    }
    return 0;
}
static const st_flash_t FL = { f_read, f_write, f_erase, NULL, SIZE };

static uint8_t *frame(uint32_t seed)
{
    static uint8_t f[ST_FRAME_BYTES];
    for (int i = 0; i < ST_FRAME_BYTES; i++) { seed = seed * 1664525u + 1013904223u; f[i] = (uint8_t)(seed >> 24); }
    return f;
}
static st_meta_t meta(uint32_t seed)
{
    st_meta_t m = { .taken = seed, .added = seed + 1, .orientation = seed & 3 };
    snprintf(m.title, sizeof m.title, "photo %u", seed);
    return m;
}
static void check(store_t *s, uint32_t id, uint32_t seed)
{
    static uint8_t got[ST_FRAME_BYTES];
    st_meta_t m;
    assert(st_meta(s, id, &m) == ST_OK && m.taken == seed && m.orientation == (seed & 3));
    char t[ST_TITLE_MAX];
    snprintf(t, sizeof t, "photo %u", seed);
    assert(!strcmp(t, m.title));
    assert(st_read_checked(s, id, got) == ST_OK && !memcmp(got, frame(seed), ST_FRAME_BYTES));
}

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
    assert(st_clear(&s) == ST_OK && s.count == 0 && st_mount(&s, &FL) == ST_OK && s.count == 0);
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
        if (finished) assert(s.count == 2);
    } else if (op == 2) {
        assert(s.count == 3);
        bool old = st_id_at(&s, 0) == id[2] && st_id_at(&s, 1) == id[0], neu = st_id_at(&s, 0) == id[0] && st_id_at(&s, 1) == id[1];
        assert(old || neu);
        if (finished) assert(neu);
    } else if (finished) assert(s.count == 0);
    // and the store still works afterwards
    m = meta(9);
    assert(st_add(&s, &m, frame(9), &nid) == ST_OK);
    check(&s, nid, 9);
    return finished;
}

static void power_cuts(void)
{
    int runs = 0;
    for (int op = 0; op < 4; op++) {
        long cut = 0;
        for (;; runs++) {
            if (cut_test(op, cut)) break;
            // every byte near the critical header/index writes, coarser inside the 30,000 picture bytes
            cut += (op == 0 && cut > 700 && cut < 30400) ? 997 : 1;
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
    assert(hi - lo <= 2 && ihi - ilo <= 2);
}

int main(void)
{
    srand(1);
    basics();
    power_cuts();
    wear();
    puts("store ok");
}
