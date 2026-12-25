// SPDX-License-Identifier: MIT
// All states that a small version of the settings log can come into, where model.c tries random lives. The rules are the same (rules.h), the flash memory is drawn once more. This is for the mistakes that chance does not
// find: a state that nothing leads out of may be one life in a hundred thousand.
//   A state is what the pages hold, what the frame remembers, and which place is ill, and how. From every state all is tried that can happen in one waking period, with a saving or without: the power goes or the program
//   crashes at any change of the flash, in every way in which a write or an erase can be cut off; a place falls ill at any access, in 22 ways, until it gets well or for this one access; it gets well, at any access;
//   the supply fails while the frame sleeps. So many TROUBLES are allowed on the way to a state (that something gets well is none), and all that can be reached with them is looked at.
//   Then, from every state: where does it go if everything works from now on? And where, if only the place that is ill stays ill for good?
// Two states that differ only in names count as one: what matters of a generation is how far it is from the next one, of a value whether it is the one that was told last, and the three places can be renamed.
//   walk [TROUBLES [ROOM [ILLNESS]]]      built with -DPG=.. -DLOW=.. -DLOW_TWO=.. -DKEEP=.., see run.sh. One trouble: a minute with 4 pages, four with 7. ROOM: for so many states, a million if it is not said. ILLNESS: only this one of the 22, and no power cuts
//   Prints for the first five that are not as promised how they are reached, step by step
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TRIES = 2, STARTS_BAD = 1, STARTS_SOME = 2, STARTS_LONG = 3 };                             // all counters as small as they can be
typedef struct { uint32_t gen, given[3]; uint16_t c; uint8_t sole, tries[3], pad[2]; } ent_t;
typedef struct { bool silent, word, good, clean, lost, spoilt, gap, ends, text; int free, next, bad, at, nlater; ent_t w, end, later[PG]; uint32_t top, proof, given, first, since[3]; } view_t;      // see model.c

// ---- the flash memory ----
enum { BLANK, GOOD, BAD, WEAK, WEAK_BLANK, ZEROS, SPECK, WEAK_SPECK, WEAK_ZEROS, KINDS };           // WEAK...: a power cut has left cells between 0 and 1, and it reads one time like this, one time like that
enum { UNSEALED, SEALED, WEAK_SEAL, MOST_SEAL };                                                  // MOST_SEAL: enough of it to count, and never all
typedef struct { uint8_t kind, seal; ent_t e; } page_t;
static page_t F[3][PG];
static uint8_t passed[3][PG + 1];                                                                 // [PG]: 1 the place has shown something good, 2 an erase of it has begun
static enum { CLEAR, FOGGY, NOTHING_BUT_ZEROS } text[3];                                          // what the last page shows, the one that is only for tests
// In what way a place is ill. READS_..: what it reads as; LAST, LAST_TWO: from there on it looks blank; ONE_BLANK: that page alone does; ONE_BAD: that one has a wrong bit
enum { READS = 1, FAILS, AS_BLANK, AS_ZEROS, AS_NONSENSE, A_BIT, LAST, LAST_TWO, ONE_BLANK, ONE_BAD };
enum { TAKES = 1, NOTHING, HALF, ALL_SAYS_NO, NOT_THE_NEXT, NOT_ONE_CELL };
enum { ERASES = 1, NOT_AT_ALL, TORN, DOES_SAYS_NO, BUT_ONE_CELL, BUT_ONE_PAGE };
static const struct { uint8_t rd, wr, er; const char *name; } ILL[] = {
    { READS, TAKES, ERASES, "well" }, { FAILS, TAKES, ERASES, "cannot be read" }, { AS_BLANK, TAKES, ERASES, "reads as blank" }, { AS_NONSENSE, TAKES, ERASES, "reads as nonsense" }, { A_BIT, TAKES, ERASES, "one bit wrong in each page" },
    { LAST, TAKES, ERASES, "the last page reads as blank" }, { LAST_TWO, TAKES, ERASES, "the last two pages read as blank" }, { READS, NOTHING, ERASES, "takes no write" }, { READS, NOTHING, NOT_AT_ALL, "takes nothing" },
    { READS, HALF, ERASES, "takes half of a write" }, { READS, TAKES, NOT_AT_ALL, "takes no erase" }, { READS, TAKES, TORN, "an erase leaves something" }, { FAILS, NOTHING, NOT_AT_ALL, "dead" }, { AS_BLANK, NOTHING, NOT_AT_ALL, "reads as blank and takes nothing" },
    { READS, ALL_SAYS_NO, DOES_SAYS_NO, "does everything and says that it did not" }, { LAST, NOTHING, NOT_AT_ALL, "the last page reads as blank, and it takes nothing" }, { AS_ZEROS, TAKES, ERASES, "reads as zeros" },
    { READS, NOT_THE_NEXT, ERASES, "the next page takes nothing" }, { READS, NOT_ONE_CELL, ERASES, "one cell of the next page takes nothing" }, { READS, TAKES, BUT_ONE_CELL, "an erase leaves one cell" }, { READS, TAKES, BUT_ONE_PAGE, "an erase leaves page 1" },
    { ONE_BAD, TAKES, ERASES, "one bit wrong in the last page" }, { ONE_BLANK, TAKES, ERASES, "the page before the last one reads as blank" },
};
enum { ILLS = sizeof ILL / sizeof *ILL };
static int ill = -1, how_ill, from;                       // this place is ill, in this way, and it is about this page
static bool of_a_page(int k) { return ILL[k].rd >= LAST || ILL[k].wr >= NOT_THE_NEXT; }
static int rd(int p) { return p == ill ? ILL[how_ill].rd : READS; }
static int wr(int p, int at) { const int w = p == ill ? ILL[how_ill].wr : TAKES; return w == NOT_THE_NEXT ? at == from ? NOTHING : TAKES : w == NOT_ONE_CELL ? at == from ? HALF : TAKES : w; }
static int er(int p) { return p == ill ? ILL[how_ill].er : ERASES; }
static bool hides(int p, int at) { return ((rd(p) == LAST || rd(p) == LAST_TWO) && at >= from) || (rd(p) == ONE_BLANK && at == from); }
static bool reads_well(int p, int at) { return rd(p) == READS || (rd(p) >= LAST && !hides(p, at) && !(rd(p) == ONE_BAD && at == from)); }

// What happens in this waking period, and what has happened in it: every access counts, and every change
typedef struct { char what; uint8_t p, ways; } did_t;                                              // what: 'r', 'w', 'e'. ways: to cut it off
enum { MOST = 6000 };
static did_t did[MOST];
static int accesses, changes, cut_at, cut_how, ill_at, will, will_how, well_at;                   // 0 = does not happen
static jmp_buf off;
static int mood; static bool soft; static uint32_t dice_;                                         // weak cells: 0 as bad as they can be, 1 as good, else by chance. soft: writing once more does not make them firm
static int flip(int n) { if (mood < 2) return mood * (n - 1); dice_ ^= dice_ << 13; dice_ ^= dice_ >> 17; dice_ ^= dice_ << 5; return (int)((dice_ >> 7) % (uint32_t)n); }
static bool aloud;
static void falls_ill(int p, int k)
{
    int end = -1;
    for (int i = 0; i < PG; i++) if (F[p][i].kind != BLANK) end = i;
    ill = p; how_ill = k;
    from = ILL[k].wr >= NOT_THE_NEXT ? (end + 1) % PG : ILL[k].rd == LAST_TWO || ILL[k].rd == ONE_BLANK ? end - 1 : end;
    if (from < 1 && ILL[k].wr < NOT_THE_NEXT && ILL[k].rd != ONE_BAD) from = 1;
}
static bool only_looking;                                 // see pages_alone
static void access_(char what, int p, int ways)
{
    if (only_looking) return;
    accesses++;
    if (accesses == well_at) { ill = -1; if (aloud) printf("      %4d: well again\n", accesses); }
    if (accesses == ill_at) { falls_ill(will, will_how); if (aloud) printf("      %4d: place %d falls ill: %s\n", accesses, will, ILL[will_how].name); }
    if (accesses < MOST) did[accesses] = (did_t){ what, (uint8_t)p, (uint8_t)ways };
    if (accesses > 20000) { puts("this does not come to an end"); fflush(stdout); abort(); }
}
static bool cut(void) { return ++changes == cut_at; }
static __attribute__((noreturn)) void power_off(void) { if (aloud) puts("      the power goes, or it crashes"); longjmp(off, 1); }
static void say(int p, int at, const char *what, const ent_t *e)
{
    if (!aloud) return;
    printf("      %4d: place %d page %d: %s", accesses, p, at, what);
    if (e) { printf(" %u=%d", e->gen, e->c); if (e->sole) printf(" only %d", e->sole - 1); printf(" tries %d%d%d given %u,%u,%u", e->tries[0], e->tries[1], e->tries[2], e->given[0], e->given[1], e->given[2]); }
    puts(p == ill ? "   (ill)" : "");
}

static bool comes_back(int p) { return rd(p) == READS && (p != ill || ILL[how_ill].wr == TAKES || ILL[how_ill].wr >= NOT_THE_NEXT) && text[p] == CLEAR; }       // the text in its last page
static view_t look(int p)
{
    access_('r', p, 0);
    view_t v = { 0 };
    memset(passed[p], 0, sizeof passed[p]);
    if (rd(p) == FAILS) { v.silent = true; return v; }
    if (rd(p) == AS_BLANK) { v.free = PG; return v; }
    v.next = PG;
    if (rd(p) == AS_NONSENSE) { v.bad = PG; v.lost = true; return v; }
    int end = 0, word = -1;
    bool firm = false, hole = false, open = false;
    for (int i = 0; i < PG; i++) {
        page_t g = F[p][i];
        if (hides(p, i)) g.kind = BLANK;
        if (rd(p) == AS_ZEROS) g.kind = ZEROS;
        if (rd(p) == A_BIT || (rd(p) == ONE_BAD && i == from)) { if (g.kind == GOOD || g.kind == WEAK) g.kind = BAD; if (g.kind == BLANK) g.kind = SPECK; }
        if (g.kind == WEAK) g.kind = flip(2) ? GOOD : BAD;
        if (g.kind == WEAK_BLANK) { g.kind = flip(4) ? BLANK : BAD; g.seal = UNSEALED; }
        if (g.kind == WEAK_SPECK) g.kind = flip(2) ? BLANK : SPECK;
        if (g.kind == WEAK_ZEROS) { g.kind = flip(2) ? ZEROS : BAD; g.seal = mood < 2 ? UNSEALED : (uint8_t)flip(2); }
        passed[p][i] = g.kind != GOOD;
        bool full = g.seal == SEALED, sealed = full || g.seal == MOST_SEAL;
        if (g.seal == WEAK_SEAL) { const int k = flip(3); sealed = k > 0; full = k > 1; }         // it can even look as if it was complete
        if (g.kind == BLANK) { hole = true; if (!v.free++) v.next = i; continue; }
        if (g.kind == SPECK) continue;
        if (hole) v.gap = open = true;
        hole = false; v.free = 0; v.next = PG; end = i + 1; v.ends = g.kind == GOOD; v.at = i; v.end = g.e;
        if (g.kind == ZEROS) { v.spoilt = true; continue; }
        if (g.kind == BAD) { v.bad++; if (sealed) v.lost = true; continue; }
        passed[p][PG] = v.good = true;
        if (!i) v.first = g.e.gen;
        if (g.e.gen > v.top) v.top = g.e.gen;
        if ((sealed || !i || g.e.given[p] != g.e.gen) && g.e.given[p] > v.given) v.given = g.e.given[p];
        for (int q = 0; q < 3; q++) if ((sealed || g.e.given[q] != g.e.gen) && g.e.given[q] > v.since[q]) v.since[q] = g.e.given[q];
        if (sealed && g.e.gen > v.proof) v.proof = g.e.gen;
        if (sealed) { word = i; v.w = g.e; firm = full; v.word = true; v.lost = open = false; v.nlater = 0; } else v.later[v.nlater++] = g.e;
    }
    if (v.spoilt) passed[p][PG] = 2;
    if (v.spoilt) return (view_t){ .bad = PG, .lost = true, .spoilt = true, .next = PG, .top = v.top, .proof = v.proof, .text = comes_back(p) };
    v.text = comes_back(p);
    if (open) { v.lost = true; v.ends = false; }
    v.clean = !open && word >= 0 && word == end - 1 && firm;
    return v;
}
static bool untouched(int p, int at) { return F[p][at].kind == BLANK; }
static bool reads(int p) { access_('r', p, 0); return comes_back(p); }
static inline bool gives_way(int p) { return rd(p) == READS && (p != ill || (ILL[how_ill].wr != NOTHING && ILL[how_ill].wr != HALF)) && text[p] != NOTHING_BUT_ZEROS; }
static bool looks_blank(int p, int at)
{
    const page_t *g = &F[p][at];
    if (rd(p) == AS_BLANK || hides(p, at)) return true;
    return reads_well(p, at) && (g->kind == BLANK || (g->kind == WEAK_BLANK && flip(4)) || (g->kind == WEAK_SPECK && flip(2)));
}
static void remember(void);                               // what the frame knows is written down before anything is changed
enum { AS_IT_WAS, A_FEW, A_FEW_FIRM, IN_THE_MIDDLE, NEARLY_ALL, DONE, WAYS };                     // how far a write has come when it is cut off
static bool write_entry(int p, int at, const ent_t *e)
{
    page_t *const g = &F[p][at];
    remember();
    access_('r', p, 0);
    if (!looks_blank(p, at)) return false;
    for (int i = at - 1; i >= 0 && (passed[p][i] || F[p][i].kind == SPECK || F[p][i].kind == WEAK_SPECK); i--) {
        if (!looks_blank(p, i) && F[p][i].kind != SPECK && F[p][i].kind != WEAK_SPECK) continue;
        access_('w', p, 3);                         // it gets some zeros: they are there or not
        if (cut()) { if (cut_how == 2) F[p][i].kind = BAD; power_off(); }
        if (wr(p, i) != NOTHING) { F[p][i].kind = BAD; F[p][i].seal = UNSEALED; }
    }
    access_('w', p, WAYS);
    say(p, at, "prepare", e);
    if (cut()) {
        if (g->kind == BLANK || g->kind == WEAK_BLANK) switch (cut_how) {
            case A_FEW: *g = (page_t){ .kind = WEAK_SPECK }; break;
            case A_FEW_FIRM: *g = (page_t){ .kind = SPECK }; break;
            case IN_THE_MIDDLE: *g = (page_t){ .kind = BAD }; break;
            case NEARLY_ALL: *g = (page_t){ WEAK, UNSEALED, *e }; break;
            case DONE: *g = (page_t){ GOOD, UNSEALED, *e }; break;
            default: break;
        } else if (cut_how) *g = (page_t){ BAD, g->seal, *e };
        power_off();
    }
    const int w = wr(p, at);
    if (w == NOTHING) return false;
    if (w == HALF) { *g = (page_t){ BAD, UNSEALED, *e }; return false; }
    if (g->kind != BLANK) { *g = (page_t){ BAD, g->kind == GOOD || g->kind == BAD || g->kind == WEAK ? g->seal : UNSEALED, *e }; return false; }
    *g = (page_t){ GOOD, UNSEALED, *e };
    access_('r', p, 0);
    return w != ALL_SAYS_NO && reads_well(p, at);
}
static bool pages_alone(void); static void could_lose(void);
static bool prepare(int p, int at, const ent_t *e)        // ... and is something lost if the page only looks blank?
{
    const uint8_t k = F[p][at].kind;
    const bool knew = k != BLANK && k != WEAK_BLANK && k != SPECK && k != WEAK_SPECK && pages_alone();
    const bool ok = write_entry(p, at, e);
    if (knew && !pages_alone()) could_lose();
    return ok;
}
static bool again(int p, int at, const ent_t *e)
{
    page_t *const g = &F[p][at];
    access_('w', p, WAYS);
    say(p, at, "once more", e);
    if (cut()) { if (cut_how == DONE && g->kind == WEAK && !soft) g->kind = GOOD; power_off(); }
    const int w = wr(p, at);
    if (w == HALF && ILL[how_ill].wr == HALF) return false;
    if (w != NOTHING && g->kind == WEAK && !soft) g->kind = GOOD;
    access_('r', p, 0);
    return w != NOTHING && w != ALL_SAYS_NO && rd(p) == READS && (g->kind == GOOD || (g->kind == WEAK && flip(2))) && !memcmp(&g->e, e, sizeof *e);
}
static bool seal(int p, int at)
{
    page_t *const g = &F[p][at];
    access_('w', p, WAYS);
    say(p, at, "seal", NULL);
    if (cut()) {
        if (g->seal != SEALED && cut_how >= IN_THE_MIDDLE) g->seal = cut_how == DONE ? SEALED : cut_how == NEARLY_ALL || g->seal == MOST_SEAL ? MOST_SEAL : WEAK_SEAL;
        power_off();
    }
    const int w = wr(p, at);
    if (w == NOTHING) return false;
    if (w == HALF && ILL[how_ill].wr == HALF) { if (g->seal == UNSEALED) g->seal = WEAK_SEAL; return false; }
    if (g->seal != WEAK_SEAL || !soft) g->seal = SEALED;
    access_('r', p, 0);
    return w != ALL_SAYS_NO && rd(p) == READS && (g->seal == SEALED || flip(3) > 1);
}
static void hands_off(int p);
static bool zeros(int p)
{
    hands_off(p);
    for (int i = 0; i < PG; i++) {
        page_t *const g = &F[p][i];
        access_('r', p, 0);
        if (rd(p) == FAILS) return false;
        if (g->kind == BLANK && rd(p) == READS) continue;
        access_('w', p, WAYS);
        say(p, i, "zeros", NULL);
        if (cut()) {
            if (cut_how == IN_THE_MIDDLE) *g = (page_t){ BAD, g->seal, g->e };
            if (cut_how == NEARLY_ALL && g->kind == GOOD) g->kind = WEAK;
            if (cut_how == DONE) *g = (page_t){ .kind = ZEROS };
            power_off();
        }
        if (wr(p, i) == NOTHING) return false;
        if (wr(p, i) == HALF && ILL[how_ill].wr == HALF) { *g = (page_t){ BAD, g->seal, g->e }; return false; }
        *g = (page_t){ .kind = soft && (g->kind == WEAK_BLANK || g->kind == WEAK_ZEROS) ? WEAK_ZEROS : ZEROS };
        if (rd(p) != ONE_BAD && !reads_well(p, i)) return false;
    }
    return true;
}
enum { NO_ERASE, BUT_THE_LAST, BUT_THE_FIRST, WEAK_ONES, WEAK_NULLS, A_WEAK_SPECK, BUT_NONSENSE, FIRST_WEAK, ERASED, ONLY_ZEROS, TEARS };      // what an erase that is cut off leaves
static void tear(int p, int how)
{
    const page_t first = F[p][0], end = F[p][PG - 1];
    text[p] = how == WEAK_ONES || how == WEAK_NULLS ? FOGGY : how == ONLY_ZEROS ? NOTHING_BUT_ZEROS : CLEAR;
    if (how == NO_ERASE || how == ONLY_ZEROS) return;
    memset(F[p], 0, sizeof F[p]);
    if (how == BUT_THE_LAST) F[p][PG - 1] = end;
    if (how == BUT_THE_FIRST) F[p][0] = first;
    if (how == WEAK_ONES || how == WEAK_NULLS) for (int i = 0; i < PG; i++) F[p][i].kind = how == WEAK_ONES ? WEAK_BLANK : WEAK_ZEROS;
    if (how == FIRST_WEAK) F[p][0].kind = WEAK_BLANK;
    if (how == A_WEAK_SPECK) F[p][1].kind = WEAK_SPECK;
    if (how == BUT_NONSENSE) F[p][0].kind = BAD;
}
static void in_the_middle(int p);
static bool erase(int p)
{
    in_the_middle(p);
    if (!zeros(p)) return false;
    remember();
    access_('e', p, TEARS);
    if (aloud) printf("      %4d: ERASE place %d%s\n", accesses, p, p == ill ? "   (ill)" : "");
    if (cut()) { tear(p, cut_how); power_off(); }
    if (er(p) == NOT_AT_ALL) return false;
    if (er(p) == TORN) { tear(p, FIRST_WEAK); return false; }
    const page_t was = F[p][1];
    memset(F[p], 0, sizeof F[p]); text[p] = CLEAR;
    if (er(p) == BUT_ONE_CELL) F[p][1].kind = SPECK;
    if (er(p) == BUT_ONE_PAGE) F[p][1] = was;
    return er(p) != DOES_SAYS_NO;
}

#include "rules.h"

// ---- what stands around the rules: fw/main/settings.c ----
static struct { uint32_t least, tried, sealing; uint16_t least_c; int seen_bad[3], tired[3], rest[3], pause_[3]; } kept;     // as written down last
static void remember(void) { kept.least = least; kept.tried = tried; kept.sealing = sealing; kept.least_c = least_c; memcpy(kept.seen_bad, seen_bad, sizeof seen_bad); memcpy(kept.tired, tired, sizeof tired); memcpy(kept.rest, rest, sizeof rest); memcpy(kept.pause_, pause_, sizeof pause_); }
enum { FORMER = 7 };                                      // values: 1 is what was told last, 2 and on are asked for later. FORMER: any that must never be told again
static judge_t J;
static bool loaded, begun, untidy, quiet, all_saved;
static uint8_t may_tell;                                  // the values that may be told, a bit for each: the one that was told last, and those that were asked for since then and got no answer
static int told_last, next_value;
static const char *wrong;
static void tell(void)
{
    const int c = J.w.c;
    if (aloud) printf("      %4d: told %d\n", accesses, c);
    if (c < 1 || c > FORMER || !(may_tell >> (c - 1) & 1)) wrong = "WRONG";
    told_last = c; may_tell = c <= FORMER ? (uint8_t)(1 << (c - 1)) : 0;
}
// If the supply fails in the middle of an erase the frame remembers nothing, and the place may be well again just then. If the pages alone knew the settings before that erase they have to know them then as well: what was told
// last, or something that was asked for later. The same right after an entry has gone into a page that only looked blank. Always, whatever trouble there was, if cells that a power cut has left between 0 and 1 read as they did in this waking period
// by_chance: ... if they read this way before the erase, and another way after it. roomy: that make room, see rules.h. hidden: an entry that was written a moment ago reads as blank, though the rest of that place can be read, and
// the next one goes over it: nobody can know that (docs/DESIGN.md, section 10). But if it has just been noticed that nothing was taken there, nothing may be erased
static bool careless, not_off; static long erased, careless_, by_chance, roomy, hidden, healthy_gone, as_zeros;
static bool pages_alone(void)
{
    const int was = ill, m = mood; const uint32_t l = least, t = tried, d = dice_; uint8_t ps[3][PG + 1]; bool known = true;
    memcpy(ps, passed, sizeof ps);
    only_looking = true; ill = -1; least = tried = 0;
    for (mood = m < 2 ? m : 0; mood <= (m < 2 ? m : 1); mood++) {
        judge_t j = { 0 };
        for (int p = 0; p < 3; p++) j.v[p] = look(p);
        weigh(&j);
        known &= j.known && j.w.c >= 1 && j.w.c <= FORMER && may_tell >> (j.w.c - 1) & 1;
    }
    only_looking = false; ill = was; least = l; tried = t; mood = m; dice_ = d;
    memcpy(passed, ps, sizeof ps);
    return known;
}
static void in_the_middle(int p)
{
    erased++;
    if (!pages_alone()) return;
    page_t was[PG]; const int x = text[p]; bool ok = true;
    memcpy(was, F[p], sizeof was); text[p] = CLEAR;
    for (int way = 0; way < 3; way++) {                   // only zeros; blank; something is left that nobody can read, and that has a seal
        for (int i = 0; i < PG; i++) F[p][i] = (page_t){ .kind = way ? BLANK : ZEROS };
        if (way == 2) F[p][0] = (page_t){ .kind = BAD, .seal = SEALED };
        ok &= pages_alone();
    }
    memcpy(F[p], was, sizeof was); text[p] = x;
    if (!ok) could_lose();
}
static void could_lose(void)
{
    if (making_room) roomy++; else if (mood > 1) by_chance++; else if (ill >= 0 && (ILL[how_ill].rd == LAST || ILL[how_ill].rd == LAST_TWO || ILL[how_ill].rd == ONE_BLANK) && !dull[ill]) hidden++; else careless = true;
    if (aloud) puts("      if the supply fails in the middle of this erase, or after this entry, nobody knows the settings any more");
}
// The place has shown nothing good when the rules looked at it last, only because it could not be read, and nobody has given it up: hands off then, unless it has been like that for many starts. as_zeros: but it reads as if an erase of
// it had begun. If nothing is settled and nobody has a page left it has to go, or an erase that was really cut off there would be the end of the settings
static void hands_off(int p)
{
    if (passed[p][PG] == 1 || (any_in_force && in_force.tries[p]) || seen_bad[p] >= (any_in_force && in_force.sole ? STARTS_BAD : STARTS_SOME)) return;
    const int was = ill; const uint32_t d = dice_; uint8_t ps[3][PG + 1]; bool healthy = false;
    memcpy(ps, passed, sizeof ps);
    only_looking = true; ill = -1;
    judge_t j = { 0 };
    for (int q = 0; q < 3; q++) j.v[q] = q == p ? (view_t){ .bad = 1, .lost = true, .next = PG } : look(q);
    weigh(&j);
    for (int i = 0; i < PG; i++) healthy |= F[p][i].kind == GOOD && F[p][i].seal == SEALED;
    healthy &= look(p).good;
    only_looking = false; ill = was; dice_ = d;
    memcpy(passed, ps, sizeof ps);
    if (!healthy || (j.known && open_(&j, p))) return;
    if (passed[p][PG]) { as_zeros++; return; }
    not_off = true;
    if (aloud) puts("      this place only cannot be read, and nobody has given it up");
}
static void adopt(void) { remember(); loaded = J.known == 2; if (loaded && !quiet) tell(); }
static void right(void) { const bool first = !begun; begun = true; J = put_right(first); }
static void load(void) { J = judge(); if (J.known == 1) right(); adopt(); untidy = true; }
static void find(void) { loaded = false; for (int i = 0; i < 3 && !loaded; i++) load(); }
static void tidy(void) { if (loaded && untidy) { untidy = false; right(); adopt(); } }
static bool settings_save(void)
{
    if (next_value > FORMER) { puts("more values than this walk knows"); fflush(stdout); abort(); }
    const int c = next_value++;
    may_tell |= (uint8_t)(1 << (c - 1));
    bool ok = false;
    quiet = true;
    for (int how = USUAL; !ok && how <= LAST_WAY && (loaded || !how); how++) {
        const uint32_t was = J.w.gen;
        J = save((uint16_t)c, how);
        if (J.known == 1) J = put_right(false);
        ok = J.known == 2 && J.w.gen > was && J.w.c == c;
        const ent_t new = J.w;
        adopt();
        if (!loaded) find();
        untidy = true;
        ok = ok && loaded && J.w.gen >= new.gen && J.w.c == new.c;
    }
    quiet = false;
    if (loaded) tell();
    if (ok && told_last != c) wrong = "SAID TO BE SAVED, AND IT IS NOT";
    return ok;
}
// One waking period. false: the power went, or it crashed
static bool wakes(int savings)
{
    if (setjmp(off)) return false;
    no_other_way = false; memset(dull, 0, sizeof dull); memset(told, 0, sizeof told);
    loaded = begun = untidy = quiet = false; all_saved = true;
    find();
    tidy();
    if (!loaded) load();
    tidy();
    for (int i = 0; i < savings; i++) {
        all_saved &= loaded && settings_save();
        tidy();
        if (!loaded) { load(); tidy(); }
    }
    tidy();
    return true;
}
static int places(void) { int n = 0; if (J.known == 2) for (int p = 0; p < 3; p++) n += is_clean(&J, p) && J.w.tries[p] < TRIES; return n; }

// ---- a state: without names, and as small as it can be ----
// (The pauses of a place that has failed often are 8 starts at first and 1,024 in the end. Here all but the last two starts of a pause are left out, and there are only two lengths: the first one, and longer)
typedef struct { uint8_t kind, seal, sole, value, tries[3], pad; uint16_t gen, given[3]; } tok_t;
typedef struct {
    tok_t pg[3][PG];
    uint8_t text[3], rest[3], pause_[3], seen_bad[3], tired[3], ill, how, from, may_tell, least_c;    // ill: 0, or 1 + the place. least_c: a value, as in the pages
    uint16_t least, tried, sealing, pad[3];                                                       // sealing: 0 if it is not above least
} state_t;
_Static_assert(sizeof(state_t) == 3 * PG * sizeof(tok_t) + 32 && sizeof(tok_t) == 16, "it is compared and hashed as a whole, so nothing may be between the parts");
static void to_world(const state_t *s)
{
    int most = 1;
    for (int p = 0; p < 3; p++) {
        for (int i = 0; i < PG; i++) {
            const tok_t *k = &s->pg[p][i];
            F[p][i] = (page_t){ .kind = k->kind, .seal = k->seal };
            if (k->kind != GOOD && k->kind != WEAK) continue;
            F[p][i].e = (ent_t){ .gen = k->gen, .c = k->value == FORMER ? 100 : (uint16_t)(k->value + 1), .sole = k->sole, .given = { k->given[0], k->given[1], k->given[2] }, .tries = { k->tries[0], k->tries[1], k->tries[2] } };
            if (k->value < FORMER && k->value + 1 > most) most = k->value + 1;
        }
        text[p] = s->text[p]; rest[p] = s->rest[p]; pause_[p] = (int[]){ 0, 8, 1024 }[s->pause_[p]]; seen_bad[p] = s->seen_bad[p]; tired[p] = s->tired[p];
    }
    least = s->least; tried = s->tried; sealing = s->sealing; least_c = !s->least ? 0 : s->least_c == FORMER ? 100 : (uint16_t)(s->least_c + 1);
    if (s->least && s->least_c < FORMER && s->least_c + 1 > most) most = s->least_c + 1;
    remember();
    ill = s->ill - 1; how_ill = s->how; from = s->from;
    told_last = 1; may_tell = s->may_tell; next_value = most + 1; wrong = NULL;
    for (int i = 1; i < FORMER; i++) if (may_tell >> i & 1 && i + 2 > next_value) next_value = i + 2;
    accesses = changes = cut_at = cut_how = ill_at = well_at = 0; careless = not_off = false;
    memset(&J, 0, sizeof J);
}
static void no_supply(void) { memset(&kept, 0, sizeof kept); }                                    // it has failed: what the frame remembered is gone
static int by_size(const void *a, const void *b) { const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return x < y ? -1 : x > y; }
static uint32_t all[3 * PG * 4 + 3]; static uint16_t number[3 * PG * 4 + 3]; static int in_all;    // the generations that occur, and what each is called in the state
static uint16_t called(uint32_t gen) { for (int i = 0; gen; i++) if (all[i] == gen) return number[i]; return 0; }
static bool complete(const page_t *g) { return g->kind == GOOD && g->seal == SEALED; }
static void to_state(state_t *s)
{
    page_t g[3][PG];
    memset(s, 0, sizeof *s); memcpy(g, F, sizeof g);
    in_all = 0;
    for (int p = 0; p < 3; p++) {
        // Entries in the middle of a place that are sealed and older than what comes after them, in everything they say, cannot matter any more, only that there is something. (The last three count, and those next to a page that is ill)
        int end = -1; uint32_t top = 0, since[3] = { 0 };
        for (int i = 0; i < PG; i++) if (g[p][i].kind != BLANK) end = i;
        const int few = ill == p && of_a_page(how_ill) && from < end ? from - 2 : end - 2;
        for (int i = few; i >= 0 && i <= end; i++) if (complete(&g[p][i])) { if (g[p][i].e.gen > top) top = g[p][i].e.gen; for (int q = 0; q < 3; q++) if (g[p][i].e.given[q] > since[q]) since[q] = g[p][i].e.given[q]; }
        for (int i = 1; i < few && complete(&g[p][0]); i++) if (complete(&g[p][i]) && g[p][i].e.gen < top && g[p][i].e.given[0] <= since[0] && g[p][i].e.given[1] <= since[1] && g[p][i].e.given[2] <= since[2]) {
            const ent_t e = { .gen = g[p][0].e.gen, .c = 100, .given = { g[p][0].e.given[0], g[p][0].e.given[1], g[p][0].e.given[2] } };
            g[p][i].e = e;
        }
        for (int i = 0; i < PG; i++) if (g[p][i].kind == GOOD || g[p][i].kind == WEAK) { all[in_all++] = g[p][i].e.gen; for (int q = 0; q < 3; q++) if (g[p][i].e.given[q]) all[in_all++] = g[p][i].e.given[q]; }
    }
    if (kept.least) all[in_all++] = kept.least;
    if (kept.tried) all[in_all++] = kept.tried;
    if (kept.sealing <= kept.least) kept.sealing = 0; else all[in_all++] = kept.sealing;
    qsort(all, (size_t)in_all, sizeof *all, by_size);
    int m = 0;
    for (int i = 0; i < in_all; i++) if (!m || all[m - 1] != all[i]) all[m++] = all[i];
    for (int i = 0; i < m; i++) { const uint32_t d = i ? all[i] - all[i - 1] : 1; number[i] = (uint16_t)((i ? number[i - 1] : 0) + (d < 16 ? 1 : d < 4096 ? d / 16 * 16 + 1 : 4097)); }       // the distance counts in steps of 16, see next_gen
    uint8_t name[256] = { 0 }; int c = 1;
    name[told_last] = 1;
    for (int p = 0; p < 3; p++) for (int i = 0; i < PG; i++) {
        const page_t *f = &g[p][i];
        tok_t *k = &s->pg[p][i];
        k->kind = f->kind;
        if (f->kind == BAD) k->seal = f->seal == MOST_SEAL ? SEALED : f->seal;
        if (f->kind != GOOD && f->kind != WEAK) continue;
        k->seal = f->seal; k->sole = f->e.sole; k->gen = called(f->e.gen);
        for (int q = 0; q < 3; q++) { k->tries[q] = f->e.tries[q]; k->given[q] = called(f->e.given[q]); }
        if (f->e.c <= FORMER && !name[f->e.c] && may_tell >> (f->e.c - 1) & 1) { s->may_tell |= (uint8_t)(1 << c); name[f->e.c] = (uint8_t)++c; }
        k->value = name[f->e.c] ? name[f->e.c] - 1 : FORMER;
    }
    if (kept.least) {
        const uint16_t x = kept.least_c;
        if (x <= FORMER && !name[x] && may_tell >> (x - 1) & 1) { s->may_tell |= (uint8_t)(1 << c); name[x] = (uint8_t)++c; }
        s->least_c = x <= FORMER && name[x] ? name[x] - 1 : FORMER;
    }
    s->may_tell |= 1; s->least = called(kept.least); s->tried = called(kept.tried); s->sealing = called(kept.sealing);
    for (int p = 0; p < 3; p++) { s->text[p] = (uint8_t)text[p]; s->rest[p] = (uint8_t)(kept.rest[p] > 2 ? 2 : kept.rest[p]); s->pause_[p] = (uint8_t)((kept.pause_[p] > 0) + (kept.pause_[p] > 8)); s->tired[p] = (uint8_t)kept.tired[p]; s->seen_bad[p] = (uint8_t)(kept.seen_bad[p] > STARTS_LONG ? STARTS_LONG : kept.seen_bad[p]); }
    if (ill >= 0) { s->ill = (uint8_t)(ill + 1); s->how = (uint8_t)how_ill; s->from = of_a_page(how_ill) ? (uint8_t)from : 0; }
}
// The three places are alike, but for the order in which the rules look at them: of the six ways to name them only one is kept
static void one_name(state_t *s)
{
    static const int WAY[5][3] = { { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } };
    const state_t was = *s;
    for (int w = 0; w < 5; w++) {
        const int *const to = WAY[w];
        state_t r = was;
        for (int p = 0; p < 3; p++) {
            const int q = to[p];
            for (int i = 0; i < PG; i++) {
                const tok_t *k = &was.pg[p][i]; tok_t *t = &r.pg[q][i];
                *t = *k;
                if (k->sole) t->sole = (uint8_t)(to[k->sole - 1] + 1);
                for (int x = 0; x < 3; x++) { t->tries[to[x]] = k->tries[x]; t->given[to[x]] = k->given[x]; }
            }
            r.text[q] = was.text[p]; r.rest[q] = was.rest[p]; r.pause_[q] = was.pause_[p]; r.seen_bad[q] = was.seen_bad[p]; r.tired[q] = was.tired[p];
        }
        if (was.ill) r.ill = (uint8_t)(to[was.ill - 1] + 1);
        if (memcmp(&r, s, sizeof r) < 0) *s = r;
    }
}

// ---- what can happen in one waking period ----
typedef struct { uint8_t savings, mood, soft, p, how; char what; int16_t at, at2, way; } event_t;           // what: 0 nothing, 'c' the power goes, 'x' a crash, 'b' a place falls ill, 'd' for one access only, 'e' it gets well, 'o' the supply fails while it sleeps
typedef struct { uint32_t parent; uint8_t troubles; event_t e; } node_t;                                    // how a state was reached first
static state_t *S; static node_t *N; static uint32_t *H, many, room;
static long runs, wrongs;
static uint32_t slot(const state_t *s)
{
    const uint64_t *w = (const uint64_t *)s; uint64_t h = 7;
    for (size_t i = 0; i < sizeof *s / 8; i++) { h = (h ^ w[i]) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
    uint32_t i = (uint32_t)(h % (2ull * room));
    while (H[i] && memcmp(&S[H[i] - 1], s, sizeof *s)) i = i + 1 < 2 * room ? i + 1 : 0;
    return i;
}
static void put_state(const state_t *s, uint32_t parent, int troubles, const event_t *e)
{
    const uint32_t i = slot(s);
    if (H[i]) return;
    if (many == room) { puts("more states than there is room for"); exit(1); }
    S[many] = *s; N[many] = (node_t){ parent, (uint8_t)troubles, *e };
    H[i] = ++many;
}
static bool happens(const state_t *s, const event_t *e, state_t *to)         // false: something wrong was told
{
    to_world(s);
    mood = e->mood; soft = e->soft; dice_ = 88172645u + (uint32_t)e->mood * 7919u;
    if (e->what == 'c' || e->what == 'x') { cut_at = e->at; cut_how = e->way; }
    if (e->what == 'b' || e->what == 'd') { ill_at = e->at; will = e->p; will_how = e->how; if (e->what == 'd') well_at = e->at + 1; if (e->at2) { cut_at = e->at2; cut_how = e->way; } }
    if (e->what == 'e') { if (e->at > 1) well_at = e->at; else ill = -1; }
    if (e->what == 'o') { no_supply(); to_state(to); return true; }
    if (!wakes(e->savings) && e->what != 'x') no_supply();
    to_state(to);
    runs++;
    return !wrong;
}

static void show(const state_t *s)
{
    static const char *const K[KINDS] = { ".", "", "XX", "~", "fog", "0", "'", "'~", "fog0" }, *const L[] = { "?", "", "~", "-" };
    for (int p = 0; p < 3; p++) {
        printf("    %d:", p);
        for (int i = 0; i < PG; i++) {
            const tok_t *k = &s->pg[p][i];
            printf(" %s", K[k->kind]);
            if (k->kind == BAD) printf("%s", k->seal == UNSEALED ? "" : "!");
            if (k->kind != GOOD && k->kind != WEAK) continue;
            printf("%u%s=%c", k->gen, L[k->seal], k->value == FORMER ? '-' : 'a' + k->value);
            if (k->sole) printf(" only %d", k->sole - 1);
            if (k->tries[0] | k->tries[1] | k->tries[2]) printf(" tries %d%d%d", k->tries[0], k->tries[1], k->tries[2]);
            if (k->given[0] | k->given[1] | k->given[2]) printf(" given %u,%u,%u", k->given[0], k->given[1], k->given[2]);
            printf(" |");
        }
        printf("%s   pause %d of %d, bad %d, tired %d\n", s->text[p] == FOGGY ? " (text foggy)" : s->text[p] == NOTHING_BUT_ZEROS ? " (text all zeros)" : "", s->rest[p], s->pause_[p], s->seen_bad[p], s->tired[p]);
    }
    printf("    told last: %u=%c, tried: %u, may be told: %x", s->least, !s->least ? ' ' : s->least_c == FORMER ? '-' : 'a' + s->least_c, s->tried, s->may_tell);
    if (s->ill) printf(", place %d is ill: %s", s->ill - 1, ILL[s->how].name);
    puts("");
}
static void show_event(const event_t *e)
{
    printf("  -> a start%s, weak cells %d%s: ", e->savings ? " and a saving" : "", e->mood, e->soft ? " soft" : "");
    if (e->what == 'c') printf("the power goes at change %d, in way %d", e->at, e->way);
    else if (e->what == 'x') printf("a crash before change %d", e->at);
    else if (e->what == 'b') { printf("place %d falls ill at access %d: %s", e->p, e->at, ILL[e->how].name); if (e->at2) printf("; the power goes at change %d, in way %d", e->at2, e->way); }
    else if (e->what == 'd') printf("place %d is ill for one access, %d: %s", e->p, e->at, ILL[e->how].name);
    else if (e->what == 'e') printf("well again at access %d", e->at);
    else printf(e->what == 'o' ? "the supply fails while it sleeps" : "nothing happens");
    puts("");
}
static void path(uint32_t k, const event_t *more)          // how state k is reached, the last two steps with everything that is written; and what happens then
{
    static uint32_t way[1000]; int n = 0;
    state_t to;
    for (uint32_t i = k; i != UINT32_MAX && n < 1000; i = N[i].parent) way[n++] = i;
    while (n--) {
        if (N[way[n]].parent != UINT32_MAX) { show_event(&N[way[n]].e); aloud = n < 2; if (aloud) happens(&S[N[way[n]].parent], &N[way[n]].e, &to); aloud = false; }
        show(&S[way[n]]);
    }
    if (more) { show_event(more); aloud = true; happens(&S[k], more, &to); aloud = false; show(&to); }
}
static void go(uint32_t k, int troubles, const event_t *e)
{
    state_t to;
    if (!happens(&S[k], e, &to)) { if (wrongs++ < 5) { printf("\n%s\n", wrong); path(k, e); } return; }
    if (careless && careless_++ < 5) { printf("\nAN ERASE, OR AN ENTRY OVER SOMETHING, THAT COULD LOSE THE SETTINGS\n"); path(k, e); }
    if (not_off && healthy_gone++ < 5) { printf("\nA HEALTHY PLACE GIVEN UP\n"); path(k, e); }
    one_name(&to);
    put_state(&to, k, troubles, e);
}
static bool has_weak(const state_t *s)
{
    for (int p = 0; p < 3; p++) for (int i = 0; i < PG; i++) { const tok_t *k = &s->pg[p][i]; if (k->kind == WEAK || k->kind >= WEAK_SPECK || k->kind == WEAK_BLANK || ((k->kind == GOOD || k->kind == BAD) && k->seal == WEAK_SEAL)) return true; }
    return false;
}
static int trace(did_t *t) { const int n = accesses < MOST ? accesses : MOST - 1; memcpy(t, did, sizeof *t * (size_t)(n + 1)); return n; }
// Everything that leads on from state k. more: 0 what costs no trouble; 1 all that is one more; 2 a place falls ill, and in the same waking period the power goes as well
static int only_how;                                      // 0 = every illness
static void expand(uint32_t k, int more)
{
    static did_t t[MOST], t2[MOST];
    const state_t s = S[k];
    const int had = N[k].troubles;
    state_t to;
    if (more == 1 && !only_how) go(k, had + 1, &(event_t){ .what = 'o' });
    for (int savings = 0; savings < 2; savings++) for (int m = 0; m < (has_weak(&s) ? 8 : 1); m++) {
        const event_t calm = { .savings = (uint8_t)savings, .mood = (uint8_t)(m % 4), .soft = m > 3 };
        event_t e = calm;
        if (!more) go(k, had, &e);
        happens(&s, &e, &to);
        const int n = trace(t);
        if (!more && s.ill) {
            e.what = 'e';
            go(k, had, &e);
            for (int i = 2; i <= n; i++) if (t[i].p == s.ill - 1) { e.at = (int16_t)i; go(k, had, &e); }
        }
        if (more == 1 && !only_how) for (int i = 1, c = 0; i <= n; i++) if (t[i].what != 'r') {
            e = calm; e.what = 'c'; e.at = (int16_t)++c;
            for (e.way = 0; e.way < t[i].ways; e.way++) go(k, had + 1, &e);
            e.what = 'x'; e.way = 0;
            go(k, had + 1, &e);
        }
        if (more && !s.ill) for (int i = 1; i <= n; i++) for (int how = 1; how < ILLS; how++) {
            if (only_how && how != only_how) continue;
            if ((t[i].what == 'r' ? ILL[how].rd : t[i].what == 'w' ? ILL[how].wr : ILL[how].er) == 1) continue;       // it has to show right there, or it is the same as later
            e = calm; e.what = 'b'; e.at = (int16_t)i; e.p = t[i].p; e.how = (uint8_t)how;
            if (more == 1) { go(k, had + 1, &e); e.what = 'd'; go(k, had + 1, &e); continue; }
            happens(&s, &e, &to);
            const int n2 = trace(t2);
            for (int j = 1, c = 0; j <= n2; j++) if (t2[j].what != 'r') { e.at2 = (int16_t)++c; if (j >= i) for (e.way = 0; e.way < t2[j].ways; e.way++) go(k, had + 2, &e); }
        }
    }
}

// ---- and where does it go? ----
enum { GOOD_END, UNKNOWN, NOTHING_SAVED, NOT_THREE, ENDS };
// Forty starts, two of three with a saving, in which nothing more goes wrong. stays: but the ill place stays ill
static int where_to(const state_t *s, int m, bool stays, bool *zeros_only)
{
    state_t x = *s;
    int good = 0;
    if (!stays) x.ill = x.how = x.from = 0;
    for (int k = 0; k < 40; k++) {
        to_world(&x);
        mood = m % 3; soft = m > 2; dice_ = 2463534242u + (uint32_t)k * 77777u;
        wakes(k % 3 != 0);
        runs++;
        if (wrong) return -1;
        good = loaded && all_saved ? good + 1 : 0;
        if (good >= 6 && (stays || places() == 3 || PG < 6)) return GOOD_END;                     // (with less than 6 pages not every place is in order all the time)
        to_state(&x);
    }
    *zeros_only = text[0] == NOTHING_BUT_ZEROS || text[1] == NOTHING_BUT_ZEROS || text[2] == NOTHING_BUT_ZEROS;
    return !loaded ? UNKNOWN : good < 6 ? NOTHING_SAVED : NOT_THREE;
}
int main(int argc, char **argv)
{
    static const char *const END[ENDS] = { "goes on", "nobody knows the settings", "nothing can be saved", "not all three places in order" };
    const int most = argc > 1 ? atoi(argv[1]) : 1;
    long end[2][ENDS] = { { 0 } }, known_case = 0, bad = 0;
    room = argc > 2 ? (uint32_t)atol(argv[2]) : 1000000; only_how = argc > 3 ? atoi(argv[3]) : 0;
    S = malloc(sizeof *S * room); N = malloc(sizeof *N * room); H = calloc(2 * (size_t)room, sizeof *H);
    if (!S || !N || !H) return 1;
    state_t first = { .may_tell = 1 };
    for (int p = 0; p < 3; p++) first.pg[p][0] = (tok_t){ .kind = GOOD, .seal = SEALED, .gen = 1 };                    // as the installer leaves it
    put_state(&first, UINT32_MAX, 0, &(event_t){ 0 });
    // Level by level: first all that can be reached without one more trouble, then one more from each of them. So every state is known with the fewest troubles that lead to it, and all that is still allowed is tried from there
    for (uint32_t done = 0, level = 0; ; level++) {
        for (; done < many; done++) expand(done, 0);
        printf("%d pages, troubles at most %u: %u states, %ld waking periods, %ld times something wrong told\n", PG, level, many, runs, wrongs); fflush(stdout);
        if (level == (uint32_t)most) break;
        for (uint32_t k = 0; k < done; k++) if (N[k].troubles == level) expand(k, 1); else if (N[k].troubles + 1u == level) expand(k, 2);
    }
    for (uint32_t k = 0; k < many; k++) for (int m = 0; m < (has_weak(&S[k]) ? 6 : 1); m++) for (int stays = 0; stays <= (S[k].ill != 0); stays++) {
        bool zeros_only = false;
        const int w = where_to(&S[k], m, stays, &zeros_only);
        if (w < 0) { if (wrongs++ < 5) { printf("\n%s, while everything works, after\n", wrong); path(k, NULL); } continue; }
        // An erase that was cut off has left nothing but zeros, also in the page for tests: nobody can tell that from a place that only reads like that (docs/DESIGN.md, section 10)
        if (w == NOTHING_SAVED && !stays && zeros_only) { known_case++; continue; }
        end[stays][w]++;
        if (w != GOOD_END && !stays && bad++ < 5) { printf("\n%s, though everything works now, after\n", END[w]); path(k, NULL); }
    }
    for (int stays = 0; stays < 2; stays++) { printf(stays ? "if the ill place stays ill for good:" : "if everything works from then on:"); for (int w = 0; w < ENDS; w++) printf(" %s %ld%s", END[w], end[stays][w], w + 1 < ENDS ? "," : ""); if (!stays) printf(" (and %ld more with nothing but zeros)", known_case); puts(""); }
    printf("if the supply fails in the middle of one of %ld erases, or right after an entry that went over something: from %ld of these waking periods on nobody would know the settings any more; %ld more if a cell between 0 and 1 reads one way before and another way after it, %ld that make room, %ld where an entry that was just written reads as blank for a while\n", erased, careless_, by_chance, roomy, hidden);
    printf("if a place shows nothing good only because it cannot be read, and nobody has given it up: erased %ld times (and %ld times when it read as zeros)\n", healthy_gone, as_zeros);
    return wrongs || bad || careless_ || healthy_gone;
}
