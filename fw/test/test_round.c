// SPDX-License-Identifier: MIT
// Amendment 3: every photo is shown once before any photo is shown again. The real store and the real decision code (show_core.c), a
// simulated panel, button, timer and computer, power cuts anywhere, crashes, and photos that cannot be read for a moment, for a while or for good. The check
// does not look into the store: it only watches what gets read and drawn and keeps its own list of who has had a turn.
// test_round SEED EVENTS | probes | damaged | retry | wear | many (with -DSLOTS=404: as many photos as the frame can hold)
#include "simflash.h"
#include "../main/show_core.h"

static store_t s;
static show_t w;
static uint8_t buf[ST_FRAME_BYTES];
static uint32_t now;

// ---- the observer ----
#define MOST (SLOTS < 64 ? 64 : SLOTS)
static uint32_t had[MOST], present[MOST];        // ids that had their turn in this round; ids on the frame
static int n_had, n_present;
static long draws, rounds, manual, cuts, crashes, uploads, deletions, reorders, boots, panel_failures, pauses, passed_over, returns, pages, faults, gave_up, spoils, worn, refused, meddled;
static uint32_t panel, last_photo;               // what a person sees; 0 = a mess
static uint32_t recorded;                        // the last photo of which the frame has noted that it was drawn
static uint32_t unrecorded;                      // drawn for the first time in this round, the record of that not written yet
static long twice;                               // ... and never written, because the power failed in between: the photo has its turn again
static int stuck;                                // drawings in a row that the panel did not end, not because of the power
static bool panel_dead;                          // for a while it ends none at all
static bool ended, broke;                        // it has ended one well, or not at all, and that is not recorded yet
static struct { uint32_t id, last; int times, starts, late; bool this_start; } ill[SLOTS];     // by slot: on how many separate occasions has the frame found this photo unreadable?
static uint32_t beginning;                       // the next photo, about to be drawn, not known yet whether that has been recorded
static uint32_t opening;                         // with this one a new round begins, as soon as it has been drawn. Until then the old one goes on, also for photos that arrive now
static uint32_t had_before[MOST]; static int n_had_before;       // ... and those that had their turn in the old one, in case nobody has written down that it was drawn
static bool opened;
static bool other;                               // about to be drawn is neither the next photo nor one more try: perhaps the same photo, but because somebody has asked for it

static bool in(const uint32_t *l, int n, uint32_t id) { for (int i = 0; i < n; i++) if (l[i] == id) return true; return false; }
static void put(uint32_t *l, int *n, uint32_t id) { if (!in(l, *n, id)) { assert(*n < MOST); l[(*n)++] = id; } }
static void drop(uint32_t *l, int *n, uint32_t id) { int k = 0; for (int i = 0; i < *n; i++) if (l[i] != id) l[k++] = l[i]; *n = k; }
static void gone(uint32_t id) { drop(present, &n_present, id); drop(had, &n_had, id); drop(had_before, &n_had_before, id); }
static bool everyone(void) { for (int i = 0; i < n_present; i++) if (!in(had, n_had, present[i])) return false; return true; }
static int slot_of(uint32_t id) { return s.order[st_index_of(&s, id)]; }

// A fault that is over after three readings must not be noticed at all. All others here last until somebody ends them.
static bool can_read(uint32_t id)
{
    uint32_t at = ST_INDEX_BYTES + (uint32_t)slot_of(id) * ST_SLOT_BYTES;
    if (!slot_holds(slot_of(id), id)) return false;
    for (int k = 0; k < 8; k++) if (sim_fault[k].times < 0 && sim_fault[k].at >= at && sim_fault[k].at < at + ST_SLOT_BYTES) return false;
    return true;
}
static bool given_up(uint32_t id) { int k = slot_of(id); return ill[k].id == id && ill[k].times >= ST_MISSES; }
static int n_readable(void) { int n = 0; for (int i = 0; i < n_present; i++) n += can_read(present[i]); return n; }

static void begins(uint32_t id)                  // the next photo, because somebody or the timer wants one
{
    opening = 0;
    if (in(had, n_had, id) || everyone()) {      // only now may a new round begin
        for (int i = 0; i < n_present; i++) {
            uint32_t x = present[i];
            if (in(had, n_had, x)) continue;
            if (can_read(x) || !given_up(x))
                fprintf(stderr, "photo %u again, %u is missing: shown %u flight %u draw %u seen %u of %u, had %d of %d, last %u, boots %ld cuts %ld draws %ld\n", id, x, s.glass.shown, s.glass.flight, s.glass.draw, s.seen, s.count, n_had, n_present, last_photo, boots, cuts, draws);
            assert(!can_read(x) && "a photo came again before all had their turn");
            assert(given_up(x) && "the round did not wait for a photo that could not be read");
            passed_over++;
        }
        assert(id != last_photo || n_readable() == 1);
        opening = id;
    }
}
// The drawing with which a new round was to begin has not succeeded and is repeated. Only if nobody has come since who has not had a turn. One that had been given up then
// has had its try
static void begins_again(uint32_t id)
{
    for (int i = 0; i < n_present; i++) if (!in(had, n_had, present[i]) && !given_up(present[i])) {
        fprintf(stderr, "photo %u once more, %u is new: had %d of %d\n", id, present[i], n_had, n_present);
        assert(!"a photo came again before all had their turn");
    }
}
// Something has to go from the screen, and no photo that is due can be read: the one of before comes back, without a turn. A page only if there is none
static void comes_back(uint32_t id)
{
    uint32_t latest = 0;
    for (int i = 0; i < n_present; i++) assert((in(had, n_had, present[i]) || !can_read(present[i])) && "one of these could have been shown");
    for (int i = 0; i < n_had; i++) if (can_read(had[i])) latest = had[i];
    assert(latest ? id == latest : id == SHOWN_INFO);
    assert(s.due);
    if (latest) returns++; else pages++;
}
static void drawn(uint32_t id)
{
    draws++;
    panel = id;
    if (!st_is_photo(id)) return;
    if ((opened = opening == id)) { memcpy(had_before, had, sizeof had); n_had_before = n_had; n_had = 0; opening = 0; rounds++; }
    if (in(had, n_had, id)) { manual++; }        // asked for by name, by "back", or the same one once more after a power cut
    bool turn = in(present, n_present, id) && !in(had, n_had, id);              // it may have been deleted while it was being drawn
    if (turn) put(had, &n_had, id);
    if (turn || opened) unrecorded = id;
    last_photo = id;
}
static uint32_t before[SLOTS];
static void looks(void) { memcpy(before, sim_headers, sizeof before); }
static void looked(void)                         // which ones has it tried, without success?
{
    for (int i = 0; i < n_present; i++) {
        uint32_t x = present[i];
        int k = slot_of(x);
        if (sim_headers[k] == before[k] || can_read(x)) continue;
        if (ill[k].id != x) { memset(&ill[k], 0, sizeof ill[k]); ill[k].id = x; }
        if (!ill[k].this_start || now - ill[k].last >= ST_MISS_MS) { ill[k].times++; ill[k].last = now; ill[k].this_start = true; }
    }
}
static void waits(void)                          // the round stays open: only because none of those that may come now can be read
{
    bool complete = true, any = false, late = false, reason = false;     // complete: only those are missing that have been given up. Then a new round could begin with any photo
    for (int i = 0; i < n_present; i++) if (!in(had, n_had, present[i]) && !given_up(present[i])) complete = false;
    for (int i = 0; i < n_present; i++) {
        uint32_t x = present[i];
        if (x == panel || (in(had, n_had, x) && !complete)) continue;
        any = true;
        if (can_read(x)) { assert(in(had, n_had, x) && "one of these could have been shown"); late = true; }
    }
    // The frame may notice the third occasion one pause later, because it is not told the time before, and each start may forget what was not recorded yet
    for (int i = 0; late && i < n_present; i++) if (!in(had, n_had, present[i])) { int k = slot_of(present[i]); ill[k].late += ill[k].last == now; reason |= ill[k].late <= 1 + ST_MISSES * ill[k].starts; }
    assert((!late || reason) && "it waits for ever");
    assert(any && s.due && show_wants(&w));
    pauses++;
}
static void rests(void)                          // nothing to do, by itself or because somebody has asked: nothing is due any more, either
{
    if (stuck >= SHOW_STUCK_MAX) { gave_up++; return; }
    assert(!show_wants(&w) && !s.due);
}

// ---- the frame ----
static void sync_model(void)                     // after a power cut an operation has happened or not: look which
{
    for (int i = n_present - 1; i >= 0; i--) if (st_index_of(&s, present[i]) < 0) gone(present[i]);
    for (int i = 0; i < s.count; i++) put(present, &n_present, st_id_at(&s, i));
    if (beginning && s.glass.draw == DRAW_RUNNING && s.glass.flight == beginning) begins(beginning);
    if (other && s.glass.draw == DRAW_RUNNING) opening = 0;
    beginning = 0;
    other = false;
}
static void boot(st_cut_t why)
{
    boots++;
    bad_read = bad_write = bad_erase = budget = -1;
    dead = false;
    assert(st_mount(&s, &FL) == ST_OK);
    show_init(&w, &s);
    now = 0;
    for (int i = 0; i < SLOTS; i++) { ill[i].this_start = false; ill[i].starts++; }
    if (unrecorded && s.glass.draw == DRAW_RUNNING && s.glass.flight == unrecorded) {
        if (opened) { memcpy(had, had_before, sizeof had); n_had = n_had_before; opening = unrecorded; rounds--; } else drop(had, &n_had, unrecorded);
        last_photo = recorded;
        twice++;
    }
    else if (unrecorded) recorded = unrecorded;
    unrecorded = 0;
    if (ended && s.glass.draw == DRAW_IDLE) { stuck = 0; recorded = last_photo; }                    // just in time
    else if (ended) last_photo = recorded;                                                           // nobody has written down that this one was shown: it may come once more
    if (broke && s.glass.draw == DRAW_RUNNING && why != CUT_CRASH) stuck--;                          // the frame takes the battery for the reason, and nobody can know better
    ended = broke = false;
    sync_model();
    while (st_draw_cut(&s, why)) { refused++; assert(st_mount(&s, &FL) == ST_OK); }                  // an index sector that is worn out
    show_settle(&w);
    for (int i = 0; i < s.count; i++) {
        uint32_t x = st_id_at(&s, i);
        if (!can_read(x)) continue;
        for (int k = 0; k < 3 && st_read_checked(&s, x, buf); k++) {}                             // until a short fault is over
        check(&s, x, x);
    }
}
static void once_more(void)                      // like main.c when the flash took no record: mounted again, it shows what has happened. What was not written down is forgotten
{
    refused++;
    assert(st_mount(&s, &s.f) == ST_OK);
    for (int i = 0; i < SLOTS; i++) ill[i].starts++;
    sync_model();
}
static bool alive(void)                          // false: the power failed, or a change may have happened or not
{
    if (dead) { cuts++; boot(CUT_POWER); return false; }
    if (s.suspect) { once_more(); return false; }
    return true;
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
static uint32_t upload(void)
{
    st_meta_t m = meta(s.next_id);               // picture and title follow from the id
    uint32_t id = 0, will = s.next_id;
    st_err_t e = st_add(&s, &m, frame(will), &id);
    if (e == ST_OK) { assert(id == will); put(present, &n_present, id); uploads++; }
    return id;
}
static void cure(uint32_t slot, bool all)        // faults of this slot are over
{
    for (int k = 0; k < 8; k++) if (all || (sim_fault[k].at - ST_INDEX_BYTES) / ST_SLOT_BYTES == slot) sim_fault[k].times = 0;
}
static bool removes(uint32_t id)
{
    if (rand() % 2) cure((uint32_t)slot_of(id), false);                                           // otherwise it cannot be read back as blank
    st_err_t e = st_delete(&s, id);
    if (e == ST_OK || (!dead && !s.suspect)) { assert(st_index_of(&s, id) < 0); gone(id); deletions++; }
    return alive();
}
static bool sorts(void)
{
    uint32_t ids[SLOTS]; int n = s.count;
    for (int i = 0; i < n; i++) ids[i] = st_id_at(&s, i);
    int a = rand() % n, b = (a + 1 + rand() % (n - 1)) % n;
    uint32_t t = ids[a]; ids[a] = ids[b]; ids[b] = t;
    st_err_t e = st_reorder(&s, ids, (uint32_t)n);
    bool on = alive();
    if ((on && e != ST_OK) || st_id_at(&s, a) != ids[a]) return on;
    reorders++;
    // in the fixed order a new round, of which the first photo has been shown if it is the one on the screen. In the random order the round goes on
    if (!s.shuffle) { n_had = 0; if (ids[0] == recorded) put(had, &n_had, ids[0]); }
    return on;
}
static bool empties(void) { if (st_clear(&s) == ST_OK) n_present = n_had = n_had_before = 0; return alive(); }
// The same while the panel is working, with this photo. false: the power has failed meanwhile
static bool hands;
static bool meanwhile(uint32_t id)
{
    long b = boots;
    for (int n = 1 + rand() % 4; n && b == boots; n--) {
        int what = rand() % 100;
        if (what < 40) { if (s.count < SLOTS - 1) { upload(); alive(); } }
        else if (what < 65) { if (st_index_of(&s, id) >= 0) removes(id); }
        else if (what < 80) { if (s.count) removes(st_id_at(&s, rand() % s.count)); }
        else if (what < 92) { if (s.count > 1) sorts(); }
        else if (what < 98) { st_set_shuffle(&s, !s.shuffle); alive(); }
        else empties();
        meddled++;
    }
    return b == boots;
}

// Let the frame draw what it wants to. mishap: 1 = power cut while the panel is working, 2 = the panel fails once, 3 = a crash, 4 = somebody restarts it.
// away: after that nobody waits until it has tried again, so that anything can happen in between
static bool away;
static void work(int mishap)
{
    for (int guard = 0; guard < 40 + SLOTS / 4; guard++) {
        if (dead) { alive(); mishap = 0; continue; }
        if (s.suspect) once_more();
        if (panel_dead && !mishap) mishap = rand() % 2 ? 2 : 3;
        if (w.running) { if (!show_record(&w, now, true) && !dead) continue; if (w.running) continue; bool failed = broke; recorded = last_photo; unrecorded = 0; if (ended) stuck = 0; ended = broke = false; if (failed && away) return; }
        uint32_t id, whole = 0; st_how_t how;
        show_settle(&w);
        if (!show_time(&w, now)) return;
        request_t rq = w.rq;
        bool asked = w.asked, renew = !st_is_photo(s.glass.shown) || s.glass.replace || s.glass.draw != DRAW_IDLE;
        looks();
        for (int i = 0; i < SLOTS; i++) whole -= sim_looked[i];
        pick_t p = show_pick(&w, buf, &id, &how);
        for (int i = 0; i < SLOTS; i++) whole += sim_looked[i];
        assert(whole <= SHOW_READS_MOST);
        if (rq == RQ_NEXT || rq == RQ_AGAIN) looked();             // one that somebody asked for by name is not what the round is waiting for
        if (p == PICK_NOTHING) { rests(); return; }
        if (p == PICK_WAIT) continue;
        if (p == PICK_LATER) { waits(); show_later(&w, now, true); return; }
        assert((stuck < SHOW_STUCK_MAX || asked) && "it goes on by itself although the panel does not end anything");
        if (st_is_photo(id)) assert(!memcmp(buf, frame(id), ST_FRAME_BYTES));
        if (rq == RQ_AGAIN && id != s.glass.flight) rq = RQ_NEXT;
        beginning = st_is_photo(id) && rq == RQ_NEXT && how == HOW_SHOW ? id : 0;
        other = !beginning && rq != RQ_AGAIN;
        if (!show_begin(&w, id, how, now, true)) { now += 700000; continue; }
        if (beginning) begins(id); else if (other) opening = 0; else if (opening == id) begins_again(id);
        other = false;
        if (how == HOW_INSTEAD) { assert(renew); comes_back(id); }
        beginning = 0;
        if (st_is_photo(id)) ill[slot_of(id)].id = 0;
        panel = 0;
        if (hands && rand() % 4 == 0 && !meanwhile(id)) { mishap = 0; if (away) return; continue; }
        if (mishap == 1) { mishap = 0; cuts++; boot(CUT_POWER); if (away) return; continue; }
        if (mishap == 4) { mishap = 0; boot(CUT_RESTART); if (away) return; continue; }
        if (mishap == 3) { mishap = 0; stuck++; crashes++; boot(CUT_CRASH); if (away) return; continue; }
        if (mishap == 2) { mishap = 0; stuck++; broke = true; panel_failures++; show_ended(&w, false); now += 700000; continue; }
        drawn(id);
        ended = true;
        show_ended(&w, true);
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

static void random_life(unsigned seed, long events)
{
    srand(seed);
    memset(mem, 0xFF, SIZE);
    boot(CUT_POWER);
    work(0);
    assert(panel == SHOWN_WELCOME);
    int limit = 2 + rand() % 8;
    hands = true;
    for (long k = 0; k < events; k++) {
        now += (uint32_t)rand() % 3000000;
        if (rand() % 400 == 0) limit = 1 + rand() % (SLOTS - 1);
        if (rand() % 12 == 0) budget = rand() % 3 ? rand() % 9000 : rand() % 40000;              // the power will fail soon
        if (s.count && rand() % 25 == 0) disturb(st_id_at(&s, rand() % s.count), rand() % 2);
        if (rand() % 60 == 0) cure(0, true);
        if (rand() % 30 == 0) spoil();
        if (rand() % 900 == 0) wear_out();
        if (rand() % (panel_dead ? 8 : 250) == 0) panel_dead = !panel_dead;
        int what = rand() % 100, mishap = rand() % 100;
        mishap = mishap < 4 ? 1 : mishap < 8 ? 2 : mishap < 11 ? 3 : mishap < 13 ? 4 : 0;
        away = rand() % 2;
        if (what < 45) { show_next(&w, false); work(mishap); }                                    // timer
        else if (what < 60) { for (int i = 1 + rand() % 4; i; i--) show_next(&w, true); work(mishap); }     // button, several quick presses
        else if (what < 66) { show_back(&w); work(mishap); }
        else if (what < 70 && s.count) { show_photo(&w, st_id_at(&s, rand() % s.count)); work(mishap); }
        else if (what < 72) { show_info(&w); work(mishap); }
        else if (what < 82 && s.count < limit) { upload(); if (alive() && rand() % 3 == 0 && !s.suspect) work(mishap); }
        else if (what < 87 && s.count) {
            if (removes(st_id_at(&s, rand() % s.count))) { show_settle(&w); work(mishap); }
        } else if (what < 89 && s.count > 1) sorts();
        else if (what < 91) { st_set_shuffle(&s, !s.shuffle); alive(); }
        else if (what < 95) { if (s.suspect) continue; boot(CUT_RESTART); work(0); }              // sleep, restart, update
        else if (what < 96 && rand() % 4 == 0) { if (empties()) show_settle(&w); work(0); }
        else if (st_has_work(&s)) st_scrub_step(&s);
        alive();
        if (rand() % 6 == 0) budget = -1;
        assert(s.count == n_present && (unsigned)stuck == show_stuck(&s.glass));
        if (n_present && rand() % 3 == 0 && !w.running && !panel_dead && stuck < SHOW_STUCK_MAX && n_readable() == n_present) { now += 700000; away = false; work(0); assert(panel != 0 && (!st_is_photo(panel) || in(present, n_present, panel))); }
    }
    heal();
    printf("  seed %u: %ld drawings in %ld rounds, %ld by name or again; %ld uploads, %ld deletions, %ld reorders (%ld of these changes while a photo was being drawn), %ld starts, %ld power cuts (%ld between the end of a drawing and its record), "
           "%ld panel failures, %ld crashes, %ld times at rest because of them; %ld reading faults: %ld pauses, %ld times a round ended without a photo that was given up, %ld times the photo of before came back, %ld times the info page; "
           "%ld times one copy of the list damaged, %ld index sectors worn out, %ld times no record could be written\n",
           seed, draws, rounds, manual, uploads, deletions, reorders, meddled, boots, cuts, twice, panel_failures, crashes, gave_up, faults, pauses, passed_over, returns, pages, spoils, worn, refused);
    assert(rounds > events / 60);
}

// ---- the reviewer's own counterexamples, and the rules in words ----
static uint32_t rolls[8]; static int n_rolls;
static uint32_t rolled(void) { return rolls[n_rolls++ % 8]; }
static void fresh(int n, bool shuffle)
{
    heal();
    memset(mem, 0xFF, SIZE);
    st_flash_t f = FL;
    f.random = shuffle ? rolled : NULL;
    assert(!st_mount(&s, &f));
    show_init(&w, &s);
    n_had = n_present = stuck = 0; panel = last_photo = recorded = unrecorded = opening = now = 0; ended = broke = false;
    memset(ill, 0, sizeof ill);
    if (shuffle) assert(!st_set_shuffle(&s, true));
    for (int i = 0; i < n; i++) upload();
    show_settle(&w);
}
static void sees(uint32_t id, const char *what)
{
    if ((int32_t)(w.not_before - now) > 0) now = w.not_before;
    work(0);
    if (panel != id) printf("  %s: %u on the screen, expected %u\n", what, panel, id);
    assert(panel == id);
}
static void probes(void)
{
    // three photos mixed, whatever the dice say: the first review probe got 1, 2, 1
    for (uint32_t a = 0; a < 36; a++) {
        for (int i = 0; i < 8; i++) rolls[i] = i & 1 ? a / 6 : a % 6;
        fresh(3, true); work(0);
        for (int round = 0; round < 4; round++) {
            uint32_t bits = 0, before = panel;
            for (int i = round ? 0 : (bits = 1u << panel, 1); i < 3; i++) { show_next(&w, i & 1); work(0); bits |= 1u << panel; if (!i && round) assert(panel != before); }
            assert(bits == 14);
        }
    }
    fresh(3, false); sees(1, "start");
    show_next(&w, true); show_next(&w, true); sees(3, "two quick presses");
    show_next(&w, true); sees(2, "the skipped photo comes next");
    show_next(&w, false); sees(1, "then a new round");

    fresh(3, false); sees(1, "start"); show_next(&w, true); sees(2, "next"); show_next(&w, true); sees(3, "next");
    show_next(&w, true); show_next(&w, true); show_next(&w, true); sees(1, "three presses into a new round (1, 2, 3 again): 3 is on the screen, so one further");
    show_next(&w, true); sees(2, "2 comes"); show_next(&w, true); sees(3, "and 3 has not lost its turn");

    fresh(3, false); sees(1, "start");
    show_photo(&w, 3); sees(3, "show now");
    show_next(&w, true); sees(2, "the photo that is still missing");
    show_next(&w, true); sees(1, "new round");

    fresh(3, false); sees(1, "start");
    assert(!st_reorder(&s, (uint32_t[]){ 3, 1, 2 }, 3)); n_had = 0;
    show_next(&w, false); sees(3, "reordered: the new order from its beginning");
    show_next(&w, false); sees(1, "reordered"); show_next(&w, false); sees(2, "reordered"); show_next(&w, false); sees(3, "next round");
    assert(!st_reorder(&s, (uint32_t[]){ 3, 2, 1 }, 3)); n_had = 0; put(had, &n_had, 3);
    show_next(&w, false); sees(2, "reordered: the first one is on the screen, so the second one comes"); show_next(&w, false); sees(1, "then the third one"); show_next(&w, true); sees(3, "new round");
    // random order: the list looks different, but the round goes on
    for (int i = 0; i < 8; i++) rolls[i] = (uint32_t)i;
    fresh(4, true); work(0); show_next(&w, true); work(0);
    assert(n_had == 2 && !st_reorder(&s, (uint32_t[]){ panel, 4, 3, 2, 1 }, 1) && st_id_at(&s, 0) == panel);
    show_next(&w, true); work(0); assert(n_had == 3); show_next(&w, true); work(0); assert(everyone());

    fresh(4, false); sees(1, "start"); show_next(&w, true); sees(2, "next"); show_next(&w, true); sees(3, "next");
    show_back(&w); sees(2, "back"); show_back(&w); sees(1, "back again");
    show_next(&w, true); sees(4, "after going back: on with the first one not yet shown");
    show_next(&w, true); sees(1, "new round");

    fresh(3, false); sees(1, "start"); show_info(&w); sees(SHOWN_INFO, "info page");
    show_next(&w, true); sees(1, "button on the info page: back to the same photo"); show_next(&w, true); sees(2, "next");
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
        show_next(&w, true); sees(2, "the fourth reading is right");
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
    show_next(&w, false); sees(2, "next"); assert(!st_delete(&s, 3)); drop(present, &n_present, 3); show_settle(&w); sees(2, "nothing changes on the screen");
    show_next(&w, false); sees(1, "new round without the deleted photo");
    puts("  the review's probes (1,2,1 - 1,3,1 twice - reorder) and the rules for button, page and info page");
}

// ---- photos that cannot be read (third review, S4) ----
static void ruin(uint32_t id) { mem[ST_INDEX_BYTES + slot_of(id) * ST_SLOT_BYTES + 777] ^= 4; }      // one bit of the picture. Once more: it is right again
static void dice(uint32_t a) { for (uint32_t i = 0; i < 8; i++) rolls[i] = a * 7 + i * 5; }
static void timer(void) { now += ST_MISS_MS; show_next(&w, false); work(0); }
static void soon(void) { if ((int32_t)(w.not_before - now) > 0) now = w.not_before; work(0); }     // nobody asks, only the pause is over
static void sleeps(void) { assert(!st_checkpoint(&s)); boot(CUT_RESTART); }                        // like main.c: what is known is written down before
static int left_over(uint32_t *l) { int n = 0; for (int i = 0; i < n_present; i++) if (!in(had, n_had, present[i])) l[n++] = present[i]; return n; }
static void until_left(int n) { uint32_t l[64]; for (int i = 0; left_over(l) > n; i++) { timer(); assert(i < 20); } }

// The round waits for a photo, wherever its place is, however often somebody presses, and over a restart. As soon as it can be read it comes, and nothing comes twice before
static void keeps_its_turn(void)
{
    int runs = 0;
    for (int order = 0; order < 6; order++) for (uint32_t x = 1; x <= 4; x++) for (int presses = 1; presses <= 3; presses++) for (int restart = 0; restart < 2; restart++) {
        dice((uint32_t)order);
        fresh(4, order > 0); work(0);
        if (panel == x) continue;
        ruin(x);
        for (int i = 0; n_had < 3; i++) { for (int k = 0; k < presses; k++) show_next(&w, true); work(0); assert(i < 9); }
        uint32_t last = panel;
        long p = pauses;
        for (int i = 0; i < 3; i++) { for (int k = 0; k < presses; k++) show_next(&w, true); work(0); assert(panel == last && s.seen == 3 && s.due && !in(had, n_had, x) && show_pending(&w) == x); }
        if (restart) { sleeps(); assert(s.due && s.seen == 3 && show_wants(&w)); work(0); assert(panel == last && s.seen == 3); }
        assert(pauses == p + 3 + restart && !st_unreadable(&s));
        ruin(x);
        now += ST_MISS_MS; work(0);                                                                // nobody has to ask for it
        assert(panel == x && s.seen == 4 && !s.due && !show_wants(&w) && everyone());
        show_next(&w, true); work(0);
        assert(panel != x && n_had == 1);
        runs++;
    }
    printf("  %d times one of four photos could not be read (every place, both orders, one to three presses, with a restart): it keeps its turn, and nothing comes twice before it\n", runs);
}

// Three separate occasions, then the round goes on without it. One try in every round, and as soon as that one succeeds it is a photo like the others
static void set_aside(void)
{
    fresh(3, false); sees(1, "start");
    ruin(2);
    show_next(&w, false); sees(3, "2 cannot be read");
    uint32_t first = now, tries[16]; int n = 0;
    show_next(&w, false); work(0);
    while (panel == 3) { assert(n < 16 && s.due && w.not_before > now); tries[n++] = now = w.not_before; work(0); }
    assert(panel == 1 && st_unreadable(&s) == 1 && !s.due && now - first >= 2 * ST_MISS_MS && now - first <= 3 * ST_MISS_MS);
    assert(n == 4 && tries[0] - first == 60000 && tries[1] - tries[0] == 300000 && tries[2] - tries[1] == 900000 && tries[3] - tries[2] == 900000);
    for (int round = 0; round < 3; round++) {
        timer(); assert(panel == 3);
        uint32_t looks = sim_looked[1];
        timer(); assert(panel == 1 && sim_looked[1] - looks == SHOW_READS && st_unreadable(&s) == 1);
        if (round == 1) boot(CUT_RESTART);
    }
    ruin(2);
    timer(); assert(panel == 3); timer(); assert(panel == 2 && !st_unreadable(&s) && everyone());
    timer(); assert(panel == 1); timer(); assert(panel == 2); timer(); assert(panel == 3 && everyone());
    // on battery each waking period is an occasion of its own
    fresh(3, false); sees(1, "start"); ruin(2); timer(); assert(panel == 3);
    sleeps(); work(0); show_next(&w, false); work(0); assert(panel == 3 && s.due && !st_unreadable(&s));
    sleeps(); work(0); assert(panel == 1 && st_unreadable(&s) == 1);
    // a drawing did not succeed, and when it is to be repeated the photo cannot be read any more: that is an occasion like any other
    fresh(3, false); sees(1, "start"); show_next(&w, false); work(2); soon(); assert(panel == 2);
    for (int i = 0; i < ST_MISSES; i++) {
        uint32_t id, before_; st_how_t how;
        show_photo(&w, 3); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == 3 && show_begin(&w, id, how, now, true));
        show_ended(&w, false); assert(show_record(&w, now, true) && w.rq == RQ_AGAIN);
        assert(!s.miss[slot_of(3)]);
        ruin(3); before_ = sim_looked[2];
        now += ST_MISS_MS; assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id != 3 && sim_looked[2] - before_ == SHOW_READS);
        assert(show_begin(&w, id, how, now, true) && s.miss[slot_of(3)] == 1);
        show_ended(&w, true); assert(show_record(&w, now, true));
        ruin(3);
    }
    // ... and the search that follows is a new one: x was missed in the one before, and may come now
    for (int order = 0; order < 6; order++) {
        dice((uint32_t)order);
        fresh(4, order > 0); work(0);
        uint32_t id, x = st_peek(&s, 1), y; st_how_t how;
        ruin(x); timer(); y = st_peek(&s, 1);
        assert(panel != x && y != x && s.seen == 2);
        ruin(x); show_photo(&w, y); now += 1000; assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == y && show_begin(&w, id, how, now, true));
        show_ended(&w, false); assert(show_record(&w, now, true) && w.rq == RQ_AGAIN);
        ruin(y); now += ST_MISS_MS;
        assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && how == HOW_SHOW && id != y && !in(had, n_had, id));
    }
    puts("  unreadable on three separate occasions (1, 5, 15 minutes between the tries): set aside, one try in every round, and back in line as soon as it can be read");
}

// Not one can be read: the screen stays as it is, the frame does not search for ever, and goes on when they can be read again
static void nothing_readable(void)
{
    for (int page = 0; page < 2; page++) {
        fresh(3, false); sees(1, "start");
        if (page) { show_info(&w); sees(SHOWN_INFO, "info page"); }
        for (uint32_t x = 1; x <= 3; x++) ruin(x);
        show_next(&w, false); work(0);
        for (int i = 0; i < 12; i++) { assert(panel == (page ? SHOWN_INFO : 1)); now += ST_MISS_MS; work(0); }
        assert(panel == (page ? SHOWN_INFO : 1) && st_unreadable(&s) >= 2);
        // the photo on the screen is as good as any: nothing is due before the next planned change. A page is not: the frame tries again now and then
        assert(show_wants(&w) == page && s.due == page);
        for (uint32_t x = 1; x <= 3; x++) ruin(x);
        now += ST_MISS_MS;
        if (!page) show_next(&w, false);
        work(0);
        assert(st_is_photo(panel) && panel != (page ? 0u : 1u) && !s.due);
    }
    // the photo that the round is waiting for is deleted: nothing is due any more
    fresh(2, false); sees(1, "start"); ruin(2); show_next(&w, false); work(0); assert(s.due);
    assert(!st_delete(&s, 2)); drop(present, &n_present, 2); show_settle(&w); now += ST_MISS_MS; work(0); assert(panel == 1 && !s.due && !show_wants(&w));
    puts("  no photo can be read, or the one that is due gets deleted: the screen stays, nothing is searched for ever");
}

// Something has to go from the screen while none of those that are left in the round can be read: a drawing of one of them that was cut off, a deleted photo,
// or the info page. The photo of before comes back, and that is no turn
enum { CUT_IN_HALF, DELETED, INFO_PAGE, WHYS };
static void of_before(void)
{
    static const char *WHY[] = { "a drawing was cut off", "a deleted photo", "the info page, and the timer" };
    int runs[WHYS] = { 0 };
    for (int why = 0; why < WHYS; why++) for (int order = 0; order < 6; order++) for (int unread = 1; unread <= 2; unread++) for (int more = 0; more < 6; more++) {
        uint32_t l[64], id; st_how_t how;
        dice((uint32_t)order);
        fresh(5, order > 0); work(0);
        until_left(unread);
        uint32_t expected = panel;
        if (why == CUT_IN_HALF) { show_next(&w, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && !in(had, n_had, id) && show_begin(&w, id, how, now, true)); panel = 0; }
        if (why == INFO_PAGE) { show_info(&w); work(0); assert(panel == SHOWN_INFO); }
        assert(left_over(l) == unread);
        for (int i = 0; i < unread; i++) ruin(l[i]);
        if (why == CUT_IN_HALF) boot(CUT_POWER);
        if (why == DELETED) { assert(!st_delete(&s, panel)); drop(present, &n_present, panel); drop(had, &n_had, panel); expected = had[n_had - 1]; show_settle(&w); }
        if (why == INFO_PAGE) show_next(&w, false);
        if (more == 1) { ruin(expected); expected = had[n_had - 2]; }                              // that one cannot be read either: then the one before it
        int seen = s.seen;
        if (more == 2) {                                                                          // the power fails while it is being drawn: then the ones that are due get another chance first
            assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == expected && how == HOW_INSTEAD && show_begin(&w, id, how, now, true));
            panel = 0;
            boot(CUT_POWER);
            assert(w.rq == RQ_NEXT && s.due && s.glass.draw == DRAW_FAILED);
        }
        soon();
        assert(panel == expected && s.seen == seen && left_over(l) == unread && s.due && show_wants(&w) && !s.glass.replace);
        if (more == 3) { sleeps(); assert(s.due && show_wants(&w)); work(0); }
        if (more == 4) { show_next(&w, true); show_next(&w, true); work(0); }
        if (more == 5) { show_next(&w, false); work(0); show_next(&w, true); work(0); }
        assert(panel == expected && s.seen == seen && left_over(l) == unread && s.due);
        for (int i = unread - 1; i >= 0; i--) {                                                   // now they can be read, one after the other
            if (!s.due) { show_next(&w, false); soon(); assert(s.due && panel == l[i + 1] && s.seen == seen); }
            ruin(l[i]);
            soon();
            seen++;
            assert(panel == l[i] && s.seen == seen && !s.due && !show_wants(&w));
        }
        assert(everyone());
        id = panel;
        timer();
        assert(panel != id && n_had == 1 && s.seen == 1);
        runs[why]++;
    }
    for (int i = 0; i < WHYS; i++) printf("  %s, and none of those left can be read (one or two of them, both orders, with restarts, presses, another power cut), %d times: the one of before comes back without a turn, then those\n", WHY[i], runs[i]);
}

// So many photos that one look at all of them would take too long: the search goes on with the next call, and comes to its end
static uint32_t pictures_read(void) { uint32_t n = 0; for (int i = 0; i < SLOTS; i++) n += sim_looked[i]; return n; }
static pick_t search(uint32_t *id, int *calls)
{
    st_how_t how;
    pick_t p;
    *calls = 0;
    do {
        uint32_t n = pictures_read();
        p = show_pick(&w, buf, id, &how);
        assert(pictures_read() - n <= SHOW_READS_MOST);
        assert(++*calls <= SLOTS * SHOW_READS / SHOW_READS_MOST + 2);
    } while (p == PICK_WAIT);
    return p;
}
static void many(void)
{
    uint32_t id; int calls, most = 0;
    for (int order = 0; order < 2; order++) for (int good = 0; good < 2; good++) {
        dice((uint32_t)order * 5);
        fresh(SLOTS, order); work(0);
        uint32_t first = panel, last = s.id[s.round[SLOTS - 1]];
        for (int i = 0; i < SLOTS; i++) if (present[i] != first && (present[i] != last || !good)) ruin(present[i]);
        uint32_t n = pictures_read();
        show_next(&w, false);
        pick_t p = search(&id, &calls);
        assert(good ? p == PICK_DRAW && id == last : p == PICK_LATER);
        n = pictures_read() - n;
        assert(n == (uint32_t)(SLOTS - 1 - good) * SHOW_READS + (uint32_t)good);
        if (calls > most) most = calls;
        // somebody asks for something else in the middle of a search: it comes at once. The search then begins anew, and nobody has lost a turn
        if (good) { assert(show_begin(&w, id, HOW_SHOW, now, true)); show_ended(&w, true); assert(show_record(&w, now, true)); last = 0; }
        else show_later(&w, now, true);
        now += ST_MISS_MS;
        show_next(&w, true);
        st_how_t how;
        for (int i = 0; i < 3 && i < calls - 1; i++) assert(show_pick(&w, buf, &id, &how) == PICK_WAIT);
        show_photo(&w, first);
        p = show_pick(&w, buf, &id, &how);
        assert(good ? p == PICK_DRAW && id == first : p == PICK_WAIT && w.rq == RQ_NEXT);                                    // or it is on the screen already, and another one is due
        show_info(&w); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == SHOWN_INFO);
        int seen = s.seen;
        show_drop(&w);
        show_next(&w, false);
        assert(search(&id, &calls) == PICK_LATER && s.seen == seen && s.seen == 1 + good && s.count == SLOTS);
        // after the third occasion they are all set aside: one try each, then the frame rests until the next planned change
        show_later(&w, now, true); now += ST_MISS_MS;
        for (int i = 0; i < 3 && (p = search(&id, &calls)) == PICK_LATER; i++) { show_later(&w, now, true); now += ST_MISS_MS; }
        assert((good ? p == PICK_DRAW && id == first : p == PICK_NOTHING) && st_unreadable(&s) == SLOTS - 1 - good);
        // and when they can be read again, each of them comes, once
        for (int i = 0; i < SLOTS; i++) if (!can_read(present[i])) ruin(present[i]);
        if (good) continue;
        n_had = 0; put(had, &n_had, first); now += ST_MISS_MS;
        for (int i = 1; i < SLOTS; i++) { show_next(&w, false); work(0); now += 1000; }
        assert(everyone() && !st_unreadable(&s) && s.seen == SLOTS);
        // the round is complete. The search for the first one of the next is given up for something else: that round has not begun
        for (int i = 0; i < SLOTS; i++) if (present[i] != panel) ruin(present[i]);
        show_next(&w, false); assert(show_pick(&w, buf, &id, &how) == PICK_WAIT);
        show_info(&w); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == SHOWN_INFO && show_begin(&w, id, how, now, true) && s.seen == SLOTS);
        show_ended(&w, true); assert(show_record(&w, now, true) && s.seen == SLOTS);
    }
    printf("  %d photos, all but one or two unreadable: %d calls at most for one search, each with at most %d readings of a picture; the last one is found, and none is lost\n", SLOTS, most, SHOW_READS_MOST);
}

static void damaged(void)
{
    keeps_its_turn();
    set_aside();
    nothing_readable();
    of_before();
}

// R4: the screen is not as it should be (deleted photo, failed panel): that is remembered until a drawing has succeeded.
// Awake at a computer for months. The milliseconds begin anew after 50 days, and after half of that a time long gone looks like one still to come. Nothing may be put off
// by that; the pause after a failure lasts as long as ever
static void months(void)
{
    uint32_t id; st_how_t how;
    fresh(4, false); sees(1, "start");
    for (int day = 0; day < 130; day++) {
        for (int h = 0; h < 24; h++) { now += 3600000; assert(show_time(&w, now)); }
        if (day % 13) continue;
        uint32_t before = panel;
        show_next(&w, day % 2); assert(show_time(&w, now) && show_pick(&w, buf, &id, &how) == PICK_DRAW && show_begin(&w, id, how, now, true));
        show_ended(&w, false); assert(show_record(&w, now, true) && !show_time(&w, now));
        uint32_t pause = w.not_before - now; assert(pause >= 5000 && pause <= 600000 && !show_time(&w, now + pause - 1) && show_time(&w, now + pause));
        now += pause; work(0); assert(panel != before && !w.failures);
    }
}

// The first photo of a new round: its drawing does not succeed, and before the next try there are new photos. They belong to the round that is still open and come first,
// also over restarts. If there are none, the round begins with that photo (found by the random lives of the simulated board)
static void first_of_a_round(void)
{
    int runs = 0;
    for (int order = 0; order < 6; order++) for (int mishap = 1; mishap <= 4; mishap++) for (int more = 0; more <= 4; more++) for (int restart = 0; restart < 2; restart++) {
        uint32_t l[64], first;
        dice((uint32_t)order);
        fresh(3, order > 0); work(0); until_left(0);
        uint32_t last = panel;
        away = true;
        show_next(&w, false); work(mishap);
        first = s.glass.flight;
        assert(!panel && s.glass.draw == DRAW_FAILED && first != last && s.seen == 3 && s.count == 3);
        for (int i = 0; i < more; i++) { upload(); if (restart) sleeps(); }
        away = false;
        assert(left_over(l) == more);
        for (int i = 0; i < more; i++) { if (i) timer(); else { show_settle(&w); soon(); } assert(panel > 3 && s.seen == 4 + i && left_over(l) == more - 1 - i); }
        if (more) { last = panel; timer(); } else { show_settle(&w); soon(); assert(panel == first); }
        assert(panel != last && s.seen == 1 && n_had == 1);
        for (int i = 1; i < s.count; i++) { timer(); assert(n_had == i + 1); }
        assert(everyone());
        runs++;
    }
    printf("  %d times the first drawing of a new round did not succeed (both orders; panel, power, crash, restart): photos that are added then come first\n", runs);
    // it succeeds, but the photo is deleted meanwhile, and others are added: it was on the screen, so the new round has begun, and nobody comes twice before the end of it
    runs = 0;
    for (int order = 0; order < 6; order++) for (int more = 0; more <= 3; more++) for (int restart = 0; restart < 2; restart++) {
        uint32_t first; st_how_t how;
        dice((uint32_t)order);
        fresh(4, order > 0); work(0); until_left(0);
        show_next(&w, false);
        assert(show_pick(&w, buf, &first, &how) == PICK_DRAW && show_begin(&w, first, how, now, true));
        begins(first); assert(opening == first);
        assert(!st_delete(&s, first)); gone(first);
        for (int i = 0; i < more; i++) upload();
        drawn(first); show_ended(&w, true); assert(show_record(&w, now, true) && s.glass.replace);
        recorded = last_photo; unrecorded = 0;
        if (restart) sleeps();
        soon();                                                                                    // it has to go from the screen
        for (int i = 1; i <= 3 + more; i++) { assert(n_had == i && panel != first); timer(); }      // timer() fails if one comes too early
        assert(n_had == 1);
        runs++;
    }
    printf("  %d times the first photo of a new round was deleted while it was being drawn, and others were added: that round has begun, and each one comes once\n", runs);
}

static void retry(void)
{
    months();
    first_of_a_round();
    uint32_t id; st_how_t how;
    fresh(3, false); sees(1, "start");
    assert(!st_delete(&s, 1)); drop(present, &n_present, 1); show_settle(&w);
    assert(s.glass.replace && show_wants(&w) && show_pending(&w) == 2);
    show_drop(&w);                                                                                 // battery too low
    assert(show_wants(&w));
    boot(CUT_RESTART);
    assert(s.glass.replace && show_wants(&w) && show_pending(&w) == 2);                            // still known after a restart
    for (int i = 0; i < 6; i++) {                                                                  // now the panel fails, again and again
        if (i >= SHOW_STUCK_MAX) {                                                                 // three times in a row: nothing by itself any more, a press is one try
            assert(show_gave_up(&w) && !show_wants(&w) && show_pick(&w, buf, &id, &how) == PICK_NOTHING);
            show_next(&w, false); assert(w.rq == RQ_NONE && show_pick(&w, buf, &id, &how) == PICK_NOTHING);
            show_next(&w, true);
        } else assert(show_wants(&w) && show_pending(&w) == 2);
        assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == 2 && show_begin(&w, id, how, now, false));
        if (i == 4) boot(CUT_CRASH);                                                               // a crash is no better
        else { show_ended(&w, false); assert(show_record(&w, now, false) && w.failures && w.not_before > now); }
        assert(s.glass.shown == 0 && s.glass.replace && s.glass.stuck == i + 1);
        if (i & 1) boot(CUT_RESTART);
    }
    assert(show_gave_up(&w) && show_pick(&w, buf, &id, &how) == PICK_NOTHING);
    stuck = s.glass.stuck; show_next(&w, true); sees(2, "until it works");
    assert(!s.glass.replace && !s.glass.stuck && !show_gave_up(&w) && !show_wants(&w));
    // the battery or a restart is not the panel's fault: it is tried again as often as that happens (how soon is up to main.c, see show_retry_s)
    for (int i = 0; i < 5; i++) {
        show_next(&w, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == 3 && show_begin(&w, id, how, now, false));
        boot(i & 1 ? CUT_RESTART : CUT_POWER);
        assert(s.glass.draw == DRAW_FAILED && !s.glass.stuck && s.glass.cut_off == i / 2 + 1 && !show_gave_up(&w) && show_wants(&w));
    }
    // one that is running is not counted as failed: at the third try the frame has not given up before it is over
    for (int i = 0; i < SHOW_STUCK_MAX; i++) {
        assert(!show_gave_up(&w) && show_pick(&w, buf, &id, &how) == PICK_DRAW && show_begin(&w, id, how, now, false) && !show_gave_up(&w));
        show_ended(&w, i == SHOW_STUCK_MAX - 1); assert(show_record(&w, now, false));
    }
    assert(!s.glass.stuck && !s.glass.cut_off && s.glass.shown == 3); panel = last_photo = 3; put(had, &n_had, 3); show_photo(&w, 2); sees(2, "back to photo 2"); show_photo(&w, 3);
    assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == 3);
    // deleted while it is being drawn
    assert(show_begin(&w, id, how, now, true));
    assert(!st_delete(&s, 3)); drop(present, &n_present, 3);
    panel = 3; show_ended(&w, true); assert(show_record(&w, now, true) && s.glass.shown == 3 && s.glass.replace && w.rq == RQ_NEXT);
    sees(2, "replaced");
    // the record of the end cannot be written: drawn, but not counted before it is recorded
    upload(); show_next(&w, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == 4 && show_begin(&w, id, how, now, true));
    show_ended(&w, true); bad_write = 0; assert(!show_record(&w, now, true) && s.suspect); assert(!st_mount(&s, &s.f) && s.glass.draw == DRAW_RUNNING);
    assert(show_record(&w, now, true) && s.glass.shown == 4);
    // the record of the beginning cannot be written: nothing is drawn, the request stays
    show_next(&w, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW); bad_erase = 0; assert(!show_begin(&w, id, how, now, false) && w.rq == RQ_NEXT && w.not_before);
    // it is reported as failed, at each of its accesses, and may still be found when the list is mounted again: the drawing that follows is the same one and counts once
    int found = 0;
    for (int k = 0; k < 4; k++) {
        fresh(3, false); sees(1, "start"); show_next(&w, false);
        for (int i = 1; i <= SHOW_STUCK_MAX; i++) {
            assert(!show_gave_up(&w) && show_pick(&w, buf, &id, &how) == PICK_DRAW && id == 2);
            if (k & 1) bad_write = k / 2; else bad_erase = k / 2;
            assert(!show_begin(&w, id, how, now, true) && s.suspect && !st_mount(&s, &s.f));
            found += s.glass.draw == DRAW_RUNNING;
            assert(!show_gave_up(&w) && show_pick(&w, buf, &id, &how) == PICK_DRAW && id == 2 && show_begin(&w, id, how, now, true));
            show_ended(&w, false); assert(show_record(&w, now, true) && s.glass.stuck == i);
        }
        assert(show_gave_up(&w));
    }
    assert(found);
    // the welcome page was cut off, or the panel failed, and meanwhile there is a photo: that one comes, not the page again
    for (int cut = 0; cut < 2; cut++) {
        fresh(0, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == SHOWN_WELCOME && show_begin(&w, id, how, now, true));
        upload();
        if (cut) boot(CUT_POWER); else { show_ended(&w, false); assert(show_record(&w, now, true)); }
        assert(s.glass.draw == DRAW_FAILED && s.glass.flight == SHOWN_WELCOME && w.rq == RQ_NEXT);
        sees(1, "the photo instead of the welcome page");
        // the info page is wanted for itself: it is drawn again
        show_info(&w); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == SHOWN_INFO && show_begin(&w, id, how, now, true));
        boot(CUT_POWER); assert(w.rq == RQ_AGAIN); sees(SHOWN_INFO, "the info page again");
    }
    // and without a photo the welcome page is drawn again
    fresh(0, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == SHOWN_WELCOME && show_begin(&w, id, how, now, true));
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
    setvbuf(stdout, NULL, _IOLBF, 0);            // so that what was printed before a failure can be seen
    if (c == 3) { random_life((unsigned)atoi(v[1]), atol(v[2])); return 0; }
    const char *p = c > 1 ? v[1] : "";
    if (!*p || !strcmp(p, "probes")) probes();
    if (!*p || !strcmp(p, "damaged")) damaged();
    if (!*p || !strcmp(p, "retry")) retry();
    if (!*p || !strcmp(p, "wear")) wear();
    if (!*p || !strcmp(p, "many")) many();
    puts("rounds ok");
}
