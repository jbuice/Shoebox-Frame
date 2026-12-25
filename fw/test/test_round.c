// SPDX-License-Identifier: MIT
// Every photo is shown once before any photo comes again: in order and mixed, with uploads, deletions, a new order, restarts, power cuts and a photo that cannot be read in between.
// The real store and the real decisions (show_core.c); the panel, the button and the computer are played here. The test keeps its own list of who has had a turn.
#include "simflash.h"
#include "../main/show_core.h"

static store_t s;
static show_t w;
static uint8_t buf[ST_FRAME_BYTES];
static uint32_t now, had[64], last, on_screen; static int n_had;
static bool by_name;                                         // "back": somebody wants to see that one again
static long draws, rounds, restarts;
static bool was(uint32_t x) { for (int i = 0; i < n_had; i++) if (had[i] == x) return true; return false; }

static void restart(st_cut_t why)
{
    show_keep_t k = { 0 };
    if (why != CUT_POWER) show_keep(&w, &k);
    heal();
    assert(!st_mount(&s, &FL));
    show_init(&w, &s); show_kept(&w, &k);
    now = 0; restarts++;
    if (!w.running && s.glass.draw == DRAW_RUNNING) assert(!st_draw_cut(&s, why));
}
static bool sick(uint32_t x) { const int at = st_index_of(&s, x); return sick_n && at >= 0 && (sick_at - ST_INDEX_BYTES) / ST_SLOT_BYTES == s.order[at]; }
static void drawn(uint32_t x)                                // the panel shows it: may it have come now?
{
    draws++;
    on_screen = x;
    if (!st_is_photo(x)) return;
    int left = 0;
    for (int i = 0; i < s.count; i++) left += !was(st_id_at(&s, i));
    if (!left) { assert((x != last || s.count == 1) && "a new round begins with another photo"); n_had = 0; rounds++; }
    else assert((!was(x) || by_name) && "a photo came again before all had their turn");
    if (!was(x)) had[n_had++] = x;
    last = x;
}
// Whatever is due gets drawn. mishap: 1 the power fails while the panel works, 2 the panel fails, 3 a crash
static void work(int mishap)
{
    for (int turn = 0; turn < 60; turn++) {
        uint32_t x; st_how_t how;
        if (w.running) { assert(show_record(&w, now, true)); continue; }
        show_settle(&w);
        if (!show_time(&w, now, now * 1000ull)) return;
        const pick_t p = show_pick(&w, buf, &x, &how);
        if (p == PICK_LATER) { assert(sick_n); show_later(&w, now, true); return; }
        if (p == PICK_WAIT) continue;
        if (p == PICK_NOTHING) return;
        if (st_is_photo(x)) assert(!sick(x) && !memcmp(buf, picture(x), ST_FRAME_BYTES));
        assert(show_begin(&w, x, how, now, true));
        now += 18000;
        if (mishap == 1 || mishap == 3) { restart(mishap == 1 ? CUT_POWER : CUT_CRASH); mishap = 0; continue; }
        if (mishap != 2) drawn(x);
        show_ended(&w, mishap != 2);
        if (mishap == 2) now += 700000;
        mishap = 0;
    }
    assert(!"it never comes to rest");
}
static void upload(void) { uint32_t x; assert(!add(&s, s.next_id, &x)); }
static void empty_frame(int photos, bool mixed)
{
    heal(); memset(mem, 0xFF, SIZE); first_list(&s); show_init(&w, &s); now = 0; n_had = 0; last = on_screen = 0;
    for (int i = 0; i < photos; i++) upload();
    if (mixed) assert(!st_set_shuffle(&s, true));
    work(0);
}
static void next(bool button) { show_next(&w, button); work(0); }

static void in_order(void)
{
    empty_frame(5, false);
    for (int i = 0; i < 20; i++) { assert(on_screen == st_id_at(&s, i % 5)); next(false); }
    for (int i = 0; i < 2; i++) show_next(&w, true);         // two presses while it is busy: two photos further, and the one in between stays in line
    work(0);
    assert(on_screen == st_id_at(&s, 2));
    by_name = true; show_back(&w); work(0); by_name = false;
    assert(on_screen == st_id_at(&s, 0));
    empty_frame(1, false);
    next(true);                                              // a single photo stays
    assert(on_screen == st_id_at(&s, 0));
}
static void lives(void)                                      // whatever happens in between, the rule in drawn() holds
{
    for (int seed = 1; seed <= 24; seed++) {
        srand((unsigned)seed);
        empty_frame(1 + seed % 7, seed % 2);
        for (int event = 0; event < 250; event++) {
            const int what = rand() % 100;
            now += 1000 * (uint32_t)(rand() % 4000);
            if (what < 8) { if (s.count < SLOTS - 1) upload(); }
            else if (what < 14) { if (s.count > 1) { const uint32_t x = st_id_at(&s, rand() % s.count); assert(!st_delete(&s, x)); while (st_has_work(&s)) assert(!st_scrub_step(&s)); } }
            else if (what < 16) { if (s.count > 1) { const uint32_t x = st_id_at(&s, s.count - 1); assert(!st_reorder(&s, &x, 1)); n_had = 0; if (x == on_screen) had[n_had++] = x; } }
            else if (what < 18) assert(!st_set_shuffle(&s, !s.shuffle));
            else if (what < 26) restart(what % 2 ? CUT_RESTART : CUT_POWER);
            else show_next(&w, what % 2);
            work(rand() % 12 ? 0 : 1 + rand() % 3);
        }
    }
    printf("  %ld pictures in %ld rounds, %ld restarts: none came again before all had their turn\n", draws, rounds, restarts);
}
static void one_unreadable(void)                             // it stays in line, the others come first, and then a page says so once. As soon as it can be read it has its turn
{
    empty_frame(4, false);
    const uint32_t bad = st_id_at(&s, 1);
    sick_at = ST_INDEX_BYTES + (uint32_t)s.order[1] * ST_SLOT_BYTES + 777; sick_n = 1; sick_noise = true;
    next(true); assert(on_screen == st_id_at(&s, 2));
    next(true); assert(on_screen == st_id_at(&s, 3));
    next(true); assert(on_screen == SHOWN_NOTICE && !was(bad));
    const long d = draws;
    for (int i = 0; i < 5; i++) { now += 900000; work(0); }
    assert(draws == d);
    sick_n = 0; now += 900000; work(0);
    assert(on_screen == bad && n_had == 4);
}
static void broken_panel(void)                               // it gives up after some drawings that did not end, and does not wear the panel out
{
    empty_frame(3, false);
    show_next(&w, false);
    for (int i = 0; i < 30; i++) { work(2); now += 900000; }
    assert(show_gave_up(&w));
    next(true);                                              // the button draws once, and with a panel that works again everything goes on
    assert(!show_gave_up(&w) && st_is_photo(on_screen));
}
int main(void) { in_order(); lives(); one_unreadable(); broken_panel(); puts("rounds ok"); }
