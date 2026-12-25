// SPDX-License-Identifier: MIT
// The rules of the settings log (docs/DESIGN.md, section 3), and nothing else: no bytes, no checksums, no ESP-IDF. fw/main/three_core.c does the same with real ones. model.c has the flash memory, the
// trouble and the power cuts around it. WITHOUT_...: one rule is left out, to show that it is needed (run.sh).
typedef struct { int known; bool recalled; ent_t w; view_t v[3]; } judge_t;         // known: 0 nobody knows the settings, 1 w is in force but not settled, 2 it is settled. recalled: 1, but only the memory says so, and not the pages
static bool same(const ent_t *a, const ent_t *b) { return !memcmp(a, b, sizeof *a); }
static bool is_clean(const judge_t *j, int p) { return j->v[p].clean && same(&j->v[p].w, &j->w); }
static bool shows(const judge_t *j, int p) { return j->v[p].word && same(&j->v[p].w, &j->w); }

// ---- which entry is in force? ----
#ifdef WITHOUT_SAME_CONTENT
#define LATER_COUNTS(l) true
#else
#define LATER_COUNTS(l) ((l).c != w.c)
#endif
static uint32_t least, tried;                           // in memory that outlives sleep and crashes: the generation that was settled last, and the highest one that has been tried. 0 = the frame has just got its power
static uint16_t least_c;                                // ... and the content of the one that was settled last
static uint32_t sealing;                                // ... and the last one with another content than the one in force whose sealing was begun: it may be in force without anybody having been told
// What the pages alone say about w, the word of one place: 0 nobody knows whether it is in force, 1 it is, but not settled, 2 it is settled
static int state_of(const judge_t *j, const ent_t *W, const bool *live, const uint32_t *since)
{
    const ent_t w = *W;
    int clean = 0, newer = 0;
    bool sole_clean = false, sole_shows = false, may[3], alone[3] = { false }, gone = false;          // gone: something newer than w was sealed, and it is not there any more
    for (int p = 0; p < 3; p++) {
        const view_t *v = &j->v[p];
        const bool it = live[p] && same(&v->w, &w);
#ifndef WITHOUT_PROOF
        gone |= v->proof > w.gen;                                                 // something newer was sealed here, though the place does not count any more
#endif
#ifndef WITHOUT_BEGUN
        gone |= v->first && v->given > w.gen && v->given != v->first;             // given up by an entry later than w, and begun anew since: nobody does that before such an entry is settled
#endif
        clean += it && v->clean;
        if (w.sole == p + 1) { sole_shows = it; sole_clean = it && v->clean; }
        // It may know something newer: it does not answer, has lost something, was given up after w, or has no word and does not show by itself since when it has been begun anew
        const bool dated = v->good && v->first && (v->first <= w.gen || (v->given && v->given == w.given[p]));
        newer += may[p] = v->silent || v->lost || (v->word && !live[p] && since[p] > w.gen) || (!v->word && !dated);
        for (int i = 0; i < v->nlater; i++) if (v->later[i].gen > w.gen && v->later[i].sole && LATER_COUNTS(v->later[i])) alone[v->later[i].sole - 1] = true;       // ... and that place alone may have been enough for it. (With the same content that makes no difference)
    }
    const int O = w.sole - 1;
    if (gone) return 0;
    if (clean >= 2 || sole_clean) return 2;
    if (O >= 0 && sole_shows && !j->v[O].lost && j->v[O].free) return 1;         // nothing can have been settled since without this place
    return (O < 0 || sole_shows) && newer <= 1 && !(may[0] && alone[0]) && !(may[1] && alone[1]) && !(may[2] && alone[2]);
}
// The memory vouches for w, whatever the pages say: nothing later has ever been told. Or w says what was told last, only with an older number, and that is as true. (What was tried after that and refused has another content, and a
// number below `least`: it is not meant by this.) But if the sealing of something newer has begun, and nobody has seen how that ended, it may be in force all the same, and come to light: then only the pages can decide
static bool remembered(const judge_t *j)
{
#ifndef WITHOUT_SEALING
    if (sealing > least && j->w.gen < sealing) return false;
#endif
#ifdef WITHOUT_TOLD_CONTENT
    return least && j->w.gen >= least;
#else
    return least && (j->w.gen >= least || j->w.c == least_c);
#endif
}
static void weigh(judge_t *j)
{
    j->known = 0; j->recalled = false;
    uint32_t since[3] = { 0 };                          // what has been given up stays given up: a word from before that does not count
#ifndef WITHOUT_GIVEN_UP
    for (int p = 0; p < 3; p++) for (int q = 0; q < 3; q++) if (j->v[p].since[q] > since[q]) since[q] = j->v[p].since[q];
#endif
    bool live[3]; int hi = -1;
    for (int p = 0; p < 3; p++) live[p] = j->v[p].word && j->v[p].w.gen >= since[p];
    for (int p = 0; p < 3; p++) if (live[p] && (hi < 0 || j->v[p].w.gen > j->v[hi].w.gen)) hi = p;
    if (hi < 0) return;
    // Two of the highest generation that say different things: nobody knows. But the same generation can have been given twice, after a failure of the supply. If the content is the same that is no riddle: the one that is
    // settled counts, else one that is in force, else the first one
    const ent_t first = j->v[hi].w;
    int best = -1;
    for (int p = hi; p < 3; p++) if (live[p] && j->v[p].w.gen == first.gen) {
#ifndef WITHOUT_SAME_WORD
        if (j->v[p].w.c != first.c) return;
#else
        if (!same(&j->v[p].w, &first)) return;
#endif
    }
    for (int p = hi; p < 3; p++) if (live[p] && j->v[p].w.gen == first.gen) {
        const int k = state_of(j, &j->v[p].w, live, since);
        if (k > best) { best = k; j->w = j->v[p].w; }
    }
    j->known = best;
#ifndef WITHOUT_LAST
    // The pages alone do not say whether something newer has been told. But the frame remembers what it has told last, and nothing is newer than w. So w may go on
    if (!j->known && remembered(j)) { j->known = 1; j->recalled = true; }
#endif
    int clean = 0;
    for (int p = 0; p < 3; p++) clean += live[p] && is_clean(j, p);
#ifdef WITHOUT_ALL_THREE
    clean += clean == 2;
#endif
#ifndef WITHOUT_LEAST
    if (clean < 3 && j->w.gen < least && !remembered(j)) j->known = 0;           // something older than what has been told already: the later one is only not to be seen just now. All three together: somebody has put back an older copy
#endif
}
static ent_t in_force; static bool any_in_force;        // what the last judgement has said. (Only for the check of all erases in model.c and walk.c, like making_room)
static judge_t judge(void)
{
    judge_t j = { 0 };
    for (int p = 0; p < 3; p++) j.v[p] = look(p);
    weigh(&j);
    in_force = j.w; any_in_force = j.known;
#ifndef WITHOUT_NOT_LOWERED
    if (j.known == 2 && j.w.gen < least && j.w.c == least_c) return j;           // the number stays: what was tried and refused in between must not pass for remembered
#endif
    if (j.known == 2) { least = j.w.gen; least_c = j.w.c; }
    return j;
}
// Would the answer be another one if this place showed nothing? What only the memory knows is no answer then: a failure of the supply clears that, and it can come in the middle of the erase
static bool needed(const judge_t *j, int V)
{
    judge_t k = *j;
    k.v[V] = (view_t){ .bad = 1, .lost = true, .next = PG };
    weigh(&k);
#ifdef WITHOUT_PAGES_ALONE
    k.recalled = false;
#endif
    return !(k.known && !k.recalled && same(&k.w, &j->w));
}

// ---- what a place may be used for ----
static bool dull[3];                                    // it did not take an entry, or let itself be erased, since this work began: it is not asked again
static bool told[3];                                    // this work has just announced that the place is given up
static bool no_other_way;                               // see `save`
static bool making_room;                                // see `settle`: this erase takes one that seems to be needed, and everybody knows it. (Only for the check of all erases in model.c and walk.c)
static int seen_bad[3], tired[3];                       // in memory that outlives sleep and crashes: so many starts in a row without anything good; erases that could not be written down anywhere
static int rest[3], pause_[3];                          // in the same memory: so many starts until a place that has failed four times in a row is tried once more; and how long this pause is, longer each time
static void longer(int p) { pause_[p] = !pause_[p] ? 8 : pause_[p] < 1024 ? 2 * pause_[p] : 1024; rest[p] = pause_[p]; }
static bool spent(const judge_t *j, int p) { return j->w.tries[p] >= TRIES && rest[p]; }
static inline bool worn_out(int p) { return tired[p] >= TRIES && rest[p]; }
static inline void count(int p) { if (tired[p] < TRIES) tired[p]++; if (tired[p] >= TRIES) longer(p); }
static bool anew(const judge_t *j, int p) { return j->v[p].first && j->v[p].first >= j->w.given[p]; }        // it shows that it was begun anew after it had been given up
static bool open_(const judge_t *j, int p) { return j->w.tries[p] && !anew(j, p); }                        // its renewal has been announced, and has not come to its end
static bool whole(const judge_t *j, int p) { return !j->v[p].silent && j->v[p].good && (!j->v[p].gap || j->v[p].top >= j->w.given[p]); }      // no erase has touched it: that would have left zeros
static bool blank(int p) { const view_t v = look(p); return !v.silent && v.free == PG; }
// The text in the last page of a place proves what is seen of its other pages. So it has to come back while they are looked at (v.text). If it did not, and does now, they are looked at once more. If they show something good now, and
// did not before, what was seen was wrong: the place is left alone in this work, and the next one sees it as it is. (Only that is compared: with cells between 0 and 1 two looks are never quite the same)
static bool proven(const judge_t *j, int p)
{
#ifndef WITHOUT_TOGETHER
    if (j->v[p].text) return true;
    if (!reads(p)) return false;
    const view_t v = look(p);
    const bool more = v.silent || (v.good && !j->v[p].good);
    dull[p] |= more;
    return v.text && !more;
#else
    (void)j;
    return reads(p);
#endif
}
// Does a place answer that shows nothing good, and that nobody has given up? The text in its last page has to come back, or its copy may still be good, and only cannot be read. But what an erase has left that was cut off can
// be there as well, and then no text ever comes back. So after many starts in a row like that (count: this is one) it is enough if zeros in one half of that page can be told from the other half: no place does that which only
// cannot be read. (If all of it is zeros nobody can tell: then it is left alone for good, and two places have to do)
static bool answers(const judge_t *j, int p, bool count, int many)
{
    if (proven(j, p)) return true;
    if (dull[p]) return false;
#ifndef WITHOUT_LAST_WAY
    if (seen_bad[p] >= many) return gives_way(p);
    seen_bad[p] += count;
#endif
    (void)count; (void)many;
    return false;
}
// Can it be erased while the entry in force is not settled? It takes no entry, nobody needs it, and it is no riddle. As long as nobody is told the settings it is worth more tries than otherwise
static bool can_go(const judge_t *j, int p, bool count)
{
    if (j->v[p].silent || dull[p] || (j->v[p].free && whole(j, p))) return false;
#ifndef WITHOUT_NOTHING_THERE
    if (j->recalled) return !j->v[p].good && proven(j, p);  // the pages alone do not know the settings, so any place may be needed. But not one that shows nothing good and gives back its text: there is nothing in it
#endif
    return !needed(j, p) && (j->v[p].good || j->v[p].spoilt || open_(j, p) || answers(j, p, count, STARTS_SOME));
}

// ---- the only way to change anything ----
static uint32_t next_gen(const judge_t *j)
{
    uint32_t top = 0, more = 0;
    for (int p = 0; p < 3; p++) { if (j->v[p].top > top) top = j->v[p].top; more += j->v[p].silent || !j->v[p].good ? PG + 1 : (uint32_t)j->v[p].bad; }
    top += 16 * more;                                    // what may be hidden there, from before the frame had its power
#ifndef WITHOUT_ABOVE_LEAST
    if (top < least) top = least;                        // (something older that says the same as what was told last can be in force)
#endif
    return 1 + (top > tried ? top : tried);              // ... and since then
}
static ent_t next_of(const judge_t *j)                  // the content in force once more
{
    ent_t e = j->w;
    e.sole = 0;
    for (int p = 0; p < 3; p++) {
        if (is_clean(j, p) && anew(j, p)) e.tries[p] = 0;
        if (j->v[p].given > e.given[p]) e.given[p] = j->v[p].given;              // begun anew by an entry that did not come to anything: that must not be forgotten
    }
    return e;
}
// Writes e in two steps: prepared on two places at least, then sealed. alone: only on the place that e names as `sole`, see may_alone. fresh: this place has just been found blank. give: this one is given up with it
static judge_t commit(judge_t j, ent_t e, int need, int fresh, int give, bool alone)
{
    if (!j.known) return j;
    const int want = alone ? 1 : 2, must = alone ? e.sole : j.w.sole;
    int at[3] = { -1, -1, -1 }, n = 0, can = 0;
    bool may[3];
    e.gen = next_gen(&j);
    if (give >= 0) e.given[give] = e.gen;
    for (int p = 0; p < 3; p++) {
        may[p] = !j.v[p].silent && !dull[p] && j.v[p].free >= need && (p == fresh || whole(&j, p)) && (!alone || e.sole == p + 1);
        if (j.known == 2 && j.w.sole && !e.sole && p != fresh && p + 1 != j.w.sole && open_(&j, p)) may[p] = false;      // about to be erased: this one cannot be the second one
        can += may[p];
    }
    if (can < want || (must && !may[must - 1]) || (e.sole && !may[e.sole - 1])) return j;           // nothing is begun that cannot be finished
    tried = e.gen;
    // The one that is needed least comes first, and as soon as two cannot be had any more no page is used up for it
    for (int turn = 0; turn < 4; turn++) for (int p = 0; p < 3; p++) {
        if (!may[p] || turn != (must == p + 1 ? 3 : is_clean(&j, p) ? 2 : shows(&j, p) ? 1 : 0)) continue;
        if (n + can < want) return judge();
        for (int k = 0, i = j.v[p].next; k < 2 && at[p] < 0 && i < PG; k++) { if (prepare(p, i, &e)) at[p] = i; else while (i < PG && !untouched(p, i)) i++; }
        n += at[p] >= 0; can--;
        dull[p] = at[p] < 0;
    }
    if (n >= want && (!must || at[must - 1] >= 0) && (!e.sole || at[e.sole - 1] >= 0)) {
        const int first = must ? must - 1 : e.sole - 1;
        if (e.c != j.w.c) sealing = e.gen;
        bool go = first < 0 || seal(first, at[first]);
        for (int p = 0; go && p < 3; p++) if (p != first && at[p] >= 0) seal(p, at[p]);
    }
    return judge();
}
// What the memory vouches for may be written down, on one place alone if there is no other way: its number will be above everything that has been tried, and what comes to light one day is older than that. This comes before any
// erase: what only the memory knows has to stand on the pages first
#if defined WITHOUT_WRITTEN_DOWN || defined WITHOUT_LAST
#define WRITTEN_DOWN(j) false
#else
#define WRITTEN_DOWN(j) remembered(j)
#endif
static bool barred(const judge_t *j)                    // something later with another content has been prepared somewhere
{
    for (int p = 0; p < 3; p++) for (int i = 0; i < j->v[p].nlater; i++) if (j->v[p].later[i].gen > j->w.gen && j->v[p].later[i].c != j->w.c) return true;
    return false;
}
// May the same content be sealed on U alone? Only if nobody can ever tell anything else, whatever happens to U. unneeded: the answer is the same without U, and U has just been erased
static bool may_alone(const judge_t *j, int U, bool unneeded)
{
#ifndef WITHOUT_MAY_ALONE
    const int O = j->w.sole - 1;
    if (O == U) return true;                             // it counts alone already: that changes nothing
#ifndef WITHOUT_PROVEN
    if (WRITTEN_DOWN(j) && (shows(j, U) || proven(j, U))) return true;      // on a place that shows w, or that gives back its text: one that only looks blank may still have it
#else
    if (WRITTEN_DOWN(j)) return true;
#endif
    if (barred(j)) return false;
    if (j->known == 2) return true;
    // The only one that counts is full. Whatever came later would have been sealed there first, and it was not
    if (O >= 0) return shows(j, O) && !j->v[O].lost && !j->v[O].free;
    if (unneeded) return true;
    // What was sealed anywhere had been prepared on two places before. So it has left a trace on one of the two that show this one
    for (int p = 0; p < 3; p++) if (p != U && shows(j, p) && shows(j, U)) return true;
    return false;
#else
    (void)j; (void)U; (void)unneeded;
    return true;
#endif
}
static judge_t alone_on(judge_t j, int U, int fresh, int give, bool unneeded)
{
    if (!may_alone(&j, U, unneeded)) return j;
    ent_t e = next_of(&j);
    e.sole = (uint8_t)(U + 1);
    if (fresh >= 0) e.tries[fresh] = 0;
    if (give >= 0 && e.tries[give] < TRIES) e.tries[give]++;
    return commit(j, e, 1, fresh, give, true);
}
static judge_t once_more(int p, int at, const ent_t *e)      // the same bytes over themselves, and the seal. That changes nothing but cells that have only half taken it
{
    const bool ok = again(p, at, e) && seal(p, at);
#ifdef WITHOUT_GOING_ON
    if (!ok) dull[p] = true;
#endif
    (void)ok;
    return judge();
}

// ---- the only way to erase ----
// V has been given up by the entry in force. Erase it, and take it in again; the entry that does that closes the renewal: no tries are open. as_it_is: it is blank already, and there are no more erases for it
static bool announced(const judge_t *j, int V) { return open_(j, V) && j->w.given[V] == j->w.gen && (told[V] || (j->v[V].good && !j->v[V].gap)); }       // announced, and visibly not begun
static judge_t begin_anew(judge_t j, int V, bool as_it_is)
{
    told[V] = false;
    if ((!as_it_is && !erase(V)) || !blank(V)) { dull[V] = true; return judge(); }
    j.v[V] = (view_t){ .free = PG };
    const int a = (V + 1) % 3, b = (V + 2) % 3, O = j.w.sole - 1;
#ifndef WITHOUT_CLOSING
    if (O >= 0 ? j.v[O].free > 0 : j.v[a].free || j.v[b].free) { ent_t e = next_of(&j); e.tries[V] = 0; return commit(j, e, 1, V, -1, false); }
#endif
    if (O >= 0) return alone_on(j, V, V, O, false);              // the only one that counts has no page left: from now on it is this one, and the other one is next
    const ent_t w = j.w;
    if (!prepare(V, 0, &w) || !seal(V, 0)) dull[V] = true;
    return judge();
}
#ifndef WITHOUT_LONE
// The entry in force once more on U alone: nobody else has a page, and it must not be told by U alone (may_alone). So it does not say that it is enough, and settles nothing. But with U as the
// latest one of the others is not needed any more, and can be erased. Only if that is so, or it would use up pages for nothing. A gap in U is behind it then, and costs nothing any more. fresh: U is blank
// And only if the entry in force is shown by a place that has not failed just now: one that seems to have blank pages, and takes nothing there, may show an older state of itself
static judge_t lone(judge_t j, int U, bool fresh)
{
    ent_t e = next_of(&j);
    e.gen = next_gen(&j);
    if (fresh) e.given[U] = e.gen;
    judge_t x = j;
    bool helps = false, sure = false;
    for (int p = 0; p < 3; p++) sure |= shows(&j, p) && !dull[p];
    x.v[U] = (view_t){ .word = true, .good = true, .clean = true, .gap = j.v[U].gap, .free = 1, .first = e.gen, .w = e };
    weigh(&x);
    for (int p = 0; p < 3 && x.known; p++) helps |= p != U && can_go(&x, p, false);
    if (!helps || !sure) return j;
    const int at = fresh ? 0 : j.v[U].next;
    tried = e.gen;
    if (!prepare(U, at, &e) || !seal(U, at)) dull[U] = true;
    return judge();
}
#else
static judge_t lone(judge_t j, int U, bool fresh) { (void)U; (void)fresh; return j; }
#endif
// nobody has a page to say it. G >= 0: the new one counts alone, and G is next. Else it does so only if no second one takes the entry. unneeded: the answer is the same without V
static judge_t unsaid(judge_t j, int V, int G, bool unneeded)
{
    bool as_it_is = false;
#ifndef WITHOUT_COUNT
    if (worn_out(V)) { if (j.v[V].free < PG) return j; as_it_is = true; } else count(V);        // no erase for it just now. But if it is blank it needs none
#endif
    if ((!as_it_is && !erase(V)) || !blank(V)) { dull[V] = true; return judge(); }
    j.v[V] = (view_t){ .free = PG };
    if (G < 0) j = commit(j, next_of(&j), 1, V, V, false);
    if (G >= 0 || (j.known == 1 && !dull[V] && blank(V))) j = alone_on(j, V, V, G, unneeded);
    if (j.known != 1 || dull[V] || !blank(V)) return j;
    j.v[V] = (view_t){ .free = PG };
    return lone(j, V, true);
}
// Says that V is given up, then erases it. two: only V and O are in order, so from now on O counts alone
static judge_t renew(judge_t j, int V, bool two)
{
    const uint32_t before = j.w.gen;
    const int a = (V + 1) % 3, b = (V + 2) % 3, O = is_clean(&j, a) ? a : b;
    ent_t e = next_of(&j);
    if (!two && announced(&j, V) && is_clean(&j, a) && is_clean(&j, b)) return begin_anew(j, V, false);          // it was cut off after that: this counts for the erase that it has announced
    if (e.tries[V] < TRIES) e.tries[V]++;
    if (two) {
        e.sole = (uint8_t)(O + 1);
        if (j.v[V].free && j.v[O].free) j = commit(j, e, 1, -1, V, false);
        if (j.known == 2 && j.w.gen == before) j = alone_on(j, O, -1, V, false);
        if (j.w.sole != O + 1) return j;
    } else if (j.v[a].free && j.v[b].free) {
        j = commit(j, e, 1, -1, V, false);
#ifndef WITHOUT_ALONE
        // One of them shows the entry in force, but takes nothing any more. As long as nobody wants anything it stays like that, for the settings are on two places. But if the owner wants to change them, and there is no other
        // way, the other one says it alone. Else nothing could ever be saved again
        if (no_other_way && j.known == 2 && j.w.gen == before && !dull[V] && dull[a] != dull[b]) j = alone_on(j, dull[a] ? b : a, -1, V, false);
        else
#endif
        if (!is_clean(&j, a) || !is_clean(&j, b)) return j;
    } else if (j.v[a].free || j.v[b].free) j = alone_on(j, j.v[a].free ? a : b, -1, V, false);               // only one of the others has a page left: it says so alone
    else return is_clean(&j, a) && is_clean(&j, b) ? unsaid(j, V, a, true) : j;                              // none has one, but both are clean, whatever happens
    if (j.known != 2 || j.w.gen <= before || j.w.given[V] != j.w.gen) return j;
    told[V] = true;
    if (j.w.tries[V] >= TRIES) longer(V);
    return begin_anew(j, V, false);
}

// ---- one step to put things in order ----
// It was cut off between preparing and sealing: the same entry, with the content in force, is the very last thing on two places (or on the only one that counts), and nothing anywhere is later. Finishing it costs no page.
// (If anything had come after it, that would have been prepared on two places, and so on one of these.)
static bool cut_off(judge_t *j)
{
    const int O = j->w.sole - 1;
    if (O >= 0) {
        const view_t *v = &j->v[O]; const ent_t e = v->end;
        if (v->ends && !v->clean && e.sole == j->w.sole && e.c == j->w.c && e.gen >= j->w.gen) { *j = once_more(O, v->at, &e); return true; }
    }
    for (int U = 0; U < 3; U++) for (int X = 0; X < 3; X++) {
        if (U == X || !j->v[U].ends || !j->v[X].ends || !same(&j->v[U].end, &j->v[X].end)) continue;
        const ent_t e = j->v[U].end;
        if (e.c != j->w.c || e.gen < j->w.gen || j->v[3 - U - X].top > e.gen) continue;
        if (e.sole ? e.sole != U + 1 : O >= 0 && O != U) continue;                                      // U first: the one that counts
        if (O >= 0 && O != U && O != X) continue;
        const int two[2] = { U, X };
        bool go = true;
        for (int k = 0; k < 2; k++) go = go && (is_clean(j, two[k]) || again(two[k], j->v[two[k]].at, &e));
        for (int k = 0; k < 2; k++) go = go && (is_clean(j, two[k]) || seal(two[k], j->v[two[k]].at));
#ifdef WITHOUT_GOING_ON
        for (int k = 0; k < 2; k++) if (!go && !is_clean(j, two[k])) dull[two[k]] = true;
#endif
        *j = judge();
        return true;
    }
    return false;
}
static judge_t settle(judge_t j, bool start)
{
    const uint32_t before = next_gen(&j);
    if (cut_off(&j) && j.known != 1) return j;
    // Only two show it, and one of them (a) is at its last pages: then the entry that settles it announces the renewal of that one as well
    int a = -1, b = -1, n = 0;
    for (int p = 0; p < 3; p++) if (!j.v[p].silent && !dull[p] && whole(&j, p) && j.v[p].free && shows(&j, p)) { n++; if (a < 0 || j.v[p].free < j.v[a].free) { b = a; a = p; } else b = p; }
    if (n == 2 && j.v[a].free <= 2 && !j.w.sole && !spent(&j, a)) {
        ent_t e = next_of(&j);
        e.sole = (uint8_t)(b + 1); if (e.tries[a] < TRIES) e.tries[a]++;
        j = commit(j, e, 1, -1, a, false);
        if (j.known == 2 && j.w.sole == b + 1 && j.w.given[a] == j.w.gen) { told[a] = true; if (j.w.tries[a] >= TRIES) longer(a); return begin_anew(j, a, false); }
        if (j.known != 1) return j;
    }
#ifndef WITHOUT_AS_IT_IS
    // It announces that a place is given up, and its seal has stayed between 0 and 1: the same once more. Settled first and announced again it would cost two pages, and here there are only few left
    for (int p = 0; p < 3 && j.known == 1; p++) if (j.w.sole != p + 1 && j.w.tries[p] && j.w.given[p] == j.w.gen) {
        ent_t e = next_of(&j);
        e.sole = j.w.sole;
        j = commit(j, e, 1, -1, p, false);
        if (j.known != 1) return j;
    }
#endif
    j = commit(j, next_of(&j), 1, -1, -1, false);
    if (j.known == 1 && j.w.sole && !dull[j.w.sole - 1] && j.v[j.w.sole - 1].free) j = alone_on(j, j.w.sole - 1, -1, -1, false);
    for (int U = 0; U < 3 && j.known == 1; U++) if (!j.v[U].silent && !dull[U] && j.v[U].free && (whole(&j, U) || j.v[U].free == PG)) {        // no second one takes it
        int G = -1;
        for (int p = 0; p < 3; p++) if (p != U && shows(&j, p)) G = p;
        if (G >= 0 || WRITTEN_DOWN(&j)) j = alone_on(j, U, j.v[U].free == PG ? U : -1, G, false);
    }
    if (j.known != 1 || next_gen(&j) != before) return j;
    int V = -1;                                                  // no room, or no second place: one that is not needed is erased. But one that shows nothing good, and that nobody has given up, may only read badly: hands off then
    for (int p = 0; p < 3; p++) if (can_go(&j, p, start)) V = p;
#ifndef WITHOUT_SOONER
    if (V >= 0 && rest[V] > 8) rest[V] = 8;                      // as long as nobody is told the settings it is worth more tries than otherwise
#endif
    if (V >= 0) return unsaid(j, V, j.w.sole && j.w.sole != V + 1 && !j.v[j.w.sole - 1].free ? j.w.sole - 1 : -1, true);
    for (int U = 0; U < 3 && next_gen(&j) == before; U++) if (!j.v[U].silent && !dull[U] && j.v[U].free && whole(&j, U)) j = lone(j, U, false);
#ifndef WITHOUT_ROOM
    // Nobody has a page, and each of them seems to be needed: the one that is in force has lost something behind it. So the one that shows the oldest entry makes room. (If the power fails right then nobody knows the settings
    // any more. Without this it would stay like that for good.) Only if all three show something good: one that does not may only read badly just now, and may have the entry that all this is about
    if (j.known != 1 || next_gen(&j) != before) return j;
    int shown = 0;
    for (int p = 0; p < 3; p++) {
        if (j.v[p].silent || dull[p] || !j.v[p].good || (j.v[p].free && whole(&j, p))) return j;
        if (shows(&j, p)) shown++; else if (j.v[p].word && (V < 0 || j.v[p].w.gen < j.v[V].w.gen)) V = p;
    }
    if (shown && V >= 0) {
        if (rest[V] > 8) rest[V] = 8;
        making_room = true;
        j = unsaid(j, V, -1, false);
        making_room = false;
    }
#endif
    return j;
}
// Only O counts. Nothing else can be saved as long as that is so, and it is worth more tries than otherwise
static judge_t find_second(judge_t j, int O, bool start)
{
    const uint32_t before = next_gen(&j), was = j.w.gen;
    const int a = (O + 1) % 3, b = (O + 2) % 3;
    for (int k = 0; k < 2; k++) {
        const int p = k ? b : a;
        if (!whole(&j, p) || open_(&j, p) || dull[p] || !j.v[p].free) continue;
        j = j.v[O].free ? commit(j, next_of(&j), 1, -1, -1, false) : alone_on(j, p, -1, O, false);
        if (next_gen(&j) != before) return j;
    }
#ifndef WITHOUT_SURE
    if (dull[O]) return j;                                     // it seems to have blank pages, and took nothing there: it may show an older state of itself. And without it nothing can be taken in now, so an erase would be for nothing
#endif
    int V = j.w.given[a] > j.w.given[b] ? a : b;               // the one that was given up last comes first: with it this began
    for (int k = 0; k < 2; k++, V = a + b - V) {
        if (j.v[V].silent || dull[V]) continue;
#ifndef WITHOUT_HANDS_OFF
        // Nobody has given it up, and it shows nothing good: perhaps it only cannot be read just now. But as long as no second place is taken in nothing can be saved: so it waits for some starts only, and after many of them it has
        // its turn whatever it shows. (If all of it is zeros no answer ever comes)
        if (!open_(&j, V) && !j.v[V].good && !proven(&j, V)) {
            const bool enough = seen_bad[V] >= STARTS_LONG || (seen_bad[V] >= STARTS_BAD && gives_way(V));
            if (seen_bad[V] < STARTS_LONG) seen_bad[V] += start;
            if (!enough || dull[V]) continue;
        }
#else
        (void)start;
#endif
        const bool known = announced(&j, V);
        if (!known && j.v[O].free >= 2 && !spent(&j, V)) {
            j = alone_on(j, O, -1, V, false);
#ifndef WITHOUT_A_NEW_ONE
            if (j.w.gen <= was) return j;                        // it could not be written down: then nothing is erased, or it would be done again at every start, and counted nowhere
#endif
            if (j.known != 2 || j.w.given[V] != j.w.gen) return j;
            told[V] = true;
            if (j.w.tries[V] >= TRIES) longer(V);
#ifndef WITHOUT_COUNT
        } else if (!known && worn_out(V)) {
            if (j.v[V].free < PG) continue;
            return begin_anew(j, V, true);
        } else if (!known) {
            count(V);
#endif
        }
        return begin_anew(j, V, false);
    }
    return j;
}
static judge_t put_once(bool start, judge_t j)
{
    if (j.known == 1) return settle(j, start);
    if (j.known != 2) return j;
#ifndef WITHOUT_STALE
    // "Only I count" proves itself. Where that is the last word of a place, and another entry is in force (a later one, or one with the same number), it is written over before anything else is saved
    for (int p = 0; p < 3; p++) if (j.v[p].word && j.v[p].w.sole == p + 1 && !shows(&j, p) && !dull[p]) { if (!zeros(p)) dull[p] = true; return judge(); }
#endif
    if (j.w.sole) return find_second(j, j.w.sole - 1, start);
    int fullest = -1, odd = -1, begun = -1, n = 0;
    for (int p = 0; p < 3; p++) {
        if (!is_clean(&j, p)) { odd = p; continue; }
        n++;
        if (open_(&j, p)) begun = p; else seen_bad[p] = tired[p] = rest[p] = pause_[p] = 0;
        if (fullest < 0 || j.v[p].free < j.v[fullest].free) fullest = p;
    }
    if (n < 2) return j;
    const int room = j.v[fullest].free;
    for (int p = 0; p < 3; p++) if (is_clean(&j, p) && j.w.tries[p] && anew(&j, p) && room > (n == 3 ? 0 : LOW_TWO)) return commit(j, next_of(&j), 1, -1, -1, false);      // come to its end, and only this has not been said
    if (n == 3) {                                                // all in order: the fullest one that may still be tried; one that has had its tries, or has just failed, must not hold up the others
        int V = -1;
        for (int p = 0; p < 3; p++) if (j.v[p].free <= LOW && !spent(&j, p) && !dull[p] && (V < 0 || j.v[p].free < j.v[V].free)) V = p;
        if (V < 0 && begun >= 0 && !spent(&j, begun) && !dull[begun]) V = begun;
        return V >= 0 ? renew(j, V, false) : j;
    }
    // One is not as it should be. First what takes nothing away; then the two others must not run out of pages; then it is renewed
    const view_t *v = &j.v[odd];
    const bool works = !v->silent && !dull[odd];
    if (works && v->ends && same(&v->end, &j.w)) { j = once_more(odd, v->at, &j.w); if (is_clean(&j, odd) || j.known != 2) return j; }
    if (works && !open_(&j, odd) && v->good && v->free >= 2) {
        const int at = v->next;
        if (prepare(odd, at, &j.w)) seal(odd, at); else dull[odd] = true;
        j = judge();
        if (is_clean(&j, odd) || j.known != 2) return j;
    }
#ifndef WITHOUT_BARRED
    // One of the two others has no page left, and none may speak alone, because of something later in the third one that was prepared and never sealed. So that one goes, without a word: both others have what is in force
    if (works && !room && barred(&j)) return unsaid(j, odd, j.v[3 - odd - fullest].free ? -1 : 3 - odd - fullest, true);
#endif
    if (room <= LOW_TWO && (j.v[3 - odd - fullest].free || v->silent || dull[odd])) return renew(j, fullest, true);
    if (v->silent || dull[odd] || (!start && !no_other_way && room > LOW_TWO) || spent(&j, odd)) return j;
    // Hands off one that nobody has given up and that shows nothing good: perhaps it only reads badly. It has to look like that for some time, and then to prove that it can be read
    if (!open_(&j, odd) && !v->good) {
        if (!v->spoilt && seen_bad[odd] < STARTS_BAD) { seen_bad[odd] += !no_other_way; return j; }
        if (!answers(&j, odd, start, STARTS_LONG)) return j;
    }
    return renew(j, odd, false);
}
static judge_t put_right(bool start)                     // at the start, and before and after every saving
{
    memset(dull, 0, sizeof dull); memset(told, 0, sizeof told); making_room = false;
#ifdef WITHOUT_TRIED
    if (start) tried = 0;
#endif
#ifndef WITHOUT_LATER
    for (int p = 0; start && p < 3; p++) if (rest[p]) rest[p]--;
#endif
    judge_t j = judge();
    for (int k = 0; k < 8; k++) {
        const uint32_t before = next_gen(&j);
        const view_t was[3] = { j.v[0], j.v[1], j.v[2] };
        const int d = dull[0] + dull[1] + dull[2];
        const bool alone = j.known == 2 && j.w.sole;
        j = put_once(start, j);
        start &= alone;                                  // only one counted, and a second one was looked for: the third one has not had its turn yet
        if (next_gen(&j) == before && !memcmp(was, j.v, sizeof was) && d == dull[0] + dull[1] + dull[2]) break;      // (if only `dull` has changed, the next place gets its turn)
    }
    return j;
}
// Somebody has asked for it and it could not be done: INSIST, places that rest get their next try at once. And then LAST_WAY: one place shows what is in force and takes nothing any more, another one is out of order, and the
// third one has to be enough while that one is renewed
enum { USUAL, INSIST, LAST_WAY };
static judge_t save(uint16_t c, int how)
{
    if (how) memset(rest, 0, sizeof rest);
    no_other_way = how == LAST_WAY;
    judge_t j = put_right(false);
    no_other_way = false;
    if (j.known != 2 || j.w.sole) return j;
    ent_t e = next_of(&j);
    e.c = c;
    return commit(j, e, KEEP + 1, -1, -1, false);
}
