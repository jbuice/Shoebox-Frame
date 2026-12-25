// SPDX-License-Identifier: MIT
// The rules of the settings log (rules.h) on a flash memory that is only a drawing of one: a page is blank, or it has an entry, or it is damaged. So a life of a frame takes some microseconds, and millions of them can be tried.
// It finds mistakes in the rules. Mistakes in the program are found by the tests of the real one (test_settings.c, test_lives.c).
//   model lives FROM TO [show]        random lives: trouble that comes and goes at any access, in one place or in several, and power cuts at any step
//   model dead B D CUTS [STEP]        one place D stops working for good after B savings, in every way there is, and the power is cut at every step of the next two starts (CUTS = 2; else at chance ones), then never again
//   model older FROM TO [show]        the same as lives, but a place that is in trouble can also look as it did some time ago: its first pages read well, and the later ones look blank
//   model specks FROM TO [show]       the same as lives, but now and then a few cells of a blank page are not blank any more, in any place, whatever else is wrong
//   model dips FROM TO [show]         the same as lives, but now and then nothing can be read in any place for a short moment, or all of it is nonsense, whatever else is wrong: the supply of the flash has given way
//   model long dips FROM TO [show]    ... some of these moments are long, and go on over a restart. Several of them one after the other can bring back an older setting, though everything is healthy: about 1 life in 30,000. (Life 16201: a
//                                     place is given the only say in one moment, a new setting goes to the two others in the next one, and in a third one only the first place can be read)
//   model odd FROM TO [show]          the same as lives, but often only one page of a place reads wrongly, once or for a while; and half of the lives begin right after an update from 1.2 or 1.3, when only one place has the settings
//   model twin FROM TO [show]         two places are in trouble at the same time, each in its own way; and a page or an erase can be reported as failed though it has worked. Then nobody may know the settings any more, but nothing wrong is told
//   model pair FROM TO [show]         the same once: a healthy frame, two places in trouble for some starts, then all is well again
//   model soft ...                    any of these, but cells that a power cut or a fault has left between 0 and 1 stay like that whatever is written there, until the place has been erased: nobody has measured whether writing once more helps
//   model blind B                     after B savings each place in turn only reads badly for 100 starts, with savings in between: it is never erased, and takes part again as soon as it can be read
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
enum { TRIES = 4, STARTS_BAD = 3, STARTS_SOME = 8, STARTS_LONG = 64 };
typedef struct { uint32_t gen, given[3]; uint16_t c; uint8_t sole, tries[3], pad[2]; } ent_t;       // c: the content. The rest: see the table in DESIGN.md
enum { BLANK, GOOD, BAD, WEAK, WEAK_BLANK, ZEROS, SPECK, WEAK_SPECK, WEAK_ZEROS };      // SPECK: it was blank, and a few of its cells are not any more. WEAK, WEAK_...: it reads one time like this, one time like that
enum { UNSEALED, SEALED, WEAK_SEAL };
typedef struct { uint8_t kind, seal; ent_t e; } page_t;
static page_t F[3][PG];
static bool passed[3][PG + 1];                             // this page has shown nothing good when the place was looked at last; [PG]: but some page has
static enum { CLEAR, FOGGY, NOTHING_BUT_ZEROS } last[3];   // its last page, which is only for tests, after an erase that was cut off: cells that read differently each time, or none that is not zero
enum { WORKS, FAILS, LIES, NONSENSE, OLDER, ODD };         // reading: FAILS says so; LIES: it looks blank; OLDER: its last pages do; ODD: one page reads wrongly. Writing, erasing: FAILS has no effect; LIES leaves something else behind
enum { QUIET = NONSENSE };                                 // writing, erasing: it has worked, and is reported as failed
typedef struct { bool on; uint8_t rd, wr, er, from; } trouble_t;      // from: with OLDER the pages from here on look blank, with ODD it is this one
static trouble_t T[3];
static jmp_buf off;
static long cut = -1, erases[3], in_row[3], most_in_row;   // cut: so many steps until the power goes, -1 = it does not
static long idle[3], most_idle; static uint32_t newest[3];  // erases of a place, in order or not, without anything new having been saved in between
static bool by_owner;                                      // ... of what the frame does by itself, not of what somebody has asked for
static int torn = -1;                                      // this place was being zeroed or erased when the power went
static bool show_it, soft;                                 // soft: writing once more does not make a cell firm that is between 0 and 1
static uint32_t specks;                                    // one access in so many costs a blank page a few of its cells, in any place, whatever else is wrong. 0 = none
static uint32_t dips;                                      // one access in so many begins a moment in which nothing can be read in any place, or all of it is nonsense, whatever else is wrong. 0 = none
static int dip, dip_as; static bool dipped, long_ones;                // it lasts for so many accesses more; what it looks like; there has been one
static void (*tick)(void);                                 // before and after each access: here trouble comes and goes
static uint64_t rs = 1;
static uint32_t rnd(uint32_t n) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)((rs >> 11) % n); }
static uint64_t rs2 = 1;                                   // for what came later, so that the lives named in run.sh stay as they are
static uint32_t rnd2(uint32_t n) { rs2 ^= rs2 << 13; rs2 ^= rs2 >> 7; rs2 ^= rs2 << 17; return (uint32_t)((rs2 >> 11) % n); }
static void sow(uint64_t seed) { rs = seed * 0x9E3779B97F4A7C15ull | 1; rs2 = (seed + 12345) * 0xD1342543DE82EF95ull | 1; for (int i = 0; i < 5; i++) { rnd(2); rnd2(2); } }
static int reading(int p) { return dip ? dip_as : T[p].on ? T[p].rd : WORKS; }
static bool dying(void) { return cut == 0; }
static void power(void) { if (cut >= 0 && cut-- == 0) longjmp(off, 1); }

// ---- the flash memory ----
// text: the text in its last page has come back at the same time. free: the blank pages behind the last one that is not; next: the first of them. word: there is a good sealed entry, w is the last one. clean: nothing follows it. good: there is a good entry, sealed or not. lost: something sealed after the word cannot be read, or there is a gap behind it. gap: there is one anywhere. ends: the last thing here is a good entry, end.
// top: the highest generation; proof: the highest one that is sealed, also in a place that was about to be erased. first: the one of page 0. given: since when it has been begun anew, by its own words. since: what its good entries say about each place. later: good entries behind the word, never sealed
typedef struct { bool silent, word, good, clean, lost, spoilt, gap, ends, text; int free, next, bad, at, nlater; ent_t w, end, later[PG]; uint32_t top, proof, given, first, since[3]; } view_t;
static int lucky;                                          // cells between 0 and 1: 0 by chance, 1 and 2 as good as they can be, with each half of a seal taken for a whole one, or for none
static bool text(int p) { return !reading(p) && !(T[p].on && T[p].wr) && last[p] == CLEAR; }       // in both ways of reading
static view_t look(int p)
{
    if (tick) tick();
    view_t v = { 0 };
    memset(passed[p], 0, sizeof passed[p]);
    const int rd = reading(p);
    if (rd == FAILS) { v.silent = true; return v; }
    if (rd == LIES) { v.free = PG; return v; }
    v.next = PG;
    if (rd == NONSENSE) { v.bad = PG; v.lost = true; return v; }
    int end = 0, last = -1;
    bool firm = false, hole = false, open = false;           // open: a gap, and nothing sealed behind it
    for (int i = 0; i < PG; i++) {
        page_t g = F[p][i];
        if (rd == OLDER && i >= T[p].from) g.kind = BLANK;
        if (rd == ODD && i == T[p].from) {                 // wrong only once: it is read again, and that costs nothing, unless it is blank. Or wrong as long as this look takes
            const uint32_t r = rnd(4);
            if (r < 2 && g.kind == BLANK) g.kind = SPECK;
            if (r == 2) { g.kind = BAD; g.seal = (uint8_t)rnd(3); }
            if (r == 3) g.kind = BLANK;
        }
        if (lucky) {                                       // see pages_alone
            if (g.seal == WEAK_SEAL) g.seal = lucky == 1 ? SEALED : UNSEALED;
            if (g.kind >= WEAK) g.kind = (uint8_t[]){ [WEAK] = GOOD, [WEAK_BLANK] = BLANK, [ZEROS] = ZEROS, [SPECK] = SPECK, [WEAK_SPECK] = SPECK, [WEAK_ZEROS] = ZEROS }[g.kind];
        }
        if (g.kind == WEAK) g.kind = rnd(2) ? GOOD : BAD;
        if (g.kind == WEAK_BLANK) { g.kind = rnd(4) ? BLANK : BAD; g.seal = UNSEALED; }
        if (g.kind == WEAK_SPECK) g.kind = rnd(2) ? SPECK : BLANK;
        if (g.kind == WEAK_ZEROS) { g.kind = rnd(2) ? ZEROS : BAD; g.seal = (uint8_t)rnd(3); }
#ifndef WITHOUT_PASSED
        passed[p][i] = g.kind != GOOD;
#endif
        const bool full = g.seal == SEALED, sealed = full || (g.seal == WEAK_SEAL && rnd(2));
        if (g.kind == BLANK) { hole = true; if (!v.free++) v.next = i; continue; }
#ifndef WITHOUT_SPECKS
        if (g.kind == SPECK) continue;                 // too little to have been an entry: as good as blank, only nothing can be written there
#endif
        if (hole) v.gap = open = true;
        hole = false; v.free = 0; v.next = PG; end = i + 1; v.ends = g.kind == GOOD; v.at = i; v.end = g.e;
        if (g.kind == ZEROS) { v.spoilt = true; continue; }
        if (g.kind == BAD || g.kind == SPECK) { v.bad++; if (sealed) v.lost = true; continue; }
        passed[p][PG] = v.good = true;
        if (!i) v.first = g.e.gen;
        if (g.e.gen > v.top) v.top = g.e.gen;
        // What an entry announces itself only counts if it is sealed; or, for this place, if it is the first one here: then it was written into the place that had just been erased
        if ((sealed || !i || g.e.given[p] != g.e.gen) && g.e.given[p] > v.given) v.given = g.e.given[p];
        for (int q = 0; q < 3; q++) if ((sealed || g.e.given[q] != g.e.gen) && g.e.given[q] > v.since[q]) v.since[q] = g.e.given[q];
        if (sealed && g.e.gen > v.proof) v.proof = g.e.gen;
#ifndef WITHOUT_GAP
        if (sealed) open = false;                          // whatever was in the gap, it was older than this one
#endif
        if (sealed) { last = i; v.w = g.e; firm = full; v.lost = false; v.word = true; v.nlater = 0; } else v.later[v.nlater++] = g.e;
    }
    if (v.spoilt) return (view_t){ .bad = PG, .lost = true, .spoilt = true, .next = PG, .top = v.top, .proof = v.proof, .text = text(p) };       // it was about to be erased: nothing in it counts
    if (open) { v.lost = true; v.ends = false; }
    v.clean = !open && last >= 0 && last == end - 1 && firm;
    v.text = text(p);
    return v;
}
static bool untouched(int p, int at) { return F[p][at].kind == BLANK; }
static bool reads(int p) { if (dips && tick) tick(); return text(p); }             // the text in its last page comes back now
static inline bool gives_way(int p) { if (dips && tick) tick(); return !reading(p) && !(T[p].on && (T[p].wr == FAILS || T[p].wr == LIES)) && last[p] != NOTHING_BUT_ZEROS; }      // the first half of its last page is written over with zeros; then that half reads as zeros, and the other one does not
// Right before something is written there: what looked blank a moment ago may have been a fault of reading, and there may be an entry
static bool looks_blank(int p, int at)
{
    const page_t *g = &F[p][at];
    const int rd = reading(p);
    if (rd == FAILS || rd == NONSENSE) return false;
    if (rd == LIES || (rd == OLDER && at >= T[p].from)) return true;
    if (rd == ODD && at == T[p].from) { const uint32_t r = rnd2(4); if (r > 1) return r == 2; }
    return g->kind == BLANK || (g->kind == WEAK_BLANK && rnd2(4)) || (g->kind == WEAK_SPECK && rnd2(2));
}
static bool write_entry(int p, int at, const ent_t *e)
{
    if (tick) tick();
    page_t *g = &F[p][at];
    if (!looks_blank(p, at)) return false;
    // Pages before it that have shown nothing good and look blank now, or as good as that, get some zeros. Or they would be a gap one day
    for (int i = at - 1; i >= 0 && (passed[p][i] || F[p][i].kind == SPECK || F[p][i].kind == WEAK_SPECK); i--) if (looks_blank(p, i) || F[p][i].kind == SPECK || F[p][i].kind == WEAK_SPECK) { power(); if (!(T[p].on && T[p].wr == FAILS)) F[p][i].kind = BAD; }
    if (dying() && (g->kind == BLANK || g->kind == WEAK_BLANK)) *g = (page_t){ (uint8_t[]){ BLANK, GOOD, BAD, WEAK }[rnd(4)], UNSEALED, *e };
    power();
    if (T[p].on && T[p].wr == FAILS) return false;
    if (T[p].on && T[p].wr == LIES) { *g = (page_t){ BAD, rnd(4) ? UNSEALED : WEAK_SEAL, *e }; return false; }
    if (g->kind != BLANK) { *g = (page_t){ BAD, g->kind == GOOD || g->kind == BAD || g->kind == WEAK ? g->seal : UNSEALED, *e }; return false; }      // a seal that is there stays there
    *g = (page_t){ GOOD, UNSEALED, *e };
    if (T[p].on && T[p].wr == QUIET) return false;
    if (tick) tick();
    return !reading(p);
}
static bool pages_alone(int luck); static void written_over(int p);
static bool prepare(int p, int at, const ent_t *e)         // ... and is something lost if the page only looks blank?
{
    const bool blank = F[p][at].kind == BLANK || F[p][at].kind == WEAK_BLANK || F[p][at].kind == SPECK || F[p][at].kind == WEAK_SPECK, knew = !blank && pages_alone(0);
    const bool ok = write_entry(p, at, e);
    if (knew && !pages_alone(0)) written_over(p);
    return ok;
}
static bool again(int p, int at, const ent_t *e)
{
    if (tick) tick();
    page_t *g = &F[p][at];
    power();
    if (T[p].on && T[p].wr == LIES) { g->kind = BAD; return false; }
    if (!(T[p].on && T[p].wr == FAILS) && g->kind == WEAK && !soft) g->kind = GOOD;
    if (T[p].on && T[p].wr == QUIET) return false;
    if (tick) tick();
    return !reading(p) && (g->kind == GOOD || (g->kind == WEAK && !rnd(4))) && !memcmp(&g->e, e, sizeof *e);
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
    if (T[p].on && T[p].wr == QUIET) return false;
    if (tick) tick();
    return !reading(p) && (g->seal == SEALED || !rnd(4));
}
static void hands_off(int p);
static bool zeros(int p)               // all pages that are not blank
{
    hands_off(p);
    for (int i = 0; i < PG; i++) {
        page_t *g = &F[p][i];
        if (tick) tick();
        if (reading(p) == FAILS) return false;
        if (g->kind == BLANK && !reading(p)) continue;
        if (dying()) { torn = p; const uint32_t r = rnd(4); if (r == 1) *g = (page_t){ BAD, (uint8_t)rnd(3), g->e }; else if (r == 2) g->kind = ZEROS; else if (r == 3 && g->kind == GOOD) g->kind = WEAK; }
        power();
        if (T[p].on && T[p].wr == FAILS) return false;
        if (T[p].on && T[p].wr == LIES) { if (rnd(2)) *g = (page_t){ BAD, (uint8_t)rnd(3), g->e }; return false; }
        g->kind = soft && (g->kind == WEAK || g->kind == WEAK_BLANK || g->kind == WEAK_ZEROS) ? WEAK_ZEROS : ZEROS; g->seal = UNSEALED;
        if (reading(p) || (T[p].on && T[p].wr == QUIET)) return false;
    }
    return true;
}
static void tear(int p)                // an erase that was cut off, or went wrong
{
    last[p] = rnd2(4) ? CLEAR : rnd2(8) ? FOGGY : NOTHING_BUT_ZEROS;
    for (int i = 0; i < PG; i++) switch (rnd(5)) {
        case 1: F[p][i] = (page_t){ .kind = BLANK }; break;
        case 2: F[p][i].kind = BAD; F[p][i].seal = (uint8_t)rnd(3); break;
        case 3: F[p][i] = (page_t){ .kind = !specks || rnd(3) ? WEAK_BLANK : SPECK }; break;
        case 4: if (F[p][i].kind == GOOD) F[p][i].kind = WEAK; break;
        default: break;
    }
}
static void in_the_middle(int p);
static bool erase(int p)
{
    uint32_t top = 0;
    in_the_middle(p);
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
    memset(F[p], 0, sizeof F[p]); last[p] = CLEAR;
    if (!reading(p) && !(T[p].on && T[p].wr)) in_row[p] = 0;
    if (T[p].on && T[p].er == QUIET) return false;
    if (tick) tick();
    return !reading(p);
}

#include "rules.h"

// ---- if the supply fails in the middle of an erase, or after an entry has gone over something ----
// Then the frame remembers nothing, and all trouble may end just then. If the pages alone knew the settings before that, they have to know them then as well: what was told last, or something that was asked for later. With two places
// in trouble that cannot always be so (a page that is read well this time, and not the next time), but nearly
static bool allowed[16384];             // what the frame may answer: what was told last, and what has been tried since
static uint16_t said, trying_now; static bool by_said;     // the same for the cases with one dead place, which count in another way
static long erased, risky, risky_one, roomy, spoilt, by_chance;       // erases; those in which that is not so; those of them with only one place in trouble; those that make room (see rules.h, `settle`) are counted apart. spoilt: entries that went over something. by_chance: only because cells between 0 and 1 read one
// way before it and another way after it: that is one more trouble
static bool one_in_trouble(void); static void show(const char *what);
static uint64_t at_seed; static bool say_lost;             // SAY_LOST=1: every life that ends without settings is named, and every erase like that
static bool pages_alone(int luck)                          // do they know the settings?
{
    trouble_t t[3]; bool ps[3][PG + 1];
    const uint64_t r1 = rs, r2 = rs2; const uint32_t l = least, tr = tried; void (*const tk)(void) = tick; const int d = dip;
    memcpy(t, T, sizeof t); memcpy(ps, passed, sizeof ps); memset(T, 0, sizeof T); least = tried = 0; tick = NULL; lucky = luck; dip = 0;
    judge_t j = { 0 };
    for (int p = 0; p < 3; p++) j.v[p] = look(p);
    weigh(&j);
    memcpy(T, t, sizeof T); memcpy(passed, ps, sizeof ps); least = l; tried = tr; tick = tk; rs = r1; rs2 = r2; lucky = 0; dip = d;
    return j.known && (by_said ? j.w.c == said || j.w.c == trying_now : j.w.c >= sizeof allowed || allowed[j.w.c]);          // (test_model.c has contents of its own, above these)
}
static void could_lose(const char *what, int p, bool chance)
{
    const bool one = one_in_trouble() && !chance;
    by_chance += chance;
    risky_one += one;
    if (one || say_lost) printf("%s that could lose the settings%s: %llu, place %d\n", what, one ? ", with one place in trouble" : "", (unsigned long long)at_seed, p);
}
// The place has shown nothing good when the rules looked at it last, only because it could not be read, and nobody has given it up: neither the entry in force as the rules see it, nor the one that is really there. Hands off then,
// unless it has been like that for many starts
static long healthy_gone;
static void hands_off(int p)
{
    if (passed[p][PG] || (any_in_force && in_force.tries[p]) || seen_bad[p] >= (any_in_force && in_force.sole ? STARTS_BAD : STARTS_SOME)) return;       // (nothing else can be saved as long as only one counts)
    trouble_t t[3]; bool ps[3][PG + 1], healthy = false;
    const uint64_t r1 = rs, r2 = rs2; void (*const tk)(void) = tick; const int d = dip; const bool still = reading(p);
    judge_t j = { 0 };
    memcpy(t, T, sizeof t); memcpy(ps, passed, sizeof ps); memset(T, 0, sizeof T); tick = NULL; dip = 0;
    for (int q = 0; q < 3; q++) j.v[q] = q == p ? (view_t){ .bad = 1, .lost = true, .next = PG } : look(q);
    weigh(&j);
    for (int i = 0; i < PG; i++) healthy |= F[p][i].kind == GOOD && F[p][i].seal == SEALED;
    healthy &= look(p).good;                               // (not if an erase of it has begun)
    memcpy(T, t, sizeof T); memcpy(passed, ps, sizeof ps); tick = tk; rs = r1; rs2 = r2; dip = d;
    if (!healthy || (j.known && open_(&j, p))) return;
    if (healthy_gone++ < 3 || say_lost) printf("a healthy place given up%s: %llu, place %d\n", still ? "" : " that can be read again", (unsigned long long)at_seed, p);
    show("just before that");
}
static void in_the_middle(int p)
{
    erased++;
    if (!pages_alone(0)) return;
    page_t was[PG]; const int l = last[p]; bool ok = true, luck = true;
    memcpy(was, F[p], sizeof was); last[p] = CLEAR;
    for (int way = 0; way < 3; way++) {                    // only zeros; blank; something is left that nobody can read, and that has a seal
        for (int i = 0; i < PG; i++) F[p][i] = (page_t){ .kind = way ? BLANK : ZEROS };
        if (way == 2) F[p][0] = (page_t){ .kind = BAD, .seal = SEALED };
        if (!pages_alone(0)) { ok = false; luck &= pages_alone(1) || pages_alone(2); }
    }
    memcpy(F[p], was, sizeof was); last[p] = l;
    if (ok) return;
    if (making_room) { roomy++; return; }
    risky++;
    could_lose("an erase", p, luck);
    show("just before it");
}
static void written_over(int p) { spoilt++; could_lose("an entry that went over something", p, pages_alone(1) || pages_alone(2)); show("just after it"); }
// With one place in trouble there must be none like that. (With places of half the size one in a million: a page that is blank reads as something else for a while, an entry goes behind it, and later it is blank again: a gap, as if
// something had been lost.) With two places in trouble hardly any
static bool careless(void) { return healthy_gone || risky_one > (PG == 15 ? 0 : 1 + erased / 1000000) || risky * 10000 > erased || spoilt * 5000 > erased; }
static const char *said_of_erases(void) { static char s[480]; snprintf(s, sizeof s, "of %ld erases %ld could have lost the settings, if the supply had failed right then, and %ld more that make room; and %ld times an entry that went over something (%ld of all these with one place in trouble, %ld only by cells that are between 0 and 1); healthy places given up %ld", erased, risky, roomy, spoilt, risky_one, by_chance, healthy_gone); return s; }

// What happens when a person changes a setting: it is saved, and if that did not work it is tried twice more, see `save`
static judge_t ask(uint16_t c)
{
    judge_t j = save(c, USUAL);
    for (int how = INSIST; how <= LAST_WAY && j.known == 2 && j.w.c != c; how++) { by_owner = true; j = save(c, how); by_owner = false; }
    return j;
}
// A version on trial. It changes nothing but one place: the one that is not in order, or the fullest one. That it erases twice, announced nowhere, and writes the entry in force there, as the version before knows it.
// Whether it stays or goes back is the same for the log
static void trial(void)
{
    const judge_t j = judge();
    int V = -1, n = 0;
    for (int p = 0; p < 3; p++) {
        n += is_clean(&j, p);
#ifndef WITHOUT_NOT_THE_ONLY_ONE
        if (j.w.sole == p + 1) continue;                   // never the one that counts alone
#endif
        if (V < 0 || (is_clean(&j, V) && (!is_clean(&j, p) || j.v[p].free < j.v[V].free))) V = p;
    }
    if (j.known != 2 || n - is_clean(&j, V) < (j.w.sole ? 1 : 2) || j.v[V].silent || (!j.v[V].good && !proven(&j, V))) return;
    const ent_t e = j.w;
    by_owner = true;
    for (int k = 0; k < 2; k++) { if (!erase(V) || !blank(V) || !prepare(V, 0, &e) || !seal(V, 0)) break; passed[V][PG] = true; }
    by_owner = false;
}
static bool powerless;                  // the supply has failed, and since then nobody has known the settings
static void begin(void)
{
    const ent_t e = { .gen = 1, .c = 1 };
    memset(F, 0, sizeof F); memset(last, 0, sizeof last); memset(T, 0, sizeof T); memset(erases, 0, sizeof erases); memset(in_row, 0, sizeof in_row); memset(idle, 0, sizeof idle); memset(newest, 0, sizeof newest); memset(seen_bad, 0, sizeof seen_bad); memset(tired, 0, sizeof tired); memset(rest, 0, sizeof rest); memset(pause_, 0, sizeof pause_);
    for (int p = 0; p < 3; p++) F[p][0] = (page_t){ GOOD, SEALED, e };
    cut = -1; torn = -1; tried = least = sealing = 0; powerless = false;
}
// The supply has failed: the memory that outlives sleep and crashes is gone as well. So what is promised of the erases holds from one power-on to the next
static void forget(void) { powerless = true; memset(in_row, 0, sizeof in_row); memset(idle, 0, sizeof idle); memset(seen_bad, 0, sizeof seen_bad); memset(tired, 0, sizeof tired); memset(rest, 0, sizeof rest); memset(pause_, 0, sizeof pause_); least = tried = sealing = 0; }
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
static int trouble_at, suspect, too;   // where the trouble is; where it is or was, and not everything has been put right since; and a second place in trouble at the same time. -1 = nowhere
static bool several, for_good, excused, speckled, odd, twin, dipping;
static uint32_t rare, lasting;         // one access in so many brings trouble, ends it
static bool nothing_left(int p)        // seen from outside: it was being renewed, and has nothing that counts
{
    bool any = false;
    for (int i = 0; i < PG; i++) { if (F[p][i].kind == WEAK_BLANK || F[p][i].kind == WEAK) return true; any |= F[p][i].kind == GOOD && F[p][i].seal == SEALED; }
    return !any;
}
static bool older;                     // reading can also show an older state of a place
static void new_trouble(int p)
{
    T[p] = (trouble_t){ true, (uint8_t)(rnd(2) ? 0 : 1 + rnd(older ? 4 : 3)), (uint8_t)rnd(3), (uint8_t)rnd(3), (uint8_t)(older ? rnd(PG) : 0) };
    if (odd && rnd(2)) {                                   // one page alone, mostly one of the last
        int end = 0;
        for (int i = 0; i < PG; i++) if (F[p][i].kind != BLANK) end = i + 1;
        const uint32_t at = rnd(3) ? (uint32_t)end + rnd(3) - (end ? 1 : 0) : rnd(PG);
        T[p] = (trouble_t){ true, ODD, (uint8_t)(rnd(2) ? 0 : rnd(3)), (uint8_t)(rnd(2) ? 0 : rnd(3)), (uint8_t)(at < PG ? at : PG - 1) };
    }
}
static void quiet(int p) { if (rnd(2)) T[p].wr = QUIET; if (rnd(2)) T[p].er = QUIET; }
static void trouble(void)
{
    if (dip) dip--; else if (dips && !rnd2(dips)) { dip = 1 + (int)rnd2(long_ones && !rnd2(4) ? 60 : 8); dip_as = rnd2(4) ? NONSENSE : FAILS; dipped = true; }
    if (specks && !rnd(specks)) { page_t *g = &F[rnd(3)][rnd(PG)]; if (g->kind == BLANK) g->kind = rnd(2) ? SPECK : WEAK_SPECK; }
    if (trouble_at < 0) {
        if (rnd(rare)) return;
        trouble_at = suspect = suspect >= 0 && !several ? suspect : (int)rnd(3);
        new_trouble(trouble_at);
        if (twin) {
            too = rnd(3) ? (trouble_at + 1 + (int)rnd(2)) % 3 : -1;
            if (rnd(2)) quiet(trouble_at);
            if (too >= 0) { if (rnd(3)) new_trouble(too); else T[too] = T[trouble_at]; if (rnd(2)) quiet(too); }
        }
        for (int p = 0; p < 3; p++) if (p != trouble_at && nothing_left(p)) excused = true;          // then it is two places after all
        return;
    }
    for (int p = 0; p < 3; p++) if (p != trouble_at && nothing_left(p)) excused = true;
    if (too >= 0 && !rnd(lasting)) { T[too].on = false; too = -1; }
    if (!for_good && !rnd(lasting)) { T[trouble_at].on = false; trouble_at = too; too = -1; }
    else if (!rnd(for_good || twin ? 200 : 10)) { new_trouble(trouble_at); if (twin && rnd(2)) quiet(trouble_at); }
}
static long wrong, older_told, older_dips, unknown, refused, saved, lives, stuck, crippled, lost, lost_one, lost_told;      // lost_one: ... though never more than one place was in trouble, and all three had the settings at the beginning. lost_told: ... though the frame has told something since it got its power
static bool one_in_trouble(void) { return by_said || (!several && !excused && !soft); }       // (a cell that no writing makes firm is one more trouble)
static int patience(void) { return 24 + (last[0] || last[1] || last[2] ? STARTS_LONG : 0); }          // so many starts, when all is well again
// All is well again, and something could be saved. Then every place comes back by itself. (After the longest pause: here it is over at once)
static long alone_for_good;            // ... but one: an erase that nobody had announced has left nothing but zeros, and nobody can tell that from a place that only reads like that (docs/DESIGN.md, section 10)
static bool only_zeros(void) { for (int p = 0; p < 3; p++) if (last[p] == NOTHING_BUT_ZEROS) { alone_for_good++; return true; } return false; }
static bool all_back(void)
{
    memset(rest, 0, sizeof rest);
    for (int k = patience(); k; k--) { const judge_t j = put_right(true); if (j.known == 2 && !j.w.sole && is_clean(&j, 0) && is_clean(&j, 1) && is_clean(&j, 2)) return true; }
    return only_zeros();
}
static void only(uint16_t c) { memset(allowed, 0, sizeof allowed); allowed[c] = true; }
static bool as_allowed(const judge_t *j, uint64_t seed)
{
    if (allowed[j->w.c]) return true;
    if (powerless && (several || excused)) { if (older_told++ < 3) printf("older settings: seed %llu told %u: two places in trouble, and a failure of the supply (docs/DESIGN.md, section 10)\n", (unsigned long long)seed, j->w.c); return false; }
    if (long_ones) { if (older_dips++ < 3) printf("older settings: seed %llu told %u: several long moments without any reading (docs/DESIGN.md, section 10)\n", (unsigned long long)seed, j->w.c); return false; }
    if (wrong++ < 5) printf("WRONG: seed %llu told %u%s\n", (unsigned long long)seed, j->w.c, powerless ? ", after a failure of the supply (docs/DESIGN.md, section 10)" : "");
    return false;
}
// false: this life is over
static bool live(uint64_t seed, int step, uint16_t *next, volatile uint16_t *trying)
{
    by_owner = no_other_way = false;
    show("a start");
    if (seed / 16 % 7 == 2 && !rnd2(8)) { trial(); show("a trial"); }
    dipped = dip;
    judge_t j = put_right(true);
    for (int k = 0; ; k++) {
        if (j.known == 2) { if (!as_allowed(&j, seed)) return false; only(j.w.c); powerless = false; }
        else if (dipped) { }                               // nobody can know them in that moment. But soon after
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
                if (j.w.c == c) saved++; else if (calm && suspect < 0 && !dipped) { if (refused++ < 5) printf("refused without any trouble: seed %llu, start %d\n", (unsigned long long)seed, step); }
                only(j.w.c);
            }
            *trying = 0;
        }
        dipped = dip;
        j = put_right(false);
    }
}
// Right after an update from 1.2 or 1.3: one place counts alone, and the two others have what those versions had there
static void updated(void)
{
    const int S = (int)rnd(3), W = (S + 1 + (int)rnd(2)) % 3;
    ent_t e = { .gen = 1 + rnd(1000), .c = 1, .sole = (uint8_t)(S + 1) };
    for (int p = 0; p < 3; p++) if (p != S) { e.given[p] = e.gen - (p == W); e.tries[p] = 1; }
    memset(F, 0, sizeof F);
    F[S][0] = (page_t){ GOOD, SEALED, e };
    for (int p = 0; p < 3; p++) if (p != S) for (int i = 0, n = 1 + (int)rnd(PG); i < n; i++) if (!i || rnd(4)) F[p][i] = (page_t){ .kind = BAD, .seal = (uint8_t)rnd(2) };
}
static void life(uint64_t seed)
{
    static uint16_t next; static volatile uint16_t trying; static volatile int step; static int steps;
    begin(); sow(seed); at_seed = seed;
    if (odd && seed & 4) updated();
    trouble_at = suspect = too = -1; excused = false; several = twin || seed % 4 == 3; for_good = seed % 4 == 2;
    rare = (uint32_t[]){ 15, 60, 200, 1000 }[rnd(4)]; lasting = (uint32_t[]){ 10, 40, 200, 2000 }[rnd(4)]; specks = speckled ? (uint32_t[]){ 100, 400, 2000 }[seed / 4 % 3] : 0; dips = dipping ? (uint32_t[]){ 50, 200, 1000 }[seed / 4 % 3] : 0; dip = 0;
    only(1); next = 2; tick = trouble; steps = 30 + (int)rnd(60);
    for (step = 0; step < steps; step++) {
        cut = rnd(3) ? (long)rnd(60) : -1;
        trying = 0;
        if (setjmp(off)) {
            cut = -1; if (!long_ones) dip = 0;
            if ((seed ^ (uint64_t)step) % 3 == 0) forget();           // (the others were crashes)
            if (trying) allowed[trying] = true;
            if (torn >= 0) { if (suspect >= 0 && suspect != torn && !several) break; suspect = torn; torn = -1; }        // a place that was torn is the one in trouble until it is right again
            show("the power is gone");
            continue;
        }
        if (!live(seed, step, &next, &trying)) break;
    }
    // All is well again: now everything has to work, unless nobody can know the settings any more, because too much was damaged at the same time
    memset(T, 0, sizeof T); cut = -1; tick = NULL; specks = dips = 0; dip = 0;
    judge_t j = { 0 }; allowed[16000] = true;
    for (int k = patience(); k; k--) {
        j = put_right(true);
        if (j.known != 2) continue;
        if (!as_allowed(&j, seed)) return;
        if ((j = ask(16000)).known == 2 && j.w.c == 16000) {
            if (!all_back()) { if (crippled++ < 5) printf("a place stays out of order: seed %llu\n", (unsigned long long)seed); show("in the end"); }
            return;
        }
    }
    if (!j.known) { lost++; lost_one += !several && !excused && !(odd && seed & 4); lost_told += least && sealing <= least; if (say_lost) printf("lost: %llu\n", (unsigned long long)seed); show("nobody knows"); return; }
    if (only_zeros()) return;
    if (stuck++ < 5) printf("known, but nothing can be saved: seed %llu\n", (unsigned long long)seed);
    show("in the end");
}

// ---- one place dead for good ----
typedef struct { page_t F[3][PG]; int last[3]; int seen[3], tired[3], rest[3], pause_[3]; uint32_t least, tried, sealing; uint16_t least_c; } kept_t;
static bool told_right(const judge_t *j) { if (j->known != 2) return true; if (j->w.c != said && j->w.c != trying_now) return false; said = j->w.c; trying_now = 0; return true; }
static bool two_savings(int n)         // a start and n savings. false: cut off
{
    static volatile int k;
    if (setjmp(off)) { cut = -1; no_other_way = false; return false; }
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
    begin(); sow(1); said = 1; trying_now = 0; tick = NULL; by_said = true;
    two_savings(B);
    memcpy(k0.F, F, sizeof F); memcpy(k0.last, last, sizeof last); memcpy(k0.seen, seen_bad, sizeof seen_bad); memcpy(k0.tired, tired, sizeof tired); memcpy(k0.rest, rest, sizeof rest); memcpy(k0.pause_, pause_, sizeof pause_); k0.least = least; k0.sealing = sealing; k0.tried = tried; k0.least_c = least_c; said0 = said;
    for (int t = 1; t < 36; t++) for (over = false, a = 0; !over; a += step) for (b = 0; ; b += step) {
        memcpy(F, k0.F, sizeof F); memcpy(last, k0.last, sizeof last); memcpy(seen_bad, k0.seen, sizeof seen_bad); memcpy(tired, k0.tired, sizeof tired); memcpy(rest, k0.rest, sizeof rest); memcpy(pause_, k0.pause_, sizeof pause_); least = k0.least; sealing = k0.sealing; tried = k0.tried; least_c = k0.least_c; memset(erases, 0, sizeof erases); memset(T, 0, sizeof T);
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
    return careless() || cases < 100 || wrong || for_ever || healthy > (PG == 15 ? 20 : 30) || most > 2 * TRIES || (cuts == 2 && (refuses || nobody));
}
// ---- one place that only reads badly ----
static int blind(int B)
{
    long bad = 0;
    for (int D = 0; D < 3; D++) for (int rd = FAILS; rd <= NONSENSE; rd++) {
        begin(); sow((uint64_t)(B * 9 + D * 3 + rd)); said = 1; trying_now = 0; tick = NULL; by_said = true;
        two_savings(B);
        const long before = erases[D];
        T[D] = (trouble_t){ true, (uint8_t)rd, WORKS, WORKS, 0 };
        for (int k = 0; k < 100; k++) two_savings(k % 3 == 0);
        const long touched = erases[D] - before;
        T[D].on = false;
        two_savings(0);
        const judge_t j = put_right(false);
        if (!touched && j.known == 2 && j.w.c == said && said == B + 1 + 34 && is_clean(&j, 0) && is_clean(&j, 1) && is_clean(&j, 2)) continue;
        printf("place %d reads badly (%d) after %d savings: erased %ld times, %d savings of 34, in order afterwards: %s\n", D, rd, B, touched, said - B - 1, is_clean(&j, D) ? "yes" : "no");
        bad++;
    }
    printf("blind after %d savings: %ld of 9 not as promised, wrong %ld\n", B, bad, wrong);
    return careless() || bad || wrong;
}
// ---- two places in trouble at the same time, once ----
static long at_access; static trouble_t both[3];
static void begins(void) { if (at_access >= 0 && at_access-- == 0) memcpy(T, both, sizeof T); }
static bool honest(const judge_t *j) { if (j->known != 2) return true; if (!allowed[j->w.c]) return false; only(j->w.c); return true; }
static int pair(uint64_t from, uint64_t to)
{
    long n = 0, gone = 0, never = 0, out_of_order = 0;
    for (uint64_t s = from; s < to; s++, n++) {
        begin(); sow(s); at_seed = s; tick = NULL; said = 1; trying_now = 0; torn = -1; by_said = several = true;
        const int B = (int)rnd(2 * PG), first = (int)rnd(3), second = (first + 1 + (int)rnd(2)) % 3, starts = (int[]){ 1, 2, 5, 20, 60 }[rnd(5)];
        two_savings(B);
        only(said); by_said = false;
        uint16_t next = (uint16_t)(said + 1);
        memset(both, 0, sizeof both);
        for (int k = 0; k < 2; k++) both[k ? second : first] = (trouble_t){ true, (uint8_t)(rnd(3) ? 0 : rnd(4)), (uint8_t)rnd(4), (uint8_t)rnd(4), 0 };
        if (rnd(2)) both[second] = both[first];
        at_access = (long)rnd(40); tick = begins;
        show("before");
        judge_t j = { 0 };
        bool ok = true;
        for (int k = 0; k < starts && ok; k++) {
            j = put_right(true); ok = ok && honest(&j);
            if (j.known == 2 && (!k || rnd(2))) { const uint16_t c = next++; allowed[c] = true; j = ask(c); if (j.known == 1) j = put_right(false); ok = ok && honest(&j); }
            j = put_right(false); ok = ok && honest(&j);
            show("a start and a saving");
        }
        tick = NULL; memset(T, 0, sizeof T);               // all is well again
        bool done = false;
        for (int k = 0; k < STARTS_LONG + 24 && ok && !done; k++) { j = put_right(true); ok = ok && honest(&j); if (j.known != 2) continue; allowed[16000] = true; j = ask(16000); done = j.known == 2 && j.w.c == 16000; }
        const bool back = !done || all_back();
        show("in the end");
        if (!back && out_of_order++ < 5) printf("a place stays out of order: pair %llu\n", (unsigned long long)s);
        if (!ok) { if (wrong++ < 5) printf("WRONG: pair %llu\n", (unsigned long long)s); }
        else if (!done && !j.known) { gone++; if (say_lost) printf("nobody knows any more: pair %llu\n", (unsigned long long)s); }
        else if (!done && !only_zeros() && never++ < 5) printf("known, but nothing can be saved: pair %llu\n", (unsigned long long)s);
    }
    printf("%ld times two places in trouble: wrong %ld; with all well again: nobody knows %ld, known but nothing can be saved %ld, a place stays out of order %ld; %s\n", n, wrong, gone, never, out_of_order, said_of_erases());
    return careless() || wrong || out_of_order || never * 2000 > n || gone * (PG == 15 ? 600 : 250) > n;
}
int main(int argc, char **argv)
{
    say_lost = getenv("SAY_LOST");
    if (argc > 1 && !strcmp(argv[1], "soft")) { soft = true; argv++; argc--; }
    if (argc > 1 && !strcmp(argv[1], "long")) { long_ones = true; argv++; argc--; }
    if (argc >= 4 && !strcmp(argv[1], "pair")) { show_it = argc > 4; return pair(strtoull(argv[2], NULL, 0), strtoull(argv[3], NULL, 0)); }
    if (argc == 3 && !strcmp(argv[1], "blind")) return blind(atoi(argv[2]));
    if (argc >= 5 && !strcmp(argv[1], "dead")) return dead(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), argc > 5 ? atoi(argv[5]) : 1);
    older = argc >= 4 && !strcmp(argv[1], "older"); speckled = argc >= 4 && !strcmp(argv[1], "specks"); odd = argc >= 4 && !strcmp(argv[1], "odd"); twin = argc >= 4 && !strcmp(argv[1], "twin"); dipping = argc >= 4 && !strcmp(argv[1], "dips");
    if (argc < 4 || (!older && !speckled && !odd && !twin && !dipping && strcmp(argv[1], "lives"))) return 2;
    show_it = argc > 4;
    for (uint64_t s = strtoull(argv[2], NULL, 0); s < strtoull(argv[3], NULL, 0); s++, lives++) life(s);
    printf("%ld lives, %ld savings: wrong %ld; older settings after a failure of the supply, with two places in trouble %ld, after several long moments without any reading %ld; refused without any trouble %ld; nobody knows though only one place was in trouble %ld; in the end, with all well again: nobody knows %ld (%ld of them though only one place was in trouble, %ld though the frame had told something since it got its power), known but nothing can be saved %ld, a place stays out of order %ld (and %ld more with nothing but zeros); failed erases in a row at most %ld, for nothing %ld; %s\n",
           lives, saved, wrong, older_told, older_dips, refused, unknown, lost, lost_one, lost_told, stuck, crippled, alone_for_good, most_in_row, most_idle, said_of_erases());
#ifndef WITHOUT_LAST
    if (lost_told) return 1;                               // whatever has happened, and in however many places: the frame knows what it has told last, and finds that again
#endif
    return careless() || wrong || older_told * 10000 > lives || older_dips * 1000 > lives || (speckled && lost > lives / (PG == 15 ? 100 : 50)) || (odd && lost > lives / (PG == 15 ? 80 : 50)) || lost_one > lives / 2000 || stuck || crippled || most_in_row > (twin ? 3 * TRIES : 2 * TRIES + 1) || most_idle > (twin ? 3 * TRIES : 2 * TRIES + 1) || refused > (PG == 15 ? 0 : lives / 2000);       // (with places so small the tries can be used up by erasing alone, but hardly ever)
}
