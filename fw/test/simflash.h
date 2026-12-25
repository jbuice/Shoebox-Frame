// SPDX-License-Identifier: MIT
// A small flash in memory for the tests of the photo store: writing only clears bits, the power can fail after any byte, and single accesses can report an error or deliver rubbish.
#pragma once
#include "../main/proto_core.h"
#include "../main/store_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLOTS 8
#define SIZE (ST_INDEX_BYTES + SLOTS * ST_SLOT_BYTES)
static uint8_t mem[SIZE];
static uint32_t erases[SIZE / ST_SECTOR];
static long budget = -1;                                     // bytes that can still be written or erased (a sector counts 64) before the power fails; -1 = no end
static bool dead;                                            // ... it has failed
static long bad_read = -1, bad_write = -1, bad_erase = -1;   // this access from now on fails, -1 = none
static int bad_run = 1;                                      // ... and so many in a row
static bool rubbish;                                         // the reading that fails says that it was right
static uint32_t sick_at, sick_n; static bool sick_noise;     // these bytes are read wrong for as long as sick_n is not 0: always the same bit, or each time another one
static int worn = -1;                                        // a sector that takes nothing any more, and says so

static bool fails(long *in)
{
    if (*in < 0 || (*in)-- > 0) return false;
    static int done;
    if (++done < bad_run) *in = 0; else done = 0;
    return true;
}
static int f_read(void *c, uint32_t at, void *to, uint32_t n)
{
    (void)c;
    uint8_t *b = to;
    if (dead) return -1;
    assert(at + n <= SIZE);
    memcpy(b, mem + at, n);
    if (fails(&bad_read)) { if (!rubbish) return -1; for (uint32_t i = 0; i < n; i++) b[i] ^= (uint8_t)(rand() | 1); }
    for (uint32_t i = sick_at; i < sick_at + sick_n; i++) if (i >= at && i < at + n) b[i - at] ^= sick_noise ? (uint8_t)rand() : 1;
    return 0;
}
static int f_write(void *c, uint32_t at, const void *from, uint32_t n)
{
    (void)c;
    if (dead) return -1;
    assert(at + n <= SIZE);
    if (fails(&bad_write) || (int)(at / ST_SECTOR) == worn) return -1;
    for (uint32_t i = 0; i < n; i++) {
        const uint8_t b = ((const uint8_t *)from)[i];
        if (!budget) { mem[at + i] &= b | (uint8_t)rand(); dead = true; return -1; }          // some of the bits
        if (budget > 0) budget--;
        mem[at + i] &= b;
    }
    return 0;
}
static int f_erase(void *c, uint32_t at, uint32_t n)
{
    (void)c;
    if (dead) return -1;
    assert(at % ST_SECTOR == 0 && n % ST_SECTOR == 0 && at + n <= SIZE);
    if (fails(&bad_erase)) return -1;
    for (uint32_t s = at; s < at + n; s += ST_SECTOR) {
        if ((int)(s / ST_SECTOR) == worn) return -1;
        if (budget >= 0 && budget < 64) { for (int i = 0; i < ST_SECTOR; i++) mem[s + i] |= (uint8_t)rand(); dead = true; return -1; }
        if (budget > 0) budget -= 64;
        memset(mem + s, 0xFF, ST_SECTOR);
        erases[s / ST_SECTOR]++;
    }
    return 0;
}
static const st_flash_t FL = { .read = f_read, .write = f_write, .erase = f_erase, .size = SIZE };
static void heal(void) { bad_read = bad_write = bad_erase = budget = worn = -1; bad_run = 1; dead = rubbish = sick_noise = false; sick_n = 0; }

static uint32_t zero(void) { return 0; }
static void first_list(store_t *s)                           // on a frame of which the settings say that it has never had one. Its photos get the numbers 1, 2, 3 ...
{
    st_flash_t f = FL;
    f.none_yet = true;
    f.random = zero;
    assert(st_begin(s, &f) == ST_OK && st_mount(s, &FL) == ST_OK);
}
static const uint8_t *picture(uint32_t of)                   // each one has another
{
    static uint8_t made[16][ST_FRAME_BYTES]; static uint32_t is[16];
    uint8_t *f = made[of % 16];
    if (is[of % 16] == of + 1) return f;
    is[of % 16] = of + 1;
    uint32_t x = of * 2654435761u + 1;
    for (int i = 0; i < ST_FRAME_BYTES; i++) { x = x * 1664525u + 1013904223u; f[i] = (uint8_t)(x >> 24); }
    return f;
}
static st_meta_t about(uint32_t n)
{
    st_meta_t m = { .taken = n, .added = n + 1, .orientation = n & 3 };
    snprintf(m.title, sizeof m.title, "photo %u", n);
    return m;
}
static st_err_t add(store_t *s, uint32_t n, uint32_t *id) { const st_meta_t m = about(n); return st_add(s, &m, picture(n), id); }
static inline void whole(store_t *s, uint32_t id, uint32_t n)       // this is photo n, with every byte and all that belongs to it
{
    static uint8_t got[ST_FRAME_BYTES];
    const st_meta_t want = about(n);
    st_meta_t m;
    assert(st_meta(s, id, &m) == ST_OK && m.taken == want.taken && m.orientation == want.orientation && !strcmp(m.title, want.title));
    assert(st_read_checked(s, id, got) == ST_OK && !memcmp(got, picture(n), ST_FRAME_BYTES));
}
static inline bool traces(uint32_t n)                               // is any piece of this picture still in the flash?
{
    const uint8_t *f = picture(n);
    for (uint32_t i = 0; i < SLOTS * ST_SLOT_BYTES; i += 16) if (i % ST_SLOT_BYTES + 16 <= ST_FRAME_BYTES && !memcmp(mem + ST_INDEX_BYTES + i, f + i % ST_SLOT_BYTES, 16)) return true;
    return false;
}
