// SPDX-License-Identifier: MIT
// Amendment 3: every photo is shown once before any photo is shown again. The real store and the real decision code (show_core.c), a
// simulated panel, button, timer and computer, and power cuts anywhere. The check does not look into the store: it only watches what
// gets drawn and keeps its own list of who has had a turn.
// test_round SEED EVENTS | probes | damaged | retry | wear
#include "simflash.h"
#include "../main/show_core.h"

static store_t s;
static show_t w;
static uint8_t buf[ST_FRAME_BYTES];
static uint32_t now;

// ---- the observer ----
static uint32_t had[64], present[64];            // ids that had their turn in this round; ids on the frame
static int n_had, n_present;
static long draws, rounds, manual, cuts, uploads, deletions, reorders, boots, panel_failures;
static uint32_t panel, last_photo;               // what a person sees; 0 = a mess
static uint32_t unrecorded;                      // drawn for the first time in this round, the record of that not written yet
static long twice;                               // ... and never written, because the power failed in between: the photo has its turn again

static bool in(const uint32_t *l, int n, uint32_t id) { for (int i = 0; i < n; i++) if (l[i] == id) return true; return false; }
static void put(uint32_t *l, int *n, uint32_t id) { if (!in(l, *n, id)) { assert(*n < 64); l[(*n)++] = id; } }
static void drop(uint32_t *l, int *n, uint32_t id) { for (int i = 0; i < *n; i++) if (l[i] == id) { l[i] = l[--*n]; return; } }
static bool everyone(void) { for (int i = 0; i < n_present; i++) if (!in(had, n_had, present[i])) return false; return true; }

static void begins(uint32_t id, request_t rq)
{
    if (!st_is_photo(id) || rq != RQ_NEXT) return;
    if (everyone()) {                            // only now may a new round begin
        assert(id != last_photo || n_present == 1);
        n_had = 0;
        rounds++;
    }
    if (in(had, n_had, id)) fprintf(stderr, "photo %u again: shown %u flight %u draw %u seen %u of %u, had %d of %d, last %u, boots %ld cuts %ld draws %ld\n", id, s.glass.shown, s.glass.flight, s.glass.draw, s.seen, s.count, n_had, n_present, last_photo, boots, cuts, draws);
    assert(!in(had, n_had, id) && "a photo came again before all had their turn");
}
static void drawn(uint32_t id)
{
    draws++;
    panel = id;
    if (!st_is_photo(id)) return;
    if (in(had, n_had, id)) { manual++; }     // asked for by name, by "back", or the same one once more after a power cut
    if (in(present, n_present, id) && !in(had, n_had, id)) { put(had, &n_had, id); unrecorded = id; }
    last_photo = id;
}

// ---- the frame ----
static void sync_model(void)                     // after a power cut an operation has happened or not: look which
{
    for (int i = n_present - 1; i >= 0; i--) if (st_index_of(&s, present[i]) < 0) { uint32_t x = present[i]; drop(present, &n_present, x); drop(had, &n_had, x); }
    for (int i = 0; i < s.count; i++) put(present, &n_present, st_id_at(&s, i));
    if (n_present && everyone() && s.seen < s.count && s.glass.draw != DRAW_IDLE) n_had = 0;       // the new round had been recorded, its first drawing not finished
}
static void boot(void)
{
    boots++;
    heal();
    assert(st_mount(&s, &FL) == ST_OK);
    show_init(&w, &s);
    now = 0;
    if (unrecorded && s.glass.draw == DRAW_RUNNING && s.glass.flight == unrecorded) { drop(had, &n_had, unrecorded); twice++; }
    unrecorded = 0;
    sync_model();
    assert(st_draw_cut(&s, true) == ST_OK);
    show_settle(&w);
    for (int i = 0; i < s.count; i++) { uint32_t x = st_id_at(&s, i); check(&s, x, x); }
}
static bool alive(void) { if (dead) { cuts++; boot(); return false; } return true; }

// Let the frame draw what it wants to. mishap: 1 = power cut while the panel is working, 2 = the panel fails once
static void work(int mishap)
{
    for (int guard = 0; guard < 40; guard++) {
        if (dead) { alive(); mishap = 0; continue; }
        if (s.suspect) { assert(!budget || st_mount(&s, &s.f) == ST_OK); }
        if (w.running) { if (!show_record(&w, now, true) && !dead) continue; if (w.running) continue; unrecorded = 0; }
        uint32_t id; st_how_t how;
        show_settle(&w);
        request_t rq = w.rq;
        pick_t p = show_pick(&w, buf, &id, &how);
        if (p == PICK_NOTHING) return;
        if (p == PICK_WAIT) continue;
        if (st_is_photo(id)) assert(!memcmp(buf, frame(id), ST_FRAME_BYTES));
        if (!show_begin(&w, id, how, now, true)) continue;
        begins(id, rq == RQ_AGAIN && id != s.glass.flight ? RQ_NEXT : rq);
        panel = 0;
        if (mishap == 1) { mishap = 0; cuts++; boot(); continue; }
        if (mishap == 2) { mishap = 0; panel_failures++; show_ended(&w, false); now += 700000; continue; }
        drawn(id);
        show_ended(&w, true);
    }
    assert(!"the frame never comes to rest");
}

static uint32_t upload(void)
{
    st_meta_t m = meta(s.next_id);               // picture and title follow from the id
    uint32_t id = 0, will = s.next_id;
    st_err_t e = st_add(&s, &m, frame(will), &id);
    if (e == ST_OK) { assert(id == will); put(present, &n_present, id); uploads++; }
    return id;
}

static void random_life(unsigned seed, long events)
{
    srand(seed);
    memset(mem, 0xFF, SIZE);
    boot();
    work(0);
    assert(panel == SHOWN_WELCOME);
    int limit = 2 + rand() % 8;
    for (long k = 0; k < events; k++) {
        if (rand() % 400 == 0) limit = 1 + rand() % (SLOTS - 1);
        if (rand() % 12 == 0) budget = rand() % 3 ? rand() % 9000 : rand() % 40000;              // the power will fail soon
        int what = rand() % 100, mishap = rand() % 100;
        mishap = mishap < 4 ? 1 : mishap < 7 ? 2 : 0;
        if (what < 45) { show_next(&w, false); work(mishap); }                                    // timer
        else if (what < 60) { for (int i = 1 + rand() % 4; i; i--) show_next(&w, true); work(mishap); }     // button, several quick presses
        else if (what < 66) { show_back(&w); work(mishap); }
        else if (what < 70 && s.count) { show_photo(&w, st_id_at(&s, rand() % s.count)); work(mishap); }
        else if (what < 72) { show_info(&w); work(mishap); }
        else if (what < 82 && s.count < limit) { upload(); if (alive() && rand() % 3 == 0 && !s.suspect) work(mishap); }
        else if (what < 87 && s.count) {
            uint32_t id = st_id_at(&s, rand() % s.count);
            if (st_delete(&s, id) == ST_OK) { drop(present, &n_present, id); drop(had, &n_had, id); deletions++; }
            if (alive()) { show_settle(&w); work(mishap); }
        } else if (what < 89 && s.count > 1) {
            uint32_t ids[SLOTS], old[SLOTS]; int n = s.count;
            for (int i = 0; i < n; i++) ids[i] = old[i] = st_id_at(&s, i);
            int a = rand() % n, b = (a + 1 + rand() % (n - 1)) % n;
            uint32_t t = ids[a]; ids[a] = ids[b]; ids[b] = t;
            st_err_t e = st_reorder(&s, ids, (uint32_t)n);
            bool on = alive();
            if (!on || e == ST_OK) { if (st_id_at(&s, a) == ids[a]) { n_had = 0; reorders++; } }
        } else if (what < 91) { st_set_shuffle(&s, !s.shuffle); alive(); }
        else if (what < 95) { if (s.suspect) continue; boot(); work(0); }                         // sleep, restart, update
        else if (what < 96 && rand() % 4 == 0) { if (st_clear(&s) == ST_OK) n_present = n_had = 0; if (alive()) show_settle(&w); work(0); }
        else if (st_has_work(&s)) st_scrub_step(&s);
        alive();
        if (!dead && s.suspect) assert(st_mount(&s, &s.f) == ST_OK);
        if (rand() % 6 == 0) budget = -1;
        assert(s.count == n_present && s.damaged == 0);
        if (n_present && rand() % 3 == 0 && !w.running) assert(panel != 0);
    }
    heal();
    printf("  seed %u: %ld drawings in %ld rounds, %ld by name or again; %ld uploads, %ld deletions, %ld reorders, %ld starts, %ld power cuts (%ld between the end of a drawing and its record), %ld panel failures\n",
           seed, draws, rounds, manual, uploads, deletions, reorders, boots, cuts, twice, panel_failures);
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
    n_had = n_present = 0; panel = last_photo = 0;
    if (shuffle) assert(!st_set_shuffle(&s, true));
    for (int i = 0; i < n; i++) upload();
    show_settle(&w);
}
static void sees(uint32_t id, const char *what)
{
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

    fresh(4, false); sees(1, "start"); show_next(&w, true); sees(2, "next"); show_next(&w, true); sees(3, "next");
    show_back(&w); sees(2, "back"); show_back(&w); sees(1, "back again");
    show_next(&w, true); sees(4, "after going back: on with the first one not yet shown");
    show_next(&w, true); sees(1, "new round");

    fresh(3, false); sees(1, "start"); show_info(&w); sees(SHOWN_INFO, "info page");
    show_next(&w, true); sees(1, "button on the info page: back to the same photo"); show_next(&w, true); sees(2, "next");
    show_info(&w); sees(SHOWN_INFO, "info page"); show_next(&w, false); sees(3, "timer on the info page: the next photo");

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

// A photo that cannot be read must neither stop the round nor count as shown.
static void damaged(void)
{
    fresh(4, false); sees(1, "start");
    mem[ST_INDEX_BYTES + 1 * ST_SLOT_BYTES + 777] ^= 4;                                            // photo 2
    show_next(&w, false); sees(3, "2 is damaged"); show_next(&w, false); sees(4, "next");
    show_next(&w, false); drop(present, &n_present, 2); sees(1, "tried once more at the end of the round, then the next round begins");
    mem[ST_INDEX_BYTES + 1 * ST_SLOT_BYTES + 777] ^= 4;
    show_next(&w, false); put(present, &n_present, 2); sees(2, "readable again: takes part again");
    for (int i = 0; i < 4; i++) mem[ST_INDEX_BYTES + i * ST_SLOT_BYTES + 777] ^= 4;
    show_next(&w, false); work(0); assert(panel == 2);                                             // nothing readable: the screen stays
    puts("  a damaged photo is passed over and tried again later");
}

// R4: the screen is not as it should be (deleted photo, failed panel): that is remembered until a drawing has succeeded.
static void retry(void)
{
    uint32_t id; st_how_t how;
    fresh(3, false); sees(1, "start");
    assert(!st_delete(&s, 1)); drop(present, &n_present, 1); show_settle(&w);
    assert(s.glass.replace && show_wants(&w) && show_pending(&w) == 2);
    show_drop(&w);                                                                                 // battery too low
    assert(show_wants(&w));
    boot();
    assert(s.glass.replace && show_wants(&w) && show_pending(&w) == 2);                            // still known after a restart
    for (int i = 0; i < 5; i++) {                                                                  // now the panel fails, again and again
        assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == 2 && show_begin(&w, id, how, now, false));
        show_ended(&w, false); assert(show_record(&w, now, false));
        assert(s.glass.shown == 0 && s.glass.replace && show_wants(&w) && show_pending(&w) == 2 && w.failures && w.not_before > now);
        if (i & 1) boot();
    }
    sees(2, "until it works");
    assert(!s.glass.replace && !show_wants(&w));
    // deleted while it is being drawn
    show_next(&w, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == 3 && show_begin(&w, id, how, now, true));
    assert(!st_delete(&s, 3)); drop(present, &n_present, 3);
    panel = 3; show_ended(&w, true); assert(show_record(&w, now, true) && s.glass.shown == 3 && s.glass.replace && w.rq == RQ_NEXT);
    sees(2, "replaced");
    // the record of the end cannot be written: drawn, but not counted before it is recorded
    upload(); show_next(&w, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == 4 && show_begin(&w, id, how, now, true));
    show_ended(&w, true); bad_write = 0; assert(!show_record(&w, now, true) && s.suspect); assert(!st_mount(&s, &s.f) && s.glass.draw == DRAW_RUNNING);
    assert(show_record(&w, now, true) && s.glass.shown == 4);
    // the record of the beginning cannot be written: nothing is drawn, the request stays
    show_next(&w, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW); bad_erase = 0; assert(!show_begin(&w, id, how, now, false) && w.rq == RQ_NEXT && w.not_before);
    // the welcome page was cut off, or the panel failed, and meanwhile there is a photo: that one comes, not the page again
    for (int cut = 0; cut < 2; cut++) {
        fresh(0, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == SHOWN_WELCOME && show_begin(&w, id, how, now, true));
        upload();
        if (cut) boot(); else { show_ended(&w, false); assert(show_record(&w, now, true)); }
        assert(s.glass.draw == DRAW_FAILED && s.glass.flight == SHOWN_WELCOME && w.rq == RQ_NEXT);
        sees(1, "the photo instead of the welcome page");
        // the info page is wanted for itself: it is drawn again
        show_info(&w); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == SHOWN_INFO && show_begin(&w, id, how, now, true));
        boot(); assert(w.rq == RQ_AGAIN); sees(SHOWN_INFO, "the info page again");
    }
    // and without a photo the welcome page is drawn again
    fresh(0, false); assert(show_pick(&w, buf, &id, &how) == PICK_DRAW && id == SHOWN_WELCOME && show_begin(&w, id, how, now, true));
    boot(); assert(w.rq == RQ_AGAIN); sees(SHOWN_WELCOME, "the welcome page again");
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
    assert(hi <= 201 && hi - lo <= 1 && !slots);
}

int main(int c, char **v)
{
    if (c == 3) { random_life((unsigned)atoi(v[1]), atol(v[2])); return 0; }
    const char *p = c > 1 ? v[1] : "";
    if (!*p || !strcmp(p, "probes")) probes();
    if (!*p || !strcmp(p, "damaged")) damaged();
    if (!*p || !strcmp(p, "retry")) retry();
    if (!*p || !strcmp(p, "wear")) wear();
    puts("rounds ok");
}
