// SPDX-License-Identifier: MIT
// Every photo is shown once before any photo is shown again (DESIGN, R-A to R-C). The real store and the real decision code (show_core.c), a
// simulated panel, button, timer and computer, power cuts anywhere, crashes, and photos that cannot be read for a moment, for a while or for good. The check
// does not look into the store: it only watches what gets read and drawn and keeps its own list of who has had a turn, and of who is next.
// test_round [PART] | life SEED EVENTS. The part "many" is made for -DSLOTS=404, as many photos as the frame can hold
#include "simflash.h"
#include "../main/show_core.h"

static store_t s;
static show_t w;
static st_flash_t F;                             // with this one the store is mounted
static uint8_t buf[ST_FRAME_BYTES];
static uint32_t now;                             // milliseconds since the start
static uint64_t rtc, real;                       // microseconds: the clock that goes on in deep sleep, and one that nothing stops
static void passes(uint32_t ms) { now += ms; rtc += ms * 1000ull; real += ms * 1000ull; }
#define QUARTER 900000u                          // an occasion, in milliseconds

// ---- the observer ----
#define MOST (SLOTS < 64 ? 64 : SLOTS)
typedef struct {
    uint32_t id;
    bool had;                                    // its turn in this round
    uint32_t place;                              // in the order of this round. 0 = nobody can say: it is mixed
    uint32_t joined, missed;                     // when it came into this round, and when it was found unreadable in it last (counted in events, 0 = not)
    uint64_t ill;                                // since when it cannot be read
    int times;                                   // on so many occasions since the last start
} photo_t;
typedef struct {
    photo_t p[MOST];                             // the photos on the frame, in the order of the list
    int n;
    bool mixed;
    uint32_t top;                                // the last place
    uint32_t last;                               // the photo that was drawn last
    uint32_t screen;                             // what the frame can know to be there, 0 = nothing for sure. While a drawing is running: what was there before
    uint32_t opening;                            // with this one a new round begins, as soon as it has been drawn. Until then the old one goes on, also for photos that arrive now
    uint16_t no; bool running; unsigned stuck;   // drawings that have begun; the last one is not over; so many in a row the panel did not end, and not because of the power
} model_t;
static model_t M, before;                        // before: without the last change, as long as nobody can say whether it has happened
static bool unsure;
static uint32_t event = 1, noted;                // up to this one the record says where in the round everybody stands
static uint64_t counted;                         // the last occasion
static uint32_t panel;                           // what a person sees; 0 = a mess
static bool panel_dead;                          // for a while it ends no drawing at all
static bool host = true;                         // a computer is there: the frame does not sleep
static int presses;                              // of the button, since the last new order
static long draws, rounds, manual, cuts, crashes, uploads, deletions, reorders, boots, panel_failures, pauses, notices, faults, gave_up, spoils, worn, refused, limits, meddled, twice, late;

static photo_t *of(uint32_t id) { for (int i = 0; i < M.n; i++) if (M.p[i].id == id) return &M.p[i]; return NULL; }
static bool had(uint32_t id) { photo_t *x = of(id); return x && x->had; }
static int turns(void) { int n = 0; for (int i = 0; i < M.n; i++) n += M.p[i].had; return n; }
static bool everyone(void) { return turns() == M.n; }
static int slot_of(uint32_t id) { return s.order[st_index_of(&s, id)]; }
static bool mess(void) { return M.running || !M.screen || (st_is_photo(M.screen) && !of(M.screen)); }

// A fault that is over after three readings must not be noticed at all. All others here last until somebody ends them.
static bool can_read(uint32_t id)
{
    uint32_t at = ST_INDEX_BYTES + (uint32_t)slot_of(id) * ST_SLOT_BYTES;
    if (!slot_holds(slot_of(id), id)) return false;
    for (int k = 0; k < 8; k++) if (sim_fault[k].times < 0 && sim_fault[k].at >= at && sim_fault[k].at < at + ST_SLOT_BYTES) return false;
    return true;
}
static int n_readable(void) { int n = 0; for (int i = 0; i < M.n; i++) n += can_read(M.p[i].id); return n; }

// May this one come next? If all have had their turn: as the first one of a new round
static bool may(const photo_t *x) { return (M.running || x->id != M.screen) && (everyone() ? M.n == 1 || x->id != M.last : !x->had); }

static void lay_out(model_t *m, bool in_order)   // nobody has had a turn
{
    event++;
    for (int i = 0; i < m->n; i++) m->p[i] = (photo_t){ .id = m->p[i].id, .joined = event, .place = in_order ? (uint32_t)i + 1 : 0, .ill = m->p[i].ill, .times = m->p[i].times };
    m->top = (uint32_t)m->n;
}
static void new_round(model_t *m)                // in order it does not begin with the photo of before, but ends with it
{
    lay_out(m, !m->mixed);
    if (!m->mixed && m->n > 1 && m->p[0].id == m->last) m->p[0].place = ++m->top;
}

static void begins(uint32_t id, int steps)       // the next photo, because somebody or the timer wants one
{
    static model_t next;
    const photo_t *x = of(id);
    const bool anew = everyone();
    assert(x && (!presses ? steps == 1 : steps <= presses));
    if (x->had && !anew) {
        for (int i = 0; i < M.n; i++) if (!M.p[i].had) fprintf(stderr, "photo %u again, %u is missing (%d of %d), boots %ld cuts %ld draws %ld\n", id, M.p[i].id, turns(), M.n, boots, cuts, draws);
        assert(!"a photo came again before all had their turn");
    }
    assert(may(x) && "a round begins with the photo of before, or it is on the screen already");
    if (anew) { next = M; new_round(&next); }
    const model_t *m = anew ? &next : &M;
    x = &m->p[x - M.p];
    int in_front = 0, line = 0;
    bool sure = true;                            // the place of everybody is known
    for (int i = 0; i < m->n; i++) {
        const photo_t *y = &m->p[i];
        if (!may(&M.p[i])) continue;
        bool can = can_read(y->id);
        line++;
        sure &= can && y->place && !y->missed;
        in_front += y->place < x->place;
        if (steps > 1 || !can || y == x) continue;
        assert((!x->missed || y->missed || y->joined > x->missed) && "one that could not be read goes behind the others");
        assert((x->missed || y->missed || !x->place || !y->place || x->place < y->place) && "not in the order of the list");
    }
    assert((!sure || in_front == (steps - 1) % line) && "so many presses, so many photos further");
    M.opening = anew ? id : 0;
}

static void ends(uint32_t id, bool ok)           // the panel is done with this drawing. Not recorded yet
{
    photo_t *x = of(id);
    before = M;
    unsure = true;
    M.running = false;
    panel = M.screen = ok ? id : 0;
    if (!ok) { M.stuck++; return; }
    draws++;
    M.stuck = 0;
    if (st_is_photo(id)) {
        if (M.opening == id) { new_round(&M); rounds++; }
        if (x && x->had) manual++;               // asked for by name, by "back", or the same one once more after a power cut
        if (x) x->had = true;                    // it may have been deleted while it was being drawn
        M.last = id;
    }
    M.opening = 0;
}

static uint32_t headers[SLOTS];
static void looks(void) { memcpy(headers, sim_headers, sizeof headers); }
static void looked(void)                         // which ones has it tried, without success?
{
    bool anew = everyone(), again = real - counted >= SHOW_OCCASION_US, any = false;
    event++;
    for (int i = 0; i < M.n; i++) {
        photo_t *x = &M.p[i];
        if (sim_headers[slot_of(x->id)] == headers[slot_of(x->id)] || can_read(x->id)) continue;
        if (!x->ill) x->ill = real + 1;
        if (!x->times || again) { x->times++; any = true; }
        if (!anew) x->missed = event;            // a new round is laid out when it has begun
    }
    if (any) counted = real;
}
static void waits(bool asked)                    // the round stays open: only because none of those that may come now can be read
{
    int n = 0, known = 0;
    for (int i = 0; i < M.n; i++) if (may(&M.p[i])) { n++; assert(!can_read(M.p[i].id) && "one of these could have been shown"); known += M.p[i].times >= ST_MISSES; }
    assert(n && s.due && show_wants(&w) && !mess());
    assert((M.screen == SHOWN_NOTICE || (!asked && known < n)) && "and nobody gets told");
    pauses++;
}
static void tells(bool asked)                    // the notice: the same, and there is a reason to say so
{
    bool any = false, known = false;
    for (int i = 0; i < M.n; i++) if (may(&M.p[i])) { any = true; assert(!can_read(M.p[i].id) && "one of these could have been shown"); known |= M.p[i].ill && real - M.p[i].ill >= 2 * SHOW_OCCASION_US - 1; }
    assert(any && (mess() || M.screen != SHOWN_NOTICE) && (asked || known || mess()));
    notices++;
}
static void rests(request_t rq, bool asked)      // nothing to do, by itself or because somebody has asked: nothing is due any more, either
{
    if (M.stuck >= SHOW_STUCK_MAX && !(asked && rq == RQ_NEXT)) { gave_up++; return; }
    assert(!show_wants(&w) && !s.due && !mess() && M.screen != SHOWN_NOTICE);
    for (int i = 0; rq == RQ_NEXT && i < M.n; i++) assert(!may(&M.p[i]) && "one of these could have come");
}

// ---- the frame ----
static bool same(const model_t *m)
{
    if (s.count != m->n || s.shuffle != m->mixed || s.glass.no != m->no || (s.glass.draw == DRAW_RUNNING) != m->running || show_stuck(&s.glass) != m->stuck) return false;
    for (int i = 0; i < m->n; i++) if (st_id_at(&s, i) != m->p[i].id) return false;
    return true;
}
static void changes(void) { before = M; unsure = true; }
static void is_certain(void) { unsure = false; noted = event; assert(same(&M)); }
// The list has been read again. Has the last change happened, or not? One of both. And what was only in memory is gone: how often somebody has been missed, and perhaps that this one went behind the others
static void look_which(void)
{
    if (unsure && !same(&M)) M = before;
    for (int i = 0; i < M.n; i++) {
        photo_t *x = &M.p[i];
        x->times = 0;
        if (x->missed > noted) { x->missed = x->place = 0; x->joined = UINT32_MAX; }
    }
    is_certain();
}
static uint8_t clean[ST_INDEX_BYTES + ST_SLOT_BYTES];
static int clean_read(void *c, uint32_t o, void *b, uint32_t n) { (void)c; memcpy(b, clean + o, n); return 0; }
static int clean_write(void *c, uint32_t o, const void *b, uint32_t n) { (void)c; memcpy(clean + o, b, n); return 0; }
static int clean_erase(void *c, uint32_t o, uint32_t n) { (void)c; memset(clean + o, 0xFF, n); return 0; }
static void forget(void)                         // what the store remembers only while it sleeps: see test_store3.c
{
    static store_t other;
    memset(clean, 0xFF, sizeof clean);
    assert(!sim_first_on(&other, (st_flash_t){ .read = clean_read, .write = clean_write, .erase = clean_erase, .size = sizeof clean }));
}
static void starts(const show_keep_t *k) { show_init(&w, &s); show_kept(&w, k); now = 0; }
// Two pairs of the list are left in use, and a sector of one of them is worn out: a limit of the store that is known (test_store3 cornered), only "delete all" would help. This is about other
// things: the sector gets well again
static void again(void)
{
    int left = 0, x = -1;
    refused++;
    assert(st_mount(&s, &F) == ST_OK);
    for (int i = 0; i < ST_INDEX_SECTORS; i++) if (!(s.bad >> i / 2 & 1)) { left++; if (sim_worn[i]) x = i; }
    if (left == 4 && x >= 0) { sim_worn[x] = WORN_NOT; limits++; }
}
static void boot(st_cut_t why)
{
    show_keep_t k = { 0 };
    boots++;
    if (why != CUT_POWER) show_keep(&w, &k); else { rtc = 0; counted = real; }
    bad_read = bad_write = bad_erase = budget = -1;
    dead = false;
    if (why != CUT_RESTART || rand() % 2) forget();
    assert(st_mount(&s, &F) == ST_OK);
    starts(&k);
    if (!w.running) {
        twice += unsure && before.running && !M.running && !same(&M);
        look_which();
        if (M.running) {
            M.running = false;
            M.screen = 0;
            M.stuck += why == CUT_CRASH;
            while (st_draw_cut(&s, why)) again();                  // an index sector that is worn out
        }
    }
    show_settle(&w);
    for (int i = 0; i < s.count; i++) {
        uint32_t x = st_id_at(&s, i);
        if (!can_read(x)) continue;
        for (int k = 0; k < 3 && st_read_checked(&s, x, buf); k++) {}                             // until a short fault is over
        check(&s, x, x);
    }
}
static bool alive(void)                          // false: the power failed, or a change may have happened or not. Then the frame looks again
{
    if (dead) { cuts++; boot(CUT_POWER); return false; }
    if (!s.suspect) return true;
    again();
    if (!w.running || !w.over) look_which();     // otherwise show_record will find out
    return false;
}
// One copy of the newest record gets damaged while the frame is working or asleep. Nobody must notice, now or later
static void spoil(void)
{
    static uint32_t last;                        // the other copy stays whole, until there are two again
    if (s.suspect || !st_settled(&s) || s.index_seq == last) return;
    uint32_t at = (uint32_t)((s.index_sector & ~1) + rand() % 2) * ST_SECTOR;
    if (rand() % 2) mem[at + (uint32_t)rand() % 4044] ^= (uint8_t)(1 << rand() % 8); else memset(mem + at, rand() % 2 ? 0 : 0xFF, ST_SECTOR);
    last = s.index_seq;
    spoils++;
}
static void wear_out(void)                       // an index sector, but not in more than four of the eight pairs
{
    int pairs = 0, x = rand() % ST_INDEX_SECTORS;
    for (int i = 0; i < ST_INDEX_SECTORS; i += 2) pairs += sim_worn[i] || sim_worn[i + 1];
    if (pairs < 4 && !sim_worn[x] && !sim_worn[x ^ 1]) { sim_worn[x] = (uint8_t)(1 + rand() % (WORN_KINDS - 1)); worn++; }
}

// ---- somebody at the page. Those that return a bool: false = the frame has started again or read its list again, for nobody knew whether the change has happened ----
static bool record(void)                         // before anything is changed the frame records what the panel has done, if it can
{
    for (int i = 0; i < 9 && w.running && w.over; i++) { if (show_record(&w, now, host)) { if (!w.running) is_certain(); } else alive(); }
    return !w.running || !w.over;
}
static uint32_t upload(void)
{
    uint32_t id = 0, will = s.next_id;           // picture and title follow from the id
    st_meta_t m = meta(will);
    changes();
    assert(M.n < MOST);
    M.p[M.n++] = (photo_t){ .id = will, .joined = ++event, .place = M.mixed ? 0 : ++M.top };
    if (st_add(&s, &m, frame(will), &id) == ST_OK) { assert(id == will); uploads++; } else if (!dead && !s.suspect) M = before;
    if (alive()) is_certain();
    return id;
}
static void leaves(uint32_t id) { int k = 0; for (int i = 0; i < M.n; i++) if (M.p[i].id != id) M.p[k++] = M.p[i]; M.n = k; }
static void cure(uint32_t slot, bool all)        // faults of this slot are over
{
    for (int k = 0; k < 8; k++) if (all || (sim_fault[k].at - ST_INDEX_BYTES) / ST_SLOT_BYTES == slot) sim_fault[k].times = 0;
}
static bool removes(uint32_t id)                 // an error only means that its place could not be erased. It is gone all the same
{
    changes();
    leaves(id);
    if (st_delete(&s, id) == ST_OK) deletions++;
    if (!alive()) return false;
    is_certain();
    return true;
}
// These first, and the others behind them as they were. A new round begins in just this order, mixed or not, and what is on the screen has had its turn if it is the first one
static bool orders(const uint32_t *ids, int n)
{
    static photo_t p[MOST];
    int k = 0;
    changes();
    for (int i = 0; i < n; i++) p[k++] = *of(ids[i]);
    for (int i = 0; i < M.n; i++) { bool named = false; for (int j = 0; j < n; j++) named |= ids[j] == M.p[i].id; if (!named) p[k++] = M.p[i]; }
    memcpy(M.p, p, sizeof M.p);
    lay_out(&M, true);
    M.opening = 0;
    if (M.n && M.p[0].id == M.screen) M.p[0].had = true;
    presses = 0;
    if (st_reorder(&s, ids, (uint32_t)n) == ST_OK) reorders++;
    if (!alive()) return false;
    is_certain();
    return true;
}
static bool sorts(void)
{
    uint32_t ids[SLOTS]; int n = M.n, a = rand() % n, b = (a + 1 + rand() % (n - 1)) % n;
    for (int i = 0; i < n; i++) ids[i] = M.p[i].id;
    uint32_t t = ids[a]; ids[a] = ids[b]; ids[b] = t;
    return orders(ids, rand() % 3 ? n : 1 + (a > b ? a : b));
}
static bool mixes(bool on)
{
    if (s.shuffle == on) return true;
    changes();
    M.mixed = on;
    M.top = (uint32_t)M.n;
    for (int i = 0; i < M.n; i++) { M.p[i].place = on ? 0 : (uint32_t)i + 1; M.p[i].missed = 0; }
    st_set_shuffle(&s, on);
    if (!alive()) return false;
    is_certain();
    return true;
}
static bool empties(void)
{
    changes();
    M.n = 0;
    st_clear(&s);
    if (!alive()) return false;
    is_certain();
    return true;
}
static bool hands;
static bool meanwhile(uint32_t id)               // the same while the panel is working, with this photo. false: the power has failed meanwhile
{
    long b = boots;
    for (int n = 1 + rand() % 4; n && b == boots; n--) {
        int what = rand() % 100;
        if (what < 40) { if (s.count < SLOTS - 1) upload(); }
        else if (what < 65) { if (st_index_of(&s, id) >= 0) removes(id); }
        else if (what < 80) { if (s.count) removes(st_id_at(&s, rand() % s.count)); }
        else if (what < 92) { if (s.count > 1) sorts(); }
        else if (what < 98) mixes(!s.shuffle);
        else empties();
        meddled++;
    }
    return b == boots;
}

// The frame looks what it has to draw, and begins. PICK_WAIT: not yet, or the beginning could not be recorded
static pick_t takes(uint32_t *id)
{
    uint32_t whole = 0; st_how_t how;
    show_settle(&w);
    request_t rq = w.rq;
    const int steps = w.steps;
    const bool asked = w.asked, once = w.once;                     // once: the time has come for one by itself, although it had given up (show_core.h)
    const uint32_t flight = s.glass.flight;
    looks();
    for (int i = 0; i < SLOTS; i++) whole -= sim_looked[i];
    pick_t p = show_pick(&w, buf, id, &how);
    for (int i = 0; i < SLOTS; i++) whole += sim_looked[i];
    assert(whole <= SHOW_READS_MOST);
    if (rq == RQ_NEXT || rq == RQ_AGAIN) looked();                 // one that somebody asked for by name is not what the round is waiting for
    if (p == PICK_NOTHING) rests(rq, asked);
    if (p == PICK_LATER) waits(asked);
    if (p != PICK_DRAW) return p;
    assert((M.stuck < SHOW_STUCK_MAX || asked || once) && "it goes on by itself although the panel does not end anything");
    const bool photo = st_is_photo(*id), again = rq == RQ_AGAIN && *id == flight;
    if (photo) assert(!memcmp(buf, frame(*id), ST_FRAME_BYTES));
    if (*id == SHOWN_NOTICE && !again) tells(asked);
    if (again && M.opening == *id) assert(everyone() && "the first photo of the next round, and somebody has not had a turn");
    changes();
    if (photo && !again && (rq == RQ_NEXT || rq == RQ_AGAIN)) begins(*id, rq == RQ_NEXT ? steps : 1); else if (!again) M.opening = 0;
    M.no++;
    M.running = true;
    if (photo && of(*id)) { of(*id)->ill = 0; of(*id)->times = 0; }
    if (!show_begin(&w, *id, how, now, host)) return PICK_WAIT;
    is_certain();
    panel = presses = 0;
    return p;
}

static void in_the_index(int kind, int in, long times) { sim_bad.kind = (uint8_t)kind; sim_bad.from = 0; sim_bad.to = ST_INDEX_BYTES; sim_bad.in = in; sim_bad.times = times; }
// The end of a drawing is not recorded, because the flash does not work as it should for some time, and the frame has to go to sleep meanwhile, perhaps several times. Now and then it
// may even find its list
static void in_bad_times(int naps, int kind, int in)
{
    show_keep_t k;
    in_the_index(kind, in, 0);
    for (int i = 0; i <= naps; i++) {
        for (int t = 0; t < 4; t++) {
            passes(1000);
            if (s.ready && !s.suspect && show_record(&w, now, host)) { is_certain(); break; }
            st_mount(&s, &F);
        }
        show_keep(&w, &k);
        if (rand() % 2) forget();
        st_mount(&s, &F);
        starts(&k);
        passes(60000);
    }
    sim_bad.kind = BAD_NOT;
}

// Let the frame draw what it wants to. mishap: 1 = power cut while the panel is working, 2 = the panel fails once, 3 = a crash, 4 = somebody restarts it, 5 = the end cannot be recorded for a while.
// away: after that nobody waits until it has tried again, so that anything can happen in between
static bool away;
static void work(int mishap)
{
    for (int guard = 0; guard < 60 + SLOTS / 4; guard++) {
        if (!alive()) { mishap = 0; continue; }
        if (panel_dead && !mishap) mishap = rand() % 2 ? 2 : 3;
        if (w.running) {
            bool failed = !w.ok;
            if (!show_record(&w, now, host)) continue;
            is_certain();
            if (failed && away) return;
        }
        uint32_t id;
        show_settle(&w);
        if (!show_time(&w, now, rtc)) return;
        switch (takes(&id)) {
        case PICK_NOTHING: return;
        case PICK_LATER: show_later(&w, now, host); return;
        case PICK_WAIT: if (dead || s.suspect) passes(700000); continue;
        case PICK_DRAW: break;
        }
        if (hands && rand() % 4 == 0 && !meanwhile(id)) { mishap = 0; if (away) return; continue; }
        const int m = mishap;
        mishap = 0;
        if (m == 1 || m == 3 || m == 4) {
            if (m == 1) cuts++;
            if (m == 3) crashes++;
            boot(m == 1 ? CUT_POWER : m == 3 ? CUT_CRASH : CUT_RESTART);
            if (away) return;
            continue;
        }
        passes(18000);
        ends(id, m != 2);
        show_ended(&w, m != 2);
        if (m == 2) { panel_failures++; passes(700000); }
        if (m == 5) { in_bad_times(rand() % 4, 1 + rand() % (BAD_KINDS - 1), 1 + rand() % 3); late += unsure; boot(CUT_RESTART); }
    }
    assert(!"the frame never comes to rest");
}

// A photo gets a fault: in its picture or its header, wrong bits, rubbish or an error; short enough for the frame to read over it, or lasting
static void disturb(uint32_t id, bool lasting)
{
    static const uint32_t AT[] = { 0, 777, ST_FRAME_BYTES - 1, ST_HDR_OFF, ST_HDR_OFF + 5, ST_HDR_OFF + 17 };
    for (int k = 0; k < 8; k++) if (sim_fault[k].times && (sim_fault[k].at - ST_INDEX_BYTES) / ST_SLOT_BYTES == (uint32_t)slot_of(id)) return;      // two would not be short any more, or make it right again
    for (int k = 0; k < 8; k++) {
        if (sim_fault[k].times) continue;
        bool rubbish = rand() % 2;
        sim_fault[k] = (sim_fault_t){ .at = ST_INDEX_BYTES + (uint32_t)slot_of(id) * ST_SLOT_BYTES + AT[rand() % 6], .n = 1, .bits = rubbish ? 0 : (uint8_t)(1 << rand() % 8),
                                      .error = rand() % 3 == 0, .times = lasting ? -1 : 1 + rand() % 3 };
        faults++;
        return;
    }
}
static void press(void) { presses++; show_next(&w, true); }
static void sleeps(void)                         // like main.c: what is known is written down before
{
    if (st_checkpoint(&s) == ST_OK) noted = event;
    if (alive()) boot(CUT_RESTART);
}

static void random_life(int seed, int events)
{
    static const st_cut_t WHY[] = { CUT_RESTART, CUT_RESTART, CUT_CRASH };
    long unplugged = 0;
    srand((unsigned)seed);
    memset(mem, 0xFF, SIZE);
    F = FL;
    assert(!sim_first(&s));
    show_init(&w, &s);
    work(0);
    assert(panel == SHOWN_WELCOME);
    int limit = 2 + rand() % 8;
    hands = true;
    for (long k = 0; k < events; k++) {
        passes((uint32_t)rand() % 3000000);
        if (rand() % 30 == 0) {
            host = !host;
            if (!host) { show_unplugged(&w, now); assert(show_time(&w, now, rtc) && "the pauses at a computer do not end with it"); unplugged++; }
        }
        if (!host) sleeps();                     // on battery: between two events there is always some sleep
        if (rand() % 400 == 0) limit = 1 + rand() % (SLOTS - 1);
        if (rand() % 12 == 0) budget = rand() % 3 ? rand() % 9000 : rand() % 40000;              // the power will fail soon
        if (s.count && rand() % 25 == 0) disturb(st_id_at(&s, rand() % s.count), rand() % 2);
        if (rand() % 60 == 0) cure(0, true);
        if (rand() % 30 == 0) spoil();
        if (rand() % 900 == 0) wear_out();
        if (rand() % (panel_dead ? 8 : 250) == 0) panel_dead = !panel_dead;
        int what = rand() % 100, mishap = rand() % 100;
        mishap = mishap < 4 ? 1 : mishap < 8 ? 2 : mishap < 11 ? 3 : mishap < 13 ? 4 : mishap < 15 ? 5 : 0;
        away = rand() % 2;
        if (what < 45) { show_next(&w, false); work(mishap); }                                    // timer
        else if (what < 60) { for (int i = 1 + rand() % 4; i; i--) press(); work(mishap); }       // button, several quick presses
        else if (what < 66) { show_back(&w); work(mishap); }
        else if (what < 70 && s.count) { show_photo(&w, st_id_at(&s, rand() % s.count)); work(mishap); }
        else if (what < 72) { show_info(&w); work(mishap); }
        else if (what < 82 && s.count < limit) { if (upload() && rand() % 3 == 0) work(mishap); }
        else if (what < 87 && s.count) { if (removes(st_id_at(&s, rand() % s.count))) work(mishap); }
        else if (what < 89 && s.count > 1) { if (rand() % 2) press(); sorts(); if (rand() % 2) work(mishap); }
        else if (what < 91) mixes(!s.shuffle);
        else if (what < 95) { boot(WHY[rand() % 3]); work(0); }                                   // a crash while nothing is drawn, restart, update
        else if (what < 96 && rand() % 4 == 0) { empties(); work(0); }
        else if (st_has_work(&s)) st_scrub_step(&s);
        alive();
        if (rand() % 6 == 0) budget = -1;
        assert(!w.running && !unsure && same(&M));
        if (M.n && rand() % 3 == 0 && !panel_dead && M.stuck < SHOW_STUCK_MAX && n_readable() == M.n) { passes(700000); away = false; work(0); assert(M.screen && panel == M.screen && (!st_is_photo(panel) || of(panel))); }
    }
    heal();
    printf("  seed %u: %ld drawings in %ld rounds, %ld by name or again; %ld uploads, %ld deletions, %ld orders (%ld of these changes while a photo was being drawn), %ld starts, %ld power cuts (%ld between the end of a drawing and its record), "
           "%ld panel failures, %ld crashes, %ld times at rest because of them; %ld times on battery; %ld times the end of a drawing could be recorded only much later; %ld reading faults: %ld pauses, %ld times the page that says so; "
           "%ld times one copy of the list damaged, %ld index sectors worn out, %ld times no record could be written, %ld times never again without that\n",
           seed, draws, rounds, manual, uploads, deletions, reorders, meddled, boots, cuts, twice, panel_failures, crashes, gave_up, unplugged, late, faults, pauses, notices, spoils, worn, refused, limits);
    assert(rounds > events / 60 && notices && late);
}

// ---- the reviewers' own counterexamples, and the rules in words ----
static uint32_t rolls[8]; static int n_rolls;
static uint32_t rolled(void) { return rolls[n_rolls++ % 8]; }
static void dice(uint32_t a) { for (uint32_t i = 0; i < 8; i++) rolls[i] = a * 7 + i * 5; }
static void fresh(int n, bool shuffle)
{
    heal();
    forget();
    memset(mem, 0xFF, SIZE);
    F = FL;
    F.random = shuffle ? rolled : NULL;
    assert(!sim_first_on(&s, F));
    show_init(&w, &s);
    memset(&M, 0, sizeof M);
    now = 0; rtc = real = counted = 0; panel = 0; presses = 0; unsure = away = false; host = true;
    if (shuffle) mixes(true);
    for (int i = 0; i < n; i++) upload();
    show_settle(&w);
}
static void soon(void) { if ((int32_t)(w.not_before - now) > 0) passes(w.not_before - now); work(0); }                  // nobody asks, only the pause is over
static void timer(void) { passes(QUARTER); show_next(&w, false); work(0); }
static void sees(uint32_t id, const char *what)
{
    soon();
    if (panel != id) printf("  %s: %u on the screen, expected %u\n", what, panel, id);
    assert(panel == id);
}
static uint32_t half(void)                       // the next drawing has begun
{
    uint32_t id;
    if ((int32_t)(w.not_before - now) > 0) passes(w.not_before - now);
    assert(show_time(&w, now, rtc) && takes(&id) == PICK_DRAW);
    return id;
}
static void whole(uint32_t id, bool ok) { ends(id, ok); show_ended(&w, ok); assert(record()); }              // ... and now it is over
static void probes(void)
{
    // three photos mixed, whatever the dice say: the first review probe got 1, 2, 1
    for (uint32_t a = 0; a < 36; a++) {
        for (int i = 0; i < 8; i++) rolls[i] = i & 1 ? a / 6 : a % 6;
        fresh(3, true); work(0);
        for (int round = 0; round < 4; round++) {
            uint32_t bits = 0, last = panel;
            for (int i = round ? 0 : (bits = 1u << panel, 1); i < 3; i++) { if (i & 1) press(); else show_next(&w, false); work(0); bits |= 1u << panel; if (!i && round) assert(panel != last); }
            assert(bits == 14);
        }
    }
    fresh(3, false); sees(1, "start");
    press(); press(); sees(3, "two quick presses");
    press(); sees(2, "the skipped photo comes next");
    show_next(&w, false); sees(1, "then a new round");

    fresh(3, false); sees(1, "start"); press(); sees(2, "next"); press(); sees(3, "next");
    press(); press(); press(); sees(1, "three presses into a new round (1, 2, 3 again): 3 is on the screen, so one further");
    press(); sees(2, "2 comes"); press(); sees(3, "and 3 has not lost its turn");

    fresh(3, false); sees(1, "start");
    show_photo(&w, 3); sees(3, "show now");
    press(); sees(2, "the photo that is still missing");
    press(); sees(1, "new round");

    fresh(3, false); sees(1, "start");
    orders((uint32_t[]){ 3, 1, 2 }, 3);
    show_next(&w, false); sees(3, "reordered: the new order from its beginning");
    show_next(&w, false); sees(1, "reordered"); show_next(&w, false); sees(2, "reordered"); show_next(&w, false); sees(3, "next round");
    orders((uint32_t[]){ 3, 2, 1 }, 3);
    show_next(&w, false); sees(2, "reordered: the first one is on the screen, so the second one comes"); show_next(&w, false); sees(1, "then the third one"); press(); sees(3, "new round");

    fresh(4, false); sees(1, "start"); press(); sees(2, "next"); press(); sees(3, "next");
    show_back(&w); sees(2, "back"); show_back(&w); sees(1, "back again");
    press(); sees(4, "after going back: on with the first one not yet shown");
    press(); sees(1, "new round");

    fresh(3, false); sees(1, "start"); show_info(&w); sees(SHOWN_INFO, "info page");
    press(); sees(1, "button on the info page: back to the same photo"); press(); sees(2, "next");
    show_info(&w); sees(SHOWN_INFO, "info page"); show_next(&w, false); sees(3, "timer on the info page: the next photo");

    // the round is complete, and then one is asked for by name: the next round does not begin with it, but ends with it
    fresh(4, false); sees(1, "start"); for (uint32_t i = 2; i <= 4; i++) { show_next(&w, false); sees(i, "next"); }
    show_photo(&w, 1); sees(1, "show now");
    for (uint32_t i = 2; i <= 4; i++) { show_next(&w, false); sees(i, "the new round"); }
    show_next(&w, false); sees(1, "and at its end the one that was asked for");
    // up to three wrong readings in a row are a short disturbance, and cost nobody a turn
    for (int n = 1; n <= 3; n++) for (int error = 0; error < 2; error++) {
        fresh(3, false); sees(1, "start");
        sim_fault[0] = (sim_fault_t){ .at = ST_INDEX_BYTES + (uint32_t)slot_of(2) * ST_SLOT_BYTES + 777, .n = 1, .bits = 4, .error = error, .times = n };
        press(); sees(2, "the fourth reading is right");
    }

    // who comes first in the next round is only looked up: that round begins when this one has been drawn, not with any other one, and not before
    fresh(3, false); sees(1, "start"); show_next(&w, false); sees(2, "next"); show_next(&w, false); sees(3, "next");
    assert(st_next(&s, 1) == 1 && !st_draw_begin(&s, SHOWN_INFO, HOW_SHOW) && s.seen == 3 && !st_draw_end(&s, true) && s.seen == 3);
    assert(st_next(&s, 1) == 1 && !st_draw_begin(&s, 1, HOW_SHOW) && s.seen == 3 && !st_draw_end(&s, false) && s.seen == 3);
    assert(st_next(&s, 1) == 1 && !st_draw_begin(&s, 1, HOW_SHOW) && s.seen == 3 && !st_draw_end(&s, true) && s.seen == 1);

    // the page: "show the first new photo", while the others are still arriving
    fresh(1, false); sees(1, "first photo");
    show_next(&w, false); sees(1, "the only photo stays");
    upload(); upload();
    show_next(&w, false); sees(2, "new photos join the round"); show_next(&w, false); sees(3, "new photos join the round"); show_next(&w, false); sees(1, "new round");
    // the last one missing is deleted: the round is complete
    show_next(&w, false); sees(2, "next"); removes(3); sees(2, "nothing changes on the screen");
    show_next(&w, false); sees(1, "new round without the deleted photo");
    puts("  the review's probes (1,2,1 - 1,3,1 twice - reorder) and the rules for button, page and info page");
}

// The owner sorts the photos: they come in just this order, each of them once, also if rounds are mixed. The round after that is mixed again (fourth review, Q10)
static void new_orders(void)
{
    enum { AT_REST, AFTER_PRESSES, ASLEEP, DRAWING, DRAWING_FAILS, AFTER_A_CUT, WHENS };
    int runs = 0, sorted = 0;
    for (uint32_t a = 0; a < 12; a++) for (int shown = 1; shown <= 4; shown++) for (int first = 0; first < 3; first++) for (int when = 0; when < WHENS; when++) {
        uint32_t ids[5], line[5], flight = 0;
        dice(a);
        fresh(5, a > 0); work(0);
        for (int i = 1; i < shown; i++) timer();
        const uint32_t on = when == AFTER_A_CUT ? 0 : panel;
        for (uint32_t i = 0; i < 5; i++) ids[i] = 5 - i;
        for (int i = 0; first < 2 && i < 5; i++) if (ids[i] == panel) { ids[i] = ids[first * 4]; ids[first * 4] = panel; break; }          // the one on the screen comes first, or last, or somewhere
        if (when == AFTER_PRESSES) { press(); press(); press(); }                                  // that was about another round
        if (when >= DRAWING) { show_next(&w, false); flight = half(); }
        if (when == AFTER_A_CUT) boot(CUT_POWER);
        assert(orders(ids, 5));
        if (when == DRAWING || when == DRAWING_FAILS) whole(flight, when == DRAWING);
        if (when == ASLEEP) sleeps();
        int n = 0;                                                                                 // whoever is on the screen as the first one has had its turn, and so has the one that was being drawn
        for (int i = 0; i < 5; i++) if ((i || ids[0] != on) && (when != DRAWING || ids[i] != flight)) line[n++] = ids[i];
        for (int i = 0; i < n; i++) {
            timer();
            if (panel != line[i]) printf("  place %d of the new order: %u instead of %u (%d %d %d %u)\n", i, panel, line[i], shown, first, when, a);
            assert(panel == line[i]);
            if (when == ASLEEP && i == 1) sleeps();
        }
        assert(everyone());
        bool same_again = true;
        for (int i = 0; i < 5; i++) { timer(); same_again &= panel == ids[i]; }
        assert(everyone() && (a || same_again == (line[n - 1] != ids[0])));
        sorted += a && same_again;
        runs++;
    }
    assert(sorted < runs / 4);
    printf("  %d times the photos were sorted (rounds in order and mixed; while a drawing is running, after three presses, before some sleep): they come in just this order, once. The next round is mixed again\n", runs);
}

// ---- photos that cannot be read (third review, S4) ----
static void ruin(uint32_t id) { mem[ST_INDEX_BYTES + slot_of(id) * ST_SLOT_BYTES + 777] ^= 4; }      // one bit of the picture. Once more: it is right again
static int left_over(uint32_t *l) { int n = 0; for (int i = 0; i < M.n; i++) if (!M.p[i].had) l[n++] = M.p[i].id; return n; }
static void until_left(int n) { uint32_t l[MOST]; for (int i = 0; left_over(l) > n; i++) { timer(); assert(i < 20); } }

// The round waits for a photo, wherever its place is, however often somebody presses, and over a restart. Whoever has asked is told why nothing comes, once.
// As soon as the photo can be read it comes, and nothing comes twice before
static void keeps_its_turn(void)
{
    int runs = 0;
    for (int order = 0; order < 6; order++) for (uint32_t x = 1; x <= 4; x++) for (int often = 1; often <= 3; often++) for (int restart = 0; restart < 2; restart++) {
        dice((uint32_t)order);
        fresh(4, order > 0); work(0);
        if (panel == x) continue;
        ruin(x);
        for (int i = 0; turns() < 3; i++) { for (int k = 0; k < often; k++) press(); work(0); assert(i < 9 && panel != SHOWN_NOTICE); }
        long p = pauses, d = draws;
        for (int i = 0; i < 3; i++) { for (int k = 0; k < often; k++) press(); work(0); assert(panel == SHOWN_NOTICE && s.seen == 3 && s.due && !had(x) && show_pending(&w) == x && st_blocked(&s) == x); }
        if (restart) { sleeps(); assert(s.due && s.seen == 3 && show_wants(&w)); work(0); assert(panel == SHOWN_NOTICE && s.seen == 3); }
        assert(draws == d + 1 && pauses == p + 3 + restart);
        ruin(x);
        passes(QUARTER); work(0);                                                                  // nobody has to ask for it
        assert(panel == x && s.seen == 4 && !s.due && !show_wants(&w) && everyone() && !st_unreadable(&s) && !st_blocked(&s));
        press(); work(0);
        assert(panel != x && turns() == 1);
        runs++;
    }
    printf("  %d times one of four photos could not be read (every place, both orders, one to three presses, with a restart): it keeps its turn, one page says so, and nothing comes twice before it\n", runs);
}

// Nobody asks: the picture stays, and on the third separate occasion the notice is drawn, once. No number of occasions costs the photo its turn, or lets another one come twice
static void on_three_occasions(void)
{
    for (int order = 0; order < 6; order++) for (int asleep = 0; asleep < 3; asleep++) {                                 // at a computer; on battery, with a planned change every hour or every five minutes
        uint32_t l[MOST];
        dice((uint32_t)order);
        fresh(4, order > 0); work(0);
        until_left(2);
        left_over(l);
        const uint32_t x = l[0], y = l[1];
        host = !asleep;
        ruin(x);
        passes(QUARTER); show_next(&w, false); work(0); assert(panel == y);
        const long d = draws;
        if (asleep) while (panel == y) { passes(asleep == 1 ? 3600000 : 300000); sleeps(); show_next(&w, false); work(0); }
        else { timer(); while (panel == y) { assert(w.not_before > now); soon(); } }
        const uint64_t after = real - of(x)->ill;                                                  // (18 seconds for each drawing)
        assert(panel == SHOWN_NOTICE && draws == d + 1);
        assert(after >= 2 * SHOW_OCCASION_US && after <= (asleep == 1 ? 7260000000ull : asleep ? 2100000000ull : 2760000000ull));
        for (int day = 0; day < 40; day++) {                                                       // weeks later it is still so
            if (asleep) { passes(3600000 * 6); sleeps(); show_next(&w, false); work(0); }
            else { passes(QUARTER); show_next(&w, false); work(0); }
            assert(panel == SHOWN_NOTICE && draws == d + 1 && s.due && st_unreadable(&s) == 1 && s.seen == 3 && !had(x));
        }
        ruin(x);
        if (asleep) sleeps(); else passes(QUARTER);
        work(0);
        assert(panel == x && everyone() && !s.due && !st_unreadable(&s));
        for (int i = 1; i <= 4; i++) { timer(); assert(turns() == i); }
    }
    // each time somebody asks there is one try and an answer, also when a photo could be read in between
    fresh(3, false); sees(1, "start"); ruin(2); ruin(3);
    press(); sees(SHOWN_NOTICE, "nothing can be read"); ruin(3); press(); sees(3, "one of them can be read"); press(); sees(SHOWN_NOTICE, "and the other one still not");
    show_back(&w); sees(3, "back from the notice"); show_photo(&w, 1); sees(1, "show now"); show_next(&w, false); sees(1, "the round is still open"); assert(s.due && !had(2) && s.seen == 2);
    ruin(2); press(); sees(2, "and closed by the one that was missing"); press(); sees(1, "then the next round");

    // a drawing did not succeed, and when it is to be repeated the photo cannot be read any more: that is an occasion like any other
    fresh(3, false); sees(1, "start"); show_next(&w, false); whole(half(), false); soon(); assert(panel == 2);
    for (int i = 0; i < ST_MISSES; i++) {
        show_photo(&w, 3); uint32_t id = half(); assert(id == 3);
        whole(id, false); assert(w.rq == RQ_AGAIN);
        ruin(3);
        const uint32_t looks_ = sim_looked[2];
        passes(QUARTER); id = half(); assert(id == SHOWN_NOTICE && sim_looked[2] - looks_ == SHOW_READS && s.miss[slot_of(3)] == 1);
        whole(id, true);
        ruin(3);
    }
    // ... and the search that follows is a new one: x was missed in the one before, and may come now
    for (int order = 0; order < 6; order++) {
        dice((uint32_t)order);
        fresh(4, order > 0); work(0);
        uint32_t x = st_peek(&s, 1), y;
        ruin(x); timer(); y = st_peek(&s, 1);
        assert(panel != x && y != x && s.seen == 2);
        ruin(x); show_photo(&w, y); passes(1000); uint32_t id = half(); assert(id == y);
        whole(id, false); assert(w.rq == RQ_AGAIN);
        ruin(y); passes(QUARTER);
        id = half(); assert(id != y && !had(id));
        whole(id, true);
    }
    puts("  unreadable for weeks: the notice comes on the third occasion (15 minutes apart, over any number of short waking periods), or when somebody asks. The photo keeps its turn, and nothing comes twice");
}

// Not one can be read: the screen stays as it is until somebody has to be told, the frame does not search for ever, and goes on when they can be read again
static void nothing_readable(void)
{
    for (int page = 0; page < 2; page++) {
        fresh(3, false); sees(1, "start");
        if (page) { show_info(&w); sees(SHOWN_INFO, "info page"); }
        for (uint32_t x = 1; x <= 3; x++) ruin(x);
        show_next(&w, false); work(0);
        assert(panel == (page ? SHOWN_INFO : 1));
        long d = draws;
        for (int i = 0; i < 12; i++) { passes(QUARTER); work(0); assert(panel == (i ? SHOWN_NOTICE : page ? SHOWN_INFO : 1)); }
        assert(draws == d + 1 && st_unreadable(&s) == 2 && show_wants(&w) && s.due && s.seen == 1);
        for (uint32_t x = 1; x <= 3; x++) ruin(x);
        passes(QUARTER); work(0);
        assert(panel == 2 && !s.due);
    }
    // the photo that the round is waiting for is deleted: nothing is due any more. Or the notice has to go, if there is a photo that can come
    fresh(2, false); sees(1, "start"); ruin(2); show_next(&w, false); work(0); assert(s.due);
    removes(2); passes(QUARTER); work(0); assert(panel == 1 && !s.due && !show_wants(&w));
    fresh(2, false); sees(1, "start"); ruin(2); press(); work(0); assert(panel == SHOWN_NOTICE);
    removes(2); passes(1000); work(0); assert(panel == 1 && !s.due && !show_wants(&w));
    puts("  no photo can be read, or the one that is due gets deleted: nothing is searched for ever");
}

// Something has to go from the screen while none of those that are left in the round can be read: a drawing of one of them that was cut off, or a deleted photo. No photo of before
// takes its place: the notice comes, and then those that are missing. From the info page as well, but only when it is time to tell somebody
enum { CUT_IN_HALF, DELETED, INFO_PAGE, WHYS };
static void has_to_go(void)
{
    static const char *WHY[] = { "a drawing was cut off", "a deleted photo", "the info page, and the timer" };
    int runs[WHYS] = { 0 };
    for (int why = 0; why < WHYS; why++) for (int order = 0; order < 6; order++) for (int unread = 1; unread <= 2; unread++) for (int more = 0; more < 5; more++) {
        uint32_t l[MOST], stays = SHOWN_NOTICE;
        dice((uint32_t)order);
        fresh(5, order > 0); work(0);
        until_left(unread);
        if (why == CUT_IN_HALF) { show_next(&w, false); half(); }
        if (why == INFO_PAGE) { show_info(&w); work(0); assert(panel == SHOWN_INFO); }
        assert(left_over(l) == unread);
        for (int i = 0; i < unread; i++) ruin(l[i]);
        if (why == CUT_IN_HALF) boot(CUT_POWER);
        if (why == DELETED) removes(panel);
        if (why == INFO_PAGE) { show_next(&w, false); stays = SHOWN_INFO; }
        const int seen = s.seen;
        if (more == 1 && why != INFO_PAGE) {                                                       // the power fails while the notice is being drawn: the ones that are due get another chance, and then the notice
            assert(half() == SHOWN_NOTICE);
            boot(CUT_POWER);
            assert(w.rq == RQ_NEXT && s.due && s.glass.draw == DRAW_FAILED);
        }
        soon();
        assert(panel == stays && s.seen == seen && left_over(l) == unread && s.due && show_wants(&w) && !s.glass.replace);
        if (more == 2) { sleeps(); assert(s.due && show_wants(&w)); work(0); }
        if (more == 3) { press(); press(); work(0); if (why == INFO_PAGE) stays = panel; }         // the button on the info page: back to the photo
        if (more == 4) { show_next(&w, false); work(0); show_next(&w, false); work(0); }
        assert(panel == stays && s.seen == seen && left_over(l) == unread);
        for (int i = unread - 1; i >= 0; i--) {                                                    // now they can be read, one after the other
            if (!s.due) { show_next(&w, false); soon(); assert(s.due && s.seen == seen + unread - 1 - i && !had(l[i])); }
            ruin(l[i]);
            soon();
            assert(panel == l[i] && s.seen == seen + unread - i && !s.due && !show_wants(&w));
        }
        assert(everyone());
        const uint32_t id = panel;
        timer();
        assert(panel != id && turns() == 1 && s.seen == 1);
        runs[why]++;
    }
    for (int i = 0; i < WHYS; i++) printf("  %s, and none of those left can be read (one or two of them, both orders, with restarts, presses, another power cut), %d times: no photo comes twice, and then those\n", WHY[i], runs[i]);
}
static void damaged(void)
{
    keeps_its_turn();
    on_three_occasions();
    nothing_readable();
    has_to_go();
}

// ---- the end of a drawing and its record ----
// The panel has completed the photo, and a moment later the flash does not work as it should, for longer than the frame may stay awake. It sleeps, looks again, and sleeps again. When
// the list can be read and written at last, that photo has had its turn, and it is not drawn again. One whose drawing did not succeed has not had it
static void kept(void)
{
    enum { NEXT, FIRST, BACK, BY_NAME, INFO, WHO };
    int runs = 0;
    for (int who = 0; who < WHO; who++) for (int order = 0; order < 4; order++) for (int kind = BAD_BLANK; kind < BAD_KINDS; kind++) for (int in = 1; in <= 3; in += 2) for (int naps = 0; naps < 3; naps++) for (int ok = 0; ok < 2; ok++) {
        uint32_t l[MOST];
        dice((uint32_t)order * 3);
        fresh(4, order > 0); work(0);
        timer();
        if (who == FIRST) until_left(0);
        left_over(l);
        if (who == BACK) show_back(&w); else if (who == BY_NAME) show_photo(&w, l[order % 2]); else if (who == INFO) show_info(&w); else show_next(&w, false);
        const uint32_t id = half();
        const int left = M.n - turns();
        assert((M.opening == id) == (who == FIRST));
        ends(id, ok);
        show_ended(&w, ok);
        in_bad_times(naps, kind, in);
        boot(CUT_RESTART);
        assert(record() && st_settled(&s) && s.glass.draw == (ok ? DRAW_IDLE : DRAW_FAILED) && s.glass.shown == (ok ? id : 0) && s.seen == turns());        // (settled: every later start finds it as well)
        const long d = draws;
        if (ok) { work(0); assert(draws == d && panel == id); assert(M.n - turns() == (who == FIRST ? 3 : left - (who == NEXT || who == BY_NAME))); }
        else { assert(M.n - turns() == left); soon(); assert(draws == d + 1 && panel == id); }
        while (!everyone()) timer();                                                               // the observer looks whether anybody comes twice
        timer();
        runs++;
    }
    printf("  %d times the flash did not work when a drawing had just ended (next photo, first of a round, previous, by name, info page; in order and mixed; eight kinds of trouble, over up to three times of sleep): what was completed counts, and nothing else\n", runs);
    // What was kept is about another drawing of the same photo, and this one has been cut off: it does not count
    show_keep_t k;
    fresh(3, false); sees(1, "start");
    show_next(&w, false); assert(half() == 2); ends(2, true); show_ended(&w, true); show_keep(&w, &k); assert(record() && k.drawn == 2 && k.ok);
    orders((uint32_t[]){ 3, 1, 2 }, 3); sees(2, "sorted"); show_photo(&w, 2); sees(2, "it is there already");
    show_next(&w, false); sees(3, "the new order"); show_photo(&w, 2); assert(half() == 2 && s.seen == 1);
    assert(!st_mount(&s, &F));
    starts(&k);
    M.running = false; M.screen = 0;
    assert(record() && s.glass.draw == DRAW_FAILED && s.seen == 1 && !had(2));
    sees(2, "once more"); show_next(&w, false); sees(1, "and on");
}

// At a computer the frame makes a pause after what did not succeed. It ends as soon as a photo can come, and with the computer
static void pausing(void)
{
    uint32_t id;
    for (int what = 0; what < 4; what++) {
        fresh(3, false); sees(1, "start"); ruin(2);
        press(); sees(3, "2 cannot be read"); press(); sees(SHOWN_NOTICE, "that is what it says");
        for (int i = 0; i < 4; i++) soon();
        assert(w.not_before - now == QUARTER);
        passes(1000);
        if (what == 0) removes(2);
        if (what == 1) upload();
        if (what == 2) orders((uint32_t[]){ 3, 1, 2 }, 3);
        show_settle(&w);
        if (what == 3) { assert(!show_time(&w, now, rtc)); continue; }                             // nothing has changed
        work(0);
        assert(panel == (what == 0 ? 1u : what == 1 ? 4u : 3u));
    }
    // the computer goes, in the middle of a pause: one try now, and from then on no pauses
    fresh(3, false); sees(1, "start"); ruin(2); timer(); assert(panel == 3); timer(); soon();
    assert(!show_time(&w, now, rtc));
    show_unplugged(&w, now); host = false;
    assert(show_time(&w, now, rtc) && takes(&id) == PICK_LATER); show_later(&w, now, host); assert(show_time(&w, now, rtc));
    // the same after drawings that failed, and while one is running
    for (int running = 0; running < 2; running++) {
        fresh(3, false); sees(1, "start"); show_next(&w, false);
        for (int i = 0; i < 2; i++) { id = half(); whole(id, false); }
        if (running) half();
        assert(running || !show_time(&w, now, rtc));
        show_unplugged(&w, now); host = false;
        if (running) whole(2, false);
        assert(show_time(&w, now, rtc) && (running || w.failures < SHOW_TRIES));
        M.stuck = 0; s.glass.stuck = 0;                                                            // (that is another rule)
    }
    puts("  the pauses at a computer: 1, 5, 15 minutes, over at once when a photo can come (deleted, sent, sorted) or when the computer has gone");
}

// So many photos that one look at all of them would take too long: the search goes on with the next call, and comes to its end
static uint32_t pictures_read(void) { uint32_t n = 0; for (int i = 0; i < SLOTS; i++) n += sim_looked[i]; return n; }
static pick_t search(uint32_t *id, int *calls)
{
    pick_t p;
    *calls = 0;
    do { assert(show_time(&w, now, rtc)); p = takes(id); assert(++*calls <= SLOTS * SHOW_READS / SHOW_READS_MOST + 2); } while (p == PICK_WAIT);
    return p;
}
static void many(void)
{
    uint32_t id; int calls, most = 0;
    for (int order = 0; order < 2; order++) for (int good = 0; good < 2; good++) {
        dice((uint32_t)order * 5);
        fresh(SLOTS, order); work(0);
        const uint32_t first = panel, last = s.id[s.round[SLOTS - 1]];
        for (int i = 0; i < SLOTS; i++) if (M.p[i].id != first && (M.p[i].id != last || !good)) ruin(M.p[i].id);
        uint32_t n = pictures_read();
        show_next(&w, false);
        pick_t p = search(&id, &calls);
        assert(good ? p == PICK_DRAW && id == last : p == PICK_LATER);
        n = pictures_read() - n;
        assert(n == (uint32_t)(SLOTS - 1 - good) * SHOW_READS + (uint32_t)good);
        if (calls > most) most = calls;
        if (good) whole(id, true); else show_later(&w, now, true);
        // somebody asks for something else in the middle of a search: it comes at once. The search then begins anew, and nobody has lost a turn
        passes(QUARTER);
        press();
        for (int i = 0; i < 3 && i < calls - 1; i++) assert(takes(&id) == PICK_WAIT);
        if (good) { show_photo(&w, first); id = half(); assert(id == first); whole(id, true); }
        show_info(&w); id = half(); assert(id == SHOWN_INFO); whole(id, true);
        show_next(&w, false);
        assert(search(&id, &calls) == PICK_LATER && s.seen == 1 + good && s.count == SLOTS);
        // the third occasion: the notice, once
        show_later(&w, now, true); passes(QUARTER);
        assert(search(&id, &calls) == PICK_DRAW && id == SHOWN_NOTICE); whole(id, true);
        for (int i = 0; i < 3; i++) { assert(search(&id, &calls) == PICK_LATER && st_unreadable(&s) == SLOTS - 1 - good && s.seen == 1 + good); show_later(&w, now, true); passes(QUARTER); }
        // and when they can be read again, each of them comes, once
        for (int i = 0; i < SLOTS; i++) if (!can_read(M.p[i].id)) ruin(M.p[i].id);
        for (int i = turns(); i < SLOTS; i++) { show_next(&w, false); work(0); passes(1000); assert(turns() == i + 1); }
        assert(everyone() && !st_unreadable(&s) && s.seen == SLOTS);
        // the round is complete. The search for the first one of the next is given up for something else: that round has not begun
        for (int i = 0; i < SLOTS; i++) if (M.p[i].id != panel) ruin(M.p[i].id);
        show_next(&w, false); assert(SLOTS < 9 || takes(&id) == PICK_WAIT);
        show_info(&w); id = half(); assert(id == SHOWN_INFO && s.seen == SLOTS);
        whole(id, true); assert(s.seen == SLOTS);
    }
    printf("  %d photos, all but one or two unreadable: %d calls at most for one search, each with at most %d readings of a picture; the last one is found, and none is lost\n", SLOTS, most, SHOW_READS_MOST);
}

// Awake at a computer for months. The milliseconds begin anew after 50 days, and after half of that a time long gone looks like one still to come. Nothing may be put off
// by that; the pause after a failure lasts as long as ever
static void months(void)
{
    fresh(4, false); sees(1, "start");
    for (int day = 0; day < 130; day++) {
        for (int h = 0; h < 24; h++) { passes(3600000); assert(show_time(&w, now, rtc)); }
        if (day % 13) continue;
        const uint32_t on = panel;
        if (day % 2) press(); else show_next(&w, false);
        whole(half(), false);
        assert(!show_time(&w, now, rtc));
        const uint32_t pause = w.not_before - now; assert(pause >= 5000 && pause <= 600000 && !show_time(&w, now + pause - 1, rtc) && show_time(&w, now + pause, rtc));
        passes(pause); work(0); assert(panel != on && !w.failures);
    }
}

// The first photo of a new round: its drawing does not succeed, and before the next try there are new photos. They belong to the round that is still open and come first,
// also over restarts. If there are none, the round begins with that photo (found by the random lives of the simulated board)
static void first_of_a_round(void)
{
    int runs = 0;
    for (int order = 0; order < 6; order++) for (int mishap = 1; mishap <= 4; mishap++) for (int more = 0; more <= 4; more++) for (int restart = 0; restart < 2; restart++) {
        uint32_t l[MOST];
        dice((uint32_t)order);
        fresh(3, order > 0); work(0); until_left(0);
        uint32_t last = panel;
        away = true;
        show_next(&w, false); work(mishap);
        const uint32_t first = s.glass.flight;
        assert(!panel && s.glass.draw == DRAW_FAILED && first != last && s.seen == 3 && s.count == 3);
        for (int i = 0; i < more; i++) { upload(); if (restart) sleeps(); }
        away = false;
        assert(left_over(l) == more);
        for (int i = 0; i < more; i++) { if (i) timer(); else { show_settle(&w); soon(); } assert(panel > 3 && s.seen == 4 + i && left_over(l) == more - 1 - i); }
        if (more) { last = panel; timer(); } else { show_settle(&w); soon(); assert(panel == first); }
        assert(panel != last && s.seen == 1 && turns() == 1);
        for (int i = 1; i < s.count; i++) { timer(); assert(turns() == i + 1); }
        assert(everyone());
        runs++;
    }
    printf("  %d times the first drawing of a new round did not succeed (both orders; panel, power, crash, restart): photos that are added then come first\n", runs);
    // it succeeds, but the photo is deleted meanwhile, and others are added: it was on the screen, so the new round has begun, and nobody comes twice before the end of it
    runs = 0;
    for (int order = 0; order < 6; order++) for (int more = 0; more <= 3; more++) for (int restart = 0; restart < 2; restart++) {
        dice((uint32_t)order);
        fresh(4, order > 0); work(0); until_left(0);
        show_next(&w, false);
        const uint32_t first = half();
        assert(M.opening == first);
        removes(first);
        for (int i = 0; i < more; i++) upload();
        whole(first, true);
        assert(s.glass.replace);
        if (restart) sleeps();
        soon();                                                                                    // it has to go from the screen
        for (int i = 1; i <= 3 + more; i++) { assert(turns() == i && panel != first); timer(); }    // timer() fails if one comes too early
        assert(turns() == 1);
        runs++;
    }
    printf("  %d times the first photo of a new round was deleted while it was being drawn, and others were added: that round has begun, and each one comes once\n", runs);
}

// R4: the screen is not as it should be (deleted photo, failed panel): that is remembered until a drawing has succeeded.
static void retry(void)
{
    months();
    first_of_a_round();
    uint32_t id; st_how_t how;
    fresh(3, false); sees(1, "start");
    removes(1); show_settle(&w);
    assert(s.glass.replace && show_wants(&w) && show_pending(&w) == 2);
    show_drop(&w);                                                                                 // battery too low
    assert(show_wants(&w));
    boot(CUT_RESTART);
    assert(s.glass.replace && show_wants(&w) && show_pending(&w) == 2);                            // still known after a restart
    for (int i = 0; i < 6; i++) {                                                                  // now the panel fails, again and again
        if (i >= SHOW_STUCK_MAX) {                                                                 // three times in a row: nothing by itself any more, a press is one try
            assert(show_gave_up(&w) && !show_wants(&w) && show_pick(&w, buf, &id, &how) == PICK_NOTHING);
            show_next(&w, false); assert(w.rq == RQ_NONE && show_pick(&w, buf, &id, &how) == PICK_NOTHING);
            if (i == 4) { w.once = true; assert(!show_gave_up(&w) && show_wants(&w)); show_settle(&w); }       // ... and so is the time for one by itself, which main.c knows (draw_again in awake_core.h)
            else press();
        } else assert(show_wants(&w) && show_pending(&w) == 2);
        id = half(); assert(id == 2);
        if (i == 4) boot(CUT_CRASH);                                                               // a crash is no better
        else { whole(id, false); assert(w.failures && w.not_before > now); }
        assert(s.glass.shown == 0 && s.glass.replace && s.glass.stuck == i + 1);
        if (i & 1) boot(CUT_RESTART);
    }
    assert(show_gave_up(&w) && show_pick(&w, buf, &id, &how) == PICK_NOTHING);
    press(); sees(2, "until it works");
    assert(!s.glass.replace && !s.glass.stuck && !show_gave_up(&w) && !show_wants(&w));
    // the battery or a restart is not the panel's fault: it is tried again as often as that happens (how soon is up to main.c, see show_retry_s)
    for (int i = 0; i < 5; i++) {
        show_next(&w, false); id = half(); assert(id == 3);
        boot(i & 1 ? CUT_RESTART : CUT_POWER);
        assert(s.glass.draw == DRAW_FAILED && !s.glass.stuck && s.glass.cut_off == i / 2 + 1 && !show_gave_up(&w) && show_wants(&w));
    }
    // one that is running is not counted as failed: at the third try the frame has not given up before it is over
    for (int i = 0; i < SHOW_STUCK_MAX; i++) {
        assert(!show_gave_up(&w)); id = half(); assert(!show_gave_up(&w));
        whole(id, i == SHOW_STUCK_MAX - 1);
    }
    assert(!s.glass.stuck && !s.glass.cut_off && s.glass.shown == 3); show_photo(&w, 2); sees(2, "back to photo 2"); show_photo(&w, 3);
    id = half(); assert(id == 3);
    removes(3);                                                                                    // deleted while it is being drawn
    whole(id, true); assert(s.glass.shown == 3 && s.glass.replace && w.rq == RQ_NEXT);
    sees(2, "replaced");
    // the record of the end cannot be written: drawn, but not counted before it is recorded
    upload(); show_next(&w, false); id = half(); assert(id == 4);
    ends(id, true); show_ended(&w, true); bad_write = 0; bad_run = 3; assert(!show_record(&w, now, true) && s.suspect); assert(!st_mount(&s, &s.f) && s.glass.draw == DRAW_RUNNING);
    assert(record() && s.glass.shown == 4);
    // the record of the beginning cannot be written: nothing is drawn, the request stays
    show_next(&w, false); bad_erase = 0; assert(takes(&id) == PICK_WAIT && s.suspect && w.rq == RQ_NEXT && w.not_before > now); alive();
    // it is reported as failed, at each of its accesses, and may still be found when the list is mounted again: the drawing that follows is the same one and counts once
    int found = 0;
    for (int k = 0; k < 4; k++) {
        fresh(3, false); sees(1, "start"); show_next(&w, false);
        for (int i = 1; i <= SHOW_STUCK_MAX; i++) {
            assert(!show_gave_up(&w));
            bad_run = 3;
            if (k & 1) bad_write = k / 2; else bad_erase = k / 2;
            assert(takes(&id) == PICK_WAIT && id == 2 && s.suspect); alive();
            found += s.glass.draw == DRAW_RUNNING;
            assert(!show_gave_up(&w)); id = half(); assert(id == 2);
            whole(id, false); assert(s.glass.stuck == i);
        }
        assert(show_gave_up(&w));
    }
    assert(found);
    // the welcome page was cut off, or the panel failed, and meanwhile there is a photo: that one comes, not the page again
    for (int cut = 0; cut < 2; cut++) {
        fresh(0, false); id = half(); assert(id == SHOWN_WELCOME);
        upload();
        if (cut) boot(CUT_POWER); else whole(id, false);
        assert(s.glass.draw == DRAW_FAILED && s.glass.flight == SHOWN_WELCOME && w.rq == RQ_NEXT);
        sees(1, "the photo instead of the welcome page");
        // the info page is wanted for itself: it is drawn again
        show_info(&w); id = half(); assert(id == SHOWN_INFO);
        boot(CUT_POWER); assert(w.rq == RQ_AGAIN); sees(SHOWN_INFO, "the info page again");
    }
    // and without a photo the welcome page is drawn again
    fresh(0, false); id = half(); assert(id == SHOWN_WELCOME);
    boot(CUT_POWER); assert(w.rq == RQ_AGAIN); sees(SHOWN_WELCOME, "the welcome page again");
    assert(show_retry_s(0) == 900 && show_retry_s(3) == 86400 && show_retry_s(200) == 86400);
    puts("  a deleted photo on the screen, a failing panel and a failing record: remembered over restarts until a drawing has succeeded");
}

static void wear(void)
{
    fresh(10, false); work(0);
    memset(erases, 0, sizeof erases);
    for (int i = 0; i < 1600; i++) { show_next(&w, false); work(0); if (i % 5 == 0) { assert(!st_mount(&s, &s.f)); show_init(&w, &s); } }
    uint32_t lo = ~0u, hi = 0, slots = 0;
    for (int i = 0; i < ST_INDEX_SECTORS; i++) { if (erases[i] < lo) lo = erases[i]; if (erases[i] > hi) hi = erases[i]; }
    for (unsigned i = ST_INDEX_SECTORS; i < SIZE / ST_SECTOR; i++) slots += erases[i];
    printf("  wear: 1600 picture changes erased each of the 16 index sectors %u..%u times and the photos %u times.\n"
           "  One change every hour for 10 years: %.0f erasures per sector (the chip is rated for 100,000)\n", lo, hi, slots, 87600.0 * hi / 1600);
    assert(hi <= 401 && hi - lo <= 1 && !slots);                   // two records for each change, each one in two sectors
}

int main(int c, char **v)
{
    static const part_t P[] = {
        PART(probes, probes), PART(orders, new_orders), PART(damaged, damaged), PART(kept, kept), PART(pausing, pausing), PART(retry, retry), PART(wear, wear), PART(many, many),
        STEPPED(life, random_life, 0, 0) };
    return sim_parts(c, v, P, sizeof P / sizeof *P);
}
