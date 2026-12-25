// SPDX-License-Identifier: MIT
// The settings at moments by chance in the lives of fw/test, as real bytes, for ../settings.sh: areas.mjs lets the pages read them. It is built in two ways:
//   areas KIND FROM TO      lives of the model of the rules (fw/test/model, the arguments are those of model.c). What is only a drawing there gets bytes here, other ones each time
//   areas random            with -DREAL: lives of the real program on a flash that goes wrong (fw/test/test_lives.c, with its SEED and LIVES)
// For each moment 8 numbers of 32 bits, and then the three places, 12288 bytes. The numbers: how settled the settings are for a frame that starts right then and knows nothing from before (0 = nobody knows them, 1 = they have to be
// settled first, 2 = settled), their generation, their photos, the CRC-32 of the content; and the same four as the model says them (-DREAL: they are the first ones once more).
// EVERY=n: one access in n is such a moment. DICE=n: other moments, and other bytes
#include <stdint.h>
static void moment(void);
#ifdef REAL
#define tick(...) (moment(), tick(__VA_ARGS__))            // (whoever fills in `tick` is asked before every access. Its name alone stays as it is)
#define main lives_main
#include "test_lives.c"
#undef tick
#else
static void power_void();                                  // `power` of the model, which it calls with every write, erase or seal
static void power_(void) { moment(); power_void(); }
#define power(...) power_##__VA_ARGS__()
#define main lives_main
#include "model/model.c"
#undef power
#include "../main/proto_core.h"
#include "../main/three_core.h"
_Static_assert(PG == THREE_PAGES, "the same size, see SHORT");
#endif
#undef main
#include <unistd.h>

static FILE *areas;
static uint32_t every = 200;
static uint64_t dice64 = 88172645463325252ull;             // not the dice of the lives: they must go on as if nobody had looked
static uint32_t d(uint32_t n) { dice64 ^= dice64 << 13; dice64 ^= dice64 >> 7; dice64 ^= dice64 << 17; return (uint32_t)((dice64 >> 13) % n); }
static uint8_t A[3][4096];
static int rd_(int p, uint32_t at, void *to, uint32_t n) { memcpy(to, A[p] + at, n); return 0; }
static int no_write(int p, uint32_t at, const void *from, uint32_t n) { (void)p; (void)at; (void)from; (void)n; return -1; }
static int no_erase(int p) { (void)p; return -1; }
static void write_out(uint32_t a[8], bool twice)
{
    three_kept_t kept = { 0 };
    three_t t = { .f = { rd_, no_write, no_erase }, .kept = &kept };
    three_read(&t);
    a[0] = t.known; if (t.known) { a[1] = t.now.gen; a[2] = t.now.content[104]; a[3] = crc32_update(0, t.now.content, THREE_LEN); }
    if (twice) memcpy(a + 4, a, 16);
    if (fwrite(a, 4, 8, areas) != 8 || fwrite(A, 1, sizeof A, areas) != sizeof A) _exit(3);         // nobody reads it any more
}

#ifdef REAL
static void moment(void)                                   // cells between 0 and 1 are one of the two here, by chance
{
    if (d(every)) return;
    memcpy(A, chip, sizeof A);
    for (int i = 0; i < weaks; i++) if (weak[i].s < 3) A[weak[i].s][weak[i].bit / 8] ^= (uint8_t)(d(2) << weak[i].bit % 8);
    for (int s = 0; s < 3; s++) for (int o = 0; o < 4096; o++) A[s][o] ^= fog[s][o] & (uint8_t)d(256);
    write_out((uint32_t[8]){ 0 }, true);
}
#else
static void put32(uint8_t *b, uint32_t v) { memcpy(b, &v, 4); }
static void content(uint16_t c, uint8_t b[THREE_LEN]) { memset(b, 0, THREE_LEN); b[0] = (uint8_t)c; b[1] = (uint8_t)(c >> 8); b[38] = (uint8_t)(7 * c); b[104] = c % 5 ? 2 : 1; b[105] = c % 3; }
static void ones_in(uint8_t *b, uint32_t n, uint32_t k) { while (k--) b[d(n)] |= (uint8_t)(1u << d(8)); }                    // at most k
static void paint(uint8_t b[256], const page_t *g, int i)
{
    memset(b, g->kind == ZEROS ? 0 : 0xFF, 256);
    if (g->kind == SPECK) for (uint32_t k = 1 + d(64); k--;) b[d(256)] &= (uint8_t)~(1u << d(8));
    if (g->kind == ZEROS && !d(3)) ones_in(b, 256, d(65));
    if (g->kind == BLANK || g->kind == ZEROS || g->kind == SPECK) return;
    bool old = !i && !g->e.sole && g->seal == (g->kind == GOOD ? SEALED : UNSEALED) && d(2);                                  // a record of 1.4 says the same as an entry that names no place
    for (int p = 0; p < 3; p++) old = old && !g->e.given[p] && !g->e.tries[p];
    const uint32_t head = old ? 16 : 32, end = head + THREE_LEN;
    memset(b, 0, end); put32(b, 0x54534150); put32(b + 4, old ? 0x31535050 : 0x32535050); put32(b + 8, g->e.gen); b[12] = THREE_LEN; b[14] = g->e.sole;
    for (int p = 0; p < 3 && !old; p++) { put32(b + 16 + 4 * p, g->e.given[p]); b[28 + p] = g->e.tries[p]; }
    content(g->e.c, b + head); put32(b + end, crc32_update(0, b, end));
    if (g->kind == BAD) switch (d(5)) {
        case 0: b[d(end + 4)] ^= (uint8_t)(1u << d(8)); break;                     // one bit
        case 1: memset(b + 16 + d(end - 30), 0xFF, 14); break;                     // a part of it has not been written
        case 2: for (int k = 0; k < 252; k++) b[k] = (uint8_t)d(256); break;       // nonsense
        case 3: for (uint32_t k = 0; k < end + 4; k++) b[k] |= (uint8_t)d(256); break;                // an erase that was cut off
        default: b[head + 8] ^= 4; b[head + 118] ^= 1; break;
    }
    if (g->seal != UNSEALED && !old) put32(b + 252, 0);
    if (g->seal == WEAK_SEAL) ones_in(b + 252, 4, 1 + d(8));                       // enough of it, but not all
    if (g->seal == UNSEALED && !d(4)) { uint32_t x = 0; for (uint32_t k = d(24); k--;) x |= 1u << d(32); put32(b + 252, ~x); }      // begun, and not enough of it
}
static void moment(void)
{
    if (d(every)) return;
    static page_t F0[3][PG];
    static __typeof__(passed) passed0;
    trouble_t T0[3];
    const uint32_t least0 = least;
    const int dip0 = dip;
    void (*const tick0)(void) = tick;
    memcpy(F0, F, sizeof F); memcpy(T0, T, sizeof T); memcpy(passed0, passed, sizeof passed);
    memset(T, 0, sizeof T); tick = NULL; dip = 0; least = 0;        // a frame that reads well, and knows nothing from before
    memset(A, 0xFF, sizeof A);
    judge_t j = { 0 };
    for (int p = 0; p < 3; p++) {
        bool firm = true;
        for (int i = 0; i < PG; i++) {
            page_t *const g = &F[p][i];                    // what reads now this way, now that way, is one of the two here
            if (g->kind == WEAK) g->kind = d(2) ? GOOD : BAD;
            if (g->kind == WEAK_BLANK) { g->kind = d(4) ? BLANK : BAD; g->seal = UNSEALED; }
            if (g->kind == WEAK_SPECK) g->kind = d(2) ? SPECK : BLANK;
            if (g->kind == WEAK_ZEROS) { g->kind = d(2) ? ZEROS : BAD; g->seal = (uint8_t)d(3); }
            if (g->seal == WEAK_SEAL && d(2)) g->seal = UNSEALED;
            paint(A[p] + 256 * i, g, i);
            if (g->kind == GOOD && g->seal != UNSEALED) firm = g->seal == SEALED;
            if (g->seal == WEAK_SEAL) g->seal = SEALED;    // here nothing is left to chance: it is sealed, only its place is not in order as long as it is the last one
        }
        j.v[p] = look(p);
        j.v[p].clean = j.v[p].clean && firm;
    }
    weigh(&j);
    uint32_t a[8] = { 0, 0, 0, 0, (uint32_t)j.known };
    if (j.known) { uint8_t c[THREE_LEN]; content(j.w.c, c); a[5] = j.w.gen; a[6] = c[104]; a[7] = crc32_update(0, c, THREE_LEN); }
    write_out(a, false);
    memcpy(F, F0, sizeof F); memcpy(T, T0, sizeof T); memcpy(passed, passed0, sizeof passed); tick = tick0; dip = dip0; least = least0;
}
#endif

int main(int argc, char **argv)
{
    areas = fdopen(dup(1), "wb"); dup2(2, 1);              // what the lives themselves have to say goes the other way
    if (getenv("EVERY")) every = (uint32_t)atoi(getenv("EVERY"));
    if (getenv("DICE")) { dice64 ^= strtoull(getenv("DICE"), NULL, 0) * 0x9E3779B97F4A7C15ull; for (int i = 0; i < 9; i++) d(2); }
    const int r = lives_main(argc, argv);
    return fclose(areas) ? 3 : r;
}
