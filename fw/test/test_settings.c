// SPDX-License-Identifier: MIT
// The owner's settings: what the frame has said about them holds, and what it does not know it does not say, whatever goes wrong with the flash and whenever the power fails (docs/DESIGN.md,
// sections 3 and 4). settings.c, note.c, guard.c and three_core.c as they are, in the world of simcfg.h. The ledger that they are held against knows nothing of how they work: it
// remembers what the frame has said, and what somebody has asked for without getting an answer. test_settings PART: see the list at the end.
#include "simcfg.h"
#include "formats.h"
#include "../main/guard.h"
#include "../main/note.h"
#include "../main/settings.h"
#include "watch.h"
#include <stdarg.h>
#include <sys/wait.h>
#include <unistd.h>

// ---- the ledger ----
typedef struct { settings_t s; uint8_t photos, crashes, none[2]; } view_t;         // what can be asked for and told
#define ASKS 256
static view_t told, asked[ASKS];
static int asks;
static void (*still_to_come)(void);                // what the frame itself may write down next, after it has said something
static void (*where)(void);                        // says how it came to this, if something is wrong
static __attribute__((noreturn, format(printf, 1, 2))) void broken(const char *f, ...)
{
    va_list a;
    printf("FAILED: "); va_start(a, f); vprintf(f, a); va_end(a); puts("");
    if (where) where();
    exit(1);
}
static bool same(const view_t *a, const view_t *b) { return !memcmp(a, b, sizeof *a); }
static view_t view(void) { return (view_t){ .s = g_settings, .photos = (uint8_t)settings_photos(), .crashes = settings_crashes(build) }; }
static bool tell(void)                             // the frame says what it knows. false: it says that it does not know
{
    static const settings_t NOTHING;
    if (!settings_loaded()) {
        if (memcmp(&g_settings, &NOTHING, sizeof NOTHING) || settings_generation() || settings_photos() != PHOTOS_UNKNOWN) broken("nobody knows the settings, and yet it says something about them");
        return false;
    }
    const view_t v = view();
    bool may = same(&v, &told);
    for (int i = 0; i < asks; i++) may |= same(&v, &asked[i]);
    if (!may) broken("told \"%s\" (%u s, photos %u, crashes %u), and now \"%s\" (%u s, photos %u, crashes %u) is in force", told.s.name, told.s.interval_s, told.photos, told.crashes,
                     v.s.name, v.s.interval_s, v.photos, v.crashes);
    told = v;
    asks = 0;
    if (still_to_come) still_to_come();
    return true;
}
static void ask(const view_t *v) { for (int i = 0; i < asks; i++) if (same(&asked[i], v)) return; assert(asks < ASKS); asked[asks++] = *v; }
static void answer(bool yes, const view_t *wanted)
{
    const view_t v = view();
    if (yes && !(settings_loaded() && same(&v, wanted))) broken("it says that \"%s\" is saved, and it is not in force", wanted->s.name);
    tell();
}

// ---- what an owner may have chosen ----
static view_t number(int n)                        // no two are alike, and none is like the usual settings
{
    static const uint32_t EVERY[] = { 0, 3600, 7200, 14400, 21600 };
    view_t v = { .photos = PHOTOS_IN_USE };
    v.s = (settings_t){ .interval_s = EVERY[n % 5], .shuffle = (uint8_t)(n & 1), .battery_mark = (uint8_t)(n >> 1 & 1), .daily_min = (uint16_t)(n % 1440), .local = { .offset_min = (int16_t)(n % 800), .change_at = 1774746000 } };
    snprintf(v.s.name, sizeof v.s.name, "number %d", n);
    return v;
}
static view_t usual(uint8_t photos, uint8_t crashes) { return (view_t){ .s = { .interval_s = 86400, .battery_mark = 1, .daily_min = 480 }, .photos = photos, .crashes = crashes }; }

// ---- the bytes of the settings, written and read by this test alone ----
static void content_of(uint8_t to[144], const view_t *v)
{
    memset(to, 0, 144);
    memcpy(to, &v->s, 104);
    to[104] = v->photos;
    to[105] = v->crashes;
    if (v->crashes) memcpy(to + 108, build, strlen(build));
}
static void marked(uint8_t c[144], uint32_t begins, uint32_t times) { fmt_put(c + 128, begins, 4); fmt_put(c + 132, times, 4); }      // where these settings come from
static uint32_t word(const uint8_t *b) { uint32_t v; memcpy(&v, b, 4); return v; }
static bool as_now;                                // the frames at the beginning of a story have the present format. Else that of version 1.4, and the first start of a confirmed version takes them over
static void record_of(uint8_t sector[4096], uint32_t gen, const uint8_t content[144])         // a place as 1.4 has left it: one record, and nothing else
{
    memset(sector, 0xFF, 4096);
    fmt_put(sector, 0x54534150, 4); fmt_put(sector + 4, 0x31535050, 4); fmt_put(sector + 8, gen, 4); fmt_put(sector + 12, 144, 4);
    memcpy(sector + 16, content, 144);
    fmt_put(sector + 160, crc32_update(0, sector, 160), 4);
}
static void text_in(uint8_t sector[4096], int place) { memcpy(sector + 4080, "This is place 1.", 16); sector[4094] = (uint8_t)('1' + place); }
static void copy_of(uint8_t sector[4096], uint32_t gen, const uint8_t content[144])           // a place with this as its last word, see as_now. Before it there are some older entries, and of these nobody may ever hear again
{
    if (!as_now) { record_of(sector, gen, content); return; }
    memset(sector, 0xFF, 4096);
    for (uint32_t i = 0, n = gen < 5 ? gen : 5; i < n; i++) {
        const view_t v = number(600 + (int)(gen - n + 1 + i) % 100);
        uint8_t c[144];
        memcpy(c, content, 144);
        if (i + 1 < n) memcpy(c, &v.s, 104);
        format_entry(sector + 256 * i, gen - n + 1 + i, &(fmt_places_t){ .sealed = 1 }, c);
    }
    text_in(sector, sector >= chip[0] && sector < chip[3] ? (int)((sector - chip[0]) / 4096) : 0);
}
static void first_of(int place, uint32_t gen, const uint8_t content[144])                     // what a trial of this version leaves there, if it has taken over the settings of 1.2 or 1.3: it alone counts, and the others are given up
{
    fmt_places_t it = { .sole = place + 1, .sealed = 1, .given = { gen, gen, gen }, .tries = { 1, 1, 1 } };
    it.given[place] = 0; it.tries[place] = 0;
    memset(chip[place], 0xFF, 4096);
    format_entry(chip[place], gen, &it, content);
    text_in(chip[place], place);
}
typedef struct { uint32_t gen; const uint8_t *content; uint32_t end; } last_t;                // the last word of a place, and the end of the page that it is in. gen 0: there is none, or something is behind it
static bool is_record(const uint8_t *b) { return word(b) == 0x54534150 && word(b + 4) == 0x31535050 && word(b + 12) == 144 && word(b + 160) == crc32_update(0, b, 160); }
static bool is_entry(const uint8_t *b) { return word(b) == 0x54534150 && word(b + 4) == 0x32535050 && b[12] == 144 && !b[13] && word(b + 176) == crc32_update(0, b, 176); }
static int zeros_in(const uint8_t *b) { int n = 0; for (int i = 0; i < 256; i++) n += __builtin_popcount(b[i] ^ 0xFF); return n; }
static last_t last_of(const uint8_t *b)
{
    last_t l = { 0 };
    if (is_record(b)) l = (last_t){ word(b + 8), b + 16, 164 };
    for (int i = l.gen > 0; i < 15; i++) {
        const uint8_t *e = b + 256 * i;
        const int zeros = zeros_in(e);
        if (zeros <= 64) continue;                                     // blank, or as good as that
        if (zeros >= 1984) return (last_t){ 0 };                       // (a page of zeros: it was about to be erased)
        l = is_entry(e) && !word(e + 252) ? (last_t){ word(e + 8), e + 32, 256 * (uint32_t)i + 256 } : (last_t){ 0 };           // (an entry behind a damaged or a missing page counts: that one was older)
    }
    return l;
}
static uint32_t good(const uint8_t *b) { return last_of(b).gen; }
static void damage(int s, int at)                  // one bit is wrong in everything that this place has, `at` bytes behind the beginning of each entry
{
    for (int i = 0; i < 15; i++) if (zeros_in(chip[s] + 256 * i) > 64) chip[s][256 * i + at] ^= 4;
}
static int sound(void)                             // so many places have the same last word, and it reads the same each time
{
    last_t l[3];
    int most = 0;
    for (int s = 0; s < 3; s++) { l[s] = last_of(chip[s]); if (foggy[s]) l[s].gen = 0; for (int i = 0; i < weaks; i++) if (weak[i].s == s && (uint32_t)weak[i].bit / 8 < l[s].end) l[s].gen = 0; }
    for (int s = 0; s < 3; s++) { int n = 0; for (int o = 0; o < 3; o++) n += l[s].gen && l[o].gen == l[s].gen && !memcmp(l[s].content, l[o].content, 144); if (n > most) most = n; }
    return most;
}
static fmt_settings_t fmt_of(const settings_t *s)
{
    fmt_settings_t f = { .interval = s->interval_s, .shuffle = s->shuffle, .battery_mark = s->battery_mark, .daily_at = s->daily_min, .zone = s->local.offset_min, .name = s->name };
    f.change[0].at = s->local.change_at; f.change[0].zone = s->local.offset_after_min;
    for (int i = 0; i < 7; i++) { f.change[i + 1].at = s->local.more[i].at; f.change[i + 1].zone = s->local.more[i].offset_min; }
    return f;
}
static uint32_t records = 77;                      // the generation of the photo list when the update began
static void note_of(uint8_t sector[4096], int kind, int spare, int witness, uint32_t crc, uint32_t gen, const settings_t *s)
{
    fmt_note_t n = { .kind = kind, .build = build, .spare = spare, .witness = witness, .witness_crc = crc, .settings_gen = gen, .settings = fmt_of(s) };
    if (kind == 2) { n.records = records; n.photos = 5; n.erasing = 1; }
    memcpy(n.mac, mac, 6);
    format_note(sector, &n);
}
static const uint8_t *old_page(int which)          // a sector as the versions before have left it: it does not begin with PAST, and it is not blank. Nobody here can read it
{
    static uint8_t b[3][4096];
    if (!b[which][0]) for (int i = 0; i < 4096; i++) b[which][i] = i < 900 ? (uint8_t)(0xFE - (i * (which + 3) + i / 7) % 97) : 0xFF;
    return b[which];
}

// ---- main.c in short ----
static health_t all_good(uint32_t ms) { (void)ms; return (health_t){ .store = true, .settings = settings_loaded(), .tasks = true, .usb = true }; }
static health_t nothing_works(uint32_t ms) { (void)ms; return (health_t){ 0 }; }
static health_t (*health)(uint32_t ms) = all_good;
static uint32_t step = 20, kept_at;                // milliseconds between two looks; when it has been confirmed
static bool first_known;                           // the settings were known at the first question
static bool start(start_t how)                     // true: it is confirmed. Otherwise `end` says what has become of it
{
    forget(how);
    kept_at = 0;
    if (setjmp(out)) return false;
    guard_early();
    if (guard_settings()) settings_init();
    guard_boot();
    first_known = tell();
    for (volatile uint32_t ms = 300; ms < 20000; ms += step) {
        now_us = ms * 1000;
        if (!settings_loaded() && ms % 5000 < step) settings_retry();
        tell();
        if (!guard_confirm_update(health(ms), ms)) continue;
        if (record != ESP_OTA_IMG_VALID) broken("it says that it is confirmed, and the loader's record does not say so");
        kept_at = ms;
        guard_adopt(); tell();
        return true;
    }
    broken("after 20 seconds it is still on trial");
}
static bool chosen(const view_t *v) { ask(v); g_settings = v->s; const bool ok = settings_save(); answer(ok, v); return ok; }        // the owner chooses something
static bool chooses(const view_t *v) { return !setjmp(out) && chosen(v); }          // ... and the power may fail meanwhile

// ---- trial: a new version takes over the settings of an older one ----
static uint8_t before[4][4096];
static int W, S, X;                                // the witness, the spare one, and the third one
// What is in these two. 0: a page of the old version. 1: nothing. 2 to 4: a copy that an earlier trial has left, of 1.4 or of this version: with older settings, by a test build that knew no mark, or with
// the mark of the note that was there then; or by a trial with the very same note
static void frame_of_old(int w, int s, int spare, int third)
{
    uint8_t c[144];
    calm(); weaks = 0; memset(wear, 0, sizeof wear); memset(&dead, 0, sizeof dead);
    W = w; S = s; X = 3 - w - s;
    memcpy(chip[W], old_page(0), 4096);
    told = number(1);
    asks = 0;
    note_of(chip[NOTE], 2, S, W, crc32_update(0, chip[W], 4096), 0, &told.s);
    for (int i = 0; i < 2; i++) {
        const int at = i ? X : S, kind = i ? third : spare;
        const view_t left = number(kind == 4 ? 1 : kind + 3);
        content_of(c, &left);
        marked(c, kind == 4 ? word(chip[NOTE] + 160) : kind == 3 ? 0x0BADCAFE : 0, 0);
        if (kind > 1 && as_now) first_of(at, (uint32_t)kind + 1, c);
        else if (kind > 1) record_of(chip[at], (uint32_t)kind + 1, c);
        else if (kind) memset(chip[at], 0xFF, 4096);
        else memcpy(chip[at], old_page(1 + i), 4096);
    }
    memcpy(before, chip, sizeof chip);
    record = ESP_OTA_IMG_PENDING_VERIFY; why = ESP_RST_SW; woken = WAKE_RESET; other_counts = false; health = all_good; step = 20;
}
static void frame_with(int kind, int spare, int witness, uint32_t gen, int other)       // other: 1 = the note of another frame, 2 = of another program, 3 = of one whose build begins like ours
{
    char ours[17];
    uint8_t my_mac[6];
    memcpy(ours, build, sizeof ours); memcpy(my_mac, mac, 6);
    if (other == 1) mac[5] ^= 1;
    if (other == 2) build[8] ^= 1;
    if (other == 3) strcat(build, "e");
    note_of(chip[NOTE], kind, spare, witness, witness < 3 ? crc32_update(0, chip[witness], 4096) : 0, gen, &told.s);
    memcpy(build, ours, sizeof ours); memcpy(mac, my_mac, 6);
    memcpy(before, chip, sizeof chip);
}
static void present(int photos, uint32_t gen)      // three places as an installer, 1.4 or this version has left them, and a new version on trial
{
    uint8_t c[144];
    frame_of_old(1, 2, 0, 0);
    told = number(1); told.photos = (uint8_t)photos;
    content_of(c, &told);
    for (int s = 0; s < 3; s++) copy_of(chip[s], gen, c);
}
// Some parts have many cases. EVERY and FROM: only one of so many, and which one of them it begins with. So EVERY=13 with FROM=0 to 12 are all of them, in thirteen parts
static long cases;
static bool skipped(void)
{
    static int every, from;
    if (!every) { every = getenv("EVERY") ? atoi(getenv("EVERY")) : 1; from = getenv("FROM") ? atoi(getenv("FROM")) : 0; }
    return cases++ % every != from % every;
}
static bool untouched(int s) { return !memcmp(chip[s], before[s], 4096); }
static char at_what[140];
static void sectors(void)                          // what is in each page: the generation, * = it names its place as the only one, ' = it has no seal; . blank, 0 zeros, X something else
{
    for (int s = 0; s < 3; s++) {
        printf("  place %d:", s);
        for (int i = 0; i < 15; i++) {
            const uint8_t *e = chip[s] + 256 * i;
            const int zeros = zeros_in(e);
            if (!i && is_record(e)) printf(" 1.4:%u", word(e + 8));
            else if (is_entry(e)) printf(" %u%s%s", word(e + 8), e[14] ? "*" : "", word(e + 252) ? "'" : "");
            else printf(" %s", !zeros ? "." : zeros >= 1984 ? "0" : "X");
        }
        puts("");
    }
}
static void heals(int most)                        // so many starts at most, and three places are in order again; meanwhile the settings are there
{
    for (int i = 0; sound() < 3; i++) if (i == most) broken("after %d starts not all places are in order", most); else if (!start(i ? RESTARTS : POWER_ON) || !settings_loaded()) broken("start %d: the settings are not there", i);
}
static void at_trial(void) { printf("  witness %d, spare %d: %s\n", W, S, at_what); sectors(); }
static void after_trial(bool kept)                 // whatever has happened: what is there now?
{
    calm(); weaks = 0;
    if (!kept && record != ESP_OTA_IMG_VALID && !(record != ESP_OTA_IMG_PENDING_VERIFY && end == POWER_CUT)) {        // the version before is back
        if (!untouched(W) || !untouched(X)) broken("a version on trial has changed something that the version before needs");
        return;
    }
    // It stays, or the power failed while that was written down. Then it goes on with the trial, if the loader's record is torn
    for (int i = 0; i < 3; i++) if (!start(i ? RESTARTS : POWER_ON) || !settings_loaded()) broken("the settings that were taken over are not there");
    if (untouched(W)) broken("nothing has been saved, and the witness is still there after three starts");
    if (sound() < 3) broken("after three starts not all places are in order");
    // from now on the note must not say anything any more
    view_t v = number(2);
    ask(&v); g_settings = v.s;
    answer(settings_save(), &v);
    if (!same(&told, &v) || !start(RESTARTS) || !settings_loaded()) broken("nothing can be saved after an update");
}

// What can go wrong at an access: everything of simcfg.h, once, and some of it from then on
static const struct { int what, how; } LASTING[] = { { 7, 0 }, { READS, 0 }, { READS, 1 }, { WRITES | ERASES, 0 }, { WRITES | ERASES, 1 }, { ERASES, 0 }, { ERASES, 1 }, { ERASES, 4 }, { WRITES, 0 }, { WRITES, 1 }, { WRITES, 4 } };
#define TROUBLES (CUTS + WAYS + (int)(sizeof LASTING / sizeof *LASTING))
static uint8_t seen[8192];                         // what each access was when nothing went wrong. 0: one of many equal ones in a row
static long look_back(void)
{
    const long n = calls;
    assert(n < (long)sizeof seen && n < (long)(sizeof did / sizeof *did));
    for (long c = 0; c < n; c++) seen[c] = did[c].what == READS && did[c].at > 256 && did[c].at < 3840 ? 0 : did[c].what;
    return n;
}
static bool goes_wrong(long c, int h)              // trouble number h at access c: a power cut, something that goes wrong once, or from then on. false: that is the same as another one
{
    const int l = h - CUTS - WAYS;
    if (!seen[c - 1] || (h && h < CUTS && seen[c - 1] == READS) || (l >= 0 && !(LASTING[l].what & seen[c - 1]))) return false;
    calm();
    if (h < CUTS) { cut = c; cut_how = h; }
    else if (l < 0) { wrong.from = wrong.to = c; wrong.what = 15; wrong.how = h - CUTS; wrong.where = 15; }
    else { wrong.from = c; wrong.to = 1 << 30; wrong.what = LASTING[l].what; wrong.how = LASTING[l].how; wrong.where = 15; }
    return true;
}
static const char *trouble_name(int h) { return h < CUTS ? "power cut at" : h < CUTS + WAYS ? "wrong at" : "wrong from"; }

// What cannot erase or write has not proven itself, however many places are in order. And one access that goes wrong is no reason to go back: there is time for another try
static void too_good(bool kept, long c, int h)
{
    if (kept && c == 1 && h >= CUTS + WAYS && LASTING[h - CUTS - WAYS].what & (WRITES | ERASES)) broken("nothing can be erased or written, and it is kept");
    if (!kept && h >= CUTS && h < CUTS + WAYS) broken("one access goes wrong, and it is not kept");
}
static void trial(void)
{
    where = at_trial;
    long tried = 0;
    for (int w = 0; w < 3; w++) for (int s = 0; s < 3; s++) for (int spare = 0; s != w && spare < 5; spare++) for (int third = 0; third < 4; third++) {
        snprintf(at_what, sizeof at_what, "nothing goes wrong. In the spare one %d, in the third one %d", spare, third);
        frame_of_old(w, s, spare, third);
        if (!start(RESTARTS) || !settings_loaded() || !first_known || view().photos != PHOTOS_IN_USE) broken("the settings are not taken over");
        if (kept_at > 1000) broken("an update without any trouble needs %u ms", kept_at);
        const long n = look_back();
        after_trial(true);
        for (long c = 1; c <= n; c++) for (int h = 0; h < TROUBLES; h++) {
            if (!goes_wrong(c, h) || skipped()) continue;
            frame_of_old(w, s, spare, third);
            goes_wrong(c, h);
            snprintf(at_what, sizeof at_what, "%s %ld (%d). In the spare one %d, in the third one %d", trouble_name(h), c, h, spare, third);
            const bool kept = start(RESTARTS);
            too_good(kept, c, h);
            after_trial(kept);
            tried++;
        }
    }
    // The same for an update of 1.4 or of this version: three places, or two and an older one, or two and something else. Of any origin: from an installer or a test build of 1.4 (no mark), taken over from
    // an older version with a note that nobody has any more, or after the owner has started over. That stays as it is
    for (int s = 0; s < 3; s++) for (int kind = 0; kind < 4; kind++) for (int from = 0; from < 4; from++) if (s == 0 || kind) {
        const uint32_t begins = from == 1 ? 0x12345678 : from == 3 ? UINT32_MAX : 0, times = from > 1 ? 77 : 0;
        long n = 1;
        for (long c = 0; c <= n; c++) for (int h = 0; h < (c ? TROUBLES : 1); h++) {
            uint8_t copy[144];
            if (c && (!goes_wrong(c, h) || skipped())) continue;
            present(PHOTOS_IN_USE, 5);
            const view_t v = number(9);
            content_of(copy, &told); marked(copy, begins, times);
            for (int i = 0; i < 3; i++) copy_of(chip[i], 5, copy);
            content_of(copy, &v); marked(copy, begins, times);
            if (kind == 1) copy_of(chip[s], 4, copy);
            if (kind == 2) damage(s, 99);
            if (kind == 3) memset(chip[s], 0xFF, 4096);
            frame_with(2, 255, 255, 5, 0);
            if (c) goes_wrong(c, h);
            snprintf(at_what, sizeof at_what, "%s %ld (%d), an update from the present format, sector %d is %s, mark %d", c ? trouble_name(h) : "nothing goes wrong.", c, h, s, (const char *[]){ "good", "an old copy", "damaged", "blank" }[kind], from);
            const bool kept = start(RESTARTS);
            if (!c) n = look_back();
            if (!kept && !c) broken("it is not kept");
            too_good(kept, c, h);
            // whichever version it is now: the settings are there, and can be changed
            calm(); weaks = 0;
            if (!kept) record = ESP_OTA_IMG_VALID;
            if (!start(POWER_ON) || !first_known) broken("the settings are not there afterwards");
            heals(6);
            view_t w = number(8);
            ask(&w); g_settings = w.s;
            answer(settings_save(), &w);
            if (!same(&told, &w) || !start(RESTARTS)) broken("nothing can be saved afterwards");
            heals(1);
            for (int i = 0; i < 3; i++) if (word(last_of(chip[i]).content + 128) != begins || word(last_of(chip[i]).content + 132) != times) broken("the settings have another mark afterwards");
            tried++;
        }
    }
    printf("%ld trials of %ld\n", tried, cases);
}

// ---- years: a frame that has come from an older version starts again and again, and says nothing about damage ----
static void at_years(void) { }
static void years(void)
{
    where = at_years;
    for (int first = 0; first < 2; first++) {
        frame_of_old(1, 2, 0, 0);
        if (first) { told = usual(PHOTOS_NONE_YET, 0); uint8_t c[144]; content_of(c, &told); for (int s = 0; s < 3; s++) copy_of(chip[s], 1, c); note_of(chip[NOTE], 1, 255, 255, 0, 1, &told.s); }
        sim_errors = 0;
        if (!start(RESTARTS)) broken("a healthy version is not kept");
        long worn = 0;
        for (int i = 0; i < 30; i++) {
            if (i == 2) worn = wear[0] + wear[1] + wear[2];
            woken = i % 3 ? WAKE_TIMER : WAKE_RESET; why = i % 3 ? ESP_RST_DEEPSLEEP : ESP_RST_POWERON;
            if (!start(i % 3 ? WAKES : POWER_ON) || !first_known || !settings_loaded()) broken("start %d: the settings are not known at the first question", i);
        }
        if (sim_errors) broken("%ld lines in the log say that something is wrong", sim_errors);
        if (wear[0] + wear[1] + wear[2] != worn) broken("starting costs erasures");
    }
}

// ---- formats: the examples in formats.txt, the bytes of formats.h, and what the firmware reads and writes are the same ----
static void at_nothing(void) { }
static const char *keep_text(char to[64], const char *v) { snprintf(to, 64, "%s", v); return to; }
static struct { enum { NOTE_OF, RECORD, PLACE_NOW } kind; char title[200]; fmt_note_t n; fmt_record_t r; fmt_places_t p; fmt_settings_t s; uint32_t mark[2]; uint8_t want[256]; int have; } E;       // one example
static void example(void)
{
    uint8_t sector[4096], c[144];
    const fmt_settings_t *s = &E.s;
    E.n.settings = E.r.settings = *s;
    if (E.kind == NOTE_OF) format_note(sector, &E.n);
    if (E.kind == RECORD) format_settings(sector, &E.r);
    if (E.kind == PLACE_NOW) { memset(sector, 0xFF, 4096); fmt_content(c, &E.r); marked(c, E.mark[0], E.mark[1]); format_entry(sector, E.r.generation, &E.p, c); }
    if (E.have != (E.kind == PLACE_NOW ? 256 : 164) || memcmp(sector, E.want, (size_t)E.have)) broken("formats.h makes other bytes of: %s", E.title);
    for (int i = E.have; i < 4096; i++) if (sector[i] != 0xFF) broken("the rest of the sector is not blank: %s", E.title);
    settings_t t = { .interval_s = s->interval, .shuffle = (uint8_t)s->shuffle, .battery_mark = (uint8_t)s->battery_mark, .daily_min = (uint16_t)s->daily_at,
                     .local = { .offset_min = (int16_t)s->zone, .offset_after_min = (int16_t)s->change[0].zone, .change_at = s->change[0].at } };
    for (int i = 0; i < 7; i++) t.local.more[i] = (tz_change_t){ .at = s->change[i + 1].at, .offset_min = (int16_t)s->change[i + 1].zone };
    snprintf(t.name, sizeof t.name, "%s", s->name);
    calm(); weaks = 0; forget(POWER_ON);
    if (E.kind == NOTE_OF) {
        memcpy(mac, E.n.mac, 6); snprintf(build, sizeof build, "%s", E.n.build);
        memcpy(chip[NOTE], sector, 4096);
        const note_t *g = note_get();
        if (!g || g->kind != E.n.kind || g->records != E.n.records || g->photos != E.n.photos || g->erasing != E.n.erasing || g->spare != E.n.spare || g->witness != E.n.witness ||
            g->witness_crc != E.n.witness_crc || g->settings_gen != E.n.settings_gen || memcmp(&g->settings, &t, sizeof t)) broken("the firmware reads something else in: %s", E.title);
        return;
    }
    // What the firmware reads there: in two places, or in the only one that counts. An entry without a seal says nothing
    if (E.r.crashes) snprintf(build, sizeof build, "%.16s", E.r.app);
    told = (view_t){ .s = t, .photos = (uint8_t)E.r.photos, .crashes = (uint8_t)E.r.crashes }; asks = 0;
    note_of(chip[NOTE], 1, 255, 255, 0, 1, &t);
    for (int i = 0; i < 3; i++) if (E.p.sole ? i == E.p.sole - 1 : i != 1) memcpy(chip[i], sector, 4096); else memset(chip[i], 0xFF, 4096);
    settings_init(); settings_allow(true);
    if (tell() != (E.kind == RECORD || E.p.sealed) || (settings_loaded() && settings_generation() < E.r.generation)) broken("the firmware does not know what is in: %s", E.title);
}
static void formats(void)
{
    FILE *f = fopen("formats.txt", "r");
    char l[1024], name[64], text[2][64];
    int seen = 0;
    bool area = false;
    where = at_nothing;
    assert(f);
    for (bool more = true; more;) {
        more = fgets(l, sizeof l, f);
        if (more) l[strcspn(l, "\n")] = 0;
        if (!more || !*l) { if (E.have && !area) { example(); seen++; } memset(&E, 0, sizeof E); area = false; continue; }
        char *v = strchr(l, ' ');
        if (v) *v++ = 0; else v = l + strlen(l);
        const uint32_t u = (uint32_t)strtoul(v, NULL, 10);
#define KEY(k, set) if (!strcmp(l, #k)) { set; }
        KEY(area, area = true) KEY(note, E.kind = NOTE_OF; snprintf(E.title, sizeof E.title, "%s", v)) KEY(settings, E.kind = RECORD; snprintf(E.title, sizeof E.title, "%s", v)) KEY(entry, E.kind = PLACE_NOW; snprintf(E.title, sizeof E.title, "%s", v))
        KEY(generation, E.r.generation = u) KEY(interval, E.s.interval = u) KEY(shuffle, E.s.shuffle = (int)u) KEY(battery_mark, E.s.battery_mark = (int)u) KEY(name, E.s.name = keep_text(name, v)) KEY(daily_at, E.s.daily_at = (int)u)
        KEY(zone, char *e; E.s.zone = (int)strtol(v, &e, 10); for (int i = 0; *e; i++) { E.s.change[i].at = (uint32_t)strtoul(e, &e, 10); E.s.change[i].zone = (int)strtol(e, &e, 10); })
        KEY(photos, E.r.photos = (int)u; E.n.photos = u) KEY(crashes, E.r.crashes = (int)u) KEY(list_from, E.r.list_from = u) KEY(app, E.r.app = keep_text(text[0], v)) KEY(kind, E.n.kind = (int)u) KEY(build, E.n.build = keep_text(text[1], v))
        KEY(mac, for (int i = 0; i < 6; i++) E.n.mac[i] = (uint8_t)strtoul(v + 3 * i, NULL, 16)) KEY(records, E.n.records = u) KEY(erasing, E.n.erasing = u) KEY(spare, E.n.spare = (int)u)
        KEY(witness, E.n.witness = (int)u) KEY(witness_crc, E.n.witness_crc = (uint32_t)strtoul(v, NULL, 16)) KEY(settings_gen, E.n.settings_gen = u) KEY(sole, E.p.sole = (int)u) KEY(sealed, E.p.sealed = (int)u)
        KEY(given, char *e = v; for (int i = 0; i < 3; i++) E.p.given[i] = (uint32_t)strtoul(e, &e, 10)) KEY(tries, char *e = v; for (int i = 0; i < 3; i++) E.p.tries[i] = (int)strtoul(e, &e, 10))
        KEY(mark, char *e = v; for (int i = 0; i < 2; i++) E.mark[i] = (uint32_t)strtoul(e, &e, 10))
        if (strcmp(l, "bytes") || area) continue;
        for (; *v; v += 2) { const char hex[3] = { v[0], v[1], 0 }; assert(E.have < 256); E.want[E.have++] = (uint8_t)strtoul(hex, NULL, 16); }
    }
    fclose(f);
    if (seen < 10) broken("only %d examples", seen);
}

// ---- examples: the last part of formats.txt is what this program has written itself, some entries and the three places in some moments. It is printed here, and settings.sh compares it with the file ----
static uint8_t page_now[256];                      // the last entry of a place, as it was at some moment
static void hex(const uint8_t *b, int n) { for (int i = 0; i < n; i++) printf("%s%02x%s", i % 32 ? "" : "bytes ", b[i], i % 32 == 31 ? "\n" : ""); }
static void entry_text(const char *title, const uint8_t *e)
{
    settings_t s;
    memcpy(&s, e + 32, sizeof s);
    printf("\nentry %s\ngeneration %u\nsole %u\ngiven %u %u %u\ntries %u %u %u\nsealed %d\n", title, word(e + 8), e[14], word(e + 16), word(e + 20), word(e + 24), e[28], e[29], e[30], !word(e + 252));
    printf("interval %u\nshuffle %u\nbattery_mark %u\nname%s%s\ndaily_at %u\nzone %d", s.interval_s, s.shuffle, s.battery_mark, *s.name ? " " : "", s.name, s.daily_min, s.local.offset_min);
    if (s.local.change_at) printf(" %u %d", s.local.change_at, s.local.offset_after_min);
    for (int i = 0; i < 7 && s.local.more[i].at; i++) printf(" %u %d", s.local.more[i].at, s.local.more[i].offset_min);
    printf("\nphotos %u\ncrashes %u\napp%s%.16s\nmark %u %u\nlist_from %u\n", e[136], e[137], e[140] ? " " : "", (const char *)e + 140, word(e + 160), word(e + 164), word(e + 168));
    hex(e, 256);
}
static void area_text(const char *title, uint32_t settled)
{
    printf("\narea %s\nsettled %u\n", title, settled);
    for (int s = 0; s < 3; s++) {
        int n = 15;
        while (n && !zeros_in(chip[s] + 256 * (n - 1))) n--;
        printf("sector %d\n", s); hex(chip[s], 256 * n);
        if (zeros_in(chip[s] + 3840)) printf("end %.16s\n", (const char *)chip[s] + 4080);
    }
}
static bool last_page(int s)                       // -> page_now. Is the last thing in this place an entry?
{
    for (int i = 14; i >= 0; i--) if (zeros_in(chip[s] + 256 * i)) { memcpy(page_now, chip[s] + 256 * i, 256); return is_entry(page_now); }
    return false;
}
static bool announces(void) { return last_page(0) && page_now[29] && !word(page_now + 252); }
static bool only_prepared(void) { return last_page(2) && word(page_now + 252) && last_page(1) && word(page_now + 252) && last_page(0) && word(page_now + 252); }
static bool alone_counts(void) { for (int s = 0; s < 2; s++) if (last_page(s) && page_now[14] == s + 1 && !word(page_now + 252)) return true; return false; }
// What is on the flash in the middle of this saving, or of a start (NULL)? The power fails after one change, after two, and so on, until it is what is looked for. false: that never comes, and now it is done.
// (POWER_ON: its memory must not know what comes later)
static bool in_between(const view_t *v, start_t how, bool (*is_it)(void))
{
    static uint8_t was[4][4096];
    memcpy(was, chip, sizeof was);
    for (int c = 1; c < 200; c++) {
        memcpy(chip, was, sizeof was);
        calm();
        if (v && !start(how)) broken("it ends");
        calm(); cut_change = c; cut_how = 3;
        const bool over = v ? chooses(v) : start(how);
        calm();
        if (is_it()) return true;
        if (over) return false;
    }
    broken("it never comes to its end");
}
static void examples(void)
{
    const fmt_settings_t usual_ones = FMT_USUAL;
    where = at_trial; as_now = true;
    puts("# From here on: the present format, and all of it written by the program itself (test_settings examples), but for the first area: that is what an installer writes. entry: one page of 256 bytes. Its seal is");
    puts("# blank if sealed is 0. area: the three places at some moment, each from its beginning, and `end`, the last 16 bytes of it. settled: the generation in force, 0 = nothing is settled");
    frame_of_old(1, 2, 0, 0);
    for (int s = 0; s < 3; s++) format_place(chip[s], s, &(fmt_record_t){ .generation = 1, .photos = 1, .settings = usual_ones });
    told = usual(PHOTOS_NONE_YET, 0); frame_with(1, 255, 255, 1, 0); record = ESP_OTA_IMG_VALID;
    area_text("after a first installation", 1);
    if (!start(POWER_ON) || !settings_photos_begun() || !settings_list_begins(1000001, false) || !settings_note_crashes(build, 3)) broken("nothing can be noted");
    asks = 0; told = view();
    view_t v = told;
    v.s = (settings_t){ .interval_s = 7200, .shuffle = 1, .name = "K\xC3\xBC" "che & Flur", .daily_min = 1439, .local = { .offset_min = -300, .change_at = 1772953200, .offset_after_min = -240, .more = { { 1793512800, -300 } } } };
    if (!chooses(&v) || !last_page(0)) broken("it is not saved");
    entry_text("a change of the owner", page_now);
    v = told; v.crashes = 0; ask(&v);              // (it starts by a reset now, and then the row of crashes is over)
    damage(1, 99);
    for (int i = 0; !in_between(NULL, RESTARTS, announces); i++) if (i == 6) broken("place 2 is not renewed");
    entry_text("place 2 was damaged: it is about to be erased", page_now);
    heals(2); last_page(0);
    entry_text("place 2 is there again", page_now);
    area_text("a frame in use, after place 2 was renewed", good(chip[0]));
    v = told; v.s = number(3).s;
    if (!in_between(&v, POWER_ON, only_prepared)) broken("there is no such moment");
    entry_text("only prepared: the power has failed before the first seal", page_now);
    area_text("the power has failed between the two steps of a saving", 0);
    if (!start(POWER_ON) || !settings_loaded()) broken("nobody knows the settings");
    ill[2].takes = ill[2].erases = 1;
    for (int n = 4; !in_between(NULL, POWER_ON, alone_counts); n++) { v = told; v.s = number(n).s; if (n == 40 || !chosen(&v)) broken("nothing says that it alone counts"); }
    entry_text("place 3 takes nothing any more, and one of the two others is about to be erased: so for a while only one counts", page_now);
    memset(ill, 0, sizeof ill);
    frame_of_old(1, 2, 1, 0);
    forget(RESTARTS); settings_init(); settings_allow(false);
    if (!settings_prove() || !last_page(2)) broken("a trial without any trouble does not prove the storage");
    entry_text("the first one after an update of 1.2 or 1.3. It is still on trial, in place 3", page_now);
}

// ---- bits: wrong bits in an entry or in a record of 1.4, and in the note ----
static int by_value(const void *a, const void *b) { const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return (x > y) - (x < y); }
static void wrong_bits(uint8_t *b, uint32_t x, uint32_t y) { b[x / 8] ^= (uint8_t)(1 << x % 8); if (y != x) b[y / 8] ^= (uint8_t)(1 << y % 8); }
static bool knows(void) { calm(); weaks = 0; forget(POWER_ON); settings_init(); settings_allow(true); return tell(); }
static void bits(void)
{
    uint8_t c[144], one[4096], note[4096];
    const view_t v = number(3);
    where = at_nothing;
    content_of(c, &v);
    copy_of(one, 5, c);
    note_of(note, 1, 255, 255, 0, 1, &v.s);
    const uint32_t len = as_now ? 180 : 164, last = as_now ? 4 * 256 : 0;              // the entry with its checksum, and where the last one is
    // What a wrong bit changes in the checksum is always the same, whatever else is there. So if every bit changes something, and no two of them the same, then no two can make up for each other: every
    // pair is noticed
    static uint32_t change[180 * 8];
    uint8_t none[176] = { 0 };
    for (uint32_t b = 0; b < 8 * len; b++) {
        if (b >= 8 * (len - 4)) { change[b] = 1u << (b - 8 * (len - 4)); continue; }
        none[b / 8] = (uint8_t)(1 << b % 8);
        change[b] = crc32_update(0, none, len - 4);
        none[b / 8] = 0;
        change[b] ^= crc32_update(0, none, len - 4);
    }
    qsort(change, 8 * len, sizeof *change, by_value);
    for (uint32_t b = 0; b < 8 * len; b++) if (!change[b] || (b && change[b] == change[b - 1])) broken("two wrong bits can make up for each other");
    for (uint32_t a = 0; a < 8 * len; a++) for (uint32_t k = 0; k < 4; k++) {          // and the firmware looks at it. k = 0: a single one
        const uint32_t b = k ? (a * 131 + 977 * k) % (8 * len) : a, odd = (a + k) % 3;
        told = v; asks = 0;
        // This copy and another one of the same: it must not count, or somebody would take it for the newest one. Next to two good ones it changes nothing
        for (int others = 1; others < 3; others++) {
            for (int s = 0; s < 3; s++) memcpy(chip[s], one, 4096);
            wrong_bits(chip[odd] + last, a, b);
            if (others == 1) memset(chip[(odd + 1) % 3], 0xFF, 4096);
            memcpy(chip[NOTE], note, 4096);
            if (knows() != (others == 2)) broken("bits %u and %u are wrong: %s", a, b, others == 2 ? "the settings are not known, with two good copies" : "the copy still counts");
        }
        // All three have the same wrong bits: then nobody knows the settings
        for (int s = 0; s < 3; s++) { memcpy(chip[s], one, 4096); wrong_bits(chip[s] + last, a, b); }
        if (knows()) broken("bits %u and %u are wrong in all three copies, and something is in force", a, b);
        if (a >= 164 * 8 || b >= 164 * 8) continue;
        wrong_bits(chip[NOTE], a, b);
        forget(POWER_ON);
        if (note_get()) broken("bits %u and %u are wrong, and the note still counts", a, b);
    }
    // The seal is a zero, and up to eight wrong bits in it change nothing: the entry counts, and with a second one that is as it should be the settings are known
    for (uint32_t a = 0; as_now && a < 32; a++) for (uint32_t b = a; b < 32; b++) {
        for (int s = 0; s < 3; s++) memcpy(chip[s], one, 4096);
        wrong_bits(chip[a % 3] + last + 252, a, b);
        memset(chip[(a + 1 + b % 2) % 3], 0xFF, 4096);
        memcpy(chip[NOTE], note, 4096);
        told = v; asks = 0;
        if (!knows() || sound() < 2) broken("bits %u and %u of a seal are wrong, and that costs the settings", a, b);
    }
}

// ---- note: a version on trial without its own note, or with one that does not fit, goes back and has touched nothing. Later the note is no longer needed ----
static void goes_back(const char *why_not)
{
    snprintf(at_what, sizeof at_what, "%s", why_not);
    if (start(RESTARTS) || end != WENT_BACK) broken("it is kept");
    if (memcmp(before, chip, sizeof chip)) broken("it has written something");
}
static void notes(void)
{
    static const struct { int spare, witness; const char *text; } PLACES[] = {
        { 1, 1, "the witness is the spare sector" }, { 3, 1, "no such spare sector" }, { 0, 3, "no such witness" }, { 255, 1, "no spare sector" }, { 0, 255, "no witness" } };
    uint8_t c[144];
    where = at_trial;
    for (size_t i = 0; i < sizeof PLACES / sizeof *PLACES; i++) { frame_of_old(1, 2, 0, 0); frame_with(2, PLACES[i].spare, PLACES[i].witness, 0, 0); goes_back(PLACES[i].text); }
    for (int other = 1; other < 4; other++) { frame_of_old(1, 2, 0, 0); frame_with(2, S, W, 0, other); goes_back("the note is for another frame or another program"); }
    for (int kind = 0; kind < 4; kind++) if (kind != 2) { frame_of_old(1, 2, 0, 0); frame_with(kind, S, W, 0, 0); goes_back("an old format, and it is no update"); }
    frame_of_old(1, 2, 0, 0); memset(chip[W], 0xFF, 4096); frame_with(2, S, W, 0, 0); goes_back("the witness is blank");
    frame_of_old(1, 2, 0, 0); memcpy(chip[W], "PAST", 4); frame_with(2, S, W, 0, 0); goes_back("the witness did not count any more for the version before either");
    frame_of_old(1, 2, 0, 0); { const view_t v = number(7); content_of(c, &v); copy_of(chip[W], 9, c); } frame_with(2, S, W, 0, 0); goes_back("the witness is a copy of ours");
    frame_of_old(1, 2, 0, 0); chip[W][3000] ^= 1; memcpy(before, chip, sizeof chip); goes_back("the witness is not what the note says");
    frame_of_old(1, 2, 0, 0); memset(chip[NOTE], 0xFF, 4096); memcpy(before, chip, sizeof chip); goes_back("there is no note");
    frame_of_old(1, 2, 0, 0); told.s.interval_s = 5; frame_with(2, S, W, 0, 0); goes_back("nobody can have chosen that");
    frame_of_old(1, 2, 0, 0); told.s.name[3] = 7; frame_with(2, S, W, 0, 0); goes_back("nobody can have chosen that name");
    frame_of_old(1, 2, 0, 0); told.s.local.more[2].at = 5; frame_with(2, S, W, 0, 0); goes_back("clock changes that are not in order");
    present(PHOTOS_IN_USE, 5); frame_with(2, 255, 255, 0, 0); goes_back("the note does not say which generation the settings have");
    present(PHOTOS_IN_USE, 5); frame_with(2, 255, 255, 6, 0); goes_back("the version before had newer settings");
    present(PHOTOS_IN_USE, 5); damage(1, 20); memset(chip[2], 0xFF, 4096); frame_with(2, 255, 255, 5, 0); goes_back("only one copy is left");
    // what fits is kept: a first installation, and an update, also when the settings are newer than the note
    for (int i = 0; i < 3; i++) {
        present(i ? PHOTOS_IN_USE : PHOTOS_NONE_YET, 5); frame_with(i ? 2 : 1, 255, 255, i == 2 ? 3 : 5, 0);
        snprintf(at_what, sizeof at_what, "everything fits (%d)", i);
        if (!start(RESTARTS) || !settings_loaded() || settings_generation() < 5) broken("it is not kept");
        if (!i && (settings_photos() != PHOTOS_NONE_YET || !settings_photos_begun() || settings_photos() != PHOTOS_IN_USE)) broken("the beginning of the photo list is not noted");
        if (!i) { told.photos = PHOTOS_IN_USE; if (!start(RESTARTS) || settings_photos() != PHOTOS_IN_USE || !settings_photos_begun()) broken("the photo list is forgotten"); }
    }
    // The note turns bad later. Nobody needs it any more once the version is confirmed: what a trial leaves says itself that it is enough
    for (int early = 0; early < 2; early++) {
        frame_of_old(1, 2, 0, 0);
        snprintf(at_what, sizeof at_what, "the note is lost %s", early ? "before the second copy is written" : "later");
        if (early) { const view_t v = told; content_of(c, &v); marked(c, word(chip[NOTE] + 160), 0); first_of(S, 1, c); record = ESP_OTA_IMG_VALID; }
        else if (!start(RESTARTS)) broken("it is not kept");
        memcpy(before, chip, sizeof chip);
        memset(chip[NOTE], 0xFF, 4096);
        for (int i = 0; i < 3; i++) if (!start(!i ? POWER_ON : i == 1 ? WAKES : RESTARTS) || !settings_loaded()) broken("the settings are gone with it");
        memcpy(chip[NOTE], before[NOTE], 4096);
        if (!start(RESTARTS) || !settings_loaded()) broken("the note is back, and the settings are not");
        heals(3);
    }
}

// ---- floor: what a version was confirmed with is the least that it ever has. After the confirmation it does not look at the number in the note any more (settings.c, sensible), so that has to
// follow from the places. From every frame that has just been confirmed: an update of 1.2.0 or 1.3.0, on what the real code of these versions has left in the three sectors (old_settings.txt),
// so that their entry is still in one of them, next to it the first entry of ours, and in the third one what was there before, or the first entry of an earlier trial; or three places in order, or one of
// them odd. Then it starts in any trouble, and once more: some places cannot be read, or look blank, or take nothing, and at the same time the power fails at any write or erase of this start or of the
// first two savings. A place is damaged at any time in between. Then all of them answer again together ----
typedef struct {
    int chip[3];                                   // the number in S4
    struct { int s, bit; } weak[4];
    uint32_t gen;                                  // the generation that the frame has said last
    uint8_t weaks, hurt, least, chosen;            // of the choices 0, 1, 2 of the owner: what the frame has said last, and what they have asked for last
} day_t;
enum { DAYS = 300000, S4S = 60000 };
static struct { day_t is; int from, depth; char how[sizeof at_what]; } *D;
static uint8_t (*S4)[4096];                        // every content that a sector has had
static int days, *day_at, s4s, *s4_at, today;
static long floors;
static day_t now;
static void at_floor(void)
{
    printf("  %s\n", at_what);
    for (int i = today; i >= 0; i = D[i].from) printf("  before that: %s\n", D[i].how);
    sectors();
}
static void not_older(void)
{
    if (!settings_loaded()) return;
    int n = -1;
    for (int i = 0; i <= now.chosen; i++) { const view_t v = number(20 + i); if (!memcmp(&v.s, &g_settings, sizeof v.s)) n = i; }
    if (n < 0) broken("\"%s\" is in force, and nobody has chosen that since the confirmation", g_settings.name);
    if (n < now.least) broken("choice %d was in force already, and now it is choice %d", now.least, n);
    if (settings_generation() < now.gen) broken("generation %u was in force already, and now it is %u", now.gen, settings_generation());
    now.least = (uint8_t)n;
    now.gen = settings_generation();
}
static int s4(const uint8_t *b)
{
    uint32_t h = crc32_update(0, b, 4096) % (4 * S4S);
    for (; s4_at[h]; h = (h + 1) % (4 * S4S)) if (!memcmp(S4[s4_at[h] - 1], b, 4096)) return s4_at[h] - 1;
    assert(s4s < S4S);
    memcpy(S4[s4s], b, 4096);
    s4_at[h] = ++s4s;
    return s4s - 1;
}
static void next_day(int depth)
{
    calm();
    for (int s = 0; s < 3; s++) if (!days || memcmp(chip[s], S4[now.chip[s]], 4096)) now.chip[s] = s4(chip[s]);
    memset(now.weak, 0, sizeof now.weak);
    assert(weaks <= 4);
    now.weaks = (uint8_t)weaks;
    for (int i = 0; i < weaks; i++) { now.weak[i].s = weak[i].s; now.weak[i].bit = weak[i].bit; }
    uint32_t h = crc32_update(0, &now, sizeof now) % (4 * DAYS);
    for (; day_at[h]; h = (h + 1) % (4 * DAYS)) if (!memcmp(&D[day_at[h] - 1].is, &now, sizeof now)) return;
    if (days == DAYS) broken("more than %d of them", DAYS);
    D[days].is = now; D[days].from = today; D[days].depth = depth;
    snprintf(D[days].how, sizeof D->how, "%s", at_what);
    day_at[h] = ++days;
}
static void this_day(void)                         // what is there as it was
{
    now = D[today].is;
    for (int s = 0; s < 3; s++) memcpy(chip[s], S4[now.chip[s]], 4096);
    weaks = now.weaks;
    for (int i = 0; i < weaks; i++) { weak[i].s = now.weak[i].s; weak[i].bit = now.weak[i].bit; }
    calm();
    floors++;
}
static void first_days(void)                       // a start of the confirmed version; the owner chooses something, and something else
{
    forget(POWER_ON);
    if (setjmp(out)) return;
    settings_init();
    settings_allow(true);
    not_older();
    while (now.chosen < 2) {
        if (!settings_loaded()) { settings_retry(); not_older(); }
        now.chosen++;
        if (!settings_loaded()) continue;
        g_settings = number(20 + now.chosen).s;
        const bool ok = settings_save();
        not_older();
        if (ok && now.least != now.chosen) broken("choice %d is said to be saved, and choice %d is in force", now.chosen, now.least);
    }
}
static void floor_from(void)                       // what is there now has just been confirmed, with choice 0
{
    static const struct { int what, how, where; } WAY[31] = { { 0, 0, 0 }, { 7, 0, 7 }, { 7, 1, 7 }, { READS, 0, 1 }, { READS, 0, 2 }, { READS, 0, 3 }, { READS, 0, 4 }, { READS, 0, 5 }, { READS, 0, 6 }, { READS, 0, 7 },
        { READS, 1, 1 }, { READS, 1, 2 }, { READS, 1, 3 }, { READS, 1, 4 }, { READS, 1, 5 }, { READS, 1, 6 }, { READS, 1, 7 }, { 6, 0, 1 }, { 6, 0, 2 }, { 6, 0, 3 }, { 6, 0, 4 }, { 6, 0, 5 }, { 6, 0, 6 }, { 6, 0, 7 },
        { 6, 1, 1 }, { 6, 1, 2 }, { 6, 1, 3 }, { 6, 1, 4 }, { 6, 1, 5 }, { 6, 1, 6 }, { 6, 1, 7 } };
    const char *most = getenv("MOST");
    record = ESP_OTA_IMG_VALID;
    memcpy(before, chip, sizeof chip);
    memset(&now, 0, sizeof now); now.gen = settings_generation();
    days = s4s = 0; today = -1;
    memset(day_at, 0, 4 * DAYS * sizeof *day_at); memset(s4_at, 0, 4 * S4S * sizeof *s4_at);
    next_day(0);
    for (today = 0; today < days && !(most && today >= atoi(most)); today++) {
        const int depth = D[today].depth, hurt = D[today].is.hurt;
        const bool trouble = depth < 2 && (!depth || !hurt), all = !depth || getenv("ALL");              // all: sectors in trouble and a power cut in one start
        for (int m = 0; m < (trouble ? 31 : 1); m++) for (int mood_now = 0; mood_now < (D[today].is.weaks ? 2 : 1); mood_now++) {
            long n = 0;
            for (long at = 0; at <= n; at++) for (int h = 0; h < (at ? 4 : 1); h++) {
                this_day();
                if (m) { wrong.from = 1; wrong.to = 1 << 30; wrong.what = WAY[m].what; wrong.how = WAY[m].how; wrong.where = WAY[m].where; }
                cut_change = at; cut_how = h; mood = mood_now;
                snprintf(at_what, sizeof at_what, "a start, accesses of kind %d in sectors %d go wrong (%d), mood %d, power cut at change %ld (%d)", WAY[m].what, WAY[m].where, WAY[m].how, mood_now, at, h);
                first_days();
                if (!at && trouble && (all || !m)) n = changes;
                next_day(depth + 1);
            }
        }
        for (int i = 0; !hurt && i < 9; i++) {     // something from outside damages a sector
            this_day();
            now.hurt = 1;
            if (i / 3 == 0) memset(chip[i % 3], 0xFF, 4096);
            if (i / 3 == 1) memset(chip[i % 3], 0x31, 4096);
            if (i / 3 == 2) for (int b = 163 * 8; b >= 0; b--) if (!(chip[i % 3][b / 8] >> b % 8 & 1)) { weaken(i % 3, b); break; }
            snprintf(at_what, sizeof at_what, "sector %d is damaged (%d)", i % 3, i / 3);
            next_day(depth);
        }
    }
    if (getenv("SHOW")) printf("%s: %d states, %ld starts\n", D[0].how, days, floors), fflush(stdout);
}
static void on_trial_with(int spare, int n, uint32_t records, int hidden)        // an update of the older version that has chosen number n, up to the proof. `hidden` looks blank meanwhile
{
    const view_t v = number(n);
    fmt_note_t note = { .kind = 2, .build = build, .records = records, .photos = 5, .spare = spare, .witness = W, .witness_crc = crc32_update(0, chip[W], 4096), .settings = fmt_of(&v.s) };
    memcpy(note.mac, mac, 6);
    format_note(chip[NOTE], &note);
    record = ESP_OTA_IMG_PENDING_VERIFY;
    calm(); forget(POWER_ON);
    if (hidden >= 0) { wrong.from = 1; wrong.to = 1 << 30; wrong.what = READS; wrong.how = 1; wrong.where = 1 << hidden; }
    settings_init(); settings_allow(false);
    if (!settings_prove() || memcmp(&g_settings, &v.s, sizeof v.s)) broken("a trial without any trouble does not prove the storage");
    calm();
}
static void floor_from_older(const uint8_t area[3][4096], int spares, const char *name)          // the real settings area of a frame. spares: the sectors that this version can do without (a bit for each)
{
    for (int s = 0; s < 3; s++) if (spares >> s & 1) for (int third = 0; third < 5; third++) {
        S = s; X = 3 - W - s;
        if (third && !(spares >> X & 1)) continue;
        calm(); weaks = 0;
        memcpy(chip, area, 3 * 4096);
        // Two earlier trials (4: only one), with older settings, have left a copy there. Since then the list of photos has changed (1, 2), or not (3, 4). And the last trial has not seen it (2, 4)
        if (third) on_trial_with(X, 9, 77, -1);
        if (third && third < 4) on_trial_with(X, 8, 77, -1);
        on_trial_with(S, 20, third > 2 ? 77 : 79, third == 2 || third == 4 ? X : -1);
        snprintf(at_what, sizeof at_what, "%s; witness %d, first copy %d, in the third sector %s", name, W, S, (const char *[]){ "what it has left", "an older copy", "an older copy, not seen", "the copy of the trial before",
                 "the copy of the trial before, not seen" }[third]);
        floor_from();
    }
}
static void lowest(void)
{
    static uint8_t area[3][4096];
    const int only = getenv("FRAME") ? atoi(getenv("FRAME")) : -1;          // one of the frames
    int frames = 0, spares = 0, s = 0, at = 0;
    char l[1024], name[60] = "";
    FILE *f = fopen("old_settings.txt", "r");
    where = at_floor;
    D = calloc(DAYS, sizeof *D); day_at = calloc(4 * DAYS, sizeof *day_at); S4 = calloc(S4S, sizeof *S4); s4_at = calloc(4 * S4S, sizeof *s4_at);
    assert(f && D && day_at && S4 && s4_at);
    for (bool more = true; more;) {
        more = fgets(l, sizeof l, f);
        l[strcspn(l, "\n")] = 0;
        const char *v = strchr(l, ' ');
        if ((!more || !strncmp(l, "area ", 5)) && *name) { if (only < 0 || only == frames) floor_from_older(area, spares, name); frames++; }
        if (!more || !v) continue;
        if (!strncmp(l, "area ", 5)) { snprintf(name, sizeof name, "%s", v + 1); memset(area, 0xFF, sizeof area); spares = 0; }
        if (!strncmp(l, "spare ", 6)) for (; *v; v++) if (*v != ' ') spares |= 1 << (*v - '0');
        if (!strncmp(l, "witness ", 8)) W = atoi(v);
        if (!strncmp(l, "sector ", 7)) { s = atoi(v); at = 0; }
        if (!strncmp(l, "bytes ", 6)) for (v++; *v; v += 2) { const char hex[3] = { v[0], v[1], 0 }; assert(at < 4096); area[s][at++] = (uint8_t)strtoul(hex, NULL, 16); }
    }
    fclose(f);
    if (frames < 10) broken("only %d frames in old_settings.txt", frames);
    for (int odd = 0; odd < 5; odd++) for (s = 0; s < (odd ? 3 : 1); s++, frames++) if (only < 0 || only == frames) {
        uint8_t c[144];
        view_t v = number(9);
        present(PHOTOS_IN_USE, 5);
        W = 3; S = s;
        told = number(20);
        content_of(c, &told);
        for (int i = 0; i < 3; i++) copy_of(chip[i], 5, c);
        content_of(c, &v);
        if (odd == 1) copy_of(chip[s], 4, c);
        if (odd == 2) memset(chip[s] + 4, 0, 160);
        if (odd == 3) memset(chip[s], 0xFF, 4096);
        if (odd == 4) copy_of(chip[s], 5, c), damage(s, 30);
        frame_with(2, 255, 255, 5, 0);
        calm(); forget(POWER_ON); settings_init(); settings_allow(false);
        now.gen = 5;
        if (!settings_loaded() && odd != 3 && odd != 4) broken("the settings are not known while it is on trial");
        snprintf(at_what, sizeof at_what, "three copies, sector %d is %s", s, (const char *[]){ "as the others", "an older one", "put aside", "blank", "damaged" }[odd]);
        floor_from();
    }
    printf("%ld starts of versions that were confirmed just before: never an older choice, or a lower generation\n", floors);
}

// ---- ends: what a frame can come to after a lot of trouble, drawn page by page. In each of these something had once stayed as it was for good: nobody knew the settings, or nothing could be saved any more, or a
// place was never taken in again. They were found by the random lives of model/model.c ----
// A page: 20=1 is the entry 20 with the owner's choice number 1; *2: the word of place 2 alone is enough; ^2: it gives up place 2, whose renewal begins with it; ': not sealed. ~5: older entries up to page 5.
// Then . blank, 0 zeros, X a wrong bit in a sealed entry
static void drawn(int s, const char *t)
{
    uint8_t c[144];
    int page = 0;
    memset(chip[s], 0xFF, 4096);
    text_in(chip[s], s);
    for (; *t; t += strcspn(t, " "), t += strspn(t, " ")) {
        const bool wrong_bit = *t == 'X';
        char *rest = "";
        if (*t == '~') {
            for (const int n = atoi(t + 1); page < n; page++) { const view_t v = number(600 + page); content_of(c, &v); format_entry(chip[s] + 256 * page, 1 + (uint32_t)page, &(fmt_places_t){ .sealed = 1 }, c); }
            continue;
        }
        uint8_t *const e = chip[s] + 256 * page++;
        assert(page <= 15);
        if (*t == '.') continue;
        if (*t == '0') { memset(e, 0, 256); continue; }
        const uint32_t gen = wrong_bit ? 7 : (uint32_t)strtoul(t, &rest, 10);
        const view_t v = number(wrong_bit ? 599 : (int)strtoul(rest + 1, &rest, 10));
        fmt_places_t to = { .sealed = 1 };
        content_of(c, &v);
        if (*rest == '*') { to.sole = rest[1] - '0' + 1; rest += 2; }
        if (*rest == '^') { to.given[rest[1] - '0'] = gen; to.tries[rest[1] - '0'] = 1; rest += 2; }
        if (*rest == '\'') to.sealed = 0;
        format_entry(e, gen, &to, c);
        if (wrong_bit) e[60] ^= 4;
    }
}
static const char *title;
static void at_ends(void) { printf("  %s\n", title); sectors(); }
static void ends(void)
{
    enum { ALL_ANSWER, SILENT = 1, UNDECIDED, TAKES_NOTHING };     // what is wrong with place 2, for good; else all is well
    // The settings are known after so many starts at most, and all places in order after so many. 0: that never comes, one does not answer. told: the frame has had its power all the time, and this generation is what it has told last
    static const struct { const char *title, *place[3]; int two, first, order, told; } CASE[] = {
        { "prepared once more with the same content, to be enough on the place that does not answer", { "~5 20=1", "~5 20=1 21=1*2'", "" }, SILENT, 1, 0, 0 },
        { "the same, and one of the two others is full", { "~14 20=1", "~5 20=1 21=1*2'", "" }, SILENT, 1, 0, 0 },
        { "a full place, and another choice lies prepared in the one that is out of order", { "~14 20=1", "~5 20=1", "~14 21=2'" }, ALL_ANSWER, 1, 3, 0 },
        { "two full places, and another choice lies prepared in the one that is out of order", { "~14 20=1", "~14 20=1", "~14 21=2'" }, ALL_ANSWER, 1, 3, 0 },
        { "only one counts, one does not answer, and in the third one another choice lies prepared, on its last page", { "~8 20=1*0", "~14 21=2'", "" }, SILENT, 1, 0, 0 },
        { "all three are full, each shows something else, and the latest one has lost something", { "~14 18=3", "~14 19=4", "~12 20=1 X X" }, ALL_ANSWER, 1, 12, 0 },
        { "two are full, and only one of them shows it; the third one was left undecided by an erase", { "~14 20=1", "~14 19=4", "" }, UNDECIDED, 10, 12, 0 },
        { "a page is missing before the last entry, in all three", { "~3 . 20=1", ". ~6 . . 20=1", "~2 . X 20=1" }, ALL_ANSWER, 1, 1, 0 },
        // The number was worked out twice from the same places: one of them did not answer, and the supply failed in between
        { "the same settings with the same number, and each of two places says that it alone is enough", { "~5 20=1 21=1*0", "~5 20=1 21=1*1", "~5 20=1" }, ALL_ANSWER, 1, 3, 0 },
        { "the same settings with the same number, given up is another place in each", { "~5 20=1 21=1^2", "~5 20=1 21=1*1", "~5 0" }, ALL_ANSWER, 1, 5, 0 },
        { "the same settings with the same number: one place names another one as enough, and the two others agree", { "~5 20=1*2", "~5 20=1", "~5 20=1" }, ALL_ANSWER, 1, 3, 0 },
        { "the same, and only one of the two others is there", { "~5 20=1*2", "~5 20=1", "~5 0" }, ALL_ANSWER, 1, 5, 0 },
        { "the same settings with the same number: one place says that it alone is enough, and the two others agree", { "~5 20=1*0", "~5 20=1", "~5 20=1" }, ALL_ANSWER, 1, 3, 0 },
        // From here on only the memory of the frame knows it
        { "one place has just been given up, that is written down on one place only, and the third one takes nothing", { "~5 20=1 21=1^1", "~14 20=1", "" }, TAKES_NOTHING, 1, 0, 20 },
        { "two of the three have lost everything", { "~5 20=1", "", "" }, ALL_ANSWER, 1, 5, 20 },
        { "two of the three have lost what is in force", { "~5 20=1", "~4 X", "~4 X" }, ALL_ANSWER, 1, 5, 20 },
        { "something newer was sealed, and is about to be erased. It has never been told", { "~5 20=1", "~5 0 21=2", "~5 X" }, ALL_ANSWER, 1, 5, 20 },
    };
    long n = 0;
    where = at_ends;
    for (size_t i = 0; i < sizeof CASE / sizeof *CASE; i++) for (int turn = 0; turn < 3; turn++) for (int how = 0; how < 3; how++, n++) {
        title = CASE[i].title;
        present(PHOTOS_IN_USE, 5); told = number(1); asks = 0;
        memset(ill, 0, sizeof ill); memset(fog, 0, sizeof fog); memset(foggy, 0, sizeof foggy); memset(wear, 0, sizeof wear);
        frame_with(1, 255, 255, 1, 0);
        record = ESP_OTA_IMG_VALID;
        // The same with the places in another order
        for (int p = 0; p < 3; p++) {
            char t[64];
            snprintf(t, sizeof t, "%s", CASE[i].place[p]);
            char *const sole = strchr(t, '*');
            if (sole) sole[1] = (char)('0' + (sole[1] - '0' + turn) % 3);
            drawn((p + turn) % 3, t);
        }
        const int two = (2 + turn) % 3;
        if (CASE[i].told) {                        // first it is there on all three places, and told; then the frame finds this
            uint8_t now[3][4096];
            memcpy(now, chip, sizeof now);
            for (int p = 0; p < 3; p++) drawn(p, "~5 20=1");
            if (!start(POWER_ON) || !settings_loaded() || settings_generation() != (uint32_t)CASE[i].told) broken("it does not know what it has told last");
            memcpy(chip, now, sizeof now);
        }
        memcpy(before, chip, sizeof before);
        if (CASE[i].two == SILENT) ill[two].shows = 1, ill[two].pages = 0xFFFF;
        if (CASE[i].two == TAKES_NOTHING) ill[two].takes = ill[two].erases = 1, ill[two].pages = 0xFFFF;
        if (CASE[i].two == UNDECIDED) undecide(two, 0, 4096);
        int k = 0;
        do if (!start(k || CASE[i].told ? how == 1 ? WAKES : RESTARTS : POWER_ON)) broken("start %d: it ends", k); while (!settings_loaded() && ++k < CASE[i].first);
        if (!settings_loaded()) broken("after %d starts the settings are not known", CASE[i].first);
        for (int m = 0; m < 4; m++) { const view_t v = number(20 + m); if (!chosen(&v)) broken("change %d after that is refused", m); }
        for (k = 0; CASE[i].order && sound() < 3; k++) if (k == CASE[i].order) broken("after %d starts not all places are in order", k); else if (!start(how == 1 ? WAKES : RESTARTS) || !settings_loaded()) broken("start %d: the settings are not known", k);
        if (CASE[i].two == SILENT && !untouched(two)) broken("the place that does not answer was touched");
    }
    memset(ill, 0, sizeof ill);
    // Only one counts, and it has one page left. That one takes an entry, but reads as blank. So the place seems to take nothing, and may show an older state of itself: then the other one is not erased, though that was announced.
    // (If the supply failed right then nobody would know the settings any more: watch.h sees that)
    title = "only one counts, and its last page takes an entry, but reads as blank";
    for (int turn = 0; turn < 3; turn++) for (int how = 0; how < 3; how++, n++) {
        const int O = turn, V = (turn + 1) % 3, third = (turn + 2) % 3;
        char t[64];
        present(PHOTOS_IN_USE, 5); told = number(1); asks = 0;
        frame_with(1, 255, 255, 1, 0);
        record = ESP_OTA_IMG_VALID;
        snprintf(t, sizeof t, "~13 20=1*%d^%d", O, V);
        drawn(O, t); drawn(V, "~5 19=1"); drawn(third, "~5 X");
        ill[O].shows = 2; ill[O].pages = 1 << 14;
        memset(wear, 0, sizeof wear);
        for (int k = 0; k < 5; k++) if (!start(k ? how == 1 ? WAKES : RESTARTS : POWER_ON) || !settings_loaded()) broken("start %d: the settings are not known", k); else if (wear[0] + wear[1] + wear[2]) broken("start %d: a place is erased", k);
        memset(ill, 0, sizeof ill);                // it can be read again
        int k = 0;
        while (!start(how == 1 ? WAKES : RESTARTS) || !settings_loaded()) if (++k == 8) broken("8 starts after it can be read again nobody knows the settings");
        for (int m = 0; m < 4; m++) { const view_t v = number(20 + m); if (!chosen(&v)) broken("change %d after that is refused", m); }
    }
    // The settings were told; then two places cannot be read for a while, and the third one is full. Only the memory knows now that they are right, and that cannot be written down. So nobody knows them, but no byte of the two others
    // changes; and when they can be read again everything is as it was, whether the supply has failed or not
    title = "the only place that can be read is full, and the two others cannot be read for a while";
    for (int turn = 0; turn < 3; turn++) for (int kind = 1; kind < 8; kind++) for (int how = 0; how < 3; how++, n++) {
        if (kind == 5) continue;                   // (some wrong bits, others each time: then a good reading comes now and then)
        present(PHOTOS_IN_USE, 5); told = number(1); asks = 0;
        frame_with(1, 255, 255, 1, 0);
        record = ESP_OTA_IMG_VALID;
        for (int p = 0; p < 3; p++) drawn(p, "~5 20=1");
        if (!start(POWER_ON) || !settings_loaded() || settings_generation() != 20) broken("it does not know what it has told last");
        drawn(turn, "~14 20=1");
        memcpy(before, chip, sizeof chip);
        ill[(turn + 1) % 3].pages = ill[(turn + 2) % 3].pages = 0xFFFF;
        ill[(turn + 1) % 3].shows = ill[(turn + 2) % 3].shows = (uint8_t)kind;
        for (int k = 0; k < 12; k++) if (!start(how == 1 ? WAKES : RESTARTS)) broken("start %d: it ends", k); else for (int p = 0; p < 3; p++) if (p != turn && !untouched(p)) broken("start %d: place %d can only not be read (%d), and it has changed", k, p, kind);
        memset(ill, 0, sizeof ill);
        if (!start(how == 1 ? WAKES : how == 2 ? POWER_ON : RESTARTS) || !settings_loaded()) broken("they can be read again (%d), and nobody knows the settings", kind);
        for (int m = 0; m < 4; m++) { const view_t v = number(20 + m); if (!chosen(&v)) broken("change %d after that is refused", m); }
    }
    printf("%ld frames\n", n);
}

// ---- undecided: an erase that was cut off can leave cells that say now this, now that, whatever is written, and one more on top of it leaves more of them. If there are some in the last page, the one where a place shows that
// it can be read, it cannot show that any more. Such a place comes back all the same: after 64 starts if nobody had written down that it would be erased ----
static void undecided(void)
{
    long least = 1000, most[5] = { 0 }, sum[5] = { 0 }, n[5] = { 0 }, tries = 0;
    where = at_trial;
    for (int s = 0; s < 3; s++) for (int kind = 0; kind < 606; kind++) {
        const int times = kind < 6 ? 0 : 1 + (kind - 6) % 4;           // so many erases that were cut off, one after the other. 0: drawn
        if (times && skipped()) continue;
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
        record = ESP_OTA_IMG_VALID; soft = kind < 6; memset(wear, 0, sizeof wear); dice_ = 1 + (uint32_t)(3 * kind + s);
        snprintf(at_what, sizeof at_what, "place %d, undecided in this way: %d", s, kind);
        // All of it had been written over with zeros before. It is undecided everywhere; or there are cells of both kinds, or it is blank, and only the last page is undecided; or that has one such cell, in its last word
        for (int i = 0; i < 3840; i++) chip[s][i] = !kind || times ? 0 : kind == 2 ? 0xFF : (uint8_t)(dice(256) & dice(256));
        if (times) for (int k = 0; k < times; k++) half_erase_too(s);
        else if (kind < 3) undecide(s, kind ? 3840 : 0, kind ? 256 : 4096);
        else { text_in(chip[s], s); weaken(s, 8 * 4093 + kind); mood = (int[]){ 6, 3, 2 }[kind - 3]; }
        int k = 0;
        for (const int m = mood; sound() < 3; k++) {
            if (k == 100) broken("after %d starts it is still out of order", k);
            mood = m;
            if (!start(!k ? POWER_ON : k % 3 ? WAKES : RESTARTS) || !settings_loaded()) broken("start %d: the settings are not known", k);
            if (k % 5 || times) continue;
            const view_t v = number(10 + k);
            if (!chosen(&v)) broken("start %d: a change is refused", k);
        }
        if (kind < 3 && k < least) least = k;
        if (k > most[times]) most[times] = k;
        sum[times] += k; n[times]++; tries += wear[s] - 1;
        if (wear[s] > 4) broken("it is erased %ld times", wear[s]);
    }
    soft = false;
    // The power failed at the very beginning of an erase: the first page is zeros, but for a cell or two that are read differently each time, and all the rest is still there. That is no place in order, and it is renewed at once: one
    // day these cells say 0 for good, and then nothing in it counts any more
    for (int s = 0; s < 3; s++) for (int kind = 0; kind < 12; kind++) {
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
        record = ESP_OTA_IMG_VALID; memset(wear, 0, sizeof wear); weaks = 0; calm();
        snprintf(at_what, sizeof at_what, "place %d, an erase that had just begun: %d", s, kind);
        for (int p = 0; p < 3; p++) drawn(p, p == s ? "0 ~5 20=1" : "~5 20=1");
        weaken(s, kind & 1 ? 1900 : 300); if (kind & 2) weaken(s, 1200);
        mood = (int[]){ 2, 3, 6 }[kind / 4];
        if (!start(POWER_ON) || !settings_loaded()) broken("the settings are not known");
        if (!wear[s]) broken("nobody has noticed that its first page is zeros");
    }
    printf("%ld frames; the place is in order again after %ld to %ld starts\n", n[0], least, most[0]);
    for (int k = 1; k < 5; k++) if (n[k]) printf("%ld frames with a place where %d erases were cut off, one on top of the other: in order again after %.1f starts, at most %ld\n", n[k], k, (double)sum[k] / (double)n[k], most[k]);
    printf("%ld erases more than one for each frame\n", tries);
}

// ---- blind: a place that only cannot be read is left as it is, for as long as that lasts, and takes part again as soon as it can be read. Meanwhile everything is saved by the two others ----
// Its reading fails in any way of simcfg.h: always (ill), or in each access (wrong); 8: so many of 100000 bits are wrong, others each time; 9: one bit of each byte sticks
static const struct { uint8_t shows; uint16_t much; bool each; } BLIND[] = { { 1, 0, 0 }, { 2, 0, 0 }, { 3, 0, 0 }, { 4, 0, 0 }, { 5, 0, 0 }, { 6, 0, 0 }, { 7, 0, 0 }, { 8, 200, 0 }, { 8, 1000, 0 }, { 8, 5000, 0 }, { 8, 10000, 0 }, { 8, 15000, 0 },
    { 8, 20000, 0 }, { 8, 30000, 0 }, { 9, 0, 0 }, { 9, 1, 0 }, { 9, 2, 0 }, { 9, 3, 0 }, { 9, 4, 0 }, { 9, 5, 0 }, { 9, 6, 0 }, { 9, 7, 0 }, { 9, 8, 0 }, { 9, 9, 0 }, { 9, 10, 0 }, { 9, 11, 0 }, { 9, 12, 0 }, { 9, 13, 0 }, { 9, 14, 0 }, { 9, 15, 0 },
    { 0, 0, 1 }, { 1, 0, 1 }, { 2, 0, 1 }, { 3, 0, 1 }, { 4, 0, 1 }, { 5, 0, 1 }, { 6, 0, 1 }, { 7, 0, 1 } };
enum { BLINDS = sizeof BLIND / sizeof *BLIND };
static void blinded(int s, int h)
{
    if (BLIND[h].each) { wrong.from = 1; wrong.to = 1 << 30; wrong.what = READS; wrong.where = 1 << s; wrong.how = BLIND[h].shows; }
    else { ill[s].shows = BLIND[h].shows; ill[s].much = BLIND[h].much; ill[s].pages = 0xFFFF; }
    snprintf(at_what, sizeof at_what, "place %d only reads badly, in this way: %d (%d), %s", s, BLIND[h].shows, BLIND[h].much, BLIND[h].each ? "in each access" : "always");
}
static void blind(void)
{
    long starts = 0;
    const int only = getenv("PLACE") ? atoi(getenv("PLACE")) : -1, lasts = getenv("STARTS") ? atoi(getenv("STARTS")) : 1000;
    where = at_trial;
    for (int s = 0; s < 3; s++) for (int h = 0; h < BLINDS && (only < 0 || s == only); h++) {
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
        record = ESP_OTA_IMG_VALID;
        for (int k = 0; k < 6; k++) if (!start(RESTARTS) || !settings_loaded() || (k > 1 && sound() < 3)) broken("start %d: not in order", k);
        memcpy(before, chip, sizeof chip); memset(wear, 0, sizeof wear);
        for (int k = 0; k < lasts; k++, starts++) {
            blinded(s, h);
            if (!start(k % 3 ? WAKES : RESTARTS) || !settings_loaded()) broken("start %d: the settings are not known", k);
            blinded(s, h);
            if (k % 10 == 0) { const view_t v = number(10 + k); if (!chosen(&v)) broken("start %d: a change is refused", k); }
            if (!untouched(s) || wear[s]) broken("start %d: something is written or erased there", k);
        }
        ill[s].shows = 0; calm();
        if (!start(WAKES) || !settings_loaded() || sound() < 3) broken("it can be read again, and does not take part");
    }
    printf("%d ways of reading badly, for %d starts each, with a change in every tenth, %ld starts: not one byte of that place was written, and it was never erased\n", BLINDS, lasts, starts);
    // Only a few bits are wrong, so that it often looks as if all were well. Then it takes part, and may be renewed when it is full; but never because of what it seems to have lost
    long erases = 0, n = 0;
    int pause = 0;
    for (int s = 0; s < 3; s++) for (int much = 1; much < 200 && (only < 0 || s == only); much = much < 5 ? much + 1 : much * 3 / 2, n++) {
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
        record = ESP_OTA_IMG_VALID;
        for (int k = 0; k < 6; k++) if (!start(RESTARTS) || !settings_loaded()) broken("start %d: not in order", k);
        snprintf(at_what, sizeof at_what, "of place %d %d of 100000 bits are wrong, others each time", s, much);
        for (int k = 0; k < lasts; k++) {
            int room = 0;
            for (int i = 0; i < 15; i++) room += !zeros_in(chip[s] + 256 * i);
            memset(wear, 0, sizeof wear);
            ill[s].shows = 8; ill[s].much = (uint16_t)much; ill[s].pages = 0xFFFF;
            if (!start(k % 3 ? WAKES : RESTARTS) || !settings_loaded()) broken("start %d: the settings are not known", k);
            if (wear[s] && room > 9 && room < 15) broken("start %d: it is erased, with %d blank pages", k, room);      // (it is due with 5; a page that has just shown a wrong bit does not count as blank)
            erases += wear[s];
            if (k % 10 == 0) { const view_t v = number(10 + k); if (!chosen(&v)) broken("start %d: a change is refused", k); }
        }
        ill[s].shows = 0;
        int k = 0;                                 // (if an erase did not seem to have worked, four times in a row, it has its pause first)
        for (; k < 1030 && sound() < 3; k++) if (!start(WAKES) || !settings_loaded()) broken("it can be read again, and the settings are not known");
        if (sound() < 3) broken("it can be read again, and does not take part");
        if (k > pause) pause = k;
    }
    printf("%ld frames with a place where only now and then a bit is wrong, for %d starts each: every change is saved; it is erased %ld times, only when it was nearly full, or blank already, and takes part again after %d starts at most\n", n, lasts, erases, pause);
    // It shows what is in force most of the time. Yet it does not count as in order, and nothing is written there: no text if that is missing; and it is not renewed, though it is nearly full and another one does not answer
    for (int s = 0; s < 3; s++) for (int kind = 0; kind < 6 && (only < 0 || s == only); kind++) {
        const int much = (int[]){ 20, 30, 40 }[kind % 3], other = (s + 1) % 3;
        const bool full = kind > 2;
        present(PHOTOS_IN_USE, 5); told = number(1); asks = 0;
        frame_with(1, 255, 255, 1, 0);
        record = ESP_OTA_IMG_VALID;
        for (int p = 0; p < 3; p++) drawn(p, full && p == s ? "~11 20=1" : full && p == other ? "" : "~2 20=1");
        if (full) ill[other].shows = 1, ill[other].pages = 0xFFFF; else memset(chip[s] + 3840, 0xFF, 256);
        ill[s].shows = 8; ill[s].much = (uint16_t)much; ill[s].pages = 0xFFFF;
        snprintf(at_what, sizeof at_what, "of place %d %d of 100000 bits are wrong, others each time, and %s", s, much, full ? "another one does not answer" : "its text is missing");
        memcpy(before, chip, sizeof chip); memset(wear, 0, sizeof wear);
        for (int k = 0; k < 30; k++) {
            if (!start(!k ? POWER_ON : k % 3 ? WAKES : RESTARTS)) broken("start %d: it ends", k);
            if (!untouched(s) || wear[s]) broken("start %d: something is written or erased there", k);
            if (settings_loaded() ? settings_places() > 2 - full : !full) broken("start %d: %d places are said to be in order", k, settings_places());
        }
        memset(ill, 0, sizeof ill);
    }
}

// ---- halted: the version before was just erasing a place when it crashed or the power failed, once or several times on top of each other. A new version stays all the same, for nothing is wrong with the flash. But if a place only
// cannot be read, the new version goes back, and the place still has everything. And if one cell of a copy says now this, now that, the proof must not write what it said just then over a good one ----
static int never_firm;                             // in a page of this place half of the cells say now this, now that, as soon as something has been written there
static void unfirm(int what, int s) { (void)what; if (s != never_firm) return; memset(fog[s] + 5 * 256, 0, 256); if (chip[s][5 * 256] != 0xFF) undecide(s, 5 * 256, 256); }
static void halted(void)
{
    long n = 0, m = 0, w = 0, stays = 0;
    where = at_trial;
    for (int s = 0; s < 3; s++) for (int k = 0; k < 1200; k++) {
        const int times = 1 + k / 2 % 4;
        if (skipped()) continue;
        n++;
        present(PHOTOS_IN_USE, 5);
        dice_ = 1 + (uint32_t)(3 * k + s); fogs = true;
        if (k % 5 == 0) damage(s, 99);
        for (int i = 0; i < times; i++) if (k % 2) half_erase_too(s); else half_erase(s);
        fogs = false; mood = 6;
        frame_with(2, 255, 255, 5, 0);
        snprintf(at_what, sizeof at_what, "case %d: place %d, %d erases were cut off", k, s, times);
        if (!start(RESTARTS) || !settings_loaded() || !first_known) broken("the new version does not stay");
        for (int i = 0; settings_places() < 3; i++) if (i == 8) broken("after 8 starts not all places are in order"); else if (!start(i ? WAKES : POWER_ON) || !settings_loaded()) broken("start %d: the settings are not there", i);
        const view_t v = number(8);
        if (!chosen(&v)) broken("nothing can be saved afterwards");
    }
    for (int s = 0; s < 3; s++) for (int h = 0; h < BLINDS; h++, m++) {
        present(PHOTOS_IN_USE, 5);
        frame_with(2, 255, 255, 5, 0);
        blinded(s, h);
        if (start(RESTARTS)) broken("it stays, although it cannot read this place");
        uint8_t text[4096];
        memcpy(text, before[s], 4096); text_in(text, s);              // (the text may be new, in the last page)
        if (memcmp(chip[s], before[s], 4096) && memcmp(chip[s], text, 4096)) broken("it has changed this place, and goes back");
        for (int o = 0; o < 3; o++) if (o != s && !untouched(o)) broken("it has changed place %d, and goes back", o);
        ill[s].shows = 0; calm(); record = ESP_OTA_IMG_PENDING_VERIFY;
        if (!start(RESTARTS) || !settings_loaded()) broken("the place can be read again, and the new version does not stay");
        heals(8);
    }
    for (int s = 0; s < 3; s++) for (int bit = 0; bit < 8 * 176; bit += 7, w++) {
        present(PHOTOS_IN_USE, 5);
        frame_with(2, 255, 255, 5, 0);
        dice_ = 1 + (uint32_t)(3 * bit + s);
        weaken(s, bit); mood = 6;
        snprintf(at_what, sizeof at_what, "one undecided cell in the copy of place %d: %d", s, bit);
        stays += start(RESTARTS);
        for (int o = 0; o < 3; o++) if (o != s && !(last_of(chip[o]).gen >= 5 && !memcmp(last_of(chip[o]).content, last_of(before[o]).content, 144))) broken("place %d had a good copy, and now it has none", o);
    }
    weaks = 0;
    // A page that never takes the zeros firmly is no storage: the new version goes back
    for (int s = 0; s < 3; s++) {
        present(PHOTOS_IN_USE, 5);
        frame_with(2, 255, 255, 5, 0);
        damage(s, 99); never_firm = s; tick = unfirm; mood = 6;
        snprintf(at_what, sizeof at_what, "in place %d half of the cells of a page never take anything firmly", s);
        if (start(RESTARTS)) broken("the new version stays");
        tick = NULL; memset(fog, 0, sizeof fog); memset(foggy, 0, sizeof foggy);
    }
    // Nor is one that takes everything but the last cell of each write. From 1.2 or 1.3 the new entry would count alone: read back only twice it could pass by luck, and then nobody would know the settings some start later
    for (int from = 0; from < 9; from++) for (int k = 0; k < 40; k++) {
        const int spare = from / 3, witness = from % 3;
        const bool old = spare != witness;             // else an update from the present format
        if (old) frame_of_old(witness, spare, 0, 0); else { present(PHOTOS_IN_USE, 5); frame_with(2, 255, 255, 5, 0); }
        dice_ = 1 + (uint32_t)(40 * from + k); mood = 6;
        wrong.from = 1; wrong.to = 1 << 30; wrong.what = WRITES; wrong.how = 6; wrong.where = old ? 1 << spare : 7;
        snprintf(at_what, sizeof at_what, "%s: the last cell of each write stays undecided, dice %d", old ? "an update from 1.3" : "an update from the present format", k);
        if (start(RESTARTS)) broken("the new version stays");
        calm(); weaks = 0;
    }
    printf("%ld updates of a frame with a place where up to 4 erases were cut off: all stay. %ld of a frame with a place that only cannot be read: all go back, and that place has everything. "
           "%ld of a frame with one undecided cell in a copy: %ld stay, and the good copies are good\n", n, m, w, stays);
}

// ---- cost: what a frame in order reads and writes for its settings. On battery every wake-up pays for that ----
static struct { long calls, bytes; } cost[3];      // reading, writing, erasing
static void counted_cost(int what, int s) { if (s == NOTE || what == LOADER) return; const int i = what == READS ? 0 : what == WRITES ? 1 : 2; cost[i].calls++; cost[i].bytes += i == 2 ? 4096 : last.n; }
static void say_cost(const char *title) { printf("  %-46s %4ld readings with %6ld bytes, %3ld writes with %5ld bytes, %ld erases\n", title, cost[0].calls, cost[0].bytes, cost[1].calls, cost[1].bytes, cost[2].calls); }
static void costs(void)
{
    where = at_nothing;
    present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
    record = ESP_OTA_IMG_VALID;
    for (int k = 0; k < 6; k++) if (!start(RESTARTS) || !settings_loaded() || sound() < 3) broken("start %d: not in order", k);
    for (int k = 0; k < 8; k++) { const view_t v = number(10 + k); if (!chosen(&v)) broken("change %d is refused", k); }
    tick = counted_cost;
    memset(cost, 0, sizeof cost);
    if (!start(WAKES) || !settings_loaded()) broken("it does not start");
    say_cost("a wake-up:");
    if (cost[1].calls || cost[2].calls) broken("a wake-up writes something");
    long ordinary = 0, renewals = 0, most = 0;
    for (int k = 0; k < 100; k++) {
        const view_t v = number(50 + k);
        memset(cost, 0, sizeof cost);
        if (!chosen(&v)) broken("change %d is refused", k);
        if (!cost[2].calls && !ordinary++) say_cost("a saving:");
        if (cost[2].calls && !renewals++) say_cost("a saving, and before it a place is renewed:");
        if (cost[2].calls > most) most = cost[2].calls;
    }
    printf("  100 savings, %ld of them renew a place before, %ld at most\n", renewals, most);
    // A place that says now this, now that is asked more often
    for (int k = 0; k < 2; k++) {
        if (k) weaken(1, 8 * 100); else ill[0].shows = 8, ill[0].much = 100, ill[0].pages = 0xFFFF;
        mood = 6;
        memset(cost, 0, sizeof cost);
        if (!start(WAKES) || !settings_loaded()) broken("it does not start");
        say_cost(k ? "a wake-up, one cell undecided in an old entry:" : "a wake-up, the reading of one place fails:");
        const view_t v = number(170 + k);
        memset(cost, 0, sizeof cost); mood = 6;
        if (!chosen(&v)) broken("a change is refused");
        say_cost("  and a saving then:");
        ill[0].shows = 0; for (int i = 0; i < 3; i++) if (!start(WAKES)) broken("it does not start");
    }
    tick = NULL;
}

// ---- dead: one place is broken for good, from any moment on and in any way. The settings stay, everything that the owner chooses is saved at once, and nothing wears out by trying ----
static const struct { int what, how; } WAY[] = { { WRITES | ERASES, 0 }, { WRITES | ERASES, 1 }, { ERASES, 0 }, { ERASES, 1 }, { ERASES, 3 }, { ERASES, 4 }, { ERASES, 5 }, { WRITES, 0 }, { WRITES, 1 }, { WRITES, 4 }, { WRITES, 5 },
                                                 { READS, 0 }, { READS, 1 }, { READS, 2 }, { READS, 4 }, { READS, 6 }, { 7, 0 }, { 7, 1 }, { WRITES, 6 }, { ERASES, 6 } };
static void dead_sector(void)
{
    long frames = 0, saved = 0, tries = 0, others = 0, n = 0;
    where = at_trial;
    // The first start and the first saving, at every access. (What is read in the middle of a place is the same as at its beginning, see look_back)
    for (int s = 0; s < 3; s++) for (size_t i = 0; i < sizeof WAY / sizeof *WAY; i++) for (long from = 0; from <= n; from++) {
        if (from && (!(seen[from - 1] & WAY[i].what) || skipped())) continue;
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
        record = ESP_OTA_IMG_VALID;
        snprintf(at_what, sizeof at_what, "place %d breaks at %ld: %d (%d)", s, from, WAY[i].what, WAY[i].how);
        if (from) { wrong.from = from; wrong.to = 1 << 30; wrong.what = WAY[i].what; wrong.how = WAY[i].how; wrong.where = 1 << s; }
        for (int k = 0; k < 9; k++) {              // it starts, and now and then the owner chooses something else
            const long worn = wear[s];
            if (!start(!k ? POWER_ON : k % 3 == 1 ? WAKES : RESTARTS)) broken("start %d: it ends", k);
            if (!settings_loaded()) broken("start %d: the settings are not known", k);
            const view_t v = number(10 + k);
            if (k % 4 == 0 && !chosen(&v)) broken("start %d: a change is refused", k);
            if (!from && !k) n = look_back();
            saved += k % 4 == 0;
            if (from && wear[s] - worn > 4) broken("in waking period %d the broken place is erased %ld times", k, wear[s] - worn);
        }
        // and then it only wakes up, for years. Four tries, and then one after 8, 16, 32, 64 ... more. Each of them is written down in the two others, and one day they are full and have to be renewed for that
        const int naps = from % 40 == 1 ? 1000 : from % 4 ? 0 : 20;
        long worn[3];
        memcpy(worn, wear, sizeof worn);
        for (int k = 0; k < naps; k++) if (!start(WAKES) || !settings_loaded()) broken("wake-up %d: the settings are not known", k);
        for (int o = 0; o < 3; o++) {
            const long k = wear[o] - worn[o];
            if (o == s && k > tries) tries = k;
            if (o != s && k > others) others = k;
        }
        frames++;
    }
    printf("%ld frames, %ld savings done at once, none refused; 1000 wake-ups erase the broken place at most %ld times, and each of the others %ld times\n", frames, saved, tries, others);
    if (tries > 12 || others > 3) broken("too often");
}

// ---- owner: one place takes nothing any more, whatever is in it and whatever it shows. As long as the two others are in order everything that the owner chooses is saved at once. If one of them is blank, that
// one has to be taken in first, and it is looked at for three starts whether it only reads badly. When nobody knows the settings the owner can start over at once. An update is kept, or it goes back
// because the storage could not prove itself, and has changed nothing ----
static void must_save(const char *text, bool reset)          // the next choice, or the usual settings
{
    static int n;
    const bool known = settings_loaded();
    view_t v = known ? told : usual(PHOTOS_IN_USE, 0);
    if (reset) v.s = usual(0, 0).s; else { v = told; v.s = number(500 + n++ % 400).s; }
    if (!known && !reset) broken("%s: nobody knows the settings", text);
    ask(&v); g_settings = v.s;
    const bool ok = reset ? settings_reset() : settings_save();
    answer(ok, &v);
    if (!ok) broken("%s is refused", text);
}
static void owner(void)
{
    static const char *IN_IT[] = { "what the others have", "something older", "something newer with another mark", "nothing", "a sector that was put aside", "a page of an older version", "something older, damaged", "the same, damaged",
                                   "something newer, damaged", "something with a generation that nobody ever has, damaged", "something with the highest generation, damaged" };
    static const uint32_t GEN[] = { 5, 4, 9, 9, 9, 9, 4, 5, 7, 0xFFFFFF07, 0xFFFFFFFE };
    long frames = 0, over = 0, refused = 0, kept = 0, back = 0;
    where = at_trial;
    for (int s = 0; s < 3; s++) for (int in = 0; in < 11; in++) for (int shows = 0; shows < 4; shows++) for (int yes = 0; yes < 2; yes++) for (int known = 0; known < 2; known++) {
        uint8_t c[144];
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
        record = ESP_OTA_IMG_VALID;
        snprintf(at_what, sizeof at_what, "place %d takes nothing (%d), shows %d, and in it is %s%s", s, yes, shows, IN_IT[in], known ? "" : ". Another one is blank");
        { const view_t v = in ? number(9) : told; content_of(c, &v); }
        if (in == 2) marked(c, 0, 1234);
        copy_of(chip[s], GEN[in], c);
        if (in == 3) memset(chip[s], 0xFF, 4096);
        if (in == 4) { memset(chip[s], 0xFF, 4096); memcpy(chip[s], "PAST", 4); memset(chip[s] + 4, 0, 160); }
        if (in == 5) memcpy(chip[s], old_page(1), 4096);
        if (in > 5) damage(s, 99);
        if (!known) memset(chip[(s + 1) % 3], 0xFF, 4096);
        // What 1.4 has left at the end of the two others, where it tried whether they take something: also with a hole in it, after a wrong reading
        static const uint32_t WORD[] = { 0xFFFFFFFF, 0x7FD7FFFE, 0x3FFFFBFC, 1, 0x80000001, 0xA5A5A5A5, 0, 0x18 };
        for (int o = 1; !as_now && o < 3; o++) fmt_put(chip[(s + o) % 3] + 0xF00, WORD[(frames / 3 + o) % 8], 4);
        dead.place = s + 1; dead.shows = shows; dead.yes = yes;
        for (int i = 0; i < 6; i++) {
            if (!start(i ? RESTARTS : POWER_ON)) broken("start %d: it ends", i);
            if (!settings_loaded() && (known || i)) broken("start %d: nobody knows the settings", i);
            const bool two = i || known || !settings_loaded();               // two places are in order, or will be in a moment
            if (!settings_loaded()) { must_save("starting over, when nobody knows the settings", true); over++; }
            if (two) { must_save("a change", false); must_save("another one", false); }
            else { view_t v = told; v.s = number(900).s; refused += !chosen(&v); }
            for (int k = 0; k < 4; k++) if (!start(WAKES) || !settings_loaded()) broken("wake-up %d: nobody knows the settings", k);
            must_save("a change after four wake-ups", false);
            if (i % 2) { must_save("starting over", true); must_save("a change after that", false); }
            if (i != 3) continue;
            record = ESP_OTA_IMG_PENDING_VERIFY;
            frame_with(2, 255, 255, settings_generation(), 0);
            if (start(RESTARTS)) kept++;
            else if (end != WENT_BACK || (untouched(0) + untouched(1) + untouched(2) < 2)) broken("an update ends, and it has changed something in two places");
            else { back++; record = ESP_OTA_IMG_VALID; if (!start(RESTARTS) || !settings_loaded()) broken("an update went back, and nobody knows the settings"); }
            must_save("a change after an update", false);
        }
        frames++;
    }
    dead.place = 0;
    printf("%ld frames. In %ld nobody knew the settings at first, in %ld others a change was refused at first, because another place was blank; %ld updates were kept, %ld went back\n", frames, over, refused, kept, back);
}

// ---- later: what comes to light later does not undo what was said to be done, and what cannot be read just now is not destroyed for nothing ----
static void later(void)
{
    static const int BIT[] = { 0, 9, 8 * 5 + 1, 8 * 2000, 8 * 4095 + 3 };
    long frames = 0;
    where = at_trial;
    // An update of an older version is kept, and right then the power fails. The sector with the entry of the older version takes nothing any more, and one cell in it is read wrong. The owner
    // starts over, or chooses something. Then the cell is read right again
    for (int w = 0; w < 3; w++) for (int s = 0; s < 3; s++) for (int third = 0; s != w && third < 4; third++) for (int bit = 0; bit < 5; bit++) for (int early = 0; early < 2; early++) for (int yes = 0; yes < 2; yes++) {
        frame_of_old(w, s, 0, third);
        snprintf(at_what, sizeof at_what, "the older entry cannot be erased (%d), bit %d of it is read wrong; in the third one %d; the power fails %s", yes, BIT[bit], third, early ? "early" : "later");
        long at = 0;
        if (!start(RESTARTS)) broken("the update is not kept");
        for (long i = 0; i < calls && i < 8192; i++) if (did[i].what == LOADER && did[i].at) at = i + 1;
        frame_of_old(w, s, 0, third);
        cut = at; cut_how = 3;
        if (!at || start(RESTARTS) || record != ESP_OTA_IMG_VALID) broken("the power has not failed right after the update was kept");
        calm();
        dead.place = w + 1; dead.shows = 0; dead.yes = yes;
        if (!early && (!start(POWER_ON) || !settings_loaded())) broken("the settings are not there");
        const int right = chip[w][BIT[bit] / 8] >> BIT[bit] % 8 & 1;
        weaken(w, BIT[bit]);
        mood = !right;
        if (!start(POWER_ON) || (!early && !settings_loaded())) broken("the settings are not there");
        if (!settings_loaded() || bit % 2) must_save("starting over", true); else must_save("a change", false);
        for (int i = 0; i < 4; i++) {              // now this, now that
            mood = i % 2 ? !right : right;
            if (!start(i ? RESTARTS : POWER_ON) || !settings_loaded()) broken("the settings are not there afterwards");
        }
        mood = right;
        for (int lost = 0; lost < 3; lost++) {     // and one of the two others is lost: then nobody knows them, or it is the last ones that are found
            uint8_t is[4096];
            if (lost == w) continue;
            memcpy(is, chip[lost], 4096); memset(chip[lost], 0xFF, 4096);
            if (!start(POWER_ON)) broken("it ends");
            memcpy(chip[lost], is, 4096);
        }
        frames++;
    }
    // Another sector does not answer for a while, and at that moment the owner starts over. That is done, or refused, and then everything is there again as soon as that sector answers. If it
    // only looks blank nobody can know that there is something in it; but then the next try is the last one
    for (int s = 0; s < 3; s++) for (int o = 1; o < 3; o++) for (int how = 0; how < 2; how++) for (int mark = 0; mark < 2; mark++) for (long until = 1; until < 400; until += until < 60 ? 1 : 20) {
        const int silent = (s + o) % 3;
        uint8_t c[144];
        present(PHOTOS_IN_USE, 5);
        content_of(c, &told); marked(c, mark ? 0x12345678 : 0, 0);
        for (int i = 0; i < 3; i++) copy_of(chip[i], 5, c);
        frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        snprintf(at_what, sizeof at_what, "sector %d is broken, and sector %d %s up to access %ld", s, silent, how ? "looks blank" : "does not answer", until);
        memcpy(chip[s], old_page(0), 4096); chip[s][77] ^= 1;
        dead.place = s + 1; dead.shows = 0; dead.yes = 0;
        wrong.from = 1; wrong.to = until; wrong.what = READS; wrong.how = how; wrong.where = 1 << silent;
        forget(POWER_ON); settings_init(); settings_allow(true);
        if (!tell()) {
            view_t v = usual(PHOTOS_IN_USE, 0);
            ask(&v);
            answer(settings_reset(), &v);
        }
        calm();
        if (!start(POWER_ON) || (!settings_loaded() && !how)) broken("everything answers again, and nobody knows the settings");
        if (!settings_loaded()) must_save("starting over once more", true);
        must_save("a change", false);
        if (!start(RESTARTS) || !settings_loaded()) broken("nobody knows the settings after that");
        frames++;
    }
    // One sector has a copy and does not answer, and the owner has to start over, again and again, for the two others are lost each time. Then it answers
    for (int s = 0; s < 3; s++) for (int times = 1; times < 5; times++) for (int gen = 1; gen < 12; gen++) for (int dies = 0; dies < 2; dies++) {
        uint8_t c[144];
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        content_of(c, &told); copy_of(chip[s], (uint32_t)gen, c);
        snprintf(at_what, sizeof at_what, "sector %d has generation %d and does not answer, while the owner starts over %d times. Then it answers", s, gen, times);
        for (int i = 0; i < times; i++) {
            calm();
            dead.place = s + 1; dead.shows = 1; dead.yes = 0;
            memset(chip[(s + 1) % 3], 0xFF, 4096); chip[(s + 2) % 3][140] ^= 1;
            if (!start(POWER_ON) || settings_loaded()) broken("there is one copy at most, and the settings are known");
            must_save("starting over", true);
            if (i % 2) must_save("a change", false);
        }
        dead.shows = 0;
        if (!dies) dead.place = 0;
        for (int i = 0; i < 3; i++) {
            if (!start(i ? RESTARTS : POWER_ON) || !settings_loaded()) broken("nobody knows the settings afterwards");
            if (i == 1) { memset(chip[(s + 1) % 3], 0xFF, 4096); if (dies) { if (!start(POWER_ON)) broken("it ends"); break; } }
        }
        frames++;
    }
    dead.place = 0;
    // The same once, and now it answers. It gets what counts now behind what it has, and the power fails at any moment of that: a copy that never got its seal does not make the settings from before count again, whatever number
    // these have. (It can be the higher one: of a place that does not answer nobody knows it)
    for (int s = 0; s < 3; s++) for (uint32_t gen = 5; gen < 5001; gen *= 1000) for (int change = 0; change < 2; change++) for (int h = 0; h < CUTS; h++) for (long c = 1, done = 0; !done; c++, frames++) {
        uint8_t content[144];
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID; weaks = 0;
        content_of(content, &told); copy_of(chip[s], gen, content);
        // (all three have been renewed before, this one not long ago)
        for (int i = 0; as_now && i < 5; i++) { fmt_places_t it = { .sealed = 1, .given = { gen / 2, gen / 2 + 100, gen / 2 + 200 } }; it.given[s] = gen - 5; format_entry(chip[s] + 256 * i, gen - 4 + (uint32_t)i, &it, chip[s] + 256 * i + 32); }
        for (int o = 1; o < 3; o++) damage((s + o) % 3, 40);
        snprintf(at_what, sizeof at_what, "sector %d (generation %u) did not answer when the owner started over; now it does, and the power fails at change %ld (%d)", s, gen, c, h);
        calm(); dead.place = s + 1; dead.shows = 1; dead.yes = 0;
        if (!start(POWER_ON) || settings_loaded()) broken("no sector can be read, and the settings are known");
        must_save("starting over", true);
        if (change) must_save("a change", false);
        calm(); dead.place = 0; cut_change = c; cut_how = h;
        done = start(POWER_ON);
        calm(); mood = (int[]){ 0, 1, 6 }[c % 3];
        for (int i = 0; !i || settings_places() < 3; i++) if (i == 6) broken("after 6 starts not all places are in order"); else if (!start(i ? RESTARTS : POWER_ON) || !settings_loaded()) broken("two sectors have the settings, and nobody knows them");
    }
    // That sector may have the higher number, and nobody knows it, for it did not answer. Later the two others lose what they have, or do not answer, just when that one answers again. What the owner has given up is not told again,
    // for the numbers from before and after cannot be laid beside each other: not by what the frame remembers either
    for (int s = 0; s < 3; s++) for (uint32_t gen = 5; gen < 5001; gen *= 1000) for (int change = 0; change < 2; change++) for (int what = 0; what < 9; what++) for (int how = 0; how < 3; how++, frames++) {
        uint8_t c[144];
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID; weaks = 0;
        content_of(c, &told); copy_of(chip[s], gen, c);
        for (int o = 1; o < 3; o++) damage((s + o) % 3, 40);
        snprintf(at_what, sizeof at_what, "sector %d (generation %u) did not answer when the owner started over. Now it does, and the two others are lost (%d)", s, gen, what);
        calm(); dead.place = s + 1; dead.shows = 1; dead.yes = 0;
        if (!start(POWER_ON) || settings_loaded()) broken("no sector can be read, and the settings are known");
        must_save("starting over", true);
        if (change) must_save("a change", false);
        calm(); dead.place = 0;
        for (int o = 1, k = what; o < 3; o++, k /= 3) {
            const int p = (s + o) % 3;
            if (k % 3 == 0) { memset(chip[p], 0xFF, 4096); text_in(chip[p], p); }
            else if (k % 3 == 1) damage(p, 40);
            else ill[p].shows = 1, ill[p].pages = 0xFFFF;
        }
        for (int i = 0; i < 5; i++) if (!start(how == 1 ? WAKES : how ? POWER_ON : RESTARTS)) broken("start %d: it ends", i);
        memset(ill, 0, sizeof ill);
        if (!settings_loaded()) must_save("starting over once more", true);
        must_save("a change", false);
        if (!start(POWER_ON) || !settings_loaded()) broken("nobody knows the settings after that");
    }
    printf("%ld frames\n", frames);
}

// ---- again: the owner starts over again and again, and the source of random numbers gives the same one each time. The mark is a new one all the same, as far as the marks before can be read. And what could
// not be read, and comes back later, never counts again ----
static void again(void)
{
    static const uint32_t AT[] = { 0, 1, 99, UINT32_MAX - 1, UINT32_MAX, 0 };
    where = at_trial;
    for (size_t i = 0; i < sizeof AT / sizeof *AT; i++) for (int bad = 0; bad < 4; bad++) for (int note = 0; note < 3; note++) {
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
        if (note == 1) memset(chip[NOTE], 0xFF, 4096);
        if (note == 2) { frame_of_old(1, 2, 1, 3); note_of(chip[NOTE], 2, 2, 1, 5, 0, &told.s); }
        record = ESP_OTA_IMG_VALID;
        stuck = i < 5; stuck_at = AT[i];
        for (int n = 0; n < 12; n++) {
            uint8_t was[3][8], whole[4096];
            snprintf(at_what, sizeof at_what, "the random number is %s %u; damage %d, note %d, number %d", stuck ? "always" : "not always", AT[i], bad, note, n);
            const int one = (n + bad) % 3;                                   // it stays as it is, unless all are damaged (3)
            memset(was, 0, sizeof was);
            memcpy(whole, chip[(one + 1) % 3], 4096);
            for (int s = 0; s < 3; s++) if (bad == 3 || s != one) damage(s, 40); else if (good(chip[s])) memcpy(was[s], last_of(chip[s]).content + 128, 8);
            if (!start(POWER_ON) || settings_loaded()) broken("there is one place at most, and the settings are known");
            must_save("starting over", true);
            if (sound() < 3 || !word(last_of(chip[0]).content + 132)) broken("not three places with a mark");
            if (bad != 3 && (n || note != 2) && !memcmp(was[one], last_of(chip[0]).content + 128, 8)) broken("a mark that was there before");
            must_save("a change", false);
            if (stuck) continue;
            // One of the damaged ones had only read badly, and somebody has a copy of it: it is back as it was, instead of what is there now
            uint8_t now[4096];
            const int back = (one + 1) % 3;
            memcpy(now, chip[back], 4096); memcpy(chip[back], whole, 4096);
            if (!start(n % 2 ? POWER_ON : RESTARTS) || !settings_loaded()) broken("something from before is back, and nobody knows the settings");
            heals(6);
        }
    }
    stuck = 0;
}

// ---- listed: from which number on a list of photos counts (settings_list_from). It is saved once, everything else that is saved takes it along, and it never goes down. What the frame knew of it holds as long as it only
// sleeps, also while nobody can read the settings; and then it is not given up with them ----
static bool in_all_places(uint32_t number) { for (int s = 0; s < 3; s++) if (word(last_of(chip[s]).content + 136) != number) return false; return true; }
static void nobody_reads(bool on) { for (int s = 0; s < 3; s++) { ill[s].shows = on; ill[s].pages = on ? 0xFFFF : 0; } }
static void listed(void)
{
    static uint8_t was[4][4096];
    enum { FIRST = 1000001, NEXT = 25000007 };
    where = at_trial;
    snprintf(at_what, sizeof at_what, "a version on trial, after 1.2 or 1.3, or after a frame that has these settings already");
    for (int from = 0; from < 2; from++) {
        if (from) { present(PHOTOS_IN_USE, 5); frame_with(2, 255, 255, 5, 0); } else frame_of_old(1, 2, 0, 0);
        forget(RESTARTS); settings_init(); settings_allow(false);
        if (!tell() || settings_list_from() || settings_list_begins(FIRST, true) || settings_list_begins(FIRST, false) || memcmp(before, chip, sizeof chip)) broken("a version on trial knows a number, or saves one");
        if (!start(RESTARTS) || !settings_loaded() || settings_list_from()) broken("nobody has told the settings a number, and they know one");
        if (!settings_list_begins(FIRST, false) || settings_list_from() != FIRST) broken("it is not saved");
        if (!start(POWER_ON) || settings_list_from() != FIRST) broken("it is not there after a power failure");
    }
    snprintf(at_what, sizeof at_what, "the same number, or a lower one");
    heals(3);
    if (!in_all_places(FIRST)) broken("it is not in all places");
    memcpy(was, chip, sizeof was);
    for (uint32_t n = 0; n < 8; n++) if (!settings_list_begins((const uint32_t[]){ FIRST, FIRST - 1, 1, 0 }[n / 2], n % 2) || settings_list_from() != FIRST) broken("a lower number is taken");
    if (memcmp(was, chip, sizeof was)) broken("something was written, and it was there already");
    for (int i = 0; i < 90; i++) {                 // each place is renewed some times meanwhile
        snprintf(at_what, sizeof at_what, "change %d", i);
        const uint32_t must = i < 45 ? FIRST : NEXT;
        if (i == 45 && !settings_list_begins(NEXT, true)) broken("the next one is not saved");
        view_t v = told;
        v.s = number(i).s;
        if (!chosen(&v)) broken("a change is not saved");
        for (int n = 0; i % 9 == 4 && n < 2; n++) { view_t c = told; c.crashes = n ? 0 : (uint8_t)(1 + i % 5); ask(&c); answer(settings_note_crashes(build, c.crashes), &c); }
        if (i % 30 == 20) must_save("starting over", true);
        if (settings_list_from() != must) broken("it is not there any more");
        if (i % 4 == 0 && (!start(i % 3 == 0 ? POWER_ON : i % 3 == 1 ? RESTARTS : WAKES) || settings_list_from() != must)) broken("it is not there after a start");
        heals(3);
        if (!in_all_places(must)) broken("not all places have it");
    }
    // Nobody can read the settings for a while. The frame only sleeps and wakes up: it knows the number. After a power failure it does not
    for (int off = 0; off < 2; off++) for (int over = 0; over < 2; over++) {
        snprintf(at_what, sizeof at_what, "nobody can read the settings%s%s", off ? ", after a power failure" : "", over ? ", and the owner starts over" : "");
        if (!start(POWER_ON) || !(settings_list_from() == NEXT || settings_list_begins(NEXT, true))) broken("it cannot be saved");
        nobody_reads(true);
        if (!start(off ? POWER_ON : WAKES) || settings_loaded() || settings_list_from() != (off ? 0 : NEXT)) broken("it knows %u", settings_list_from());
        if (settings_list_begins(NEXT + 5, true) || settings_list_begins(NEXT + 5, false)) broken("it says that it is saved, and nobody knows the settings");
        nobody_reads(false);
        if (over) for (int s = 0; s < 3; s++) damage(s, 50);
        if (over) { settings_retry(); if (settings_loaded()) broken("three damaged places, and the settings are known"); must_save("starting over", true); } else { settings_retry(); if (!tell()) broken("they can be read again, and are not known"); }
        if (settings_list_from() != (off && over ? 0 : NEXT)) broken("afterwards it knows %u", settings_list_from());
        if (!start(POWER_ON) || settings_list_from() != (off && over ? 0 : NEXT)) broken("after the next start it knows %u", settings_list_from());
        if (!settings_list_begins(NEXT, false) || settings_list_from() != NEXT) broken("it cannot be told once more");
    }
    // Two places are in trouble, and the settings are known all the same: one shows nothing that is of any use, and the other one only takes nothing any more. A saving that goes wrong now could leave settings that nobody
    // knows, and then no picture comes by itself. So the frame does not save a number by itself then
    static const uint8_t SHOWS[] = { 1, 2, 7 };    // no answer, blank, noise
    uint32_t next = NEXT;
    for (int c = 0; c < 36; c++) {
        const int a = c % 3, b = (a + 1 + c / 3 % 2) % 3;
        snprintf(at_what, sizeof at_what, "place %d is no use (%d), place %d takes nothing and says %s", a, SHOWS[c / 6 % 3], b, c / 18 ? "yes" : "no");
        heals(5); next++;
        ill[a].shows = SHOWS[c / 6 % 3]; ill[a].pages = 0xFFFF; ill[b].takes = (uint8_t)(1 + c / 18);
        for (int k = 0; k < 5; k++) {
            if (!start(k ? WAKES : POWER_ON) || !settings_loaded()) broken("waking period %d: nobody knows the settings", k);
            for (int i = 0; i < 4; i++) {
                if (settings_list_begins(next, false) || settings_list_from() == next) broken("it says that it is saved, with two places in trouble");
                settings_allow(true);
                if (!tell()) broken("waking period %d: the frame has tried to save a number by itself, and now nobody knows the settings", k);
            }
        }
        memset(ill, 0, sizeof ill);
    }
    // Nor as long as one place is in trouble. But the next thing that the owner has it save takes the number along, in the same entry, and with "delete all" it is saved at once
    for (int c = 0; c < 9; c++) {
        const int a = c % 3;
        snprintf(at_what, sizeof at_what, "place %d is no use (%d)", a, SHOWS[c / 3]);
        heals(5); next++;
        ill[a].shows = SHOWS[c / 3]; ill[a].pages = 0xFFFF;
        for (int k = 0; k < 3; k++) {
            if (!start(k ? WAKES : POWER_ON) || settings_list_begins(next, false) || !tell()) broken("the frame saves a number by itself");
            settings_allow(true);
        }
        const uint32_t gen = settings_generation();
        if (c % 3 == 2) must_save("starting over", true); else { view_t v = told; v.s = number(600 + c).s; if (!chosen(&v)) broken("a change is not saved, and only one place is in trouble"); }
        if (settings_generation() >> 8 != (gen >> 8) + 1) broken("that was more than one entry");
        if (settings_list_from() != next || !start(POWER_ON) || settings_list_from() != next) broken("what the owner has saved has not taken the number along");
        if (!settings_list_begins(++next, true) || !start(POWER_ON) || settings_list_from() != next) broken("everything is deleted, and the number is not saved");
        memset(ill, 0, sizeof ill);
    }
    heals(5);
    if (!settings_list_begins(++next, false) || settings_list_from() != next) broken("all places are in order, and it is not saved");
    // No place takes anything, and they look as if they were in order. By itself it is tried once in a waking period, and then less and less often; and whenever somebody waits for it
    snprintf(at_what, sizeof at_what, "no place takes anything");
    if (!start(POWER_ON)) broken("it ends");
    for (int s = 0; s < 3; s++) ill[s].takes = ill[s].erases = 1;
    for (int k = 0; k < 40; k++) {
        long tried[4];
        if (k && !start(WAKES)) broken("it ends");
        for (int i = 0; i < 4; i++) { const long c = changes; if (settings_list_begins(next + 9, false) || settings_list_from() != next) broken("it says that it is saved, and it is not"); tried[i] = changes - c; }
        const bool now = !k || !(k & (k - 1));
        if (!!tried[0] != now || tried[1] || tried[2] || tried[3]) broken("waking period %d: %ld, %ld, %ld, %ld writes", k, tried[0], tried[1], tried[2], tried[3]);
    }
    const long c = changes;
    if (settings_list_begins(next + 9, true) || changes == c) broken("it is not even tried, and somebody waits for it");
    memset(ill, 0, sizeof ill);
    if (!start(RESTARTS)) broken("it ends");       // (else it waits for the next time that is due, or for the owner)
    heals(5);
    if (!settings_list_begins(next + 9, false) || settings_list_from() != next + 9) broken("all is well again, and it is not saved");
}

// ---- begun: the first photo is about to come, one sector is broken for good, and the power fails while that is written down. Nobody may ever think again that there has never been a photo ----
static bool a_photo_comes(const view_t *v)         // true: the settings say now that there are photos
{
    if (setjmp(out)) return false;
    settings_photos_wanted();
    const bool done = settings_photos_begun();
    answer(done, v);
    return done;
}
static void begun(void)
{
    static uint8_t kind[8192];                     // what each access was when nothing went wrong
    long frames = 0, lost = 0;
    where = at_trial;
    for (int s = 0; s < 3; s++) for (int shows = 0; shows < 3; shows++) for (int in = 0; in < 3; in++) for (long c = 0, n = 0; c <= n; c++) for (int h = 0; h < (c ? CUTS : 1); h++) {
        present(PHOTOS_NONE_YET, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        if (in == 1) memset(chip[s], 0xFF, 4096);
        if (in == 2) damage(s, 50);
        snprintf(at_what, sizeof at_what, "place %d takes nothing, shows %d (%d), power cut at %ld (%d)", s, shows, in, c, h);
        dead.place = s + 1; dead.shows = shows; dead.yes = 0;
        if (!start(POWER_ON) || !settings_loaded()) broken("the settings are not known");
        view_t v = told;
        v.photos = PHOTOS_IN_USE;
        const long from = calls;
        if (c && kind[c] == READS && (c > 9 || h)) continue;                     // (a power cut while it only reads: the next one that changes something says the same)
        if (c) { cut = from + c; cut_how = h; }
        ask(&v);
        const bool done = a_photo_comes(&v);
        if (!c) { n = calls - from; assert(calls < (long)(sizeof kind)); for (long i = 1; i <= n; i++) kind[i] = did[from + i - 1].what; if (!done) broken("nothing goes wrong, and it is refused"); }
        else if (!done && end != POWER_CUT) broken("the power has not failed");
        calm(); weaks = 0;
        bool ever = done;
        for (int i = 0; i < 3; i++) {
            if (!start(i ? RESTARTS : POWER_ON)) broken("it ends");
            if (ever && settings_photos() != PHOTOS_IN_USE) broken("nobody has ever sent a photo, it says now");
            ever |= settings_photos() == PHOTOS_IN_USE;
        }
        if (!settings_loaded()) { lost++; must_save("starting over", true); if (settings_photos() != PHOTOS_IN_USE) broken("after starting over it says that nobody has ever sent a photo"); }
        else if (!ever) { ask(&v); settings_photos_wanted(); if (!settings_photos_begun()) broken("the next time it is refused, too"); answer(true, &v); }
        if (!start(RESTARTS) || settings_photos() != PHOTOS_IN_USE) broken("nobody has ever sent a photo, it says in the end");
        frames++;
    }
    dead.place = 0;
    printf("%ld frames, after %ld of the power cuts nobody knows the settings\n", frames, lost);
}

static char at_moment_text[160];
static void at_moment(void) { printf("  %s\n", at_moment_text); sectors(); }
// ---- moment: a place has only a bad moment, or some, and from then on the frame sleeps and wakes up for months, without a restart. Then it is put in order again, or the next damage would be one too
// many. And what the frame has to note for itself is noted in the end ----
static void moment(void)
{
    char *const text = at_moment_text;
    const size_t room = sizeof at_moment_text;
    long frames = 0, longest = 0, late = 0;
    where = at_moment;
    for (int s = 0; s < 3; s++) for (int kind = 1; kind < 8; kind++) for (int how = 0; how < WAYS; how++) for (int n = 0; n < 30; n++) if (!skipped()) {
        // it is in one of the readings, or in the writing after a cell has changed; for the first accesses of a waking period, or for one waking period after the other
        const int periods = n < 25 ? 1 : 1 + 9 * (n - 25), until = n < 8 ? n + 1 : 8 + (n - 7) * 23;
        snprintf(text, room, "place %d, accesses of kind %d go wrong (%d), up to number %d of each of %d wake-ups", s, kind, how, until, periods);
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        if (!start(POWER_ON) || !settings_loaded()) broken("it does not start");
        if (!(kind & READS)) damage(s, 100);
        why = ESP_RST_DEEPSLEEP; woken = WAKE_TIMER;
        for (int i = 0; i < periods; i++) {
            calm(); wrong.from = 1; wrong.to = periods > 1 ? 1 << 30 : until; wrong.what = kind; wrong.how = how; wrong.where = 1 << s;
            if (!start(WAKES) || !settings_loaded()) broken("two others are good, and nobody knows the settings");
        }
        calm(); weaks = 0;                         // (no cell stays in between)
        long more = 0;
        // One bad moment: it looks for three starts whether that was all. Many: after four tries the next one comes after 8 starts, then 16, 32 ...
        for (; sound() < 3; more++) {
            if (more == (periods > 1 ? 40 : 5)) broken("after %ld more wake-ups it is still not in order", more);
            if (!start(WAKES) || !first_known) broken("the settings are gone");
        }
        if (periods > 1 ? more > late : more > longest) { if (periods > 1) late = more; else longest = more; }
        // weeks later a cell in another place changes for good
        damage((s + 1) % 3, 60);
        if (!start(WAKES) || !first_known) broken("then a cell in another place changes, and nobody knows the settings");
        for (int i = 0; sound() < 3; i++) if (i == 4 || !start(WAKES)) broken("then a cell in another place changes, and that is not put right");
        frames++;
    }
    printf("%ld frames, in order again after at most %ld wake-ups; after many bad moments in a row, %ld\n", frames, longest, late);
    frames = longest = 0;
    long nobody = 0;
    // The frame has something to note: that there is a list of photos now, and that it has crashed. For some waking periods no place takes what is written, or all of it. (If each time only some cells take it,
    // in all three places and for a long time, it may happen that nobody knows the settings any more. That is more than one place in trouble, see DESIGN.md, section 10. Then the owner can start over)
    for (int kind = 1; kind < 4; kind++) for (int how = 0; how < WAYS; how++) for (int periods = 1; periods < 80; periods += periods < 9 ? 1 : 10) if (!skipped()) {
        snprintf(text, room, "for %d waking periods accesses of kind %d go wrong (%d)", periods, 2 * kind, how);
        present(PHOTOS_NONE_YET, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        if (!start(POWER_ON) || !settings_loaded()) broken("it does not start");
        why = ESP_RST_PANIC; woken = WAKE_RESET; if (!start(RESTARTS) || !settings_loaded()) broken("it does not start again");      // (one crash alone is not noted, see guard_note)
        long more = 0;
        for (int i = 0; i < periods + 140; i++) {
            calm(); weaks = 0;
            if (i < periods) { wrong.from = 1; wrong.to = 1 << 30; wrong.what = 2 * kind; wrong.how = how; wrong.where = 7; }
            { view_t v = told; v.crashes = 2; ask(&v); v.photos = PHOTOS_IN_USE; ask(&v); v.crashes = told.crashes; ask(&v); }
            why = i ? ESP_RST_DEEPSLEEP : ESP_RST_PANIC; woken = i ? WAKE_TIMER : WAKE_RESET;
            if (!start(i ? WAKES : RESTARTS)) broken("it ends");
            { view_t v = told; v.photos = PHOTOS_IN_USE; ask(&v); }
            for (int k = 0; k < 20; k++) { settings_photos_begun(); if (!settings_loaded()) settings_retry(); tell(); }       // (main.c asks for that every five seconds)
            if (i >= periods && settings_photos() == PHOTOS_IN_USE && settings_crashes(build) == 2) break;
            more = i - periods + 1;
        }
        frames++;
        if (more > 130 && how == 7 && !settings_loaded()) { nobody++; must_save("starting over", true); must_save("a change", false); continue; }
        if (more > 130) broken("after %ld more wake-ups it is not noted that there are photos and that it has crashed", more);
        if (more > longest) longest = more;
    }
    printf("%ld frames that could note nothing for some time; it is noted after at most %ld more wake-ups. In %ld nobody knows the settings after that\n", frames, longest, nobody);
    if (nobody * 20 > frames + 20) broken("too often");
}
// ---- table: what counts, by the words of DESIGN.md. All words have the same mark: then the highest generation is in force, if only one content has it and at most one place has no word. Different marks:
// then two places have to agree completely. In all other cases nobody knows, and nothing is written until the owner starts over. Every combination ----
static uint32_t MARKS[3][2];                       // three origins
static char text[160];
static void at_table(void) { printf("  %s\n", text); sectors(); }
static void counting(void)
{
    static uint8_t is[4][4096], was[3][8];
    long known = 0, nobody = 0;
    where = at_table;
    MARKS[1][0] = 0x12345678; MARKS[2][1] = 99;
    for (int bad = 0; bad < 4; bad++) for (int marks = 0; marks < 27; marks++) for (int code = 0; code < 7 * 7 * 7; code++) {       // for each place: no word, or generation 1 to 3 with one content
        int gen[3], id[3], of[3], top = -1, words = 0, agree = -1;                                                                 // or another
        uint8_t c[144];
        bool clash = false, mixed = false;
        present(PHOTOS_IN_USE, 1); frame_with(1, 255, 255, 1, 0);
        for (int s = 0, k = code, m = marks; s < 3; s++, k /= 7, m /= 3) {
            gen[s] = (k % 7 + 1) / 2; id[s] = k % 7 % 2; of[s] = m % 3;
            const view_t v = number(10 * gen[s] + id[s]);
            content_of(c, &v); marked(c, MARKS[of[s]][0], MARKS[of[s]][1]); memcpy(was[s], c + 128, 8); copy_of(chip[s], gen[s] ? (uint32_t)gen[s] : 9, c);
            if (gen[s]) { words++; continue; }
            if (bad == 2) damage(s, 99);                                      // looks like a newer one, and is damaged
            else { memset(chip[s], 0xFF, 4096); if (bad == 1) memset(chip[s], 0, 3840); }        // blank; or it was about to be erased
            if (bad == 3) { memcpy(chip[s], "PAST", 4); memset(chip[s] + 4, 0, 160); }        // put aside, by a trial of 1.4
        }
        for (int s = 0; s < 3; s++) for (int o = 0; o < s; o++) if (gen[s] && gen[o]) {
            mixed |= of[s] != of[o];
            if (of[s] == of[o] && gen[s] == gen[o] && id[s] == id[o]) agree = s;
        }
        for (int s = 0; s < 3; s++) if (gen[s] && (top < 0 || gen[s] > gen[top])) top = s;
        for (int s = 0; top >= 0 && s < 3; s++) clash |= gen[s] == gen[top] && id[s] != id[top];
        if (mixed) top = agree;
        const bool should = mixed ? agree >= 0 : words > 1 && !clash;
        told = number(should ? 10 * gen[top] + id[top] : 0); asks = 0;
        memcpy(is, chip, sizeof is);
        snprintf(text, sizeof text, "generations %d %d %d, contents %d %d %d, marks %d %d %d, without a word (%d)", gen[0], gen[1], gen[2], id[0], id[1], id[2], of[0], of[1], of[2], bad);
        record = ESP_OTA_IMG_VALID; why = ESP_RST_POWERON;
        if (!start(POWER_ON)) broken("a confirmed version ends");
        if (settings_loaded() != should) broken("%s", should ? "the settings are not known" : "something is in force");
        if (should) {
            // Then it is put right, and it can lose any one of the three
            known++;
            if (code % 5 != marks % 5) continue;                              // (that takes longer)
            heals(6);
            memcpy(is, chip, sizeof is);
            for (int s = 0; s < 3; s++) {
                memcpy(chip, is, sizeof is); memset(chip[s], s ? 0xFF : 0, 4096);
                if (!start(POWER_ON) || !settings_loaded()) broken("without place %d they are gone", s);
            }
            continue;
        }
        nobody++;
        view_t v = number(77);
        g_settings = v.s;
        if (settings_save() || settings_photos_begun() || settings_note_crashes(build, 2) || settings_prove()) broken("nobody knows the settings, and something is saved");
        if (memcmp(is, chip, sizeof is)) broken("nobody knows the settings, and something is written");
        v = usual(PHOTOS_IN_USE, 0); ask(&v);
        answer(settings_reset(), &v);
        if (!same(&told, &v)) broken("a reset does not end it");
        for (int s = 0; s < 3; s++) for (int o = 0; o < 3; o++) if (gen[o] && !memcmp(was[o], last_of(chip[s]).content + 128, 8)) broken("after a reset the places have a mark that was there before");
        if (!start(POWER_ON) || !settings_loaded()) broken("after a reset they are gone again");
    }
    printf("%ld combinations with settings, %ld with none\n", known, nobody);
}

// ---- values: what nobody can have chosen is neither used nor corrected nor written over, although its checksum is right. And what can be chosen comes back as it was ----
static void nonsense(const char *text, const view_t *v)
{
    uint8_t c[144];
    present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
    content_of(c, v);
    for (int s = 0; s < 3; s++) copy_of(chip[s], 6, c);
    memcpy(before, chip, sizeof chip);
    record = ESP_OTA_IMG_VALID;
    if (!start(RESTARTS) || settings_loaded()) broken("nobody can have chosen that, and it is in force: %s", text);
    if (settings_save() || memcmp(before, chip, sizeof chip)) broken("it is written over: %s", text);
    record = ESP_OTA_IMG_PENDING_VERIFY;
    if (start(RESTARTS) || end != WENT_BACK || memcmp(before, chip, sizeof chip)) broken("a new version is kept with it: %s", text);
}
static void values(void)
{
    where = at_nothing;
#define WITH(change) { view_t v = number(3); change; nonsense(#change, &v); }
    WITH(v.s.interval_s = 0x15181) WITH(v.s.shuffle = 2) WITH(v.s.battery_mark = 255) WITH(v.s.daily_min = 1440) WITH(v.s.local.offset_min = 901) WITH(v.s.local.more[2].at = 5) WITH(memset(v.s.name, 'x', 32))
    WITH(v.s.name[3] = '"') WITH(v.s.name[2] = 0) WITH(v.s.name[31] = 1) WITH(v.photos = 0) WITH(v.photos = 3) WITH(v.photos = 255)
    static const struct { const char *key, *value; bool good; } SET[] = {
        { "interval", "0", true }, { "interval", "86400", true }, { "interval", "3600", true }, { "interval", "3601", false }, { "interval", "", false }, { "interval", "3600x", false }, { "interval", "-3600", false },
        { "daily_at", "0", true }, { "daily_at", "1439", true }, { "daily_at", "1440", false }, { "shuffle", "1", true }, { "shuffle", "2", false }, { "battery_mark", "0", true }, { "battery_mark", "2", false },
        { "nothing", "1", false }, { "name", "Uncle \"Bob\"\n", true } };
    present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
    if (!start(RESTARTS)) broken("it does not start");
    for (size_t i = 0; i < sizeof SET / sizeof *SET; i++) {
        const settings_t was = g_settings;
        if (settings_set(SET[i].key, SET[i].value) != SET[i].good || (!SET[i].good && memcmp(&was, &g_settings, sizeof was))) broken("%s=%s is %s", SET[i].key, SET[i].value, SET[i].good ? "refused" : "taken");
    }
    if (strcmp(g_settings.name, "Uncle Bob") || g_settings.interval_s != 3600 || g_settings.daily_min != 1439 || g_settings.shuffle != 1 || g_settings.battery_mark) broken("something else has been chosen");
    settings_retry();                              // (they are known, so that does nothing)
    if (g_settings.daily_min != 1439) broken("what is being chosen is read anew");
    for (int i = 0; i < 3000; i++) {               // any bytes at all as a name
        char text[80];
        const int n = rand() % 60;
        for (int k = 0; k < n; k++) text[k] = (char)(1 + rand() % 255);
        text[n] = 0;
        view_t v = told;
        if (!settings_set("name", text)) broken("a name is refused");
        v.s = g_settings;
        ask(&v); answer(settings_save(), &v);
        if (!same(&told, &v) || !start(i % 2 ? WAKES : RESTARTS) || !settings_loaded()) broken("a name does not come back");
    }
}

// ---- wear: a place is erased only when it is full, and that is once for five changes; and what is there already is not written again. With a place that is broken for good it goes on as well. And one wrong
// reading erases nothing, or if one of the last blank pages reads as zeros one place, because it seems to be nearly full ----
static void wears(void)
{
    enum { N = 1800 };
    where = at_nothing;
    present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
    if (!start(RESTARTS)) broken("it does not start");
    for (int again = 0; again < 2; again++) {
        const long worn = wear[0] + wear[1] + wear[2];
        for (int i = 0; i < N; i++) {
            view_t v = told; v.s = number(i).s;
            if (again) v = told;
            ask(&v); g_settings = v.s;
            const bool ok = settings_save();
            answer(ok, &v);
            if (!ok) broken("change %d is not saved", i);
        }
        const long n = wear[0] + wear[1] + wear[2] - worn;
        if (again ? n > 3 : n > 3 * N / 4) broken("%d %s erase %ld times", N, again ? "times the same settings" : "changes", n);
        if (!again) printf("%d changes erase the three places %ld, %ld and %ld times\n", N, wear[0], wear[1], wear[2]);
    }
    for (int s = 0; s < 3; s++) for (int shows = 0; shows < 4; shows++) for (int blank = 0; blank < 2; blank++) {
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        if (blank) memset(chip[s], 0xFF, 4096);
        for (int o = 0; !as_now && o < 3; o++) if (o != s) memset(chip[o] + 3840, 0, 256);              // (where 1.4 tried them)
        dead.place = s + 1; dead.shows = shows;
        if (!start(POWER_ON) || !settings_loaded()) broken("one place is broken, and nobody knows the settings");
        for (int i = 0; i < N; i++) { view_t v = told; v.s = number(i).s; ask(&v); g_settings = v.s; const bool ok = settings_save(); answer(ok, &v); if (!ok) broken("one place is broken, and change %d is refused", i); }
        for (int o = 0; o < 3; o++) if (wear[o] > (o == s ? 12 : N / 3)) broken("place %d is broken (it shows %d), and %d changes erase place %d %ld times", s, shows, N, o, wear[o]);
        if (!s && !blank) printf("place %d is broken (it shows %d): %d changes erase the places %ld, %ld and %ld times\n", s, shows, N, wear[0], wear[1], wear[2]);
        dead.place = 0;
    }
    // One reading that goes wrong is no reason to erase anything: then it is read again. Only if one of the last blank pages does not look blank once the place seems to be nearly full, and is renewed before it
    // has to be. (Before that everything that 1.4 has left is taken over)
    long tried = 0, early = 0;
    for (int how = 0; how < WAYS; how++) for (long c = 1, n = 1; c <= n; c++) {
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        if (!as_now) { if (!start(POWER_ON)) broken("it does not start"); memset(wear, 0, sizeof wear); }
        calm(); wrong.from = wrong.to = c; wrong.what = READS; wrong.how = how; wrong.where = 7;
        if (!start(RESTARTS) || !settings_loaded()) broken("access %ld goes wrong (%d), and nobody knows the settings", c, how);
        n = calls;
        tried++; early += wear[0] + wear[1] + wear[2];
        if (wear[0] + wear[1] + wear[2] > 1) broken("access %ld goes wrong (%d), and more than one place is erased", c, how);
    }
    printf("one wrong reading, %ld times: a place is erased after %ld of them\n", tried, early);
    if (early * 10 > tried) broken("too often");
}

// ---- without: when the crashes come from reading the settings, safe mode has to do without them. Then nothing is read, known or written ----
static void without(void)
{
    where = at_nothing;
    present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
    memcpy(before, chip, sizeof chip);
    why = ESP_RST_SW;
    for (int i = 0; i < GUARD_LIMIT; i++) {        // it crashes in the first reading of the settings
        forget(i ? RESTARTS : POWER_ON);
        calm();
        if (setjmp(out)) { why = ESP_RST_PANIC; continue; }
        guard_early();
        if (!guard_settings()) broken("after %d crashes the settings are not read any more", i);
        settings_init();
        cut = calls + 3;                           // (the loader's record is read before them)
        guard_boot();
        broken("nothing has been read");
    }
    calm(); forget(RESTARTS);
    guard_early();
    if (guard_settings()) broken("the settings are read again, after %d crashes in it", guard_count());
    if (!guard_boot()) broken("no safe mode after %d crashes", guard_count());
    settings_retry();
    if (tell() || settings_save() || settings_reset() || settings_photos_begun() || settings_note_crashes(build, 1) || settings_prove()) broken("something is known, or saved");
    for (long i = 0; i < calls; i++) if (did[i].what != LOADER) broken("something is read");
    if (memcmp(before, chip, sizeof chip)) broken("something is written");
    // the button allows one normal start
    calm(); forget(WAKES); why = ESP_RST_DEEPSLEEP; woken = WAKE_BUTTON;
    guard_early(); guard_try(true);                // (as main.c does it)
    if (!guard_settings()) broken("the button does not help");
    settings_init();
    asks = 0; { view_t v = told; v.crashes = GUARD_LIMIT - 1; ask(&v); }
    if (guard_boot() || !tell() || !settings_loaded()) broken("the button does not help");
}

// ---- loader: its record about the running version cannot be read, or says something odd. Then nobody knows whether it is on trial: nothing is changed, and nothing is confirmed ----
static void loader(void)
{
    static const esp_ota_img_states_t ODD[] = { ESP_OTA_IMG_INVALID, ESP_OTA_IMG_ABORTED, ESP_OTA_IMG_UNDEFINED, (esp_ota_img_states_t)77 };
    where = at_nothing;
    for (int works = 0; works < 2; works++) {
        frame_of_old(1, 2, 0, 0);
        health = works ? all_good : nothing_works;
        wrong.from = 1; wrong.to = 1 << 30; wrong.what = LOADER; wrong.how = 0; wrong.where = 15;
        for (int i = 0; i < GUARD_LIMIT; i++) {
            if (start(RESTARTS) || end != RESTARTED) broken("it is kept, or goes back, and nobody knows whether it is on trial");
            if (guard_version() != VERSION_UNKNOWN || memcmp(before, chip, sizeof chip)) broken("nobody knows whether it is on trial, and something is written");
            why = ESP_RST_PANIC;
        }
        forget(RESTARTS); guard_early();
        if (guard_count() != GUARD_LIMIT) broken("%d starts that have not worked count as %d", GUARD_LIMIT, guard_count());
        // Whatever is asked for meanwhile: nothing is changed
        settings_init();
        if (!guard_boot()) broken("no safe mode after %d such starts", GUARD_LIMIT);
        g_settings = number(2).s;
        settings_photos_wanted(); settings_photos_begun();
        if (settings_save() || settings_reset() || settings_note_crashes(build, 1) || memcmp(before, chip, sizeof chip)) broken("nobody knows whether it is on trial, and something is saved");
        // A record that says no is believed. One that says something nobody ever writes was torn by a power cut: the version is still on trial, if it is the record that counts
        for (int i = 0; i < 4; i++) for (int other = 0; other < 2; other++) {
            frame_of_old(1, 2, 0, 0); record = ODD[i]; other_counts = other; health = works ? all_good : nothing_works;
            const bool kept = start(POWER_ON);
            if (i < 2 || other) { if (kept || end != RESTARTED || record != ODD[i] || memcmp(before, chip, sizeof chip)) broken("record %d is taken for another one", (int)ODD[i]); }
            else if (kept != works || (!works && end != WENT_BACK)) broken("a torn record is not put right");
        }
        other_counts = false;
    }
    // it cannot be written: not confirmed, and it goes back; or something else is written than what was meant to be
    for (int how = 0; how < 2; how++) {
        frame_of_old(1, 2, 0, 0);
        if (!start(POWER_ON)) broken("it is not kept");
        long at = 0;
        for (long i = 0; i < calls && i < 2048; i++) if (did[i].what == LOADER && did[i].at) at = i + 1;
        if (!at) broken("nothing is written about it");
        frame_of_old(1, 2, 0, 0);
        wrong.from = at; wrong.to = how ? at : 1 << 30; wrong.what = LOADER; wrong.how = how; wrong.where = 15;
        const bool kept = start(POWER_ON);         // (says no from then on; or says yes once, and has not done it)
        if (kept != how) broken(how ? "one try that has not worked ends the trial" : "it is kept, and that cannot be written down");
        // The same, and there is no version to go back to: then it restarts, and that is counted
        frame_of_old(1, 2, 0, 0);
        wrong.from = at; wrong.to = 1 << 30; wrong.what = LOADER; wrong.how = 0; wrong.where = 15;
        nothing_before = true;
        const bool stays = start(POWER_ON);
        nothing_before = false;
        if (stays || end != RESTARTED || record == ESP_OTA_IMG_VALID) broken("it does not work, there is nothing to go back to, and it goes on");
    }
    // it can be read in time
    for (long until = 1; until < 200; until += 7) {
        frame_of_old(1, 2, 0, 0);
        wrong.from = 1; wrong.to = until; wrong.what = LOADER; wrong.how = 0; wrong.where = 15;
        if (!start(RESTARTS) || !settings_loaded()) broken("the record can be read again after %ld accesses, and it is not kept", until);
    }
}

// ---- crashes: how often it has crashed in a row is counted in memory, and from the second one on in the settings (guard_note) for when the power fails. What cannot be read is no reason to begin anew; another program is ----
static void crashes(void)
{
    where = at_nothing;
    for (int blind = 0; blind < 3; blind++) for (int other = 0; other < 2; other++) {        // blind: the settings cannot be read, or not the memory
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        still_to_come = NULL;
        for (int i = 0; i < GUARD_LIMIT; i++) {
            why = i ? ESP_RST_PANIC : ESP_RST_POWERON;
            { view_t v = told; for (int n = 0; n <= GUARD_LIMIT; n++) { v.crashes = (uint8_t)n; ask(&v); } }
            if (!start(i ? RESTARTS : POWER_ON) || guard_count() != i || settings_crashes(build) != (i < 2 ? 0 : i)) broken("crash %d is counted as %d, and noted as %d", i, guard_count(), settings_crashes(build));
        }
        char was[17];
        memcpy(was, build, sizeof was);
        if (other) build[2] ^= 1;                  // another program
        calm();
        if (blind == 1) { wrong.from = 1; wrong.to = 1 << 30; wrong.what = READS; wrong.how = 0; wrong.where = 7; }
        why = blind == 2 ? ESP_RST_POWERON : ESP_RST_PANIC;
        forget(blind == 2 ? POWER_ON : RESTARTS);
        guard_early();
        settings_init();
        const bool safe = guard_boot();
        const int should = other ? 0 : blind == 2 ? GUARD_LIMIT - 1 : GUARD_LIMIT;
        memcpy(build, was, sizeof was);
        if (guard_count() != should || safe != (should == GUARD_LIMIT)) broken("%d crashes, %s%s: %d are counted", GUARD_LIMIT, other ? "by another program, " : "", (const char *[]){ "all can be read", "the settings cannot be read", "the power has failed" }[blind], guard_count());
    }
}

// ---- life: random histories. Whatever happens to a frame, one thing after the other: it starts, wakes up, crashes, loses its power; the owner chooses something; new versions come and
// stay, or go back; the flash fails now and then, in every way that simcfg.h knows; cells and whole sectors go bad. The ledger above is all that the test knows about right and wrong, and
// how many places have a sound last word: DESIGN.md says that two are enough, or the one that names itself ----
static uint64_t dice64;
static uint32_t roll(uint32_t n) { dice64 = dice64 * 6364136223846793005u + 1442695040888963407u; return (uint32_t)(dice64 >> 33) % n; }
static struct { long starts, unknown, saved, refused, kept, back, cuts, resets, peeks, damaged, quiet, longest; } L;
static char diary[40][150];
static long entries, seed;
static __attribute__((format(printf, 1, 2))) void happens(const char *f, ...) { va_list a; va_start(a, f); vsnprintf(diary[entries++ % 40], sizeof *diary, f, a); va_end(a); }
static void at_life(void)
{
    printf("  life %ld (LIVES=1 SEED=%ld). The last things that happened:\n", seed, seed);
    for (long i = entries > 40 ? entries - 40 : 0; i < entries; i++) printf("  %s\n", diary[i % 40]);
    sectors();
}

static bool confirmed;                             // the running version
static int builds, choices;                        // so many there have been
static struct { bool old, original; char build[17]; uint8_t note[4096]; view_t told; } prior;            // the version before, while a new one is on trial. original: not ours
static uint8_t page[4096], note[4096];             // the witness and the note as the installer has read and written them last
static struct { bool there; char build[17]; uint8_t n; } counted;          // the crashes in a row, as the memory that outlives a restart has them

static bool note_fits(bool old)                    // the note is as it was written. old: and so is the witness that it speaks of
{
    bool as_it_was = !memcmp(chip[NOTE], note, 4096) && (!old || (note[45] < 3 && !memcmp(chip[note[45]], page, 4096)));
    for (int i = 0; i < weaks; i++) as_it_was &= weak[i].s != NOTE && (!old || weak[i].s != note[45]);
    return as_it_was;
}
static bool enough(void)                           // for a confirmed version: two places have the same last word, or it stands in the place that it names as the only one that counts
{
    bool alone = false;
    for (int s = 0; s < 3; s++) {
        const last_t l = last_of(chip[s]);
        bool well = l.gen && l.end % 256 == 0 && chip[s][l.end - 256 + 14] == s + 1;
        for (int i = 0; i < weaks; i++) well &= weak[i].s != s || (uint32_t)weak[i].bit / 8 >= l.end;
        alone |= well;
    }
    return sound() > 1 || alone;
}

// What was there comes back after a look at what might be
__attribute__((no_sanitize("address"))) static void world(bool back)
{
    static char kept[1 << 20];
    const struct { void *at; size_t n; } ALL[] = { { chip, sizeof chip }, { weak, sizeof weak }, { &weaks, sizeof weaks }, { &told, sizeof told }, { asked, sizeof asked }, { &asks, sizeof asks }, { &wrong, sizeof wrong },
        { &cut, sizeof cut }, { &mood, sizeof mood }, { &calls, sizeof calls }, { &registered, sizeof registered }, { &end, sizeof end }, { __start_fw_ram, (size_t)(__stop_fw_ram - __start_fw_ram) },
        { __start_rtc_data, (size_t)(__stop_rtc_data - __start_rtc_data) }, { __start_rtc_noinit, (size_t)(__stop_rtc_noinit - __start_rtc_noinit) } };
    size_t o = 0;
    for (size_t k = 0; k < sizeof ALL / sizeof *ALL; o += ALL[k++].n) {
        char *at = ALL[k].at;
        assert(o + ALL[k].n <= sizeof kept);
        for (size_t i = 0; i < ALL[k].n; i++) if (back) at[i] = kept[o + i]; else kept[o + i] = at[i];
    }
}
static void spoil(int s)                           // something damages a sector, or the note
{
    uint32_t len = 4096, how = roll(6);
    while (len > 256 && !zeros_in(chip[s] + len - 256 - 256 * (len == 4096))) len -= 256;           // (the last page is not for entries)
    if (how == 0) memset(chip[s], 0xFF, 4096);
    if (how == 1) memset(chip[s], 0, s == NOTE ? 4096 : 3840);          // (the last page as well: then nobody can tell it from a place that reads only zeros, and it is left alone for good)
    if (how == 2) for (int i = 0; i < 4096; i++) chip[s][i] = (uint8_t)roll(256);
    if (how == 3) for (uint32_t i = roll(3) + 1; i; i--) chip[s][roll(len)] ^= (uint8_t)(1 << roll(8));
    if (how > 3) for (int i = 0; i < 100; i++) { const uint32_t bit = roll(8 * len); if (!(chip[s][bit / 8] >> bit % 8 & 1)) { weaken(s, (int)bit); break; } }
    happens("sector %d is damaged (%u)", s, how);
    L.damaged++;
}
static void peek(void)                             // what would the next start find, if nothing goes wrong? And if one sector is lost now, or two?
{
    const uint32_t lost = roll(4);
    const long was = entries;
    world(false);
    if (lost > 1) spoil((int)roll(3));
    if (lost > 2) spoil((int)roll(3));
    const bool must = enough();
    calm(); mood = (int)roll(2);
    forget((start_t)roll(3));
    settings_init(); settings_allow(true);
    const bool known = tell();
    if (must && !known) broken("a start without any trouble does not find the settings");
    if (known) { for (int i = 0; i < 2; i++) { forget((start_t)roll(3)); settings_init(); settings_allow(true); if (!tell()) broken("the settings were there, and at the next start they are gone"); } }
    world(true);
    L.peeks++;
    entries = was;
}

static void trouble(void)                          // for the next accesses
{
    calm();
    mood = (int)roll(6); turn = 1 + roll(150);
    switch (roll(9)) {
    case 0: case 1: cut = 1 + roll(roll(2) ? 40 : 200); cut_how = (int)roll(CUTS); happens("the power will fail at access %ld (%d)", cut, cut_how); return;
    case 2: case 3: wrong.from = wrong.to = 1 + roll(150); wrong.what = 15; wrong.how = (int)roll(WAYS); wrong.where = 15; break;
    case 4: case 5:
        wrong.from = 1 + roll(150); wrong.to = roll(2) ? 1 << 30 : wrong.from + roll(200); wrong.what = 1 + (int)roll(7); wrong.how = (int)roll(WAYS); wrong.where = 1 + (int)roll(15);
        // (A single sector that neither delivers nor takes anything will not come to life again one day: that is the affair of the part "dead". With all of them it may be the supply)
        if (wrong.what & READS && wrong.what != READS) wrong.where = 15;
        break;
    case 6: wrong.from = 1 + (roll(2) ? 0 : roll(100)); wrong.to = wrong.from + roll(200); wrong.what = READS; wrong.how = 1 + (int)roll(2); wrong.where = 1 + (int)roll(15); break;
    case 7: wrong.from = 1; wrong.to = roll(2) ? 1 << 30 : roll(100); wrong.what = LOADER; wrong.how = 0; wrong.where = 15; break;
    default: return;
    }
    happens("accesses %ld to %ld go wrong: kinds %d, way %d, sectors %d", wrong.from, wrong.to, wrong.what, wrong.how, wrong.where);
}

static void new_build(void) { snprintf(build, sizeof build, "%09x", 0x10000000 + ++builds); }
static void on_trial(int spare, int witness, uint32_t gen)       // the new program and its note are on the frame
{
    note_of(note, gen || witness < 3 ? 2 : 1, spare, witness, witness < 3 ? crc32_update(0, chip[witness], 4096) : 0, gen ? gen : witness < 3 ? 0 : 1, &told.s);
    if (witness < 3) memcpy(page, chip[witness], 4096);
    for (int i = 0; i < weaks; i++) if (weak[i].s == NOTE) weak[i--] = weak[--weaks];
    memcpy(chip[NOTE], note, 4096);
    memcpy(before, chip, sizeof chip);
    told.crashes = 0;
    record = ESP_OTA_IMG_PENDING_VERIFY;
    confirmed = false;
}
static void first_installation(void)
{
    uint8_t c[144];
    memset(&prior, 0, sizeof prior);
    prior.original = true;
    new_build();
    told = number(1); told.photos = PHOTOS_NONE_YET; asks = 0;
    content_of(c, &told);
    for (int s = 0; s < 3; s++) copy_of(chip[s], 1, c);
    weaks = 0;
    happens("the installer puts it on the frame");
    on_trial(255, 255, 0);
}
static void from_old(void)                         // an update of 1.2 or 1.3. That version may have saved something since the last try
{
    if (roll(2)) {
        for (int i = 900; i < 4096; i++) if (chip[W][i] == 0xFF) { chip[W][i] = (uint8_t)roll(255); break; }
        told = number(100 + ++choices); asks = 0;
        happens("the version before saves \"%s\"", told.s.name);
    }
    memset(&prior, 0, sizeof prior);
    prior.old = true; prior.told = told;
    new_build();
    happens("an update of an older version comes. Witness %d, spare %d", W, S);
    on_trial(S, W, 0);
}
static void update(void)
{
    memset(&prior, 0, sizeof prior);
    memcpy(prior.build, build, sizeof build); memcpy(prior.note, chip[NOTE], 4096); prior.told = told;
    const uint32_t gen = settings_generation();
    new_build();
    happens("an update comes. The settings have generation %u", gen);
    on_trial(255, 255, gen);
}
static void goes_back_to(void)                     // the version before
{
    L.back++;
    happens("the version before is back");
    if (prior.original) { first_installation(); return; }
    told = prior.told; asks = 0;
    if (prior.old) {
        if (!untouched(W) || !untouched(3 - W - S)) broken("a version on trial has changed something that the version before needs");
        from_old();
        return;
    }
    memcpy(build, prior.build, sizeof build); memcpy(chip[NOTE], prior.note, 4096); memcpy(note, prior.note, 4096);
    record = ESP_OTA_IMG_VALID;
    confirmed = true;
}

static int guard_has = -1;                         // the crashes in a row that the guard has counted since this start, and writes down as soon as it can, if guard_note says so. -1: it goes by what the storage says
static uint8_t count(uint8_t n) { return guard_has >= 0 ? (uint8_t)guard_has : (why == ESP_RST_POWERON || woken == WAKE_BUTTON) && n > 3 ? 3 : n; }
static void ask_count(void)                        // so each of the records that may be in force may get this count
{
    for (int i = asks; i >= 0; i--) for (int calm = 0; calm < 2; calm++) { view_t v = i ? asked[i - 1] : told; v.crashes = guard_note(count(v.crashes), v.crashes, guard_has < 0, calm); if (!same(&v, &told)) ask(&v); }
}
static void starts(start_t how)                    // what will the guard do about it? A power cut wipes its memory, and another program's crashes are not ours
{
    const bool mine = how != POWER_ON && counted.there && !strcmp(counted.build, build);
    guard_has = -1;
    if (mine) { guard_has = count(counted.n); guard_has += why == ESP_RST_PANIC; }
    if (how == POWER_ON) counted.there = false;
    ask_count();
}
static void counts(void) { counted.there = true; memcpy(counted.build, build, sizeof build); counted.n = guard_count(); }

static bool awake(void)                            // what may happen until it sleeps. false: it did not come to that
{
    if (setjmp(out)) return false;
    for (volatile uint32_t left = 1 + roll(5); left; left--) {
        view_t v = told;
        bool ok;
        if (!roll(3)) trouble(); else if (!roll(3)) { calm(); happens("everything works again"); }
        const bool easy = !cut && !wrong.to && sound() == 3;
        const uint32_t what_now = roll(9);
        if (!settings_loaded() && roll(4)) { ask_count(); settings_retry(); guard_adopt(); happens("it looks for its settings again: %s", tell() ? "there they are" : "nobody knows them"); }
        else if (!settings_loaded() || what_now == 8) {
            if (settings_loaded() && roll(3)) continue;
            v = settings_loaded() ? usual(told.photos, told.crashes) : usual(PHOTOS_IN_USE, 0);
            happens("the owner wants the usual settings");
            ask(&v);                               // (what the frame notes for itself stays as it is, if that can be found out now)
            for (int i = asks; i >= 0; i--) { const view_t was = i ? asked[i - 1] : told, x = usual(was.photos, was.crashes); ask(&x); }
            ok = settings_reset(); L.resets++;
            { const view_t now = view(); if (!memcmp(&now.s, &v.s, sizeof v.s)) v = now; }
            answer(ok, &v);
            happens("  %s", ok ? "saved" : "refused");
        } else if (what_now < 4) {
            v.s = number(100 + ++choices).s;
            happens("the owner chooses \"%s\"", v.s.name);
            ask(&v); g_settings = v.s; ok = settings_save();
            if (easy && !ok) broken("nothing is wrong, and nothing can be saved");
            if (ok) L.saved++; else L.refused++;
            answer(ok, &v);
            happens("  %s, %s", ok ? "saved" : "refused", !settings_loaded() ? "and nobody knows what is in force" : same(&told, &v) ? "in force" : "the old ones are in force");
        } else if (what_now == 4) {
            happens("the same settings are saved once more");
            ok = settings_save();
            if (easy && !ok) broken("nothing has changed, and saving that is refused");
            answer(ok, &v);
        } else if (what_now == 5) { happens("it has proven itself: no crash any more"); guard_has = 0; ask_count(); guard_healthy(); tell(); }
        else if (what_now == 6) {
            happens("a list of photos is begun");
            v.photos = PHOTOS_IN_USE;
            ask(&v); ok = settings_photos_begun();                     // (not tried each time, if it has not worked before: see quiet)
            answer(ok, &v);
        } else if (left == 1 && settings_loaded()) { update(); counts(); return true; }
        counts();
        peek();
    }
    return true;
}
static void quiet(void)                            // for weeks it only sleeps and wakes up, and nothing goes wrong. Then everything is in order again, whatever has been before
{
    calm();
    for (; weaks; weaks--) set_bit(weak[weaks - 1].s, weak[weaks - 1].bit, (int)roll(2));
    if (!enough()) return;
    happens("weeks go by");
    why = ESP_RST_DEEPSLEEP; woken = WAKE_TIMER;
    for (int i = 0; i < 3 || sound() < 3 || settings_crashes(build) != guard_note(guard_count(), settings_crashes(build), false, true); i++) {
        if (i == 140) broken("after %d quiet wake-ups %s", i, sound() < 3 ? "not all places are in order" : "the crashes in a row are not noted");
        starts(WAKES);
        if (!start(WAKES) || !settings_loaded()) broken("wake-up %d of a quiet time: the settings are not known", i);
        counts();
        if (i > L.longest) L.longest = i;
    }
    view_t v = told; v.photos = PHOTOS_IN_USE;
    ask(&v);
    const bool ok = settings_photos_begun();
    answer(ok, &v);
    if (!ok) broken("after a quiet time the beginning of the photo list cannot be noted");
    L.quiet++;
}
static void one_life(void)
{
    srand((unsigned)seed);
    dice64 = (uint64_t)seed * 0x9E3779B97F4A7C15u; entries = 0; builds = choices = 0; counted.there = false;      // nothing is left of the life before
    memset(chip, 0xFF, sizeof chip); memset(note, 0xFF, sizeof note); weaks = 0;
    forget(POWER_ON);
    end = POWER_CUT;
    if (roll(3)) { const int w = (int)roll(3); frame_of_old(w, (w + 1 + (int)roll(2)) % 3, (int)roll(2), (int)roll(2)); from_old(); }
    else { calm(); first_installation(); }
    const bool sleeper = roll(2);                  // it never restarts by itself, it only wakes up
    for (int period = 0; period < 30; period++) {
        if (confirmed && !roll(12)) spoil((int)roll(3));
        if (confirmed && !roll(60)) spoil((int)roll(3));
        if (confirmed && !roll(40)) spoil(NOTE);
        trouble();
        if (!roll(3)) calm();
        health = !confirmed && !roll(6) ? nothing_works : all_good;
        const bool easy = !cut && !wrong.to && health == all_good && mood != 2 && mood != 3 && turn > 40 ;
        const bool must = easy && (confirmed ? enough() : note_fits(true) || (note_fits(false) && sound() == 3));
        // a power cut is followed by the start after it, a crash by that one; a new program begins after a reset
        const start_t how = end == POWER_CUT ? POWER_ON : !confirmed || end == RESTARTED ? RESTARTS : sleeper ? WAKES : (start_t)roll(3);
        why = how == POWER_ON ? ESP_RST_POWERON : how == WAKES ? ESP_RST_DEEPSLEEP : end == RESTARTED || (confirmed && guard_count() < 2 && !roll(4)) ? ESP_RST_PANIC : ESP_RST_SW;
        woken = how != WAKES ? WAKE_RESET : roll(2) ? WAKE_TIMER : WAKE_BUTTON;
        // A crash ends a trial, whatever comes after it (guard_early). Mostly the loader sees to that, and there is no such start. But if the power fails while the version writes down that it is kept, the record can
        // say something that nobody ever writes, and then the loader goes on starting it. If it cannot read that record in the next start it gives up, which is a crash, and the start after that one goes back
        const bool over = !confirmed && why == ESP_RST_PANIC;
        happens("%s%s", confirmed ? "" : "on trial: ", how == POWER_ON ? "the power comes back" : how == WAKES ? "it wakes up" : why == ESP_RST_PANIC ? "it starts after a crash" : "it starts");
        L.starts++;
        starts(how);
        const bool was_confirmed = confirmed;
        const bool runs_now = start(how);
        if (runs_now && !confirmed) { L.kept++; confirmed = true; happens("it is kept"); }
        if (!runs_now) { happens("the start ends: %s", end == POWER_CUT ? "the power has failed" : end == WENT_BACK ? "it goes back" : "it restarts"); L.cuts += end == POWER_CUT; }
        if (over && easy && end != WENT_BACK) broken("nothing goes wrong, and a new version that has crashed does not go back");
        if (must && !over && (!runs_now || !settings_loaded())) broken(was_confirmed ? "nothing goes wrong, and the settings are not there" : "nothing goes wrong, and the new version is not kept");
        if (runs_now && !settings_loaded()) L.unknown++;
        counts();
        if (runs_now) {
            peek();
            if (!awake()) { counts(); happens("the power has failed, or it has ended itself (%d)", end); L.cuts++; if (end == WENT_BACK) broken("a confirmed version goes back"); }
            else if (confirmed && !roll(8)) quiet();
        } else if (end == WENT_BACK || (!was_confirmed && record == ESP_OTA_IMG_PENDING_VERIFY)) {
            if (was_confirmed) broken("a confirmed version goes back");
            const bool dark = end == POWER_CUT;
            goes_back_to();
            end = dark ? POWER_CUT : RUNS;
        } else if (!was_confirmed && record == ESP_OTA_IMG_VALID) confirmed = true;      // the power has failed right after that was written down
    }
}
static void life(void)
{
    const long lives = getenv("LIVES") ? atol(getenv("LIVES")) : 2000, from = getenv("SEED") ? atol(getenv("SEED")) : 1;
    where = at_life; still_to_come = ask_count;
    // One that lost the settings once: one place was broken, for a moment the others could not be read, and one of them was erased for that
    seed = 823035; one_life();
    memset(&L, 0, sizeof L);
    for (seed = from; seed < from + lives; seed++) one_life();
    printf("%ld lives: %ld starts, %ld of them without knowing the settings; %ld savings done, %ld refused; %ld new versions kept, %ld went back; %ld power cuts, %ld resets, %ld times damage; %ld looks ahead, %ld quiet times of %ld wake-ups at most until everything is in order\n",
           lives, L.starts, L.unknown, L.saved, L.refused, L.kept, L.back, L.cuts, L.resets, L.damaged, L.peeks, L.quiet, L.longest);
    if (lives > 500 && (L.saved < 5 * lives || L.refused < lives / 4 || L.kept < lives || L.back < lives || L.cuts < lives || L.unknown < lives / 20)) broken("too little has happened");
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } PART[] = { { "formats", formats }, { "examples", examples }, { "bits", bits }, { "trial", trial }, { "years", years }, { "notes", notes }, { "floor", lowest }, { "dead", dead_sector },
        { "table", counting }, { "values", values }, { "wear", wears }, { "without", without }, { "loader", loader }, { "crashes", crashes }, { "moment", moment }, { "owner", owner }, { "later", later }, { "again", again }, { "listed", listed }, { "begun", begun }, { "ends", ends }, { "undecided", undecided }, { "blind", blind }, { "halted", halted }, { "cost", costs }, { "life", life } };
    if (argc < 2) return 1;
    as_now = argc > 2 && !strcmp(argv[2], "now");  // else the stories begin with a frame of 1.4
    for (size_t i = 0; i < sizeof PART / sizeof *PART; i++) if (!strcmp(argv[1], PART[i].name)) { observer = watched; forget(POWER_ON); PART[i].run(); if (PART[i].run == examples) return 0; if (given_up) looked_at(); printf("%s%s ok\n", argv[1], as_now ? " now" : ""); return 0; }
    printf("no such part\n");
    return 1;
}
