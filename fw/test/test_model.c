// SPDX-License-Identifier: MIT
// Does the program do what the model does? model/rules.h has the rules of the settings log alone, and millions of lives have tried them out; fw/main/three_core.c has them once more, for real bytes.
// Here the model lives, with trouble and power cuts. At each start both get the same flash memory, one as a drawing and one byte by byte, and the same places that do not work, none, one or two. Now and then a
// version is on trial first. Then both put it in order and save something. Afterwards the two have to be alike: what is in force, every page, every erase, and what is kept in memory. So a rule that is
// missing in the program, or is another one there, shows here at once, before it does harm.
//   test_model FROM TO        random lives of the model, of all its kinds: `kind` in one_life
#define main model_main
#include "model/model.c"
#undef main
#include "../main/proto_core.h"
#include "../main/three_core.h"
_Static_assert(PG == THREE_PAGES, "the same size, see SHORT");

// ---- the flash memory of the program ----
static uint8_t chip[3][4096], fog[3][256];                 // fog: cells of the last page that read differently each time, half of them, as long as they are not zero
static long wear[3];
static int rd(int p, uint32_t at, void *to, uint32_t n)
{
    static uint32_t noise = 1;
    const int how = T[p].on ? T[p].rd == OLDER ? at / 256 >= T[p].from ? LIES : WORKS : T[p].rd : WORKS;
    uint8_t *const b = to;
    if (how == FAILS) return -1;
    memcpy(b, chip[p] + at, n);
    for (uint32_t i = 0; i < n; i++) {
        noise = noise * 1664525 + 1013904223;
        if (at + i >= 256 * PG && at + i >= 4096 - 256) b[i] &= (uint8_t)(noise >> 24 | ~fog[p][(at + i) % 256]);
        if (how == LIES) b[i] = 0xFF;
        if (how == NONSENSE) b[i] = (uint8_t)(noise >> 24);
    }
    return 0;
}
static int wr(int p, uint32_t at, const void *from, uint32_t n)
{
    if (T[p].on && T[p].wr == FAILS) return -1;
    if (T[p].on && T[p].wr && at >= 4096 - 256 && *(const uint8_t *)from) return -1;          // QUIET: it has worked, and says that it has not. (Only the text never gets there: in the model such a place does not have it)
    for (uint32_t i = 0; i < n; i++) chip[p][at + i] &= ((const uint8_t *)from)[i];
    return T[p].on && T[p].wr ? -1 : 0;
}
static int er(int p) { wear[p]++; if (T[p].on && T[p].er == FAILS) return -1; memset(chip[p], 0xFF, 4096); memset(fog[p], 0, sizeof fog[p]); return T[p].on && T[p].er ? -1 : 0; }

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
static long compared, with_trouble, trials, left;         // left: see alike
static page_t G[3][PG];                                    // what both have begun this step with
static void all_pages(const char *what)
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
static bool all_zeros(const uint8_t *b) { return drawing_of(b).kind == ZEROS; }
static bool like(const page_t *a, const page_t *b) { return a->kind == b->kind && (a->kind != GOOD || (a->seal == b->seal && same(&a->e, &b->e))); }
// false: they are not, but have to part here. When a place is written over with zeros the program does not leave out what looks blank as long as the last page has no text, nor for the proof of a version on trial: so a place
// that begins with a blank page looks different after an erase that has failed. And a place that shows an older state of itself: there the model stops at the first page, for nothing can be right with a place that does not
// read well; the program goes on until it notices, some pages later
static bool alike(const char *what, const judge_t *j, const three_t *t)
{
    const char *no = NULL;
    bool parted = false;
    for (int p = 0; p < 3; p++) {
        for (int i = 0; i < PG; i++) {
            const page_t a = F[p][i], b = drawing_of(chip[p] + 256 * i);
            // (What looks blank, whatever is in it: where a write came to nothing the model knows which page is blank all the same, and tries that one. The program tries the same page once more)
            if (T[p].on && (T[p].rd == LIES || (T[p].rd == OLDER && i >= T[p].from))) continue;
            if (a.kind == BLANK && b.kind == ZEROS && all_zeros(chip[p])) { parted |= F[p][0].kind != ZEROS; continue; }
            if (!like(&a, &b)) no = "a page";
        }
        if (erases[p] != wear[p]) no = "the number of erases";
        if (seen_bad[p] != t->kept->seen_bad[p] || tired[p] != t->kept->tired[p] || rest[p] != t->kept->rest[p] || pause_[p] != t->kept->pause[p]) no = "what is kept in memory";
    }
    if (least != t->kept->least) no = "the generation that was settled last";
    if (tried != t->kept->tried) no = "the highest generation that was tried";
    if (j->known != (int)t->known || (j->known && (j->w.gen != t->now.gen || j->w.c != (t->now.content[0] | t->now.content[1] << 8)))) no = "what is in force";
    compared++;
    if (!no && !parted) return true;
    for (int p = 0; p < 3; p++) parted |= T[p].on && T[p].rd == OLDER && T[p].from && F[p][0].kind == ZEROS && all_zeros(chip[p]);
    if (parted) { left++; return false; }
    printf("NOT ALIKE: life %llu, %s: %s. Model: known %d, generation %u; program: known %d, generation %u\n", (unsigned long long)life_no, what, no, j->known, j->w.gen, t->known, t->now.gen);
    for (int p = 0; p < 3; p++) printf("  place %d in the model: %ld erases, bad for %d starts, tired %d, rests %d of %d; in the program: %ld, %d, %d, %d of %d\n", p, erases[p], seen_bad[p], tired[p], rest[p], pause_[p], wear[p],
                                       t->kept->seen_bad[p], t->kept->tired[p], t->kept->rest[p], t->kept->pause[p]);
    all_pages("the pages");
    exit(1);
}
static void text_into(int p) { memcpy(chip[p] + 4096 - 16, "This is place 1.", 16); chip[p][4094] = (uint8_t)('1' + p); }
// A start and a saving from here, in the model and in the program; afterwards the life goes on as if nothing had been
static void side_by_side(void)
{
    static page_t F0[3][PG];
    trouble_t T0[3];
    int kept0[15];
    long erases0[3], in_row0[3], idle0[3];
    const uint64_t rs0 = rs;
    const uint16_t least_c0 = least_c;
    const uint32_t least0 = least, tried0 = tried, sealing0 = sealing;
    void (*const tick0)(void) = tick;
    memcpy(F0, F, sizeof F); memcpy(T0, T, sizeof T); memcpy(erases0, erases, sizeof erases0); memcpy(in_row0, in_row, sizeof in_row0); memcpy(idle0, idle, sizeof idle0);
    for (int p = 0; p < 3; p++) { kept0[p] = seen_bad[p]; kept0[3 + p] = tired[p]; kept0[6 + p] = rest[p]; kept0[9 + p] = pause_[p]; kept0[12 + p] = (int)last[p]; }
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
    const int sick = rnd(3) ? (int)rnd(3) : -1, too_sick = sick >= 0 && !rnd(3) ? (sick + 1 + (int)rnd(2)) % 3 : -1;
    for (int p = 0; p < 3; p++) {
        T[p] = (trouble_t){ p == sick || p == too_sick, (uint8_t)rnd(6), (uint8_t[]){ WORKS, FAILS, QUIET }[rnd(3)], (uint8_t[]){ WORKS, FAILS, QUIET }[rnd(3)], (uint8_t)rnd(PG) };
        if (T[p].on && T[p].rd == ODD) {           // one page reads wrongly: for as long as this takes it is another one
            page_t *const g = &F[p][T[p].from];
            *g = g->kind == BLANK && rnd(2) ? (page_t){ .kind = SPECK, .e = { .gen = rnd(252), .c = (uint16_t)rnd(60) } } : rnd(2) ? (page_t){ .kind = BAD, .seal = (uint8_t)rnd(2) } : (page_t){ .kind = BLANK };
            draw(chip[p] + 256 * T[p].from, g);
            T[p].rd = WORKS;
        }
        if (T[p].on && T[p].rd == OLDER) {         // In the model nothing can be written then. So here everything looks blank from a page on that is not behind the first one where something would be written, and the last one before it needs no seal
            int end = 0, shown = -1;
            for (int i = 0; i < PG; i++) if (F[p][i].kind != BLANK && F[p][i].kind != SPECK) end = i + 1;
            T[p].from = (uint8_t)rnd(end < PG ? (uint32_t)end + 1 : PG);
            for (int i = T[p].from; i--;) if (F[p][i].kind == BLANK) T[p].from = (uint8_t)i;                     // (nor before a page that was left out: the program can write there, and see it)
            while (T[p].from && (F[p][T[p].from - 1].kind == BLANK || F[p][T[p].from - 1].kind == SPECK)) T[p].from--;
            for (int i = 0; i < T[p].from; i++) if (F[p][i].kind != BLANK && F[p][i].kind != SPECK) shown = i;
            if (shown >= 0 && F[p][shown].kind == GOOD && F[p][shown].seal != SEALED) T[p].from = 0;
        }
    }
    memcpy(G, F, sizeof F);
    with_trouble += sick >= 0;
    // The text in the last page by which a place proves that it can be read: who has it already need not take a write for that. In the model everybody has to. Or an erase that was cut off has left something else there
    for (int p = 0; p < 3; p++) {
        if (last[p] == CLEAR && !rnd(4)) last[p] = rnd(4) ? FOGGY : NOTHING_BUT_ZEROS;
        memset(chip[p] + 256 * PG, last[p] == NOTHING_BUT_ZEROS ? 0 : 0xFF, 4096 - 256 * PG);
        // (A place whose writes are said to have failed does not get the text. In the model it is not asked why that is missing. In the program the page has to be undecided, or it is the reading that fails)
        for (int i = 0; i < 256; i++) fog[p][i] = last[p] == FOGGY || (last[p] == CLEAR && T[p].on && T[p].wr) ? (uint8_t)rnd(256) : 0;
        if (last[p] == CLEAR && !(T[p].on && T[p].wr)) text_into(p);
        if (seen_bad[p] && rnd(2)) seen_bad[p] += (int)rnd(STARTS_LONG + 1 - (uint32_t)seen_bad[p]);          // (in these lives hardly any place shows nothing good for as long as that)
    }
    // Two differences are meant, both where nothing can be written, and are kept out of this. An entry that got no seal is written over itself before it gets one (`again`): if that fails, the model knows all the same whether the entry
    // is right; the program does not, and leaves it. And in a place that begins with a blank page it is the program that finds out before the erase that nothing can be written there (see `zeros`), and the model after it
    for (int p = 0; p < 3; p++) if (T[p].on && T[p].wr) {
        bool open_end = false;
        for (int i = 0; i < PG; i++) { const page_t *g = &F[p][i]; if (g->kind != BLANK && g->kind != SPECK) open_end = g->kind == GOOD && g->seal != SEALED; }
        if (F[p][0].kind == BLANK || (open_end && T[p].wr == FAILS)) { T[p].wr = WORKS; if (last[p] == CLEAR) { memset(fog[p], 0, sizeof fog[p]); text_into(p); } }
    }
    for (int p = 0; p < 3; p++) erases[p] = wear[p] = 0;
    three_kept_t kept = { .least = least, .from = crc32_update(0, (uint8_t[8]){ 0 }, 8), .sum = crc32_update(0, (uint8_t[THREE_LEN]){ (uint8_t)least_c, (uint8_t)(least_c >> 8) }, THREE_LEN), .sealing = sealing, .tried = tried };            // (all that is drawn here has the same mark, and the model knows none)
    for (int p = 0; p < 3; p++) { kept.seen_bad[p] = (uint8_t)seen_bad[p]; kept.tired[p] = (uint8_t)tired[p]; kept.rest[p] = (uint16_t)rest[p]; kept.pause[p] = (uint16_t)pause_[p]; }
    three_t t = { .f = { rd, wr, er }, .kept = &kept };
    tick = NULL;
    judge_t j = judge();
    three_read(&t);
    bool on = alike("what is there", &j, &t);
    // A version on trial, or it was just started again. (If only one place counts, and no other one is in order, the program does not even try to prove itself: it goes back. And to the model, which knows no cells, a last page
    // that is undecided is always a reason to go back; the program has a second look at that)
    bool second_look = false;
    for (int p = 0; p < 3; p++) second_look |= !j.v[p].good && !j.v[p].silent && !reads(p) && gives_way(p);
    if (on && !second_look && !rnd(6) && j.known == 2 && is_clean(&j, 0) + is_clean(&j, 1) + is_clean(&j, 2) >= 2) {
        trials++;
        trial(); three_prove(&t);
        j = judge();
        on = alike("a trial", &j, &t);
        memcpy(G, F, sizeof F);
    }
    if (on) {
        j = put_right(true);
        three_put_right(&t, true);
        on = alike("a start", &j, &t);
    }
    for (int k = 0; k < 2 && on && j.known == 2; k++) {
        uint8_t c[THREE_LEN] = { (uint8_t)(20000 + k), (uint8_t)((20000 + k) >> 8) };
        memcpy(G, F, sizeof F);
        const uint32_t how = rnd(3);
        j = save((uint16_t)(20000 + k), (int)how);
        if (j.known == 1) j = put_right(false);
        three_save(&t, c, (three_how_t)how);
        if (!(on = alike("a saving", &j, &t))) break;
        memcpy(G, F, sizeof F);
        j = put_right(false);
        three_put_right(&t, false);
        on = alike("after a saving", &j, &t);
    }
    memcpy(F, F0, sizeof F); memcpy(T, T0, sizeof T); memcpy(erases, erases0, sizeof erases0); memcpy(in_row, in_row0, sizeof in_row0); memcpy(idle, idle0, sizeof idle0);
    for (int p = 0; p < 3; p++) { seen_bad[p] = kept0[p]; tired[p] = kept0[3 + p]; rest[p] = kept0[6 + p]; pause_[p] = kept0[9 + p]; last[p] = kept0[12 + p]; }
    rs = rs0; least = least0; least_c = least_c0; tried = tried0; sealing = sealing0; tick = tick0;
}
static void one_life(uint64_t seed)
{
    static volatile int step;
    static uint16_t next;
    static trouble_t two[3];
    static int from, to;
    const enum { OLDER_ONES, ODD_ONES, TWINS, PAIR } kind = seed / 32 % 4;
    begin(); sow(seed);
    trouble_at = suspect = too = -1; excused = false; several = seed % 2; for_good = seed % 4 == 2; older = true; soft = seed / 16 % 2; odd = kind == ODD_ONES; twin = kind == TWINS;
    if (odd && seed & 4) updated();
    rare = (uint32_t[]){ 15, 60, 200, 1000 }[rnd(4)]; lasting = (uint32_t[]){ 10, 40, 200, 2000 }[rnd(4)]; specks = (uint32_t[]){ 0, 0, 200, 2000 }[seed / 4 % 4];
    next = 2; tick = kind == PAIR ? NULL : trouble;
    from = (int)rnd(20); to = from + (int[]){ 1, 2, 5, 20 }[rnd(4)];
    memset(two, 0, sizeof two);
    for (int k = 0, a = (int)rnd(3), b = (a + 1 + (int)rnd(2)) % 3; k < 2; k++) two[k ? b : a] = (trouble_t){ true, (uint8_t)(rnd(3) ? 0 : rnd(4)), (uint8_t)rnd(4), (uint8_t)rnd(4), 0 };
    const int steps = 30 + (int)rnd(60);
    for (step = 0; step < steps; step++) {
        cut = rnd(3) ? (long)rnd(60) : -1;
        if (kind == PAIR && step == from) memcpy(T, two, sizeof T);
        if (kind == PAIR && step == to) memset(T, 0, sizeof T);
        if (setjmp(off)) { cut = -1; torn = -1; no_other_way = by_owner = false; if (rnd(3) == 0) forget(); }
        else {
            if (seed / 4 % 3 == 1 && !rnd2(8)) trial();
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
    printf("%d pages, lives %s to %s of the model: the program does the same, %ld times compared, %ld starts with a place that does not work, or two, %ld trials; %ld times they part, as they should\n", PG, argv[1], argv[2], compared, with_trouble, trials, left);
    return 0;
}
