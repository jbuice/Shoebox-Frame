// SPDX-License-Identifier: MIT
// A place of the settings is in trouble while everything else works; or two are, or all three. For each access at which that can begin, for each way in which a flash can fail, and however long it lasts: what does the frame say, what does
// it take, and what does it do to that place? (docs/DESIGN.md: S-D, S-E, S-F, "Hands off", "Renewal" and "The storage proves itself".) What the fifth review has seen of that in 1.4.0 is told case by case in test_review5.c; here is
// all that lies around it. Only one thing goes wrong at a time, so that it is certain what has to be so then; mixtures of everything are in test_lives.c. These stories, too, run with the code of 1.4.0 (-DV14; tests/on_old_code.sh
// settings5), where each has to fail and say why in a line that begins with REASON, and with the present one (trouble.sh), where they have to pass. Only the frame at the beginning is made in the way of each version.
//   test_trouble PART    exit 0 = the rule holds, 1 = it is broken
#include "simcfg.h"
#include <stdarg.h>
#include "formats.h"
#include "../main/guard.h"
#include "../main/settings.h"
#ifndef V14
#include "watch.h"
#endif

static __attribute__((noreturn, format(printf, 1, 2))) void reason(const char *f, ...) { va_list a; printf("REASON "); va_start(a, f); vprintf(f, a); va_end(a); puts(""); exit(1); }
static const settings_t MINE = { .interval_s = 7200, .shuffle = 1, .battery_mark = 0, .name = "Grandma", .daily_min = 555, .local = { .offset_min = 60 } },
                        OFF = { .interval_s = 0, .shuffle = 1, .battery_mark = 1, .name = "Grandma", .daily_min = 555, .local = { .offset_min = 60 } };
static bool same(const settings_t *a, const settings_t *b) { return !memcmp(a, b, sizeof *a); }

// A frame whose owner has chosen MINE, as an installer leaves it; `old`: in the format of 1.4. The version on it is confirmed, or a new one is on its first start
static void frame(bool trial, bool old)
{
    tick = NULL; calm(); weaks = stucks = 0; memset(ill, 0, sizeof ill); memset(wear, 0, sizeof wear); memset(chip, 0xFF, sizeof chip); forget(POWER_ON); dice_ = 1;
    const fmt_settings_t s = { .interval = 7200, .shuffle = 1, .name = "Grandma", .daily_at = 555, .zone = 60 };
    const fmt_record_t r = { .generation = 4, .photos = 2, .settings = s };
    for (int i = 0; i < 3; i++) if (old) format_settings(chip[i], &r); else format_place(chip[i], i, &r);
    fmt_note_t n = { .kind = 2, .build = build, .records = 9, .spare = 255, .witness = 255, .settings_gen = 4, .settings = s };
    memcpy(n.mac, mac, 6); format_note(chip[NOTE], &n);
    record = trial ? ESP_OTA_IMG_PENDING_VERIFY : ESP_OTA_IMG_VALID;
}
#ifdef V14
#define OLD true
#else
#define OLD false
#endif

// Starts, as main.c makes them, and what it does then all the time
static const char *const START[] = { "a sleep", "a restart", "a failure of the supply" };       // see start_t
static void starts(start_t how)
{
    forget(how); why = how == WAKES ? ESP_RST_DEEPSLEEP : how == RESTARTS ? ESP_RST_SW : ESP_RST_POWERON; woken = how == WAKES ? WAKE_TIMER : WAKE_RESET;
    guard_early(); if (guard_settings()) settings_init(); guard_boot();
}
static bool looks(uint32_t ms)
{
    now_us = ms * 1000LL; if (!settings_loaded() && !(ms % 1000)) settings_retry();
    return guard_confirm_update((health_t){ .store = true, .settings = settings_loaded(), .tasks = true, .usb = true }, ms);
}
static void awake(void) { for (int i = 1; i < 4; i++) looks((uint32_t)i * 1000); }
static void begins(void) { frame(false, OLD); starts(RESTARTS); awake(); if (!settings_loaded() || !same(&g_settings, &MINE)) { puts("the story cannot begin"); exit(2); } calm(); memset(wear, 0, sizeof wear); }

static const char *how_reads(int how)
{
    static const char *const T[WAYS] = { "it refuses", "it looks blank", "it reads as zeros", "the first bit of each piece is wrong", "a bit in the middle of each piece is wrong", "the last bit of each piece is wrong", "nothing arrives", "some bits are wrong, others each time" };
    return T[how];
}

// F1. While something is saved one place stops working, or two, or all three, at any access, in any way: no answer any more, or it cannot be read, or it takes nothing. What the frame says about its settings from then on is so, and
// stays so, until somebody changes them: when it is asked at once, a moment later, and after every start; also when that place is back, with the newer ones in it. With one place in trouble everything can be saved all the same, and
// the settings are always known. With two or three it may say that it does not know them. Once everything works again it knows them after AGAIN starts at most (a place that has failed four times in a row waits for eight of them until it
// is tried once more), or at once if the owner starts over; and then it can be told others
static struct { int where, how, back; long at; const char *text; bool ok; const settings_t *told; } A;
#ifndef AGAIN                                      // (-DAGAIN=2000: how many are there really?)
#define AGAIN 8                                    // measured: in all 365,675 savings with two or three places in trouble it was 8 at most
#endif
static long tried, failed, silent, late, longest;
static unsigned every(const settings_t *s) { return (unsigned)s->interval_s; }
static const char *what_goes_wrong(void)
{
    static const char *const WHERE[] = { "", "place 0", "place 1", "places 0 and 1", "place 2", "places 0 and 2", "places 1 and 2", "all places" }; static char t[120];
    snprintf(t, sizeof t, "From access %ld of a saving on %s: %s (%d)", A.at, WHERE[A.where], A.text, A.how); return t;
}
static void hears(const char *when)
{
    if (!settings_loaded()) return;
    const settings_t *now = same(&g_settings, &OFF) ? &OFF : same(&g_settings, &MINE) ? &MINE : NULL;
    if (!now) reason("F1 saving: %s. %s it has settings that nobody has chosen: every %u s", what_goes_wrong(), when, every(&g_settings));
    if (A.told && now != A.told) reason("F1 saving: %s. The answer is \"%s\", and the frame says: every %u s. %s, and nobody has changed anything, it says: every %u s", what_goes_wrong(), A.ok ? "saved" : "not saved", every(A.told), when, every(now));
    A.told = now;
}
static long one_saving(int what, start_t how, bool mixed)
{
    begins(); wrong.from = A.at; wrong.to = 1 << 30; wrong.what = what; wrong.how = A.how; wrong.where = A.where;
    g_settings = OFF; A.ok = settings_save(); A.told = A.ok ? &OFF : NULL; failed += !A.ok; silent += !settings_loaded();
    const long used = calls; hears("At once"); awake(); hears("A moment later");
    char when[60]; snprintf(when, sizeof when, "After %s", START[how]);
#ifndef V14
    if (!A.ok && !(A.where & (A.where - 1))) reason("F1 saving: %s. The two others are in order, and the answer is \"not saved\"", what_goes_wrong());
#endif
    const bool more = A.where & (A.where - 1);        // than one place
    int since = 0, knew = 0;                       // so many starts since everything works again, and so many until it knew them
    for (int i = 0; i < A.back + 3 || (!settings_loaded() && since < (more ? AGAIN : 3)); i++) {
        if (i == A.back) calm();
        since += i >= A.back;
        if (since == 4 && ++late % 2) { if (settings_reset()) { A.told = &g_settings; break; } reason("F1 saving: %s. That is over after %d starts, and three starts later nobody knows the settings. The owner starts over, and that is refused", what_goes_wrong(), A.back); }
        starts(mixed && i ? (start_t)((how + i) % 3) : how); hears(when); awake(); hears(when);
        if (settings_loaded() && !knew) knew = since;
    }
    if (knew > longest) longest = knew;
    if (!settings_loaded()) reason("F1 saving: %s. That is over after %d starts, and %d starts later nobody knows the settings", what_goes_wrong(), A.back, since);
    settings_t next = *A.told; next.daily_min = 600; g_settings = next;
    if (!settings_save()) reason("F1 saving: %s. That is over after %d starts, and %d starts later nothing can be saved", what_goes_wrong(), A.back, since);
    starts(how); awake(); if (!settings_loaded() || !same(&g_settings, &next)) reason("F1 saving: \"saved\" was not true after %s", START[how]);
    return used;
}
static const struct { int what; const char *text; } W[] = { { READS | WRITES | ERASES, "no answer" }, { READS, "nothing can be read there" }, { WRITES | ERASES, "nothing is taken there" } };
static const int PLACES[] = { 1, 2, 4, 3, 5, 6, 7 };       // a bit for each place
static bool wanted(int places) { const char *only = getenv("WHERE"); return !only || strchr(only, '0' + places); }
static long good(void) { A.at = 1 << 29; A.text = "nothing goes wrong"; return one_saving(0, RESTARTS, false); }          // so many accesses has a saving
static void told(void)
{
    printf("%ld savings in which something stops working, %ld of them not confirmed, %ld times with the answer that nobody knows the settings now. Whatever the frame has said was so after every start; and once everything worked again they were known, %ld times only after more than three starts, %ld at most\n", tried, failed, silent, late, longest);
}
static void saving(void)                           // WHERE=124: only these places, each figure a bit for each place (1, 2, 4: one of them; 3, 5, 6: two; 7: all). EVERY=n: only each nth access, for each way of failing others
{
    static const int BACK[] = { 0, 1, 5 };         // it is over before the first start, after the first one, after five
    const int every_ = getenv("EVERY") ? atoi(getenv("EVERY")) : 1; const long usual = good();
    for (int p = 0; p < 7; p++) for (int w = 0; w < 3 && wanted(PLACES[p]); w++) for (int how = 0; how < WAYS; how++) {
        long most = usual;
        for (long at = 1 + (p + w + how) % every_; at <= most + 1; at += every_) for (int k = 0; k < (how ? 1 : 9); k++) {      // the plain failure with every kind of start and every end of it, the others with one of them each time
            const int m = how ? (int)(at + how + p) % 9 : k;
            A.where = PLACES[p]; A.how = how; A.back = BACK[m / 3]; A.at = at; A.text = W[w].text; tried++;
            const long used = one_saving(W[w].what, (start_t[]){ RESTARTS, WAKES, POWER_ON }[m % 3], at % 2);
            if (used > most) most = used;
        }
        if (getenv("SHOW")) printf("places %d: %s, %d: %ld accesses, %ld savings so far, %ld not confirmed, %ld times nobody knew, %ld of them for longer, %ld starts at most\n", PLACES[p], W[w].text, how, most, tried, failed, silent, late, longest), fflush(stdout);
    }
    told();
}
// ... and it goes on for days or weeks. Then a place has had its four tries long ago, and the next one is only made now and then. Whoever waits for the settings does not wait longer for that
static void weeks(void)
{
    static const int BACK[] = { 20, 100, 400 }; const long usual = good();
    for (int p = 0; p < 7; p++) for (int w = 0; w < 3 && wanted(PLACES[p]); w++) for (int how = 0; how < WAYS; how++) for (int b = 0; b < 3; b++) for (int k = 0; k < 3; k++) {
        A.where = PLACES[p]; A.how = how; A.back = BACK[b]; A.at = 1 + (k * usual + (p * 7 + w * 3 + how + b) % usual) / 3; A.text = W[w].text; tried++;
        one_saving(W[w].what, (start_t[]){ RESTARTS, WAKES, POWER_ON }[(p + w + how + b + k) % 3], k == 1);
    }
    told();
}

// F4. A new version proves that the storage takes something and gives it back. If no place can be erased, or none takes anything, it goes back in time, whether all three places are in order at the beginning or one of them is blank.
// Meanwhile two places always hold what the version before needs. And whoever stays can save something
static uint8_t was[4][4096];
static int absent;
static void two_stay(int what, int s) { (void)what; (void)s; int n = 0; for (int i = 0; i < 3; i++) n += i != absent && !memcmp(was[i], chip[i], 3840); if (n < 2) { tick = NULL; reason("F4 trial: place %d is blank (-1 = none), and for a moment only %d places are as they were", absent, n); } }
static volatile uint32_t took;                     // ms
static bool stays(void)
{
    if (setjmp(out)) { tick = NULL; return false; }
    starts(RESTARTS); tick = two_stay;
    for (took = 300; took < 20000; took += 20) {
        if (settings_loaded() && !same(&g_settings, &MINE)) reason("F4 trial: other settings");
        if (looks(took)) { tick = NULL; return true; }
    }
    tick = NULL; return false;
}
static void trial(void)
{
    static const struct { int what, how; const char *text; } F[] = { { ERASES, 0, "no place can be erased" }, { ERASES, 1, "no place can be erased, though the flash says so" }, { ERASES, 3, "an erase reaches only half of the cells" },
        { ERASES, 5, "an erase does not reach the end of a place" }, { WRITES, 0, "no place takes anything" }, { WRITES, 1, "no place takes anything, though the flash says so" }, { WRITES, 5, "the end of what is written is missing" }, { 0, 0, "everything works" } };
    int went = 0, stayed = 0;
    for (int old = OLD; old < 2; old++) for (size_t f = 0; f < sizeof F / sizeof *F; f++) for (absent = -1; absent < 3; absent++) {
        frame(true, old); if (absent >= 0) memset(chip[absent], 0xFF, 4096);
        memcpy(was, chip, sizeof was);
        if (F[f].what) { wrong.from = 1; wrong.to = 1 << 30; wrong.what = F[f].what; wrong.how = F[f].how; wrong.where = 7; }
        const bool kept = stays();
        if (kept && F[f].what) {
            int n = 0; for (int i = 0; i < 5; i++) { g_settings.daily_min = (uint16_t)(55 + i); n += settings_save(); }
            reason("F4 trial: place %d is blank (-1 = none), %s, and the new version stays. Of 5 changes that somebody makes then %d are saved", absent, F[f].text, n);
        }
        if (!kept) {
            if (end != WENT_BACK || took > 10100) reason("F4 trial: place %d is blank (-1 = none), %s, and the new version neither stays nor goes back in time (%u ms)", absent, F[f].text, (unsigned)took);
            if (!F[f].what) reason("F4 trial: place %d is blank (-1 = none), everything works, and the new version goes back", absent);
            went++; record = ESP_OTA_IMG_VALID; calm(); starts(RESTARTS); awake();
            if (!settings_loaded() || !same(&g_settings, &MINE)) reason("F4 trial: place %d is blank (-1 = none), %s. The new version goes back, and the one before does not find its settings any more", absent, F[f].text);
            continue;
        }
        stayed++; calm();
        for (int i = 0; i < 40; i++) {
            settings_t next = MINE; next.daily_min = (uint16_t)(55 + i); g_settings = next;
            if (!settings_save()) reason("F4 trial: place %d is blank (-1 = none), everything works, and the new version stays. Change number %d is not saved", absent, i + 1);
            starts(RESTARTS); awake(); if (!settings_loaded() || !same(&g_settings, &next)) reason("F4 trial: \"saved\" was not true");
        }
    }
    printf("%d trials with a storage that does not work: each went back in time, and two places were always as they had been. %d with one that does: they stayed, and saved 40 changes\n", went, stayed);
}

#ifndef V14
// The power fails while a new version erases a place for its proof. The version before comes back, and some cells of that place say now this, now that, whatever is written there: half of them after one such cut, three of four after two on top
// of each other, seven of eight after three. That is no reason to give the place up, and none to leave it like that: the settings are known all the time, it is in order again after some starts, and the next update stays, at once or later.
// With settings of 1.4 that version is the one before, and it writes nothing here; so the next update comes at once
static void cut_off(void)
{
    long cases = 0, most[4] = { 0 };
    for (int old = 0; old < 2; old++) for (int cuts = 1; cuts < 4; cuts++) for (int nth = 1; nth < 3; nth++) for (uint32_t from = 0; from < 4096; from += 256) for (uint32_t n = 1; from + n <= 4096; n = n == 1 ? 256 : 2 * n) for (int later = 0; later < 2 - old; later++) {
        static uint8_t first[4][4096]; long at = 0; absent = -1; dice_ = 1 + (uint32_t)++cases;
        frame(true, old); memcpy(first, chip, sizeof first); memcpy(was, chip, sizeof was);
        if (!stays()) reason("the proof that is cut off: everything works, and the new version goes back");
        for (long c = 0, k = 0; c < calls && !at; c++) if (did[c].what == ERASES && ++k == nth) at = c + 1;
        if (!at) reason("the proof that is cut off: there is no erase number %d", nth);
        const int place = did[at - 1].where;
        frame(true, old); memcpy(chip, first, sizeof first); calm(); cut = at; cut_how = 2;
        if (stays() || end != POWER_CUT) reason("the proof that is cut off: nothing was cut off");
        calm(); record = ESP_OTA_IMG_VALID; for (int i = 0; i < cuts; i++) undecide(place, from, n);
        char when[200]; snprintf(when, sizeof when, "settings of %s, the erase number %d of the proof was cut off %d times, and %u bytes of place %d from 0x%x on are undecided", old ? "1.4" : "1.5", nth, cuts, (unsigned)n, place, (unsigned)from);
        for (int i = 0; later && settings_places() < 3; i++) {
            if (i > 70) reason("the proof that is cut off: %s. After %d starts it is not in order yet", when, i);
            starts(WAKES); awake(); if (!settings_loaded() || !same(&g_settings, &MINE)) reason("the proof that is cut off: %s. After %d starts of the version before nobody knows the settings", when, i + 1);
            if (i + 1 > most[cuts]) most[cuts] = i + 1;
        }
        record = ESP_OTA_IMG_PENDING_VERIFY; memcpy(was, chip, sizeof was); absent = later ? -1 : place;        // as long as that place is not in order the two others have to stay as they are
        if (!stays()) reason("the proof that is cut off: %s. The next update, %s, goes back", when, later ? "after the place was in order again" : "at once");
        if (!settings_loaded() || !same(&g_settings, &MINE)) reason("the proof that is cut off: %s. After the next update nobody knows the settings", when);
        memset(fog, 0, sizeof fog); memset(foggy, 0, sizeof foggy);
    }
    printf("%ld times the proof of a new version was cut off, up to three times on top of each other: the version before knew the settings all the time, that place was in order again after %ld, %ld and %ld starts at most, and the next update stayed\n", cases, most[1], most[2], most[3]);
}
#endif

// F5. One place can only not be read for a while, for one start or for many. Everything else works. Then nothing in it is changed: it may be the best copy there is, one moment later. So one wrong bit in another place is no loss
// afterwards, though the frame has not even been awake in between
static void outage(void)
{
    static const int N[] = { 1, 2, 5, 14 };
    static const int BITS[] = { 0, 8 * 8 + 1, 0x4e * 8 + 5, 130 * 8 + 6, 161 * 8, 178 * 8 + 2, 253 * 8 + 4, 700 * 8, 4095 * 8 + 7 };
    static uint8_t after[4][4096];
    for (size_t n = 0; n < sizeof N / sizeof *N; n++) for (int place = 0; place < 3; place++) for (int how = 0; how < WAYS; how++) for (int k = 0; k < 3; k++) {
        begins(); memcpy(was, chip, sizeof was);
        wrong.from = 1; wrong.to = 1 << 30; wrong.what = READS; wrong.how = how; wrong.where = 1 << place;
        for (int i = 0; i < N[n]; i++) {
            starts((start_t[]){ RESTARTS, WAKES, POWER_ON }[k]); awake();
            if (settings_loaded() && !same(&g_settings, &MINE)) reason("F5 outage: place %d can only not be read (%s), and the frame has other settings", place, how_reads(how));
        }
        const bool known = settings_loaded(); const long erased = wear[place]; const bool changed = memcmp(was[place], chip[place], 3840);
        calm(); memcpy(after, chip, sizeof after);
        for (int other = 0; other < 3; other++) for (size_t b = 0; other != place && b < sizeof BITS / sizeof *BITS; b++) {
            memcpy(chip, after, sizeof chip); chip[other][BITS[b] / 8] ^= (uint8_t)(1 << BITS[b] % 8); tried++;
            starts(POWER_ON); awake();
            if (!settings_loaded()) reason("F5 outage: place %d can only not be read (%s) for %d starts. It has been erased %ld times%s. That is over, and then one bit of place %d is wrong: nobody knows the settings any more",
                place, how_reads(how), N[n], erased, changed ? ", and does not hold any more what it held" : "", other);
            if (!same(&g_settings, &MINE)) reason("F5 outage: other settings");
        }
        if (erased || changed) reason("F5 outage: place %d can only not be read (%s) for %d starts. It has been erased %ld times%s", place, how_reads(how), N[n], erased, changed ? ", and does not hold any more what it held" : "");
        if (!known) reason("F5 outage: place %d can only not be read (%s), the two others are in order, and nobody knows the settings", place, how_reads(how));
    }
    printf("%ld times one place could only not be read for some starts, and then one bit of another one was wrong: it was left as it was, and the settings were known\n", tried);
}

// F8. One place takes nothing any more, for good, in any way. The two others are enough: every change is saved at once, and is there after the next start. And that place is erased less and less often, however often the frame starts: four
// tries, and then one after 8 starts, after 16 more, after 32 and so on. Only a failure of the supply brings one more try each time. And what a change costs a frame that is in order: each place is erased once in five changes
static void worn(void)
{
    static const char *const TAKES[] = { "takes everything", "takes nothing", "takes nothing, though the flash says so", "takes some cells", "takes some cells, though the flash says all", "takes everything, though the flash says no" };
    enum { CHANGES = 300 };
    long most[2] = { 0 };
    for (int x = 0; x < 36; x++) for (int place = 0; place < 3; place++) for (int k = 0; k < 3; k++) {
        const int w = x < 6 ? 6 + x : x < 12 ? x - 6 : x, takes = w / 6, erases = w % 6; const start_t how = (start_t[]){ RESTARTS, WAKES, POWER_ON }[k];       // first what the reviewer has tried: it takes nothing, but it can be erased
        if (!w || !wanted(1 << place)) continue;
        begins(); mood = 6; ill[place].takes = (uint8_t)takes; ill[place].erases = (uint8_t)erases; tried++;
        int saved = 0, wrong_ = 0; long may = 4, pause = 8, next_try = 8; settings_t is = MINE;
        for (int i = 0; i < CHANGES; i++) {
            if (how == POWER_ON) may++; else if (i >= next_try) { may++; pause *= 2; next_try += pause; }
            settings_t next = MINE; next.daily_min = (uint16_t)(100 + i);
            if (settings_loaded()) { g_settings = next; if (settings_save()) { saved++; is = next; } }
            starts(how); awake();
            if (!settings_loaded() || !same(&g_settings, &is)) wrong_++;
            // One that does everything, and only says no when something is written, is used and renewed like the others
            const long others = wear[(place + 1) % 3] > wear[(place + 2) % 3] ? wear[(place + 1) % 3] : wear[(place + 2) % 3], most_ = takes == 5 && !erases ? 2 * others + 4 : may;
            if (wear[place] > most_ && saved == i + 1) reason("F8 worn: place %d %s for good (its erases: %d). After %d changes, with %s after each, it has been erased %ld times, and not %ld at most", place, TAKES[takes], erases, i + 1, START[how], wear[place], most_);
        }
        if (saved < CHANGES || wrong_) reason("F8 worn: place %d %s for good (its erases: %d). Of %d changes, with %s after each, %d are saved. That place has been erased %ld times%s", place, TAKES[takes], erases, CHANGES, START[how], saved,
            wear[place], wrong_ ? ", and what was saved is not always there" : "");
        if (wear[place] > most[how == POWER_ON] && !(takes == 5 && !erases)) most[how == POWER_ON] = wear[place];
    }
    begins(); long usual = 0;
    for (int i = 0; i < CHANGES; i++) {
        settings_t next = MINE; next.daily_min = (uint16_t)(100 + i); g_settings = next; if (!settings_save()) reason("F8 worn: everything is in order, and change number %d is not saved", i + 1);
        starts(WAKES); awake(); if (!settings_loaded() || !same(&g_settings, &next)) reason("F8 worn: everything is in order, and \"saved\" was not true");
    }
    for (int i = 0; i < 3; i++) if (wear[i] > usual) usual = wear[i];
    if (usual > CHANGES / 5 + 3) reason("F8 worn: everything is in order, and in %d changes one place is erased %ld times", CHANGES, usual);
    printf("%ld frames with one place that is broken for good: each of %d changes was saved at once, and that place was erased %ld times at most, or %ld times if the supply failed after each change. In a frame that is in order: %ld times at most in %d changes, each place\n",
        tried, CHANGES, most[0], most[1], usual, CHANGES);
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } PART[] = { { "saving", saving }, { "weeks", weeks }, { "trial", trial }, { "outage", outage }, { "worn", worn },
#ifndef V14
        { "cut_off", cut_off },
#endif
    };
#ifndef V14
    observer = watched; atexit(looked_at);
#endif
    for (size_t i = 0; argc == 2 && i < sizeof PART / sizeof *PART; i++) if (!strcmp(argv[1], PART[i].name)) { PART[i].run(); return 0; }
    puts("no such part");
    return 2;
}
