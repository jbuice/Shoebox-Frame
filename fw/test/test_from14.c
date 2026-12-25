// SPDX-License-Identifier: MIT
// What becomes of the owner's settings when a new version is put on trial, kept or given up, and when an older one comes back (docs/DESIGN.md, sections 3, 4, 9 and 10). The older versions are the real ones, taken from git
// by settings.sh: 1.4.0, and with -DOLDER 1.3.0 and 1.2.0 as well. What is right is decided here alone: by what somebody has been told, by what somebody has asked for, and by a look of its own into the flash.
//
// What may go wrong. The power fails at every access that changes something (at a reading it leaves what it leaves right before the next change), in all the ways of simcfg.h, with cells that stay between 0 and 1; or
// everything is written but one cell. And one place at a time is in trouble, from any access on, for some accesses or for good: its reading, its writing, its erasing or several of them fail, everywhere or only in some
// pages, or one cell takes no zero any more.
//
// What has to be true all the same:
//   1. INFO, the answer to a saving and whatever a later start says never contradict each other: what is told is what was told last, or what somebody has asked for since. And once there was a list of photos nobody
//      says any more that there has never been one.
//   2. No version stays unless one place was really erased, written and read back, twice.
//   3. One that does not stay has changed nothing: the version before says the same settings, with the same generation, at its first start. With one place in trouble it says what it would say without the trial.
//   4. One that stays knows the settings after a power cut at any moment, and saves what the owner wants, also with one place in trouble. (Both together: not before the trouble is over.)
//   5. After its first saving no older version says that it knows the settings. (1.2.0 cannot tell: it goes on with the usual ones. docs/RESTORE.md)
//   6. When everything works again the settings are known, or the owner can choose them anew; they can be saved; and all three places get in order.
//
//   test_from14 PART [more]          more: all frames, each kind of trouble from every access on, for every length. (That takes days.) Without it a share of them. SEED=n: other ones, and other flash: for n = 2, 3, 6, 7
//                                    a cell stays undecided even when it is written once more, for n = 4 to 7 an erase that is cut off leaves many like that. TIMES=n: so many times as many cases; FRAMES=1: all frames;
//                                    SHARE=n: one kind of trouble in n. The line of a failure says what to set for the same case alone, and SHOW=1 tells its story, SHOW=2 with each access
#define esp_partition_read        flash_read               // simcfg.h has them; in front of them are those of this file, which decide what goes wrong
#define esp_partition_write       flash_write
#define esp_partition_erase_range flash_erase
#define esp_ota_mark_app_valid_cancel_rollback loader_keeps
#include "simcfg.h"
#undef esp_partition_read
#undef esp_partition_write
#undef esp_partition_erase_range
#undef esp_ota_mark_app_valid_cancel_rollback
#include "formats.h"
#include "../main/guard.h"
#include "../main/settings.h"
#include "../main/three_core.h"
#include <stdarg.h>

// ---- the programs, called as their main.c calls them ----
typedef struct {
    const char *name, *build;
    void (*early)(void), (*init)(void), (*retry)(void), (*adopt)(void);
    bool (*may_read)(void), (*boot)(void), (*confirm)(health_t h, uint32_t up_ms), (*loaded)(void), (*save)(void), (*reset)(void), (*begin)(void);
    uint32_t (*generation)(void);                  // NULL: there is no such thing, and the settings have another format
    photos_t (*photos)(void);
    settings_t *is;
} program_t;
#define PROGRAM(name, build, p) { name, build, p##guard_early, p##settings_init, p##settings_retry, p##guard_adopt, p##guard_settings, p##guard_boot, p##guard_confirm_update, p##settings_loaded, p##settings_save, \
                                  p##settings_reset, p##settings_photos_begun, p##settings_generation, p##settings_photos, &p##g_settings }
extern settings_t v14_g_settings;
void v14_guard_early(void), v14_settings_init(void), v14_settings_retry(void), v14_guard_adopt(void);
bool v14_guard_settings(void), v14_guard_boot(void), v14_guard_confirm_update(health_t h, uint32_t up_ms), v14_settings_loaded(void), v14_settings_save(void), v14_settings_reset(void), v14_settings_photos_begun(void);
uint32_t v14_settings_generation(void);
photos_t v14_settings_photos(void);
enum { V15, V14, V13, V12, ORIGINAL };             // the last one is not ours: it does not look at any of this
#ifdef OLDER
// They keep their settings with ESP-IDF's own library, which knows this about the flash, and forgets nothing at a restart but by this call
esp_err_t esp_partition_read_raw(const esp_partition_t *p, size_t o, void *b, size_t n);
esp_err_t esp_partition_write_raw(const esp_partition_t *p, size_t o, const void *b, size_t n);
uint32_t esp_partition_get_main_flash_sector_size(void) { return 4096; }
uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t *b, uint32_t n) { return crc32_update(crc, b, n); }
extern settings_t v13_g_settings, v12_g_settings;
void v13_guard_early(void), v13_settings_init(void), v13_settings_retry(void), v13_guard_adopt(void), v13_settings_expect(bool something), v13_settings_mark_store_used(void);
bool v13_guard_settings(void), v13_guard_boot(void), v13_guard_confirm_update(health_t h, uint32_t up_ms), v13_settings_loaded(void), v13_settings_save(void), v13_settings_reset(void), v13_settings_store_used(void);
void v12_settings_init(void), v12_settings_retry(void), v12_settings_mark_store_used(void);
bool v12_guard_boot(void), v12_guard_confirm_update(health_t h, uint32_t up_ms, bool going_to_sleep), v12_settings_ok(void), v12_settings_save(void), v12_settings_reset(void), v12_settings_store_used(void);
static bool there_are_photos(void);
static void nothing(void) { }
static bool always(void) { return true; }
static void early_12(void) { nvs_flash_deinit_partition("cfg"); }
static void early_13(void) { nvs_flash_deinit_partition("cfg"); v13_guard_early(); }
static bool may_13(void) { v13_settings_expect(there_are_photos()); return v13_guard_settings(); }
static bool confirm_12(health_t h, uint32_t up_ms) { return v12_guard_confirm_update(h, up_ms, false); }
static bool begin_12(void) { if (v12_settings_ok() && !v12_settings_store_used()) v12_settings_mark_store_used(); return true; }
static bool begin_13(void) { if (v13_settings_loaded() && !v13_settings_store_used()) v13_settings_mark_store_used(); return true; }
static photos_t photos_12(void) { return v12_settings_store_used() ? PHOTOS_IN_USE : PHOTOS_NONE_YET; }
static photos_t photos_13(void) { return v13_settings_store_used() ? PHOTOS_IN_USE : PHOTOS_NONE_YET; }
#endif
static const program_t PROGRAMS[] = { PROGRAM("1.5.0", "0a1b2c3d4", ), PROGRAM("1.4.0", "00000000000000c3", v14_),
#ifdef OLDER
    { "1.3.0", "00000000000000b2", early_13, v13_settings_init, v13_settings_retry, v13_guard_adopt, may_13, v13_guard_boot, v13_guard_confirm_update, v13_settings_loaded, v13_settings_save, v13_settings_reset, begin_13, NULL, photos_13, &v13_g_settings },
    { "1.2.0", "00000000000000a1", early_12, v12_settings_init, v12_settings_retry, nothing, always, v12_guard_boot, confirm_12, v12_settings_ok, v12_settings_save, v12_settings_reset, begin_12, NULL, photos_12, &v12_g_settings },
#endif
};

// ---- what the settings are: a number for each choice. 0: the usual ones, which the owner gets who starts over ----
static settings_t choice(int n)
{
    settings_t s = { .interval_s = 3600, .shuffle = n & 1, .battery_mark = 1, .daily_min = (uint16_t)(n % 1440), .local = { .offset_min = (int16_t)(n / 1440) } };
    if (!n) return (settings_t){ .interval_s = 86400, .battery_mark = 1, .daily_min = 480 };
    snprintf(s.name, sizeof s.name, "choice %d", n);
    return s;
}
static int number(const settings_t *s)
{
    const int n = s->interval_s == 86400 ? 0 : s->daily_min + 1440 * s->local.offset_min;
    const settings_t c = choice(n);
    return memcmp(&c, s, sizeof c) ? -1 : n;
}
static fmt_settings_t in_a_note(int n)
{
    static settings_t s;
    s = choice(n);
    return (fmt_settings_t){ .interval = s.interval_s, .shuffle = s.shuffle, .battery_mark = s.battery_mark, .daily_at = s.daily_min, .zone = s.local.offset_min, .name = s.name };
}
// ---- the frame: its flash, the two halves, what outlives a sleep; and the ledger ----
typedef struct { int version; esp_ota_img_states_t state; uint8_t note[164]; } half_t;
typedef struct {
    uint8_t chip[3][4096], memory[512];
    struct { int s, bit; } weak[MOST_WEAK]; int weaks;
    uint8_t fog[3][4096]; bool foggy[3];
    half_t half[2]; int active;                    // the one that runs, or that the loader starts next
    // told: the choice that somebody was told to be in force, and its generation. asked: wanted since, and there was no answer, or no good one. next: the number that nobody has used yet. saved: version 1.5 has said
    // that something is saved. begun: somebody was told that there is a list of photos
    struct { int told; uint32_t gen; int asked[8], asks, next; bool saved, begun, begun_anew; } ledger;
    bool right[3];                                 // when somebody on trial began to change another place, this one had just been read rightly, or only once not: one access that goes wrong is no reason to go back
    char how[120];                                 // how it came to this
    uint64_t id;                                   // no other one of a case has this number, see collect
} world_t;
static world_t W, Past;                            // the frame as it is (what is in simcfg.h and in the memory of the programs is there while it lives); and as it was before the new version came
_Static_assert(sizeof W.weak == sizeof weak, "as in simcfg.h");
__attribute__((no_sanitize("address"))) static void memory(uint8_t *b, bool back)
{
    char *const part[2][2] = { { __start_rtc_data, __stop_rtc_data }, { __start_rtc_noinit, __stop_rtc_noinit } };
    size_t n = 0;
    for (int i = 0; i < 2; i++) for (char *p = part[i][0]; p < part[i][1]; p++, n++) { assert(n < sizeof W.memory); if (back) *p = (char)b[n]; else b[n] = (uint8_t)*p; }
}
static void keep(world_t *w)
{
    *w = W;
    memcpy(w->chip, chip, sizeof w->chip); memcpy(w->weak, weak, sizeof weak); w->weaks = weaks; memcpy(w->foggy, foggy, sizeof w->foggy);
    for (int s = 0; s < 3; s++) if (foggy[s]) memcpy(w->fog[s], fog[s], 4096);
    memory(w->memory, false);
}
static void put(const world_t *w)
{
    for (int s = 0; s < 3; s++) if (w->foggy[s]) memcpy(fog[s], w->fog[s], 4096); else if (foggy[s]) memset(fog[s], 0, 4096);
    memcpy(foggy, w->foggy, sizeof w->foggy); memcpy(chip, w->chip, sizeof w->chip); memcpy(weak, w->weak, sizeof weak); weaks = w->weaks;
    W = *w;
    if (w->id) dice_ = (uint32_t)(w->id >> 32) | 1;                             // so the same state meets with the same luck, whatever has been looked at before it
    memory(W.memory, true);
}
static int version(void) { return W.half[W.active].version; }
static const program_t *running(void) { return &PROGRAMS[version()]; }
static uint32_t generation(void) { return running()->generation ? running()->generation() : 0; }

#ifdef OLDER
static bool there_are_photos(void) { return W.ledger.begun; }
#endif
typedef struct { world_t *w; int n, room; } list_t;
static world_t *more_room(list_t *l)
{
    if (l->n == l->room) { l->room = l->room ? 2 * l->room : 64; l->w = realloc(l->w, (size_t)l->room * sizeof *l->w); if (!l->w) { puts("no memory"); exit(1); } }
    return &l->w[l->n++];
}

// ---- a look into the flash ----
typedef struct { enum { EMPTY, ZERO, DAMAGED, OLD, ENTRY } is; int seal, sole, tries[3], n; uint32_t gen, given[3]; } page_t;       // OLD: a record of 1.4. seal: so many zeros
static uint32_t get(const uint8_t *b) { uint32_t v; memcpy(&v, b, 4); return v; }
static page_t page(int s, int i)
{
    const uint8_t *b = chip[s] + 256 * i;
    page_t p = { .is = DAMAGED, .seal = 32 - __builtin_popcount(get(b + 252)) };
    int ones = 0;
    for (int k = 0; k < 256; k++) ones += __builtin_popcount(b[k]);
    if (ones == 2048) p.is = EMPTY; else if (ones <= 64) p.is = ZERO;
    const uint32_t head = get(b + 4) == 0x31535050 ? 16 : 32, end = head + (b[12] | b[13] << 8);
    if (get(b) != 0x54534150 || (head == 32 && get(b + 4) != 0x32535050) || end < head + 144 || end > 236 || get(b + end) != crc32_update(0, b, end)) return p;
    p.is = head == 16 ? OLD : ENTRY; p.gen = get(b + 8);
    if (p.is == ENTRY) { p.sole = b[14]; for (int k = 0; k < 3; k++) { p.given[k] = get(b + 16 + 4 * k); p.tries[k] = b[28 + k]; } }
    settings_t s_;
    memcpy(&s_, b + head, sizeof s_);
    p.n = number(&s_);
    return p;
}
static int show;                                   // SHOW=1: the story. 2: also what is written
static __attribute__((format(printf, 1, 2))) void diary(const char *f, ...)
{
    if (!show) return;
    va_list a;
    va_start(a, f); vprintf(f, a); va_end(a); puts("");
    for (int s = 0; s < 3; s++) {
        printf("     %d:", s);
        for (int i = 0; i < 16; i++) {
            const page_t p = page(s, i);
            bool w = false;
            for (int k = 0; k < weaks; k++) w |= weak[k].s == s && weak[k].bit / 2048 == i;
            if (p.is == EMPTY || p.is == ZERO || p.is == DAMAGED) printf(" %s", i == 15 && p.is == DAMAGED ? "t" : p.is == EMPTY ? "." : p.is == ZERO ? "0" : "XX");
            else printf(" %s%u%s=%d", p.is == OLD ? "old" : "", p.gen, p.is == OLD || p.seal == 32 ? "" : p.seal ? "'" : "?", p.n);
            if (p.is == ENTRY && p.sole) printf("s%d", p.sole - 1);
            if (p.is == ENTRY && p.tries[0] + p.tries[1] + p.tries[2]) printf("t%d%d%d", p.tries[0], p.tries[1], p.tries[2]);
            if (w) printf("~");
        }
        printf("%s\n", foggy[s] ? "  (fog)" : "");
    }
}
static char at_what[400];                          // what to set for the same case once more
static size_t add_what(size_t from, const char *name, long n) { snprintf(at_what + from, sizeof at_what - from, "%s%s=%ld", from ? " " : "", name, n); return strlen(at_what); }
static const world_t *begins;                      // what this part of the story has begun with
static __attribute__((noreturn, format(printf, 1, 2))) void broken(const char *f, ...)
{
    va_list a;
    printf("FAILED: "); va_start(a, f); vprintf(f, a); va_end(a); printf("\n  %s; %s\n", at_what, W.how);
    show = 1; diary("  this is there:");
    if (begins) { static world_t b; b = *begins; put(&b); diary("  and this was there before:"); }
    exit(1);
}

// ---- what goes wrong ----
// The accesses to this place (counted from 1, 0 = none) from the one with this number on, n of them (0 = for good). How each kind goes wrong: 0 = not at all, else the way of simcfg.h + 1. A reading from 9 on goes wrong as
// ill.shows there says from 1 on, always at the same address and only in these pages (a bit for each). cell: this one takes no zero any more (counted from 1); dies: and with that the place dies, and takes nothing any more: 1 = at once, 2 = after one more write
typedef struct { int place; long from, n; int reads, writes, erases, pages, cell, dies; } trouble_t;
static const trouble_t NONE;
static trouble_t T, after;                         // after: begins when a version says that it stays
static long touched[3];                            // accesses to each place since the story began
static bool ill_now(int s) { return T.place == s + 1 && touched[s] >= T.from && (!T.n || touched[s] < T.from + T.n); }
static void trouble(int what, int s)               // before each access
{
    wrong.to = 0;
    if (s > 2) return;
    ill[s].shows = 0;
    touched[s]++;
    const int how = !ill_now(s) ? 0 : what == READS ? T.reads : what == WRITES ? T.writes : T.erases;
    if (what == READS && how > WAYS) { ill[s].shows = (uint8_t)(how - WAYS); ill[s].pages = (uint16_t)T.pages; }
    else if (how) { wrong.from = wrong.to = calls + 1; wrong.what = what; wrong.how = how - 1; wrong.where = 1 << s; }
}
static const char *in_words(const trouble_t *t)
{
    static char s[2][140];
    static int k;
    k = !k;
    if (!t->place) snprintf(s[k], sizeof s[k], "no trouble");
    else snprintf(s[k], sizeof s[k], "place %d, from its access %ld on, %ld times: reading %d (pages %x), writing %d, erasing %d, cell %d", t->place - 1, t->from, t->n, t->reads, t->pages, t->writes, t->erases, t->cell);
    return s[k];
}
static const trouble_t KINDS[] = {
    { .reads = 1 }, { .reads = 2 }, { .reads = 3 }, { .reads = 4 }, { .reads = 5 }, { .reads = 6 }, { .reads = 7 }, { .reads = 8 },
    { .writes = 1 }, { .writes = 2 }, { .writes = 3 }, { .writes = 4 }, { .writes = 5 }, { .writes = 6 }, { .writes = 7 }, { .writes = 8 },
    { .erases = 1 }, { .erases = 2 }, { .erases = 3 }, { .erases = 4 }, { .erases = 5 }, { .erases = 6 }, { .erases = 7 }, { .erases = 8 },
    { .reads = 1, .writes = 1, .erases = 1 }, { .writes = 1, .erases = 1 }, { .writes = 2, .erases = 2 }, { .writes = 8, .erases = 8 }, { .writes = 8, .erases = 1 },
    // only in the first page: no answer, blank, zeros, one wrong bit, some, nothing arrives. Everywhere but there: blank. In every page: one wrong bit
    { .reads = 9, .pages = 1 }, { .reads = 10, .pages = 1 }, { .reads = 11, .pages = 1 }, { .reads = 12, .pages = 1 }, { .reads = 13, .pages = 1 }, { .reads = 14, .pages = 1 }, { .reads = 10, .pages = 0xFFFE }, { .reads = 12, .pages = 0xFFFF } };
#define KINDS_ (int)(sizeof KINDS / sizeof *KINDS)

// ---- what a power cut would leave behind, at each access that changes something ----
static list_t *leaves;                             // ... goes in here. NULL: nobody asks
static bool brief;                                 // only what 1.4.0 looks at makes a difference: the beginnings of the three sectors
static bool each_cell;                             // and everything may be written but one cell, whichever it is
static struct { uint64_t *is; size_t n, room; } seen;                              // these have been looked at already
static uint64_t salt = 1;                          // another one, and another part of the cells takes what a cut leaves half done
static uint64_t hash(uint64_t h, const void *p, size_t n) { const uint8_t *b = p; uint64_t v; for (; n >= 8; n -= 8, b += 8) { memcpy(&v, b, 8); h = (h ^ v) * 0x9E3779B97F4A7C15u; h ^= h >> 29; } while (n--) h = (h ^ *b++) * 0x100000001B3u; return h; }
static bool new(uint64_t h)
{
    if (2 * seen.n >= seen.room) {
        const size_t was = seen.room;
        uint64_t *const old = seen.is;
        seen.room = was ? 2 * was : 1 << 16; seen.is = calloc(seen.room, sizeof *seen.is); seen.n = 0;
        if (!seen.is) broken("no memory");
        for (size_t i = 0; i < was; i++) if (old[i]) new(old[i]);
        free(old);
    }
    size_t i = (h |= 1) % seen.room;
    for (; seen.is[i]; i = (i + 1) % seen.room) if (seen.is[i] == h) return false;
    seen.is[i] = h; seen.n++;
    return true;
}
static void forget_seen(void) { if (seen.is) memset(seen.is, 0, seen.room * sizeof *seen.is); seen.n = 0; }
static void collect(void)                          // the world as it is now, unless there was one like it
{
    enum { HEAD = 164 };
    uint64_t h = T.place && !T.n ? hash(7, &T, sizeof T) : 3;
    for (int s = 0; s < 3; s++) h = hash(h, chip[s], brief ? HEAD : 4096);
    for (int i = 0; i < weaks; i++) if (!brief || weak[i].bit < 8 * HEAD) h = hash(h, &weak[i], sizeof *weak);
    for (int s = 0; s < 3; s++) if (foggy[s]) h = hash(h, fog[s], brief ? HEAD : 4096);
    for (int i = 0; i < 2; i++) h = hash(h, &W.half[i].state, sizeof W.half[i].state);
    h = hash(hash(hash(h, &W.active, sizeof W.active), &W.ledger, sizeof W.ledger), W.right, sizeof W.right);
    if (new(h)) { world_t *const w = more_room(leaves); keep(w); w->id = h; }
}
static void cut_here(int what, int s, uint32_t at, const uint8_t *b, uint32_t n)
{
    static world_t w;
    static jmp_buf was;
    static int how;
    if (!leaves) return;
    const long c = calls, ch = changes, wo = wear[s];
    const uint32_t d = dice_;
    W.half[W.active].state = record;
    keep(&w); memcpy(&was, &out, sizeof was);
    for (how = 0; how < CUTS; how++) {
        cut = calls + 1; cut_how = how; dice_ = (uint32_t)hash(hash(salt, chip[s] + at, n < 4096 ? n : 4096), (int[]){ what, s, (int)at, how }, 4 * sizeof(int)) | 1;      // the same for the same moment
        if (!setjmp(out)) { if (what == ERASES) sim_erase(s); else sim_write(s, at, b, n); }
        snprintf(W.how, sizeof W.how, "cut at access %ld, %s place %d at %u (%d)", c + 1, what == ERASES ? "erasing" : "writing", s, at, how);
        collect();
        put(&w);
    }
    // And everything is written but one cell, in the first 32 bytes of a sector: what stands there says how much the rest is worth
    for (uint32_t k = 8 * at; each_cell && what == WRITES && k < 256 && k < 8 * (at + n); k++) if (chip[s][k / 8] >> k % 8 & 1 && !(b[k / 8 - at] >> k % 8 & 1)) {

        for (uint32_t i = 0; i < n; i++) chip[s][at + i] &= b[i];
        chip[s][k / 8] |= (uint8_t)(1 << k % 8);
        snprintf(W.how, sizeof W.how, "cut at writing place %d at %u, all but cell %u of byte %u", s, at, k % 8, k / 8);
        collect();
        put(&w);
    }
    memcpy(&out, &was, sizeof was);
    calls = c; changes = ch; wear[s] = wo; dice_ = d; cut = 0; end = RUNS;
}

// ---- is the storage really proven? What happens to the flash, whatever is said about it ----
static struct { uint8_t stage, rounds; } proof[3]; // 1: something was there, and it has become blank. 2: then the settings in force were written there, whole. 3: ... and read back. A round is over
static struct { int now, before; } wrongly[3];     // so many times in a row the first page of this place has been read wrongly, up to now, and up to the time before
static bool unsteady(int s) { for (int i = 0; i < weaks; i++) if (weak[i].s == s) return true; return foggy[s]; }                       // some cells of this place say now this, now that

// The last thing in this place is whole, sealed, says the same each time, and nothing is missing before it. And no place has anything later
static bool in_order(int s)
{
    uint32_t top = 0, last = 0;
    for (int o = 0; o < 3; o++) for (int i = 0; i < 15; i++) { const page_t p = page(o, i); if ((p.is == OLD || (p.is == ENTRY && p.seal == 32)) && p.gen > top) top = p.gen; }
    for (int i = 0, gap = 0; i < 15; i++) {
        const page_t p = page(s, i);
        if (p.is == EMPTY) { gap = 1; continue; }
        if (p.is == ZERO) return false;            // (it was about to be erased)
        last = !gap && (p.is == OLD || (p.is == ENTRY && p.seal == 32)) ? p.gen : 0;
    }
    return last && last == top && !unsteady(s);
}
// The version before finds in this place what it has left there: for 1.4.0 that is one record, for 1.5.0 whatever says the same, for the older ones everything
static bool as_left(int s)
{
    const int old = W.half[0].version;
    const page_t p = page(s, 0);
    if (unsteady(s)) return false;
    return old == V14 ? p.is == OLD && p.gen == W.ledger.gen && p.n == W.ledger.told : old == V15 ? in_order(s) : !memcmp(chip[s], Past.chip[s], 4096);
}
static void begins_to_change(int s) { if (leaves && as_left(s)) for (int o = 0; o < 3; o++) W.right[o] = o == s || wrongly[o].now < 2; }
static bool blank_now(int s) { for (int i = 0; i < 4096; i++) if (chip[s][i] != 0xFF) return false; return true; }
static bool has_it(int s) { const page_t p = page(s, 0); return (p.is == OLD || (p.is == ENTRY && p.seal == 32)) && p.n == W.ledger.told; }

esp_err_t esp_partition_read(const esp_partition_t *p, size_t o, void *b, size_t n);
esp_err_t esp_partition_write(const esp_partition_t *p, size_t o, const void *b, size_t n);
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t o, size_t n);
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void);
#ifdef OLDER
esp_err_t esp_partition_read_raw(const esp_partition_t *p, size_t o, void *b, size_t n) { return esp_partition_read(p, o, b, n); }
esp_err_t esp_partition_write_raw(const esp_partition_t *p, size_t o, const void *b, size_t n) { return esp_partition_write(p, o, b, n); }
#endif
esp_err_t esp_partition_read(const esp_partition_t *p, size_t o, void *b, size_t n)
{
    const int s = p == &P ? (int)(o / 4096) : NOTE;
    trouble(READS, s);
    const int e = flash_read(p, o, b, n);
    if (s < 3 && o % 4096 < 164) {
        const bool right = !e && !memcmp(b, chip[s] + o % 4096, n);
        if (o % 4096 == 0) wrongly[s].before = wrongly[s].now;
        wrongly[s].now = right && (o % 4096 == 0 || !wrongly[s].now) ? 0 : wrongly[s].before + 1;          // (it may be read in pieces)
        if (right && proof[s].stage == 2) { proof[s].stage = 3; proof[s].rounds++; }
    }
    return e;
}
esp_err_t esp_partition_write(const esp_partition_t *p, size_t o, const void *b, size_t n)
{
    const int s = (int)(o / 4096), cell = T.cell - 1;
    const uint32_t at = (uint32_t)o % 4096;
    uint8_t c[4096];
    if (at < 164) begins_to_change(s);
    cut_here(WRITES, s, at, b, (uint32_t)n);
    trouble(WRITES, s);
    if (ill_now(s) && T.dies < 0 && ++T.dies == 0) T.writes = T.erases = 1;
    if (T.cell && ill_now(s) && cell / 8 >= (int)at && cell / 8 < (int)(at + n) && chip[s][cell / 8] & 1 << cell % 8) {
        memcpy(c, b, n); c[cell / 8 - (int)at] |= (uint8_t)(1 << cell % 8);
        if (T.dies && memcmp(b, c, n)) { T.cell = 0; T.dies = -T.dies; if (!++T.dies) T.writes = T.erases = 1; }
        b = c;
    }
    const int e = flash_write(p, o, b, n);
    if (show > 1) diary("      access %ld, %ld of place %d: %zu bytes are written at %u%s", calls, touched[s], s, n, at, e ? ", and it says no" : "");
    if ((proof[s].stage == 1 || proof[s].stage == 2) && at < 256) proof[s].stage = has_it(s) ? 2 : proof[s].stage == 1 && page(s, 0).is != ZERO;       // (what is written over before anybody has read it does not count)
    return e;
}
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t o, size_t n)
{
    const int s = (int)(o / 4096);
    begins_to_change(s);
    cut_here(ERASES, s, 0, NULL, 4096);
    trouble(ERASES, s);
    const bool was = page(s, 0).is != EMPTY;
    const int e = flash_erase(p, o, n);
    if (show > 1) diary("      access %ld, %ld of place %d: erased%s", calls, touched[s], s, e ? ", and it says no" : "");
    proof[s].stage = was && blank_now(s);
    return e;
}
static list_t *then;                               // from the moment on in which a version says that it stays, power cuts leave their states here
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void)
{
    if (record != ESP_OTA_IMG_VALID && proof[0].rounds < 2 && proof[1].rounds < 2 && proof[2].rounds < 2 && version() == V15) broken("1.5.0 stays, and no place was erased, written and read back twice");
    if (leaves || then) {                          // the power fails now: the loader has nothing about this half any more, and starts the other one. Or what it has is torn. Or it says already that this one stays
        static world_t w;
        if (then) leaves = then;
        W.half[W.active].state = record;
        keep(&w);
        for (int i = 0; i < 3; i++) {
            W.half[W.active].state = (int[]){ ESP_OTA_IMG_ABORTED, 0x0F0F, ESP_OTA_IMG_VALID }[i];
            if (!i) W.active = !W.active;
            snprintf(W.how, sizeof W.how, "cut while the loader's record is written (%d)", i);
            collect();
            put(&w);
        }
    }
    const esp_err_t e = loader_keeps();
    if (record == ESP_OTA_IMG_VALID && after.place) { T = after; after = NONE; memset(touched, 0, sizeof touched); }
    return e;
}

// ---- what is said ----
static struct { long infos, unknown, limit; } said;
static int limit = -1;                             // a known limit (DESIGN.md, section 10): this version may tell now what it has left itself, though somebody has saved something since. See older_instead and there_and_back
static void info(void)                             // a computer asks. What it is told now has to stay true
{
    const program_t *const v = running();
    said.infos++;
    if (!v->loaded()) { said.unknown++; return; }
    const int n = number(v->is);
    if (version() == V12 && !n) return;            // nothing of its own is there, and it takes that for a frame on which nobody has ever chosen anything
    if (!v->generation && T.place) return;         // (what it makes of a place in trouble is its own affair: it only has to be the same as without the trial)

    bool may = n == W.ledger.told;
    for (int i = 0; i < W.ledger.asks; i++) may |= n == W.ledger.asked[i];
    const bool since = W.ledger.saved && v != &PROGRAMS[V15];
    if (version() == limit) said.limit += !may || since;
    else if (!may) broken("%s says that choice %d is in force, and choice %d was told before", v->name, n, W.ledger.told);
    else if (since) broken("%s says that it knows the settings (choice %d), and version 1.5 has saved something since", v->name, n);
    if (v->photos() == PHOTOS_IN_USE) W.ledger.begun = true; else if (W.ledger.begun) broken("%s says that there has never been a list of photos, and there is one", v->name);
    W.ledger.told = n; W.ledger.gen = generation(); W.ledger.asks = 0;
}
static bool wants(int n)                           // the owner chooses something else; 0: starts over. true: it is saved
{
    const program_t *const v = running();
    if (n && !v->loaded()) return false;           // (the page offers nothing but to start over)
    bool twice = false;
    for (int i = 0; i < W.ledger.asks; i++) twice |= W.ledger.asked[i] == n;
    if (!twice) { assert(W.ledger.asks < 8); W.ledger.asked[W.ledger.asks++] = n; }
    if (!n && v != &PROGRAMS[V15]) W.ledger.saved = false;
    W.ledger.begun_anew = false;
    if (n) *v->is = choice(n);
    const bool ok = n ? v->save() : v->reset();
    if (ok && (!v->loaded() || number(v->is) != n)) broken("%s says that choice %d is saved, and then it does not say that it is in force", v->name, n);
    info();
    if (ok && v == &PROGRAMS[V15]) W.ledger.saved = true;
    W.ledger.begun_anew = ok && !n;
    return ok;
}

// ---- a waking period ----
static struct { int pass, n; bool done, ok; } wish = { .pass = -1 };               // in this pass, counted from the one in which it stays, the owner chooses this
static bool confirmed;
enum { PASS_MS = 200 };
// What the loader does first: a version that was on trial, and has not said that it stays, is never started again. (A torn record says nothing to it: it starts that one as if nothing were)
static void loader(void) { if (W.half[W.active].state == ESP_OTA_IMG_PENDING_VERIFY) { W.half[W.active].state = ESP_OTA_IMG_ABORTED; W.active = !W.active; } }
static int live(start_t how, int passes)           // so many passes of the main loop; a version on trial goes on until that is decided, and then as many more, 0 = ends right then. -> RUNS, POWER_CUT, WENT_BACK, RESTARTED
{
    static int i;
    static uint32_t ms, tried;
    static half_t *h;
    static const program_t *v;
    loader();
    if (version() == ORIGINAL) return RUNS;
    h = &W.half[W.active]; v = running();
    forget(how);
    strcpy(build, v->build); memcpy(chip[NOTE], h->note, sizeof h->note);
    if (h->state == ESP_OTA_IMG_NEW) h->state = ESP_OTA_IMG_PENDING_VERIFY;
    record = h->state;
    why = how == WAKES ? ESP_RST_DEEPSLEEP : how == POWER_ON ? ESP_RST_POWERON : ESP_RST_SW; woken = how == WAKES ? WAKE_TIMER : WAKE_RESET;
    confirmed = false; wish.done = wish.ok = false;
    if (!setjmp(out)) {
        now_us = 300000;
        v->early(); if (v->may_read()) v->init();
        v->boot();
        tried = 300;
        for (i = 0, ms = 300; (!confirmed || i < passes) && ms < 30000; ms += PASS_MS) {
            now_us = ms * 1000LL;
            info();                                // the computer has its turn first
            if (i == wish.pass && confirmed && !wish.done) { wish.done = true; wish.ok = wants(wish.n); }
            if (!v->loaded() && ms - tried > 5000) { tried = ms; v->retry(); }
            if (!confirmed) confirmed = v->confirm((health_t){ .store = true, .settings = v->loaded(), .tasks = true, .usb = true }, ms);
            if (confirmed && passes) { v->adopt(); v->begin(); i++; }
        }
        info();
    }
    h->state = record;
    if (end == WENT_BACK) { h->state = ESP_OTA_IMG_INVALID; W.active = !W.active; }
    wish.pass = -1;
    return end;
}
static bool period(start_t how, bool wishes)       // four passes. With a wish of the owner in the second one: is it granted? Else: does the frame know the settings at the end?
{
    if (wishes) { wish.pass = 1; wish.n = W.ledger.next++; }
    live(how, 4);
    if (version() == ORIGINAL) return false;
    return wishes ? wish.ok : running()->loaded();
}
static void new_version(int v)                     // an installer puts it into the other half, with a note of what the present one has said last
{
    const bool first = version() == ORIGINAL;
    fmt_note_t n = { .kind = first ? 1 : 2, .build = PROGRAMS[v].build, .records = first ? 0 : 9, .spare = 255, .witness = 255, .settings_gen = W.ledger.gen, .settings = in_a_note(W.ledger.told) };
    uint8_t b[4096];
    // 1.3 and 1.2: a sector that they can do without, which is blank or says itself that it does not count, and the one that they have written into last (web/src/note.js, oldSettings)
    if (!first && !running()->generation) {
        for (int i = 0; i < 3; i++) {
            if (blank_now(i) || get(chip[i]) == 0x54534150) { if (n.spare == 255) n.spare = i; }
            else if (n.witness == 255 || get(chip[i] + 4) > get(chip[n.witness] + 4)) n.witness = i;
        }
        if (n.spare == 255 || n.witness == 255) broken("the page finds no sector that %s can do without", running()->name);
        n.witness_crc = fmt_crc(chip[n.witness], 4096);
    }
    memcpy(n.mac, mac, 6);
    format_note(b, &n);
    W.active = !W.active;
    W.half[W.active].version = v; W.half[W.active].state = ESP_OTA_IMG_NEW; memcpy(W.half[W.active].note, b, sizeof W.half[0].note);
}

static void calm_world(void) { calm(); limit = -1; T = after = NONE; for (int s = 0; s < 4; s++) ill[s].shows = 0; memset(touched, 0, sizeof touched); memset(proof, 0, sizeof proof); leaves = then = NULL; wish.pass = -1; }

// ---- frames as they are before the new version comes, written by the programs themselves ----
enum { AILING = 2, NEW_FRAME = 8, PRESENT, LONGER, OLD_ONES, WORN = OLD_ONES + 9, PASTS };             // from this number on: with one place that is ill; nothing of ours; 1.5.0 itself; 1.2.0 and 1.3.0; 1.5.0 with one that is ill
static const char *const PAST[PASTS] = {
    "1.4.0, as an installer has left it", "1.4.0, after some savings", "1.4.0, one place is blank", "1.4.0, one place is damaged", "1.4.0, one place has died, and shows an older copy",
    "1.4.0, one place has died while it was written", "1.4.0, one place cannot be read", "1.4.0, one place cannot be erased, and shows the right copy", "a first installation", "1.5.0 itself",
    "1.5.0 itself, after a later version with longer records", "1.2.0, first settings", "1.2.0, some savings", "1.2.0, its first sector is full", "1.2.0, after years", "1.3.0, first settings", "1.3.0, other settings",
    "1.3.0, other settings twice", "1.3.0 after 1.2.0, nothing chosen since", "1.3.0 after 1.2.0, other settings", "1.5.0 itself, one place takes nothing any more" };
static const struct { int from, saves, then; } OLD_ONE[] = { { V12, 1, 0 }, { V12, 4, 0 }, { V12, 25, 0 }, { V12, 333, 0 }, { V13, 1, 0 }, { V13, 2, 0 }, { V13, 3, 0 }, { V12, 3, 1 }, { V12, 25, 2 } };
static trouble_t ailing;                           // what does not work on it any more
static void begin_with(int v, int told, uint32_t gen, bool begun)                     // this version is there and confirmed, nothing in the other half
{
    W.half[0] = (half_t){ .version = v, .state = ESP_OTA_IMG_VALID }; W.half[1] = (half_t){ .version = ORIGINAL }; W.active = 0;
    W.ledger.told = told; W.ledger.gen = gen; W.ledger.begun = begun; W.ledger.next = 101;
}
static void past(int h, int d)                     // d: this place, or how full its places are
{
    calm_world(); weaks = 0; memset(fog, 0, sizeof fog); memset(foggy, 0, sizeof foggy); memset(chip, 0xFF, sizeof chip); memset(&W, 0, sizeof W);
    ailing = NONE;
    if (h >= OLD_ONES && h < WORN) {
        begin_with(OLD_ONE[h - OLD_ONES].from, 0, 0, false);
        if (!period(POWER_ON, false)) broken("the past cannot begin");
        for (int i = 0; i < OLD_ONE[h - OLD_ONES].saves; i++) if (!period(RESTARTS, true)) broken("the past cannot begin");
        if (OLD_ONE[h - OLD_ONES].then) { W.half[0].version = V13; if (!period(POWER_ON, false) || (OLD_ONE[h - OLD_ONES].then > 1 && !period(RESTARTS, true))) broken("the past cannot go on"); }
        return;
    }
    if (h == NEW_FRAME) {
        for (int i = 0; i < 3; i++) format_place(chip[i], i, &(fmt_record_t){ .generation = 1, .photos = 1, .settings = in_a_note(0) });
        begin_with(ORIGINAL, 0, 1, false);
        return;
    }
    for (int i = 0; i < 3; i++) format_settings(chip[i], &(fmt_record_t){ .generation = 1, .photos = 2, .settings = in_a_note(100) });
    begin_with(V14, 100, 1, true);
    for (int i = 0; h && i < 4; i++) if (!period(RESTARTS, true)) broken("the past cannot begin");
    if (h == 4 || h == 5) {
        ailing = T = (trouble_t){ .place = d + 1, .from = 1, .writes = h == 4 ? 1 : 8, .erases = h == 4 };           // 5: it is blank, and takes only some of the cells
        for (int saved = 0, i = 0; saved < 2; saved += period(WAKES, true)) if (++i > 9) broken("the past cannot begin: %s, place %d", PAST[h], d);
    }
    if (h == 2) memset(chip[d], 0xFF, 4096);
    if (h == 3) for (int i = 0; i < 160; i += 7) chip[d][i] ^= 0x11;
    if (h == 6) ailing = (trouble_t){ .place = d + 1, .from = 1, .reads = 1, .writes = 1, .erases = 1 };
    if (h == 7) ailing = (trouble_t){ .place = d + 1, .from = 1, .writes = 1, .erases = 1 };
    if (h == PRESENT || h == LONGER || h == WORN) {
        new_version(V15);
        if (live(RESTARTS, 4) != RUNS || version() != V15) broken("the past cannot go on");
        W.half[0] = W.half[1]; W.half[1].version = ORIGINAL; W.active = 0;
        if (h == WORN) ailing = T = (trouble_t){ .place = d + 1, .from = 1, .writes = 1, .erases = 1 };
        for (int i = 0; i < (h == WORN ? 15 : d); i++) if (!period(i % 3 ? WAKES : POWER_ON, true)) broken("the past cannot go on");
    }
    // The last entry of each place once more, with 40 bytes behind what 1.5.0 knows, as the first one that a later version has written
    if (h == LONGER) for (int s = 0; s < 3; s++) for (int i = 14; i >= 0; i--) if (page(s, i).is == ENTRY) {
        uint8_t *const b = chip[s];
        memmove(b, b + 256 * i, 256); memset(b + 256, 0xFF, 4096 - 512);
        b[12] = 184; for (int k = 0; k < 40; k++) b[32 + 144 + k] = (uint8_t)(0x35 * (k + 1));
        fmt_put(b + 216, fmt_crc(b, 216), 4);
        break;
    }
    T = ailing;
}

// ---- what comes after it ----
static struct { long trials, kept, states, comebacks, unavoidable, unknown, starts; } count;
static bool more;
static int share = 1, frames = 1;                  // without `more`: one kind of trouble in so many, or one cell, or one way there and back; and one frame in so many
static int times = 1;                              // see TIMES
static int env(const char *name, int otherwise) { const char *s = getenv(name); return s ? atoi(s) : otherwise; }
static uint32_t luck;                              // chance, but always the same one for the same case
static void begin_case(const long *c, size_t n) { dice_ = luck = (uint32_t)hash(salt, c, n) | 1; }
static int any(int n) { luck ^= luck << 13; luck ^= luck >> 17; luck ^= luck << 5; return (int)((luck >> 7) % (uint32_t)n); }
static bool pick(int one_in) { return any(one_in) < times || more; }
// The same for one of the states that a case leaves behind: it does not depend on how many others there were before it
static bool chosen(const world_t *w, int what, int one_in) { return more || (int)((hash(w->id, &what, sizeof what) >> 24) % (uint64_t)one_in) < times; }
static const int MOOD[] = { 0, 1, 2, 6 };          // what cells between 0 and 1 say, see simcfg.h
enum { SOON = 8, LATE = 140 };                     // so many starts at most until everything is in order: nothing has gone wrong but the power; or a place may look as if it only read badly, for 64 starts
static bool odd(const world_t *w) { return w->weaks || w->foggy[0] || w->foggy[1] || w->foggy[2]; }

static list_t first;
static void all_works(void) { T = NONE; for (int s = 0; s < 3; s++) ill[s].shows = 0; }
// 1.5.0 is there to stay, and everything works: it knows the settings at once, saves what the owner wants, and has all three places in order after so many starts at most
static void all_is_well(start_t how, int starts)
{
    diary("    everything works, and 1.5.0 starts %s", how == POWER_ON ? "after a power failure" : how == RESTARTS ? "again, and remembers" : "from its sleep");
    if (!period(how, true)) broken("everything works, and 1.5.0 %s", settings_loaded() ? "does not save anything" : "does not know the settings");
    for (int i = 0; settings_places() < 3; i++) {
        if (i == starts) broken("everything works, and after %d starts only %d places are in order", starts, settings_places());
        if (i >= count.starts) count.starts = i + 1;
        if (mood) mood = 6;                        // (that a cell says the same at the same moment of each start is only the first one's bad luck)
        if (!period(WAKES, false)) broken("everything works, and 1.5.0 has forgotten the settings");
    }
    if (!period(RESTARTS, true)) broken("everything is in order, and 1.5.0 does not save anything");
}

static void starts_over(void) { wish.pass = 1; wish.n = 0; live(WAKES, 4); }
static void choose_anew(void)                      // nobody knows the settings. (With cells that say something else each time the answer can be no, and it has to be asked for once more)
{
    for (int i = 0; !running()->loaded(); i++) { if (i == 6) broken("everything works, nobody knows the settings, and the owner cannot choose them anew"); starts_over(); }
}

typedef struct { bool known[6]; int n[6]; uint32_t gen; } old_t;                     // what the version before says at its first six starts
static old_t old_says(int starts, int m)
{
    old_t o = { .gen = 0 };
    for (int i = 0; i < starts; i++) {
        mood = m; dice_ = 77 + (uint32_t)i;        // (the same luck with and without the trial)
        o.known[i] = period(i ? WAKES : POWER_ON, false);
        if (o.known[i]) { o.gen = generation(); o.n[i] = number(running()->is); }
    }
    return o;
}
// The trial is over, 1.5.0 has not stayed, and the version before starts. on: this trouble goes on, and was is what the version before would say then without the trial. NULL: everything works
static void old_is_back(const world_t *w, const trouble_t *on, const old_t *was)
{
    const int old = w->half[0].version;
    count.states++;
    if (old == ORIGINAL) return;
    const char *const name = PROGRAMS[old].name;
    if (on && (on->reads == 8 || on->reads == 13) && odd(w)) return;                  // (some wrong bits, others each time, and other cells that say now this, now that: what it finds then is chance)
    // 1.2.0 with trouble where its own settings are: with one wrong bit it says that nobody has ever chosen anything, or it does not. That is chance, also without a trial (finding Q5 of an earlier review)
    for (int i = 0; on && old == V12 && i < 4096; i++) if (Past.chip[on->place - 1][i] != 0xFF) return;

    for (int k = 0; k < (odd(w) ? 4 : 1); k++) {
        put(w); calm_world(); begins = w; loader();
        const uint32_t gen = W.ledger.gen;
        bool excused = false;                      // two places are out of order: one was being written when another one, which had just been in order, began to be in trouble. Nobody can help that
        if (on) { T = *on; T.from = 1; for (int s = 0; s < 3; s++) excused |= s + 1 != T.place && !as_left(s) && w->right[T.place - 1]; }
        count.comebacks++;
        diary("    %s comes back; %s", name, on ? in_words(on) : "everything works");
        const old_t now = old_says(on ? 6 : 2, MOOD[k]);
        for (int i = 0; i < (on ? 6 : 2); i++) if ((!on || was->known[i]) && !now.known[i]) {
            if (excused) { count.unavoidable++; break; }
            broken("%s is back, and does not know its settings at start %d; %s", name, i + 1, on ? in_words(on) : "everything works");
        }
        if (old == V14 && now.gen && now.gen != gen && !(on && was->gen == now.gen)) broken("%s is back, and says generation %u instead of %u", name, now.gen, gen);
        for (int i = 0; i < (on ? 6 : 2); i++) if (now.known[i] && now.n[i] != w->ledger.told && !(on && was->known[i] && was->n[i] == now.n[i])) broken("%s is back, and says choice %d instead of %d; %s", name, now.n[i], w->ledger.told, on ? in_words(on) : "everything works");

        if (!on && (!period(RESTARTS, true) || !period(RESTARTS, false))) broken("%s is back, everything works, and it does not keep what the owner wants", name);
        if (!on && old == V15) all_is_well(RESTARTS, LATE);
    }
}
// The program of 1.5.0 is damaged, and the loader takes the older one, for so many starts. What it says is looked at in `info`. t: the trouble that there was in the first seconds of 1.5.0. After that 1.2.0 and 1.3.0 may still
// have what they have left, for the old sector gets its turn at the next start of 1.5.0 (DESIGN.md, section 10)
static void older_instead(const world_t *w, const trouble_t *t, int starts)
{
    if (w->half[w->active].state != ESP_OTA_IMG_VALID || w->half[!w->active].state != ESP_OTA_IMG_VALID || w->half[!w->active].version == ORIGINAL) return;
    for (int k = 0; k < (odd(w) ? 4 : 1); k++) {
        put(w); calm_world(); begins = w; W.active = !W.active;
        if (t->place && !running()->generation) limit = version();
        diary("    %s starts instead", running()->name);
        count.comebacks++;
        for (int i = 0; i < starts; i++) { mood = MOOD[k]; period(i ? WAKES : POWER_ON, false); }
    }
}
// Two places are out of order, so it can be that nobody knows the settings: one was being written when the power failed, and has a cell that stays undecided even when it is written once more; or what the trouble has left in
// its place between 0 and 1 says something else now than when it was read back. And right after an update of 1.2 or 1.3 only one place has them, and then two: one of these is enough (DESIGN.md, section 10)
static bool two_out(const trouble_t *t)
{
    int well = 0;
    bool half = false;
    for (int s = 0; s < 3; s++) if (s != t->place - 1) { well += in_order(s); half |= soft && unsteady(s); }
    if (W.half[0].version == V13 || W.half[0].version == V12) return well < 2 && (t->place || half);
    return well < 2 && t->place && (half || (mood && unsteady(t->place - 1)));
}
// 1.5.0 has stayed, or its loader starts it as if it had. Then the power fails, in this state. t: the trouble that there was. If it is one for good it goes on for a while
static void after_a_cut(const world_t *w, const trouble_t *t)
{
    if (w->active == 0) { old_is_back(w, NULL, NULL); return; }
    count.states++;
    for (int k = 0; k < (odd(w) ? 8 : 2); k++) for (int still = t->place && !t->n; still >= 0; still--) {
        const start_t how = k & 1 ? RESTARTS : POWER_ON;
        put(w); calm_world(); begins = w;
        mood = MOOD[k / 2];
        bool two = two_out(t);
        if (still) {
            diary("    1.5.0 starts, and %s", in_words(t));
            T = *t; T.from = 1;
            for (int i = 0; i < 3; i++) count.unknown += !period(i ? WAKES : how, i > 0) && !settings_loaded();
            all_works();
            if (W.active == 0) continue;           // (the loader's record was torn, so it was on trial once more, and has gone back)
            two |= two_out(t);
        } else if (w->half[1].state != ESP_OTA_IMG_VALID) {                          // so it is now. If it goes back, because its own entry says something else each time, the version before has everything
            period(how, false);
            if (W.active == 0) { if (W.half[0].version != ORIGINAL && (!period(WAKES, false) || !period(RESTARTS, true))) broken("1.5.0 was on trial once more and has gone back, and %s does not know its settings", running()->name); continue; }
        }

        if (two && !period(still ? WAKES : how, false)) { count.unavoidable++; choose_anew(); }
        all_is_well(still || two ? WAKES : how, t->place ? LATE : SOON);
    }
    older_instead(w, t, 6);
}

// ---- on trial, with cuts and with trouble ----
static old_t Was[3][KINDS_];                       // what the version before says without a trial, with this trouble
static long one_trial(const world_t *before, const trouble_t *t, const old_t *was, bool cuts)     // -> so many accesses to the place in trouble
{
    put(before); calm_world(); begins = before;
    new_version(V15);
    T = *t; first.n = 0; leaves = cuts ? &first : NULL; count.trials++;
    brief = Past.half[0].version == V14; each_cell = !t->place || pick(10);
    diary("  on trial: %s", in_words(t));
    live(RESTARTS, 0);
    const trouble_t is = T, *const on = t->place && !t->n ? &is : NULL;              // (it may have become worse)
    const long n = t->place ? touched[t->place - 1] : 0;
    if (W.half[1].state == ESP_OTA_IMG_VALID) count.kept++; else { leaves = &first; strcpy(W.how, "no cut"); collect(); }
    leaves = NULL;
    for (int i = 0; i < first.n; i++) {
        const world_t *const w = &first.w[i];
        const int s = w->half[1].state;
        if (w->active == 1 && s != ESP_OTA_IMG_PENDING_VERIFY && s != ESP_OTA_IMG_NEW) { after_a_cut(w, t); continue; }
        old_is_back(w, NULL, NULL);
        if (on) old_is_back(w, on, was);
        // Or some trouble begins just now
        for (int p = 0; p < 3 && !t->place; p++) for (int k = 0; k < KINDS_; k++) if (Past.half[0].version != ORIGINAL && chosen(w, 100 * p + k, 30)) { trouble_t u = KINDS[k]; u.place = p + 1; old_is_back(w, &u, &Was[p][k]); }
    }
    each_cell = false;
    return n;
}
typedef void part_t(const world_t *before, int h, int d);
static void each_past(int from, int to, part_t *part)                                 // the same with each of these frames
{
    for (int h = from; h <= to; h++) for (int d = 0, n = h == PRESENT || h == LONGER ? 24 : (h >= AILING && h < NEW_FRAME) || h == WORN ? 3 : 1; d < n; d += n > 3 && !more && !getenv("DEAD") ? 1 + rand() % 12 : 1) {
        if (h != env("PAST", h) || d != env("DEAD", d)) continue;
        begin_case((long[]){ h, d }, 2 * sizeof(long));
        if (!pick(frames) && !getenv("PAST")) continue;                          // (asked in this order everywhere, or the same case alone would have other luck)
        memset(&count, 0, sizeof count); said.limit = 0; forget_seen();
        begins = NULL;
        at_what[0] = 0;
        past(h, d);
        add_what(add_what(add_what(0, "SEED", (long)salt), "PAST", h), "DEAD", d);
        keep(&Past);
        part(&Past, h, d);
        printf("  %s", PAST[h]);
        if (n > 1) printf(" (%d)", d);
        printf(": %ld trials, %ld times 1.5.0 stayed, %ld states left behind, the older version started %ld times", count.trials, count.kept, count.states, count.comebacks);
        if (count.unavoidable) printf(", %ld times with two places out of order", count.unavoidable);
        if (count.unknown) printf(", %ld times nobody knew the settings for a while", count.unknown);
        if (said.limit) printf(", %ld times a known limit", said.limit);
        if (count.starts) printf(", in order after %ld starts at most", count.starts);
        puts("");
    }
}
static const long LENGTH[] = { 0, 1, 2, 3, 5, 9, 17, 40, 100 };
static int wished;                                 // in this pass the owner wants something, 0 = never
// Every kind of trouble in every place, for each of these lengths, from any access on. f does one of them and says how many accesses there were
static void each_trouble(int d, long f(const world_t *before, const trouble_t *t, int k), const world_t *before, int step)
{
    step = env("STEP", step);
    const size_t frame = strlen(at_what);
    for (int p = 0; p < 3; p++) for (int k = 0; k < KINDS_; k++) for (size_t l = 0; l < sizeof LENGTH / sizeof *LENGTH; l++) {
        if ((d >= 0 && p != d) || p != env("PLACE", p) || k != env("KIND", k) || LENGTH[l] != env("LENGTH", (int)LENGTH[l])) continue;
        begin_case((long[]){ Past.half[0].version, d, wished, p, k, LENGTH[l] }, 6 * sizeof(long));
        if (!pick(share * (Past.half[0].version == V15 ? 5 : 1)) && !getenv("KIND")) continue;              // (1.5.0 looks at all of every place, and that takes longer)
        trouble_t t = KINDS[k];
        t.place = p + 1; t.n = LENGTH[l];
        for (long n = 1 << 30, from = env("FROM", more ? 1 : 1 + rand() % step); from <= n; from += more ? 1 : 1 + rand() % step) {
            t.from = from;
            begin_case((long[]){ Past.half[0].version, d, wished, p, k, t.n, from }, 7 * sizeof(long));
            add_what(add_what(add_what(add_what(frame, "PLACE", p), "KIND", k), "LENGTH", t.n), "FROM", from);
            n = f(before, &t, k);
            if (getenv("FROM")) break;
        }
    }
    at_what[frame] = 0;
}
static long with_trouble(const world_t *before, const trouble_t *t, int k) { return one_trial(before, t, &Was[t->place - 1][k], true); }
static void on_trial(const world_t *before, int h, int d)
{
    const bool ours = Past.half[0].version != ORIGINAL;
    const old_t now = old_says(6, 0);
    begin_case((long[]){ h, d }, 2 * sizeof(long));
    if (ours && !now.known[5]) return;             // two places are out of order, and it does not know its own settings
    if (ailing.place) { one_trial(before, &ailing, &now, true); if (count.kept && h != 7) broken("a place does not work, and 1.5.0 stays"); return; }
    for (int p = 0; p < 3; p++) for (int k = 0; ours && k < KINDS_; k++) { put(before); calm_world(); T = KINDS[k]; T.place = p + 1; Was[p][k] = old_says(6, 0); }
    if (env("KIND", -1) < 0) { one_trial(before, &NONE, NULL, true); if (!count.kept) broken("everything works, and 1.5.0 does not stay"); }
    each_trouble(h >= AILING && h < NEW_FRAME ? d : -1, with_trouble, before, 150 / times + 1);                 // (else two places would be out of order)
}
static void trial(void) { each_past(0, LONGER, on_trial); each_past(WORN, WORN, on_trial); }

// One cell takes no zero any more: each one of the record. Or the place dies right then, and takes nothing any more
static void one_cell(const world_t *before, int h, int d)
{
    const size_t frame = strlen(at_what);
    for (int dies = 0; dies < 3; dies++) for (int k = 0; k < 8 * 164; k++) if (k == env("CELL", k) && dies == env("DIES", dies) && !(before->chip[(d + 1) % 3][k / 8] >> k % 8 & 1)) {
        begin_case((long[]){ d, k, dies }, 3 * sizeof(long));
        if (!pick(share) && !getenv("CELL")) continue;
        const trouble_t t = { .place = d + 1, .from = 1, .cell = k + 1, .dies = dies };
        put(before); calm_world(); T = t;
        if (dies) T = (trouble_t){ .place = d + 1, .from = 1, .writes = 1, .erases = 1 };
        const old_t was = old_says(6, 0);
        add_what(add_what(frame, "CELL", k), "DIES", dies);
        one_trial(before, &t, &was, more);
    }
    (void)h;
    at_what[frame] = 0;
    if (count.kept) broken("a cell of the record does not work, and 1.5.0 stays");
}
static void cells(void) { each_past(1, 3, one_cell); }

// ---- it stays ----
static void stays(const world_t *before, const trouble_t *t)                          // ... and what a power cut would leave since then goes into `first`. The trouble begins when it stays
{
    put(before); calm_world(); begins = before;
    new_version(V15);
    after = *t; first.n = 0; then = &first; brief = false; count.trials++; count.kept++;
    if (wished) { wish.pass = wished; wish.n = W.ledger.next++; }
    diary("  it stays, and then: %s", in_words(t));
    live(RESTARTS, 4);
    leaves = then = NULL;
    strcpy(W.how, "no cut");
    if (W.half[1].state != ESP_OTA_IMG_VALID) broken("everything works, and 1.5.0 does not stay");
    if (!settings_loaded() && !two_out(t)) broken("1.5.0 has stayed, and does not know the settings; %s", in_words(t));
    if (wished && !wish.ok && !two_out(t)) broken("1.5.0 has stayed, and does not save what the owner wants; %s", in_words(t));
}
static long it_stays(const world_t *before, const trouble_t *t, int k)
{
    (void)k;
    static world_t w;
    stays(before, t);
    const long n = t->place ? touched[t->place - 1] : 0;
    const trouble_t is = T;
    keep(&w);
    older_instead(&w, t, 6);
    put(&w); calm_world(); begins = before; T = is;
    for (int i = 0; i < 3 && t->place && !t->n; i++) if (!period(i ? WAKES : RESTARTS, true) && !two_out(t)) broken("%s, and 1.5.0 %s", in_words(t), settings_loaded() ? "does not save what the owner wants" : "does not know the settings");
    const bool two = two_out(t);
    all_works();
    if (two && !period(WAKES, false)) { count.unavoidable++; choose_anew(); }
    all_is_well(WAKES, t->place ? LATE : SOON);
    for (int i = 0; i < first.n; i++) if (!t->place || chosen(&first.w[i], 0, 20)) after_a_cut(&first.w[i], t);
    return n;
}
static void staying(const world_t *before, int h, int d)
{
    const size_t frame = strlen(at_what);
    (void)h; (void)d;
    for (wished = 0; wished < 3; wished++) {
        if (wished != env("WISH", wished)) continue;
        add_what(frame, "WISH", wished);
        begin_case((long[]){ h, d, wished }, 3 * sizeof(long));
        if (env("KIND", -1) < 0) it_stays(before, &NONE, 0);
        each_trouble(-1, it_stays, before, 400 / times + 1);
    }
    at_what[frame] = 0;
    wished = 0;
}
static void kept(void) { each_past(0, 3, staying); each_past(NEW_FRAME, LONGER, staying); }
#ifdef OLDER
static void older(void) { each_past(OLD_ONES, WORN - 1, on_trial); each_past(OLD_ONES, WORN - 1, staying); }
#endif

// ---- there and back ----
// 1.5.0 has stayed, and the power may have failed at any access since. Then 1.4.0 runs once more: because the loader cannot read the program of 1.5.0 just then, or because an old page has installed it, and then it is on trial.
// Its owner does something or nothing, while everything works or one place is in trouble. Then 1.5.0 is back: the loader can read it again, so nobody asks for a proof; or it is installed once more. The power may fail in between
enum { NOTHING, NOTHING_LONG, SAVES, SAVES_TWICE, ANEW, CUT_OFF, DEEDS };
static const char *const DEED[DEEDS] = { "nothing", "nothing for a while", "saves", "saves twice", "starts over and saves", "saves, and the power fails" };
static bool cut_soon(int n) { cut_change = changes + 1 + any(n); cut_how = any(CUTS); return true; }
static void saves(int most) { for (int i = 0; i < most && !period(WAKES, true); i++) { } }                      // the owner tries that several times
static struct { long all, back_by_itself, knew, trials, cut, anew; } back_;
#define CASES (2L * 7 * DEEDS * 4 * 2)
static void there_and_back(const world_t *w, long c)                                  // c: which one of the cases
{
    const bool on = c % 2;                         // the trouble is still there when 1.5.0 is back
    const int r = (int)(c / 2 % 4), deed = (int)(c / 8 % DEEDS), d = (int)(c / 8 / DEEDS % 7), page = (int)(c / 8 / DEEDS / 7);          // r: how it comes back, see start_t; 3 = installed once more. page: 1.4.0 has been installed
    const trouble_t t = d ? (trouble_t){ .place = 1 + (d - 1) % 3, .from = 1, .reads = d > 3, .writes = 1, .erases = 1 } : NONE;
    if (on && !d) return;
    put(w); calm_world(); begins = w; back_.all++;
    dice_ = luck;                                  // (another one for each case of the same state)
    if (odd(w)) mood = MOOD[any(4)];
    diary("  1.4.0 %s, %s; %s", page ? "is installed" : "starts instead of 1.5.0", DEED[deed], in_words(&t));
    if (page) { if (!period(POWER_ON, false)) return; new_version(V14); } else W.active = 0;
    T = t;
    live(page ? RESTARTS : POWER_ON, 4);
    const bool it = running() == &PROGRAMS[V14];   // (on trial it goes back if it does not know the settings)
    back_.back_by_itself += !it;
    if (it && deed == NOTHING_LONG) for (int i = 0; i < 5; i++) period(WAKES, false);
    if (it && (deed == SAVES || deed == SAVES_TWICE)) saves(8);
    if (it && deed == SAVES_TWICE) saves(1);
    if (it && deed == ANEW) { for (int i = 0; i < 6 && !W.ledger.begun_anew; i++) starts_over(); saves(8); }
    const bool off = it && deed == CUT_OFF && cut_soon(30);
    if (off) { if (running()->loaded()) saves(1); else starts_over(); }
    cut_change = 0;
    const bool knew = it && !off && running()->loaded();
    if (!on) all_works();
    bool again = false;                            // the power has failed once more
    // Four things together: the power fails while the first places are renewed, the loader takes 1.4.0 instead of what has just been confirmed, one place takes nothing while 1.4.0 saves something, and 1.5.0 is back
    if (!page && d && strcmp(w->how, "no cut")) limit = V15;
    diary("    1.5.0 is back, %s; %s", r == 3 ? "installed once more" : r == POWER_ON ? "after a power failure" : r == RESTARTS ? "after a restart" : "after a sleep", in_words(&T));
    if (r == 3) {
        if (it ? !knew : !running()->loaded()) return;             // (then the page does not install anything)
        new_version(V15);
        if (!any(3)) again = cut_soon(60);
        back_.trials++;
        live(RESTARTS, 4); loader();
        cut_change = 0;
        if (running() != &PROGRAMS[V15]) {
            back_.cut += again;
            for (int i = 0; i < 6 && !period(WAKES, false); i++) { }
            // Another four things together: the loader has taken 1.4.0 before anything was saved, that one could not put its third place in order because this takes nothing or does not answer, 1.5.0 is installed
            // once more, and the power fails while it proves the storage on one of the two places that 1.4.0 has left
            if (!running()->loaded()) { if (page || !d || !again) broken("1.4.0 is back once more, and does not know its settings"); back_.anew++; all_works(); choose_anew(); }
            all_works();
            if (!period(WAKES, true)) saves(8);
            new_version(V15); live(RESTARTS, 4);
            if (running() != &PROGRAMS[V15]) broken("everything works, and 1.5.0 does not stay");
        }
    } else {
        if (W.half[1].version != V15 || W.half[1].state != ESP_OTA_IMG_VALID) return;
        W.active = 1;
        if (!any(3)) again = cut_soon(60);
        period((start_t)r, false);
        cut_change = 0;
    }
    if (on) { for (int i = 0; i < 3; i++) period(WAKES, i > 0); all_works(); }
    if (!period(WAKES, false)) {
        if (knew && !d && !again) broken("1.4.0 knew the settings, nothing is wrong, and 1.5.0 does not know them");
        count.unknown++;
        choose_anew();
    }
    back_.knew += knew;
    all_is_well(WAKES, LATE);
}
static void came_and_went(const world_t *before, int h, int d)
{
    const size_t frame = strlen(at_what);
    (void)h; (void)d;
    memset(&back_, 0, sizeof back_); said.limit = 0;
    for (wished = 0; wished < 3; wished++) {
        if (wished != env("WISH", wished)) continue;
        stays(before, &NONE);
        leaves = &first; collect(); leaves = NULL;
        for (int i = 0; i < first.n; i++) for (long c = 0; c < CASES; c++) {
            if (i != env("STATE", i) || c != env("CASE", (int)c)) continue;
            begin_case((long[]){ wished, i, c }, 3 * sizeof(long));
            if (!pick(share) && !getenv("CASE")) continue;
            add_what(add_what(add_what(frame, "WISH", wished), "STATE", i), "CASE", c);
            there_and_back(&first.w[i], c);
        }
    }
    at_what[frame] = 0;
    printf("  %ld times 1.4.0 has run once more, %ld times it went back by itself, %ld times it knew the settings; %ld trials of 1.5.0 after that, %ld of them cut off. Known limits: %ld times 1.5.0 told what it had left itself, %ld times 1.4.0 had to be told the settings anew\n",
           back_.all, back_.back_by_itself, back_.knew, back_.trials, back_.cut, said.limit, back_.anew);
}
static void back(void) { each_past(0, 1, came_and_went); }

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); int frames, share; } PART[] = { { "trial", trial, 4, 150 }, { "cells", cells, 3, 5 }, { "kept", kept, 4, 250 }, { "back", back, 1, 300 },
#ifdef OLDER
        { "older", older, 6, 500 },
#endif
    };
    setvbuf(stdout, NULL, _IOLBF, 0);
    show = env("SHOW", 0); more = argc > 2; times = env("TIMES", 1); srand((unsigned)env("SEED", 1)); salt = (uint64_t)env("SEED", 1);
    soft = env("SOFT", (int)(salt >> 1 & 1)); fogs = env("FOGS", (int)(salt >> 2 & 1));
    for (size_t i = 0; argc > 1 && i < sizeof PART / sizeof *PART; i++) if (!strcmp(argv[1], PART[i].name)) { share = env("SHARE", PART[i].share); frames = env("FRAMES", PART[i].frames); PART[i].run(); printf("%s ok\n", argv[1]); return 0; }
    puts("no such part");
    return 2;
}
