// SPDX-License-Identifier: MIT
// Simulated NOR flash for the store tests: writes only clear bits, power can fail at any point of any operation, and
// single reads, writes or erases can report an error or (reads) deliver wrong data once.
#pragma once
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
static long bad_read = -1, bad_write = -1, bad_erase = -1;   // countdown to the one that fails, -1 = none
static bool flip;                                             // the failing read reports success but delivers rubbish
static long reads, writes, erase_calls;

static int f_read(void *c, uint32_t o, void *b, uint32_t n)
{
    (void)c; reads++;
    if (dead) return -1;
    assert(o + n <= SIZE);
    memcpy(b, mem + o, n);
    if (bad_read >= 0 && bad_read-- == 0) {
        if (!flip) return -1;
        for (uint32_t i = 0; i < n; i++) ((uint8_t *)b)[i] ^= (uint8_t)(rand() | 1);
    }
    return 0;
}
static int f_write(void *c, uint32_t o, const void *b, uint32_t n)
{
    (void)c; writes++;
    if (dead) return -1;
    assert(o + n <= SIZE);
    if (bad_write >= 0 && bad_write-- == 0) return -1;
    for (uint32_t i = 0; i < n; i++) {
        if (budget == 0) { mem[o + i] &= ((const uint8_t *)b)[i] | (uint8_t)rand(); dead = true; return -1; }   // half-programmed byte
        if (budget > 0) budget--;
        mem[o + i] &= ((const uint8_t *)b)[i];
    }
    return 0;
}
static int f_erase(void *c, uint32_t o, uint32_t n)
{
    (void)c; erase_calls++;
    if (dead) return -1;
    assert(o % ST_SECTOR == 0 && n % ST_SECTOR == 0 && o + n <= SIZE);
    if (bad_erase >= 0 && bad_erase-- == 0) return -1;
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
static const st_flash_t FL = { .read = f_read, .write = f_write, .erase = f_erase, .size = SIZE };
static inline void heal(void) { bad_read = bad_write = bad_erase = budget = -1; dead = flip = false; }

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
static inline void check(store_t *s, uint32_t id, uint32_t seed)
{
    static uint8_t got[ST_FRAME_BYTES];
    st_meta_t m;
    assert(st_meta(s, id, &m) == ST_OK && m.taken == seed && m.orientation == (seed & 3));
    char t[ST_TITLE_MAX];
    snprintf(t, sizeof t, "photo %u", seed);
    assert(!strcmp(t, m.title));
    assert(st_read_checked(s, id, got) == ST_OK && !memcmp(got, frame(seed), ST_FRAME_BYTES));
}
// Is any 16-byte piece of this picture still somewhere in the flash?
static inline bool traces(uint32_t seed)
{
    const uint8_t *f = frame(seed);
    for (uint32_t o = ST_INDEX_BYTES; o + 16 <= SIZE; o += 16)
        if ((o - ST_INDEX_BYTES) % ST_SLOT_BYTES + 16 <= ST_FRAME_BYTES && !memcmp(mem + o, f + (o - ST_INDEX_BYTES) % ST_SLOT_BYTES, 16)) return true;
    return false;
}
// The raw bytes of a slot, whatever the store thinks of it
static inline bool slot_blank(int slot)
{
    for (int i = 0; i < ST_SLOT_BYTES; i++) if (mem[ST_INDEX_BYTES + slot * ST_SLOT_BYTES + i] != 0xFF) return false;
    return true;
}
static inline bool slot_holds(int slot, uint32_t seed) { return !memcmp(mem + ST_INDEX_BYTES + slot * ST_SLOT_BYTES, frame(seed), ST_FRAME_BYTES); }
