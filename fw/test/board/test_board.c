// SPDX-License-Identifier: MIT
// Stories: the whole firmware on the simulated board (board.c), for days, with one thing going wrong in each of them. What is checked is what an owner
// or a battery would notice: which pictures were on the screen, when, and how long the chip was awake. usage: board [-v] [STORY ...]
#include "story.h"

// ---- stories ----
static void rotation(void)
{
    begin(5, "interval=3600"); run(5 * DAY); sound();
    sum_t s = sum(ALONE, 5 * DAY); report("a new picture every hour, nothing goes wrong", s);
    int want = (int)((5 * DAY - ALONE) / HOUR);
    EXPECT(pictures(ALONE, 5 * DAY) >= want - 1, "%d pictures in 5 days", pictures(ALONE, 5 * DAY));
    EXPECT(s.mah < 2.5 && s.longest < 20, "%.2f mAh a day, awake for %.1f s", s.mah, s.longest);
    rounds_complete(ALONE, 5);
    begin(5, "interval=0"); run(5 * DAY); sound(); s = sum(ALONE, 5 * DAY); report("rotation off", s);
    EXPECT(!s.starts, "%d starts although nothing is to be done", s.starts);
}
// The computer comes back at the end of a story, and somebody presses the button: does the frame say that all is well?
static void look(void)
{
    if (W->now < ALONE) { load(); return; }
    wait_idle(); W->step = 1000;
    EXPECT(shows("\"store\":\"ok\"") && shows("\"settings_ok\":true") && shows("\"safe_mode\":false") && number("photos") == photos,
           "with a computer again: store, settings, safe mode or the %ld photos are not in order: %.600s", number("photos"), answer);
}
static void and_look(uint64_t at) { plug(at - 20 * SEC, at + 300 * SEC, COMPUTER); press(at, 200000); computer = look; }
static void looked(void) { EXPECT(W->step == 1000, "the frame did not answer the computer at the end"); }
static void hang(void)
{
    begin(3, "interval=3600"); W->hang_from = ALONE; W->hang_to = 10 * DAY; and_look(10 * DAY + HOUR); run(10 * DAY + 2 * HOUR); sound(); looked();
    sum_t a = sum(ALONE, DAY), b = sum(DAY, 10 * DAY);
    report("the panel driver never comes back: first day", a); report("... the nine days after", b);
    EXPECT(a.awake < 1500 && b.awake / b.days < 120, "awake for %.0f s on the first day, then %.0f s a day", a.awake, b.awake / b.days);
    begin(3, "interval=3600"); W->busy_from = ALONE; W->busy_to = 100 * DAY; run(10 * DAY); sound();
    b = sum(DAY, 10 * DAY); report("the panel stays busy for good: after the first day", b);
    EXPECT(b.awake / b.days < 1500, "awake for %.0f s a day", b.awake / b.days);
}
static void timer(void)
{
    begin(3, "interval=3600"); W->arm_from = ALONE; W->arm_to = 5 * HOUR; press(6 * HOUR, 200000); run(6 * HOUR); sound();
    sum_t a = sum(ALONE, 6 * HOUR); report("the timer cannot be armed", a);
    EXPECT(a.awake < 200, "awake for %.0f s in six hours, %d starts", a.awake, a.starts);
}
static void crash(void)
{
    const double AFTER[] = { 1, 19, 21, 50, 77, 119, 200 };
    for (int i = 0; i < 7; i++) {
        begin(3, "interval=3600"); W->crash_after = (uint64_t)(AFTER[i] * 1e6); W->crash_from = ALONE; W->crash_to = 100 * DAY;
        // something keeps it awake long enough to crash each time: a panel that stays busy does
        W->busy_from = ALONE; W->busy_to = 100 * DAY;
        run(2 * DAY); sound();
        char t[80]; snprintf(t, sizeof t, "a crash %.0f s after every start", AFTER[i]);
        sum_t a = sum(ALONE, 2 * DAY); report(t, a);
        EXPECT(a.awake / a.days < 2000, "awake for %.0f s a day, %d crashes", a.awake / a.days, a.crashes);
    }
}
static void unreadable(void)
{
    begin(3, "interval=3600"); W->bad_photo = photo_number(3); W->bad_from = ALONE; W->bad_to = 4 * HOUR + ALONE; run(DAY); sound();
    report("one of three photos cannot be read for four hours", sum(ALONE, DAY));
    rounds_complete(ALONE, 3);
}

static char where[120];
static void ask_settings(void)
{
    if (W->now < ALONE) { load(); return; }
    wait_idle(); W->step = 1000;
    EXPECT(shows("\"settings_ok\":true") && number("interval") == 3600 && number("daily_at") == 481 && shows("\"name\":\"Oma\""),
           "%s: the owner's settings are gone: %.*s", where, answer_len, answer);
}
// One bit is read wrong, once, somewhere in the settings: at an ordinary start, and at the first start of a new version on trial. ESP-IDF's settings
// storage erases an entry whose checksum does not fit, for good, and then says that it never existed.
static void bit(void)
{
    begin(2, "interval=3600\nname=Oma\ndaily_at=481"); run(ALONE + 60 * SEC); sound();
    EXPECT(W->sleeping, "the frame should sleep now");
    world_keep(4);
    static uint8_t before[CFG_SIZE]; memcpy(before, W->flash + CFG_OFFSET, CFG_SIZE);
    int places = 0, back = 0, kept_ = 0;
    for (int trial = 0; trial < 2; trial++)
        for (uint32_t i = trial; i < CFG_SIZE * 8; i += 5) {
            if (before[i / 8] == 0xFF) continue;                                  // nothing is written there
            world_back();
            W->flip = CFG_OFFSET * 8 + i; W->flip_at = W->now;
            uint64_t t = W->now + 2 * HOUR;
            if (trial) { W->ota = ESP_OTA_IMG_PENDING_VERIFY; W->cut_at = W->now + SEC; }
            places++;
            run(t); sound();
            if (W->ota == ESP_OTA_IMG_VALID) {
                kept_ += trial;
                computer = NULL; W->step = 0; plug(t - 20 * SEC + 2 * HOUR, t + 3 * HOUR, COMPUTER); press(t + 2 * HOUR, 200000);
                snprintf(where, sizeof where, "bit %u of byte 0x%x was read wrong once%s", i % 8, i / 8, trial ? " while a new version was on trial, and it confirmed itself" : "");
                computer = ask_settings; run(t + 2 * HOUR + 30 * SEC); sound();
                EXPECT(W->step == 1000, "the frame did not answer");
            } else {
                back++;
                EXPECT(!memcmp(before, W->flash + CFG_OFFSET, CFG_SIZE), "the new version went back, but has changed the settings storage (bit %u of byte 0x%x read wrong once)", i % 8, i / 8);
            }
        }
    SAID("  %d single wrong bits in the settings storage: the owner's settings are in force afterwards (new versions: %d confirmed, %d went back)\n", places, kept_, back);
}

// Somebody presses again while the first picture is still being drawn (the screen takes 18 s, so everybody does). What the button did during light sleep
// must not be taken for one long press: that would bring up the info page, or go back.
static void impatient(void)
{
    for (int k = 0; k < 40; k++) {
        begin(6, "interval=0"); uint64_t t = ALONE + 60 * SEC; press(t, 200000);
        for (int i = 0; i < 1 + k % 4; i++) press(t + 700000 + (uint64_t)k * 50000 + (uint64_t)i * 1300000, 250000);
        run(t + 300 * SEC); sound();
        int pages = 0, p = 0, before = 0; for (int i = 0; i < W->pics; i++) if (W->pic[i].at > t) { pages += !PHOTO(i); p++; } else before = PHOTO(i);
        EXPECT(!pages, "%d more presses, the first one %.2f s after the one that woke it up: a page nobody asked for", 1 + k % 4, 0.7 + k * 0.05);
        EXPECT(p == 2 || (p == 1 && k < 6), "%d more presses, the first one %.2f s after the one that woke it up: %d refreshes instead of 2 (photo before: %d)", 1 + k % 4, 0.7 + k * 0.05, p, before);
    }
    SAID("  one press, and one to four more while the picture is being drawn: a photo each time, never a page\n");
}
// Neither the timer nor the button can be armed. Sleeping then would be for ever. When it is over the frame has to come back by itself
static void nowake(void)
{
    begin(3, "interval=3600"); W->arm_from = W->pin_from = ALONE - 100 * SEC; W->arm_to = W->pin_to = 3 * DAY; run(5 * DAY); sound();
    sum_t a = sum(ALONE, 3 * DAY), b = sum(4 * DAY, 5 * DAY); report("nothing can be armed for three days", a); report("... the second day after that", b);
    EXPECT(a.awake / a.days < 1500, "awake for %.0f s a day", a.awake / a.days);
    EXPECT(pictures(4 * DAY, 5 * DAY) >= 20, "%d pictures on the second day after it", pictures(4 * DAY, 5 * DAY));
    rounds_complete(4 * DAY, 3);
}
// "Delete all" with many photos, and the cable is pulled at once: what is left has to be erased in the short times the frame is awake
static int marks(void) { int n = 0; for (int s = 0; s < 404; s++) for (uint32_t o = 0; o < 0x8000; o += 4) if (rd32(W->flash + PHOTOS_OFFSET + 0x10000 + s * 0x8000 + o) != UINT32_MAX) { n++; break; } return n; }
static void clear_all(void)
{
    if (W->step >= 1000) return;
    load(); W->step = 1000;
    EXPECT(!ask(0x32, "ERASE-ALL-PHOTOS", 16), "CLEAR was not done");
    plug(W->now + SEC, W->now + 2 * SEC, NOTHING); W->cable[0].to = W->now + 500000;
}
static void erase(void)
{
    static const char *SET[] = { "interval=3600", "interval=0" };
    for (int k = 0; k < 2; k++) {
        begin(150, SET[k]); computer = clear_all; run(4 * DAY); sound();
        EXPECT(W->step == 1000, "not cleared");
        uint64_t out = W->cable[0].to; sum_t a = sum(0, 4 * DAY); a.awake -= out / 1e6; char t[80]; snprintf(t, sizeof t, "150 photos deleted, cable out at once (%s)", SET[k]); report(t, a);
        int left = marks(); uint32_t most = 0; for (int i = 0; i < 404 * 8; i++) if (W->wear[(PHOTOS_OFFSET + 0x10000) / 4096 + i] > most) most = W->wear[(PHOTOS_OFFSET + 0x10000) / 4096 + i];
        uint32_t index = 0; for (int i = 0; i < 16; i++) if (W->wear[PHOTOS_OFFSET / 4096 + i] > index) index = W->wear[PHOTOS_OFFSET / 4096 + i];
        EXPECT(!left, "after four days %d slots are not blank (the same slot erased up to %u times)", left, (unsigned)most);
        EXPECT(most <= 2 && index < 30, "a photo's slot was erased %u times, a sector of the index %u times", (unsigned)most, (unsigned)index);
        EXPECT(a.longest < 90, "awake for %.0f s at a time", a.longest);
        EXPECT(a.awake < 220, "awake for %.0f s in all", a.awake);
    }
}
// Battery almost empty for two days, somebody presses now and then; then charged elsewhere
static void lowbatt(void)
{
    begin(3, "interval=3600"); W->low_from = ALONE; W->low_to = 2 * DAY; for (int i = 1; i < 20; i++) press(ALONE + (uint64_t)i * 2 * HOUR, 200000); press(2 * DAY + HOUR, 200000); run(4 * DAY); sound();
    sum_t a = sum(ALONE, 2 * DAY), b = sum(3 * DAY, 4 * DAY); report("battery at 3.3 V for two days, 19 presses", a); report("... charged again, second day", b);
    EXPECT(!a.draws, "%d refreshes with an empty battery", a.draws);
    EXPECT(a.awake / a.days < 60, "awake for %.0f s a day with an empty battery", a.awake / a.days);
    EXPECT(pictures(3 * DAY, 4 * DAY) >= 23, "%d pictures on a day with a charged battery", pictures(3 * DAY, 4 * DAY));
    rounds_complete(3 * DAY, 3);
}
// Something presses the button all the time: a child, a bag
static void fidget(void)
{
    static const struct { const char *what; uint64_t every, held; } HOW[] = { { "a press every 0.7 s", 700000, 200000 }, { "a press every 3 s", 3 * SEC, 300000 }, { "a press of 2 s every 5 s", 5 * SEC, 2 * SEC }, { "a press of 6 s every 8 s", 8 * SEC, 6 * SEC }, { "a press of 12 s every 14 s", 14 * SEC, 12 * SEC }, { "a press every 21 s", 21 * SEC, 200000 } };
    for (int k = 0; k < 6; k++) {
        begin(8, "interval=0"); uint64_t t = 2 * HOUR; int n = 0; for (; t < 4 * HOUR && n < 4000; t += HOW[k].every, n++) press(t, HOW[k].held);
        uint64_t to = t; run(DAY); sound();
        sum_t a = sum(2 * HOUR, to), b = sum(to + HOUR, DAY); char txt[80]; snprintf(txt, sizeof txt, "%s for %.0f min", HOW[k].what, (double)(to - 2 * HOUR) / 60e6); report(txt, a);
        a.days = 1; SAID("     %.0f s awake in this time, %d refreshes\n", a.awake, a.draws);
        EXPECT(a.awake < 3700, "awake for %.0f s", a.awake);
        EXPECT(b.awake < 30, "awake for %.0f s after it was over", b.awake);
    }
}
// A cable without a computer at the other end that talks: a charger, a hub without power, a computer that sleeps
static void cables(void)
{
    static const int KIND[] = { CHARGER, HUB };
    for (int k = 0; k < 2; k++) {
        begin(3, "interval=3600"); plug(HOUR, 100 * DAY, KIND[k]); for (int i = 0; i < 4; i++) press(2 * HOUR + (uint64_t)i * 5 * HOUR + 1200 * SEC, 200000);
        run(4 * DAY); sound();
        sum_t a = sum(HOUR, 4 * DAY); report(k ? "at a hub or computer that never talks" : "at a charger", a);
        EXPECT(a.longest < 45 && a.awake / a.days < 700, "awake for %.0f s at a time, %.0f s a day", a.longest, a.awake / a.days);
        rounds_complete(ALONE, 3);
    }
}
// A new version on trial meets a fault: either it goes back without having changed anything, or it confirms itself and everything is in order
static uint32_t crc_of_all(void) { return crc32_update(crc32_update(0, W->flash + CFG_OFFSET, CFG_SIZE), W->flash + PHOTOS_OFFSET, 0x10000 + 8 * 0x8000); }
static void trial(void)
{
    static const char *WHAT[] = { "nothing", "the settings cannot be read", "one photo cannot be read", "the panel stays busy", "the panel driver hangs", "no timer", "no button", "neither timer nor button", "it crashes after 0.3 s", "it crashes after 3 s", "it crashes after 30 s", "battery low", "the battery falls out after 0.4 s" };
    begin(3, "interval=3600\nname=Oma"); run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now");
    world_keep(8); uint32_t before = crc_of_all();
    for (int k = 0; k < 13; k++) {
        world_back(); W->ota = ESP_OTA_IMG_PENDING_VERIFY; W->sleeping = false; W->reason = ESP_RST_USB; W->causes = 0;
        uint64_t from = W->now, to = W->now + 2 * HOUR;
        if (k == 1) { W->cfg_from = from; W->cfg_to = to; }
        if (k == 2) { W->bad_photo = photo_number(2); W->bad_from = from; W->bad_to = to; }
        if (k == 3) { W->busy_from = from; W->busy_to = to; }
        if (k == 4) { W->hang_from = from; W->hang_to = to; }
        if (k == 5 || k == 7) { W->arm_from = from; W->arm_to = to; }
        if (k == 6 || k == 7) { W->pin_from = from; W->pin_to = to; }
        if (k >= 8 && k <= 10) { W->crash_after = k == 8 ? 300000 : k == 9 ? 3 * SEC : 30 * SEC; W->crash_from = from; W->crash_to = to; }
        if (k == 11) { W->low_from = from; W->low_to = to; }
        if (k == 12) W->cut_at = from + 700000;
        run_until_asleep(from + 60 * SEC, from + DAY); sound();
        bool back = W->ota != ESP_OTA_IMG_VALID;
        SAID("  %-38s %s\n", WHAT[k], back ? "goes back to the version before" : "confirmed");
        if (back) EXPECT(crc_of_all() == before, "it went back, but has changed photos or settings");
        else EXPECT(k != 1 && k != 8 && k != 12, "confirmed although %s", WHAT[k]);
        if (!k) EXPECT(!back, "a new version without any fault went back");
    }
}

static const struct { const char *name; void (*run)(void); } STORY[] = {
    { "rotation", rotation }, { "hang", hang }, { "timer", timer }, { "nowake", nowake }, { "crash", crash }, { "unreadable", unreadable }, { "erase", erase }, { "impatient", impatient },
    { "lowbatt", lowbatt }, { "fidget", fidget }, { "cables", cables }, { "trial", trial }, { "bit", bit } };
int main(int n, char **v)
{
    int bad = 0, first = 1;
    if (n > 1 && !strcmp(v[1], "-v")) { verbose = true; first = 2; }
    for (size_t i = 0; i < sizeof STORY / sizeof STORY[0]; i++) {
        bool on = first == n;
        for (int k = first; k < n; k++) on |= !strcmp(v[k], STORY[i].name);
        if (!on) continue;
        printf("%s\n", STORY[i].name); fflush(stdout);
        pid_t p = fork(); int st;
        if (!p) { STORY[i].run(); fflush(stdout); _exit(0); }
        waitpid(p, &st, 0);
        if (st) { bad = 1; printf("  FAILED: %s\n", STORY[i].name); }
    }
    printf(bad ? "BOARD: FAILED\n" : "board: all stories passed\n");
    return bad;
}
