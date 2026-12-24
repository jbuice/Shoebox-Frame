// SPDX-License-Identifier: MIT
// The counterexamples of the third review on the photo store and the rounds, one part each. The same program runs on the code of version 1.2.0 (-DV12), where every
// part has to fail for the reason it names, and on the present one: tests/old/round3_store.sh. It uses only what both have, and the raw bytes of the flash.
// test_store_review3 PART. The part "progress" needs -DSLOTS=404, as many as the frame has
#include "simflash.h"
#include "../main/show_core.h"
#include <stdarg.h>

#ifdef V12                                       // what 1.2.0 does not have. It never gets as far as using it
#define COPIES 1                                 // of each record
#define PICK_LATER ((pick_t)99)
#define SHOWN_NOTICE 0xFFFFFFFBu
#define SHOW_STUCK_MAX 3
static st_err_t st_checkpoint(store_t *s) { return s->ready ? ST_OK : ST_ERR_CLOSED; }
static void show_later(show_t *w, uint32_t now_ms, bool host) { (void)host; w->not_before = now_ms; }
static st_err_t st_start_over(store_t *s, const st_flash_t *f) { return st_mount(s, f); }
#else
#define COPIES 2
#endif

static store_t s;
static show_t w;
static st_flash_t fl;
static uint8_t buf[ST_FRAME_BYTES];
static uint32_t now;

__attribute__((format(printf, 2, 3))) static void must(bool ok, const char *what, ...)
{
    if (ok) return;
    va_list a;
    va_start(a, what);
    printf("REASON ");
    vprintf(what, a);
    puts("");
    exit(1);
}

// ---- the frame ----
enum { CRASHED, POWER_CUT };
static st_err_t start(int why)                   // as main.c does it. why: what has ended the last time, in case it was drawing
{
    st_err_t e = st_mount(&s, &fl);
    show_init(&w, &s);
    now = 0;
    if (e) return e;
    assert(!st_draw_cut(&s, why));
    show_settle(&w);
    return ST_OK;
}
static void store(uint32_t seed)
{
    st_meta_t m = meta(seed);
    m.tx = (uint16_t)seed;
    assert(!st_add(&s, &m, frame(seed), NULL));
#ifdef V12
    fl.used = true;                              // since version 1.4 the store does not have to be told that: finding no list never means that there is none
#endif
}
static void stock(int n)                         // n photos have been stored, and the frame is started again
{
    heal();
    memset(mem, 0xFF, SIZE);
    memset(erases, 0, sizeof erases);
    fl = FL;
    assert(!sim_first(&s) && !start(POWER_CUT));
    for (int i = 1; i <= n; i++) store((uint32_t)i);
    assert(!start(POWER_CUT) && s.count == n);
}
static uint32_t picked;
static bool pick(void)                           // what does it want to draw? It waits as long as the frame wants to wait
{
    st_how_t how;
    for (int i = 0; i < 100; i++) {
        pick_t p = show_pick(&w, buf, &picked, &how);
        if (p == PICK_NOTHING) return false;
        if (p == PICK_LATER) { show_later(&w, now, false); now = w.not_before; }
        if (p != PICK_DRAW) continue;
        assert(show_begin(&w, picked, how, now, false));
        return true;
    }
    return false;
}
static uint32_t draw(void)                       // and draws it. 0 = nothing
{
    if (!pick()) return 0;
    show_ended(&w, true);
    assert(show_record(&w, now, false));
    return picked;
}
static uint32_t next(bool button) { show_next(&w, button); return draw(); }
static uint32_t next_photo(bool button)          // the page that says that it cannot be read may come before it, once
{
    uint32_t id = next(button);
    return id == SHOWN_NOTICE ? draw() : id;
}

// ---- damages ----
enum { FIRST_BIT, BIT, LAST_BIT, BEGINNING, ZEROS, BLANK, DAMAGES };
// The newest record gets damaged for good. which: 1 = one copy of it, 2 = the other one, 3 = both
static void spoil(int which, int damage)
{
    int copy = 0;
    for (int i = 0; i < ST_INDEX_SECTORS; i++) {
        uint8_t *p = mem + i * ST_SECTOR;
        uint32_t number;
        memcpy(&number, p + 4, 4);
        if (number != s.index_seq || !(which >> copy++ & 1)) continue;
        if (damage == FIRST_BIT) p[0] ^= 1;
        if (damage == BIT) p[1000] ^= 16;
        if (damage == LAST_BIT) p[4000] ^= 128;  // still inside the record of either version, behind everything that a glance would look at
        if (damage == BEGINNING) for (int k = 0; k < 256; k++) p[k] = (uint8_t)rand();
        if (damage == ZEROS) memset(p, 0, ST_SECTOR);
        if (damage == BLANK) memset(p, 0xFF, ST_SECTOR);
    }
    assert(copy == COPIES);
}
static uint32_t header(int slot) { return ST_INDEX_BYTES + (uint32_t)slot * ST_SLOT_BYTES + ST_HDR_OFF; }
static void misread(uint32_t at, bool error, long times) { sim_fault[0] = (sim_fault_t){ .at = at, .n = 1, .bits = 1, .error = error, .times = times }; }

// The frame goes on: what has to be erased gets erased, and there is room for a new photo with a new number
static void lives_on(st_err_t e, uint32_t used_ids)
{
    if (e) must(!st_start_over(&s, &fl), "the list is lost, and deleting everything does not help");
    for (int i = 0; st_has_work(&s); i++) must(i < 1000 && !st_scrub_step(&s), "the erasing never ends");
    for (int i = 0; i < SLOTS; i++) must(slot_blank(i), "something is left of what was in place %d", i);
    st_meta_t m = meta(77);
    uint32_t id = 0;
    must(!st_add(&s, &m, frame(77), &id) && id > used_ids, "no new photo can be stored, or it gets a number that has been used (%u)", id);
    must(!start(POWER_CUT) && s.count == 1, "the new photo is not there after a restart");
    check(&s, id, 77);
}

// ---- S2 ----
// "Delete all" was reported as done, then the newest record is damaged; before the erasing begins, or when the first ones have been erased
static void after_clear(int from, int to)
{
    int runs = 0;
    for (int steps = from; steps <= to; steps++) for (int which = 1; which < 1 << COPIES; which++) for (int damage = 0; damage < DAMAGES; damage++) {
        stock(3);
        assert(!st_clear(&s));
        for (int k = 0; k < steps; k++) assert(!st_scrub_step(&s));
        spoil(which, damage);
        st_err_t e = start(POWER_CUT);
        must(!s.count, "all photos deleted, %d steps of erasing, one record damaged: %u deleted photos are in the list again, %u of them damaged", steps, s.count, s.damaged);
        for (uint32_t id = 1; id <= 3; id++) must(st_read_checked(&s, id, buf) != ST_OK, "deleted photo %u can be read again", id);
        must(which == 3 ? e == ST_ERR_LOST : e == ST_OK, "%s copy damaged: st_mount says %d", which == 3 ? "each" : "one", e);
        lives_on(e, 3);
        runs++;
    }
    printf("  %d times damaged after \"delete all\" and %d to %d steps of erasing: no deleted photo came back, and the frame can be used\n", runs, from, to);
}
static void cleared(void) { after_clear(0, 0); }
static void erasing(void) { after_clear(1, 4); }

// One photo was deleted, and that was reported as done
static void deleted(void)
{
    int runs = 0;
    for (uint32_t gone = 1; gone <= 3; gone++) for (int which = 1; which < 1 << COPIES; which++) for (int damage = 0; damage < DAMAGES; damage++) {
        stock(3);
        assert(!st_delete(&s, gone));
        spoil(which, damage);
        st_err_t e = start(POWER_CUT);
        must(st_index_of(&s, gone) < 0, "photo %u deleted, then one record damaged: it is in the list again (%u photos, %u of them damaged)", gone, s.count, s.damaged);
        must(which == 3 ? e == ST_ERR_LOST : !e && s.count == 2, "%s copy damaged: st_mount says %d, %u photos", which == 3 ? "each" : "one", e, s.count);
        for (uint32_t id = 1; id <= 3; id++) if (id != gone) { must(slot_holds((int)id - 1, id), "photo %u, which was not deleted, has been erased", id); if (!e) check(&s, id, id); }
        runs++;
    }
    printf("  %d times damaged after one of three photos was deleted: it did not come back, and the others are untouched\n", runs);
}

// A photo was stored, and that was reported. Then its record is damaged, and its header is read wrong at the next start, but only then
static void stored(void)
{
    static const uint8_t PLACE[] = { 0, 5, 17, 30, 95, 97, 101 };          // in the header: magic, id, crc of the picture, title, its own crc, the mark for deleted ones
    int runs = 0;
    for (int which = 1; which < 1 << COPIES; which++) for (int damage = 0; damage < DAMAGES; damage++) for (unsigned k = 0; k < 2 * sizeof PLACE; k++) {
        stock(0);
        store(1);
        spoil(which, damage);
        misread(header(0) + PLACE[k / 2], k & 1, -1);
        for (int starts = 0; starts < 3; starts++) {                      // the disturbance is over after the first one
            st_err_t e = start(POWER_CUT);
            heal();
            for (int i = 0; i < 20 && !e && st_has_work(&s); i++) assert(!st_scrub_step(&s));
            must(slot_holds(0, 1), "a photo was stored, one record is damaged and its header is read wrong at the next start: the picture has been erased");
            must(which == 3 ? e == ST_ERR_LOST : !e && s.count == 1, "%s copy damaged: st_mount says %d, %u photos", which == 3 ? "each" : "one", e, s.count);
            if (!e && starts) check(&s, 1, 1);
        }
        runs++;
    }
    printf("  %d times damaged after a photo was stored, with a header that was read wrong at the next start: no byte of the picture was erased\n", runs);
}

// Nothing is left of the index, but the frame knows that there was one
static void gone(void)
{
    for (int steps = 0; steps <= 2; steps++) for (int keep = 0; keep < 2; keep++) {
        stock(3);
        if (!keep) assert(!st_clear(&s));
        for (int k = 0; k < steps; k++) assert(!st_scrub_step(&s));
        memset(mem, 0xFF, ST_INDEX_BYTES);
        st_err_t e = start(POWER_CUT);
        must(!s.count, "%s, then the whole index is gone: %u photos are in the list, taken from what is left in the flash", keep ? "three photos" : "all photos deleted", s.count);
        must(e == ST_ERR_LOST, "the whole index is gone, and st_mount says %d", e);
        lives_on(e, 3);
    }
    puts("  the whole index gone: nothing is taken for a photo, and the frame can be used after \"delete everything\"");
}

// The end of a drawing was recorded, then that record is damaged. (With both copies the list is lost: the parts above)
static void drawn(void)
{
    for (int which = 1; which < 1 << COPIES && which < 3; which++) for (int damage = 0; damage < DAMAGES; damage++) {
        stock(3);
        assert(draw() == 1 && next(false) == 2);
        spoil(which, damage);
        assert(!start(POWER_CUT));
        bool known = s.glass.shown == 2 && !show_wants(&w);
        uint32_t again = draw();
        must(known && !again, "photo 2 is on the screen, one record is damaged: the frame does not know it any more and draws photo %u by itself", again);
        must(next(false) == 3, "photo 3 does not come next");
    }
    puts("  one damaged record after a drawing: the frame knows what is on its screen");
}

// ---- S4 ----
// Two photos have been shown, and then the last one of the round is read wrong a few times: none of the others may come before it
static void turn(bool mixed, bool button)
{
    int runs = 0;
    for (int bad = 1; bad <= 32; bad++) for (int kind = 0; kind < 4; kind++) {
        stock(3);
        assert(!st_set_shuffle(&s, mixed));
        uint32_t a = draw(), b = next(button), c = 6 - a - b;
        misread(kind & 1 ? header((int)c - 1) + 20 : ST_INDEX_BYTES + (c - 1) * ST_SLOT_BYTES + 777, kind & 2, bad);
        uint32_t then = next_photo(button);
        must(then == c, "%u, %u, then photo %u is read wrong %d times: %u comes again before it", a, b, c, bad, then);
        uint32_t after = next(button);
        must(after == a || after == b, "after the round %u, %u, %u comes %u", a, b, c, after);
        runs++;
    }
    printf("  %d rounds with a last photo that is read wrong up to 32 times: it was never left out\n", runs);
}
static void in_order_timer(void) { turn(false, false); }
static void in_order_button(void) { turn(false, true); }
static void mixed_timer(void) { turn(true, false); }
static void mixed_button(void) { turn(true, true); }

// Photo 1 is on the screen, the button is pressed twice, and photo 3 cannot be read: then it has to be photo 2
static void presses(void)
{
    stock(3);
    assert(draw() == 1);
    misread(ST_INDEX_BYTES + 2 * ST_SLOT_BYTES, false, -1);
    show_next(&w, true);
    show_next(&w, true);
    uint32_t id = draw();
    must(id == 2, "two quick presses while photo 3 cannot be read: %s, although photo 2 can", id ? "another one comes" : "nothing happens");
    heal();
    must(next(true) == 3 && next(true) == 1, "then 3 and 1 have to come");
    puts("  two quick presses while the second photo from here cannot be read: the first one comes, and the other one keeps its turn");
}

// ---- S7 ----
// All photos deleted, and the frame is awake for a short time only, again and again. noted: it writes down how far it got before it falls asleep
static void progress(void)
{
    assert(SLOTS == 404);
    for (int noted = 0; noted < 2; noted++) {
        stock(SLOTS);
        assert(draw() == 1 && !st_clear(&s) && draw() == SHOWN_WELCOME);
        memset(erases, 0, sizeof erases);
        int periods = 0, blank = 0;
        while (st_has_work(&s)) {
            int left = s.to_scrub, before = blank;
            for (int k = 0; k < 8 && st_has_work(&s); k++) assert(!st_scrub_step(&s));
            if (noted) assert(!st_checkpoint(&s));
            assert(!start(POWER_CUT));
            blank = 0;
            for (int i = 0; i < SLOTS; i++) blank += slot_blank(i);
            periods++;
            must(blank > before || !st_has_work(&s), "%d photos deleted, eight steps of erasing in each waking period: still %d places erased after period %d, the first one %u times", SLOTS, blank, periods, erases[ST_INDEX_SECTORS]);
            must(!noted || s.to_scrub < left || !st_has_work(&s), "still %d to erase", left);
        }
        uint32_t most = 0;                       // each place that has been erased is written down at once: 404 records, twice, in 16 sectors
        for (int i = 0; i < SIZE / ST_SECTOR; i++) {
            if (i < ST_INDEX_SECTORS) most = erases[i] > most ? erases[i] : most;
            else must(erases[i] == 1, "sector %d has been erased %u times", i, erases[i]);
        }
        must(blank == SLOTS && !s.to_scrub && periods < 80 && most < 60, "%d places blank, %u to erase, %d periods, %u erasures of an index sector", blank, s.to_scrub, periods, most);
        printf("  %d deleted photos, eight steps in each waking period%s: all blank after %d periods, each sector erased once, those of the index at most %u times\n", SLOTS,
               noted ? ", then written down" : "", periods, most);
    }
}

// Photo 1 is on the screen, and a drawing of photo 2 does not succeed. Either of them may be visible, so it matters if one gets deleted
static void visible(void)
{
    for (int crash = 0; crash < 2; crash++) for (uint32_t gone = 1; gone <= 2; gone++) {
        stock(3);
        assert(draw() == 1);
        show_next(&w, false);
        assert(pick() && picked == 2);
        if (crash) assert(!start(CRASHED)); else { show_ended(&w, false); assert(show_record(&w, now, false)); }
        assert(!st_delete(&s, gone));
        must(s.glass.replace, "photo 1 drawn, the drawing of photo 2 fails, photo %u deleted: nobody is warned that it may still be on the screen", gone);
        assert(!start(POWER_CUT));
        must(s.glass.replace && show_wants(&w), "photo %u deleted while it may be on the screen: forgotten with the next start", gone);
        now = w.not_before;
        uint32_t id = draw();
        must(st_is_photo(id) && id != gone && !s.glass.replace && !show_wants(&w), "after a complete drawing of photo %u the warning is still there", id);
    }
    puts("  a drawing that does not succeed, then one of the two photos deleted: the warning is there, also after a restart, until another photo is drawn");
}

// ---- S8 ----
// Is the photo stored already? Its header is read wrong while the frame looks for it. later: so many photos were stored after it
static void question(void)
{
    int sure = 0, unsure = 0;
    for (int later = 0; later < SLOTS; later += SLOTS - 1) {
        stock(1 + later);
        uint32_t crc = crc32_update(0, frame(1), ST_FRAME_BYTES);
        for (int byte = 0; byte < 208; byte++) {
            st_err_t e = ST_OK;
            misread(header(0) + (uint32_t)byte / 2, byte & 1, -1);
            uint32_t id = st_find_upload(&s, 1, crc, 2, &e);
            must(id == 1 || (!id && e), "a photo is stored, but byte %d of its header is read wrong: the answer is that it is surely not there, and it will be stored twice", byte / 2);
            if (id) sure++; else unsure++;
            heal();
            must(st_find_upload(&s, 1, crc, 2, &e) == 1 && !e, "its header is read well again, and the photo is not found");
        }
        must(!st_find_upload(&s, 99, crc, 2, &(st_err_t){ 0 }), "a photo is found that was never stored");
    }
    printf("  is it stored already? With a header that is read wrong: %d times yes, %d times \"cannot tell\", never no\n", sure, unsure);
}

// ---- S3, the part of it that is decided here ----
// Every drawing ends with a crash
static void crashes(void)
{
    stock(3);
    assert(draw() == 1);
    show_next(&w, false);
    int n = 0;
    while (n < 20 && pick()) { n++; assert(!start(CRASHED)); }
    must(n < 20, "a crash in the middle of a drawing, start, the same drawing again, a crash: %d times, and it goes on by itself", n);
    must(n == SHOW_STUCK_MAX && !show_wants(&w), "%d times", n);
    must(next(true) == 2 && !show_wants(&w) && next(false) == 3, "a press of the button does not draw, or the timer does nothing after that");
    printf("  every drawing ends with a crash: after %d of them the frame rests until somebody presses the button\n", n);
}

int main(int c, char **v)
{
    static const struct { const char *name; void (*run)(void); } PART[] = {
        { "cleared", cleared }, { "erasing", erasing }, { "deleted", deleted }, { "stored", stored }, { "gone", gone }, { "drawn", drawn },
        { "in_order_timer", in_order_timer }, { "in_order_button", in_order_button }, { "mixed_timer", mixed_timer }, { "mixed_button", mixed_button }, { "presses", presses },
        { "progress", progress }, { "visible", visible }, { "question", question }, { "crashes", crashes } };
    setvbuf(stdout, NULL, _IOLBF, 0);
    for (unsigned i = 0; i < sizeof PART / sizeof PART[0]; i++) if (c == 2 && !strcmp(v[1], PART[i].name)) { srand(5); PART[i].run(); return 0; }
    fprintf(stderr, "usage: %s PART\n", v[0]);
    return 2;
}
