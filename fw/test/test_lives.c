// SPDX-License-Identifier: MIT
// The settings live through everything that a flash can do to them (docs/DESIGN.md, section 3). settings.c and three_core.c as they are, in the world of simcfg.h; the ledger knows nothing of
// how they work: it remembers what the frame has said, and what somebody has asked for without getting an answer. Something else must never come out of it.
//   test_lives random    lives by chance, LIVES of them from SEED on. seed % 4: 0, 1 = one place at a time is in trouble, and that comes and goes at any access; 2 = it stays; 3 = it may move to
//                        another place at any time. The power fails at any access, and leaves cells that are between 0 and 1; in every second group of four seeds they stay so until the next complete
//                        erase, and in every second pair of groups an erase that is cut off can leave a whole region of them. SHOW=1: the diary of the first one
#include "simcfg.h"
#include "formats.h"
#include "../main/settings.h"
#include "../main/three_core.h"

// ---- the ledger ----
typedef struct { int n, crashes; } view_t;         // a choice of the owner, and what the frame has noted for itself
static view_t told, asked[64];
static int asks;
static const char *CRASHES = "0a1b2c3d4";
static settings_t choice(int n) { return (settings_t){ .interval_s = 3600, .daily_min = (uint16_t)(n % 1440), .local = { .offset_min = (int16_t)(n / 1440) } }; }
static view_t view(void) { return (view_t){ g_settings.interval_s == 3600 ? g_settings.daily_min + 1440 * g_settings.local.offset_min : -1, settings_crashes(CRASHES) }; }
static bool same(view_t a, view_t b) { return a.n == b.n && a.crashes == b.crashes; }
static bool may_say(view_t v) { bool may = same(v, told); for (int i = 0; i < asks; i++) may |= same(v, asked[i]); return may; }
static void ask(view_t v) { assert(asks < 64); asked[asks++] = v; }

// ---- what is in the chip, read by this test alone ----
typedef struct { enum { NOTHING, ZEROS, DAMAGED, ENTRY } is; int seal; uint32_t gen, given[3]; int sole, tries[3], n; } page_t;         // seal: so many zeros
static int ones(const uint8_t *b, int n) { int k = 0; while (n--) for (uint8_t x = *b++; x; x &= (uint8_t)(x - 1)) k++; return k; }
static uint32_t get(const uint8_t *b) { uint32_t v; memcpy(&v, b, 4); return v; }
static page_t page(int s, int i)
{
    const uint8_t *b = chip[s] + 256 * i;
    page_t p = { .is = DAMAGED, .seal = 32 - ones(b + 252, 4) };
    const int all = ones(b, 256);
    if (all == 2048) p.is = NOTHING; else if (all <= 64) p.is = ZEROS;
    const bool new = get(b) == 0x54534150 && get(b + 4) == 0x32535050 && get(b + 176) == crc32_update(0, b, 176), old = !i && get(b) == 0x54534150 && get(b + 4) == 0x31535050 && get(b + 160) == crc32_update(0, b, 160);
    if (!new && !old) return p;
    p.is = ENTRY; p.gen = get(b + 8);
    if (old) p.seal = 32; else { p.sole = b[14]; for (int k = 0; k < 3; k++) { p.given[k] = get(b + 16 + 4 * k); p.tries[k] = b[28 + k]; } }
    settings_t c;
    memcpy(&c, b + (new ? 32 : 16), sizeof c);
    p.n = c.daily_min + 1440 * c.local.offset_min;
    return p;
}
static bool weak_in(int s) { if (foggy[s]) return true; for (int i = 0; i < weaks; i++) if (weak[i].s == s) return true; return false; }
static int last_of(int s) { int k = -1; for (int i = 0; i < THREE_PAGES; i++) if (page(s, i).is != NOTHING) k = i; return k; }
static page_t newest(void) { page_t w = { 0 }; for (int s = 0; s < 3; s++) for (int i = 0; i < THREE_PAGES; i++) { const page_t p = page(s, i); if (p.is == ENTRY && p.seal == 32 && p.gen > w.gen) w = p; } return w; }

static bool show;
static void diary(const char *what)
{
    if (!show) return;
    printf("%s (access %ld)\n", what, calls);
    for (int s = 0; s < 3; s++) {
        printf("   %d:", s);
        for (int i = 0; i < THREE_PAGES; i++) {
            const page_t p = page(s, i);
            bool w = false;
            for (int k = 0; k < weaks; k++) w |= weak[k].s == s && weak[k].bit / 2048 == i;
            if (p.is == NOTHING) printf(" .%s", w ? "~" : "");
            else if (p.is == ENTRY) { printf(" %u%s=%d", p.gen, p.seal == 32 ? "" : p.seal > 23 ? "'" : p.seal ? "\"" : "?", p.n); if (p.sole) printf("s%d", p.sole); if (p.tries[0] + p.tries[1] + p.tries[2]) printf("t%d%d%d", p.tries[0], p.tries[1], p.tries[2]); if (w) printf("~"); }
            else printf(" %s%s", p.is == ZEROS ? "0" : "XX", w ? "~" : "");
        }
        if (foggy[s]) { int n = 0, at = -1; for (int i = 0; i < 4096; i++) if (fog[s][i]) { n++; if (at < 0) at = i; } printf("   undecided cells in %d bytes, from %d on", n, at); }
        printf("%s\n", ill[s].shows || ill[s].takes || ill[s].erases ? "   (ill)" : "");
    }
}

// ---- lives ----
static uint32_t rnd_ = 1;                          // apart from dice(): what the flash does must not depend on what the frame does with it, or a life cannot be told again
static uint32_t rnd(uint32_t n) { rnd_ ^= rnd_ << 13; rnd_ ^= rnd_ >> 17; rnd_ ^= rnd_ << 5; return (rnd_ >> 7) % n; }
static uint32_t seed;
static int sick = -1, suspect = -1, torn = -1;     // this place is in trouble now; or it was, and not everything is right again since; the power has failed while it was being erased
static bool moves, stays, excused;
static uint32_t comes, goes;
static struct { bool on; uint8_t is[4096]; } kept;  // the place that only cannot be read, as it was
static struct { long starts, cuts, saves, saved, refused, calm, unknown, excused, more, told, touched, stuck, lost, erases, worst, kept; } T;
static long row[3];                                // so many erases in a row have failed
static long before[3];

static bool whole(int s)                           // as seen from outside: it has an entry that counts, and nothing that says now this, now that
{
    if (weak_in(s)) return false;
    bool any = false;
    for (int i = 0; i < THREE_PAGES; i++) { const page_t p = page(s, i); if (p.is == ZEROS) return false; any |= p.is == ENTRY && p.seal > 23; }
    return any;
}
static void gets_ill(int s)
{
    ill[s].shows = (uint8_t)(rnd(2) ? 0 : 1 + rnd(6));
    ill[s].takes = (uint8_t)(rnd(3) ? 1 + rnd(5) : 0);
    ill[s].erases = (uint8_t)(rnd(3) ? 1 + rnd(5) : 0);
    ill[s].pages = rnd(4) ? 0xFFFF : (uint16_t)(rnd(2) ? 1u << rnd(16) : rnd(65536));
    kept.on = false;
    if (show) printf("   access %ld: place %d is ill: shows %d takes %d erases %d pages %x\n", calls, s, ill[s].shows, ill[s].takes, ill[s].erases, ill[s].pages);
}
static void weather(int what, int s)               // before every access
{
    (void)s;
    const uint32_t k = what == READS ? 40 : 1;     // most accesses are readings, and the others are where it counts
    if (sick >= 0) for (int p = 0; p < 3 && !excused; p++) if (p != sick && !rnd(20) && !whole(p)) excused = true;
    if (sick < 0) {
        if (rnd(comes * k)) return;
        sick = suspect >= 0 && !moves ? suspect : (int)rnd(3);
        suspect = sick;
        gets_ill(sick);
    } else if (!stays && !rnd(goes * k)) {
        memset(ill, 0, sizeof ill);
        kept.on = false;
        if (show) printf("   access %ld: place %d is well again\n", calls, sick);
        sick = -1;
    } else if (!rnd((stays ? 200 : 10) * k * 4)) gets_ill(sick);
}
static __attribute__((noreturn)) void wrong_answer(const char *when)
{
    const view_t v = view();
    printf("FAILED: life %u, %s: told %d (%d), and now %d (%d) is in force\n", seed, when, told.n, told.crashes, v.n, v.crashes);
    show = true; diary("this is there");
    exit(1);
}
static bool checks(const char *when)               // the frame says what it knows. false: this life has nothing more to tell
{
    if (sick >= 0 && ill[sick].shows && ill[sick].shows != 4 && !ill[sick].takes && !ill[sick].erases && ill[sick].pages == 0xFFFF) {
        // Only its reading fails. What has not been given up must stay as it is, byte for byte, until that is over
        if (kept.on && memcmp(kept.is, chip[sick], 15 * 256)) { T.touched++; if (T.touched < 4 || show) printf("life %u: place %d has been written to, and only its reading fails\n", seed, sick); kept.on = false; }
        const page_t w = newest();
        const int i = last_of(sick);
        if (!kept.on && i >= 0 && page(sick, i).gen == w.gen && !w.tries[sick] && whole(sick)) { kept.on = true; T.kept++; memcpy(kept.is, chip[sick], 4096); }
    } else kept.on = false;
    if (settings_loaded()) {
        const view_t v = view();
        if (!may_say(v)) wrong_answer(when);
        told = v; asks = 0; T.told++;
        if (settings_places() == 3 && sick < 0 && !weaks && !foggy[0] && !foggy[1] && !foggy[2]) { suspect = stucks ? stuck1[0].s : -1; excused = false; }
        return true;
    }
    for (int p = 0; p < 3; p++) excused |= p != suspect && !whole(p);          // then it is two places after all
    if (excused) { T.excused++; return false; }
    if (moves) { T.more++; return true; }
    T.unknown++;
    if (T.unknown < 4 || show) { printf("life %u, %s: nobody knows the settings, and only place %d was in trouble\n", seed, when, suspect); diary("this is there"); }
    return false;
}
static void begins(start_t how) { forget(how); settings_init(); settings_allow(true); }
static void world(void)                            // a frame as an installer leaves it, or as 1.4 has left it
{
    calm(); weaks = stucks = 0; memset(fog, 0, sizeof fog); memset(foggy, 0, sizeof foggy); memset(ill, 0, sizeof ill); memset(chip, 0xFF, sizeof chip); memset(wear, 0, sizeof wear); memset(row, 0, sizeof row);
    const settings_t c = choice(0);
    fmt_record_t r = { .generation = 1 + rnd(3), .photos = 2, .settings = { .interval = c.interval_s, .name = "" } };
    const bool old = !rnd(5);
    for (int s = 0; s < 3; s++) if (old) format_settings(chip[s], &r); else format_place(chip[s], s, &r);
    if (rnd(3) == 0) for (int k = 1 + (int)rnd(12), s = (int)rnd(3); k--;) { stuck1[stucks].s = s; stuck1[stucks++].bit = (int)(rnd(16) * 2048 + rnd(rnd(2) ? 180 * 8 : 2048)); }
    told = (view_t){ 0, 0 }; asks = 0;
    sick = torn = -1; excused = false; kept.on = false;
    suspect = stucks ? stuck1[0].s : -1;            // a place with cells that stick is in trouble for good
}
static void one_life(void)
{
    static volatile int step;
    static int next;
    static start_t how;
    rnd_ = seed * 2654435769u | 1; for (int i = 0; i < 8; i++) rnd(2);
    dice_ = rnd(0x1000000) | 1; srand(seed);
    moves = seed % 4 == 3; stays = seed % 4 == 2;
    comes = (uint32_t[]){ 60, 200, 700, 3000 }[rnd(4)]; goes = (uint32_t[]){ 30, 150, 700, 7000 }[rnd(4)];
    soft = seed / 4 % 2; fogs = seed / 4 % 4 > 1;
    tick = NULL; world(); mood = 6; tick = weather;
    next = 1; how = POWER_ON;
    const int steps = 20 + (int)rnd(40);
    for (step = 0; step < steps; step++) {
        calls = changes = cut = cut_change = 0;
        if (rnd(3)) { cut_how = (int)rnd(CUTS); if (rnd(4)) cut_change = 1 + (long)rnd(rnd(3) ? 25 : 120); else cut = 1 + (long)rnd(6000); }
        for (int s = 0; s < 3; s++) before[s] = wear[s];
        if (setjmp(out)) {
            if (end != POWER_CUT) { printf("FAILED: life %u: it ends itself\n", seed); exit(1); }
            cut = cut_change = 0; T.cuts++; how = POWER_ON;
            if (show) printf("   the power fails, %s place %d at %u (%u bytes)\n", last.what == READS ? "reading" : last.what == WRITES ? "writing" : "erasing", last.s, last.at, last.n);
            if (last.what == ERASES || (last.what == WRITES && last.n == 256)) {
                if (suspect >= 0 && suspect != last.s && !moves) return;             // two places out of order at once
                suspect = last.s;
            }
            diary("after a power cut");
            continue;
        }
        T.starts++;
        begins(how);
        diary(how == WAKES ? "it wakes up" : "it starts");
        if (!checks("after a start")) return;
        for (int k = 0; k < 7; k++) {
            settings_allow(true);
            diary("everything is put in order");
            if (!checks("after everything was put in order")) return;
            if (!settings_loaded()) { settings_retry(); if (!checks("after another look")) return; }
            if (settings_loaded() && rnd(3)) {
                const bool calm_now = suspect < 0;
                view_t v = told;
                if (rnd(8)) v.n = next++; else v.crashes = (v.crashes + 1) % 4;
                ask(v); T.saves++;
                bool ok;
                if (v.n != told.n) { g_settings = choice(v.n); ok = settings_save(); } else ok = settings_note_crashes(CRASHES, (uint8_t)v.crashes);
                diary(ok ? "saved" : "not saved");
                if (ok && (!settings_loaded() || !same(view(), v))) wrong_answer("it says that this is saved");
                if (ok) T.saved++; else { T.refused++; if (calm_now && suspect < 0) { T.calm++; if (T.calm < 4 || show) { printf("life %u, step %d: refused, and nothing was wrong\n", seed, step); } } }
                if (!checks("after a saving")) return;
            }
            if (!rnd(5)) break;
        }
        for (int s = 0; s < 3; s++) { if (wear[s] - before[s] > T.worst) T.worst = wear[s] - before[s]; T.erases += wear[s] - before[s]; }
        cut = cut_change = 0;
        how = rnd(2) ? WAKES : rnd(2) ? RESTARTS : POWER_ON;
    }
    // Everything works again: then the settings are there, and can be changed
    tick = NULL; memset(ill, 0, sizeof ill); sick = -1; mood = rnd(2) ? 6 : (int)rnd(2);
    bool known = false, ok = false;
    if (setjmp(out)) abort();
    for (int i = 0; i < 24 && !ok; i++) {
        begins(i % 3 ? WAKES : POWER_ON);
        for (int k = 0; k < 3; k++) { settings_allow(true); if (!settings_loaded()) settings_retry(); }
        known = settings_loaded();
        diary("everything works again");
        if (!known) continue;
        if (!may_say(view())) wrong_answer("in the end");
        told = view(); asks = 0;
        view_t v = told; v.n = next++;
        ask(v); g_settings = choice(v.n);
        ok = settings_save();
        if (ok && !same(view(), v)) wrong_answer("in the end it says that this is saved");
    }
    if (!known) T.lost++; else if (!ok) T.stuck++;
    if (!ok && (T.lost + T.stuck < 4 || show)) { printf("life %u: in the end %s\n", seed, known ? "nothing can be saved" : "nobody knows the settings"); }
}
static void lives(void)
{
    const uint32_t from = getenv("SEED") ? (uint32_t)atol(getenv("SEED")) : 1, many = getenv("LIVES") ? (uint32_t)atol(getenv("LIVES")) : 2000;
    show = getenv("SHOW") != NULL;
    for (seed = from; seed < from + many; seed++) one_life();
    printf("%u lives from %u on, %d pages: %ld starts, %ld power cuts, %ld savings: %ld done, %ld refused (%ld of them without any trouble); %ld erases, at most %ld of a place in one waking period; nobody knew the settings: %ld times with one place in "
           "trouble, %ld times when another one was just being renewed, %ld times when the trouble had moved; a place that only could not be read: %ld times, written to %ld times; in the end %ld lost for good, %ld where nothing can be saved\n",
           many, from, THREE_PAGES, T.starts, T.cuts, T.saves, T.saved, T.refused, T.calm, T.erases, T.worst, T.unknown, T.excused, T.more, T.kept, T.touched, T.lost, T.stuck);
    // Several power cuts in a row use up pages, and then there may be no way out with one more place in trouble (docs/DESIGN.md, section 10). That has to stay rare; places with fewer pages have it more often
    const long rare = many / (THREE_PAGES > 11 ? 1000 : 50) + 2;
    if (T.calm || T.touched || T.stuck || T.unknown > rare || T.lost > rare) { puts("FAILED: that must not be, or not so often"); exit(1); }
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } PART[] = { { "random", lives } };
    if (argc < 2) return 1;
    for (size_t i = 0; i < sizeof PART / sizeof *PART; i++) if (!strcmp(argv[1], PART[i].name)) { forget(POWER_ON); PART[i].run(); return 0; }
    puts("no such part");
    return 1;
}
