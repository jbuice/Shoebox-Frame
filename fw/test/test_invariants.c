// SPDX-License-Identifier: MIT
// Random lives of the photo store and of the rounds, with faults of the flash at any time, and an observer. He knows the rules (docs/DESIGN.md, section 1) and what can be seen: the answers,
// what is drawn, and the raw bytes of the flash. After a change that was not answered, or a drawing whose end may not have been recorded, two things can be true. So it keeps all worlds
// that are possible. Whatever it sees has to fit at least one of them, and the others are forgotten. Each failure names its seed; mutants.sh shows which mistakes are found here.
//   test_invariants lives FROM TO
// The store is built with -DRTC_DATA_ATTR=__attribute__((section("rtc"))), so that what it keeps over deep sleep can be taken away from it.
#include "simflash.h"
#include "../main/show_core.h"
#include <signal.h>
#include <stdarg.h>
#include <unistd.h>

extern uint8_t __start_rtc[], __stop_rtc[];
static store_t s, t;
static show_t w;
static show_keep_t kept;
static st_flash_t F;
static uint8_t buf[ST_FRAME_BYTES];
static uint32_t now;                             // milliseconds since the start
static uint64_t rtc;                             // microseconds, goes on in deep sleep
static void passes(uint32_t ms) { now += ms; rtc += ms * 1000ull; }
static uint32_t any(void) { return (uint32_t)rand() << 16 ^ (uint32_t)rand(); }
static bool one_in(int n) { return rand() % n == 0; }

// ---- the life ----
static int life, event;
static char kind;                                // c: power cuts and crashes. r: reading is disturbed, too. w: writing and erasing, and sectors wear out. a: all of it. h: also damage that stays
static bool in_use;                              // what the settings say: there has been a list
static bool hurt;                                // the list may be lost for good: it was damaged in several places, or "delete all" of a list that nobody could read has not come to its end
static int worn;                                 // index sectors that are worn out
static bool calm;                                // no new faults
static struct { long photos, deleted, orders, pictures, cuts, faults, asked, silent, lost, stuck, never, looks, blind, notices; } N;

__attribute__((noreturn, format(printf, 1, 2))) static void broken(const char *f, ...)
{
    va_list a;
    printf("BROKEN seed %d%c event %d: ", life, kind, event);
    va_start(a, f);
    vprintf(f, a);
    puts("");
    exit(1);
}
static void gives_up(int sig) { (void)sig; char b[80]; const int n = snprintf(b, sizeof b, "BROKEN seed %d%c event %d: a check inside the program\n", life, kind, event); _exit(write(1, b, (size_t)n) == n ? 1 : 2); }
const char *__asan_default_options(void) { return "abort_on_error=1"; }
const char *__ubsan_default_options(void) { return "abort_on_error=1"; }
static const char *say(const char *f, ...)
{
    static char b[4][160];
    static int k;
    va_list a;
    va_start(a, f);
    vsnprintf(b[k = (k + 1) % 4], sizeof b[0], f, a);
    va_end(a);
    return b[k];
}

// ---- the observer: possible worlds ----
enum { PHOTOS = 1000, WORLDS = 400, PAGE = 0xFFFF, NOTICE = 0xFFFE, WELCOME = 0xFFFD, INFO = 0xFFFC, ANYBODY = 0xFFFB, LAST = 0xFFFA, NOBODY = 0xFFF9 };
static struct { uint32_t id; bool ill; } photo[PHOTOS];       // all that were ever sent, by their number; the seed of the picture is one more. id 0: nobody has been told yet
static int sent;
typedef struct { uint16_t no; uint8_t had, loose; } seat_t;    // had: its turn in this round. loose: its place in this round is not known, for it came or could not be read meanwhile
typedef struct {
    uint16_t n, last, screen, before;            // photos; the one drawn last; what is on the screen, as far as the frame can know it, and was there before the last drawing. PAGE: something else
    uint8_t mixed, sorted, opens, unsaid, late;  // rounds are mixed; the running one comes in the order of the list; the photo that is being drawn begins a new one; the end of a drawing is not
                                                 // recorded, and nobody knows it any more; it will be, but not before the change that is just being made
    seat_t p[SLOTS];                             // in the order of the list
} world_t;
static world_t W[WORLDS];
static int worlds;
static int who, n_order;                         // what the functions about worlds are asked for
static uint16_t order[SLOTS + 1];
static bool on;

static int seat(const world_t *x, int no) { for (int i = 0; i < x->n; i++) if (x->p[i].no == no) return i; return -1; }
static bool is_in_all(int no) { for (int i = 0; i < worlds; i++) if (seat(&W[i], no) < 0) return false; return true; }
static bool may_be_there(int no) { for (int i = 0; i < worlds; i++) if (seat(&W[i], no) >= 0) return true; return false; }
static int open_seat(const world_t *x) { for (int i = 0; i < x->n; i++) if (!x->p[i].had) return i; return -1; }
static void keep(const world_t *x)
{
    for (int i = 0; i < worlds; i++) if (!memcmp(&W[i], x, sizeof *x)) return;
    assert(worlds < WORLDS);
    W[worlds++] = *x;
}
// Something happens: in every world f, or, if it is not known which of the two it was, f or g
static void happens(void (*f)(world_t *), void (*g)(world_t *))
{
    static world_t old[WORLDS];
    const int m = worlds;
    memcpy(old, W, (size_t)m * sizeof *W);
    worlds = 0;
    for (int i = 0; i < m; i++) for (int k = 0; k < 2; k++) { world_t x = old[i]; if (k && !g) continue; (k ? g : f)(&x); keep(&x); }
}
// Something is seen: only the worlds stay in which it can be. rule: NULL = it can, otherwise why not
static void fits(const char *(*rule)(world_t *), const char *what)
{
    const int m = worlds;
    char seen[160], why[160] = "";
    snprintf(seen, sizeof seen, "%s", what);     // say() has only four places
    worlds = 0;
    for (int i = 0; i < m; i++) { world_t x = W[i]; const char *no = rule(&x); if (!no) keep(&x); else if (!*why) snprintf(why, sizeof why, "%s", no); }
    if (!worlds) broken("%s, but %s", seen, why);
}

static void w_same(world_t *x) { (void)x; }
static void w_add(world_t *x) { x->p[x->n++] = (seat_t){ .no = (uint16_t)who, .loose = x->mixed }; }
static void w_delete(world_t *x)
{
    int i = seat(x, who);
    if (i < 0) return;
    memmove(&x->p[i], &x->p[i + 1], (size_t)(x->n - i - 1) * sizeof x->p[0]);
    x->p[--x->n] = (seat_t){ 0 };
    if (x->screen == who) x->screen = PAGE;
}
static void w_clear(world_t *x) { memset(x->p, 0, sizeof x->p); x->n = 0; x->screen = PAGE; }
static void w_late(world_t *x) { x->late = 1; }
static void w_in_time(world_t *x) { x->late = 0; }
// The photos that are named come first. A new round begins in this order, and a first photo that is on the screen has had its turn. If the end of the last drawing could not be written down
// before, it is the same as if the order had come while that was going on: what was there before counts, and so does what has been drawn
static void w_order(world_t *x)
{
    seat_t p[SLOTS] = { 0 };
    const uint16_t there = x->late ? x->before : x->screen;
    int k = 0;
    for (int i = 0; i < n_order; i++) if (seat(x, order[i]) >= 0) p[k++].no = order[i];
    for (int i = 0; i < x->n; i++) { bool named = false; for (int j = 0; j < n_order; j++) named |= order[j] == x->p[i].no; if (!named) p[k++].no = x->p[i].no; }
    memcpy(x->p, p, sizeof p);
    if (k && there == p[0].no) x->p[0].had = 1;
    if (x->late && (k = seat(x, x->screen)) >= 0) x->p[k].had = 1;
    x->sorted = 1;
    x->opens = 0;
}
static void w_mix(world_t *x)
{
    x->mixed = on;
    x->sorted = !on;
    for (int i = 0; i < x->n && !on; i++) if (x->p[i].loose == 1) x->p[i].loose = 0;
}
static void w_drawn(world_t *x)                  // a photo is on the screen: that was its turn
{
    int i = seat(x, who);
    if (x->opens) {
        for (int k = 0; k < x->n; k++) x->p[k].had = x->p[k].loose = 0;
        x->sorted = !x->mixed;
        if (x->n > 1 && x->p[0].no == x->last) x->p[0].loose = 2;                  // in order, this round ends with the photo of before
        x->opens = 0;
    }
    if (i >= 0) x->p[i].had = 1;
    x->last = (uint16_t)who;
    x->before = x->screen;
    x->screen = i >= 0 ? (uint16_t)who : PAGE;
}
static void w_unsaid(world_t *x) { x->unsaid = 1; x->screen = PAGE; x->opens = 0; }           // it was drawn, but the frame does not know that when it starts again after a power failure
enum { BY_NAME = 2 };
static void w_named(world_t *x) { x->opens = BY_NAME; }                                         // it comes because somebody has asked for it, and not because it is its turn
static void w_said(world_t *x) { x->unsaid = 0; }
static void w_mess(world_t *x) { x->before = x->screen; x->screen = PAGE; x->opens = 0; }                            // a page, or a drawing that did not come to its end
static void w_loose(world_t *x) { int i = seat(x, who); if (i >= 0) x->p[i].loose = 1; }

static const char *is_said(world_t *x) { return x->unsaid ? "its end is not recorded" : NULL; }
static const char *is_list(world_t *x)
{
    for (int i = 0; i < x->n && i < n_order; i++) if (x->p[i].no != order[i]) return say("photo %d should be there in place %d, and not photo %d", x->p[i].no, i, order[i]);
    return x->n == n_order ? NULL : say("%d photos should be there", x->n);
}
static const char *is_turns(world_t *x) { int k = 0; for (int i = 0; i < x->n; i++) k += x->p[i].had; return k == n_order ? NULL : say("%d have had their turn", k); }
static const char *is_there(world_t *x) { return seat(x, who) >= 0 ? NULL : "it was deleted, or has never been stored"; }
static const char *is_away(world_t *x) { return seat(x, who) < 0 ? NULL : "it has been stored"; }
static const char *is_empty(world_t *x) { return x->n ? say("there are %d photos", x->n) : NULL; }

// Can this photo be read? Something else in the flash may be disturbed. hidden: not, at any time since this search began
static bool hidden[PHOTOS];
static bool disturbed(void) { return (sim_bad.kind && sim_bad.kind < BAD_REFUSED) || sim_gone >= 0; }
static bool clear_view(int no)
{
    if (photo[no].ill) return false;
    if (sim_gone >= 0 || (disturbed() && sim_bad.from < ST_INDEX_BYTES)) return false;
    for (int i = 0; i < SLOTS; i++) if (slot_holds(i, (uint32_t)no + 1)) { uint32_t at = ST_INDEX_BYTES + (uint32_t)i * ST_SLOT_BYTES; return !disturbed() || sim_bad.from >= at + ST_SLOT_BYTES || sim_bad.to <= at; }
    return false;
}
static bool on_info;                             // that page is on the screen
static int presses;                              // since the last drawing began: several look so many photos ahead, and the ones before stay in line
static int asked_for = NOBODY;                   // by name, or the one before (ANYBODY), or the one of before a page (LAST): it may come at any time
// What was to be drawn since a drawing has come to its end, and whether somebody has asked for it. The last one that is recorded in the flash is drawn again after a start, also if something else
// was asked for since that could not be recorded
static struct { int who; bool named, again; } begun[40];
static int n_begun;
static bool named, again, skips;                 // the one that begins now: was asked for by name, or is the one of before the page; the ones before it in the order stay in line

static const char *may_begin(world_t *x)
{
    const int i = seat(x, who), first = open_seat(x);
    if (i < 0) return "it was deleted, or has never been stored";
    if (x->opens == BY_NAME) { x->opens = 0; return named || x->last == who ? NULL : "it is not the one of before the page"; }
    const bool fresh = x->p[i].had;
    if (fresh && first >= 0) return say("it has had its turn in this round, and photo %d has not", x->p[first].no);
    if (fresh && x->n > 1 && x->last == who) return "a new round begins with the photo of before";
    for (int k = 0; k < i && !skips; k++) {
        const seat_t *q = &x->p[k];
        if (fresh ? x->mixed || q->no == x->last || hidden[q->no] : !x->sorted || x->p[i].loose || q->had || q->loose || q->no == x->screen) continue;
        return say("photo %d comes before it in this order", q->no);
    }
    x->opens = fresh;
    return NULL;
}
static const char *nobody_can(world_t *x)        // nothing is drawn, or only the page that says why: none of the photos that may come now can be read
{
    const bool all = open_seat(x) < 0;
    for (int i = 0; i < x->n; i++) {
        const int no = x->p[i].no;
        if (no == x->screen || (all ? x->n > 1 && no == x->last : x->p[i].had) || hidden[no]) continue;
        return say("photo %d can come", no);
    }
    return NULL;
}
static const char *somebody_is_due(world_t *x)
{
    const char *no = nobody_can(x);
    return no ? no : x->n && (x->n > 1 || x->screen != x->p[0].no) ? NULL : "no photo is due";
}

// ---- the frame: what store.c, main.c and commands.c do ----
static bool host = true;                         // a computer is there
static bool planned, wanted, back;               // the timer wants another photo; somebody does; the last drawing before the start has been looked at
static bool mixed;                               // the setting
static st_cut_t why;
static st_err_t last;

static bool works(void) { return s.ready && !s.suspect; }
// store_keep_number: the settings remember from which number on a list counts. Only in some of the lives: in all others the list alone has to say which one is the newest
static bool remembers;
static uint32_t noted;                           // 0 = they know nothing
static void notes(bool asked)
{
    if (!remembers || dead || !works() || !(asked || st_begun_since(&s, noted)) || s.index_seq <= noted) return;
    noted = s.index_seq;
    if (F.at_least < noted) F.at_least = noted;
}
static void look(void)
{
    bool was = false;                            // the fault may end just here
    last = ST_ERR_FLASH;
    F.none_yet = !in_use;
    for (int i = 0; i < 3 && last && !dead; i++) { was = disturbed(); last = st_mount(&s, &F); }
    if (last == ST_ERR_NEW && in_use) broken("it is said that there has never been a list");
    if (last == ST_ERR_LOST && !hurt && !was && !dead) broken("the list is lost, although nothing has ever been damaged so much");
}
static void start(st_cut_t cause)
{
    budget = -1;
    dead = sim_hang = false;                     // (cells that hang stay as they are)
    if (cause == CUT_POWER) { rtc = 0; memset(&kept, 0, sizeof kept); memset(__start_rtc, 0, (size_t)(__stop_rtc - __start_rtc)); }
    asked_for = NOBODY;                          // what was only asked for is forgotten
    now = 0; why = cause; presses = 0;
    back = wanted = false;
    show_init(&w, &s);
    show_kept(&w, &kept);
    look();
}
static void power_fails(void)
{
    N.cuts++;
    if (w.running && !w.over) happens(w_mess, NULL);
    happens(w_said, NULL);                       // whichever it is
    start(CUT_POWER);
}
static bool settles(void)                        // store_settle: before anything is answered
{
    for (int i = 0; i < 2 && !dead; i++) { if (!works()) look(); if (!works() || st_settled(&s)) break; st_settle(&s); }
    return works() && !dead;
}
static void records(void)                        // the end of a drawing counts when it is written down
{
    if (!w.running || !w.over || dead) return;
    if (show_record(&w, now, host) && !dead) { fits(is_said, "the end of a drawing is recorded"); if (w.ok) n_begun = 0; show_keep(&w, &kept); }
}

static int whose(store_t *x, uint32_t id)        // the number of the photo that has this id
{
    st_meta_t m;
    int no;
    for (int i = sent; i--;) if (photo[i].id == id) return i;
    // the upload was not answered, so nobody has been told its id. Its title says which one it is, and while that cannot be read, what is really in its place
    if (st_meta(x, id, &m)) {
        for (int i = sent; i--;) if (!photo[i].id && !clear_view(i) && slot_holds(x->order[st_index_of(x, id)], (uint32_t)i + 1)) return i;
        broken("the title of the photo with id %u cannot be read", id);
    }
    if (sscanf(m.title, "photo %d", &no) != 1 || --no < 0 || no >= sent) broken("a photo with id %u and title %s, which nobody has sent", id, m.title);
    if (photo[no].id) broken("photo %d is there with id %u, and also with id %u", no, photo[no].id, id);
    if (x == &s) photo[no].id = id;
    return no;
}
static void listed(store_t *x) { n_order = 0; for (int i = 0; i < x->count; i++) order[n_order++] = (uint16_t)whose(x, st_id_at(x, i)); order[n_order] = 0; }

// A computer asks for the list, the state of the round and all photos. false: no answer
static bool asks(void)
{
    records();
    if (dead || !settles()) { N.silent++; return false; }
    N.asked++;
    listed(&s);
    fits(is_list, say("%d photos are in the list", n_order));
    for (int i = 0; i < s.count; i++) {
        const int no = order[i];
        st_err_t e = ST_ERR_FLASH;
        bool clear = false;
        for (int k = 0; k < 3 && e; k++) { clear = clear_view(no); e = st_read_checked(&s, st_id_at(&s, i), buf); }
        if (!e && memcmp(buf, frame((uint32_t)no + 1), ST_FRAME_BYTES)) broken("photo %d is read as another picture", no);
        if (e && clear) broken("photo %d is in the list and cannot be read", no);
    }
    if (w.running && w.over) return true;
    n_order = s.anew ? s.was_seen : s.seen;
    fits(is_turns, say("the frame says that %d photos have had their turn", n_order));
    return true;
}

static void change(st_err_t e, void (*f)(world_t *))       // what the computer is told about it
{
    happens(f, e || dead ? w_same : NULL);
    if (dead) return;
    show_settle(&w);
}
static void sends(int no)                        // a photo, perhaps for the second time: then the frame says if it is there already
{
    st_meta_t m = meta((uint32_t)no + 1);
    const uint32_t crc = crc32_update(0, frame((uint32_t)no + 1), ST_FRAME_BYTES);
    st_err_t e;
    m.tx = (uint16_t)(no + 1);
    uint32_t id = st_find_upload(&s, m.tx, crc, m.added, &e);
    who = no;
    if (dead || (e && !id)) return;
    if (id) { fits(is_there, say("the frame says that it has photo %d", no)); if (whose(&s, id) != no) broken("photo %d is there with the id of another one", no); return; }
    fits(is_away, say("the frame says that it does not have photo %d", no));
    if (!st_free(&s)) return;
    st_upload_begins(&s);
    e = st_add(&s, &m, frame((uint32_t)no + 1), &id);
    s.begun = 0;
    if (!e && !dead) {
        for (int i = 0; i < sent; i++) if (photo[i].id == id) broken("photo %d gets the id %u, which photo %d has had", no, id, i);
        photo[no].id = id;
        N.photos++;
    }
    change(e, w_add);
}
static void deletes(int no)
{
    who = no;
    st_err_t e = st_delete(&s, photo[no].id);
    N.deleted += !e;
    change(e, w_delete);
}
static bool is_whole(int sector)                 // the record of the list in it
{
    uint32_t crc;
    memcpy(&crc, mem + sector * ST_SECTOR + 4040, sizeof crc);
    return crc32_update(0, mem + sector * ST_SECTOR, 4040) == crc;
}
static bool clears(void)                         // "delete all": the only change that is possible also if nobody knows the list
{
    const bool known = settles();
    if (dead) return false;
    F.none_yet = !in_use;
    st_err_t e = known ? st_clear(&s) : st_start_over(&s, &F);
    change(e, w_clear);
    if (dead || e) { hurt = true; return false; }
    if (event % 5) notes(true);                  // the settings may not take it just then, and the next loop makes it good
    hurt = false;                                // but if both sectors of a pair are damaged, that stays so until the next start or until it is its turn
    for (int p = 0; p < 8; p++) hurt |= !(s.bad >> p & 1) && !is_whole(2 * p) && !is_whole(2 * p + 1);
    in_use = true;
    return true;
}
static void sorts(void)                          // all photos in a new order, or only some, which come first
{
    uint32_t ids[SLOTS];
    listed(&s);
    for (int i = n_order - 1; i > 0; i--) { int k = rand() % (i + 1); uint16_t x = order[i]; order[i] = order[k]; order[k] = x; }
    if (n_order > 2 && one_in(4)) n_order = 1 + rand() % (n_order - 1);
    for (int i = 0; i < n_order; i++) ids[i] = photo[order[i]].id;
    if (w.running && w.over) happens(w_same, w_late);
    st_err_t e = st_reorder(&s, ids, (uint32_t)n_order);
    presses = 0;
    N.orders += !e;
    change(e, w_order);
    happens(w_in_time, NULL);
}
static void cuts(void) { if (!calm && one_in(12)) { budget = rand() % (one_in(2) ? 45000 : 9000); sim_hang = one_in(2); } }
static int unanswered = -1;                      // this upload
static void visits(void)                         // a computer: it asks, and may want one change
{
    if (!asks()) { if (last == ST_ERR_LOST && !dead && one_in(4)) { N.lost++; clears(); } return; }
    if (!in_use) return;                         // no photo is taken before the settings know that there is a list
    cuts();
    if (unanswered >= 0 && !one_in(4)) { sends(unanswered); if (!dead && works()) unanswered = -1; return; }
    if (sent && one_in(12)) { const int again = rand() % sent; if (is_in_all(again)) sends(again); return; }                  // its sender has never seen the answer
    const int what = rand() % 100;
    int no = s.count ? whose(&s, st_id_at(&s, rand() % s.count)) : -1;
    if (what < 40 && s.count < SLOTS - 1 && sent < PHOTOS) { unanswered = sent; sends(sent++); if (!dead && works()) unanswered = -1; }
    else if (what < 60 && s.count) deletes(no);
    else if (what < 63) clears();
    else if (what < 80 && s.count) sorts();
    else if (what < 84) mixed = !mixed;
    else if (what < 90 && s.count) { show_photo(&w, photo[no].id); asked_for = no; wanted = true; }
    else if (what < 94 && s.count) { show_back(&w); asked_for = ANYBODY; wanted = true; }
    else if (what < 97) { show_info(&w); asked_for = INFO; wanted = true; }
    else F.at_least = s.index_seq;               // an update: the installer notes how new the list is
    if (budget >= 0 && !dead) { budget = -1; sim_hang = false; }
}
static void press(int n)
{
    if (!st_is_photo(s.glass.shown)) n = 1;
    if (s.ready && s.count) {
        asked_for = on_info && !w.running && asked_for == NOBODY ? LAST : NOBODY;          // from the info page back to the photo
        presses += n;
    }
    while (n--) show_next(&w, true);
    wanted = true;
}

static int pairs_out(void) { int n = 0; for (int p = 0; p < 8; p++) n += s.bad >> p & 1; return n; }
static void narrows(void)                        // most pairs of the list are out of use since long ago, because of failures that have passed
{
    uint8_t stay = 0;
    for (int n = 2 + rand() % 3; n;) { const uint8_t p = (uint8_t)(1 << rand() % 8); n -= !(stay & p); stay |= p; }
    for (int p = 0; p < 8; p++) {
        if (stay >> p & 1 || pairs_out() == 6) continue;               // some may be out of use already, through trouble that is there just now. Two always stay
        sim_worn[2 * p] = WORN_DEAD;
        for (int i = 0; !(s.bad >> p & 1); i++) {
            if (i == 40) broken("a sector takes nothing any more, and its pair is never left out");
            if (st_set_shuffle(&s, !s.shuffle)) assert(!st_mount(&s, &F));
        }
        sim_worn[2 * p] = WORN_NOT;
    }
    if (s.shuffle != mixed) assert(!st_set_shuffle(&s, mixed));
}
static void trouble(void)                        // something in the flash goes wrong from now on, for a while
{
    static const int IN[] = { 1, 1, 1, 2, 10 };
    const bool reading = kind == 'r' || (kind != 'w' && one_in(2));
    if (calm || kind == 'c') return;
    N.faults++;
    memset(&sim_bad, 0, sizeof sim_bad);
    sim_bad.kind = (uint8_t)(reading ? BAD_BLANK + rand() % 5 : BAD_REFUSED + rand() % 3);
    sim_bad.in = IN[rand() % 5];
    sim_bad.times = one_in(3) ? 0 : 1 + rand() % (one_in(2) ? 4 : 80);
    const uint32_t slot = ST_INDEX_BYTES + (uint32_t)(rand() % SLOTS) * ST_SLOT_BYTES;
    switch (rand() % 8) {
    case 0: sim_bad.to = SIZE; break;
    case 1: sim_bad.from = slot; sim_bad.to = slot + ST_SLOT_BYTES; break;
    case 2: sim_bad.from = slot + ST_HDR_OFF; sim_bad.to = slot + ST_SLOT_BYTES; break;
    default: sim_bad.to = ST_INDEX_BYTES; sim_bad.set = one_in(3) ? 0 : (uint32_t)(rand() & rand()) & 0xFFFF; break;
    case 3: sim_bad.to = ST_INDEX_BYTES; for (int i = 0; i < ST_INDEX_SECTORS; i++) if (!(s.bad >> i / 2 & 1) && !one_in(9)) sim_bad.set |= 1u << i;       // just those that are in use
    }
    if (in_use && pairs_out() > 2 && one_in(6)) clears();
}
static void wears(void)                          // for good
{
    int x = one_in(3) ? ST_INDEX_SECTORS + rand() % (2 * ST_SLOT_BYTES / ST_SECTOR) : rand() % ST_INDEX_SECTORS;       // of the photos' places only the first two
    if (calm || strchr("cr", kind) || sim_worn[x] || (x < ST_INDEX_SECTORS && (worn > 2 || sim_worn[x ^ 1]))) return;
    sim_worn[x] = (uint8_t)(WORN_ERASE + rand() % (WORN_KINDS - WORN_ERASE));
    worn += x < ST_INDEX_SECTORS;
}
static void damages(int sectors)                 // of the list, for good
{
    while (sectors--) {
        uint8_t *p = mem + rand() % ST_INDEX_SECTORS * ST_SECTOR;
        const int how = rand() % 4;
        if (!how) p[rand() % 4044] ^= (uint8_t)(1 << rand() % 8);
        else for (int i = 0; i < ST_SECTOR; i++) p[i] = how == 1 ? 0xFF : how == 2 ? 0 : (uint8_t)rand();
    }
}
static void spoils(void)                         // a photo, for good
{
    int i = rand() % SLOTS;
    for (int no = 0; no < sent && !calm && kind != 'c'; no++) if (photo[no].id && slot_holds(i, (uint32_t)no + 1)) { mem[ST_INDEX_BYTES + i * ST_SLOT_BYTES + (one_in(3) ? ST_HDR_OFF + rand() % 40 : rand() % ST_FRAME_BYTES)] ^= 16; photo[no].ill = true; return; }
}

static void draws(uint32_t id, st_how_t how)     // the panel needs 18 seconds. Until then a lot can happen
{
    who = id == SHOWN_NOTICE ? NOTICE : id == SHOWN_WELCOME ? WELCOME : id == SHOWN_INFO ? INFO : whose(&s, id);
    if (who < NOBODY && memcmp(buf, frame((uint32_t)who + 1), ST_FRAME_BYTES)) broken("another picture is drawn for photo %d", who);
    const int was = who;
    named = asked_for == who || (asked_for == ANYBODY && who < NOBODY);
    again = asked_for == LAST;
    skips = presses > 1;
    int at = 0;
    while (at < n_begun && begun[at].who != who) at++;
    if (at < n_begun) { skips = true; named |= begun[at].named; again |= begun[at].again; }
    const bool begins = show_begin(&w, id, how, now, host) && !dead;
    if (begins) at = n_begun = 0;
    if (at == n_begun) assert(++n_begun <= (int)(sizeof begun / sizeof *begun));
    begun[at].who = who; begun[at].named = named; begun[at].again = again;
    if (!begins) { happens(w_same, w_mess); return; }                  // nothing is drawn. But the record may be there, and then the next start does not know the screen
    if (who < NOBODY) { if (named || again) happens(w_same, w_named); fits(may_begin, say("photo %d is drawn", who)); }
    else if (who == NOTICE) { fits(somebody_is_due, "the frame says that a photo cannot be read"); N.notices++; }
    else if (who == WELCOME) fits(is_empty, "the welcome page is drawn");
    else if (!named) broken("nobody has asked for the info page");
    wanted = planned = on_info = false;
    asked_for = NOBODY;
    presses = 0;
    show_keep(&w, &kept);
    if (!calm && host && one_in(5)) { passes(6000); visits(); if (dead) return; }
    const int mishap = calm ? 9 : rand() % 40;
    if (mishap == 0) { power_fails(); return; }
    if (mishap == 1) { happens(w_mess, NULL); start(CUT_CRASH); return; }
    passes(18000);
    show_ended(&w, mishap > 2);
    show_keep(&w, &kept);
    who = was;
    if (mishap <= 2) happens(w_mess, w_unsaid);
    else { happens(who < NOBODY ? w_drawn : w_mess, w_unsaid); on_info = who == INFO; N.pictures += who < NOBODY; }
    if (!calm && one_in(25)) power_fails();
    else if (one_in(25)) trouble();
}
static void loop(void)                           // main.c, until there is nothing to do, or only later
{
    for (int k = 0; k < 40; k++) {
        if (dead) { power_fails(); continue; }
        show_keep(&w, &kept);
        if (!works()) { passes(5001); look(); if (dead) continue; }
        if (!in_use && (works() || (last == ST_ERR_NEW && !st_begin(&s, &F))) && !dead) in_use = !one_in(4);        // the settings may not take it
        if (dead) continue;
        if (!works()) return;
        if (event % 3) notes(false);
        if (!back) { if (!w.running && s.glass.draw == DRAW_RUNNING && st_draw_cut(&s, why)) continue; show_settle(&w); back = true; }
        if (s.shuffle != mixed) { on = mixed; st_err_t e = st_set_shuffle(&s, mixed); happens(w_mix, e || dead ? w_same : NULL); if (dead || !works()) continue; }
        records();
        if (dead || !works()) continue;
        if (w.running) return;                   // its end cannot be recorded now
        if (planned && w.rq == RQ_NONE) { show_next(&w, false); if (w.rq == RQ_NONE) planned = false; }
        if (w.rq == RQ_NONE) wanted = false;
        if (!wanted && show_gave_up(&w)) break;
        show_settle(&w);
        if (!host && w.failures >= SHOW_TRIES) break;
        if (!show_time(&w, now, rtc) || w.rq == RQ_NONE) break;
        uint32_t id;
        st_how_t how;
        const bool asked = wanted && w.rq == RQ_NEXT;
        if (!w.looking) memset(hidden, 0, sizeof hidden);
        for (int i = 0; i < sent; i++) if (may_be_there(i) && !clear_view(i)) { hidden[i] = true; who = i; happens(w_loose, NULL); }
        pick_t p = show_pick(&w, buf, &id, &how);
        if (dead) continue;
        if (p == PICK_DRAW) { draws(id, how); continue; }
        if (p == PICK_WAIT) continue;
        if (!works()) continue;
        if (asked || p == PICK_LATER) fits(p == PICK_LATER ? somebody_is_due : nobody_can, "no other photo comes");
        planned = p == PICK_LATER;
        wanted = false;
        presses = 0;
        asked_for = NOBODY;
        if (p == PICK_LATER) { show_later(&w, now, host); if (dead) continue; return; }
    }
    if (!calm) cuts();
    for (int n = rand() % 4; n-- && !dead && works() && st_has_work(&s);) st_scrub_step(&s);
    if (dead) power_fails();
    budget = -1;
    sim_hang = false;
}
static void sleeps(void)
{
    if (w.running && !w.over) return;
    if (works()) st_checkpoint(&s);
    show_keep(&w, &kept);
    passes(one_in(2) ? 5000 : (uint32_t)rand() % 7200000);
    start(CUT_RESTART);
}

// ---- without the frame knowing it: what would a start find now? And if any sectors of the list read as something else for the moment? Never a list that is not one of the possible ones ----
static void aside(void)
{
    static uint8_t rtc_was[64];
    const size_t n = (size_t)(__stop_rtc - __start_rtc);
    const uint32_t newest = s.index_seq;
    assert(n <= sizeof rtc_was);
    if (dead) return;
    memcpy(rtc_was, __start_rtc, n);
    __typeof__(sim_bad) was = sim_bad;
    const long gone = sim_gone;
    for (int k = 0; k < 4; k++) {
        memset(&sim_bad, 0, sizeof sim_bad);
        sim_gone = -1;
        if (k) {
            sim_bad.kind = (uint8_t)(one_in(2) ? BAD_BLANK : BAD_BLANK + rand() % 5);
            sim_bad.to = ST_INDEX_BYTES;
            if (k == 1) { int reach = 1 + rand() % 8; for (int i = 0; i < ST_INDEX_SECTORS; i++) { uint32_t g; memcpy(&g, mem + i * ST_SECTOR + 4, sizeof g); if (g + (uint32_t)reach > newest) sim_bad.set |= 1u << i; } }
            else sim_bad.set = k == 2 && one_in(8) ? 0xFFFF : (uint32_t)(k == 2 ? rand() : rand() & rand()) & 0xFFFF;
            if (!sim_bad.set) continue;
            N.blind++;
        }
        const uint32_t set = sim_bad.set;
        F.none_yet = !in_use;
        st_err_t e = st_mount(&t, &F);
        if (!e) {
            static world_t all[WORLDS];
            const int bad = sim_bad.kind, m = worlds;
            memcpy(all, W, sizeof all);
            sim_bad.kind = BAD_NOT;
            listed(&t);
            fits(is_list, k ? say("with sectors %04x of the list disturbed (%d) a start would find %d photos", set, bad, n_order) : say("a start would find %d photos", n_order));
            memcpy(W, all, sizeof all);
            worlds = m;
        } else if (e == ST_ERR_NEW && in_use) broken("with sectors %04x of the list disturbed a start would say that there has never been one", set);
        else if (!k && !hurt && !(e == ST_ERR_NEW && !in_use)) broken("a start without any disturbance would say %d", e);
        N.looks += !k;
    }
    sim_bad = was;
    sim_gone = gone;
    memcpy(__start_rtc, rtc_was, n);
}

// ---- all faults are over, but for what is worn out or damaged ----
// Sectors that are broken for good can keep a list of before the last "delete all". With two such pairs the frame may refuse for ever to say that everything is deleted: that is a limit of the
// design (DESIGN.md, section 10), and the end of this life. With only one of them it has to work
static bool over;
static int keep_an_old_list(void)
{
    uint32_t newest = 0, x[2];
    int pairs = 0;
    for (int i = 0; i < ST_INDEX_SECTORS; i++) { memcpy(x, mem + i * ST_SECTOR, sizeof x); if (!sim_worn[i] && x[0] == 0x34495050 && x[1] > newest) newest = x[1]; }
    for (int i = 0, last = -1; i < ST_INDEX_SECTORS; i++) { memcpy(x, mem + i * ST_SECTOR, sizeof x); if (sim_worn[i] && x[0] == 0x34495050 && x[1] < newest && i / 2 != last) { pairs++; last = i / 2; } }
    return pairs;
}
static void deletes_everything(void)             // the way out if the list is lost, or takes no change any more
{
    for (int k = 0; k < 6; k++) {                // a byte that stays 0 fits one number in 256: then this change gets in, and the next one does not
        if (!clears()) continue;
        loop();
        if (asks()) return;
    }
    if (keep_an_old_list() < 2) broken("not even deleting everything helps: %d", last);
    over = true;
    N.never++;
}
static void quiet(void)
{
    memset(&sim_bad, 0, sizeof sim_bad);
    sim_gone = -1;
    calm = host = true;
    for (int k = 0; k < 5; k++) { passes(900001); loop(); }
    if (!asks()) {
        if (!hurt && !worn) broken("no answer, although nothing is wrong any more: %d", last);
        N.lost++;
        deletes_everything();
        if (over) return;
    }
    if (unanswered >= 0) { sends(unanswered); if (!works() && !worn) broken("a photo cannot be sent"); unanswered = -1; }
    loop();
    // Photos that cannot be read keep the round open, as long as the owner leaves them there
    for (int no = 0; no < sent; no++) if (photo[no].ill && photo[no].id && st_index_of(&s, photo[no].id) >= 0) for (int k = 0; k < 3; k++) { settles(); if (st_index_of(&s, photo[no].id) >= 0) deletes(no); }
    sleeps();                                    // a place that could not be erased gets another try with each start
    loop();
    for (int n = 0; settles() && st_has_work(&s); n++) {
        if (n > 300 && !worn) broken("the erasing never ends");
        if (n % 300 == 299) { if (n > 300) broken("the erasing never ends, not even after everything has been deleted"); N.stuck++; deletes_everything(); if (over) return; }        // two pairs of the list are left, and one of them is worn out
        st_scrub_step(&s);
    }
    loop();
    if (!asks()) { if (!worn) broken("no answer, although nothing is wrong any more"); calm = false; return; }
    hurt = false;
    aside();
    bool places = true;
    for (int i = ST_INDEX_SECTORS; i < SIZE / ST_SECTOR; i++) places &= !sim_worn[i];
    for (int no = 0; places && no < sent; no++) { if (!may_be_there(no) && traces((uint32_t)no + 1)) broken("photo %d is deleted, and some of it is still in the flash", no); }
    // Two rounds: with every press another photo
    for (int k = 0; k < 2 * W[0].n + 1; k++) {
        const long before = N.pictures;
        press(1);
        loop();
        passes(1000);
        if (!works() || s.suspect) { if (!worn) broken("it does not work, although nothing is wrong any more"); break; }
        if (N.pictures == before && W[0].n > 1 && !worn) broken("the button is pressed, and no other photo comes");
    }
    calm = false;
}

static void one_life(int seed)
{
    life = seed;
    kind = "crwahraw"[seed % 8];
    srand((unsigned)seed);
    heal();
    memset(&sim_bad, 0, sizeof sim_bad);
    memset(photo, 0, sizeof photo);
    memset(W, 0, sizeof W);
    memset(&w, 0, sizeof w);
    memset(mem, 0xFF, SIZE);
    if (one_in(2)) for (int i = ST_INDEX_BYTES; i < SIZE; i++) mem[i] = (uint8_t)rand();          // what the original software has left there
    F = FL;
    F.random = any;
    sent = worn = 0; worlds = 1; unanswered = -1; asked_for = NOBODY; on_info = false; n_begun = 0;
    in_use = hurt = calm = planned = mixed = over = false;
    remembers = seed / 8 % 4 == 3; noted = 0;
    host = true;
    W[0].last = W[0].screen = W[0].before = PAGE;
    W[0].sorted = 1;
    if (one_in(3)) {                             // it comes from version 1.2, and the installer has noted how new the list was
        const int n = 1 + rand() % 8, used = n + rand() % 3;
        const uint32_t records = 4 + (uint32_t)rand() % 40;
        for (int i = 0; i < used; i++) { st_meta_t m = meta((uint32_t)i + 1); m.tx = (uint16_t)(i + 1); if (!i) assert(!sim_first(&s)); assert(!st_add(&s, &m, frame((uint32_t)i + 1), &photo[i].id) && slot_holds(i, (uint32_t)i + 1)); }
        memset(mem, 0xFF, ST_INDEX_BYTES);
        for (uint32_t k = records > 16 ? records - 15 : 1; k <= records; k++) sim_list_12(k, k < records ? (int)(k % (uint32_t)n) + 1 : n, used);
        sent = used;
        F.at_least = records;
        in_use = true;
        for (who = 0; who < n; who++) happens(w_add, NULL);
    }
    event = 0;
    start(CUT_POWER);
    aside();
    for (event = 1; event <= 300 && !over; event++) {
        const int what = rand() % 100;
        passes(one_in(3) ? (uint32_t)rand() % 1500000 : 3000);
        if (sim_bad.kind && one_in(4)) sim_bad.kind = BAD_NOT;
        if (sim_gone >= 0) sim_gone = -1;
        if (what < 25) { host = true; visits(); }
        else if (what < 50) press(one_in(4) ? 2 + rand() % 2 : 1);
        else if (what < 70) planned = true;
        else if (what < 80) { host = false; if (!dead) sleeps(); }
        else if (what < 82) power_fails();
        else if (what < 84) { if (w.running && !w.over) happens(w_mess, NULL); start(CUT_CRASH); }
        else if (what < 95) trouble();
        else if (what < 96) wears();
        else if (what < 97) spoils();
        else if (kind == 'h' && one_in(3)) { hurt = true; damages(1 + rand() % 4); }
        else if (kind == 'r' && works() && st_settled(&s)) { damages(1); start(CUT_RESTART); }     // one sector alone changes nothing
        if (dead) power_fails();
        budget = -1; sim_hang = false;
        loop();
        if (event == 1 && !sent && works() && in_use && strchr("wah", kind) && one_in(2)) narrows();
        aside();
        if (event % 100 == 0) quiet();
    }
}
static void lives(int from, int to)
{
    for (int i = from; i < to; i++) one_life(i);
    printf("  lives %d to %d: %ld photos stored, %ld deleted, %ld new orders; %ld power cuts, %ld faults; %ld lists and all their photos asked for, %ld times no answer, %ld times it was lost, %ld times it took no change any more, and %ld times not even after deleting everything;\n"
           "  %ld pictures drawn, %ld times the page that says that one cannot be read; %ld starts looked at from aside, %ld with a part of the list hidden\n",
           from, to - 1, N.photos, N.deleted, N.orders, N.cuts, N.faults, N.asked, N.silent, N.lost, N.stuck, N.never, N.pictures, N.notices, N.looks, N.blind);
}
int main(int c, char **v)
{
    static const part_t P[] = { STEPPED(lives, lives, 200, 50) };
    signal(SIGABRT, gives_up);
    return sim_parts(c, v, P, sizeof P / sizeof *P);
}
