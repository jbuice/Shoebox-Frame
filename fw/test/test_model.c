// SPDX-License-Identifier: MIT
// Does the program do what the model does? model/rules.h has the rules of the settings log alone, and millions of lives have tried them out; fw/main/three_core.c has them once more, for real bytes.
// Here the model lives, with trouble and power cuts. At each start both get the same flash memory, one as a drawing and one byte by byte, and the same place that does not work, and both put it in
// order and save something. Afterwards the two have to be alike: what is in force, every page, every erase, and what is kept in memory. So a rule that is missing in the program, or is another one
// there, shows here at once, before it does harm.
//   test_model FROM TO        random lives of the model
#define main model_main
#include "model/model.c"
#undef main
#include "../main/proto_core.h"
#include "../main/three_core.h"
_Static_assert(PG == THREE_PAGES, "the same size, see SHORT");

// ---- the flash memory of the program ----
static uint8_t chip[3][4096];
static long wear[3];
static int rd(int p, uint32_t at, void *to, uint32_t n)
{
    static uint32_t noise = 1;
    const int how = T[p].on ? T[p].rd : WORKS;
    uint8_t *const b = to;
    if (how == FAILS) return -1;
    memcpy(b, chip[p] + at, n);
    for (uint32_t i = 0; i < n; i++) {
        if (how == LIES) b[i] = 0xFF;
        if (how == NONSENSE) { noise = noise * 1664525 + 1013904223; b[i] = (uint8_t)(noise >> 24); }
    }
    return 0;
}
static int wr(int p, uint32_t at, const void *from, uint32_t n)
{
    if (T[p].on && T[p].wr) return -1;
    for (uint32_t i = 0; i < n; i++) chip[p][at + i] &= ((const uint8_t *)from)[i];
    return 0;
}
static int er(int p) { wear[p]++; if (T[p].on && T[p].er) return -1; memset(chip[p], 0xFF, 4096); return 0; }

// ---- from the drawing to bytes, and back ----
static void put32(uint8_t *b, uint32_t v) { memcpy(b, &v, 4); }
static uint32_t get32(const uint8_t *b) { uint32_t v; memcpy(&v, b, 4); return v; }
static void draw(uint8_t b[256], const page_t *g)
{
    memset(b, g->kind == ZEROS ? 0 : 0xFF, 256);
    if (g->kind == SPECK) for (uint32_t i = 0, n = 1 + g->e.c % 60; i < n; i++) b[(g->e.gen + 4 * i) % 252] &= (uint8_t)~(1u << (i + g->e.gen) % 8);
    if (g->kind == BLANK || g->kind == ZEROS || g->kind == SPECK) return;
    memset(b, 0, 176);
    put32(b, 0x54534150); put32(b + 4, 0x32535050); put32(b + 8, g->e.gen); b[12] = 144; b[14] = g->e.sole;
    for (int p = 0; p < 3; p++) { put32(b + 16 + 4 * p, g->e.given[p]); b[28 + p] = g->e.tries[p]; }
    b[32] = (uint8_t)g->e.c; b[33] = (uint8_t)(g->e.c >> 8);
    put32(b + 176, crc32_update(0, b, 176));
    if (g->kind == BAD) b[100] ^= 1;
    if (g->seal == SEALED) put32(b + 252, 0);
}
static page_t drawing_of(const uint8_t b[256])
{
    page_t g = { .kind = BAD, .seal = get32(b + 252) ? UNSEALED : SEALED };
    int k = 0;
    for (int i = 0; i < 256; i++) k += __builtin_popcount(b[i]);
    if (k == 2048) return (page_t){ .kind = BLANK };
    if (k >= 2048 - 64) return (page_t){ .kind = SPECK };
    if (k <= 64) return (page_t){ .kind = ZEROS };
    if (get32(b + 4) != 0x32535050 || get32(b + 176) != crc32_update(0, b, 176)) return g;
    g.kind = GOOD;
    g.e.gen = get32(b + 8); g.e.sole = b[14]; g.e.c = (uint16_t)(b[32] | b[33] << 8);
    for (int p = 0; p < 3; p++) { g.e.given[p] = get32(b + 16 + 4 * p); g.e.tries[p] = b[28 + p]; }
    return g;
}

// ---- side by side ----
static uint64_t life_no;
static long compared, with_trouble;
static page_t G[3][PG], H[3][PG];                          // what both have begun with: this step, and all of it
static void both(const char *what)
{
    static const char *KIND[] = { "blank", "", "BAD", "weak", "weak-blank", "ZEROS", "speck", "weak-speck", "weak-zeros" };
    printf("  %s:\n", what);
    for (int p = 0; p < 3; p++) for (int w = 0; w < 3; w++) {
        printf("   %d %s:", p, w == 0 ? "before " : w == 1 ? "model  " : "program");
        for (int i = 0; i < PG; i++) {
            const page_t g = w == 0 ? G[p][i] : w == 1 ? F[p][i] : drawing_of(chip[p] + 256 * i);
            if (g.kind == BLANK) { printf(" ."); continue; }
            printf(" %s", KIND[g.kind]);
            if (g.kind == GOOD) printf("%u%s=%u", g.e.gen, g.seal == SEALED ? "" : "?", g.e.c);
            if (g.kind == GOOD && g.e.sole) printf("s%d", g.e.sole - 1);
            if (g.kind == GOOD && (g.e.tries[0] || g.e.tries[1] || g.e.tries[2])) printf("t%d%d%d", g.e.tries[0], g.e.tries[1], g.e.tries[2]);
        }
        printf(T[p].on && w == 0 ? "  (reading %d, writing %d, erasing %d, from %d)\n" : "\n", T[p].rd, T[p].wr, T[p].er, T[p].from);
    }
}
static bool like(const page_t *a, const page_t *b) { return a->kind == b->kind && (a->kind != GOOD || (a->seal == b->seal && same(&a->e, &b->e))); }
static int alike(const char *what, const judge_t *j, const three_t *t)
{
    const char *no = NULL;
    for (int p = 0; p < 3; p++) {
        for (int i = 0; i < PG; i++) {
            const page_t a = F[p][i], b = drawing_of(chip[p] + 256 * i);
            // (A place that shows nothing, whatever is in it: where a write came to nothing the model knows which page is blank all the same, and tries that one. The program tries the same page once more)
            if (T[p].on && T[p].rd == LIES && like(&b, &H[p][i])) continue;
            if (!like(&a, &b)) no = "a page";
        }
        if (erases[p] != wear[p]) no = "the number of erases";
        if ((seen_bad[p] < STARTS_BAD ? seen_bad[p] : STARTS_BAD) != t->kept->seen_bad[p] || tired[p] != t->kept->tired[p] || rest[p] != t->kept->rest[p] || pause_[p] != t->kept->pause[p]) no = "what is kept in memory";
    }
    if (least != t->kept->least) no = "the generation that was settled last";
    if (j->known != (int)t->known || (j->known && (j->w.gen != t->now.gen || j->w.c != (t->now.content[0] | t->now.content[1] << 8)))) no = "what is in force";
    compared++;
    if (!no) return 0;
    printf("NOT ALIKE: life %llu, %s: %s. Model: known %d, generation %u; program: known %d, generation %u\n", (unsigned long long)life_no, what, no, j->known, j->w.gen, t->known, t->now.gen);
    for (int p = 0; p < 3; p++) printf("  place %d in the model: %ld erases, bad for %d starts, tired %d, rests %d of %d; in the program: %ld, %d, %d, %d of %d\n", p, erases[p], seen_bad[p], tired[p], rest[p], pause_[p], wear[p],
                                       t->kept->seen_bad[p], t->kept->tired[p], t->kept->rest[p], t->kept->pause[p]);
    both("the pages");
    exit(1);
}
// A start and a saving from here, in the model and in the program; afterwards the life goes on as if nothing had been
static void side_by_side(void)
{
    static page_t F0[3][PG];
    trouble_t T0[3];
    int kept0[12];
    long erases0[3], in_row0[3], idle0[3];
    const uint64_t rs0 = rs;
    const uint32_t least0 = least;
    void (*const tick0)(void) = tick;
    memcpy(F0, F, sizeof F); memcpy(T0, T, sizeof T); memcpy(erases0, erases, sizeof erases0); memcpy(in_row0, in_row, sizeof in_row0); memcpy(idle0, idle, sizeof idle0);
    for (int p = 0; p < 3; p++) { kept0[p] = seen_bad[p]; kept0[3 + p] = tired[p]; kept0[6 + p] = rest[p]; kept0[9 + p] = pause_[p]; }
    // What reads now this way, now that way, is one of the two here. And what does not work does so in a way that both can know
    for (int p = 0; p < 3; p++) for (int i = 0; i < PG; i++) {
        page_t *const g = &F[p][i];
        if (g->kind == WEAK) g->kind = rnd(2) ? GOOD : BAD;
        if (g->kind == WEAK_ZEROS) { g->kind = rnd(2) ? ZEROS : BAD; g->seal = (uint8_t)rnd(3); }
        if (g->kind == WEAK_BLANK) *g = (page_t){ .kind = rnd(2) ? BLANK : BAD };
        if (g->kind == WEAK_SPECK) g->kind = rnd(2) ? BLANK : SPECK;
        if (g->kind == SPECK) *g = (page_t){ .kind = SPECK, .e = { .gen = rnd(252), .c = (uint16_t)rnd(60) } };
        if (g->seal == WEAK_SEAL) g->seal = rnd(2) ? SEALED : UNSEALED;
        if (g->kind == BLANK || g->kind == ZEROS) *g = (page_t){ .kind = g->kind };
        draw(chip[p] + 256 * i, g);
    }
    memcpy(G, F, sizeof F); memcpy(H, F, sizeof F);
    const int sick = rnd(3) ? (int)rnd(3) : -1;
    for (int p = 0; p < 3; p++) T[p] = (trouble_t){ p == sick, (uint8_t)rnd(4), (uint8_t)rnd(2), (uint8_t)rnd(2), 0 };
    with_trouble += sick >= 0;
    // The text in the last page by which a place proves that it can be read: who has it already need not take a write for that. In the model everybody has to
    for (int p = 0; p < 3; p++) { char text[17]; snprintf(text, sizeof text, "This is place %d.", p + 1); memset(chip[p] + 256 * PG, 0xFF, 4096 - 256 * PG); if (!(T[p].on && T[p].wr)) memcpy(chip[p] + 4096 - 16, text, 16); }
    // Some differences are meant, all of them where nothing can be written, and are kept out of this. An entry that got no seal is written over itself before it gets one (`again`): if that fails, the model knows all the same whether
    // the entry is right; the program does not, and leaves it. A place that is all zeros already needs no more of them before it is erased: the program sees that, the model does not. And in a place that is blank it is the program that finds out
    // before the erase that nothing can be written there (see `zeros`), and the model after it
    if (sick >= 0) {
        bool zero = false, open_end = false, empty = true;
        for (int i = 0; i < PG; i++) { const page_t *g = &F[sick][i]; zero |= g->kind == ZEROS; empty &= g->kind == BLANK; if (g->kind != BLANK && g->kind != SPECK) open_end = g->kind == GOOD && g->seal != SEALED; }
        if (zero || open_end || empty) T[sick].wr = WORKS;
    }
    for (int p = 0; p < 3; p++) erases[p] = wear[p] = 0;
    three_kept_t kept = { .least = least };
    for (int p = 0; p < 3; p++) { kept.seen_bad[p] = (uint8_t)(seen_bad[p] < STARTS_BAD ? seen_bad[p] : STARTS_BAD); kept.tired[p] = (uint8_t)tired[p]; kept.rest[p] = (uint16_t)rest[p]; kept.pause[p] = (uint16_t)pause_[p]; }
    three_t t = { .f = { rd, wr, er }, .kept = &kept };
    tick = NULL; tried = 0;
    judge_t j = put_right(true);
    three_put_right(&t, true);
    alike("a start", &j, &t);
    for (int k = 0; k < 2 && j.known == 2; k++) {
        uint8_t c[THREE_LEN] = { (uint8_t)(20000 + k), (uint8_t)((20000 + k) >> 8) };
        memcpy(G, F, sizeof F);
        const bool insist = rnd(3) == 0;
        j = save((uint16_t)(20000 + k), insist);
        if (j.known == 1) j = put_right(false);
        three_save(&t, c, insist);
        alike("a saving", &j, &t);
        memcpy(G, F, sizeof F);
        j = put_right(false);
        three_put_right(&t, false);
        alike("after a saving", &j, &t);
    }
    memcpy(F, F0, sizeof F); memcpy(T, T0, sizeof T); memcpy(erases, erases0, sizeof erases0); memcpy(in_row, in_row0, sizeof in_row0); memcpy(idle, idle0, sizeof idle0);
    for (int p = 0; p < 3; p++) { seen_bad[p] = kept0[p]; tired[p] = kept0[3 + p]; rest[p] = kept0[6 + p]; pause_[p] = kept0[9 + p]; }
    rs = rs0; least = least0; tick = tick0;
}
static void one_life(uint64_t seed)
{
    static volatile int step;
    static uint16_t next;
    begin(); sow(seed);
    trouble_at = suspect = -1; excused = false; several = seed % 2; for_good = seed % 4 == 2; older = true; soft = seed / 16 % 2;
    rare = (uint32_t[]){ 15, 60, 200, 1000 }[rnd(4)]; lasting = (uint32_t[]){ 10, 40, 200, 2000 }[rnd(4)]; specks = (uint32_t[]){ 0, 0, 200, 2000 }[seed / 4 % 4];
    next = 2; tick = trouble;
    const int steps = 30 + (int)rnd(60);
    for (step = 0; step < steps; step++) {
        cut = rnd(3) ? (long)rnd(60) : -1;
        if (setjmp(off)) { cut = -1; torn = -1; if (rnd(3) == 0) forget(); }
        else {
            tried = 0;
            judge_t j = put_right(true);
            for (int k = 0; k < 5; k++) { if (j.known == 2) ask(next++); j = put_right(false); }
        }
        cut = -1;
        side_by_side();
    }
}
int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    for (life_no = strtoull(argv[1], NULL, 0); life_no < strtoull(argv[2], NULL, 0); life_no++) one_life(life_no);
    printf("%d pages, lives %s to %s of the model: the program does the same, %ld times compared, %ld starts with a place that does not work\n", PG, argv[1], argv[2], compared, with_trouble);
    return 0;
}
