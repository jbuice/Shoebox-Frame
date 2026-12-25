// SPDX-License-Identifier: MIT
// The rules of the settings log (rules.h) on a flash memory that is only a drawing of one: a page is blank, or it has an entry, or it is damaged. So a life of a frame takes some microseconds, and millions of them can be tried.
// It finds mistakes in the rules. Mistakes in the program are found by the tests of the real one (test_settings.c, test_lives.c).
//   model lives FROM TO [show]        random lives: trouble that comes and goes at any access, in one place or in several, and power cuts at any step
//   model dead B D CUTS [STEP]        one place D stops working for good after B savings, in every way there is, and the power is cut at every step of the next two starts (CUTS = 2; else at chance ones), then never again
//   model older FROM TO [show]        the same as lives, but a place that is in trouble can also look as it did some time ago: its first pages read well, and the later ones look blank
//   model specks FROM TO [show]       the same as lives, but now and then a few cells of a blank page are not blank any more, in any place, whatever else is wrong
//   model soft ...                    any of these, but cells that a power cut or a fault has left between 0 and 1 stay like that whatever is written there, until the place has been erased: nobody has measured whether writing once more helps
//   model blind B                     after B savings each place in turn only reads badly for 40 starts, with savings in between: it is never erased, and takes part again as soon as it can be read
// Exit code: 0 = as docs/DESIGN.md promises, 1 = not.
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// PG: pages that hold entries. LOW: so few free ones or fewer, and the place is renewed; LOW_TWO: the same with only two places in order. KEEP: a saving leaves so many
#ifdef SHORT                         // half the size: renewals come far more often, so mistakes in them show sooner. How often something cannot be saved says nothing here
enum { PG = 8, LOW = 4, LOW_TWO = 3, KEEP = 1 };
#else
enum { PG = 15, LOW = 5, LOW_TWO = 4, KEEP = 3 };
#endif
enum { TRIES = 4, STARTS_BAD = 3 };
typedef struct { uint32_t gen, given[3]; uint16_t c; uint8_t sole, tries[3], pad[2]; } ent_t;       // c: the content. The rest: see the table in DESIGN.md
enum { BLANK, GOOD, BAD, WEAK, WEAK_BLANK, ZEROS, SPECK, WEAK_SPECK, WEAK_ZEROS };      // SPECK: it was blank, and a few of its cells are not any more. WEAK, WEAK_...: it reads one time like this, one time like that
enum { UNSEALED, SEALED, WEAK_SEAL };
typedef struct { uint8_t kind, seal; ent_t e; } page_t;
static page_t F[3][PG];
enum { WORKS, FAILS, LIES, NONSENSE, OLDER };              // reading: FAILS says so; LIES: it looks blank; OLDER: its last pages do. Writing, erasing: FAILS has no effect; LIES leaves something else behind
typedef struct { bool on; uint8_t rd, wr, er, from; } trouble_t;      // from: with OLDER the pages from here on look blank
static trouble_t T[3];
static jmp_buf off;
static long cut = -1, erases[3], in_row[3], most_in_row;   // cut: so many steps until the power goes, -1 = it does not
static long idle[3], most_idle; static uint32_t newest[3];  // erases of a place, in order or not, without anything new having been saved in between
static bool by_owner;                                      // ... of what the frame does by itself, not of what somebody has asked for
static int torn = -1;                                      // this place was being zeroed or erased when the power went
static bool show_it, soft;                                 // soft: writing once more does not make a cell firm that is between 0 and 1
static uint32_t specks;                                    // one access in so many costs a blank page a few of its cells, in any place, whatever else is wrong. 0 = none
static void (*tick)(void);                                 // before and after each access: here trouble comes and goes
static uint64_t rs = 1;
static uint32_t rnd(uint32_t n) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)((rs >> 11) % n); }
static void sow(uint64_t seed) { rs = seed * 0x9E3779B97F4A7C15ull | 1; for (int i = 0; i < 5; i++) rnd(2); }
static bool dying(void) { return cut == 0; }
static void power(void) { if (cut >= 0 && cut-- == 0) longjmp(off, 1); }

// ---- the flash memory ----
// free: the blank pages behind the last one that is not; next: the first of them. word: there is a good sealed entry, w is the last one. clean: nothing follows it. good: there is a good entry, sealed or not. lost: something sealed after the word cannot be read, or there is a gap. ends: the last thing here is a good entry, end.
// top: the highest generation; proof: the highest one that is sealed, also in a place that was about to be erased. first: the one of page 0. given: since when it has been begun anew, by its own words. since: what its good entries say about each place. later: good entries behind the word, never sealed
typedef struct { bool silent, word, good, clean, lost, spoilt, gap, ends; int free, next, bad, at, nlater; ent_t w, end, later[PG]; uint32_t top, proof, given, first, since[3]; } view_t;
static view_t look(int p)
{
    if (tick) tick();
    view_t v = { 0 };
    const int rd = T[p].on ? T[p].rd : WORKS;
    if (rd == FAILS) { v.silent = true; return v; }
    if (rd == LIES) { v.free = PG; return v; }
    v.next = PG;
    if (rd == NONSENSE) { v.bad = PG; v.lost = true; return v; }
    int end = 0, last = -1;
    bool firm = false, hole = false;
    for (int i = 0; i < PG; i++) {
        page_t g = F[p][i];
        if (rd == OLDER && i >= T[p].from) g.kind = BLANK;
        if (g.kind == WEAK) g.kind = rnd(2) ? GOOD : BAD;
        if (g.kind == WEAK_BLANK) { g.kind = rnd(4) ? BLANK : BAD; g.seal = UNSEALED; }
        if (g.kind == WEAK_SPECK) g.kind = rnd(2) ? SPECK : BLANK;
        if (g.kind == WEAK_ZEROS) { g.kind = rnd(2) ? ZEROS : BAD; g.seal = (uint8_t)rnd(3); }
        const bool full = g.seal == SEALED, sealed = full || (g.seal == WEAK_SEAL && rnd(2));
        if (g.kind == BLANK) { hole = true; if (!v.free++) v.next = i; continue; }
#ifndef WITHOUT_SPECKS
        if (g.kind == SPECK) continue;                 // too little to have been an entry: as good as blank, only nothing can be written there
#endif
        if (hole) v.gap = true;
        hole = false; v.free = 0; v.next = PG; end = i + 1; v.ends = g.kind == GOOD; v.at = i; v.end = g.e;
        if (g.kind == ZEROS) { v.spoilt = true; continue; }
        if (g.kind == BAD || g.kind == SPECK) { v.bad++; if (sealed) v.lost = true; continue; }
        v.good = true;
        if (!i) v.first = g.e.gen;
        if (g.e.gen > v.top) v.top = g.e.gen;
        // What an entry announces itself only counts if it is sealed; or, for this place, if it is the first one here: then it was written into the place that had just been erased
        if ((sealed || !i || g.e.given[p] != g.e.gen) && g.e.given[p] > v.given) v.given = g.e.given[p];
        for (int q = 0; q < 3; q++) if ((sealed || g.e.given[q] != g.e.gen) && g.e.given[q] > v.since[q]) v.since[q] = g.e.given[q];
        if (sealed && g.e.gen > v.proof) v.proof = g.e.gen;
        if (sealed) { last = i; v.w = g.e; firm = full; v.lost = false; v.word = true; v.nlater = 0; } else v.later[v.nlater++] = g.e;
    }
    if (v.spoilt) return (view_t){ .bad = PG, .lost = true, .spoilt = true, .next = PG, .top = v.top, .proof = v.proof };       // it was about to be erased: nothing in it counts
    if (v.gap) { v.lost = true; v.ends = false; }
    v.clean = !v.gap && last >= 0 && last == end - 1 && firm;
    return v;
}
static bool untouched(int p, int at) { return F[p][at].kind == BLANK; }
static bool reads(int p) { return !(T[p].on && (T[p].rd || T[p].wr)); }                // a random word in its last page comes back, in both ways of reading
static bool prepare(int p, int at, const ent_t *e)
{
    if (tick) tick();
    page_t *g = &F[p][at];
    // A page with only a few cells that is passed over gets something written into it, or it may look blank one day, and that would be a gap
    for (int i = at - 1; i >= 0 && (F[p][i].kind == SPECK || F[p][i].kind == WEAK_SPECK); i--) { power(); if (!(T[p].on && T[p].wr == FAILS)) F[p][i].kind = BAD; }
    if (dying() && (g->kind == BLANK || g->kind == WEAK_BLANK)) *g = (page_t){ (uint8_t[]){ BLANK, GOOD, BAD, WEAK }[rnd(4)], UNSEALED, *e };
    power();
    if (T[p].on && T[p].wr == FAILS) return false;
    if (T[p].on && T[p].wr == LIES) { *g = (page_t){ BAD, rnd(4) ? UNSEALED : WEAK_SEAL, *e }; return false; }
    if (g->kind != BLANK) { *g = (page_t){ BAD, UNSEALED, *e }; return false; }
    *g = (page_t){ GOOD, UNSEALED, *e };
    if (tick) tick();
    return !(T[p].on && T[p].rd);
}
static bool again(int p, int at, const ent_t *e)
{
    if (tick) tick();
    page_t *g = &F[p][at];
    power();
    if (T[p].on && T[p].wr == LIES) { g->kind = BAD; return false; }
    if (!(T[p].on && T[p].wr == FAILS) && g->kind == WEAK && !soft) g->kind = GOOD;
    if (tick) tick();
    return !(T[p].on && T[p].rd) && (g->kind == GOOD || (g->kind == WEAK && !rnd(4))) && !memcmp(&g->e, e, sizeof *e);
}
static bool seal(int p, int at)
{
    if (tick) tick();
    page_t *g = &F[p][at];
    if (dying() && g->seal != SEALED) g->seal = (uint8_t)(g->seal == WEAK_SEAL ? 1 + rnd(2) : rnd(3));       // bits only go from 1 to 0
    power();
    if (T[p].on && T[p].wr == FAILS) return false;
    if (T[p].on && T[p].wr == LIES) { g->seal = rnd(2) ? WEAK_SEAL : SEALED; if (rnd(2)) g->kind = BAD; return false; }
    if (g->seal != WEAK_SEAL || !soft) g->seal = SEALED;
    if (tick) tick();
    return !(T[p].on && T[p].rd) && (g->seal == SEALED || !rnd(4));
}
static bool zeros(int p)               // all pages that are not blank
{
    for (int i = 0; i < PG; i++) {
        page_t *g = &F[p][i];
        if (tick) tick();
        if (T[p].on && T[p].rd == FAILS) return false;
        if (g->kind == BLANK && !(T[p].on && T[p].rd)) continue;
        if (dying()) { torn = p; const uint32_t r = rnd(4); if (r == 1) *g = (page_t){ BAD, (uint8_t)rnd(3), g->e }; else if (r == 2) g->kind = ZEROS; else if (r == 3 && g->kind == GOOD) g->kind = WEAK; }
        power();
        if (T[p].on && T[p].wr == FAILS) return false;
        if (T[p].on && T[p].wr == LIES) { if (rnd(2)) *g = (page_t){ BAD, (uint8_t)rnd(3), g->e }; return false; }
        g->kind = soft && (g->kind == WEAK || g->kind == WEAK_BLANK || g->kind == WEAK_ZEROS) ? WEAK_ZEROS : ZEROS; g->seal = UNSEALED;
        if (T[p].on && T[p].rd) return false;
    }
    return true;
}
static void tear(int p)                // an erase that was cut off, or went wrong
{
    for (int i = 0; i < PG; i++) switch (rnd(5)) {
        case 1: F[p][i] = (page_t){ .kind = BLANK }; break;
        case 2: F[p][i].kind = BAD; F[p][i].seal = (uint8_t)rnd(3); break;
        case 3: F[p][i] = (page_t){ .kind = !specks || rnd(3) ? WEAK_BLANK : SPECK }; break;
        case 4: if (F[p][i].kind == GOOD) F[p][i].kind = WEAK; break;
        default: break;
    }
}
static bool erase(int p)
{
    uint32_t top = 0;
    for (int q = 0; q < 3; q++) for (int i = 0; i < PG; i++) if (F[q][i].kind == GOOD && F[q][i].seal == SEALED && F[q][i].e.gen > top) top = F[q][i].e.gen;
#ifndef WITHOUT_ZEROS
    if (!zeros(p)) return false;
#endif
    if (tick) tick();
    if (show_it) printf("   erase %d\n", p);
    erases[p]++;
    if (!by_owner && ++in_row[p] > most_in_row) most_in_row = in_row[p];
    if (top != newest[p]) idle[p] = 0;
    newest[p] = top;
    if (!by_owner && ++idle[p] > most_idle) most_idle = idle[p];
    if (dying()) { tear(p); torn = p; }
    power();
    if (T[p].on && T[p].er == FAILS) return false;
    if (T[p].on && T[p].er == LIES) { tear(p); return false; }
    memset(F[p], 0, sizeof F[p]);
    if (!(T[p].on && (T[p].rd || T[p].wr))) in_row[p] = 0;
    if (tick) tick();
    return !(T[p].on && T[p].rd);
}

#include "rules.h"

// What a person does who changes a setting: Save, and if that did not work once more
static judge_t ask(uint16_t c)
{
    judge_t j = save(c, false);
    if (j.known != 2 || j.w.c == c) return j;
    by_owner = true;
    j = save(c, true);
    by_owner = false;
    return j;
}
static bool powerless;                  // the supply has failed, and since then nobody has known the settings
static void begin(void)
{
    const ent_t e = { .gen = 1, .c = 1 };
    memset(F, 0, sizeof F); memset(T, 0, sizeof T); memset(erases, 0, sizeof erases); memset(in_row, 0, sizeof in_row); memset(idle, 0, sizeof idle); memset(newest, 0, sizeof newest); memset(seen_bad, 0, sizeof seen_bad); memset(tired, 0, sizeof tired); memset(rest, 0, sizeof rest); memset(pause_, 0, sizeof pause_);
    for (int p = 0; p < 3; p++) F[p][0] = (page_t){ GOOD, SEALED, e };
    cut = -1; torn = -1; tried = least = 0; powerless = false;
}
// The supply has failed: the memory that outlives sleep and crashes is gone as well. So what is promised of the erases holds from one power-on to the next
static void forget(void) { powerless = true; memset(in_row, 0, sizeof in_row); memset(idle, 0, sizeof idle); memset(seen_bad, 0, sizeof seen_bad); memset(tired, 0, sizeof tired); memset(rest, 0, sizeof rest); memset(pause_, 0, sizeof pause_); least = 0; }
static void show(const char *what)
{
    if (!show_it) return;
    printf("%s\n", what);
    for (int p = 0; p < 3; p++) {
        printf("   %d:", p);
        for (int i = 0; i < PG; i++) {
            const page_t g = F[p][i];
            if (g.kind == BLANK) { printf(" ."); continue; }
            printf(" %s%u%s=%u", (const char *[]){ "", "", "BAD", "weak", "weak-blank", "ZERO", "speck", "weak-speck", "weak-zero" }[g.kind], g.e.gen, (const char *[]){ "?", "", "~" }[g.seal], g.e.c);
            if (g.e.sole) printf("s%d", g.e.sole - 1);
            if (g.e.tries[0] || g.e.tries[1] || g.e.tries[2]) printf("t%d%d%d", g.e.tries[0], g.e.tries[1], g.e.tries[2]);
        }
        if (T[p].on) printf("  (reading %d, writing %d, erasing %d)", T[p].rd, T[p].wr, T[p].er);
        printf("\n");
    }
}

// ---- random lives ----
static int trouble_at, suspect;        // where the trouble is; where it is or was, and not everything has been put right since
static bool several, for_good, excused, speckled;
static uint32_t rare, lasting;         // one access in so many brings trouble, ends it
static bool nothing_left(int p)        // seen from outside: it was being renewed, and has nothing that counts
{
    bool any = false;
    for (int i = 0; i < PG; i++) { if (F[p][i].kind == WEAK_BLANK || F[p][i].kind == WEAK) return true; any |= F[p][i].kind == GOOD && F[p][i].seal == SEALED; }
    return !any;
}
static bool older;                     // reading can also show an older state of a place
static void new_trouble(int p) { T[p] = (trouble_t){ true, (uint8_t)(rnd(2) ? 0 : 1 + rnd(older ? 4 : 3)), (uint8_t)rnd(3), (uint8_t)rnd(3), (uint8_t)(older ? rnd(PG) : 0) }; }
static void trouble(void)
{
    if (specks && !rnd(specks)) { page_t *g = &F[rnd(3)][rnd(PG)]; if (g->kind == BLANK) g->kind = rnd(2) ? SPECK : WEAK_SPECK; }
    if (trouble_at < 0) {
        if (rnd(rare)) return;
        trouble_at = suspect = suspect >= 0 && !several ? suspect : (int)rnd(3);
        new_trouble(trouble_at);
        for (int p = 0; p < 3; p++) if (p != trouble_at && nothing_left(p)) excused = true;          // then it is two places after all
        return;
    }
    for (int p = 0; p < 3; p++) if (p != trouble_at && nothing_left(p)) excused = true;
    if (!for_good && !rnd(lasting)) { T[trouble_at].on = false; trouble_at = -1; } else if (!rnd(for_good ? 200 : 10)) new_trouble(trouble_at);
}
static long wrong, unknown, refused, saved, lives, stuck, lost;
static bool allowed[16384];             // what the frame may answer: what was told last, and what has been tried since
static void only(uint16_t c) { memset(allowed, 0, sizeof allowed); allowed[c] = true; }
static bool as_allowed(const judge_t *j, uint64_t seed)
{
    if (allowed[j->w.c]) return true;
    if (wrong++ < 5) printf("WRONG: seed %llu told %u%s\n", (unsigned long long)seed, j->w.c, powerless ? ", after a failure of the supply (docs/DESIGN.md, section 10)" : "");
    return false;
}
// false: this life is over
static bool live(uint64_t seed, int step, uint16_t *next, volatile uint16_t *trying)
{
    tried = 0; by_owner = false;
    show("a start");
    judge_t j = put_right(true);
    for (int k = 0; ; k++) {
        if (j.known == 2) { if (!as_allowed(&j, seed)) return false; only(j.w.c); powerless = false; }
        else if (excused || several) { if (excused) return false; }
        else { if (unknown++ < 5) printf("nobody knows: seed %llu, start %d\n", (unsigned long long)seed, step); return false; }
        if (j.known == 2 && !j.w.sole && trouble_at < 0 && is_clean(&j, 0) && is_clean(&j, 1) && is_clean(&j, 2)) { suspect = -1; excused = false; }
        if (k == 6 || !rnd(5)) return true;
        if (j.known == 2 && rnd(3)) {
            const bool calm = suspect < 0;
            const uint16_t c = (*next)++;
            *trying = c; allowed[c] = true;
            j = ask(c);
            show("a saving");
            if (j.known == 1) j = put_right(false);
            if (j.known == 2) {
                if (!as_allowed(&j, seed)) return false;
                if (j.w.c == c) saved++; else if (calm && suspect < 0) { if (refused++ < 5) printf("refused without any trouble: seed %llu, start %d\n", (unsigned long long)seed, step); }
                only(j.w.c);
            }
            *trying = 0;
        }
        j = put_right(false);
    }
}
static void life(uint64_t seed)
{
    static uint16_t next; static volatile uint16_t trying; static volatile int step; static int steps;
    begin(); sow(seed);
    trouble_at = suspect = -1; excused = false; several = seed % 4 == 3; for_good = seed % 4 == 2;
    rare = (uint32_t[]){ 15, 60, 200, 1000 }[rnd(4)]; lasting = (uint32_t[]){ 10, 40, 200, 2000 }[rnd(4)]; specks = speckled ? (uint32_t[]){ 100, 400, 2000 }[seed / 4 % 3] : 0;
    only(1); next = 2; tick = trouble; steps = 30 + (int)rnd(60);
    for (step = 0; step < steps; step++) {
        cut = rnd(3) ? (long)rnd(60) : -1;
        trying = 0;
        if (setjmp(off)) {
            cut = -1;
            if ((seed ^ (uint64_t)step) % 3 == 0) forget();           // (the others were crashes)
            if (trying) allowed[trying] = true;
            if (torn >= 0) { if (suspect >= 0 && suspect != torn && !several) break; suspect = torn; torn = -1; }        // a place that was torn is the one in trouble until it is right again
            show("the power is gone");
            continue;
        }
        if (!live(seed, step, &next, &trying)) break;
    }
    // All is well again: now everything has to work, unless nobody can know the settings any more, because too much was damaged at the same time
    memset(T, 0, sizeof T); cut = -1; tick = NULL; specks = 0;
    judge_t j = { 0 };
    for (int k = 0; k < 24; k++) {
        tried = 0;
        j = put_right(true);
        if (j.known != 2) continue;
        if (!as_allowed(&j, seed)) return;
        if ((j = ask(16000)).known == 2 && j.w.c == 16000) return;
        allowed[16000] = true;
    }
    if (!j.known) { lost++; return; }
    if (stuck++ < 5) printf("known, but nothing can be saved: seed %llu\n", (unsigned long long)seed);
    show("in the end");
}

// ---- one place dead for good ----
typedef struct { page_t F[3][PG]; int seen[3], tired[3], rest[3], pause_[3]; uint32_t least; } kept_t;
static uint16_t said, trying_now;
static bool told_right(const judge_t *j) { if (j->known != 2) return true; if (j->w.c != said && j->w.c != trying_now) return false; said = j->w.c; trying_now = 0; return true; }
static bool two_savings(int n)         // a start and n savings. false: cut off
{
    static volatile int k;
    if (setjmp(off)) { cut = -1; return false; }
    tried = 0;
    judge_t j = put_right(true);
    if (!told_right(&j)) wrong++;
    for (k = 0; k < n; k++) {
        trying_now = (uint16_t)(said + 1);
        j = ask(trying_now);
        if (j.known == 1) j = put_right(false);
        if (!told_right(&j)) wrong++;
        j = put_right(false);
        if (!told_right(&j)) wrong++;
    }
    return true;
}
static int dead(int B, int D, int cuts, int step)
{
    static kept_t k0; static uint16_t said0;
    static long cases, refuses, nobody, for_ever, most, healthy; static volatile long a, b; static volatile bool over;
    begin(); sow(1); said = 1; trying_now = 0; tick = NULL;
    two_savings(B);
    memcpy(k0.F, F, sizeof F); memcpy(k0.seen, seen_bad, sizeof seen_bad); memcpy(k0.tired, tired, sizeof tired); memcpy(k0.rest, rest, sizeof rest); memcpy(k0.pause_, pause_, sizeof pause_); k0.least = least; said0 = said;
    for (int t = 1; t < 36; t++) for (over = false, a = 0; !over; a += step) for (b = 0; ; b += step) {
        memcpy(F, k0.F, sizeof F); memcpy(seen_bad, k0.seen, sizeof seen_bad); memcpy(tired, k0.tired, sizeof tired); memcpy(rest, k0.rest, sizeof rest); memcpy(pause_, k0.pause_, sizeof pause_); least = k0.least; memset(erases, 0, sizeof erases); memset(T, 0, sizeof T);
        said = said0; trying_now = 0; torn = -1;
        T[D] = (trouble_t){ true, (uint8_t)(t / 9), (uint8_t)(t / 3 % 3), (uint8_t)(t % 3), 0 };
        sow((uint64_t)a * 1000003 + (uint64_t)b * 7919 + (uint64_t)t * 104729 + (uint64_t)(D * 31 + B));
        const uint32_t more = rnd(1u << 30);
        cut = a;
        if (two_savings(2)) { over = true; break; }              // there are not so many steps
        if (more >> 28 & 1) forget();
        cut = b;
        const bool all = two_savings(2);
        if (more >> 29 & 1) forget();
        for (int c = 2; c < cuts; c++) { cut = (long)((more >> c) % 41); two_savings(2); }
        cut = -1; cases++;
        int good = 0; long before = 0;                           // from now on this place is dead, and nothing else happens
        const long then[3] = { erases[0], erases[1], erases[2] };
        for (int k = 0; k < 40; k++) {
            if (k == 30) before = erases[D];
            tried = 0;
            judge_t j = put_right(true);
            if (!told_right(&j)) wrong++;
            if (j.known != 2) { good = 0; continue; }
            trying_now = (uint16_t)(said + 1);
            const uint16_t want = trying_now;
            j = ask(want);
            if (j.known == 1) j = put_right(false);
            if (!told_right(&j)) wrong++;
            good = j.known == 2 && said == want ? good + 1 : 0;
            j = put_right(false);
            if (!told_right(&j)) wrong++;
            if (k == 39 && good < 10) { if (j.known == 2) refuses++; else nobody++; }
        }
        if (erases[D] > most) most = erases[D];
        for (int p = 0; p < 3; p++) if (p != D && erases[p] - then[p] > healthy) healthy = erases[p] - then[p];
        for_ever += erases[D] > before + 1;
        if (all) break;
    }
    printf("place %d dead after %d savings, %d cuts: %ld cases, wrong %ld, cannot save any more %ld, nobody knows any more %ld, still erases it after 30 starts %ld, and a healthy one %ld times, erases of it at most %ld\n", D, B, cuts, cases, wrong, refuses, nobody, for_ever, healthy, most);
    return cases < 100 || wrong || for_ever || healthy > 20 || most > 2 * TRIES || (cuts == 2 && (refuses || nobody));
}
// ---- one place that only reads badly ----
static int blind(int B)
{
    long bad = 0;
    for (int D = 0; D < 3; D++) for (int rd = FAILS; rd <= NONSENSE; rd++) {
        begin(); sow((uint64_t)(B * 9 + D * 3 + rd)); said = 1; trying_now = 0; tick = NULL;
        two_savings(B);
        const long before = erases[D];
        T[D] = (trouble_t){ true, (uint8_t)rd, WORKS, WORKS, 0 };
        for (int k = 0; k < 40; k++) two_savings(k % 3 == 0);
        const long touched = erases[D] - before;
        T[D].on = false;
        two_savings(0);
        const judge_t j = put_right(false);
        if (!touched && j.known == 2 && j.w.c == said && said == B + 1 + 14 && is_clean(&j, 0) && is_clean(&j, 1) && is_clean(&j, 2)) continue;
        printf("place %d reads badly (%d) after %d savings: erased %ld times, %d savings of 14, in order afterwards: %s\n", D, rd, B, touched, said - B - 1, is_clean(&j, D) ? "yes" : "no");
        bad++;
    }
    printf("blind after %d savings: %ld of 9 not as promised, wrong %ld\n", B, bad, wrong);
    return bad || wrong;
}
int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "soft")) { soft = true; argv++; argc--; }
    if (argc == 3 && !strcmp(argv[1], "blind")) return blind(atoi(argv[2]));
    if (argc >= 5 && !strcmp(argv[1], "dead")) return dead(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), argc > 5 ? atoi(argv[5]) : 1);
    older = argc >= 4 && !strcmp(argv[1], "older"); speckled = argc >= 4 && !strcmp(argv[1], "specks");
    if (argc < 4 || (!older && !speckled && strcmp(argv[1], "lives"))) return 2;
    show_it = argc > 4;
    for (uint64_t s = strtoull(argv[2], NULL, 0); s < strtoull(argv[3], NULL, 0); s++, lives++) life(s);
    printf("%ld lives, %ld savings: wrong %ld; refused without any trouble %ld; nobody knows though only one place was in trouble %ld; in the end, with all well again: nobody knows %ld, known but nothing can be saved %ld; failed erases in a row at most %ld, for nothing %ld\n",
           lives, saved, wrong, refused, unknown, lost, stuck, most_in_row, most_idle);
    return wrong || (speckled && lost > lives / (PG == 15 ? 100 : 50)) || stuck > lives / 5000 || most_in_row > 2 * TRIES + 1 || most_idle > 2 * TRIES + 1 || refused > (PG == 15 ? 0 : lives / 2000);       // (with places so small the tries can be used up by erasing alone, but hardly ever)
}
