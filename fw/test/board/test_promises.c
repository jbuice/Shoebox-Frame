// SPDX-License-Identifier: MIT
// The rules of docs/DESIGN.md, section 1, on the simulated board: what the reviewers have found against each of them, and what else is like it. Everything is seen from the outside: what is on the panel,
// what the frame answers over USB, how long it is awake. So the same stories can be told with the firmware of version 1.3.0 (build.sh OUTPUT SOURCES), and with -old each of them has to fail there,
// for the reason it was written for. usage: promises [-v] [-old] [STORY ...]
#include "story.h"
#define NEVER UINT64_MAX
#define OWN(type) ((type *)W->own)               // what a story remembers over the starts of the frame

static uint8_t *place_of(int number)             // where the picture of this photo is in the flash
{
    const uint32_t mark = photo_number((uint32_t)number);
    for (int s = 0; s < 404; s++) { uint8_t *p = W->flash + PHOTOS_OFFSET + 0x10000 + s * 0x8000; if (!memcmp(p, &mark, 4) && p[0x7800] != 0xFF) return p; }
    return NULL;
}
static void hide(int number, uint64_t from, uint64_t to)        // this photo cannot be read in this time
{
    const uint8_t *p = place_of(number); EXPECT(p, "photo %d is not in the flash: the story needs it", number);
    world_lie(from, to, (uint32_t)(p - W->flash), 30000, LIE_NOISE);
}
static uint32_t crc_of_all(void) { return crc32_update(crc32_update(0, W->flash + CFG_OFFSET, CFG_SIZE), W->flash + PHOTOS_OFFSET, 0x10000 + 404 * 0x8000); }
static void alone_with(int n, const char *set) { begin(n, set); run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now"); world_keep(n < 8 ? 10 : 404); }

// ---- S-A: a deleted photo never comes back. S-C: what reads as blank, as noise or not at all is never "empty" ----
// The computer deletes something, or gives another order. The frame says that it is done, and is reset at once. At the next start the flash does not say what it holds: the list of photos, the
// settings, or both; until the first photo has been looked at, three times, for one second, five, or an hour. Then it is right again
enum { THEM_ALL, NUMBER_2, ON_SCREEN, NEW_ORDER };
static const char *const DONE[] = { "all photos were deleted", "photo 2 was deleted", "the photo on the screen was deleted", "a new order was made" };
typedef struct { int did, what, how, how_long, n, left[4]; uint64_t at; } deal_t;
static void same_list(const char *when, bool may_be_silent)
{
    uint32_t id[404]; int no[404]; const deal_t *d = OWN(deal_t); const int n = list(id, no);
    if (n < 0) { EXPECT(may_be_silent, "the list cannot be read any more, although nothing is wrong with it (%s, %s)", DONE[d->did], when); return; }
    for (int i = 0, k; i < n; i++) { for (k = 0; k < d->n && d->left[k] != no[i]; k++) { } EXPECT(k < d->n, "photo %d is in the list again, but it was deleted (%s, %s)", no[i], DONE[d->did], when); }
    EXPECT(n == d->n, "%d photos in the list, there should be %d (%s, %s)", n, d->n, DONE[d->did], when);
    for (int i = 0; i < n; i++) EXPECT(no[i] == d->left[i], "another order than the one that was confirmed (%s)", when);
}
static void deletes_and_resets(void)
{
    deal_t *d = OWN(deal_t);
    if (W->now < ALONE) { load(); return; }
    if (W->step < 100) {
        wait_idle(); W->step = 100; int s = -1, gone = 0;
        if (d->did == THEM_ALL) { s = ask(0x32, "ERASE-ALL-PHOTOS", 16); d->n = 0; }
        else if (d->did == NEW_ORDER) { uint8_t p[12]; wr32(p, id_of(3)); wr32(p + 4, id_of(1)); wr32(p + 8, id_of(2)); s = ask(0x31, p, 12); d->n = 3; memcpy(d->left, (int[]){ 3, 1, 2 }, 12); }
        else {
            uint32_t id[404]; int no[404]; EXPECT(!ask(1, NULL, 0), "no INFO"); const uint32_t shown = (uint32_t)strtoul(strstr((char *)answer, "\"shown\":") + 8, NULL, 10); const int n = list(id, no);
            gone = 2; for (int i = 0; d->did == ON_SCREEN && i < n; i++) if (id[i] == shown) gone = no[i];
            s = delete_photo(gone); d->n = 0; for (int i = 0; i < n; i++) if (no[i] != gone) d->left[d->n++] = no[i];
        }
        EXPECT(!s, "not done: %d", s); d->at = W->now;
        const uint64_t to = W->now + (const uint64_t[]){ DAY, DAY, 1300000, 6 * SEC, HOUR }[d->how_long];          // (the start takes 0.3 s of it)
        for (int k = 0; k < 2; k++) if (d->what >> k & 1) {
            world_lie(W->now, to, k ? CFG_OFFSET : PHOTOS_OFFSET, k ? CFG_SIZE : 0x10000, d->how);
            if (d->how_long == 0) W->lie[W->lies - 1].until_photos = true;
            if (d->how_long == 1) W->lie[W->lies - 1].times = k ? 6 : 40;                                          // enough for the first look at a start, not for more
        }
        hard_reset_now();
    }
    if (W->step == 100) { pause_us(2 * SEC); for (int i = 0; i < 6; i++, pause_us(2 * SEC)) same_list("right after it", true); W->step = 101; if (d->how_long < 4) W->lies = 0; hard_reset_now(); }
    if (W->step == 101) { pause_us(2 * SEC); same_list("one more start later", W->lies); W->step = 102; }
}
static void deleted(int part)
{
    int n = 0; alone_with(3, "interval=3600");
    for (int how_long = 0; how_long < 5; how_long++) for (int what = 1; what < 4; what++) for (int how = LIE_BLANK; how <= LIE_ERROR; how++, n++) {
        world_back(); *OWN(deal_t) = (deal_t){ .did = part, .what = what, .how = how, .how_long = how_long };
        const uint64_t t = W->now + 10 * SEC; plug(t, t + 120 * SEC, COMPUTER); press(t + 2 * SEC, 200000); computer = deletes_and_resets; run(t + 12 * HOUR); sound();
        const deal_t *d = OWN(deal_t); EXPECT(W->step == 102, "the frame did not answer (step %d)", W->step);
        for (int i = 0; i < W->pics; i++) if (W->pic[i].at > d->at + 20 * SEC && PHOTO(i)) { int k = 0; while (k < d->n && d->left[k] != PHOTO(i)) k++; EXPECT(k < d->n, "photo %d is on the screen again, but it was deleted (%s)", PHOTO(i), DONE[part]); }
        EXPECT(!d->n || pictures(t + 2 * HOUR, t + 12 * HOUR) >= 8, "only %d pictures in ten hours after it (%s)", pictures(t + 2 * HOUR, t + 12 * HOUR), DONE[part]);
    }
    SAID("  %s, and after a reset the flash hides the list, the settings or both, in %d ways: nothing comes back, nothing is lost\n", DONE[part], n);
}

// The first installation, and a computer is there from the beginning. The photo memory holds bytes of the original software, or whole photos of ours that are in no list any more. In the first seconds the
// power fails or the frame is reset, at any moment; or the flash does not say what it holds, or takes nothing. The frame goes back to the software before, or it begins with an empty list, and it never says
// that photos are lost. It takes one only when that will hold
static void first_visit(void)
{
    if (W->step >= 1000) { uint32_t id[404]; int no[404]; pause_us(3 * SEC); EXPECT(list(id, no) == 1 && no[0] == 1, "one photo was sent, another list is there after a reset"); W->step = 2000; return; }
    for (int i = 0, s, *sent = OWN(int); W->step < 1000; i++, pause_us(100000)) {
        EXPECT(shows("\"lost\":false"), "a frame that never had a photo says that its photos are lost"); EXPECT(number("photos") <= *sent, "%ld photos on a frame that never got one", number("photos"));
        if (W->lies && W->lie[0].to > W->now + 10 * SEC && i > 200) return;                                      // it is never going to be better
        EXPECT(i < 600, "it takes no photo within a minute: %.900s", answer); *sent = 1; s = upload(1); EXPECT(!s || s == 7, "a photo for a frame that is still starting: status %d", s); if (!s) W->step = 1000; else if (W->ota == ESP_OTA_IMG_PENDING_VERIFY) *sent = 0;
    }
    EXPECT(shows("\"store\":\"ok\"") && number("photos") == 1, "after the first photo: %.900s", answer); hard_reset_now();
}
static void first(int part)
{
    static const char *const WHAT[] = { "the power fails at 160 moments", "it is reset at 160 moments", "the flash reads as blank, as noise, not at all, or takes nothing, in 48 ways" };
    int back = 0; begin(3, "interval=0"); run(ALONE + 60 * SEC); sound(); world_keep(12);
    for (int k = 0; k < (part < 2 ? 160 : 48); k++) {
        world_back(); memset(W->flash + PHOTOS_OFFSET, 0xFF, 0x10000); install_first(); W->ota = ESP_OTA_IMG_PENDING_VERIFY; W->sleeping = false; W->reason = ESP_RST_USB; W->causes = 0; W->step = 0; const uint64_t t = W->now;
        if (k % 2) for (int i = 0; i < 0x10000 + 12 * 0x8000; i++) W->flash[PHOTOS_OFFSET + i] = (uint8_t)(i * 2654435761u >> 24);
        plug(t, t + 100 * SEC, COMPUTER); computer = first_visit;
        if (part < 2) { W->strike[0].at = t + 300000 + (uint64_t)k * 15000; W->strike[0].end = part ? END_RESET : END_CUT; W->strikes = 1; }
        else world_lie(t, k / 24 ? t + 6 * SEC : t + 100 * SEC, k / 12 % 2 ? CFG_OFFSET : PHOTOS_OFFSET, k / 12 % 2 ? CFG_SIZE : 0x10000 + 12 * 0x8000, k % 12 / 3 + 1), W->lie[0].after = k % 3 * 40;
        if (part == 0) press(W->strike[0].at + 3 * SEC, 200000);
        run(t + 90 * SEC); sound(); if (W->ota != ESP_OTA_IMG_VALID) { back++; continue; }
        EXPECT(W->step == 2000 || (part == 2 && k < 24), "the frame has not taken a photo (case %d, step %d)", k, W->step);
    }
    SAID("  a first installation; %s: it goes back %d times, else it begins with an empty list\n", WHAT[part], back);
}
// The first installation, or an update, and one place of the settings is broken for good from then on. A new version has to erase and write one place, the one that is not in order, so it cannot stay. Within eleven seconds the
// software before runs again, and finds everything as it was: nothing but the settings has been touched. Until then the new one says that not all places are in order: that is how the page knows the reason. Only if the place still
// shows what the installer has left there, and is not the one that has to prove the storage, nobody can know that it takes nothing. Then the version stays, and works with the two others
typedef struct { int places; bool over; } reason_t;
static void reads_the_reason(void)
{
    if (W->now < ALONE) { load(); return; }
    if (W->step >= 1000) return;
    while (connected() && shows("\"update\":\"trial\"")) { OWN(reason_t)->places = (int)number("settings_places"); pause_us(300000); }
    if (!connected()) return;
    EXPECT(shows("\"update\":\"confirmed\""), "neither on trial nor confirmed: %.900s", answer); int s = 7; for (int i = 0; i < 100 && s == 7; i++) { s = upload(4); if (s) pause_us(300000); }
    EXPECT(!s && !ask(0x50, "name=New", 8) && shows("\"name\":\"New\""), "it stays, but takes no photo or no settings: %d, %.900s", s, answer); W->step = 1000;
}
static uint32_t crc_but_settings(void) { return crc32_update(crc32_update(0, W->flash, CFG_OFFSET), W->flash + CFG_OFFSET + CFG_SIZE, sizeof W->flash - CFG_OFFSET - CFG_SIZE); }
static void broken_place(int part)
{
    static const char *const HOW[] = { "does not answer", "can only be erased", "keeps what it has" }; const bool update = part % 2; const int how = part / 2;
    int back = 0; begin(3, "interval=7200\nname=Oma"); run(ALONE + 60 * SEC); sound(); world_keep(12);
    for (int place = 0; place < 3; place++) {
        world_back(); if (!update) { memset(W->flash + PHOTOS_OFFSET, 0xFF, 0x10000); install_first(); }
        if (update) on_trial(); else { W->ota = ESP_OTA_IMG_PENDING_VERIFY; W->sleeping = false; W->reason = ESP_RST_USB; W->causes = 0; }
        const uint64_t t = W->now; const uint32_t was = crc_but_settings(); const int first = W->starts; *OWN(reason_t) = (reason_t){ 0 }; W->step = 5;
        if (!how) world_lie(t, NEVER, CFG_OFFSET + place * 4096, 4096, LIE_DEAD); else { W->worn = CFG_OFFSET / 4096 + (uint32_t)place; W->worn_erases = how == 1; W->worn_from = t; }
        plug(t, t + 100 * SEC, COMPUTER); computer = reads_the_reason; run(t + 95 * SEC); sound();
        if (W->ota == ESP_OTA_IMG_VALID) { EXPECT(W->step == 1000, "it stays, and has not answered"); EXPECT(how, "it stays, although place %d %s", place, HOW[how]); continue; }
        const start_t *s = &W->start[first]; back++; EXPECT(W->ota == ESP_OTA_IMG_INVALID && s->end == END_GO_BACK && s->awake < 11 * SEC, "it does not go back in time (%.1f s)", s->awake / 1e6);
        EXPECT(crc_but_settings() == was, "it goes back, and has changed something besides the settings");
        EXPECT(OWN(reason_t)->places < 3, "place %d %s, so it goes back, but until then it says that all %d places are in order", place, HOW[how], OWN(reason_t)->places);
    }
    SAID("  %s, and one of the three places of the settings %-18s: it goes back %d times and has said why, and stays %d times\n", update ? "an update           " : "a first installation", HOW[how], back, 3 - back);
}

// ---- S-C for the settings: two damaged places ----
// Two bits of the settings have changed for good while the frame slept: any two (the first pair: what the reviewer has found for 1.3). The frame may say that it cannot read its settings. It never says
// others than the owner's, neither at an ordinary start nor on trial, and the next start says the same
static void names_the_settings(void)
{
    if (W->now < ALONE) { load(); return; }
    if (W->step >= 102) return;
    for (int i = 0; i < 30 && shows("\"update\":\"trial\""); i++) pause_us(SEC / 2);
    const bool ok = shows("\"settings_ok\":true"); const long s = number("interval");
    EXPECT(!ok || (s == 7200 && number("daily_at") == 481), "two wrong bits, and other settings are in force: interval %ld s instead of 7200, and the frame says that they are in order", s);
    EXPECT(ok || s == -999 || s == 7200, "nobody knows the settings, but the frame names an interval of %ld s", s);
    *OWN(int) += ok; if (++W->step < 102) hard_reset_now();
}
static void two_bits(int part)
{
    int n = 0, known = 0, back = 0; alone_with(3, "interval=7200\ndaily_at=481"); uint32_t r = 88172645u + (uint32_t)part * 7919;
    #define ANY(x) (r ^= r << 13, r ^= r >> 17, r ^= r << 5, r % (x))
    for (; n < 120; n++) {
        world_back(); *OWN(int) = 0; W->step = 100; uint32_t bit[2];
        for (int k = 0; k < 2; k++) do bit[k] = ANY(3) * 4096 * 8 + ANY(164 * 8); while (k && bit[0] / 32768 == bit[1] / 32768 && n % 4);      // three of four pairs: in two copies
        if (!n) { bit[0] = 0x21 * 8 + 4; bit[1] = 0x108 * 8 + 2; }
        for (int k = 0; k < 2; k++) W->flash[CFG_OFFSET + bit[k] / 8] ^= (uint8_t)(1 << bit[k] % 8);
        const uint64_t t = W->now + 10 * SEC; if (n % 2 == 0) { on_trial(); press(t + 30 * SEC, 200000); } else press(t + 2 * SEC, 200000);
        plug(t, t + 100 * SEC, COMPUTER); computer = names_the_settings; run(t + 200 * SEC); sound();
        if (W->ota != ESP_OTA_IMG_VALID) { back++; continue; }
        EXPECT(W->step == 102, "the frame did not answer (step %d)", W->step); known += *OWN(int) == 2;
    }
    SAID("  %d pairs of wrong bits in the settings: the owner's %d times, \"cannot read them\" %d times, back to the version before %d times, never others\n", n, known, n - known - back, back);
}

// ---- S-D: an answer holds ----
// The storage of the settings fails in the middle of a saving, after any number of steps, for 20 seconds: nothing can be read, written or erased there. "Not confirmed" does not mean that nothing has changed. But if the frame names an interval after that, whatever else it says,
// it is the one that the next start finds, and the next picture change is planned by it
static const char *const SAVES[] = { "SETTINGS", "TIME", "SETTINGS_RESET" };
static const long SAVED[] = { 3600000, 7200060, 86400000 };       // see in_force
static long in_force(void)                       // the interval and the time zone as one number; -1: the frame names none
{
    if (!shows("\"interval\":")) return -1;
    const char *z = memmem(answer, (size_t)answer_len, "\"zone\":[", 8);
    return number("interval") * 1000 + (z ? strtol(z + 8, NULL, 10) : 0);
}
static void still_in_force(const char *when)
{
    const long *a = OWN(long), now = in_force();
    EXPECT(now == a[2], "%s was disturbed. After that the frame said that the interval is %ld s (time zone %ld), and %s it is %ld s (%ld)", SAVES[a[0]], a[2] / 1000, a[2] % 1000, when, now / 1000, now % 1000);
}
static void says_and_keeps(void)
{
    long *a = OWN(long);                         // the command, how many steps are good, what is in force, how many there are undisturbed
    if (W->now < ALONE) { load(); return; }
    if (W->step < 100) {
        uint8_t clock[12] = { 0 }; wr32(clock, 1800000000); wr16(clock + 4, 60);
        world_lie(W->now, W->now + 20 * SEC, CFG_OFFSET, CFG_SIZE, LIE_DEAD); W->lie[0].after = (int)a[1];
        const int s = !a[0] ? ask(0x50, "interval=3600", 13) : a[0] == 1 ? ask(0x51, clock, 12) : ask(0x52, "RESET-SETTINGS", 14); a[3] = a[1] - W->lie[0].after;
        EXPECT(s == 0 || (W->lie[0].after == 0 && s == 6), "%s is answered with %d", SAVES[a[0]], s);
        for (int i = 0; i < 40 && (a[2] = in_force()) < 0; i++) pause_us(SEC);
        EXPECT(a[2] >= 0, "the settings can be read again, but the frame does not do it");
        EXPECT(s || a[2] == SAVED[a[0]], "%s was confirmed, but %ld is in force", SAVES[a[0]], a[2]);
        const long next = number("next_change_s"); EXPECT(next >= 0 && next <= a[2] / 1000 + 1, "the interval is %ld s, but the next change comes in %ld s", a[2] / 1000, next);
        pause_us(30 * SEC); still_in_force("half a minute later"); W->step = 100; hard_reset_now();
    }
    if (W->step == 100) { pause_us(2 * SEC); still_in_force("after the next start"); W->step = 101; }
}
static void disturbed(int part)
{
    alone_with(3, "interval=7200"); long all = 0;
    for (long good = 1000000; good >= 0; good = good == 1000000 ? all : good - 1) {
        world_back(); long *a = OWN(long); a[0] = part; a[1] = good; const uint64_t t = W->now + 10 * SEC;
        plug(t, t + 300 * SEC, COMPUTER); press(t + 2 * SEC, 200000); computer = says_and_keeps; run(t + 320 * SEC); sound(); EXPECT(W->step == 101, "the frame did not answer (step %d)", W->step);
        if (good == 1000000) all = a[3];
    }
    SAID("  %s, and the storage fails after 0 to %ld steps: what the frame says after that is what the next start finds\n", SAVES[part], all);
}

// ---- R-A, R-B: no photo a second time before all of the round have been shown, and no exception for one that cannot be read ----
// Three photos, no rotation. The third one cannot be read for some seconds, and just then somebody presses the button several times, so that each press is a start of its own
static void quick(int part)
{
    const uint64_t t = ALONE + 110 * SEC; const int apart = part < 10 ? 3 : 1;
    begin(3, part < 20 ? "interval=0" : "interval=0\nshuffle=1"); W->bad_photo = photo_number(3); W->bad_from = t; W->bad_to = t + (uint64_t)(part % 10 + 1) * SEC;
    press(ALONE + 30 * SEC, 160000); press(ALONE + 70 * SEC, 160000); for (int j = 0; j < 3; j++) press(t + (uint64_t)(apart * j) * SEC, 160000);
    press(t + 45 * SEC, 160000); for (int j = 0; j < 6; j++) press(t + (uint64_t)(200 + 40 * j) * SEC, 160000);
    run(t + 600 * SEC); sound();
    EXPECT(strict(0, NEVER, ALL(3)) >= 2, "only %d complete rounds", strict(0, NEVER, ALL(3)));
    if (part % 10 == 9) SAID("  photo 3 cannot be read for 1 to 10 s, and somebody presses three times, %d s apart%s: it comes before any other comes again\n", apart, part < 20 ? "" : ", random order");
}
// One or two of the photos cannot be read, for an hour or for a day, or for good, because some bits in it have changed. Then somebody deletes that one, and the round goes on
static void round_ends(void)
{
    if (W->now < ALONE) { load(); return; }
    if (W->step >= 1000) return;
    wait_idle(); W->step = 1000;
    EXPECT(shows("\"blocked\":"), "nobody says which photo it is: %.600s", answer); const uint32_t id = (uint32_t)strtoul(strstr((char *)answer, "\"blocked\":") + 10, NULL, 10);
    EXPECT(id && id == id_of(3), "photo 3 keeps the round open, that is %u, but the frame says %u", (unsigned)id_of(3), (unsigned)id);
    EXPECT(shows("\"shown\":4294967291"), "the notice should be on the screen: %.900s", answer); EXPECT(!delete_photo(3), "it cannot be deleted");
}
static void waits(int part)
{
    static const struct { const char *what; uint64_t for_; int two, set; } P[] = { { "for an hour", HOUR, 0, 0 }, { "for four hours", 4 * HOUR, 0, 0 }, { "for a day", DAY, 0, 0 }, { "any more, and then it is deleted", 100 * DAY, 0, 0 },
        { "for four hours, random order", 4 * HOUR, 0, 1 }, { "for four hours, and another one for eight", 4 * HOUR, 1, 0 }, { "for a day, and somebody presses now and then", DAY, 0, 2 }, { "for a day, and the battery falls out now and then", DAY, 0, 3 } };
    const uint64_t from = ALONE + 60 * SEC, to = from + P[part].for_, del = 2 * DAY; unsigned long long there = ALL(4);
    begin(4, P[part].set == 1 ? "interval=3600\nshuffle=1" : "interval=3600"); run(from); sound(); if (part == 3) { uint8_t *p = place_of(3); for (int i = 0; i < 9; i++) p[1000 + 77 * i] ^= 0x40; } else hide(3, from, to);
    if (P[part].two) hide(4, from, from + 8 * HOUR);
    for (uint64_t t = from + 1700 * SEC; P[part].set == 2 && t < to; t += 5003 * SEC) press(t, 200000);
    for (int i = 1; P[part].set == 3 && i < 12; i++) { W->strike[W->strikes].at = from + (uint64_t)i * 7001 * SEC; W->strike[W->strikes++].end = i % 3 ? END_CUT : END_RESET; }
    if (part == 3) { plug(del, del + 200 * SEC, COMPUTER); press(del + 2 * SEC, 200000); computer = round_ends; }
    run(4 * DAY); sound(); round_t r = { .there = there };
    for (int i = 0; i < W->pics; i++) if (PHOTO(i)) { if (part == 3 && W->pic[i].at > del) r.there = there & ~(1ull << 3); turn(&r, PHOTO(i), false); }
    const uint64_t end = part == 3 ? del : to; int notices = pages(from, end, PAGE_NOTICE), pics = pictures(end, end + DAY), other = pages(from, 4 * DAY, PAGE_INFO) + pages(from, 4 * DAY, PAGE_WELCOME);
    sum_t s = sum(from, end); char t[120]; snprintf(t, sizeof t, "one of four photos cannot be read %s", P[part].what); report(t, s);
    EXPECT(pics >= 18, "only %d pictures in the 24 hours after that", pics); EXPECT(!other, "%d pages nobody has asked for", other);
    EXPECT(P[part].for_ < DAY ? notices <= 1 : notices == 1, "%d notices, one is right", notices);
    EXPECT(s.longest < 25 && s.awake / s.days < 700, "awake for %.0f s at a time, %.0f s a day", s.longest, s.awake / s.days);
}

// ---- R-C: a new order begins the round anew, just like that, also when photos are mixed. The round after it is mixed again ----
static void gives_an_order(void)
{
    if (W->now < ALONE) { load(); return; }
    if (W->step >= 1000) return;
    wait_idle(); W->step = 1000; uint32_t id[404]; int no[404], *o = OWN(int); const int n = list(id, no); EXPECT(n == photos, "%d photos", n);
    EXPECT(!ask(1, NULL, 0), "no INFO"); const uint32_t shown = (uint32_t)strtoul(strstr((char *)answer, "\"shown\":") + 8, NULL, 10); int at = 0; while (at < n && id[at] != shown) at++; EXPECT(at < n, "no photo on the screen");
    uint8_t p[4 * 8]; int k = 0;                 // part 0, 1: from the last one to the first, the one on the screen somewhere in it; 2, 3: the one on the screen first
    if (o[20] >= 2) { wr32(p, id[at]); o[k++] = no[at]; }
    for (int i = n - 1; i >= 0; i--) if (o[20] < 2 || i != at) { wr32(p + 4 * k, id[i]); o[k++] = no[i]; }
    o[21] = no[at]; EXPECT(!ask(0x31, p, 4 * n), "REORDER is refused");
}
static void new_order(int part)
{
    for (int k = 1; k < 7; k++) {
        begin(6, part % 2 ? "interval=3600\nshuffle=1" : "interval=3600"); int *o = OWN(int); o[20] = part; computer = gives_an_order;
        const uint64_t t = ALONE + (uint64_t)k * HOUR + 1800 * SEC; plug(t, t + 60 * SEC, COMPUTER); press(t + 2 * SEC, 200000); run(4 * DAY); sound(); EXPECT(W->step == 1000, "the frame did not answer");
        int at = o[0] == o[21], rounds = 0, same = 0; round_t r = { .there = ALL(6), .seen = at ? 1ull << o[0] : 0, .before = o[21] };        // the one on the screen has had its turn if it is the first
        for (int i = 0; i < W->pics; i++) {
            if (!PHOTO(i) || W->pic[i].at < t) continue;
            if (at < 6) EXPECT(PHOTO(i) == o[at], "a new order was given after %d pictures: photo %d comes instead of photo %d, number %d of it", k + 1, PHOTO(i), o[at], at + 1);
            turn(&r, PHOTO(i), false); same = at % 6 ? same & (PHOTO(i) == o[at % 6]) : PHOTO(i) == o[0]; if (++at % 6 == 0 && at > 6) rounds += same;
        }
        EXPECT(at > 40 && (part % 2 ? rounds < 3 : rounds > 3), "%d of %d rounds after it have the same order, %s", rounds, at / 6 - 1, part % 2 ? "but they should be mixed" : "but all of them should have");
    }
    SAID("  a new order in the middle of a round (%s; first in it: %s): the round begins anew, just in this order\n", part % 2 ? "random order" : "in order", part < 2 ? "another photo than the one on the screen" : "the photo on the screen");
}

// ---- P-B: what cannot be done now is no reason to stay awake ----
// The computer goes while a picture change is due that cannot be made: a photo that cannot be read, a panel that stays busy. One more try, and the rest goes to the timer
static void unplugged(int part)
{
    static const struct { int out, what; } P[] = { { 3640, 0 }, { 3700, 0 }, { 4010, 0 }, { 7240, 0 }, { 7300, 0 }, { 7310, 0 }, { 7300, 1 }, { 3650, 2 }, { 3656, 2 }, { 3700, 2 }, { 7300, 2 }, { 7300, 3 } };
    static const char *const WHAT[] = { "a photo that is due cannot be read", "it could not be read, but can again", "the panel stays busy", "the battery cannot be measured then" };
    const uint64_t out = (uint64_t)P[part].out * SEC; const int what = P[part].what;
    begin(2, "interval=3600"); W->cable[0].to = out;
    if (what == 2) { W->busy_from = ALONE; W->busy_to = 2 * HOUR + 300 * SEC; }
    else { W->bad_photo = photo_number(2); W->bad_from = ALONE; W->bad_to = what == 1 ? out - 1 : 3 * HOUR; }
    if (what == 3) { W->low_from = out; W->low_to = 3 * HOUR; }
    if (what == 2) press(4 * HOUR, 200000);      // three times in a row without an end: from then on only a press draws, until it works again
    run(8 * HOUR); sound(); double left = 0;
    for (int i = 0; i < W->starts; i++) { const start_t *s = &W->start[i]; if (s->at < out && s->at + s->awake > out) left = (double)(s->at + s->awake - out) / 1e6; }
    SAID("  the computer goes at %d s, %-38s asleep %5.1f s later\n", P[part].out, WHAT[what], left);
    EXPECT(left < (what == 2 ? 170 : 25), "awake for %.0f s after the computer had gone, for a picture change that has to wait", left);
    EXPECT(what != 1 || pictures(out, out + 25 * SEC) == 1, "the photo can be read again, but it does not come at once"); strict(0, NEVER, ALL(2)); EXPECT(pictures(5 * HOUR, 8 * HOUR) >= 2, "no pictures any more");
}

// ---- P-A: every waking period on battery has an end that does not depend on the main program ----
// Neither the timer nor the button can be switched on as a way to wake up. The chip also refuses to sleep lightly, or no pin can wake it from that, or that works. And what the last watchdog takes with it when
// it restarts the chip: the clock (that has been measured), the clock and the memory, or nothing. The pictures go on, somebody holds the button, and in the end everything works again. Without the memory
// every minute is a start of its own, and a crash: then it is only sure that it sleeps, and that it tries again by itself within a day after the end of it
static void unarmed(int part)
{
    static const char *const LIGHT[] = { "light sleep works", "light sleep is refused", "no pin ends light sleep" }, *const TAKES[] = { "the clock", "the clock and the memory", "nothing" };
    const uint64_t from = 500 * SEC, to = DAY; begin(3, "interval=3600"); W->most = 5900; W->limit_takes = part / 3; const bool forgets = W->limit_takes == 1;
    W->arm_from = W->pin_from = from; W->arm_to = W->pin_to = to;
    if (part % 3 == 1) { W->refuse_from = from; W->refuse_to = to; }
    if (part % 3 == 2) { W->numb_from = from; W->numb_to = to; }
    const uint64_t held = 10 * HOUR + 7 * SEC; if (!forgets) press(held, 61 * SEC);
    run(3 * DAY); sound();
    sum_t s = sum(ALONE, to); const int n = pictures(ALONE + HOUR, to), h = pictures(held, held + 100 * SEC); double first = 0; for (int i = 0; i < W->starts; i++) if (W->start[i].at < ALONE + 60 * SEC) first = (double)W->start[i].alone / 1e6;
    SAID("  neither timer nor button for a day, %-24s the watchdog takes %-25s %4d starts, longest %4.1f s, %4.0f s in all with the loader's part, %d pictures\n", LIGHT[part % 3], TAKES[part / 3], s.starts, s.longest, s.awake + 0.3 * s.starts, n);
    EXPECT(s.longest < 725 && first < 725, "awake for %.0f s in one piece, and nothing ends it", s.longest > first ? s.longest : first);
    EXPECT(s.longest < 61 && s.awake < 900, "awake for %.0f s in one piece, %.0f s in all", s.longest, s.awake); EXPECT(forgets || h >= 1, "the button is held for a minute, and nothing happens"); EXPECT(forgets || n >= 20, "%d planned pictures in a day", n);
    EXPECT(pictures(2 * DAY, 3 * DAY) >= (forgets ? 22 : 23), "%d pictures on the day after it", pictures(2 * DAY, 3 * DAY)); strict(0, NEVER, ALL(3));
}

// Every day at 8:00, and the last watchdog has restarted the chip: as an alarm clock, every minute for days; or as the end of a waking period that did not come to one by itself, at a hub at 5:00. It takes the
// clock with it. The picture comes at 8:00 nevertheless
static void at_eight(int part)
{
    begin(3, "interval=86400\ndaily_at=480"); W->most = 5900; computer = tells_the_time;
    if (part == 0) { W->arm_from = W->pin_from = 500 * SEC; W->arm_to = W->pin_to = 3 * DAY; }
    else { W->frozen_from = AT(1, 5, 0); W->frozen_to = AT(1, 5, 20); plug(AT(1, 4, 0), AT(1, 6, 0), HUB); press(AT(1, 5, 0) + 2 * SEC, 200000); }
    run(5 * DAY); sound(); int limits = 0; for (int i = 0; i < W->starts; i++) limits += W->start[i].end == END_LIMIT || W->start[i].alarm; double late = 0;
    for (int d = 1; d < 5; d++) for (int i = 0; i < W->pics; i++) if (PHOTO(i) && W->pic[i].at > AT(d, 7, 0) && W->pic[i].at < AT(d, 9, 0) && fabs((double)W->pic[i].at - AT(d, 8, 0)) / 1e6 > late) late = fabs((double)W->pic[i].at - AT(d, 8, 0)) / 1e6;
    SAID("  daily at 08:00, and the last watchdog has restarted the chip %d times: the picture comes, at most %.0f s from its time\n", limits, late);
    EXPECT(limits >= (part ? 1 : 4000), "only %d times", limits);
    for (int d = 1; d < 5; d++) EXPECT(pictures(AT(d, 8, 0), AT(d, 8, 2)) == 1 && pictures(d * DAY, (d + 1) * DAY) == 1, "day %d: %d pictures, %d of them at 8:00", d, pictures(d * DAY, (d + 1) * DAY), pictures(AT(d, 8, 0), AT(d, 8, 2)));
}

// The clock that the program asks stands still, so none of its own limits ever comes. Something keeps it awake then: a hub at the cable, a press, a picture change, the end of a visit to the computer. The last
// watchdog ends that after twelve minutes; and the allowance goes by the other clock, the one that runs in deep sleep: half an hour, and two hours a day at most
static void stands_still(int part)
{
    static const char *const WHAT[] = { "at a hub", "the button is held down", "a picture change by the timer", "the computer goes" };
    begin(3, "interval=3600"); W->most = 5900; const uint64_t t = part == 3 ? ALONE - SEC : ALONE + 1800 * SEC, to = 2 * DAY; W->frozen_from = t; W->frozen_to = to;
    if (part == 0) plug(t + SEC, to + HOUR, HUB);
    if (part == 1) { press(t + SEC, 20 * HOUR); W->unseen_from = t; W->unseen_to = to; }
    if (!part) press(t + 2 * SEC, 200000);
    press(to + 2 * HOUR, 200000); run(to + DAY); sound();
    sum_t s = sum(HOUR / 6 - SEC, to); report(WHAT[part], s); if (part == 3) for (int i = 0; i < W->starts; i++) if (W->start[i].at < t && (double)W->start[i].alone / 1e6 > s.longest) s.longest = (double)W->start[i].alone / 1e6;
    EXPECT(s.longest < 725, "awake for %.0f s in one piece, and nothing ends it", s.longest); EXPECT(s.awake < 1800 + 7200 * s.days + 725, "awake for %.0f s in all", s.awake);
    EXPECT(pictures(to + 3 * HOUR, to + DAY) >= 18, "only %d pictures on the day after it", pictures(to + 3 * HOUR, to + DAY));
}

// Two things fail at once, and again at every planned picture: the main program stops, and so does the watchdog that ESP-IDF has for that (3: only the program). The last watchdog ends each such start after twelve minutes. The one after it
// goes to sleep as it should, and that counts as health (guard_proven), so the frame does not give up, and comes back for the next picture. Each waking period has its end, but the sum of a day goes by the number of pictures then: twelve
// minutes for each, and the allowance for presses. The simulated program stops when its main loop has gone round twenty times. At a hub that is before the picture, while it waits for a computer; else the picture is complete by then.
// The start after it waits for a computer at a hub, too, and stops as well: that is a row, so the frame gives up, tries later and later, and comes back a day after the reason is gone at the latest (docs/DESIGN.md, section 8). Until
// 1.4.0 it did not wait there when the allowance was used up, and went on like the others: five hours awake each day for nothing
static void each_time(int part)
{
    static const char *const WHAT[] = { "the program and its watchdog stop, a picture every hour", "... at a hub", "... and a press every ten minutes", "the program stops, its watchdog works, a picture every hour" };
    begin(3, "interval=3600"); W->most = 5900; run(ALONE + 60 * SEC); sound(); const uint64_t t = W->now, to = t + 3 * DAY; W->stuck_from = t; W->stuck_to = to; W->stuck_dog = part < 3;
    if (part == 1) plug(t, to, HUB);
    if (part == 2) for (uint64_t p = t + 60 * SEC; p < to; p += 600 * SEC) press(p, 200000);
    const uint64_t back = part == 1 ? to + DAY : to; run(back + DAY); sound(); const sum_t s = sum(t, to); double most = 0; report(WHAT[part], s);
    for (int i = 0; i < W->starts; i++) if (W->start[i].at >= t && W->start[i].at < to) {
        double day = 0; for (int k = i; k >= 0 && W->start[k].at + DAY > W->start[i].at + W->start[i].awake; k--) day += (double)W->start[k].alone / 1e6;
        if (day > most) most = day;
    }
    SAID("      in any 24 hours at most %.0f s; %d pictures in three days\n", most, pictures(t, to));
    EXPECT(s.longest < (part < 3 ? 725 : 45), "awake for %.0f s in one piece, and nothing ends it", s.longest); EXPECT(most < (part < 3 ? 20000 : 1200), "awake for %.0f s in 24 hours", most);
    EXPECT(part == 1 || pictures(t, to) >= 70, "only %d pictures in three days", pictures(t, to)); EXPECT(pictures(back + HOUR, back + DAY) >= 20, "only %d pictures on the day after it", pictures(back + HOUR, back + DAY));
}

// All ways to be awake on battery: what ends each of them, the longest waking period, and how long it was awake in 24 hours, and in light sleep, which costs a sixtieth of that. The time at a computer does not count
enum { PLAIN, PICTURE, PRESS, QUICK3, LONG_PRESS, INFO_PAGE, HELD, LOOKS, CHILD, CONTACT, EMPTY, UNMEASURED, BUSY, DRIVER, DEAD_PANEL, NO_RECORD, NO_LIST, NO_SETTINGS, ONE_PLACE, NO_PHOTO, NO_PHOTOS, ERASING, CUTS, DIPS, TRIAL, UNDECIDED, UNKNOWN,
    AT_CHARGER, AT_HUB, HUB_PRESS, GOES, GOES_DRAWING, GOES_PHOTO, GOES_BUSY, CRASHES, SAFE, SAFE_HUB, NOT_SAFE, NOT_SAFE_HUB, NO_TIMER, NO_BUTTON, NEITHER, NEITHER_LIGHT, HANGS, HANGS_ALL, NO_CLOCK, WAYS };
static const struct { const char *what, *ends; double most, a_day; } WAY[WAYS] = {
    [PLAIN] = { "nothing to do, nobody there", "does not wake up", 0, 0 }, [LOOKS] = { "... and a look at it every hour", "main loop, at once", 0.5, 5 }, [PICTURE] = { "a planned picture, every hour", "the end of the drawing", 25, 600 },
    [PRESS] = { "a press every hour", "the end of the drawing", 25, 600 }, [QUICK3] = { "three quick presses, every hour", "the end of the drawing", 25, 600 }, [LONG_PRESS] = { "next photo, photo before, every hour in turns", "the end of the drawing", 25, 1200 },
    [INFO_PAGE] = { "a press of 6 s: the info page", "the end of the drawing", 30, 700 }, [HELD] = { "the button is held for a day", "10 s, then it does not count", 25, 600 }, [CHILD] = { "a press every 21 s, for twelve hours", "600 s and the last drawing; the allowance", 688, 9000 },
    [CONTACT] = { "a bad contact, 10 times a second", "the allowance", 688, 9000 }, [EMPTY] = { "the battery has 3.3 V, a press every hour", "no drawing", 2, 60 }, [UNMEASURED] = { "the battery cannot be measured, a press every hour", "3 s", 5, 250 },
    [BUSY] = { "the panel never ends a drawing", "2 x 45 s; tries after 1 h, 6 h, each day", 170, 1000 }, [DRIVER] = { "the driver of the panel hangs", "76 s; after 15 min, 1 h, 6 h, each day", 100, 1000 }, [DEAD_PANEL] = { "the panel does not answer", "2 tries; after 1 h, 6 h, each day", 40, 600 },
    [NO_RECORD] = { "the end of a drawing cannot be written down", "12 s", 40, 600 }, [NO_LIST] = { "the list of photos cannot be read", "main loop, at once", 2, 60 }, [NO_SETTINGS] = { "the settings cannot be read", "main loop, at once", 25, 100 },
    [ONE_PLACE] = { "one place of the settings takes nothing, one press", "main loop, at once", 25, 25 },
    [NO_PHOTO] = { "one of three photos cannot be read", "main loop, at once", 25, 150 }, [NO_PHOTOS] = { "no photo can be read", "main loop, at once", 25, 100 }, [ERASING] = { "404 photos are to be erased", "20 s, again after 15 min", 22, 500 },
    [CUTS] = { "the battery falls out every hour", "the end of the drawing", 25, 100 }, [DIPS] = { "the battery is too weak for the panel", "crashes; 15 min, 1 h, 6 h", 5, 100 }, [TRIAL] = { "a new version, all is well", "half a second, then as usual", 25, 600 },
    [UNDECIDED] = { "a new version that cannot decide", "10 s, then it goes back", 11, 11 }, [UNKNOWN] = { "the loader's record cannot be read, a press every hour", "10 s; from the fourth time on safe mode", 11, 340 }, [AT_CHARGER] = { "at a charger, every hour a picture", "as without a cable", 25, 600 }, [AT_HUB] = { "at a hub, every hour a picture", "4 s, then as without a cable", 30, 700 },
    [HUB_PRESS] = { "at a hub, a press every hour", "4 s, then as without a cable", 30, 700 }, [GOES] = { "the computer goes", "main loop, at once", 0.5, 600 }, [GOES_DRAWING] = { "the computer goes in the middle of a drawing", "the end of the drawing", 25, 600 },
    [GOES_PHOTO] = { "it goes, and the photo that is due cannot be read", "one try", 5, 150 }, [GOES_BUSY] = { "it goes, and the panel stays busy", "76 s, one more try", 170, 1000 }, [CRASHES] = { "it crashes 1 s after every start, a picture is due", "4 crashes; tries after 15 min, 1 h, 6 h", 2, 60 },
    [SAFE] = { "every start crashes, only safe mode works", "4 crashes; tries after 15 min, 1 h, 6 h", 2, 60 }, [SAFE_HUB] = { "... at a hub", "4 s each time; tries after 15 min, 1 h, 6 h", 6, 60 },
    [NOT_SAFE] = { "every start crashes, safe mode as well", "8 crashes; tries after 15 min, 1 h, 6 h", 2, 60 }, [NOT_SAFE_HUB] = { "... at a hub", "16 crashes; tries after 15 min, 1 h, 6 h", 2, 60 }, [NO_TIMER] = { "the timer cannot be set", "the button alone", 25, 60 }, [NO_BUTTON] = { "the button cannot be set", "the timer alone", 25, 600 },
    [NEITHER] = { "neither can be set", "60 s of light sleep, then RWDT as the clock", 61, 1000 }, [NEITHER_LIGHT] = { "... and light sleep is refused", "RWDT as the clock", 61, 1000 }, [HANGS] = { "the main program hangs at its work, a press an hour", "15 s, task watchdog", 20, 600 },
    [HANGS_ALL] = { "... and the task watchdog with it", "720 s, RWDT; the allowance", 721, 9000 }, [NO_CLOCK] = { "the program's clock stands still, at a hub", "720 s, RWDT; the allowance", 721, 9000 } };
static void clear_and_out(void) { if (W->step >= 1000) return; load(); W->step = 1000; EXPECT(!ask(0x32, "ERASE-ALL-PHOTOS", 16), "not deleted"); W->cable[0].to = W->now + 500000; }
static void paths(int way)
{
    static const bool ROTATES[WAYS] = { [PICTURE] = 1, [EMPTY] = 1, [BUSY] = 1, [DRIVER] = 1, [DEAD_PANEL] = 1, [NO_RECORD] = 1, [NO_LIST] = 1, [NO_SETTINGS] = 1, [NO_PHOTO] = 1, [NO_PHOTOS] = 1, [CUTS] = 1, [DIPS] = 1, [TRIAL] = 1, [UNDECIDED] = 1, [UNKNOWN] = 1, [AT_CHARGER] = 1,
        [AT_HUB] = 1, [GOES] = 1, [GOES_DRAWING] = 1, [GOES_PHOTO] = 1, [GOES_BUSY] = 1, [CRASHES] = 1, [SAFE] = 1, [SAFE_HUB] = 1, [NOT_SAFE] = 1, [NOT_SAFE_HUB] = 1, [NO_TIMER] = 1, [NO_BUTTON] = 1, [NEITHER] = 1, [NEITHER_LIGHT] = 1, [NO_CLOCK] = 1 };
    const uint64_t t = ALONE + 60 * SEC, to = t + DAY; const bool goes = way == GOES || way == GOES_DRAWING || way == GOES_PHOTO || way == GOES_BUSY; computer = NULL;
    begin(way == ERASING ? 404 : 3, ROTATES[way] ? "interval=3600" : "interval=0"); if (way == ERASING) computer = clear_and_out; if (!goes) { run(t); sound(); }
    const uint64_t held = way == LONG_PRESS ? 2 * SEC : way == INFO_PAGE ? 6 * SEC : way == HELD || way == LOOKS ? DAY : 200000, every = way == CHILD ? 21 * SEC : way == CONTACT ? 100000 : HOUR;
    if (way == PRESS || way == QUICK3 || way == LONG_PRESS || way == INFO_PAGE || way == HELD || way == LOOKS || way == CHILD || way == CONTACT || way == EMPTY || way == UNMEASURED || way == HUB_PRESS || way == HANGS || way == HANGS_ALL || way == UNKNOWN)
        for (uint64_t at = t + 600 * SEC; at < (way == CHILD ? t + DAY / 2 : to) && W->presses < 16000; at += every) {
            if (way == LONG_PRESS) press(at - 300 * SEC, 200000);
            for (int i = 0; i < (way == QUICK3 ? 3 : 1); i++) press(at + (uint64_t)i * 300000, way == CONTACT ? 50000 : held);
        }
    if (way == AT_CHARGER || way == AT_HUB || way == HUB_PRESS || way == NOT_SAFE_HUB || way == SAFE_HUB || way == NO_CLOCK) plug(t, to, way == AT_CHARGER ? CHARGER : HUB);
    if (way == NO_CLOCK) press(t + 600 * SEC, 200000);
    switch (way) {
    case EMPTY: W->low_from = t; W->low_to = to; break;
    case UNMEASURED: W->mv = 0; break;
    case BUSY: case GOES_BUSY: W->busy_from = t - 60 * SEC; W->busy_to = to; break;
    case DRIVER: W->hang_from = t; W->hang_to = to; break;
    case DEAD_PANEL: W->dead_from = t; W->dead_to = to; break;
    case NO_RECORD: run_until_asleep(t + HOUR, to); world_lie(W->wake_timer + 10 * SEC, W->wake_timer + 10 * HOUR, PHOTOS_OFFSET, 0x10000, LIE_DEAD); break;
    case NO_LIST: world_lie(t, to, PHOTOS_OFFSET, 0x10000, LIE_ERROR); break;
    case NO_SETTINGS: world_lie(t, to, CFG_OFFSET, CFG_SIZE, LIE_ERROR); break;
    case ONE_PLACE: W->worn = CFG_OFFSET / 4096 + 1; W->worn_erases = true; W->worn_from = t; press(t + 600 * SEC, 200000); break;
    case NO_PHOTO: case GOES_PHOTO: if (goes) { W->bad_photo = photo_number(3); W->bad_from = ALONE; W->bad_to = to; } else hide(3, t, to); break;
    case NO_PHOTOS: world_lie(t, to, PHOTOS_OFFSET + 0x10000, 404 * 0x8000, LIE_NOISE); break;
    case CUTS: for (int i = 0; i < 24; i++) { W->strike[W->strikes].at = t + (uint64_t)i * HOUR + 1000 * SEC; W->strike[W->strikes++].end = END_CUT; } break;
    case DIPS: W->dip = 1; W->dip_from = t; W->dip_to = to; break;
    case TRIAL: on_trial(); break;
    case UNKNOWN: W->no_records = true; break;
    case UNDECIDED: on_trial(); world_lie(t, to, CFG_OFFSET, CFG_SIZE, LIE_ERROR); break;
    case CRASHES: W->crash_after = SEC; W->crash_from = t; W->crash_to = to; break;
    case SAFE: case SAFE_HUB: world_lie(t, to, PHOTOS_OFFSET, 0x10000, LIE_CRASH); break;
    case NOT_SAFE: case NOT_SAFE_HUB: W->usb_from = t; W->usb_to = to; break;
    case NO_TIMER: W->arm_from = t; W->arm_to = to; break;
    case NO_BUTTON: W->pin_from = t; W->pin_to = to; break;
    case NEITHER: case NEITHER_LIGHT: W->arm_from = W->pin_from = t; W->arm_to = W->pin_to = to; if (way == NEITHER_LIGHT) { W->refuse_from = t; W->refuse_to = to; } break;
    case HANGS: case HANGS_ALL: W->stuck_from = t; W->stuck_to = to; W->stuck_dog = way == HANGS_ALL; break;
    case NO_CLOCK: W->frozen_from = t; W->frozen_to = to; break;
    }
    if (goes) W->cable[0].to = way == GOES_DRAWING ? HOUR / 2 + 3 * SEC : way == GOES_BUSY ? HOUR + 50 * SEC : way == GOES_PHOTO ? HOUR + 60 * SEC : HOUR / 2;
    if (way == GOES_DRAWING) press(HOUR / 2, 200000);
    W->most = 5900; run(to); sound(); sum_t s = sum(t, to); double all = goes ? 0 : s.awake;
    if (goes) for (int i = 0; i < W->starts; i++) if (W->start[i].at < W->cable[0].to && W->start[i].at + W->start[i].awake >= W->cable[0].to) s.longest = (double)W->start[i].alone / 1e6;
    if (way == LOOKS) { s = sum(t + HOUR, to); all = s.awake; }
    if (!way) SAID("  | %-52s | %-42s | %8s | %9s | %11s |\n", "Awake on battery", "what ends it", "at most", "in 24 h", "light sleep");       // (the last column: so much of the one before it)
    SAID("  | %-52s | %-42s | %6.1f s |", WAY[way].what, WAY[way].ends, s.longest); if (goes) SAID("           |             |\n"); else SAID(" %7.0f s | %9.0f s |\n", all, s.light);
    EXPECT(s.longest <= WAY[way].most && all <= WAY[way].a_day, "%s: %.1f s at a time, %.0f s a day, but the limits are %.1f s and %.0f s", WAY[way].what, s.longest, all, WAY[way].most, WAY[way].a_day);
}

// ---- The panel's high voltage is off whenever the frame sleeps, or the panel suffers ----
// The simulated panel says so by itself. In the cold a drawing takes longer than the driver waits, and until it is over the panel takes no command, "off" neither
static void cold(int part)
{
    computer = NULL; begin(3, "interval=3600"); W->cold_from = ALONE; W->cold_to = 10 * HOUR; if (part) for (int i = 0; i < 8; i++) press((uint64_t)(2 + i) * HOUR, 200000); press(11 * HOUR, 200000); run(DAY); sound();
    report(part ? "a drawing takes 47 s, a press every hour" : "a drawing takes 47 s", sum(ALONE, 10 * HOUR));
    EXPECT(pictures(11 * HOUR, DAY) >= 12, "%d pictures in the 13 hours after the cold", pictures(11 * HOUR, DAY));
}

// The storage is fine, and the frame restarts just after the panel has finished: before it is switched off, before the end is written down, while it is being written. Only a power failure may
// make the photo come once more. (Up to a third of a second before the end nobody can know it: the panel goes on by itself while the chip starts again)
static void just_ended(int part)
{
    static const struct { const char *what; int end; } HOW[] = { { "the computer resets it", END_RESET }, { "it crashes", END_CRASH }, { "the last watchdog ends that start", END_LIMIT } }; const int where = part / 3;
    if (where == 1) setenv("SLOWFLASH", "1", 1);
    computer = NULL; begin(5, "interval=3600"); run(ALONE + HOUR + 1200 * SEC); if (where == 2) plug(W->wake_timer - 5 * SEC, 9 * DAY, COMPUTER); sound(); const int n = W->pics; world_keep(10);
    run(W->now + HOUR); EXPECT(W->pics == n + 1, "no picture in this hour"); const uint64_t end = W->pic[n].at; int k = 0;
    for (int ms = where == 2 ? 15 : 5; ms <= 1000; ms += ms < 200 ? 10 : 40, k++) {       // (at a computer the frame looks at the panel every 10 ms)
        world_back(); if (where == 2) W->cable[W->cables - 1].to = end + 30 * SEC;
        W->strikes = 1; W->strike[0].at = end + (uint64_t)ms * 1000; W->strike[0].end = HOW[part % 3].end; run(end + 6 * HOUR); sound();
        EXPECT(strict(0, NEVER, ALL(5)) > 0, "not one complete round (%d ms)", ms);
    }
    SAID("  %s at %d moments of the first second after a picture is complete%s: no photo comes twice\n", HOW[part % 3].what, k, where == 1 ? ", with the slowest flash there is" : where ? ", at a computer" : "");
}

// ---- P-A: the button is pressed far too often, and the data line says that a computer may be there ----
static uint64_t pressed;
static void joined(void) { if (W->now < ALONE) load(); else if (W->step < 1000 && shows("\"store\"")) W->step = 1000 + (W->now > pressed ? (int)((W->now - pressed) / 1000) : 0); }       // how long the computer has waited for the first answer, in ms
// Something closes the button's contact all day long, and the cable leads to a hub without power, or to a computer that is switched off. That looks like a computer, but it never answers
static void contact(int k, bool hub)
{
    static const struct { uint32_t every, closed; } HOW[] = { { 350000, 50000 }, { 70000, 20000 }, { 1100000, 100000 }, { 10 * SEC, 200000 }, { 30 * SEC, 3 * SEC } };
    computer = NULL; begin(8, "interval=0"); W->most = 39900; if (hub) plug(ALONE + 60 * SEC, 9 * DAY, HUB);
    W->contact_from = HOUR; W->contact_to = HOUR + DAY; W->contact_every = HOW[k].every; W->contact_for = HOW[k].closed; press(HOUR + DAY + 6 * HOUR, 200000); run(HOUR + DAY + 7 * HOUR); sound();
    const sum_t a = sum(HOUR, HOUR + DAY), b = sum(HOUR + DAY + 6 * HOUR, HOUR + DAY + 7 * HOUR); const double all = a.awake + a.starts * 0.03;        // 30 ms for the loader and the start of the system each time
    SAID("  the contact closes every %5.2f s for %4.2f s, %-15s: %5d starts in 24 hours, awake for %5.0f s, %5.1f s at most at a time, %3.0f mAh\n", HOW[k].every / 1e6, HOW[k].closed / 1e6, hub ? "at a dead hub" : "without a cable", a.starts, all, a.longest, a.mah + a.starts * 0.03 * 25 / 3600);
    EXPECT(all < 9000 && a.longest < 688, "awake for %.0f s in 24 hours, %.0f s at a time, and nobody is there", all, a.longest); EXPECT(b.draws == 1, "hours after that a press brings %d pictures", b.draws);
}
static void bad_contact(int k) { contact(k, false); }
static void dead_hub(int k) { contact(k, true); }
// Somebody has played with the button, until the allowance is used up or nearly so. Then he plugs the frame into the computer, and presses the button once
static void plays(int part)
{
    static const uint64_t EVERY[] = { 1500000, 3 * SEC, 10 * SEC }; const uint64_t every = EVERY[part % 3]; int k = 0, longest = 0;
    computer = NULL; begin(8, "interval=0"); W->most = 9000; if (part >= 3) plug(ALONE + 60 * SEC, 9 * DAY, HUB); run(HOUR); sound(); world_keep(9);       // (hub: the presses before have looked like the one that is meant for a computer, and one of them has had its answer not long ago)
    for (int minutes = 20; minutes <= 90; minutes += 2, k++) {
        world_back(); uint64_t t = HOUR; for (; t < HOUR + (uint64_t)minutes * 60 * SEC; t += every) press(t, 200000);
        run_until_asleep(t + (uint64_t)(minutes % 7) * 30 * SEC, t + 900 * SEC); sound(); if (part >= 3) W->cable[W->cables - 1].to = W->now;
        plug(W->now, W->now + HOUR, COMPUTER); pressed = W->now + 2 * SEC; for (int i = 0; i < (part < 3 ? 1 : 15); i++) press(pressed + (uint64_t)i * 10 * SEC, 200000);
        W->step = 0; computer = joined; run(pressed + 150 * SEC); sound(); const int took = W->step < 1000 ? 999999 : W->step - 1000;
        EXPECT(took < (part < 3 ? 8000 : 130000), "somebody has played with the frame for %d minutes, and afterwards %s does not connect it to the computer", minutes, part < 3 ? "the first press" : "a press every 10 s"); if (took > longest) longest = took;
    }
    SAID("  a press every %4.1f s for 20 to 90 minutes%s, %d times: afterwards %s connects the frame to a computer, within %.1f s\n", every / 1e6, part < 3 ? "" : " at a dead hub", k, part < 3 ? "the first press" : "a press", longest / 1e3);
}
// The button cannot be switched on for the wake-up any more, and the automatic change is off. Then the frame has a look once an hour: at the button, and whether a computer is there
static void looks(int part)
{
    begin(3, "interval=0"); W->pin_from = ALONE - 100 * SEC; W->pin_to = 400 * DAY; run(DAY); sound(); const int n = pictures(0, W->now);
    if (part) { press(W->wake_timer - 600 * SEC, 605 * SEC); run(DAY + 3 * HOUR); sound(); EXPECT(pictures(0, W->now) == n + 1, "the button is held until the light comes on, and that brings %d pictures", pictures(0, W->now) - n); }
    else { plug(DAY + 60 * SEC, DAY + 2 * HOUR, COMPUTER); pressed = DAY + 60 * SEC; W->step = 0; computer = joined; run(DAY + 2 * HOUR); sound(); EXPECT(W->step >= 1000, "a computer is there for two hours, and the frame never answers"); }
    const sum_t s = sum(ALONE + HOUR, DAY); EXPECT(s.awake < 10, "awake for %.0f s a day for that", s.awake);
    SAID("  the button cannot be switched on, no automatic change: %s\n", part ? "whoever holds the button down until the light comes on gets the next photo" : "it answers a computer within an hour");
}

// Neither of the two can be switched on, and the last watchdog starts the chip every minute. The cable is in, with a hub without power at its other end, or a computer that is switched off: that looks like a
// computer, but it is no reason to wait for one each time. Whoever connects a real one holds the button until the light comes on, as without a cable
static void each_minute(int part)
{
    static const char *const WHAT[] = { "without a cable", "at a hub without power", "at a hub without power, and the panel does not answer" };
    begin(3, "interval=0"); W->most = 5900; W->arm_from = W->pin_from = 500 * SEC; W->arm_to = W->pin_to = 400 * DAY; if (part) plug(ALONE + 60 * SEC, DAY, HUB); if (part == 2) { W->dead_from = ALONE; W->dead_to = DAY; }
    run(DAY); sound(); const sum_t s = sum(ALONE + 60 * SEC, DAY); char t[100]; snprintf(t, sizeof t, "neither timer nor button, %s", WHAT[part]); report(t, s); EXPECT(W->panel.asleep, "the look each minute wakes up the panel");
    plug(DAY + 60 * SEC, DAY + 400 * SEC, COMPUTER); pressed = DAY + 100 * SEC; press(pressed, 61 * SEC); W->step = 0; computer = joined; run(DAY + HOUR); sound(); const int took = W->step < 1000 ? 999999 : W->step - 1000;
    EXPECT(took < 66000, "the button is held for a minute, and that does not connect it to the computer"); EXPECT(s.starts > 1400 && s.awake < 50, "%d starts, awake for %.0f s a day", s.starts, s.awake);
}

// The page has taken the frame into the loader of the chip. There it holds the panel in its reset (flasher.js, _quiet), and that wakes up a panel that was asleep. Afterwards it has to be sent to sleep again, or it
// stands by up to the next picture: without an automatic change that is for ever. The page starts the program again; or it goes away, and the watchdog that it has set does that
static void to_loader(void) { load(); if (W->now < 1000 * SEC || W->step >= 1000) return; wait_idle(); const uint8_t s = 30; EXPECT(!ask(0x61, &s, 1), "it does not hold still for the loader"); W->step = 1000; hard_reset_now(); }
static void visited(int part)
{
    begin(3, part < 2 ? "interval=0" : "interval=86400\ndaily_at=480"); computer = to_loader; W->left = part % 2; W->visit = (W->left ? 720 : 20) * SEC; plug(2990 * SEC, 3060 * SEC, COMPUTER); press(3000 * SEC, 200000);
    run(HOUR + 1800 * SEC); sound(); EXPECT(W->step == 1000, "the frame did not answer"); const int n = pictures(0, W->now); int hours = 0;
    for (int h = 1; h <= 48; h++) { EXPECT(W->sleeping, "awake at %d:30", h); hours += !W->panel.asleep; run(W->now + HOUR); sound(); }
    EXPECT(!hours, "the panel stands by while the chip sleeps, for %d of 48 hours after a visit in the loader", hours); EXPECT(pictures(0, W->now) == n + (part < 2 ? 0 : 2), "%d pictures in two days", pictures(0, W->now) - n);
    SAID("  %s, %s: the panel sleeps whenever the chip does\n", part < 2 ? "no automatic change" : "a change once a day", W->left ? "the page has left it in the loader, and the watchdog starts it" : "the page has had it in the loader");
}

// The battery is put in, once, or with a contact that opens and closes a few times. Such a start does not let the panel out of its reset only to send it to sleep: if just that makes the supply fail, it would never end
// (story "dip" in test_board.c). So the panel stands by at first; an hour later, at most, it sleeps, whatever else there is to do. Nothing is written into the settings for that. And a press draws at once, as always
static uint32_t settings_worn(void) { return W->wear[CFG_OFFSET / 4096] + W->wear[CFG_OFFSET / 4096 + 1] + W->wear[CFG_OFFSET / 4096 + 2]; }
enum { AS_USUAL, ONE_BROKEN, IN_DRAWING, IN_SAFE_MODE, NO_POWER };
static void put_in(int part)
{
    static const struct { const char *set, *what; int times, how; bool press; int photos; } P[] = {
        { "interval=0", "no automatic change", 1, AS_USUAL, 0, 3 }, { "interval=0", "no automatic change, the contact bounces", 7, AS_USUAL, 0, 3 }, { "interval=86400\ndaily_at=480", "a change once a day, the contact bounces", 7, AS_USUAL, 0, 3 },
        { "interval=0", "one place of the settings is broken", 3, ONE_BROKEN, 0, 3 }, { "interval=3600", "in the middle of a picture change", 3, IN_DRAWING, 0, 3 }, { "interval=0", "somebody presses the button at once", 2, AS_USUAL, 1, 3 },
        { "interval=0", "in the middle of a picture change, and somebody presses the button at once", 1, IN_DRAWING, 1, 3 }, { "interval=3600", "and breaks down until the frame is in safe mode", 1, IN_SAFE_MODE, 0, 3 }, { "interval=0", "it is empty, a press every ten minutes", 1, NO_POWER, 0, 3 },
        { "interval=0", "no photos, a press every ten minutes", 1, AS_USUAL, 0, 0 } };
    const int how = P[part].how; const bool often = how == NO_POWER || !P[part].photos; computer = NULL; begin(P[part].photos, P[part].set);
    if (how == ONE_BROKEN) { W->worn = CFG_OFFSET / 4096 + 1; W->worn_from = 700 * SEC; } if (how == NO_POWER) { W->low_from = HOUR; W->low_to = 9 * DAY; }
    if (part == 6) press(2 * HOUR, 200000);
    run(2 * HOUR - 100 * SEC); sound(); const int n = pictures(0, W->now); const uint32_t worn = settings_worn(); uint64_t t = part == 6 ? 2 * HOUR + 9 * SEC : how == IN_DRAWING ? W->wake_timer + 9 * SEC : 2 * HOUR; const uint64_t first = t;
    for (int i = 0; i < P[part].times; i++) { t = first + (uint64_t)i * (i + 1) * 45000; W->strike[W->strikes].at = t; W->strike[W->strikes++].end = END_CUT; }      // 0.09, 0.18 ... 0.54 s after the one before
    if (how == IN_SAFE_MODE) world_lie(first, first + 60 * SEC, PHOTOS_OFFSET, 0x10000, LIE_DIP);        // brown-outs, one in each normal start: safe mode does without the photos
    if (P[part].press) press(t + 370000, 200000);
    if (often) for (int i = 1; i <= 12; i++) press(t + (uint64_t)i * 600 * SEC, 200000);
    run(t + 60 * SEC); sound(); if (P[part].press) EXPECT(pictures(0, W->now) == n + 1 && W->panel.asleep, "%d pictures after a press, and the panel %s", pictures(0, W->now) - n, W->panel.asleep ? "sleeps" : "stands by");
    int minutes = 0; for (int m = 1; m <= 2880; m++) { run(t + (uint64_t)m * 60 * SEC + 30 * SEC); sound(); if (W->sleeping && !W->panel.asleep) minutes++; }        // (never in the middle of a start)
    EXPECT(minutes <= (often ? 10 : 60), "the battery has been put in, and the panel stands by for %d minutes of the next two days", minutes);
    if (often) EXPECT(!pictures(first, W->now), "a picture where there should be none");       // no press has drawn
    if (how == IN_SAFE_MODE) {                   // so many crashes in a row, that is safe mode. And nobody has to press the button: it tries again by itself
        const sum_t s = sum(first, first + HOUR); EXPECT(s.crashes == 4, "%d crashes", s.crashes); EXPECT(!pictures(first, first + 890 * SEC) && pictures(first, W->now) >= 46, "%d pictures in two days", pictures(first, W->now));
    }
    if (how != ONE_BROKEN && how != IN_SAFE_MODE) EXPECT(settings_worn() == worn, "the battery has been put in, and that costs %u erasures of the settings", (unsigned)(settings_worn() - worn));
    SAID("  the battery is put in, %s: after %d minutes the panel sleeps\n", P[part].what, minutes + 1);
}

// The same when the timer cannot be armed: then nothing comes after an hour, and only a press sends the panel to sleep. (A planned picture cannot come either)
static void no_hour(int part)
{
    computer = NULL; begin(3, "interval=0"); if (part) { W->arm_from = HOUR; W->arm_to = 9 * DAY; }
    W->cut_at = 2 * HOUR; run(2 * HOUR + 60 * SEC); sound(); int minutes = 0; for (int m = 1; m <= 2880; m++) { run(2 * HOUR + (uint64_t)m * 60 * SEC + 30 * SEC); sound(); minutes += W->sleeping && !W->panel.asleep; }
    double longest = 0; int starts = 0; for (int i = 0; i < W->starts; i++) if (W->start[i].at > 2 * HOUR + 60 * SEC) { starts++; if (W->start[i].alone / 1e6 > longest) longest = W->start[i].alone / 1e6; }      // the ones that come by themselves
    SAID("  the battery is put in, %s: the panel stands by for %d of 2880 minutes; %d starts since then, the longest %.2f s\n", part ? "and the timer cannot be armed" : "and the timer works", minutes, starts, longest); EXPECT(part || minutes <= 60, "the panel stands by for %d minutes", minutes);
    const int n = W->pics; press(W->now + 600 * SEC, 200000); run(W->now + 1200 * SEC); sound(); EXPECT(W->pics == n + 1 && W->panel.asleep, "%d pictures after a press, and the panel %s", W->pics - n, W->panel.asleep ? "sleeps" : "stands by");
}

// ---- S-C, P-A: how often it has crashed is not known. That is not "never" ----
// Whenever the panel starts the supply breaks down, so far that the memory for deep sleep is lost. The number of crashes could only be in the settings, and just then they cannot be read, or take nothing
static void uncounted(int part)
{
    const bool gone = part / 3 & 1, deaf = part >= 6; part %= 3; computer = NULL; begin(3, "interval=3600"); W->dip = gone ? 4 : 2; W->dip_from = ALONE; W->dip_to = 2 * DAY;
    if (deaf) { W->pin_from = ALONE; W->pin_to = 2 * DAY; }              // the first time in a row the program restarts for that: a start that no failure of the supply has begun
    if (part < 2) world_lie(ALONE + 60 * SEC, 2 * DAY, CFG_OFFSET, CFG_SIZE, part ? LIE_DEAD : LIE_BLANK); else world_lie(DAY + 500000, 2 * DAY, CFG_OFFSET + 0x1000, 0x1000, LIE_DEAD);      // 2: the press has just made it 3 crashes in a row, and now nobody can raise that
    W->most = 5900; press(DAY, 200000); press(2 * DAY + HOUR, 200000); run(4 * DAY); sound(); const sum_t a = sum(ALONE, DAY), b = sum(DAY, 2 * DAY);
    char t[90]; snprintf(t, sizeof t, "%s%s, %s", gone ? "power failures" : "brown-outs", deaf ? ", no button" : "", (const char *[]){ "the settings look erased", "the settings take nothing", "one place of them says nothing" }[part]); report(t, a); report("... the second day", b);          // (with 2 the settings are fine on the first day)
    EXPECT(a.starts < 250 && b.starts < 250 && a.awake < 300 && b.awake < 300, "%d and %d starts a day, awake for %.0f and %.0f s", a.starts, b.starts, a.awake, b.awake);
    EXPECT(pictures(3 * DAY, 4 * DAY) >= 23, "%d pictures on the second day after it", pictures(3 * DAY, 4 * DAY)); rounds_complete(3 * DAY, 3);
}

// ---- F-D: the frame is never taken into its loader while the panel is drawing ----
// LOADER: the frame says that it is ready, or that it is not. Once it is, nothing begins: whoever presses, whatever is due. At any moment the computer may now reset the chip into its loader
static int loader(int seconds)
{
    const uint8_t b = (uint8_t)seconds; const int s = ask(0x61, &b, 1);
    EXPECT(s != 2, "the frame does not know LOADER: nothing keeps it from drawing while it is being taken into its loader");
    return s;
}
static void nothing_begins(uint32_t was, int draws, const char *when)
{
    EXPECT(!W->panel.done && !W->panel.powered && (int)W->draws == draws, "the panel is at work although the frame has said that it is ready for the loader (%s)", when);
    EXPECT(crc_of_all() == was, "something was written although the frame has said that it is ready for the loader (%s)", when);
}
static void held(int seconds, const char *when)           // the frame has just said "ready" for so many seconds
{
    static const struct { uint8_t type; int len; const char *what; } NOT[] = { { 0x10, 21, "UPLOAD_BEGIN" }, { 0x30, 4, "DELETE" }, { 0x31, 4, "REORDER" }, { 0x32, 16, "CLEAR" }, { 0x40, 5, "SHOW" }, { 0x50, 13, "SETTINGS" }, { 0x51, 12, "TIME" }, { 0x52, 14, "RESET" }, { 0x60, 1, "REBOOT" } };
    const uint32_t was = crc_of_all(); const int draws = (int)W->draws; const uint64_t end = W->now + (uint64_t)seconds * SEC;
    for (int i = 0; W->now + 1200000 < end; i++) {
        nothing_begins(was, draws, when);
        const uint8_t p[24] = { 1 }; EXPECT(ask(NOT[i % 9].type, i % 9 == 5 ? (const void *)"interval=7200" : i % 9 == 3 ? (const void *)"ERASE-ALL-PHOTOS" : p, NOT[i % 9].len) == 7, "%s is not refused while the frame is held", NOT[i % 9].what);
        uint8_t zero[2] = { 0 }; EXPECT(!ask(0x20, zero, 2), "LIST is refused while the frame is held"); EXPECT(!ask(1, NULL, 0) && number("held") > 0 && number("held") <= seconds && shows("\"busy\":false"), "INFO while it is held: %.900s", answer);
        pause_us(100000);
    }
    nothing_begins(was, draws, when); while (W->now < end + 100000) pause_us(50000); EXPECT(shows("\"held\":") && number("held") == 0, "%ld s are left after the end", number("held"));
}
static void takes_hold(void)
{
    const int part = OWN(int)[0]; static const uint8_t next[5] = { 1 }; int s;
    if (W->now < ALONE) { load(); return; }
    if (part == 4) {                             // on trial: not before it has decided to stay
        int refused = 0; while ((s = loader(3)) == 7) { refused++; EXPECT(refused < 100, "never ready"); pause_us(100000); }
        EXPECT(!s && refused && W->ota == ESP_OTA_IMG_VALID, "status %d, after %d refusals, and the version is%s confirmed", s, refused, W->ota == ESP_OTA_IMG_VALID ? "" : " not"); held(3, "a new version"); W->step = 1000; return;
    }
    if (W->step >= 1000) return;
    if (part == 5) { EXPECT(shows("\"safe_mode\":true"), "that is not safe mode"); EXPECT(!loader(5) && shows("\"held\":") && number("held") > 0, "not in safe mode"); W->step = 1000; return; }
    wait_idle(); const uint64_t press_at = W->now;
    switch (part) {
    case 0:                                      // a press and a planned change come right after "ready"
        while (!shows("\"next_change_s\":") || number("next_change_s") > 3) pause_us(200000);
        EXPECT(!loader(8), "not ready although nothing is going on"); press(W->now + 60000, 200000); held(8, "a press, and the planned change is due"); break;
    case 1: EXPECT(!loader(60), "not ready"); W->cable[1].to = W->now + 2 * SEC; press(W->now + SEC, 200000); while (connected()) pause_us(50000); break;            // the computer goes: it is over
    case 2: {                                    // in the middle of a picture change. And nothing follows it, although the button has been pressed meanwhile
        EXPECT(!ask(0x40, next, 5), "SHOW is refused"); pause_us(3 * SEC); const int pics = W->pics; press(W->now, 200000); int refused = 0;
        while ((s = loader(5)) == 7) { refused++; pause_us(500000); EXPECT(refused < 60, "never ready"); }
        EXPECT(!s && refused > 20 && W->pics == pics + 1 && !W->panel.powered && !W->panel.done, "status %d after %d refusals: the picture change %s", s, refused, W->pics > pics ? "is over" : "was cut off"); held(5, "right after a picture change"); break; }
    case 3: { EXPECT(!ask(0x32, "ERASE-ALL-PHOTOS", 16), "CLEAR is refused"); while ((s = loader(6)) == 7) pause_us(500000); EXPECT(!s && shows("\"erasing\":") && number("erasing") > 0, "status %d; and something should be left to be erased", s); held(6, "erasing"); break; }
    case 6: {
        uint8_t b[2] = { 61, 0 }; loader(0); EXPECT(ask(0x61, b, 1) == 1 && ask(0x61, b, 0) == 1 && ask(0x61, b, 2) == 1 && !loader(0), "a senseless request is not refused, or \"let go\" is");
        EXPECT(!upload_begin(77) && !loader(30) && upload_data(77) == 7 && !loader(0), "half a photo is there"); EXPECT(upload_end(77) == 7 && !upload(77), "let go, but nothing works"); break; }
    case 7: { const uint64_t from = W->now; W->dead_from = W->now; W->dead_to = W->now + 60 * SEC; s = loader(5); EXPECT(!s && W->now - from < 11 * SEC, "status %d after %.1f s", s, (double)(W->now - from) / 1e6); break; }
    default: {                                   // at any moment of a picture change that the button has asked for
        const int pics = W->pics; press(press_at, 200000); pause_us((uint64_t)(part - 8) * 730000 + 30000);
        s = loader(4); EXPECT(s == 7 || !W->panel.powered, "ready, but the panel is at work"); if (!s) held(4, "a press a moment ago"); else EXPECT(s == 7, "status %d", s);
        pause_us(40 * SEC); EXPECT(W->pics == pics + 1, "%d pictures after one press", W->pics - pics); }
    }
    W->step = 1000;
}
static void hold(int part)
{
    begin(part == 3 ? 60 : 3, "interval=3600"); OWN(int)[0] = part; uint64_t t = 2 * HOUR - 200 * SEC; computer = takes_hold;
    if (part == 5) { W->crash_after = 300000; W->crash_from = t; W->crash_to = t + 4200000; }                   // four starts
    plug(t, t + 400 * SEC, COMPUTER); if (part != 4) press(t + 2 * SEC, 200000);
    if (part == 4) { run(ALONE + 60 * SEC); on_trial(); t = W->now; W->cable[1].from = t; W->cable[1].to = t + 60 * SEC; W->cfg_from = t; W->cfg_to = t + 2 * SEC; }      // it cannot decide at once
    run(t + 3 * HOUR); sound(); EXPECT(W->step == 1000, "the frame did not answer");
    static const char *const WHAT[] = { "a press and the planned change come right after \"ready\"", "the computer goes", "in the middle of a picture change", "while deleted photos are erased", "a version on trial", "safe mode", "senseless requests, half a photo", "the panel does not answer" };
    if (part < 8) SAID("  LOADER: %s\n", WHAT[part]); else if (part == 35) SAID("  LOADER at 28 moments of a picture change: never ready while the panel is at work\n");
    if (part == 0 || part == 1) EXPECT(pictures(W->cable[1].from, t + 400 * SEC) >= 1, "a press while it was held is forgotten");
    if (part != 3 && part != 5) EXPECT(pictures(t + 410 * SEC, t + 3 * HOUR) >= 2, "no pictures after it");
}

// ---- R-A: the panel has ended a drawing, and the flash takes no record of that ----
// From some moment around the end of a drawing on nothing of the list of photos can be read, or written either: for a minute, for three hours, or for two days. The frame tries for some seconds and sleeps; it is
// woken up by the timer or the button, it crashes, somebody resets it, the last watchdog does. As soon as the flash is there again the drawing is written down, once, and that photo does not come again before the others
static void unrecorded(int part)
{
    static const struct { const char *what; uint64_t for_; int how, end; bool press; } P[] = { { "for a minute", 60 * SEC, LIE_ERROR, 0, 0 }, { "for a minute, and somebody presses the button", 60 * SEC, LIE_ERROR, 0, 1 },
        { "for three hours", 3 * HOUR, LIE_DEAD, 0, 0 }, { "for two days", 2 * DAY, LIE_DEAD, 0, 1 }, { "for a minute, and it seems to be blank", 60 * SEC, LIE_BLANK, 0, 1 }, { "for a minute, and it says something else each time", 60 * SEC, LIE_NOISE, 0, 0 },
        { "for a minute, and the program crashes", 60 * SEC, LIE_DEAD, END_CRASH, 0 }, { "for a minute, and somebody resets the frame", 60 * SEC, LIE_ERROR, END_RESET, 1 }, { "for a minute, and the last watchdog ends that start", 60 * SEC, LIE_ERROR, END_LIMIT, 0 } };
    const int p = part % 9, photos_ = 4; double longest = 0, day = 0;
    begin(photos_, part < 9 ? "interval=3600" : "interval=3600\nshuffle=1"); run(ALONE + 2 * HOUR + 1200 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now"); const int n = W->pics; world_keep(10);
    run(W->now + HOUR); EXPECT(W->pics == n + 1, "no picture in this hour"); const uint64_t end = W->pic[n].at;
    for (int ms = -300; ms <= 700; ms += 20) {          // (so long it takes to switch the panel off and to write it down)
        world_back(); const uint64_t t = end + (uint64_t)((int64_t)ms * 1000), over = t + P[p].for_;
        world_lie(t, over, PHOTOS_OFFSET, 0x10000, P[p].how); if (P[p].press) { press(t + 25 * SEC, 200000); press(over + 100 * SEC, 200000); }
        if (P[p].end) { W->strike[0].at = end + 3 * SEC; W->strike[0].end = P[p].end; W->strikes = ms > 0 ? 1 : 0; }        // (before that the end of the drawing is not certain)
        run(over + 6 * HOUR); sound();
        const int all = strict(0, NEVER, ALL(photos_)), later = pictures(over, over + 6 * HOUR); sum_t s = sum(end - 60 * SEC, over + 6 * HOUR); if (s.longest > longest) longest = s.longest; if (s.awake / s.days > day) day = s.awake / s.days;
        EXPECT(all >= 1, "only %d complete rounds (%d ms)", all, ms); EXPECT(later >= 5, "only %d pictures in the 6 hours after that (%d ms)", later, ms);
    }
    EXPECT(longest < 45 && day < 750, "awake for %.0f s at a time, %.0f s a day", longest, day);
    SAID("  the list cannot be read %s, from 51 moments around the end of a drawing on%s: no photo comes twice. Awake for %.1f s at most, %.0f s a day\n", P[p].what, part < 9 ? "" : " (random order)", longest, day);
}

// ---- S-A: after "delete all" no list of before counts ever again ----
// Somebody has all photos deleted, from a list that works or from one that is lost, and at some moment of that, or soon after it, the power fails. If the frame has said that it is done, or says later that it has no photos, then none
// of them may come back, whatever can be read one day. Here the list of before stands in the flash again, as if that had taken nothing since; or it stands in some of the eight pairs. The ring alone cannot know then that there
// has been a newer one: the settings do. After that the new list is there again, and has to work
typedef struct { int asked, said, n; bool at_once; uint64_t from, to; } empty_t;
static uint8_t list_before[0x10000];             // the sixteen sectors, as they were
static const uint8_t *list_from(void)            // the number in the newest entry of the settings, in whichever place; NULL: they have still the format of 1.4
{
    const uint8_t *best = NULL;
    for (int i = 0; i < 48; i++) { const uint8_t *e = W->flash + CFG_OFFSET + 256 * i; if (i % 16 < 15 && rd32(e + 4) == 0x32535050 && !rd32(e + 252) && crc32_update(0, e, 176) == rd32(e + 176) && (!best || rd32(e + 8) >= rd32(best + 8))) best = e; }
    return best ? best + 32 + 136 : NULL;
}
static void empties(void)
{
    empty_t *d = OWN(empty_t); uint32_t id[404]; int no[404];
    if (W->now < ALONE) { load(); return; }
    if (!d->asked) {
        d->asked = 1; d->from = W->now; d->said = !ask(0x32, "ERASE-ALL-PHOTOS", 16); d->to = W->now;
        if (d->at_once) { EXPECT(d->said, "\"delete all\" is refused"); memcpy(W->flash + PHOTOS_OFFSET, list_before, sizeof list_before); hard_reset_now(); }
    }
    if (d->asked == 3) { EXPECT(!upload(9) && list(id, no) == 1 && no[0] == 9, "the new list does not work: %d photos", list(id, no)); d->asked = 4; return; }
    while (W->now < W->cable[W->cables - 1].from + 25 * SEC) pause_us(500000);           // (the settings may have come back by then)
    d->n = list(id, no);
}
static void visit(void) { plug(W->now + 10 * SEC, W->now + 45 * SEC, COMPUTER); press(W->now + 12 * SEC, 200000); run(W->now + 120 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now"); }
static void emptied(int part)
{
    static const char *const WAY[] = { "a list that works", "a lost list", "a list that works, while nobody knows the settings", "a lost list, while nobody knows the settings" };
    static uint8_t new[sizeof list_before]; uint8_t *const old = list_before; const int way = part % 4, turn = part / 4; const bool lost = way % 2, unknown = way / 2;
    begin(4, "interval=0\nname=Oma"); uint8_t *const ring = W->flash + PHOTOS_OFFSET; empty_t *const d = OWN(empty_t);
    run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now"); memcpy(old, ring, sizeof new); const uint32_t last = newest_list();
    if (lost) { const uint32_t g = newest_list(); for (int i = 0; i < 16; i++) if (rd32(ring + i * 4096 + 4) == g) ring[i * 4096 + 40] ^= 4; }      // (`old` has it as it was: one day it can be read again)
    memset(d, 0, sizeof *d); d->n = -2; computer = empties; world_keep(10);
    if (!unknown) {                              // "done", and the very next start finds the list of before. (While nobody knows the settings they cannot be told, and that is a limit of the design)
        d->at_once = true; visit(); EXPECT(d->said && d->n == -1, "\"done\", and at the next start the photos of before are back: %d of them", d->n);
    }
    int cuts = 0, done = 0, none = 0, before = 0, looks = 0, stands = 0; uint64_t from = 0, step = 0;
    for (int k = -1; k < 30; k++) {              // first without a cut, to see how long it takes. Then so many of them, up to half as long again
        world_back(); if (unknown) { W->cfg_from = W->now; W->cfg_to = W->now + 30 * SEC; }
        if (k >= 0) { W->cut_at = from + step * (uint64_t)(8 * k + 2 * turn); cuts++; }
        visit(); const empty_t was = *d; EXPECT(was.asked == 1, "the frame did not answer");
        if (k < 0) { EXPECT(was.said && !was.n, "\"delete all\": %s, and then %d photos", was.said ? "done" : "refused", was.n); from = was.from; step = (was.to - was.from) * 3 / 2 / 240 + 1; }
        done += was.said; none += was.n < 0; before += was.n > 0; EXPECT(!was.said || !was.n, "it was done, and after a power failure there are %d photos", was.n); EXPECT(was.n < 0 ? lost : !was.n || (was.n == 4 && !lost), "%d photos after a power failure", was.n);
        if (was.n) continue;
        const uint8_t *number = list_from(); EXPECT(number && rd32(number) > last && rd32(number) <= newest_list(), "the settings do not know the new list: %u, the one before had %u, and now it is %u", number ? rd32(number) : 0, last, newest_list());
        memcpy(new, ring, sizeof new);
        for (int v = 0; v < 3; v++) {            // the whole list of before, and two mixtures
            const uint32_t some = v ? (uint32_t)(k + 2) * 2654435761u >> 8 * v : 0xFFFF; int was_old = 0;
            for (int i = 0; i < 16; i++) { const bool o = some >> (v == 1 ? i / 2 : i) & 1; memcpy(ring + 4096 * i, (o ? old : new) + 4096 * i, 4096); was_old += o; }
            d->asked = 2; d->n = -2; visit(); looks++; EXPECT(d->n == -1 || !d->n, "the photos of before are back: %d of them, with %d sectors of the old list. \"Delete all\" was %s", d->n, was_old, was.said ? "done" : "cut off, and there were no photos any more"); stands += !d->n;
        }
        memcpy(ring, new, sizeof new); d->asked = 3; visit(); EXPECT(d->asked == 4, "the frame did not answer");
    }
    SAID("  \"delete all\", %s: %d power cuts, about %.0f ms apart. %d times it had said \"done\", %d times nothing had happened, %d times the list was still lost. Then %d looks with sectors of the old list: never a photo of before, %d times the new list counts\n",
         WAY[way], cuts, (double)(8 * step) / 1000, done - 1, before, none, looks, stands);
    EXPECT(cuts == 30 && done > 5 && looks > 45, "that proves nothing");
}

// The settings are told the number of a list once: on a new frame when that has got its list, on one that comes from 1.4 after the update. Then the frame changes its photo 300 times, and not one byte more is written into them
static void told_once(int part)
{
    begin(3, "interval=3600\nname=Oma"); run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now"); uint8_t *const cfg = W->flash + CFG_OFFSET;
    if (part) {
        const fmt_record_t r = { .generation = 41, .photos = 2, .settings = { .interval = 3600, .battery_mark = 1, .daily_at = 480, .name = "Oma" } };
        for (int k = 0; k < 3; k++) format_settings(cfg + 4096 * k, &r);
        on_trial(); run_until_asleep(W->now + 30 * SEC, W->now + HOUR); sound(); EXPECT(W->sleeping && W->ota == ESP_OTA_IMG_VALID, "the new version did not stay");
        run(W->now + 2 * HOUR); sound();         // (its first starts take the settings over, place by place)
    }
    const uint8_t *number = list_from(); EXPECT(number && rd32(number) && rd32(number) <= newest_list(), "the settings do not know from which number on the list counts");
    const uint32_t knows = rd32(number), was = crc32_update(0, cfg, CFG_SIZE), worn = settings_worn(); const uint64_t from = W->now; const uint32_t list = newest_list();
    run(from + 300 * HOUR + 60 * SEC); sound(); const int n = pictures(from, W->now); number = list_from();
    EXPECT(n >= 300, "only %d pictures", n); EXPECT(rd32(number) == knows && crc32_update(0, cfg, CFG_SIZE) == was && settings_worn() == worn, "something was written into the settings during %d picture changes", n);
    SAID("  %s: the settings know that the list counts from number %u on. %d picture changes later it is at %u, and nothing was written into them\n", part ? "a frame of 1.4 after the update" : "a new frame", knows, n, newest_list()); EXPECT(newest_list() > list + 300, "no records");
}

// The settings do not know yet from which number on the list counts, and one of their places is out of order. By itself the frame does not save it then: nobody waits for that, and with one more place in trouble a saving can leave
// settings that nobody knows. The next setting that the owner changes takes the number along
static void changes_the_name(void) { if (W->now < ALONE) load(); if (W->step != 100) return; pause_us(8 * SEC); EXPECT(!ask(0x50, "name=Opa", 8), "a change of the settings is refused"); W->step = 101; }
static void taken_along(int part)
{
    computer = NULL; begin(3, "interval=3600\nname=Oma"); computer = changes_the_name; run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now"); const int place = part % 3;
    const fmt_record_t r = { .generation = 60000, .photos = 2, .settings = { .interval = 3600, .battery_mark = 1, .daily_at = 480, .name = "Oma" } };
    for (int k = 0; k < 3; k++) format_place(W->flash + CFG_OFFSET + 4096 * k, k, &r);
    world_lie(W->now, NEVER, CFG_OFFSET + 4096 * (uint32_t)place, 4096, part < 3 ? LIE_DEAD : LIE_BLANK);
    const uint64_t from = W->now; run(from + 12 * HOUR); sound(); const int n = pictures(from, W->now); const uint8_t *number = list_from();
    EXPECT(number && !rd32(number), "the frame has saved the number by itself, and one place is in trouble"); EXPECT(n >= 11, "only %d pictures in twelve hours", n);
    W->step = 100; plug(W->now + 10 * SEC, W->now + 90 * SEC, COMPUTER); press(W->now + 12 * SEC, 200000); run(W->now + 120 * SEC); sound(); EXPECT(W->step == 101, "the frame did not answer");
    number = list_from(); EXPECT(number && rd32(number) && rd32(number) <= newest_list(), "the owner has changed a setting, and the settings still do not know from which number on the list counts");
    SAID("  place %d of the settings %s: %d pictures in twelve hours, and the settings do not know from which number on the list counts. With the owner's next change they do: %u\n", place + 1, part < 3 ? "does not answer" : "looks blank", n, rd32(number));
}

// ---- the slowest flash there is: 0.4 s for each sector that is erased, and one sector of the list takes nothing any more ----
// "Delete all" of a lost list, or the first list on a new frame, then erases more sectors in a row than fit into the time of the watchdog that has an eye on the tasks (15 s). It must not end the start in the middle of that: the
// computer would get no answer, and a new version could seem to crash. And the list that is there then has to work
typedef struct { bool new; int s; uint64_t from, longest; uint32_t before, most; } slow_t;
static int asks(uint8_t type, const char *text)  // ... and how long the frame has said nothing, however often it was asked
{
    slow_t *d = OWN(slow_t); if (!d->from) { d->from = W->now; d->before = W->erased; }
    const int s = ask(type, text, (int)strlen(text)); if (s < 0) return s;
    if (W->now - d->from > d->longest) { d->longest = W->now - d->from; d->most = W->erased - d->before; }
    d->from = 0; return s;
}
static void begins_a_list(void)
{
    slow_t *d = OWN(slow_t); uint32_t id[404]; int no[404], s = 7;
    if (W->now < ALONE) { load(); return; }
    if (W->step == 101) { EXPECT(list(id, no) == 1 && no[0] == 9, "the new list does not work: %d photos", list(id, no)); W->step = 102; }
    if (W->step > 100) return;
    if (W->step < 100 && !d->new) { EXPECT(shows("\"lost\":true"), "the list is not lost"); s = asks(0x32, "ERASE-ALL-PHOTOS"); EXPECT(s <= 0, "\"delete all\" is refused: %d", s); }
    W->step = 100;                               // (only once: it has to work the first time)
    while (connected() && (asks(1, "") || !memmem(answer, (size_t)answer_len, "\"store\":\"ok\"", 12))) pause_us(100000);
    if (!connected()) return;
    EXPECT(!number("photos"), "%ld photos in a new list", number("photos"));
    for (int i = 0; i < 20 && (s = upload(9)) == 7; i++) pause_us(SEC);
    EXPECT(!s, "the new list takes no photo: %d", s); W->step = 101; hard_reset_now();
}
static void slow_list(int part)
{
    const bool new = part / 2; uint64_t longest = 0; uint32_t most = 0; setenv("SLOWFLASH", "1", 1);
    begin(3, "interval=0"); run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now");
    if (new) { memset(W->flash + PHOTOS_OFFSET, 0xFF, 0x10000); install_first(); W->ota = ESP_OTA_IMG_PENDING_VERIFY; W->sleeping = false; W->reason = ESP_RST_USB; W->causes = 0; }
    else for (int i = 0; i < 0x10000; i++) W->flash[PHOTOS_OFFSET + i] ^= (uint8_t)(0x55 >> i % 3);
    computer = begins_a_list; W->step = 0; world_keep(12);
    for (uint32_t k = 0; k < 16; k++) {
        world_back(); slow_t *d = OWN(slow_t); memset(d, 0, sizeof *d); d->new = new;
        const uint64_t t = W->now; W->worn = PHOTOS_OFFSET / 4096 + k; W->worn_from = t; W->worn_erases = part % 2; plug(t + (new ? 0 : 10 * SEC), t + 200 * SEC, COMPUTER); if (!new) press(t + 12 * SEC, 200000);
        run(t + 300 * SEC); sound();
        for (int i = 0; i < W->starts; i++) EXPECT(W->start[i].at < t || (W->start[i].end != END_WATCHDOG && W->start[i].end != END_CRASH), "a new list, and the watchdog has ended the start in the middle of it (sector %u)", k);
        EXPECT(W->step == 102 && W->ota == ESP_OTA_IMG_VALID, "no list has been begun (sector %u, step %d)", k, W->step);
        if (d->longest > longest) { longest = d->longest; most = d->most; }
    }
    SAID("  %s with the slowest flash, and each of the 16 sectors of the list in turn %s: up to %u erases in a row, the computer waits for up to %.1f s, and the list works\n",
         new ? "the first list on a new frame" : "\"delete all\" of a lost list", part % 2 ? "can be erased, and takes nothing else" : "keeps what it holds", most, (double)longest / 1e6);
}

static const story_t STORY[] = {
    FAILS(deleted, 4, "but it was deleted"), TOLD(first, 3), TOLD(broken_place, 6), FAILS(two_bits, 4, "other settings are in force"), FAILS(disturbed, 3, "was disturbed. After that the frame said"),
    FAILS(quick, 30, "came again before all others"), FAILS(waits, 8, "came again before all others"), FAILS(new_order, 4, "a new order was given"), FAILS(unrecorded, 18, "came again before all others"), FAILS(just_ended, 9, "came again before all others"),
    TOLD(emptied, 16), TOLD(told_once, 2), TOLD(taken_along, 6), TOLD(slow_list, 4),
    FAILS(unplugged, 12, "after the computer had gone"), FAILS(unarmed, 9, "and nothing ends it"), TOLD(at_eight, 2), FAILS(stands_still, 4, "and nothing ends it"), TOLD(each_time, 4), TOLD(paths, WAYS), FAILS(cold, 2, "high voltage is on"), FAILS(uncounted, 12, "again and again"), TOLD(bad_contact, 5), FAILS(dead_hub, 5, "again and again"), FAILS(plays, 6, "does not connect it"), FAILS(looks, 2, ""), TOLD(each_minute, 3), TOLD(visited, 4), TOLD(put_in, 10), TOLD(no_hour, 2), FAILS(hold, 36, "does not know LOADER") };
int main(int n, char **v) { return tell(n, v, STORY, (int)(sizeof STORY / sizeof STORY[0])); }
