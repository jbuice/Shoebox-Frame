// SPDX-License-Identifier: MIT
// Simulated NOR flash for the store tests: writes only clear bits, power can fail at any point of any operation, and
// single reads, writes or erases can report an error or (reads) deliver wrong data once. Places can be read wrong for a while or for good, sectors can be worn
// out, what was cut off can read differently each time, and the whole flash can be away for a moment.
#pragma once
#include "../main/store_core.h"
#include "../main/proto_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SLOTS
#define SLOTS 12
#endif
#define SIZE (ST_INDEX_BYTES + SLOTS * ST_SLOT_BYTES)
static uint8_t mem[SIZE];
static long budget = -1;          // bytes that may still be programmed/erased before the power fails; -1 = no limit
static uint32_t erases[SIZE / ST_SECTOR];
static bool dead;
static long bad_read = -1, bad_write = -1, bad_erase = -1;   // countdown to the one that fails, -1 = none
static long bad_run = 1, bad_done;                            // ... and so many in a row do: one failing call alone changes nothing, the store tries each record three times
static inline bool sim_fails(long *in) { if (*in < 0 || (*in)--) return false; if (++bad_done < bad_run) *in = 0; else bad_done = 0; return true; }
static bool flip;                                             // the failing read reports success but delivers rubbish
static long reads, writes, erase_calls;
// Places that are read wrong: the bytes in mem are right all the time, and so is every reading when the fault is over
typedef struct { uint32_t at, n; uint8_t bits; bool error; long times; bool hang; uint8_t weak[ST_SECTOR]; } sim_fault_t;      // bits: these are inverted, 0 = rubbish; times: -1 = for good, 0 = over
static sim_fault_t sim_fault[8];
// An erase or a writing that is cut off can leave cells between 0 and 1 behind (sim_hang): each reading says something else, until the sector has been erased, or a 0
// has been programmed there completely. `weak`: which bits. With times = 0 they are read right for the time being
static bool sim_hang;
static inline void sim_hangs(uint32_t from, uint32_t to, const uint8_t *data)      // some of the cells in this area, sometimes only one. data: what was being written, NULL = erasing
{
    for (unsigned k = 0; sim_hang && k < sizeof sim_fault / sizeof sim_fault[0]; k++) {
        if (sim_fault[k].times || sim_fault[k].hang) continue;
        uint32_t n = rand() % 3 ? 1 + (uint32_t)rand() % (to - from) : 1, at = from + (uint32_t)rand() % (to - from - n + 1);
        sim_fault[k] = (sim_fault_t){ .at = at, .n = n, .times = -1, .hang = true };
        for (uint32_t i = 0; i < n; i++) sim_fault[k].weak[i] = (uint8_t)((n == 1 ? 1 << rand() % 8 : rand()) & (data ? ~data[at - from + i] : 0xFF));
        return;
    }
}
static inline bool sim_firm(uint32_t from, uint32_t to)       // no such cell there
{
    bool none = true;
    for (unsigned k = 0; k < sizeof sim_fault / sizeof sim_fault[0]; k++) if (sim_fault[k].hang && sim_fault[k].times && sim_fault[k].at < to && sim_fault[k].at + sim_fault[k].n > from) none = false;
    return none;
}
static inline void sim_erased_now(uint32_t from, uint32_t to)
{
    for (unsigned k = 0; k < sizeof sim_fault / sizeof sim_fault[0]; k++) if (sim_fault[k].hang && sim_fault[k].at >= from && sim_fault[k].at < to) sim_fault[k] = (sim_fault_t){ 0 };
}
static inline void sim_programmed(uint32_t from, uint32_t to, const uint8_t *data)
{
    for (unsigned k = 0; k < sizeof sim_fault / sizeof sim_fault[0]; k++) {
        sim_fault_t *f = &sim_fault[k];
        bool any = false;
        if (!f->hang || f->at >= to || f->at + f->n <= from) continue;
        for (uint32_t i = 0; i < f->n; i++) { if (f->at + i >= from && f->at + i < to) f->weak[i] &= data[f->at + i - from]; any |= f->weak[i]; }
        if (!any) *f = (sim_fault_t){ 0 };
    }
}
// For a moment the flash does not answer: after so many readings, and for so many. All of them say 0xFF, nothing is written or erased meanwhile, and nobody is told
static long sim_gone = -1, sim_gone_for;
// Bad times: the accesses to one area go wrong in this way, all of them or one in so many, for so many times or (0) until it is BAD_NOT again. The first ones concern readings, the
// others writing and erasing: refused = nothing happens, and an error; silent = nothing happens, and no error; called = it happens, but is called an error
enum { BAD_NOT, BAD_BLANK, BAD_ZERO, BAD_ERROR, BAD_BIT, BAD_NOISE, BAD_REFUSED, BAD_SILENT, BAD_CALLED, BAD_KINDS };
static struct { uint8_t kind; uint32_t from, to; int in; long times; uint32_t set; } sim_bad;            // set: of the index only these sectors, one bit each; 0 = all
static inline int sim_goes_bad(bool reading, uint32_t at, uint32_t n)
{
    int kind = sim_bad.kind;
    if (!kind || !n || reading != (kind < BAD_REFUSED) || at >= sim_bad.to || at + n <= sim_bad.from || (sim_bad.in > 1 && rand() % sim_bad.in)) return BAD_NOT;
    if (sim_bad.set && at < ST_INDEX_BYTES && !(sim_bad.set >> at / ST_SECTOR & 1)) return BAD_NOT;
    if (sim_bad.times && !--sim_bad.times) sim_bad.kind = BAD_NOT;
    return kind;
}
// Sectors that are worn out: erasing reports an error, or changes nothing and says so to nobody; writing reports an error; a byte that stays 0. DEAD: the first and the third, so it keeps what it holds
enum { WORN_NOT, WORN_ERASE, WORN_SILENT, WORN_WRITE, WORN_BYTE, WORN_DEAD, WORN_KINDS };
static uint8_t sim_worn[SIZE / ST_SECTOR];
static uint32_t sim_looked[SLOTS], sim_headers[SLOTS];        // whole pictures and headers read, by slot
static long sim_spent, sim_mark[256]; static int sim_marks;   // what writing and erasing has cost so far, counted like budget, and at which points an access began
static int sim_erased = -1;                                   // an interrupted erase has got so far: percent of the bits, -1 = about half of them
static inline void sim_begins(void) { if (sim_marks < 256) sim_mark[sim_marks++] = sim_spent; }
static inline bool sim_away(void) { return sim_gone >= 0 && reads > sim_gone && reads <= sim_gone + sim_gone_for; }

static int f_read(void *c, uint32_t o, void *b, uint32_t n)
{
    (void)c; reads++;
    if (dead) return -1;
    assert(o + n <= SIZE);
    memcpy(b, mem + o, n);
    if (sim_away()) { memset(b, 0xFF, n); return 0; }
    if (o >= ST_INDEX_BYTES && n == ST_FRAME_BYTES) sim_looked[(o - ST_INDEX_BYTES) / ST_SLOT_BYTES]++;
    if (o >= ST_INDEX_BYTES && o % ST_SLOT_BYTES == ST_HDR_OFF) sim_headers[(o - ST_INDEX_BYTES) / ST_SLOT_BYTES]++;
    if (sim_fails(&bad_read)) {
        if (!flip) return -1;
        for (uint32_t i = 0; i < n; i++) ((uint8_t *)b)[i] ^= (uint8_t)(rand() | 1);
    }
    for (unsigned k = 0; k < sizeof sim_fault / sizeof sim_fault[0]; k++) {
        sim_fault_t *f = &sim_fault[k];
        if (!f->times || f->at >= o + n || f->at + f->n <= o) continue;
        if (f->times > 0) f->times--;
        if (f->error) return -1;
        for (uint32_t i = f->at < o ? o : f->at; i < f->at + f->n && i < o + n; i++)
            ((uint8_t *)b)[i - o] ^= f->hang ? f->weak[i - f->at] & (uint8_t)rand() : f->bits ? f->bits : (uint8_t)(rand() | 1);
    }
    switch (sim_goes_bad(true, o, n)) {
    case BAD_BLANK: memset(b, 0xFF, n); break;
    case BAD_ZERO: memset(b, 0, n); break;
    case BAD_ERROR: return -1;
    case BAD_BIT: ((uint8_t *)b)[(uint32_t)rand() % n] ^= (uint8_t)(1 << rand() % 8); break;
    case BAD_NOISE: for (int k = 1 + rand() % 40; k--;) ((uint8_t *)b)[(uint32_t)rand() % n] ^= (uint8_t)(1 << rand() % 8); break;
    }
    return 0;
}
static int f_write(void *c, uint32_t o, const void *b, uint32_t n)
{
    (void)c; writes++;
    if (dead) return -1;
    assert(o + n <= SIZE);
    if (sim_away()) return 0;
    if (sim_fails(&bad_write)) return -1;
    const int bad = sim_goes_bad(false, o, n);
    if (bad == BAD_REFUSED || bad == BAD_SILENT) return bad == BAD_REFUSED ? -1 : 0;
    sim_begins();
    sim_spent += n;
    uint32_t i = 0;
    for (; i < n; i++) {
        if (sim_worn[(o + i) / ST_SECTOR] == WORN_WRITE || sim_worn[(o + i) / ST_SECTOR] == WORN_DEAD) break;
        uint32_t piece = 64 - (o + i) % 64 < n - i ? 64 - (o + i) % 64 : n - i;
        if (sim_hang && budget >= 0 && budget < (long)piece && (!i || (o + i) % 64 == 0)) {      // the chip programs 64 bytes at once: some of all their bits are there already
            for (uint32_t k = 0; k < piece * 8; k++) if (!(((const uint8_t *)b)[i + k / 8] >> k % 8 & 1) && rand() % (long)piece < budget) mem[o + i + k / 8] &= (uint8_t)~(1 << k % 8);
            sim_hangs(o + i, o + i + piece, (const uint8_t *)b + i);
            dead = true;
            break;
        }
        if (budget == 0) { mem[o + i] &= ((const uint8_t *)b)[i] | (uint8_t)rand(); dead = true; break; }       // half-programmed byte
        if (budget > 0) budget--;
        mem[o + i] &= ((const uint8_t *)b)[i];
    }
    sim_programmed(o, o + i, b);
    return i < n || bad ? -1 : 0;
}
static int f_erase(void *c, uint32_t o, uint32_t n)
{
    (void)c; erase_calls++;
    if (dead) return -1;
    assert(o % ST_SECTOR == 0 && n % ST_SECTOR == 0 && o + n <= SIZE);
    if (sim_away()) return 0;
    if (sim_fails(&bad_erase)) return -1;
    const int bad = sim_goes_bad(false, o, n);
    if (bad == BAD_REFUSED || bad == BAD_SILENT) return bad == BAD_REFUSED ? -1 : 0;
    for (uint32_t s = o; s < o + n; s += ST_SECTOR) {
        sim_begins();
        sim_spent += 64;
        if (budget >= 0 && budget < 64) {                        // interrupted erase: sector contents undefined
            for (int i = 0; i < ST_SECTOR; i++) {
                if (sim_erased < 0) mem[s + i] |= (uint8_t)rand();
                else for (int b = 0; b < 8; b++) if (rand() % 100 < sim_erased) mem[s + i] |= (uint8_t)(1 << b);
            }
            sim_hangs(s, s + ST_SECTOR, NULL);
            dead = true;
            return -1;
        }
        if (budget > 0) budget -= 64;
        if (sim_worn[s / ST_SECTOR] == WORN_ERASE || sim_worn[s / ST_SECTOR] == WORN_DEAD) return -1;
        if (sim_worn[s / ST_SECTOR] != WORN_SILENT) { memset(mem + s, 0xFF, ST_SECTOR); sim_erased_now(s, s + ST_SECTOR); }
        if (sim_worn[s / ST_SECTOR] == WORN_BYTE) mem[s + 8] = 0;
        erases[s / ST_SECTOR]++;
    }
    return bad ? -1 : 0;
}
static st_flash_t FL = { .read = f_read, .write = f_write, .erase = f_erase, .size = SIZE };        // none_yet and at_least: what the program knows from elsewhere. Nothing
static inline void heal(void) { bad_read = bad_write = bad_erase = budget = sim_gone = -1; bad_run = 1; bad_done = 0; dead = flip = false; memset(sim_fault, 0, sizeof sim_fault); memset(sim_worn, 0, sizeof sim_worn); sim_bad.kind = BAD_NOT; }

// The first list on a frame that has never had one. The numbers of its photos begin with 1. Up to version 1.3 the store made one by itself whenever it found none
#ifdef SHOWN_NOTICE
static inline uint32_t sim_zero(void) { return 0; }
static inline st_err_t sim_first_on(store_t *s, st_flash_t f)
{
    st_flash_t known = f;
    known.none_yet = true;
    known.random = sim_zero;
    st_err_t e = st_begin(s, &known);
    return e ? e : st_mount(s, &f);
}
#else
static inline st_err_t sim_first_on(store_t *s, st_flash_t f) { return st_mount(s, &f); }
#endif
static inline st_err_t sim_first(store_t *s) { return sim_first_on(s, FL); }

static uint8_t *frame(uint32_t seed)
{
    enum { KEPT = SLOTS < 64 ? 64 : SLOTS };                      // the last ones: they are compared again and again
    static uint8_t made[KEPT][ST_FRAME_BYTES];
    static uint32_t of[KEPT];
    uint8_t *f = made[seed % KEPT];
    if (of[seed % KEPT] == seed + 1) return f;
    of[seed % KEPT] = seed + 1;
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

// A list of version 1.2, from its description. Photo x lies in place x - 1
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
} sim_o3;
static inline void sim_old_list(uint32_t seq, const void *r, size_t n) { memset(mem + (seq - 1) % 16 * ST_SECTOR, 0xFF, ST_SECTOR); memcpy(mem + (seq - 1) % 16 * ST_SECTOR, r, n); }
static inline void sim_list_12(uint32_t seq, int n, int used)            // n photos; after that, places that have to be erased
{
    memset(&sim_o3, 0, sizeof sim_o3);
    sim_o3.magic = 0x33495050; sim_o3.seq = seq; sim_o3.next_id = sim_o3.next_seq = (uint32_t)used + 1; sim_o3.count = (uint16_t)n; sim_o3.cursor = (uint16_t)(used - 1); sim_o3.alloc_slot = 0xFFFF;
    for (int i = 0; i < SLOTS; i++) sim_o3.state[i / 2] |= (uint8_t)((i < n ? SL_LIVE : i < used ? SL_DIRTY : SL_FOREIGN) << i % 2 * 4);
    for (int i = 0; i < n; i++) { sim_o3.id[i] = (uint32_t)i + 1; sim_o3.order[i] = sim_o3.round[i] = (uint16_t)i; }
    sim_o3.crc = crc32_update(0, &sim_o3, sizeof sim_o3 - 4);
    sim_old_list(seq, &sim_o3, sizeof sim_o3);
}

// The parts of a test program.   PROGRAM: all of them.   PROGRAM PART: this one.   PROGRAM PART FROM TO: some of its steps, or a life: its number, and how many events it has.
// PROGRAM list: the calls that make up the whole program, for run_store.sh, which so has no list of its own in which a part could be missing or be left over.
// A word that is no part is an error, and not a test that has passed
typedef struct { const char *name; void (*run)(void); void (*some)(int from, int to); int steps, each; } part_t;
#define PART(name, f) { #name, .run = f }
#define STEPPED(name, f, all, one) { #name, .some = f, .steps = all, .each = one }           // so many steps, and so many of them make one call. 0, 0: a life
static inline int sim_number(const char *s) { char *end; long n = strtol(s, &end, 10); if (!*s || *end) { fprintf(stderr, "not a number: %s\n", s); exit(2); } return (int)n; }
static inline int sim_parts(int c, char **v, const part_t *p, int n)
{
    const char *word = c > 1 ? v[1] : "";
    const bool list = !strcmp(word, "list");
    bool ran = list;
    setvbuf(stdout, NULL, _IOLBF, 0);            // so that what was printed before a failure can be seen
    for (; n; n--, p++) {
        if (list && p->run) puts(p->name);
        for (int i = 0; list && i < p->steps; i += p->each) printf("%s %d %d\n", p->name, i, i + p->each < p->steps ? i + p->each : p->steps);
        if (list || (*word ? strcmp(word, p->name) || (c == 2 ? !p->run && !p->steps : c != 4 || !p->some) : !p->run && !p->steps)) continue;
        srand(1);
        if (c == 4) p->some(sim_number(v[2]), sim_number(v[3])); else if (p->run) p->run(); else p->some(0, p->steps);
        ran = true;
    }
    if (!ran) { fprintf(stderr, "no such part: %s\n", word); return 2; }
    if (!list) printf("%s ok\n", *word ? word : "all parts");
    return 0;
}
