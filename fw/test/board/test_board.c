// SPDX-License-Identifier: MIT
// Stories: the whole firmware on the simulated board (board.c), for days, with one thing going wrong in each of them. What is checked is what an owner
// or a battery would notice: which pictures were on the screen, when, and how long the chip was awake. usage: board [-v] [STORY ...]
#include "story.h"

// ---- stories ----
static void rotation(int part)
{
    if (part) {
        begin(5, "interval=0"); run(5 * DAY); sound(); sum_t s = sum(ALONE, 5 * DAY); report("rotation off", s);
        EXPECT(!s.starts, "%d starts although nothing is to be done", s.starts);
        return;
    }
    begin(5, "interval=3600"); run(5 * DAY); sound();
    sum_t s = sum(ALONE, 5 * DAY); report("a new picture every hour, nothing goes wrong", s);
    int want = (int)((5 * DAY - ALONE) / HOUR);
    EXPECT(pictures(ALONE, 5 * DAY) >= want - 1, "%d pictures in 5 days", pictures(ALONE, 5 * DAY));
    EXPECT(s.mah < 2.5 && s.longest < 20, "%.2f mAh a day, awake for %.1f s", s.mah, s.longest);
    rounds_complete(ALONE, 5);
}
// Nothing is wrong with the frame, and a computer asks it how it is, all the time, whatever it is doing. It must never complain: the page would pass that on
static void well(void)
{
    static const char *const FINE[] = { "\"store\":\"ok\"", "\"settings_ok\":true", "\"safe_mode\":false", "\"lost\":false", "\"damaged\":0,", "\"unreadable\":0,", "\"stuck\":0,", "\"crashes\":0,", "\"arm_fails\":0", "\"battery_low\":false",
        "\"battery_locked\":false", "\"update\":\"confirmed\"" };
    for (unsigned i = 0; i < sizeof FINE / sizeof FINE[0]; i++) EXPECT(shows(FINE[i]), "%s is missing, although nothing is wrong: %.700s", FINE[i], answer);
    EXPECT(shows("\"ever\":false,") || shows("\"ever\":true,\"ok\":true"), "the last picture change is called a failure: %.900s", answer);
    W->step += shows("\"busy\":true");
}
static void asks_all_the_time(void)
{
    static const uint8_t next[5] = { 1 };
    for (int n = 1; n <= 4; n++) { EXPECT(!upload((uint32_t)n), "photo %d was not taken", n); well(); }
    for (int k = 0; k < 12 && connected(); k++) {
        if (k == 3) { uint32_t ids[] = { id_of(3), id_of(1), id_of(2), id_of(4) }; EXPECT(!ask(0x31, ids, sizeof ids), "no new order"); }
        if (k == 5) EXPECT(!delete_photo(2), "not deleted");
        if (k == 7) EXPECT(!ask(0x50, "shuffle=1\ninterval=3600", 24), "settings were not taken");
        if (k == 10) EXPECT(!ask(0x32, "ERASE-ALL-PHOTOS", 16), "not deleted");
        well(); if (k < 10) EXPECT(!ask(0x40, next, sizeof next), "SHOW is refused");
        for (int i = 0; i < 100; i++) { well(); pause_us(200000); }
    }
    while (connected()) { well(); pause_us(5 * SEC); }
}
static void calm(int part)
{
    (void)part;
    world_new(); W->verbose = verbose; press(30 * SEC, 200000); plug(20 * SEC, HOUR, COMPUTER); computer = asks_all_the_time; run(5 * HOUR); sound();
    EXPECT(W->step > 500, "it was asked only %d times while it was drawing", W->step); SAID("  asked how it is all the time, %d times while it was drawing: nothing to complain about\n", W->step);
}
// Two months at a computer, where the frame never sleeps. A new picture every day, or somebody asks for one now and then: day 60 is no different from day 1. (After 24 days
// a time long gone can look like one still to come, after 49 days the milliseconds begin anew.) Between the pictures time runs 250 times as fast
static void ask_now_and_then(void)
{
    static const int DAYS[] = { 1, 20, 26, 40, 49, 50, 60 };
    if (W->step >= 1000) return;
    load(); wait_idle(); W->step = 1000;
    for (unsigned i = 0; i < sizeof DAYS / sizeof DAYS[0]; i++) {
        W->slow = 250; while (W->now < (uint64_t)DAYS[i] * DAY) pause_us(60 * SEC);
        W->slow = 1; pause_us(20 * SEC);
        int before = W->pics; uint8_t next[5] = { 1 }; EXPECT(!ask(0x40, next, sizeof next), "day %d: the next photo is refused", DAYS[i]);
        pause_us(40 * SEC); EXPECT(W->pics == before + 1, "day %d: somebody asks for the next photo, and nothing happens", DAYS[i]);
    }
}
static int asked_loader;             // before that the frame has been held for the loader, for 30 seconds: 1 = that has run out by itself; 2 = it could not be held just then, and nobody has asked again
static void changes_daily(void)
{
    if (W->step >= 1000) return;
    load(); wait_idle(); const uint8_t next[5] = { 1 }, held[1] = { 30 };
    if (asked_loader == 2) { EXPECT(!ask(0x40, next, 5), "no next photo"); pause_us(3 * SEC); }
    if (asked_loader) { const int s = ask(0x61, held, 1); EXPECT(s == (asked_loader == 2 ? 7 : 0) || s == 2, "LOADER is answered with %d", s); pause_us(60 * SEC); }
    W->step = 1000; W->slow = 250;
}
static void months(int part)
{
    world_new(); W->verbose = verbose; photos = 3; snprintf(settings, sizeof settings, part == 1 ? "interval=0" : "interval=86400");
    W->slow_from = HOUR; W->slow_to = 70 * DAY; W->slow = 1; press(30 * SEC, 200000); plug(20 * SEC, 70 * DAY, COMPUTER); asked_loader = part > 1 ? part - 1 : 0; computer = part == 1 ? ask_now_and_then : changes_daily;
    run(61 * DAY); sound(); EXPECT(W->starts <= 2, "%d starts, although it should have been awake all the time", W->starts); rounds_complete(ALONE, 3);
    if (part != 1) for (int day = 1; day < 60; day++) EXPECT(pictures(day * DAY, (day + 1) * DAY) == 1, "%d pictures on day %d", pictures(day * DAY, (day + 1) * DAY), day + 1);
    SAID("  %s, for 60 days at a computer: %d pictures\n", (const char *[]){ "a new picture every day", "somebody asks for the next photo now and then", "a new picture every day, and once it was held for the loader", "a new picture every day, and once it could not be held for the loader" }[part], pictures(0, W->now));
}
// The motion sensor runs and does not take the order to stop, for five hours. It gets it again with every start
static void sensor(int part)
{
    (void)part;
    begin(3, "interval=3600"); W->deaf = 5 * HOUR; run(DAY); sound();
    report("the motion sensor takes no orders for five hours", sum(ALONE, DAY)); EXPECT(!W->sensing, "it is still running");
}
// The computer comes back at the end of a story, and somebody presses the button: does the frame say that all is well?
static void look_at_it(void)
{
    wait_idle();
    EXPECT(shows("\"store\":\"ok\"") && shows("\"settings_ok\":true") && shows("\"safe_mode\":false") && number("photos") == photos,
           "with a computer again: store, settings, safe mode or the %ld photos are not in order: %.600s", number("photos"), answer);
}
static void look(void) { if (W->now < ALONE) load(); else { look_at_it(); W->step = 1000; } }
static void and_look(uint64_t at) { plug(at - 20 * SEC, at + 300 * SEC, COMPUTER); press(at, 200000); computer = look; }
static void looked(void) { EXPECT(W->step == 1000, "the frame did not answer the computer at the end"); }
static void hang(int part)
{
    if (part == 2) {                             // the light sleep during a drawing has to end by itself: nothing else watches the panel then
        begin(3, "interval=3600"); W->busy_from = W->arm_from = ALONE + 1800 * SEC; W->busy_to = W->arm_to = DAY; run(2 * DAY); sound();
        sum_t s = sum(ALONE, 2 * DAY); report("the panel stays busy, and the timer cannot be switched on either", s);
        EXPECT(s.longest < 180 && s.awake / s.days < 600, "awake for %.0f s at a time, %.0f s a day", s.longest, s.awake / s.days);
        return;
    }
    if (part) {
        begin(3, "interval=3600"); W->busy_from = ALONE; W->busy_to = 100 * DAY; run(10 * DAY); sound();
        sum_t b = sum(DAY, 10 * DAY); report("the panel stays busy for good: after the first day", b);
        EXPECT(b.awake / b.days < 1500, "awake for %.0f s a day", b.awake / b.days);
        return;
    }
    begin(3, "interval=3600"); W->hang_from = ALONE; W->hang_to = 10 * DAY; and_look(10 * DAY + HOUR); run(10 * DAY + 2 * HOUR); sound(); looked();
    sum_t a = sum(ALONE, DAY), b = sum(DAY, 10 * DAY);
    report("the panel driver never comes back: first day", a); report("... the nine days after", b);
    EXPECT(a.awake < 1500 && b.awake / b.days < 120, "awake for %.0f s on the first day, then %.0f s a day", a.awake, b.awake / b.days);
}
// The timer cannot be armed: the button alone has to do. Afterwards the changes go on with the next press
static void timer(int part)
{
    sum_t a;
    if (part) {                                  // once, and never again: a restart is enough to go on as planned
        begin(3, "interval=3600"); run(HOUR); W->arm_from = W->wake_timer; W->arm_to = DAY; W->arm_times = 2; run(DAY); sound();
        a = sum(HOUR, DAY); report("the timer cannot be armed once", a);
        EXPECT(a.crashes == 1 && pictures(HOUR, DAY) >= 22, "%d crashes, %d pictures in 23 hours", a.crashes, pictures(HOUR, DAY));
        return;
    }
    begin(3, "interval=3600"); W->arm_from = ALONE; W->arm_to = 5 * HOUR; press(4 * HOUR, 200000); press(6 * HOUR, 200000); run(DAY); sound();
    a = sum(ALONE, 6 * HOUR); sum_t b = sum(6 * HOUR, DAY); report("the timer cannot be armed for five hours, a press", a); report("... another press an hour after that, until the next day", b);
    EXPECT(a.awake < 60 && a.crashes == 0, "awake for %.0f s in six hours, %d starts, %d crashes", a.awake, a.starts, a.crashes);
    EXPECT(pictures(6 * HOUR, DAY) >= 17, "%d pictures in the 18 hours after it", pictures(6 * HOUR, DAY));
}
static void crash(int part)
{
    // The short ones: almost before it can do anything. The last four: on the cable of a computer that is switched off, which looks like one that could repair the frame
    const double after = (const double[]){ 1, 19, 21, 50, 77, 119, 200, 0.012, 0.03, 0.07, 0.15, 0.07, 1, 21, 119 }[part]; const bool cable = part > 10;
    begin(3, "interval=3600"); W->crash_after = (uint64_t)(after * 1e6); W->crash_from = ALONE; W->crash_to = 100 * DAY;
    // something keeps it awake long enough to crash each time: a panel that stays busy does
    W->busy_from = ALONE; W->busy_to = 100 * DAY;
    if (cable) plug(ALONE + SEC, 100 * DAY, HUB);
    run(2 * DAY); sound();
    char t[80]; snprintf(t, sizeof t, "a crash %.3g s after every start%s", after, cable ? ", on a dead cable" : "");
    sum_t a = sum(ALONE, 2 * DAY); report(t, a);
    EXPECT(a.awake / a.days < 2000 && a.crashes < 100, "awake for %.0f s a day, %d crashes", a.awake / a.days, a.crashes);
}
// The battery is so weak that the supply breaks down whenever the panel is let out of its reset, and every way to sleep leads through that. Then it is charged
static void dip(int part)
{
    static const struct { int dip; const char *what; } P[] = { { 1, "a brown-out" }, { 2, "a brown-out, the memory is lost" }, { 3, "a crash" }, { 4, "no supply at all: a power-on" }, { 42, "2 and 4 in turn" }, { 41, "1 and 4 in turn" }, { 34, "4 and 3 in turn" },
        { 4211, "1, 1, 2 and 4 in turn" }, { 4, "4, no automatic change" }, { 41, "1 and 4, no automatic change" } };
    const bool off = part > 7;
    begin(3, off ? "interval=0" : "interval=3600"); W->dip = P[part].dip; W->dip_from = ALONE + 1800 * SEC; W->dip_to = 2 * DAY; if (off) W->cut_at = ALONE + HOUR; press(DAY, 200000); press(2 * DAY + HOUR, 200000); run(4 * DAY); sound();
    sum_t a = sum(ALONE, DAY), b = sum(DAY, 2 * DAY), c = sum(3 * DAY, 4 * DAY); char t[80]; snprintf(t, sizeof t, "the panel starts: %s; the first day", P[part].what);
    report(t, a); report("... a press, the second day", b); report("... charged, a press, the second day after it", c);
    int most = 30; for (int d = P[part].dip; d; d /= 10) if (d % 10 == 4) most = 80;       // after a power-on nobody knows how often: then three starts an hour for some tenths of a second, as long as that goes on
    EXPECT(a.starts < most && b.starts < most && a.awake < 12 && b.awake < 12, "%d and %d starts, awake for %.0f and %.0f s", a.starts, b.starts, a.awake, b.awake);
    if (off) { EXPECT(pictures(2 * DAY, 4 * DAY) == 1, "%d pictures after a press", pictures(2 * DAY, 4 * DAY)); return; }
    EXPECT(pictures(3 * DAY, 4 * DAY) >= 23, "%d pictures on the second day after it", pictures(3 * DAY, 4 * DAY)); rounds_complete(3 * DAY, 3);
}
// The settings cannot be read for twelve hours. The change that was planned before stays planned, and nobody plans another one: there are no usual settings that would count instead. The button works all the
// time. As soon as the settings can be read again the owner's choice goes on
static void unknown(int part)
{
    begin(3, part ? "interval=0" : "interval=7200"); W->cfg_from = 3 * HOUR; W->cfg_to = 15 * HOUR; press(6 * HOUR, 200000); run(3 * DAY); sound();
    report(part ? "settings unreadable for twelve hours, rotation off" : "settings unreadable for twelve hours, a new picture every two hours", sum(3 * HOUR, 15 * HOUR));
    const int before = pictures(3 * HOUR, 15 * HOUR), n = pictures(15 * HOUR, 3 * DAY);
    EXPECT(before == (part ? 1 : 2), "%d pictures while they were unreadable, one of them for a press", before); EXPECT(part ? !n : n >= 27 && n <= 29, "%d pictures from then on", n);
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
// storage erases an entry whose checksum does not fit, for good, and then says that it never existed. Or the bit has changed for good while the frame slept.
static void bit(int part)
{
    begin(2, "interval=3600\nname=Oma\ndaily_at=481"); run(ALONE + 60 * SEC); sound();
    EXPECT(W->sleeping, "the frame should sleep now");
    world_keep(4);
    static uint8_t before[CFG_SIZE]; memcpy(before, W->flash + CFG_OFFSET, CFG_SIZE);
    int places = 0, back = 0, kept_ = 0;
    for (int trial = 0; trial < 3; trial++)                                       // 2: it has changed for good
        for (uint32_t i = trial + 5 * (uint32_t)part; i < CFG_SIZE * 8; i += 5 * 8) {      // eight parts
            if (before[i / 8] == 0xFF) continue;                                  // nothing is written there
            world_back();
            if (trial < 2) { W->flip = CFG_OFFSET * 8 + i; W->flip_at = W->now; } else W->flash[CFG_OFFSET + i / 8] ^= (uint8_t)(1 << i % 8);
            uint64_t t = W->now + 2 * HOUR;
            if (trial == 1) on_trial();
            places++;
            run(t); sound();
            if (W->ota == ESP_OTA_IMG_VALID) {
                kept_ += trial == 1;
                computer = NULL; W->step = 0; plug(t - 20 * SEC + 2 * HOUR, t + 3 * HOUR, COMPUTER); press(t + 2 * HOUR, 200000);
                snprintf(where, sizeof where, "bit %u of byte 0x%x %s", i % 8, i / 8, trial > 1 ? "has changed for good" : trial ? "was read wrong once while a new version was on trial, and it confirmed itself" : "was read wrong once");
                computer = ask_settings; run(t + 2 * HOUR + 30 * SEC); sound();
                EXPECT(W->step == 1000, "the frame did not answer");
            } else {
                back++;
                EXPECT(!memcmp(before, W->flash + CFG_OFFSET, CFG_SIZE), "the new version went back, but has changed the settings storage (bit %u of byte 0x%x read wrong once)", i % 8, i / 8);
            }
        }
    SAID("  %d single wrong bits in the settings storage: the owner's settings are in force afterwards (new versions: %d confirmed, %d went back)\n", places, kept_, back);
}

// The battery is taken out while new settings are being saved, at any moment of it. From then on what was being written may read differently each time (part 1: until something is written there
// once more). The first start after it decides which settings count, and all others have to find the same: also when nothing is saved any more
static void saves_and_looks(void)
{
    uint64_t *cut = (uint64_t *)W->own;
    if (W->now < ALONE) { load(); return; }
    if (!cut[1]) { cut[1] = W->now; if (cut[0]) W->cut_at = W->now + cut[0]; const int s = ask(0x50, "name=New", 8); EXPECT(!s, "not saved: %d", s); W->step = 1002; cut[2] = W->now; }
    for (int i = 0; i < 2; i++, pause_us(7 * SEC)) {
        const int now = !shows("\"settings_ok\":true") ? 0 : shows("\"name\":\"New\"") ? 1002 : 1001;
        if (now && W->step < 1000) W->step = now;
        EXPECT(!now || W->step == now, "a saving was cut off %u us after the request, and later the settings change by themselves: \"%s\" is in force again", (unsigned)cut[0], now == 1002 ? "New" : "Old");
    }
}
static void undecided(int part)
{
    begin(2, "interval=0\nname=Old"); computer = saves_and_looks; uint64_t *cut = (uint64_t *)W->own; int n = 0, taken = 0;
    for (uint64_t t = HOUR; t < 7 * HOUR; t += HOUR) { plug(t, t + 40 * SEC, COMPUTER); press(t + 2 * SEC, 200000); }
    run(HOUR - SEC); sound(); world_keep(4); run(HOUR + 60 * SEC); sound(); EXPECT(W->step == 1002 && cut[2] > cut[1], "not saved"); const uint64_t took = cut[2] - cut[1], step = took / 250;
    for (uint64_t at = 1 + (uint64_t)part * step / 2; at < took; at += step, n++) { world_back(); W->firm = part; W->noise += (uint32_t)at * 7919; cut[0] = at; run(7 * HOUR); sound(); EXPECT(W->step > 1000, "the frame did not answer"); taken += W->step == 1002; }
    SAID("  the power fails at %d moments of the %.0f ms in which new settings are saved: the new ones %d times, the old ones %d times, and that holds\n", n, (double)took / 1e3, taken, n - taken);
}
// One cell of the settings stays 0 for good: in the newest entry of one of the three places, in the page after it, which is the next one to be used, or in the text by which that place shows that it can be read. None of that
// costs anything as long as that place is not erased. The entry comes once more behind the damage, a page with a cell like that is left out, and nothing is erased for it, neither at once nor later (there are 168 wake-ups a week).
// After two weeks all three places are in order. Then somebody changes the settings sixty times, so the places are erased and begun anew. After that a cell among the entries keeps its place from ever being blank again, and
// that one is out of use. The two others are enough: every change is saved at once
static long settings_erased(void) { long n = 0; for (uint32_t o = CFG_OFFSET; o < CFG_OFFSET + CFG_SIZE; o += 4096) n += W->wear[o / 4096]; return n; }
static void sixty_changes(void)
{
    if (W->now < ALONE) { load(); return; }
    if (W->step == 1000) return;
    look_at_it(); W->own[0] = (uint8_t)number("settings_places");
    for (int i = 1; i <= 60; i++) { char t[40]; snprintf(t, sizeof t, "name=%d", i); EXPECT(!ask(0x50, t, (int)strlen(t)), "change %d of the settings is not saved", i); snprintf(t, sizeof t, "\"name\":\"%d\"", i); EXPECT(shows(t), "change %d is saved, and the frame says something else: %.600s", i, answer); }
    W->own[1] = (uint8_t)number("settings_places"); W->step = 1000;
}
static void stuckbit(int part)
{
    static const char *const WHERE[] = { "in the newest entry", "in the next page", "in the text at the end" };
    begin(3, "interval=3600"); run(2 * HOUR); sound(); uint8_t *const p = W->flash + CFG_OFFSET + part % 3 * 4096; int page = 14; long n[4] = { settings_erased() };
    while (page && rd32(p + 256 * page) == UINT32_MAX) page--;
    uint8_t *cell = part / 3 == 2 ? p + 4090 : p + 256 * (page + part / 3) + 100; int bit = 0; while (!(*cell >> bit & 1)) if (++bit == 8) bit = 0, cell++;       // one that is still 1: there is no way back
    *cell &= (uint8_t)~(1 << bit); W->dead_cell = (uint32_t)(cell - W->flash) * 8 + (uint32_t)bit;
    for (int k = 1; k < 3; k++) { run_until_asleep(k * 7 * DAY, k * 7 * DAY + HOUR); sound(); n[k] = settings_erased(); }
    and_look(14 * DAY + HOUR); computer = sixty_changes; run(14 * DAY + 2 * HOUR); sound(); looked(); n[3] = settings_erased();
    SAID("  a cell of the settings stays 0, %s of place %d: %ld erasures in a week at a new picture every hour, and %ld in the next one; then 60 changes, all saved, %ld erasures of the three places, and %d of them in order\n", WHERE[part / 3], part % 3, n[1] - n[0], n[2] - n[1], n[3] - n[2], W->own[1]);
    EXPECT(n[2] == n[0], "the settings are erased %ld times in a week and %ld times in the next one, although nobody changes them", n[1] - n[0], n[2] - n[1]);
    EXPECT(W->own[0] == 3 && W->own[1] >= (part / 3 == 2 ? 3 : 2), "one cell is damaged, and after two weeks %d places are in order, after sixty changes %d", W->own[0], W->own[1]);
    EXPECT(n[3] - n[2] <= 45, "%ld erasures for sixty changes", n[3] - n[2]);
}

// Somebody presses again while the first picture is still being drawn (the screen takes 18 s, so everybody does). What the button did during light sleep
// must not be taken for one long press: that would bring up the info page, or go back.
static void impatient(int part)
{
    for (int k = part; k < 40; k += 4) {
        begin(6, "interval=0"); uint64_t t = ALONE + 60 * SEC; press(t, 200000);
        for (int i = 0; i < 1 + k % 4; i++) press(t + 700000 + (uint64_t)k * 50000 + (uint64_t)i * 1300000, 250000);
        run(t + 300 * SEC); sound();
        int pages = 0, p = 0, before = 0; for (int i = 0; i < W->pics; i++) if (W->pic[i].at > t) { pages += !PHOTO(i); p++; } else before = PHOTO(i);
        EXPECT(!pages, "%d more presses, the first one %.2f s after the one that woke it up: a page nobody asked for", 1 + k % 4, 0.7 + k * 0.05);
        EXPECT(p == 2 || (p == 1 && k < 6), "%d more presses, the first one %.2f s after the one that woke it up: %d refreshes instead of 2 (photo before: %d)", 1 + k % 4, 0.7 + k * 0.05, p, before);
    }
    SAID("  one press, and %d more while the picture is being drawn: the next photo, never a page\n", 1 + part);
}
// The button cannot be armed for three days: the timer alone has to do, and the planned changes go on all the time. Also if the battery falls out now and then
static void deaf(int part)
{
    begin(3, "interval=3600"); W->pin_from = ALONE - 100 * SEC; W->pin_to = 3 * DAY;
    for (int i = 1; part && i <= 12; i++) { run_until_asleep(i * 5 * HOUR, 5 * DAY); W->strike[W->strikes].at = W->wake_timer + 3 * SEC; W->strike[W->strikes++].end = END_CUT; }
    run(5 * DAY); sound();
    sum_t s = sum(ALONE, 5 * DAY); report(part ? "... and the battery falls out every five hours" : "the button cannot be switched on for the wake-up for three days", s);
    EXPECT(s.crashes <= 1 + W->strikes && s.longest < 20, "%d crashes, awake for %.1f s", s.crashes, s.longest);
    EXPECT(pictures(ALONE, 5 * DAY) >= 118 - W->strikes, "%d pictures in 5 days", pictures(ALONE, 5 * DAY));      // with every cut the hour begins anew
    rounds_complete(ALONE, 3);
}
// All photos have been shown, and the first picture of a new round does not succeed. Then photos are added: they belong to the round that is still open, and come first
static void five_more(void)
{
    if (W->now < ALONE) { load(); return; }
    for (uint32_t n = 4; n <= 8; n++) EXPECT(!upload(n), "photo %u was not taken", (unsigned)n);
    W->step = 1000;
}
static void opening(int part)
{
    begin(3, part ? "interval=3600\nshuffle=1" : "interval=3600"); computer = five_more;
    for (uint64_t t = HOUR; pictures(0, W->now) < 3; t += HOUR) run_until_asleep(t, DAY);
    uint64_t t = W->wake_timer, fifth = 0; int k = 0;
    W->busy_from = t - SEC; W->busy_to = t + 500 * SEC; plug(t + 150 * SEC, t + 400 * SEC, COMPUTER); press(t + 155 * SEC, 200000); press(t + 600 * SEC, 200000);
    run(t + 20 * HOUR); sound(); looked();
    for (int i = 0; i < W->pics && k < 5; i++) if (W->pic[i].at > t) { EXPECT(PHOTO(i) > 3, "photo %d came again, but only %d of the 5 new ones had been shown", PHOTO(i), k); k++; fifth = W->pic[i].at; }
    EXPECT(k == 5, "only %d pictures", k); rounds_complete(fifth + SEC, 8);
    SAID("  the first picture of a new round fails, then five photos are added (%s): they come first, then a round of all\n", part ? "random order" : "in order");
}
// "Delete all" with many photos, or on a full frame, and the cable is pulled at once: what is left has to be erased in the short times the frame is awake
static int marks(void) { int n = 0; for (int s = 0; s < 404; s++) for (uint32_t o = 0; o < 0x8000; o += 4) if (rd32(W->flash + PHOTOS_OFFSET + 0x10000 + s * 0x8000 + o) != UINT32_MAX) { n++; break; } return n; }
static void clear_all(void)
{
    if (W->step >= 1000) return;
    load(); W->step = 1000;
    EXPECT(!ask(0x32, "ERASE-ALL-PHOTOS", 16), "CLEAR was not done");
    plug(W->now + SEC, W->now + 2 * SEC, NOTHING); W->cable[0].to = W->now + 500000;
}
static void erase(int part)
{
    const char *set = part % 2 ? "interval=0" : "interval=3600"; const int n = part < 2 ? 150 : 404;
    begin(n, set); computer = clear_all; run(4 * DAY); sound();
    EXPECT(W->step == 1000, "not cleared");
    uint64_t out = W->cable[0].to; sum_t a = sum(0, 4 * DAY); a.awake -= out / 1e6; char t[80]; snprintf(t, sizeof t, "%d photos deleted, cable out at once (%s)", n, set); report(t, a);
    int left = marks(); uint32_t most = 0; for (int i = 0; i < 404 * 8; i++) if (W->wear[(PHOTOS_OFFSET + 0x10000) / 4096 + i] > most) most = W->wear[(PHOTOS_OFFSET + 0x10000) / 4096 + i];
    uint32_t index = 0; for (int i = 0; i < 16; i++) if (W->wear[PHOTOS_OFFSET / 4096 + i] > index) index = W->wear[PHOTOS_OFFSET / 4096 + i];
    EXPECT(!left, "after four days %d slots are not blank (the same slot erased up to %u times)", left, (unsigned)most);
    EXPECT(most <= 2 && index < (part < 2 ? 100 : 160), "a photo's slot was erased %u times, a sector of the index %u times", (unsigned)most, (unsigned)index);
    EXPECT(a.longest < 22, "awake for %.1f s at a time", a.longest);
    EXPECT(a.awake < 80 + n, "awake for %.0f s in all", a.awake);
}
// One sector of the index is worn out, and "Delete all" is the first change that notices it. The cable is pulled at once, so the frame sleeps after every failure.
static void clear_worn(void)
{
    if (W->step >= 1000) return;
    load(); W->step = 1000; W->worn_from = W->now;
    int refused = 0; for (int s; (s = ask(0x32, "ERASE-ALL-PHOTOS", 16));) {
        EXPECT(++refused < 3, "Delete all is refused again and again"); EXPECT(s == 6, "status %d says that nothing has changed, but nobody can know that", s); pause_us(6 * SEC);
    }
    plug(W->now + SEC, W->now + 2 * SEC, NOTHING); W->cable[0].to = W->now + 500000;
}
static void worn(int part)
{
    int sector = part % 16;
    begin(60, "interval=0"); W->worn = PHOTOS_OFFSET / 4096 + (uint32_t)sector; W->worn_erases = part < 16; W->worn_from = UINT64_MAX; computer = clear_worn; run(2 * DAY); sound();
    EXPECT(W->step == 1000, "not cleared");
    uint32_t others = 0; for (int i = 0; i < 16; i++) if (i / 2 != sector / 2 && W->wear[PHOTOS_OFFSET / 4096 + i] > others) others = W->wear[PHOTOS_OFFSET / 4096 + i];
    int left = marks(); EXPECT(!left, "after two days %d slots are not blank, for sector %d of the index is worn out", left, sector);
    EXPECT(W->starts < 60 && others < 100, "%d starts, a sector of the index erased %u times", W->starts, (unsigned)others);
    if (sector == 15) SAID("  each of the 16 index sectors worn out, so that it %s, when everything is deleted, and the cable pulled at once: all of it is erased\n", part < 16 ? "stays blank" : "cannot even be erased");
}
// Battery almost empty for a day, and somebody presses the button never, once an hour or twice; then it is charged elsewhere. What does the frame use of the rest?
static void lowbatt(int part)
{
    const int n = part * 24; begin(3, "interval=3600"); W->low_from = ALONE; W->low_to = 2 * DAY; for (int i = 0; i < n; i++) press(ALONE + (uint64_t)(600 + 1800 * i) * SEC, 200000);
    press(2 * DAY + HOUR, 200000); run(4 * DAY); sound(); char t[80]; snprintf(t, sizeof t, "battery at 3.3 V for 24 hours, %d presses", n);
    sum_t a = sum(ALONE, ALONE + DAY); report(t, a); EXPECT(!a.draws, "%d refreshes with an empty battery", a.draws);
    SAID("    awake for %.1f s in these 24 hours, %.1f s at most at a time\n", a.awake, a.longest); EXPECT(a.awake < 5 + 1.5 * n && a.longest < 2, "awake for %.0f s with an empty battery, %.1f s at a time", a.awake, a.longest);
    EXPECT(pictures(3 * DAY, 4 * DAY) >= 23, "%d pictures on a day with a charged battery", pictures(3 * DAY, 4 * DAY));
    rounds_complete(3 * DAY, 3);
}
// Something presses the button all the time: a child, a bag
static void fidget(int k)
{
    static const struct { const char *what; uint64_t every, held; } HOW[] = { { "a press every 0.7 s", 700000, 200000 }, { "a press every 3 s", 3 * SEC, 300000 }, { "a press of 2 s every 5 s", 5 * SEC, 2 * SEC }, { "a press of 6 s every 8 s", 8 * SEC, 6 * SEC }, { "a press of 12 s every 14 s", 14 * SEC, 12 * SEC }, { "a press every 21 s", 21 * SEC, 200000 } };
    begin(8, "interval=0"); W->most = 5900; uint64_t t = 2 * HOUR; int n = 0; for (; t < 5 * HOUR && n < 4000; t += HOW[k].every, n++) press(t, HOW[k].held);
    uint64_t to = t; press(to + HOUR, 200000); run(DAY); sound();
    sum_t a = sum(2 * HOUR, to), b = sum(to + HOUR, DAY); char txt[80]; snprintf(txt, sizeof txt, "%s for %.0f min", HOW[k].what, (double)(to - 2 * HOUR) / 60e6); report(txt, a);
    a.days = 1; SAID("     %.0f s awake in this time, %d refreshes\n", a.awake, a.draws);
    // the allowance of half an hour (awake_core.h), a twelfth of the time, the last picture, and what noticing a press costs
    EXPECT(a.awake < 1800 + (double)(to - 2 * HOUR) / 12e6 + 20 + a.starts * 0.12, "awake for %.0f s", a.awake);
    EXPECT(b.awake < 30 && b.draws == 1, "an hour after it was over a press brings the next photo, as usual: %d refreshes, awake for %.0f s", b.draws, b.awake);
}
// The allowance is used up, and then a bad contact closes and opens all the time: every closing starts the chip
static void chatter(int k)
{
    static const struct { uint64_t every, closed; } HOW[] = { { 100000, 50000 }, { SEC, 100000 }, { 5200000, 5100000 } };
    begin(8, "interval=0"); W->most = 5950; uint64_t t = 2 * HOUR; for (int i = 0; i < 1300; i++, t += 5 * SEC) press(t, 2 * SEC);
    const uint64_t from = t += SEC; for (; t < from + 1300 * SEC; t += HOW[k].every) press(t, HOW[k].closed);
    press(t + 6 * HOUR, 200000); run(t + 7 * HOUR); sound();
    // 30 ms for the loader and the start of the system each time, with the processor at work. The allowance goes on growing: it pays for a picture now and then
    sum_t a = sum(from, t), b = sum(t + 6 * HOUR, t + 7 * HOUR); double awake = a.awake + a.starts * 0.03, mah = a.mah + a.starts * 0.03 * 25 / 3600 / a.days;
    SAID("  nothing is left of the allowance, and the contact closes for %.0f ms every %.0f ms: %d starts in %.0f s; the chip runs for %.1f%% of the time, that would be %.0f mAh a day\n",
         HOW[k].closed / 1e3, HOW[k].every / 1e3, a.starts, a.days * 86400, awake / a.days / 864, mah);
    EXPECT(a.starts < 2 * a.days * 86400 / 5.05 + 10 && mah < 70, "%d starts in %.0f s, %.0f mAh a day", a.starts, a.days * 86400, mah);
    EXPECT(b.draws == 1, "hours after that a press brings %d pictures", b.draws);
}
// Something holds the button for half an hour, and the sleeping chip does not notice that it is let go: a weak battery lifts the pin only halfway. It has a look now and then
static void unseen(int part)
{
    begin(3, part ? "interval=3600" : "interval=0"); press(3 * HOUR, HOUR / 2); W->unseen_from = 3 * HOUR; W->unseen_to = 100 * DAY; press(DAY, 300000); press(DAY + HOUR, 300000); run(2 * DAY); sound();
    sum_t a = sum(4 * HOUR, DAY); report(part ? "a release nobody notices, a new picture every hour" : "a release nobody notices, rotation off", a);
    int n = 0; for (int i = 0; i < W->starts; i++) n += W->start[i].at >= DAY && W->start[i].by_button && W->start[i].draws;
    EXPECT(n == 2, "of two presses on the next day %d brought a picture", n); EXPECT(a.starts < (part ? 45 : 3), "%d starts until then", a.starts);
}
// "Daily" means once for each day of the calendar. The chip has two clocks, one for the time awake and one for the time asleep, and a computer puts the time right, shortly before the
// moment of the change or shortly after it. `wrong`: so many seconds the frame's clock is ahead, until a computer comes on day 3, so many seconds after midnight
static struct { int ppm, wrong; uint32_t comes; } const CLOCKS[] = { { 500, 0, 0 }, { -500, 0, 0 }, { 5000, 0, 28700 }, { -5000, 0, 28700 }, { 0, 300, 28520 }, { 0, 300, 28700 }, { 0, 300, 28860 }, { 0, -300, 28700 },
    { 0, -300, 28860 }, { 0, -300, 29150 }, { 500, 5000, 25200 }, { 500, -5000, 32000 }, { 0, 20000, 14400 }, { 0, -20000, 43200 } };
static void sets_the_clock(void)
{
    int k = W->own[0], wrong = CLOCKS[k].wrong; uint8_t c[12] = { 0 };
    if (W->step >= 1001 || (W->step == 1000 && W->now < 3 * DAY)) return;
    wr32(c, (uint32_t)((int64_t)(MIDNIGHT + W->now / SEC) + (W->step < 1000 ? wrong : 0))); EXPECT(!ask(0x51, c, 12), "TIME refused");
    if (W->step < 1000) load();
    W->step = W->step == 1000 ? 1001 : 1000;
}
static void daily(int k)
{
    begin(6, "interval=86400\ndaily_at=480"); W->own[0] = (uint8_t)k; W->ppm = CLOCKS[k].ppm; computer = sets_the_clock;
    if (CLOCKS[k].comes) { plug(3 * DAY + CLOCKS[k].comes * SEC, 3 * DAY + (CLOCKS[k].comes + 100) * SEC, COMPUTER); press(3 * DAY + (CLOCKS[k].comes + 2) * SEC, 200000); }
    else { plug(DAY + 5 * HOUR, DAY + 10 * HOUR, COMPUTER); press(DAY + 5 * HOUR + 2 * SEC, 200000); }      // at a computer over the moment itself: the clocks have three hours to run apart
    run(12 * DAY); sound(); int days[12] = { 0 };
    for (int i = 0; i < W->pics; i++) if (W->pic[i].at > HOUR && PHOTO(i)) days[W->pic[i].at / DAY]++;
    for (int d = 0; d < 12; d++) EXPECT(days[d] == 1 || (abs(CLOCKS[k].wrong) > 10000 && d == 3), "%d pictures on day %d (slow clock %+d ppm, wrong by %d s until a computer comes at %u s on day 3)", days[d], d, CLOCKS[k].ppm, CLOCKS[k].wrong, (unsigned)CLOCKS[k].comes);
    SAID("  daily at 08:00, slow clock %+5d ppm, clock wrong by %+6d s until %02u:%02u on day 3: one picture on each of 12 days\n", CLOCKS[k].ppm, CLOCKS[k].wrong, (unsigned)CLOCKS[k].comes / 3600, (unsigned)CLOCKS[k].comes / 60 % 60);
}
// More for "daily": the battery was empty and is charged without a computer, so the time is unknown until one comes; the settings cannot be read when it comes; the frame stays at a computer
// for days, where the clock of the plan and the one that shows the time run apart. One change for each day from the first visit on, and from the day after it on at the chosen time
static struct { const char *what; int at; uint64_t charged, comes, stays, unread_from, unread_to; int ppm; } const DAYS[] = {
    { "charged at 07:00, a computer comes two days later at 07:30", 8, AT(1, 7, 0), AT(3, 7, 30), 60 * SEC, 0, 0, 0 },
    { "charged at 07:00, a computer comes two days later at 06:30", 8, AT(1, 7, 0), AT(3, 6, 30), 60 * SEC, 0, 0, 0 },
    { "charged at 07:00, a computer comes at 07:30", 8, AT(1, 7, 0), AT(1, 7, 30), 60 * SEC, 0, 0, 0 },
    { "a computer comes at 19:30, the settings cannot be read before 21:00", 20, 0, AT(2, 19, 30), 60 * SEC, AT(2, 19, 0), AT(2, 21, 0), 0 },
    { "charged at 07:00, a computer comes the next day at 19:30, and the settings cannot be read before 19:31", 20, AT(1, 7, 0), AT(2, 19, 30), 120 * SEC, AT(2, 19, 0), AT(2, 19, 31), 0 },
    { "five days at a computer, the clock of the plan is fast", 8, 0, AT(1, 9, 0), 5 * DAY, 0, 0, 5800 },
    { "five days at a computer, the clock of the plan is slow", 8, 0, AT(1, 9, 0), 5 * DAY, 0, 0, -5800 } };
static void days(int k)
{
    const uint64_t comes = DAYS[k].comes, leaves = comes + DAYS[k].stays; const int first = (int)(comes / DAY);
    begin(6, ""); snprintf(settings, sizeof settings, "interval=86400\ndaily_at=%d", DAYS[k].at * 60); computer = tells_the_time; plug(comes, leaves, COMPUTER); press(comes + 2 * SEC, 200000);
    W->cut_at = DAYS[k].charged; W->cfg_from = DAYS[k].unread_from; W->cfg_to = DAYS[k].unread_to; W->ppm = DAYS[k].ppm; W->slow_from = comes + 120 * SEC; W->slow_to = leaves; W->slow = 50;
    run(10 * DAY); sound();
    for (int d = first; d < 10; d++) {
        const uint64_t at = AT(d, DAYS[k].at, 0);
        EXPECT(pictures(d * DAY, (d + 1) * DAY) == 1, "%s: %d pictures on day %d", DAYS[k].what, pictures(d * DAY, (d + 1) * DAY), d);
        EXPECT(d == first || pictures(at, at + 40 * SEC) == 1, "%s: the picture of day %d does not come at %02d:00", DAYS[k].what, d, DAYS[k].at);
    }
    SAID("  daily at %02d:00; %s: one picture a day\n", DAYS[k].at, DAYS[k].what);
}
// A confirmed version crashes once, and right after that one bit of the loader's record reads wrong, also once. To go back is only right for a version on trial
static void misread(int bit_)
{
    begin(3, "interval=3600"); run(ALONE + 60 * SEC); EXPECT(W->sleeping, "the frame should sleep now"); const uint64_t t = W->now + 600 * SEC;
    press(t, 200000); W->strike[W->strikes].at = t + 5 * SEC; W->strike[W->strikes++].end = END_CRASH; W->misread_at = t + 5 * SEC; W->misread = bit_; run(DAY); sound();
    EXPECT(!W->misread_at && W->ota == ESP_OTA_IMG_VALID, "one crash and one wrong bit (%d) in one reading of the loader's record: the confirmed version is thrown away", bit_); rounds_complete(ALONE, 3);
    if (bit_ == 3) SAID("  a crash, and one of four bits of the loader's record is read wrong once after it: the confirmed version stays\n");
}
// A cable without a computer at the other end that talks: a charger, a hub without power, a computer that sleeps
static void cables(int k)
{
    static const int KIND[] = { CHARGER, HUB };
    begin(3, "interval=3600"); plug(HOUR, 100 * DAY, KIND[k]); for (int i = 0; i < 4; i++) press(2 * HOUR + (uint64_t)i * 5 * HOUR + 1200 * SEC, 200000);
    run(4 * DAY); sound();
    sum_t a = sum(HOUR, 4 * DAY); report(k ? "at a hub or computer that never talks" : "at a charger", a);
    EXPECT(a.longest < 45 && a.awake / a.days < 700, "awake for %.0f s at a time, %.0f s a day", a.longest, a.awake / a.days);
    rounds_complete(ALONE, 3);
}
// The cable is plugged in while the frame changes its picture on battery, and then the button is pressed: that has to connect it, at once, and not to bring one more picture
static uint64_t pressed;
static void joined(void) { if (W->now < ALONE) load(); else if (W->step < 1000 && shows("\"store\"")) { W->step = 1000 + (int)((W->now - pressed) / 1000); look_at_it(); } }
static void joins(int part)
{
    static const char *const WHAT[] = { "changed by the timer, a short press", "changed by a press, a short press", "changed by the timer, a long press", "the computer slept, and wakes up", "a hub, where nobody answers", "no cable at all" };
    begin(3, "interval=3600"); run(HOUR); uint64_t t = W->wake_timer; computer = joined;
    if (part == 6) {                             // the wait must not turn "the photo before" into "the next photo"
        t += HOUR; plug(HOUR, 100 * DAY, HUB); press(t + 600 * SEC, 2500000); run(t + HOUR / 2); sound();
        SAID("  a long press wakes the frame at the cable of a computer that is switched off: the photo before\n");
        EXPECT(W->pics > 2 && W->pic[W->pics - 1].at > t + 600 * SEC && W->pic[W->pics - 1].photo == W->pic[W->pics - 3].photo, "that is not the photo before");
        return;
    }
    if (part == 1) { t += 600 * SEC; press(t, 200000); }
    if (part == 3) { plug(HOUR, t + 6 * SEC, HUB); plug(t + 6 * SEC, t + 300 * SEC, COMPUTER); }
    else if (part < 5) plug(t + 5 * SEC, t + 300 * SEC, part == 4 ? HUB : COMPUTER);
    pressed = t + 10 * SEC; press(pressed, part == 2 ? 2500000 : 200000);
    run(t + HOUR / 2); sound(); int n = pictures(t, t + 90 * SEC);
    SAID("  the cable comes while a picture is drawn, %s: %d picture%s", WHAT[part], n, n == 1 ? "" : "s");
    if (part < 4) { SAID(", the computer has its answer %.1f s after the press\n", (W->step - 1000) / 1e3); EXPECT(W->step >= 1000 && W->step < 4000, "no answer within three seconds"); EXPECT(n == 1, "%d pictures, one was wanted", n); }
    else { SAID("\n"); EXPECT(n == 2, "%d pictures, two were wanted", n); EXPECT(!pictures(t + 90 * SEC, t + HOUR / 2), "more pictures than wanted"); }
}
// The panel does not answer any more, not even when it is to go to sleep. That takes two seconds at the end of a waking period, and a press in them is one like any other
static void dead(int part)
{
    begin(3, part == 1 ? "interval=0" : "interval=3600"); run(2 * HOUR + HOUR / 2); sound(); const uint64_t t = part == 1 ? 3 * HOUR : W->wake_timer; W->dead_from = t - SEC; W->dead_to = 100 * DAY;
    if (part == 1) {                             // only once, after the battery has been changed. The next start has to find out that it answers again: standing by, it would use current for weeks
        W->cut_at = t; W->dead_to = t + 60 * SEC; run(t + HOUR); sound(); EXPECT(!W->panel.asleep, "it sleeps: the story needs a panel that has not answered");
        pressed = t + HOUR; plug(pressed - SEC, pressed + 60 * SEC, COMPUTER); press(pressed, 200000); computer = joined; run(t + 2 * HOUR); sound();
        EXPECT(W->step >= 1000 && !pictures(t, t + 2 * HOUR), "the frame did not answer, or changed its picture"); EXPECT(W->panel.asleep, "it answers again, but nobody has sent it to sleep");
        SAID("  the panel does not answer at one start, rotation off: the next one sends it to sleep\n");
        return;
    }
    if (part == 2) {                             // and a contact that closes all the time: then there is always one more press
        uint64_t to = t; W->most = 5900; for (int i = 0; i < 4000; i++, to += 2600000) press(to, 100000);
        run(to); sound(); sum_t a = sum(t - SEC, to); report("the panel is dead, and a contact closes every 2.6 s for three hours", a);
        EXPECT(a.awake < 1800 + (double)(to - t) / 12e6 + 30 + a.starts * 0.12, "awake for %.0f s", a.awake);
        return;
    }
    world_keep(4); run(t + 120 * SEC); sound(); const start_t f = W->start[W->starts - 1]; const uint64_t end = f.at + f.awake, again = f.timer - end; int n = 0;
    for (uint64_t at = end - 5 * SEC; at < end - 100000; at += 100000, n++) for (int cable = 0; cable < 2; cable++) {
        world_back(); computer = joined; pressed = at; press(at, 200000); if (cable) plug(at - 100000, at + 60 * SEC, COMPUTER);
        run(at + 120 * SEC); sound(); const start_t *l = &W->start[W->starts - 1]; const double left = (double)(end - at) / 1e6;
        if (cable) EXPECT(W->step >= 1000 && W->step < 6000, "the cable is plugged in, and the button pressed %.1f s before the end of a waking period in which the panel did not answer: %s", left, W->step < 1000 ? "that connects nothing" : "it takes too long");
        else EXPECT(llabs((long long)(l->timer - l->at - l->awake) - (long long)again) < SEC, "a press %.1f s before the end: the next try is in %.0f s instead of %.0f s", left, (double)(l->timer - l->at - l->awake) / 1e6, (double)again / 1e6);
    }
    SAID("  the panel is dead, a press at %d moments of the last five seconds awake: with the cable it connects, without it the next try comes no later for it\n", n);
}
// The panel is dead for a moment in a picture change, and hears nothing in it: a register, the picture, "power on", the command to draw. Before each of them the driver looks whether it is ready, so that takes a moment
// just before one of them, or the middle of the picture. Mostly the driver notices it, and tries once more at once, then after an hour. But if the panel is ready again in time it looks like a slow one, and the frame has
// to take the picture for shown (docs/DESIGN.md, section 10). Then that photo has had its turn, and that is all: no other one is left out, none comes twice, and the next change comes at its time
static void unheard(int part)
{
    static const double FOR[] = { 3, 200, 300, 1200, 4000, 30000 }; static const uint8_t JUST[] = { 0x10, 0x04, 0x12 }; int count = 0, slower = 0, later = 0, nobody = 0, old = 0;
    begin(5, "interval=3600"); run_until_asleep(2 * HOUR + HOUR / 2, 4 * HOUR); sound(); const uint64_t t = W->wake_timer; world_keep(8); run(t + 100 * SEC); sound(); uint64_t when[3]; for (int i = 0; i < 3; i++) when[i] = W->panel.when[JUST[i]];
    for (int m = 0; m < 140 + 3 * 40; m++, count++) {              // every 5 ms; then every microsecond before those three commands
        world_back(); W->dead_from = m < 140 ? t + (30 + (uint64_t)m * 5) * 1000 : when[(m - 140) / 40] - (uint64_t)((m - 140) % 40); W->dead_to = W->dead_from + (uint64_t)(FOR[part] * 1000); run(t + 5 * HOUR - 60 * SEC); sound(); round_t r = { .there = ALL(5) }; int n = 0; uint64_t first = 0;
        for (int i = 0, d = 0; i < W->pics || d < W->deems;) {
            const bool seen = d == W->deems || (i < W->pics && W->pic[i].at < W->deemed[d].at); const picture_t *p = seen ? &W->pic[i++] : &W->deemed[d++]; if (seen ? p->missed : p->at - p->from < SEC) continue;     // ready at once: that is no picture change
            if (p->at > t) { n++; if (!first) first = p->at; if (!seen) nobody++; }
            if ((p->photo & 0xFF000000u) == PHOTO_MARK) turn(&r, (int)(p->photo & 0xFFFFFF), false);
        }
        for (int i = 0; i < W->pics; i++) old += W->pic[i].missed;
        const double at = (W->dead_from - t) / 1e3, wait = (double)(first - t) / 1e6; if (wait > 600) later++; else slower += wait > 18.6; EXPECT(wait < (FOR[part] > 8000 ? HOUR / SEC + 60 : 45), "dead for %g ms, %.3f ms after the start, and the picture comes after %.0f s", FOR[part], at, wait);
        EXPECT(n == (wait > 600 ? 4 : 5), "dead for %g ms, %.3f ms after the start, and %d pictures in five hours", FOR[part], at, n);
    }
    SAID("  the panel is dead for %5g ms, at %d moments of a picture change: %3d times the picture comes some seconds later, %3d times after an hour; %3d times the frame cannot know that nobody has seen it, %2d of them with an old one in its place\n", FOR[part], count, slower, later, nobody, old);
}
// A new order from the page, one and a half seconds after photo 3 is complete. Usually that change is over by then: photo 3 counts as shown in the new round only if it is the first one. But if switching the panel off hangs
// it is still under way, and then it counts (docs/DESIGN.md, section 6), also over the restart by which the watch of the display ends it. In each case every photo comes once in a round, in the new order
static int order_[5]; static bool hangs_;
static void sorts(void)
{
    if (W->now < ALONE) { load(); return; }
    if (W->step >= 1000) return;
    uint8_t b[20] = { 0 }; uint32_t id[5]; for (int i = 0; i < 5; i++) id[i] = id_of(i + 1);
    wr32(b + 1, id[2]); EXPECT(!ask(0x40, b, 5), "SHOW is refused"); while (!W->panel.done) pause_us(10000);
    const uint64_t done = W->panel.done; if (hangs_) { W->hang_from = done - SEC; W->hang_to = done + 30 * SEC; }
    pause_us(done + 1500000 - W->now); for (int i = 0; i < 5; i++) wr32(b + 4 * i, id[order_[i] - 1]); EXPECT(!ask(0x31, b, 20), "REORDER is refused"); W->step = 1000; W->crash_from = W->now;     // (when that was)
}
static void sorted_late(int part)
{
    static const int NEW[2][5] = { { 4, 5, 3, 1, 2 }, { 3, 4, 5, 1, 2 } }; const bool first = part % 2, counts = first || part < 2; memcpy(order_, NEW[first], sizeof order_); hangs_ = part < 2;
    begin(5, "interval=3600"); run_until_asleep(2 * HOUR + HOUR / 2, 4 * HOUR); sound(); const uint64_t t = W->now + 600 * SEC; computer = sorts; plug(t, t + 60 * SEC, COMPUTER); press(t + SEC, 200000); run(t + 30 * HOUR); sound();
    const uint64_t at = W->crash_from; EXPECT(W->step == 1000 && sum(t, t + HOUR).crashes == hangs_, "%d restarts", sum(t, t + HOUR).crashes); int k = 0;       // k: the place in the new order
    for (int i = 0, round = 0; i < W->pics; i++) if (W->pic[i].at > at) {
        while (!round && counts && order_[k] == 3) k++;            // it has had its turn
        EXPECT(PHOTO(i) == order_[k], "photo %d comes, but it is the turn of photo %d", PHOTO(i), order_[k]); if (++k == 5) k = 0, round++;
        if (!round && counts && order_[k] == 3) k++;
    }
    SAID("  a new order just after photo 3, in which it is %s, and switching the panel off %s: it %s in the new round, and then all come in the new order\n", first ? "the first one" : "the third one", hangs_ ? "hangs until a restart" : "takes no time", counts ? "has had its turn" : "comes once more");
}
// A new version on trial meets a fault: either it goes back without having changed anything, or it confirms itself and everything is in order
static uint32_t crc_of_all(void) { return crc32_update(crc32_update(0, W->flash + CFG_OFFSET, CFG_SIZE), W->flash + PHOTOS_OFFSET, 0x10000 + 8 * 0x8000); }
static void trial(int k)
{
    static const char *WHAT[] = { "nothing", "the settings cannot be read", "one photo cannot be read", "the panel stays busy", "the panel driver hangs", "no timer", "no button", "neither timer nor button", "it crashes after 0.3 s", "it crashes after 3 s", "it crashes after 30 s", "battery low", "the battery falls out after 0.4 s" };
    begin(3, "interval=3600\nname=Oma"); run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now");
    uint32_t before = crc_of_all();
    on_trial();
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
// The power failed while the loader, or the new version itself, wrote the record of the trial. Its state is something that nobody ever writes, or nothing at all, and the loader
// starts this version again and again, whatever it does. It has to prove itself, and then the record is in order. If it cannot, or if it crashes, it has to go back.
static void torn(int part)
{
    static const int STATE[] = { ESP_OTA_IMG_UNDEFINED, 5, 0x401, 0x7FFF0002 };
    static const char *const WHAT[] = { "nothing else is wrong", "the settings cannot be read", "it crashes after 0.4 s", "it crashes after 20 ms" };
    const int fault = part % 4, state = STATE[part / 4];
    begin(3, "interval=3600\nname=Oma"); run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now");
    uint32_t before = crc_of_all(); int starts = W->starts;
    on_trial(); W->ota = state;
    if (fault == 1) { W->cfg_from = W->now; W->cfg_to = W->now + 2 * HOUR; }
    if (fault > 1) { W->crash_after = fault == 2 ? 400000 : 20000; W->crash_from = W->now; W->crash_to = W->now + 2 * HOUR; }
    run_until_asleep(W->now + 60 * SEC, W->now + DAY); sound(); starts = W->starts - starts;
    SAID("  its record has the state %#x, %-32s %s after %d start%s\n", (unsigned)state, WHAT[fault], W->ota == ESP_OTA_IMG_VALID ? "confirmed" : W->ota == ESP_OTA_IMG_INVALID ? "goes back" : "stays like that for ever,", starts, starts == 1 ? "" : "s");
    EXPECT(W->ota == (fault ? ESP_OTA_IMG_INVALID : ESP_OTA_IMG_VALID), "a version with a torn record %s", fault ? "does not go back, although it cannot work" : "never proves itself, although it works");
    if (fault > 1) EXPECT(starts == 2, "one that crashes went back after %d starts", starts);
    if (fault) EXPECT(crc_of_all() == before, "it went back, but has changed photos or settings");
}

// S5: a computer sends every command there is, right after the start of a version that is not confirmed: on trial (the settings cannot be read, so it stays that way
// for ten seconds), or one that cannot find out whether it is on trial. Whatever may change something is refused, and not one byte of photos and settings changes.
static int refusals;
static void ask_everything(void)
{
    if (W->now < ALONE) { load(); return; }
    if (W->step == 1000) return;
    W->step = 1000;
    EXPECT(shows(!W->no_records ? "\"update\":\"trial\"" : "\"update\":\"unknown\""), "it should not be confirmed: %.*s", answer_len, answer);
    uint8_t id[80] = { 1 }, begin_[21] = { 0 }, clock[12] = { 0 }; wr32(begin_, 30000); wr32(clock, 1800000000);
    const struct { uint8_t type; const void *payload; int len; const char *what; } DO[] = {
        { 0x52, "RESET-SETTINGS", 14, "SETTINGS_RESET" }, { 0x10, begin_, 21, "UPLOAD_BEGIN" }, { 0x30, id, 4, "DELETE" }, { 0x31, id, 4, "REORDER" }, { 0x32, "ERASE-ALL-PHOTOS", 16, "CLEAR" },
        { 0x40, "\1\0\0\0\0", 5, "SHOW next" }, { 0x50, "interval=7200", 13, "SETTINGS" }, { 0x51, clock, 12, "TIME" }, { 0x7E, "PICPAK-TEST\3\0\0\0\0", 16, "a test command" } };
    for (size_t i = 0; i < sizeof DO / sizeof DO[0]; i++) {
        int s = ask(DO[i].type, DO[i].payload, DO[i].len); refusals++;
        EXPECT(s == 7, "%s was answered with %d, not refused", DO[i].what, s);
    }
    for (int type = 0; type < 0x80; type++) {     // and whatever else there may be, with a payload that is nothing in particular
        if (type == 0x60) continue;               // REBOOT is allowed: that ends the trial
        int s = ask((uint8_t)type, id, 4); refusals++;
        EXPECT(s >= 0, "no answer to command %02x", (unsigned)type);
    }
    SAID("  %d commands to a version that is not confirmed: nothing was changed\n", refusals);
}
static void refused(int part)
{
    begin(3, "interval=3600\nname=Oma"); run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now");
    uint32_t before = crc_of_all();
    on_trial(); W->no_records = part;
    W->cfg_from = W->now; W->cfg_to = W->now + HOUR; plug(W->now, W->now + 9 * SEC, COMPUTER); computer = ask_everything;
    run(W->now + 9 * SEC); sound();
    EXPECT(W->step == 1000, "the frame did not answer");
    EXPECT(crc_of_all() == before, "photos or settings were changed");
}
// The settings look erased: every byte reads as one, and no reading fails. That is a fault and never "nothing has been saved yet": in use, and for a new version on trial. Only the installer
// begins anew, and then it says so: with a note for a first installation, and settings that say that there are no photos yet. If our list of photos is still there, it counts
static long usual;                               // the interval that has to be in force at the end
static void look_at_settings(void) { look(); if (W->now > ALONE) EXPECT(number("interval") == usual && (usual == 86400 || shows("\"name\":\"Oma\"")), "other settings than expected: %.700s", answer); }
static void look_blind(void)
{
    if (W->now < ALONE) { load(); return; }
    if (W->step >= 1000) return;
    W->step = 1000; wait_idle();
    EXPECT(shows("\"settings_ok\":false") && number("photos") == photos, "nobody says that the settings cannot be read: %.500s", answer);
    static const char *const LEFT_OUT[] = { "zone", "name", "interval", "shuffle", "battery_mark", "daily_at" };
    for (int i = 0; i < 6; i++) EXPECT(number(LEFT_OUT[i]) == -999, "\"%s\": the frame says something that nobody knows: %.900s", LEFT_OUT[i], answer);
    EXPECT(ask(0x50, "interval=14400", 14) == 7, "new settings were taken, over some that cannot be read"); EXPECT(upload(50) == 7, "a photo was taken although nobody can know whether there is a list");
}
static void blind(int part)
{
    static const char *const WHAT[] = { "in use, for twelve hours", "a new version on trial", "a first installation, repeated" };
    static uint8_t before[CFG_SIZE];
    begin(3, "interval=7200\nname=Oma"); run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping, "the frame should sleep now"); memcpy(before, W->flash + CFG_OFFSET, CFG_SIZE);
    const uint64_t from = W->now, to = from + 12 * HOUR; uint32_t was = crc_of_all();
    if (part < 2) { W->gone_from = from; W->gone_to = to; }
    if (!part) {
        plug(from + 2 * HOUR, from + 2 * HOUR + 300 * SEC, COMPUTER); press(from + 2 * HOUR + 2 * SEC, 200000); computer = look_blind;
        run(to); sound(); EXPECT(W->step == 1000, "the frame did not answer"); EXPECT(!memcmp(before, W->flash + CFG_OFFSET, CFG_SIZE), "settings were changed that could not be read");
        W->step = 0; usual = 7200; and_look(to + 10 * HOUR); computer = look_at_settings; run(to + 11 * HOUR); sound(); looked();
    } else {
        on_trial(); if (part == 2) install_first();
        run_until_asleep(from + 60 * SEC, from + 2 * HOUR); sound();
        if (part == 1) EXPECT(W->ota == ESP_OTA_IMG_INVALID && crc_of_all() == was, "a version was kept that has never seen the owner's settings, or photos or settings were changed");
        else { EXPECT(W->ota == ESP_OTA_IMG_VALID, "the new version did not stay"); W->step = 0; usual = 86400; and_look(from + 3 * HOUR); computer = look_at_settings; run(from + 4 * HOUR); sound(); looked(); }
    }
    SAID("  the settings look erased; %-36s %s\n", WHAT[part], !part ? "said so, nothing changed, and they are back afterwards" : part == 1 ? "goes back to the version before" : "stays, with the usual settings and our list of photos");
}
// Both copies of the newest list of photos are damaged while the frame sleeps. Older lists must not take its place: photos that were deleted would come back.
// "Delete all" is the way out, and then everything works as on a new frame.
static void start_over(void)
{
    if (W->now < ALONE) {
        load(); if (W->step != 4) return;
        EXPECT(!delete_photo(2), "DELETE was not done"); W->step++; return;
    }
    if (W->step == 1000) return;
    W->step = 1000;
    EXPECT(shows("\"lost\":true") && shows("\"store\":\"error\"") && number("photos") == 0, "the loss was not noticed: %.700s", answer);
    uint8_t zero[2] = { 0 }; EXPECT(ask(0x20, zero, 2) == 10, "LIST has to say that it cannot be read");
    EXPECT(ask(0x32, "ERASE-ALL-PHOTOS", 15) == 1 && ask(0x32, "ERASE-ALL-PHOTOS", 16) == 0, "Delete all does not end it");
    EXPECT(shows("\"lost\":false") && shows("\"store\":\"ok\"") && number("photos") == 0, "after Delete all: %.700s", answer);
    for (int i = 0; i < 200 && !shows("\"erasing\":0,"); i++) pause_us(2 * SEC);
    EXPECT(shows("\"erasing\":0,") && number("foreign") == 0 && !marks(), "not everything is erased: %.700s", answer);
    EXPECT(!upload(9) && shows("\"photos\":1"), "no photo can be stored after that");
}
static void lost(int part)
{
    (void)part;
    begin(3, "interval=0"); computer = start_over; run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping && W->step == 5, "the frame should sleep now");
    // the newest record: the one with the highest number in its second word, however many copies there are
    uint32_t best = 0; for (int i = 0; i < 16; i++) { uint32_t g = rd32(W->flash + PHOTOS_OFFSET + i * 4096 + 4); if (g != UINT32_MAX && g > best) best = g; }
    int n = 0; for (int i = 0; i < 16; i++) if (rd32(W->flash + PHOTOS_OFFSET + i * 4096 + 4) == best) { W->flash[PHOTOS_OFFSET + i * 4096 + 40] ^= 4; n++; }
    plug(W->now + 10 * SEC, W->now + 1200 * SEC, COMPUTER); press(W->now + 12 * SEC, 200000); run(W->now + 1300 * SEC); sound();
    EXPECT(W->step == 1000, "the frame did not answer");
    SAID("  all copies (%d) of the newest list damaged: noticed, no old list used, and Delete all makes a new frame of it\n", n);
}

// "Is this one stored already?", while a photo's header cannot be read, and that photo may be the one: the frame never says no, and never stores it twice
static uint8_t *header_of(int n) { uint32_t id = photo_number((uint32_t)n); for (int s = 0; s < 404; s++) { uint8_t *p = W->flash + PHOTOS_OFFSET + 0x10000 + s * 0x8000; if (!memcmp(p, &id, 4) && p[0x7800] != 0xFF) return p + 0x7800; } return NULL; }
static void tickets(void)
{
    const int CANNOT_SAY = 10, NO = 7;
    load(); W->step = 1000;
    header_of(2)[12] ^= 1; EXPECT(!upload_end(2), "one of the last uploads, header damaged: not known any more");
    for (int i = 4; i < 12; i++) EXPECT(!upload((uint32_t)i), "photo %d was not taken", i);
    EXPECT(!upload_end(1) && !upload_end(3) && !upload_end(11), "photos that are there are not found");
    EXPECT(upload_end(2) == CANNOT_SAY && upload_begin(2) == CANNOT_SAY && upload_end(77) == CANNOT_SAY && upload_begin(77) == CANNOT_SAY && upload_begin(2) == CANNOT_SAY, "a photo that may be there already would be taken");
    EXPECT(!upload(50) && !upload_end(50) && !upload(51), "new photos are not taken any more");
    EXPECT(!upload_begin(52), "a new photo is not taken"); header_of(1)[12] ^= 1;                    // while it is being sent
    EXPECT(!upload_data(52) && !upload_end(52), "a photo that is surely new is not stored");
    uint8_t zero[2] = { 0 }, id[2][4]; int k = 0, left = 0;                                        // the two damaged ones are listed without a checksum. Away with them
    EXPECT(!ask(0x20, zero, 2) && rd16(answer) == 14, "%d photos", rd16(answer));
    for (int i = 0, o = 5; i < answer[4]; i++) { if (!rd32(answer + o + 4) && k < 2) memcpy(id[k++], answer + o, 4); o += 19 + answer[o + 18]; }
    EXPECT(k == 2 && !ask(0x30, id[0], 4) && !ask(0x30, id[1], 4), "the damaged photos cannot be deleted");
    EXPECT(upload_end(2) == NO && upload_end(77) == NO && !upload(2) && !upload_end(2), "the way out does not work: delete it, then send it again");
    EXPECT(!ask(0x20, zero, 2) && rd16(answer) == 13, "%d photos", rd16(answer));
    for (int i = 0, o = 5; i < answer[4]; i++) { left += rd32(answer + o + 12) == 2; o += 19 + answer[o + 18]; }
    EXPECT(left == 1, "photo 2 is there %d times", left); W->step = 1001;
}
static void ticket(int part)
{
    (void)part;
    begin(3, "interval=0"); computer = tickets; run(ALONE + 60 * SEC); sound(); EXPECT(W->step == 1001, "the frame did not answer");
    SAID("  asked for photos while headers cannot be read: found, \"cannot say\" or \"no\", and only the truth; new ones are taken; nothing is stored twice\n");
}

// One bit of the sector that takes the next list is read wrong, so a deletion does not get in there. What the frame says after that holds, also when the bit is read right again on
// another day: the photos are there, or they are gone. And "Delete all" while a photo is half sent: nothing of that one turns up later
static int in_list(void) { uint8_t zero[2] = { 0 }; int s = ask(0x20, zero, 2); EXPECT(!s, "LIST says %d", s); return rd16(answer); }
static void deletes(void)
{
    enum { DELETE_ONE = 2, HALF_SENT = 4 };
    int part = W->own[0];
    if (W->step >= 1000) { for (int k = 0; k < 2; k++, pause_us(20 * SEC)) EXPECT(in_list() == W->own[1] && shows("\"store\":\"ok\""), "%d photos in the list, there were %d when it was asked before", rd16(answer), W->own[1]); W->step++; return; }
    load(); if (W->step != photos + 1) return;
    while (!shows("\"erasing\":0,")) pause_us(SEC);
    W->step = 1000; pause_us(10 * SEC);
    if (part == HALF_SENT) {
        EXPECT(!upload_begin(50) && !upload_data(50) && !ask(0x32, "ERASE-ALL-PHOTOS", 16) && !in_list(), "not deleted");
        EXPECT(upload_end(50) == 7 && !in_list(), "a photo that was being sent has survived \"Delete all\""); return;
    }
    uint32_t best = 0, at = 0; for (uint32_t i = 0; i < 16; i++) { uint32_t g = rd32(W->flash + PHOTOS_OFFSET + i * 4096 + 4); if (g != UINT32_MAX && g > best) { best = g; at = i; } }
    W->flip = (PHOTOS_OFFSET + ((at / 2 + 1) % 8 * 2 + (uint32_t)part % 2) * 4096 + 1000) * 8; W->flip_stays = true; W->flip_at = W->now;
    int s = part < DELETE_ONE ? ask(0x32, "ERASE-ALL-PHOTOS", 16) : delete_photo(2), after = part < DELETE_ONE ? 0 : photos - 1, n = in_list();
    EXPECT(s == 6 ? n == after || n == photos : !s && n == after, "status %d, and %d photos in the list", s, n);
    W->own[1] = (uint8_t)n; pause_us(30 * SEC); EXPECT(in_list() == n && upload_end(4) == (n == photos || part >= DELETE_ONE ? 0 : 7), "another answer after half a minute");
}
static void late(int part)
{
    begin(4, "interval=0"); W->own[0] = (uint8_t)part; computer = deletes; run(ALONE + 60 * SEC); sound(); EXPECT(W->sleeping && W->step == 1000, "it should sleep");
    W->flip_at = 0; plug(W->now + HOUR, W->now + HOUR + 600 * SEC, COMPUTER); press(W->now + HOUR + 2 * SEC, 200000); run(W->now + HOUR + 900 * SEC); sound(); EXPECT(W->step == 1001, "the frame did not answer");
    int kept_ = 0; for (int n = 1; n <= 4; n++) kept_ += header_of(n) != NULL;
    EXPECT(kept_ == W->own[1] && marks() == kept_ && !header_of(50), "%d photos in the flash, %d places in use, but %d in the list", kept_, marks(), W->own[1]);
    if (part == 4) SAID("  a deletion that does not get into the list at once, and \"Delete all\" while a photo is being sent: what the frame says then holds, also on another day\n");
}
// The power fails while the last photo is being stored, and with the next start its header is read wrong. "Is it stored?": "yes", "cannot say", or "no", and then it does not turn up any more
static void doubts(void)
{
    if (W->step < 1000) {
        load(); if (W->step != photos + 1) return;
        while (!shows("\"erasing\":0,")) pause_us(SEC);
        EXPECT(!upload_begin(50) && !upload_data(50), "not taken");
        W->step = 1000; W->flip = (PHOTOS_OFFSET + 0x10000 + (uint32_t)photos * 0x8000 + 0x7800 + 41) * 8 + 1; W->flip_stays = true; W->cut_at = W->flip_at = W->now + 1000 + W->own[0] * 12000ull;
        W->own[1] = upload_end(50) == 0; return;              // "yes" before the cut?
    }
    if (W->step == 1000 && W->now > W->cut_at) {
        int s = upload_end(50), n = in_list();
        EXPECT(s == 0 || s == 7 || s == 10, "status %d", s);
        EXPECT(n == photos + (s == 0) && (!W->own[1] || s == 0), "status %d, %d photos in the list, and before the cut the answer was %s", s, n, W->own[1] ? "yes" : "still open");
        W->own[2] = (uint8_t)s; W->step = 1001; W->flip_at = 0; W->reset_at = W->now + 2 * SEC; return;
    }
    if (W->step == 1001) {
        int n = in_list(), s = W->own[2];
        EXPECT(s == 10 || n == photos + (s == 0), "status %d, and after the next start there are %d photos", s, n);
        s = upload_end(50); EXPECT(s == (n > photos ? 0 : 7), "status %d, and %d photos", s, n);
        if (s) EXPECT(!upload(50), "it is not taken");
        EXPECT(in_list() == photos + 1, "%d photos after it was sent once more", rd16(answer)); W->step = 1002;
    }
}
static void doubt(int part)
{
    begin(3, "interval=0"); W->own[0] = (uint8_t)part; computer = doubts; run(900 * SEC); sound(); EXPECT(W->step == 1002, "moment %d: the frame did not answer (step %d)", part, W->step);
    if (part == 23) SAID("  the power fails at 24 moments while a photo is being stored, then its header is read wrong: \"yes\", \"cannot say\", or \"no\", and that holds. It is never there twice\n");
}

// A new version takes over from the one before, in the middle of a round: the photos, their order, which of them have had their turn, what is on the screen, the settings, and
// what is still to be erased. With WORLD=FILE in the environment the first half is run by an older program, which leaves the frame in FILE as it is then, and the second half
// by this one, after the installer has left its note (tests/migration.sh). Parts 2 and 3 ("quick"): the update begins right after something was deleted, so that the newest list alone says so, and while the
// new version is on trial something goes wrong
enum { OWNERS = 9, CLEARED = 150 };
typedef struct { long shown, photos; uint32_t records, erasing; uint8_t settings[104]; bool quick; int len; uint8_t list[1200]; } owners_t;
static void ask_list(void) { uint8_t zero[2] = { 0 }; EXPECT(!ask(0x20, zero, 2) && answer_len >= 5 && answer_len < (int)sizeof ((owners_t *)0)->list, "no list of photos"); }
static void about(owners_t *o) { EXPECT(shows("\"store\":\"ok\"") && shows("\"settings_ok\":true"), "no information"); o->shown = number("shown"); o->photos = number("photos"); o->erasing = (uint32_t)number("erasing"); settings_told(o->settings); }
static void deletes_and_leaves(owners_t *o)          // and nothing comes after it, not even a question
{
    static uint8_t left[1200] = { 0 }; int len = 5; uint8_t id[4];
    about(o); if (photos != CLEARED) {                // all but photo 3
        ask_list(); memcpy(left, answer, 5); wr16(left, (uint16_t)(rd16(left) - 1)); left[4]--;
        for (int i = 0, at = 5, n; i < answer[4]; i++, at += n) { n = 19 + answer[at + 18]; if (rd32(answer + at + 12) == 3) memcpy(id, answer + at, 4); else { memcpy(left + len, answer + at, (size_t)n); len += n; } }
    }
    o->photos = rd16(left); memcpy(o->list, left, sizeof left); o->len = len;
    EXPECT(!(photos == CLEARED ? ask(0x32, "ERASE-ALL-PHOTOS", 16) : ask(0x30, id, 4)), "not deleted"); o->records = newest_list(); leave_now();
}
static void owners(void)              // the computer, right before the update and right after it
{
    owners_t *o = (owners_t *)W->own;
    if (W->now < ALONE) { load(); return; }
    if (W->step < 1000) {
        wait_idle(); W->step = 1000;
        if (o->quick) deletes_and_leaves(o);
        if (photos == CLEARED) EXPECT(!ask(0x32, "ERASE-ALL-PHOTOS", 16) && !upload(100) && !upload(101), "CLEAR or the two new photos failed");
        else { EXPECT(!delete_photo(3), "DELETE failed"); wait_idle(); while (connected() && !shows("\"replacing\":false")) pause_us(300000); }
        about(o); o->records = (uint32_t)number("records"); ask_list(); o->len = answer_len; memcpy(o->list, answer, (size_t)answer_len);
        return;
    }
    if (W->step != 1500) return;
    for (int i = 0; i < 60 && !shows("\"update\":\"confirmed\""); i++) pause_us(250000);
    EXPECT(shows("\"update\":\"confirmed\"") && shows("\"store\":\"ok\"") && shows("\"settings_ok\":true"), "not in order after the update: %.900s", answer);
    EXPECT(number("photos") == o->photos, "%ld photos after the update, there were %ld right before it: something that was deleted is back, or something is lost", number("photos"), o->photos);
    EXPECT(number("interval") == 3600 && number("daily_at") == 481 && number("shuffle") == 1 && number("battery_mark") == 0 && shows("\"name\":\"Oma\""), "other settings after the update: %.900s", answer);
    EXPECT(o->quick || photos == CLEARED || number("shown") == o->shown, "photo %ld was on the screen, now it should be %ld", o->shown, number("shown"));
    ask_list(); EXPECT(answer_len == o->len && !memcmp(answer, o->list, (size_t)o->len), "another list of photos after the update");
    static uint8_t pic[30000]; uint8_t *p = o->list + 5; int n = o->quick ? (int)o->photos : 0;
    for (; !o->quick && p < o->list + o->len; p += 19 + p[18], n++) {
        for (uint32_t at = 0; at < 30000; at += 4096) { uint8_t r[10]; uint16_t k = (uint16_t)(30000 - at < 4096 ? 30000 - at : 4096); memcpy(r, p, 4); wr32(r + 4, at); wr16(r + 8, k); EXPECT(!ask(0x21, r, 10) && answer_len == k, "photo %u cannot be read", (unsigned)rd32(p)); memcpy(pic + at, answer, k); }
        EXPECT(crc32_update(0, pic, sizeof pic) == rd32(p + 4), "photo %u is not the same", (unsigned)rd32(p));
        EXPECT(!upload_end(rd32(pic) & 0xFFFFFF), "the end of its upload is not recognised any more: photo %u", (unsigned)rd32(p));
    }
    EXPECT(n == o->photos, "%d photos in the list", n); W->step = 2000;
}
static void rounds_go_on(uint64_t gone_at, int gone)       // from the first photo on, also over the update: each once before any again; one is deleted meanwhile
{
    round_t r = { .there = ALL(OWNERS) };
    for (int i = 0; i < W->pics; i++) if (PHOTO(i)) { if (W->pic[i].at > gone_at) r.there &= ~(1ull << gone); turn(&r, PHOTO(i), false); }
    EXPECT(r.complete > 10, "only %d complete rounds", r.complete);
}
// While the new version is on trial the newest list of photos, all lists or the settings read as blank, as noise or not at all, for some readings, for two seconds or for good; or one bit of the newest list
// has changed; or the power fails. Then it either goes back, and the version before finds everything as it was, or it stays, and everything is there. (The storage of the settings proves itself in the sector
// that the version before does not need: before 1.4 the one that the installer has named, from then on any one of three)
static bool as_it_was(int slots, uint32_t was[4], bool now)
{
    const uint8_t spare = W->flash[0x50000 + W->half * 0x180000 + 0x17F000 + 44]; int other = 0; uint32_t c[4];
    for (int k = 0; k < 4; k++) { c[k] = k < 3 ? crc32_update(0, W->flash + CFG_OFFSET + 4096 * k, 4096) : crc32_update(0, W->flash + PHOTOS_OFFSET, 0x10000 + (uint32_t)slots * 0x8000); other += k < 3 && k != spare && c[k] != was[k]; }
    const bool same = c[3] == was[3] && other <= (spare == 255); if (now) memcpy(was, c, sizeof c);
    return same;
}
static void disturbed_update(uint64_t until)
{
    static const char *const WHERE[] = { "the newest list", "all lists", "the settings" }, *const HOW[] = { "", "blank", "noise", "no answer" }, *const LONG[] = { "for the first 4 readings", "for the first 20 readings", "for two seconds", "for good" };
    const int slots = photos == CLEARED ? 160 : 12; char what[120]; int n = 0, back = 0; uint32_t at = 0, number; while (!list_at((int)at, &number) || number != newest_list()) at++;
    world_keep(slots); uint32_t was[4] = { 0 }; as_it_was(slots, was, true);
    for (int k = 0; k < 36 + 24 + 60; k++, n++) {
        world_back(); const uint64_t from = W->now; W->cable[W->cables - 1].to = from + 30 * SEC;
        if (k < 36) {
            const int where = k % 3, how = k / 3 % 3 + 1, how_long = k / 9; lie_t *l = &W->lie[W->lies]; snprintf(what, sizeof what, "%s: %s, %s", WHERE[where], HOW[how], LONG[how_long]);
            world_lie(from, how_long == 2 ? from + 2 * SEC : until, where == 2 ? CFG_OFFSET : PHOTOS_OFFSET + (where ? 0 : at * 4096), where == 2 ? CFG_SIZE : where ? 0x10000 : 4096, how); if (how_long < 2) l->times = how_long ? 20 : 4;
        } else if (k < 60) { const uint32_t bit = (uint32_t)(k - 36) * 37 % 512; W->flash[PHOTOS_OFFSET + at * 4096 + bit / 8] ^= (uint8_t)(1 << bit % 8); snprintf(what, sizeof what, "bit %u of the newest list", (unsigned)bit); }
        else { W->cut_at = from + (uint64_t)(k - 60) * 25000 + 1000; snprintf(what, sizeof what, "the power fails after %d ms", (k - 60) * 25); }
        run(from + 40 * SEC); sound();
        if (W->ota == ESP_OTA_IMG_VALID) { if (W->step != 2000 && k >= 60) { W->cable[W->cables - 1].to = W->now + 60 * SEC; press(W->now + SEC, 200000); run(W->now + 70 * SEC); sound(); } EXPECT(W->step == 2000, "%s: it stays, but not everything is there (step %d)", what, W->step); }
        if (verbose) SAID("  %s: %s\n", what, W->ota == ESP_OTA_IMG_VALID ? "it stays" : "it goes back");
        if (W->ota != ESP_OTA_IMG_VALID) { back++; if (k >= 36 && k < 60) { const uint32_t bit = (uint32_t)(k - 36) * 37 % 512; W->flash[PHOTOS_OFFSET + at * 4096 + bit / 8] ^= (uint8_t)(1 << bit % 8); } EXPECT(as_it_was(slots, was, false), "%s: it goes back, but has changed what the version before needs", what); }
    }
    SAID("  after it: something goes wrong in %d ways while it is on trial; it goes back %d times, and nothing has changed, and stays %d times, and everything is there\n", n, back, n - back);
}
static void update(int part)
{
    const uint64_t T = 4 * HOUR + 600 * SEC; const char *world = getenv("WORLD"); char name[300]; FILE *f = NULL; const int half = part % 2;
    if (world) { snprintf(name, sizeof name, "%s.%d", world, part); f = fopen(name, "rb"); }
    if (f) {
        world_new(); EXPECT(fread(W, sizeof *W, 1, f) == 1, "%s is not a frame", name); fclose(f);
        W->verbose = verbose; W->stub = NULL; photos = half ? CLEARED : OWNERS;
    } else {
        begin(half ? CLEARED : OWNERS, "interval=3600\nshuffle=1\nname=Oma\ndaily_at=481\nbattery_mark=0"); press(ALONE + 1800 * SEC, 200000); ((owners_t *)W->own)->quick = part > 1;
        plug(T, T + 200 * SEC, COMPUTER); press(T + 2 * SEC, 200000); computer = owners; run(T + 45 * SEC); sound();
        EXPECT(W->step == 1000, "the frame did not answer before the update");
        SAID("  before the update: %d pictures so far, %d slots of the photo memory are not blank\n", pictures(0, W->now), marks());
        if (world) { f = fopen(name, "wb"); EXPECT(f && fwrite(W, sizeof *W, 1, f) == 1 && !fclose(f), "cannot write %s", name); return; }
    }
    EXPECT(!half || marks() > 10, "nothing is left to be erased: the story needs that");
    const owners_t *o = (owners_t *)W->own; EXPECT(install_update(o->records, (uint32_t)o->photos, o->erasing, o->settings), "the installer would refuse this frame");
    W->step = 1500; W->ota = ESP_OTA_IMG_PENDING_VERIFY; W->sleeping = false; W->reason = ESP_RST_USB; W->causes = 0; computer = owners;
    if (part > 1) { disturbed_update(5 * DAY); return; }
    run(5 * DAY); sound(); EXPECT(W->ota == ESP_OTA_IMG_VALID && W->step == 2000, "the new version was not confirmed");
    if (part) { EXPECT(marks() == 2, "%d slots are not blank, for 2 photos", marks()); for (int i = 1, last = 0; i < W->pics; i++) if (W->pic[i].at > T + 300 * SEC && PHOTO(i)) { EXPECT((PHOTO(i) == 100 || PHOTO(i) == 101) && PHOTO(i) != last, "photo %d after photo %d", PHOTO(i), last); last = PHOTO(i); } } else rounds_go_on(T + 5 * SEC, 3);
    SAID("  after it: %s\n", part ? "what was deleted before has been erased, the two new photos are there" : "photos, order, settings and the round go on as before");
}

// One of the three places of the settings takes nothing any more, and somebody chooses something: at once, three hours later, after three days and after five. It can still be erased, so that it is blank for good, or it keeps what
// it has. The two others are enough, and nobody has to wait for anything: each change is saved at once, and the frame never comes back for that place by itself
static void two_names(void)
{
    if (W->now < ALONE) { load(); return; }
    if (W->step >= 1000) return;
    W->step = 1000; wait_idle(); const int hour = (int)(W->now / HOUR);
    for (int i = 0; i < 2; i++) {
        char t[40]; snprintf(t, sizeof t, "name=%d, %d", hour, i); const int s = ask(0x50, t, (int)strlen(t)); snprintf(t, sizeof t, "\"name\":\"%d, %d\"", hour, i);
        EXPECT(!s && shows(t), "change %d after %.1f hours is answered with %d. %.700s", i, (double)W->now / HOUR, s, answer);
    }
    W->own[W->own[0]++ + 1] = (uint8_t)number("settings_places");
}
static void one_place(int part)
{
    static const struct { const char *set, *what; } EVERY[] = { { "interval=0", "no automatic change" }, { "interval=86400", "a new picture every day" }, { "interval=3600", "a new picture every hour" } };
    const int place = part % 3; const bool keeps = part > 8; int extra[3];
    begin(3, EVERY[part / 3 % 3].set); W->worn = CFG_OFFSET / 4096 + (uint32_t)place; W->worn_erases = !keeps; W->worn_from = ALONE + 60 * SEC; computer = two_names;
    const uint64_t first = ALONE + 200 * SEC, visit[] = { first, first + 3 * HOUR + 1200 * SEC, 3 * DAY, 5 * DAY };
    for (int i = 0; i < 4; i++) {
        run(visit[i] - 10 * SEC); sound(); if (i) extra[i - 1] = sum(visit[i - 1] + 61 * SEC, W->now).starts - pictures(visit[i - 1] + 61 * SEC, W->now);
        W->step = photos + 1; press(visit[i], 200000); plug(visit[i] - 5 * SEC, visit[i] + 60 * SEC, COMPUTER); run(visit[i] + 61 * SEC); sound(); EXPECT(W->step >= 1000, "the frame did not answer");
    }
    SAID("  place %d of the settings %s, %-24s: each change is saved at once; places in order after each of the four visits: %d, %d, %d, %d; starts without a picture: %d in three hours, %d in the three days after them, %d in two more\n",
         place, keeps ? "keeps what it has" : "can only be erased", EVERY[part / 3 % 3].what, W->own[1], W->own[2], W->own[3], W->own[4], extra[0], extra[1], extra[2]);
    EXPECT(!extra[0] && !extra[1] && !extra[2], "it comes back for a place that takes nothing: %d, %d, %d times", extra[0], extra[1], extra[2]);
    for (int i = 1; i < 5; i++) EXPECT(W->own[i] == 2, "one place takes nothing, and the frame says that %d of them are in order", W->own[i]);
}

static const story_t STORY[] = {
    TOLD(rotation, 2), TOLD(hang, 3), TOLD(timer, 2), TOLD(deaf, 2), TOLD(unknown, 2), TOLD(crash, 15), TOLD(dip, 10), TOLD(erase, 4),
    TOLD(worn, 32), TOLD(impatient, 4), TOLD(lowbatt, 3), TOLD(fidget, 6), TOLD(chatter, 3), TOLD(unseen, 2), TOLD(daily, 14), TOLD(days, 7), TOLD(misread, 4),
    TOLD(cables, 2), TOLD(joins, 7), TOLD(dead, 3), TOLD(unheard, 6), TOLD(sorted_late, 4), TOLD(trial, 13), TOLD(torn, 16), TOLD(refused, 2), TOLD(blind, 3), TOLD(one_place, 18), TOLD(lost, 1), TOLD(bit, 8), TOLD(stuckbit, 9),
    TOLD(undecided, 2), TOLD(update, 4), TOLD(ticket, 1), TOLD(late, 5), TOLD(doubt, 24), TOLD(sensor, 1), TOLD(calm, 1), TOLD(months, 4), TOLD(opening, 2) };
int main(int n, char **v) { return tell(n, v, STORY, (int)(sizeof STORY / sizeof STORY[0])); }
