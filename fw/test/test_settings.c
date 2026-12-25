// SPDX-License-Identifier: MIT
// The owner's settings: what the frame has said about them holds, and what it does not know it does not say, whatever goes wrong with the flash and whenever the power fails (docs/DESIGN.md,
// sections 3 and 4). settings.c, note.c, guard.c and three_core.c as they are, in the world of simcfg.h. The ledger that they are held against knows nothing of how they work: it
// remembers what the frame has said, and what somebody has asked for without getting an answer. test_settings PART: see the list at the end.
#include "simcfg.h"
#include "formats.h"
#include "../main/guard.h"
#include "../main/note.h"
#include "../main/settings.h"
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
static void copy_of(uint8_t sector[4096], uint32_t gen, const uint8_t content[144])
{
    memset(sector, 0xFF, 4096);
    fmt_put(sector, 0x54534150, 4); fmt_put(sector + 4, 0x31535050, 4); fmt_put(sector + 8, gen, 4); fmt_put(sector + 12, 144, 4);
    memcpy(sector + 16, content, 144);
    fmt_put(sector + 160, crc32_update(0, sector, 160), 4);
}
static uint32_t good(const uint8_t *b)             // the generation of the copy that begins here, 0 = none
{
    uint32_t w[4], sum;
    memcpy(w, b, 16); memcpy(&sum, b + 160, 4);
    return w[0] == 0x54534150 && w[1] == 0x31535050 && w[3] == 144 && sum == crc32_update(0, b, 160) ? w[2] : 0;
}
static int sound(void)                             // so many sectors have a copy that reads the same each time, with the same mark
{
    bool all[3];
    int most = 0;
    for (int s = 0; s < 3; s++) { all[s] = good(chip[s]); for (int i = 0; i < weaks; i++) all[s] &= weak[i].s != s || weak[i].bit >= 164 * 8; }
    for (int s = 0; s < 3; s++) { int n = 0; for (int o = 0; o < 3; o++) n += all[s] && all[o] && !memcmp(chip[s] + 144, chip[o] + 144, 8); if (n > most) most = n; }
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

// ---- search: every state of the flash that can come about ----
// From a frame as the installer leaves it, and from one that has just taken over the settings of an older version: every operation, with everything that can go wrong at every single access,
// or from one access on, or up to one; a power cut at every access; damage in between. Each result that is new is the start of the next round, until nothing new turns up. So what holds
// here holds after any number of such things in a row. For that a state must not depend on names: the generations are counted from 1, with gaps of at most 2 (all that the program does
// with them is to compare, and to add something), number 0 is always what the frame has said last, and of the marks it only counts which ones are the same.
// One sector may be broken for good, from any moment on: it takes nothing any more, and shows what it holds, or nothing, or now this, now that. That hides nothing, and it freezes nothing for
// longer than four wake-ups. Only then something that is needed is written over; before that it may be something that passes. One doubt is left: if it holds something newer than what the frame has said (a saving that was cut off when the sector died), that may still come out of it, until something else is saved.
enum { BLANK, GONE, BAD, GOOD, SHAKY, WITNESS, SHAKY_WITNESS };           // GONE: it says itself that it does not count. BAD: a copy with a generation, and damaged. SHAKY: one of its cells is
static const char *KIND[] = { "blank", "gone", "bad", "good", "shaky", "witness", "shaky witness" };      // weak, so it can be read as good or as bad
enum { OWN_MARK, ANY_MARK, OTHER_MARK };                                  // the first number of a mark: of the note that is there; of none; of others
typedef struct { uint8_t kind[3], gen[3], kin[3], id[3], old, note_id, asks, hurt, dead, rtc[8]; } state_t;       // kin: 4 * the first number of the mark + which one of the second numbers (0 =
typedef struct { state_t k; int from; char how[110]; } node_t;            // 0). old: 0 = the note is for the present format, or 1 + 3 * witness + spare. dead: 1 + the sector that is broken for
                                                                          // good. hurt: 1 = there may be only one good copy: damage from outside, or one place had none, and took none. 2: nothing
                                                                          // has to be known any more
enum { NONE, SAVE, OWN, RESET, UPDATE, OPS };                             // OWN: something of the frame itself. UPDATE: a new version proves the storage, and goes back, or stays
static const char *OP[] = { "", "save", "count a crash", "reset", "update" };
#define NODES 1000000
static node_t *N;
static int nodes, *table, at_node, at_op;
static long runs, boot, total;                     // accesses until the operation begins, and until it is over
static bool given_up;                              // the owner has asked for the usual settings because nobody knew them. From then on the old ones may be lost
static bool risked;                                // not every place had a good copy, and something was wrong more than once
static int died;                                   // the sector that is broken for good since this run, counted from 1
static bool note_lost;                             // so is the note
static struct { uint8_t what, where, same; } plan[2048];                  // what they were when nothing was wrong. same: one of many equal ones in a row
static char what[72];
static void path(void)
{
    static int way[1000];
    int n = 0;
    printf("  the last step: %s, %s\n", OP[at_op], what);
    for (int i = at_node; i >= 0 && n < 1000; i = N[i].from) way[n++] = i;
    while (n--) {
        const state_t *k = &N[way[n]].k;
        printf("  %s ->", N[way[n]].how);
        for (int s = 0; s < 3; s++) printf(" %s%s(%u,%u,mark %u.%u)", k->dead == s + 1 ? "DEAD " : "", KIND[k->kind[s]], k->gen[s], k->id[s], k->kin[s] / 4, k->kin[s] % 4);
        printf(" old %u note %u asks %u hurt %u, asleep: %u %u %u\n", k->old, k->note_id, k->asks, k->hurt, k->rtc[0], k->rtc[1], k->rtc[2]);
    }
}
static int reading(int s, uint8_t raw[4096], int c)       // what a sector holds if its weak cells say c. Returns how many such ways there are
{
    int m = 0;
    memcpy(raw, chip[s], 4096);
    for (int i = 0; i < weaks; i++) if (weak[i].s == s && m < 4) {
        const uint8_t b = (uint8_t)(1 << weak[i].bit % 8);
        if (c >> m++ & 1) raw[weak[i].bit / 8] |= b; else raw[weak[i].bit / 8] &= (uint8_t)~b;
    }
    return 1 << m;
}
static uint32_t own_mark(bool old) { return old ? word(chip[NOTE] + 160) : 0; }       // the first number: the checksum of the note
static void doubt(void)                              // what a dead sector may still bring to light after the frame has said something: only what is newer, and has the same mark
{
    static uint8_t raw[4096];
    uint8_t mark[8] = { 0 };
    fmt_put(mark, own_mark(N[at_node].k.old), 4);
    for (int s = 0; s < 3; s++) if (s != dead.place - 1 && good(chip[s]) && good(chip[s]) == settings_generation() && !memcmp(chip[s] + 16, &told.s, sizeof told.s)) memcpy(mark, chip[s] + 144, 8);
    for (int c = 0, n = 1; dead.place && c < n; c++) {
        view_t v = { 0 };
        n = reading(dead.place - 1, raw, c);
        if (good(raw) <= settings_generation() || memcmp(raw + 144, mark, 8)) continue;
        memcpy(&v.s, raw + 16, 104); v.photos = raw[120]; v.crashes = raw[121];
        ask(&v);
    }
}
static void build_node(const state_t *k)             // the flash, the ledger, and the memory for deep sleep, as the key says
{
    uint8_t c[144];
    view_t v = number(k->note_id);
    weaks = 0;
    memset(&dead, 0, sizeof dead); dead.place = k->dead;
    asks = k->asks;
    told = number(0);
    for (int i = 0; i < asks; i++) asked[i] = number(1 + i);
    if (k->old) note_of(chip[NOTE], 2, (k->old - 1) % 3, (k->old - 1) / 3, crc32_update(0, old_page(0), 4096), 0, &v.s);
    else note_of(chip[NOTE], 1, 255, 255, 0, 1, &v.s);
    for (int s = 0; s < 3; s++) {
        const int first = k->kin[s] / 4, second = k->kin[s] % 4;
        v = number(k->id[s]);
        content_of(c, &v);
        marked(c, first == OWN_MARK ? own_mark(k->old) : first == ANY_MARK ? UINT32_MAX : 0x0BAD0000u + (uint32_t)first, second ? 1000u + (uint32_t)second : 0);
        copy_of(chip[s], k->gen[s], c);
        if (k->kind[s] == BLANK) memset(chip[s], 0xFF, 4096);
        if (k->kind[s] == GONE) memset(chip[s] + 4, 0, 160);
        if (k->kind[s] == BAD) chip[s][100] ^= 1;
        if (k->kind[s] == SHAKY) for (int b = 163 * 8; b >= 0; b--) if (!(chip[s][b / 8] >> b % 8 & 1)) { weaken(s, b); break; }
        if (k->kind[s] >= WITNESS) memcpy(chip[s], old_page(0), 4096);
        if (k->kind[s] == SHAKY_WITNESS) for (int b = 8 * 500;; b++) if (!(chip[s][b / 8] >> b % 8 & 1)) { weaken(s, b); break; }
    }
    assert(__stop_rtc_data - __start_rtc_data <= 8);
    memset(__start_rtc_data, 0, (size_t)(__stop_rtc_data - __start_rtc_data));
    memcpy(__start_rtc_data, k->rtc, (size_t)(__stop_rtc_data - __start_rtc_data));
}
static int add(const state_t *k, int from, const char *how)
{
    uint32_t h = crc32_update(0, k, sizeof *k) % (4 * NODES);
    for (; table[h]; h = (h + 1) % (4 * NODES)) if (!memcmp(&N[table[h] - 1].k, k, sizeof *k)) return table[h] - 1;
    if (nodes == NODES) { printf("more than %d states\n", NODES); exit(1); }
    N[nodes].k = *k; N[nodes].from = from;
    snprintf(N[nodes].how, sizeof N->how, "%s", how);
    table[h] = nodes + 1;
    return nodes++;
}
static int number_of(uint8_t list[12][144], int *n, const uint8_t *c) { for (int i = 0; i < *n; i++) if (!memcmp(list[i], c, 144)) return i; assert(*n < 12); memcpy(list[*n], c, 144); return (*n)++; }
static int which(uint32_t list[4], int *n, uint32_t v) { for (int i = 0; i < *n; i++) if (list[i] == v) return i; assert(*n < 4); list[*n] = v; return (*n)++; }
static bool counting_one(const state_t *k, int s) { return k->kind[s] == GOOD && (!k->old || k->kin[s] / 4 < OTHER_MARK); }          // with another note only copies with its mark count
// By the words of DESIGN.md: are the settings there without this sector (counted from 1, 0 = with all of them)? Two good copies with the same mark; or the entry of the older version, and a
// first copy with the values of the note. so_many: of the first kind
static bool there(const state_t *k, int without, int *so_many)
{
    int most = 0, top = 0;
    bool first = false, entry = false, clash = false;
    for (int s = 0; s < 3; s++) {
        int n = 0;
        if (s == without - 1) continue;
        entry |= k->old && k->kind[s] == WITNESS;
        if (!counting_one(k, s)) continue;
        first |= k->old && !k->kin[s] && k->id[s] == k->note_id;
        for (int o = 0; o < 3; o++) n += o != without - 1 && counting_one(k, o) && k->kin[o] == k->kin[s];
        if (n > most || (n == most && k->gen[s] > k->gen[top])) { most = n; top = s; }
    }
    for (int s = 0; s < 3; s++) clash |= most && s != without - 1 && counting_one(k, s) && k->kin[s] == k->kin[top] && k->gen[s] == k->gen[top] && k->id[s] != k->id[top];
    if (so_many) *so_many = most;
    return most > 1 ? !clash : first && entry;
}
static void arrive(int from, bool slept)           // what is there now, as a state without names
{
    state_t k = { .old = note_lost ? 0 : N[from].k.old, .hurt = N[from].k.hurt, .dead = died ? (uint8_t)died : N[from].k.dead };
    uint8_t list[12][144], raw[4096], note[144];
    uint32_t gen[3], all[4] = { 0 }, others[4], times[4] = { 0 };
    int n = 0, sound = 0, begun = 0, so_often = 1;
    content_of(raw, &told); number_of(list, &n, raw);
    uint8_t old_asked[4][144];
    assert(asks <= 4);
    for (int i = 0; i < asks; i++) content_of(old_asked[i], &asked[i]);
    uint8_t held[3][144], mark[3][8];
    for (int s = 0; s < 3; s++) {
        int ways = 1, as_good = 0, as_witness = 0;
        gen[s] = 0;
        for (int c = 0; c < ways; c++) {           // whatever its weak cells may say
            ways = reading(s, raw, c);
            if (good(raw)) { as_good++; gen[s] = good(raw); memcpy(held[s], raw + 16, 144); memset(held[s] + 128, 0, 8); memcpy(mark[s], raw + 144, 8); }
            as_witness += k.old && !memcmp(raw, old_page(0), 4096);
        }
        k.kind[s] = as_good ? as_good == ways ? GOOD : SHAKY : as_witness ? as_witness == ways ? WITNESS : SHAKY_WITNESS : BLANK;
        uint32_t w[3];
        memcpy(w, chip[s], sizeof w);
        if (k.kind[s] == BLANK && (w[0] & 0x54534150) == 0x54534150 && !(w[1] & 0x31535050)) k.kind[s] = GONE;
        if (k.kind[s] == BLANK && w[0] == 0x54534150 && w[1] == 0x31535050 && w[2] && w[2] != UINT32_MAX) { k.kind[s] = BAD; gen[s] = w[2]; }
        const uint32_t one = word(mark[s]), two = word(mark[s] + 4);
        if (k.kind[s] == GOOD || k.kind[s] == SHAKY) k.kin[s] = (uint8_t)(4 * (one == own_mark(k.old) ? OWN_MARK : one == UINT32_MAX ? ANY_MARK : OTHER_MARK + which(others, &begun, one)) + which(times, &so_often, two));
    }
    // what was asked for matters only as long as it is somewhere in the flash
    for (int i = 0; i < asks; i++) for (int s = 0; s < 3; s++) if (gen[s] && k.kind[s] != BAD && !memcmp(held[s], old_asked[i], 144) && memcmp(list[0], held[s], 144)) { number_of(list, &n, held[s]); break; }
    k.asks = (uint8_t)(n - 1);
    if (k.old) { view_t v = number(N[from].k.note_id); content_of(note, &v); k.note_id = (uint8_t)number_of(list, &n, note); }
    for (int s = 0; s < 3; s++) if (gen[s] && k.kind[s] != BAD) k.id[s] = (uint8_t)number_of(list, &n, held[s]);
    for (int s = 0; s < 3; s++) {                  // the generations from 1, with gaps of at most 2
        uint32_t below = 0;
        for (int i = 0; i < 3; i++) if (gen[i] < gen[s] && gen[i] > below) below = gen[i];
        if (!below) below = gen[s] - 1;
        all[s] = !gen[s] ? 0 : gen[s] - below > 2 ? 2 : gen[s] - below;
    }
    for (int s = 0; s < 3; s++) { uint32_t g = all[s]; for (int i = 0; i < 3; i++) if (gen[i] && gen[i] < gen[s]) { bool twice = false; for (int j = 0; j < i; j++) twice |= gen[j] == gen[i]; if (!twice) g += all[i]; } k.gen[s] = (uint8_t)g; }
    there(&k, 0, &sound);
    k.hurt = sound == 3 ? 0 : given_up ? 2 : risked && !k.hurt ? 1 : k.hurt;
    char how[110];
    snprintf(how, sizeof how, "%s%s%s", OP[at_op], *OP[at_op] ? ": " : "", what);
    add(&k, from, how);
    if (!slept) return;
    for (int i = 0; i < __stop_rtc_data - __start_rtc_data; i++) k.rtc[i] = (uint8_t)__start_rtc_data[i] > 4 ? 4 : (uint8_t)__start_rtc_data[i];      // waking periods are counted: more than 4 are like 4
    add(&k, from, how);
}

typedef struct { long cut, from, to, turn; int cut_how, what, how, where, mood, dies, yes, shows; } plan_t;       // what goes wrong this time. dies: this sector, counted from 1, takes nothing any
                                                                                                    // more from the access `from` on. yes, shows, and turn: see `dead`
static bool asleep(const state_t *k) { for (int i = 0; i < 8; i++) if (k->rtc[i]) return true; return false; }       // there is something in the memory for deep sleep
// Two sectors are in order, and nothing goes wrong but that the third one is dead. so_many: of them have to have a good copy (one can have the entry of the older version)
static bool only_dead(const state_t *k, const plan_t *p, int so_many)
{
    int copies = 0;
    return k->dead && there(k, k->dead, &copies) && copies >= so_many && !p->cut && !p->to && !p->mood && p->shows < 3;
}
// Do these two leave no doubt, whatever is in the dead one? They have the same record, and nothing says that there is a newer one. Or they are the entry of the older version and the first copy
static bool certain(const state_t *k)
{
    const int d = k->dead - 1, a = (d + 1) % 3, b = (d + 2) % 3;
    if (k->kind[d] == BAD && (k->gen[d] > k->gen[a] || k->gen[d] > k->gen[b])) return false;
    return (k->kind[a] != GOOD || k->kind[b] != GOOD) || (k->gen[a] == k->gen[b] && k->id[a] == k->id[b]);
}
static bool two_left(void)                         // besides the dead one
{
    const uint8_t *a = chip[dead.place % 3], *b = chip[(dead.place + 1) % 3];
    return good(a) && good(b) && !memcmp(a + 144, b + 144, 8);
}
static const char *later_on;                       // what the frame does not do now, next to a dead sector: it has to do that after it has woken up four times
static void patience(void)
{
    calm();
    for (int i = 0; i < 4; i++) { forget(WAKES); settings_init(); settings_allow(true); tell(); }
    if (!settings_loaded()) broken("one sector is dead, nothing else is wrong. %s; and after four wake-ups nobody knows the settings", later_on);
    view_t v = told; v.s = number(8).s;
    ask(&v); g_settings = v.s;
    const bool ok = settings_save();
    answer(ok, &v);
    if (!ok) broken("one sector is dead, nothing else is wrong. %s; and after four wake-ups a change is refused", later_on);
}
static void do_op(int op, const state_t *k, const plan_t *p)
{
    const bool known = settings_loaded();
    view_t v = told;
    bool ok;
    switch (op) {
    case SAVE:
        v.s = number(9).s;
        ask(&v);
        g_settings = v.s;
        ok = settings_save();
        break;
    case OWN:
        if (!known) return;
        v.crashes = 1;
        ask(&v);
        ok = settings_note_crashes(build, 1);
        break;
    case RESET:
        given_up = !known;
        v = given_up ? usual(PHOTOS_IN_USE, 0) : usual(told.photos, told.crashes);
        ask(&v);
        ok = settings_reset();
        break;
    default: return;
    }
    answer(ok, &v);
    int copies = 0;
    if (ok || op == OWN || !only_dead(k, p, 1)) return;
    there(k, k->dead, &copies);
    if (!known && op == RESET) broken("one sector is dead, nothing else is wrong, nobody knows the settings, and the owner cannot start over");
    if (copies > 1 && !two_left()) broken("one sector is dead, nothing else is wrong, a change is refused, and yet something that is needed was written over");
    // The frame says that it comes back for this sector, and patience() sees whether it does. If it does not say so it has taken it for broken already, and then the change has to go through. (Its count of waking periods
    // is not looked at here: that may still be the one of another sector, which had its trouble before this one.)
    if (!settings_waiting()) broken("one sector is dead, nothing else is wrong, the frame does not wait for it any more, and a change is refused");
    later_on = "A change is refused";
}
static void go(int node, int op, const plan_t *p)
{
    const state_t k = N[node].k;
    const start_t start = asleep(&k) ? WAKES : RESTARTS;
    uint8_t keep[4096];
    runs++;
    at_node = node; at_op = op; given_up = false; died = 0; later_on = NULL;
    build_node(&k);
    risked = (p->to > p->from || k.dead) && sound() < 3;
    dead.yes = p->yes; dead.shows = p->shows; dead.turn = p->turn;
    calm();
    forget(start);
    if (op == UPDATE) {                // the version before has to know its settings, and it tells them to the installer
        settings_init(); settings_allow(true);
        if (!tell()) return;
        memcpy(keep, chip[NOTE], 4096);
        note_of(chip[NOTE], 2, 255, 255, 0, settings_generation(), &g_settings);
        forget(POWER_ON);
        calm();
    }
    cut = p->cut; cut_how = p->cut_how; mood = p->mood; turn = p->turn;
    wrong.from = p->from; wrong.to = p->to; wrong.what = p->what; wrong.how = p->how; wrong.where = p->where;
    if (!setjmp(out)) {
        settings_init();
        if (op == UPDATE) {
            const long before = wear[0] + wear[1] + wear[2];
            settings_allow(false);
            tell();
            if (settings_save() || settings_reset() || settings_photos_begun() != (settings_photos() == PHOTOS_IN_USE)) broken("a version on trial can change the settings");
            if (wear[0] + wear[1] + wear[2] != before) broken("a version on trial erases something");
            tell();
            boot = calls;
            const bool ok = settings_prove();
            if (ok && !settings_loaded()) broken("the storage is said to work, and the settings are not known");
            if (!ok && only_dead(&k, p, 2)) broken("one sector is dead, nothing else is wrong, and every update goes back");
            tell();
            uint8_t new[4096];
            memcpy(new, chip[NOTE], 4096);
            memcpy(chip[NOTE], keep, 4096);
            arrive(node, false);                   // it goes back
            memcpy(chip[NOTE], new, 4096);
            if (ok) { settings_allow(true); tell(); }
        } else {
            settings_allow(true);
            const bool known = tell();
            boot = calls;
            risked |= (p->to > p->from || k.dead) && sound() < 3;
            if (!known && !p->cut && !p->to && !p->mood && op == NONE && start == RESTARTS) {        // nothing is wrong just now. Then the settings are there, unless two copies are lost
                if (k.dead ? only_dead(&k, p, 1) && certain(&k) : !k.hurt || (k.hurt == 1 && there(&k, 0, NULL))) broken("the settings are not available");
                if (k.dead && only_dead(&k, p, 1)) later_on = "Nobody knows the settings";
            }
            do_op(op, &k, p);
        }
        total = calls;
        assert(total < 2048);
        if (!p->cut && !p->to && !p->mood && p->shows < 2 && !p->yes) for (long i = 0; i < total; i++) {
            plan[i].what = did[i].what; plan[i].where = (uint8_t)(1 << did[i].where); plan[i].same = did[i].what == READS && did[i].at > 256 && did[i].at < 3840;
        }
        if (p->dies) { died = p->dies; dead.place = died; dead.yes = p->how; }
        calls = 0; memset(&wrong, 0, sizeof wrong); cut = 0;
        if (op == UPDATE) memcpy(chip[NOTE], keep, 4096);                 // (what comes next runs with the old note again: it says less)
        arrive(node, true);
        if (op != UPDATE && !settings_loaded()) { settings_retry(); tell(); arrive(node, true); }        // what was wrong is over, and the frame is still awake
        if (later_on) patience();
        return;
    }
    if (op == UPDATE) memcpy(chip[NOTE], keep, 4096);
    arrive(node, false);
}
static void hurt(int node)                         // something from outside damages one sector, or two; or a sector breaks for good, as it is
{
    static const char *HOW[] = { "it looks blank", "its content is damaged", "its generation is damaged", "it can be read now and then" };
    const state_t k = N[node].k;
    uint8_t top = 0;
    if (asleep(&k)) return;
    at_op = NONE; given_up = risked = false;
    if (k.old && k.hurt < 2) {
        build_node(&k);
        snprintf(what, sizeof what, "the note is lost for good");
        note_lost = true; N[node].k.hurt++;
        arrive(node, false);
        note_lost = false; N[node].k.hurt = k.hurt;
    }
    if (k.dead) return;
    for (int s = 0; s < 3 && !getenv("ALIVE"); s++) {
        build_node(&k);
        died = s + 1;
        snprintf(what, sizeof what, "sector %d takes nothing any more, for good", s);
        arrive(node, false);
    }
    died = 0;
    for (int s = 0; s < 3; s++) if (k.gen[s] > top) top = k.gen[s];
    for (int s = 0; k.hurt < 2 && s < 3; s++) for (int how = 0; how < 4; how++) {
        state_t d = k;
        const bool copy = k.kind[s] == GOOD;
        if ((!copy && k.kind[s] != WITNESS) || (!copy && (how == 1 || how == 2))) continue;
        d.kind[s] = (uint8_t[]){ BLANK, BAD, BAD, copy ? SHAKY : SHAKY_WITNESS }[how];
        if (!how) d.gen[s] = 0;
        if (how == 2) d.gen[s] = (uint8_t)(top + 2);
        if (how < 3) d.id[s] = d.kin[s] = 0;
        d.hurt = k.hurt + 1;
        build_node(&d);
        snprintf(what, sizeof what, "sector %d: %s", s, HOW[how]);
        N[node].k.hurt = d.hurt;
        arrive(node, false);
        N[node].k.hurt = k.hurt;
    }
}
static void with_dead(int node, int op, bool shaky)          // what can happen next to a dead sector: the power fails; it shows something else, always or from some access on; the weak cells
{
    for (int shows = 0; shows < 4; shows++) for (int yes = 0; yes < 2; yes++) for (int m = 0; m < (shaky ? 3 : 1); m++) {
        snprintf(what, sizeof what, "the dead one shows %d, says %d, mood %d", shows, yes, m);
        go(node, op, &(plan_t){ .shows = shows, .yes = yes, .mood = m });
    }
    for (int how = 0; how < 2; how++) {
        snprintf(what, sizeof what, "the note %s, next to the dead one", how ? "looks blank" : "does not answer");
        go(node, op, &(plan_t){ .from = 1, .to = 1 << 30, .what = READS, .how = how, .where = 1 << NOTE });
    }
    for (int shows = 0; shows < 2; shows++) {
        snprintf(what, sizeof what, "the dead one shows %d", shows);
        go(node, op, &(plan_t){ .shows = shows });
        const long last = total, first = op == NONE ? 1 : boot + 1;
        for (int then = 4; !shows && then < 6; then++) for (long t = 1; t <= last + 1; t++) if (t > last || !plan[t - 1].same) {
            snprintf(what, sizeof what, "the dead one changes (%d) at %ld", then, t);
            go(node, op, &(plan_t){ .shows = then, .turn = t });
        }
        for (long c = first; op != OWN && c <= last; c++) for (int h = 0; !plan[c - 1].same && h < (plan[c - 1].what == READS ? 1 : CUTS); h++) {
            snprintf(what, sizeof what, "power cut at %ld (%d), the dead one shows %d", c, h, shows);
            go(node, op, &(plan_t){ .cut = c, .cut_how = h, .shows = shows });
        }
    }
}
static void everything(int node, int op)
{
    static const struct { int what, how; } LASTING[] = { { 7, 0 }, { READS, 0 }, { WRITES | ERASES, 0 }, { WRITES | ERASES, 1 }, { ERASES, 0 }, { ERASES, 1 }, { ERASES, 4 }, { WRITES, 0 }, { WRITES, 1 }, { WRITES, 4 } };
    const state_t k = N[node].k;
    bool shaky = false;
    for (int s = 0; s < 3; s++) shaky |= k.kind[s] == SHAKY || k.kind[s] == SHAKY_WITNESS;
    total = boot = 0;
    if (k.dead) { with_dead(node, op, shaky); return; }
    snprintf(what, sizeof what, "nothing wrong");
    go(node, op, &(plan_t){ 0 });
    const long last = total, first = op == NONE ? 1 : boot + 1;
    for (int m = 1; shaky && m < 6; m++) for (long t = 1; t <= (m < 4 ? 1 : last + 1); t++) {
        snprintf(what, sizeof what, "the weak cell in mood %d, %ld", m, t);
        go(node, op, &(plan_t){ .mood = m, .turn = t });
    }
    if (op == OWN) return;                         // the same as SAVE for the flash
    for (long c = 1; c <= last; c++) {
        if (plan[c - 1].same || (c < first && c > 1)) continue;           // what goes wrong once while it starts is the affair of the operation NONE
        const int kind = plan[c - 1].what, where = plan[c - 1].where;
        for (int m = 0; m < (shaky ? 3 : 1); m++) {
            for (int h = 0; c >= first && h < (kind == READS ? 1 : CUTS); h++) {
                snprintf(what, sizeof what, "power cut at %ld (%d), mood %d", c, h, m);
                go(node, op, &(plan_t){ .cut = c, .cut_how = h, .mood = m });
            }
            for (int h = 0; c >= first && h < WAYS; h++) {
                snprintf(what, sizeof what, "access %ld goes wrong (%d), mood %d", c, h, m);
                go(node, op, &(plan_t){ .from = c, .to = c, .what = kind, .how = h, .where = 15, .mood = m });
            }
            // What is wrong from here on, or up to here, makes a difference only if this access is one of those
            for (int i = 0; i < (int)(sizeof LASTING / sizeof *LASTING); i++) if (LASTING[i].what & kind || c == 1) {
                snprintf(what, sizeof what, "from %ld on wrong: %d (%d), mood %d", c, LASTING[i].what, LASTING[i].how, m);
                go(node, op, &(plan_t){ .from = c, .to = 1 << 30, .what = LASTING[i].what, .how = LASTING[i].how, .where = 15, .mood = m });
            }
            for (int w = 1; w <= 8; w++) for (int k = 0; k < 4; k++) if (kind == READS && (w & where || (c == 1 && k < 2))) {
                snprintf(what, sizeof what, "sectors %d %s %s %ld, mood %d", w, k & 1 ? "look blank" : "do not answer", k > 1 ? "up to" : "from", c, m);
                go(node, op, &(plan_t){ .from = k > 1 ? 1 : c, .to = k > 1 ? c : 1 << 30, .what = READS, .how = k & 1, .where = w, .mood = m });
            }
            for (int s = 0; c == 1 && s < 3; s++) for (int h = 0; h < 2; h++) {
                snprintf(what, sizeof what, "sector %d takes nothing (%d), mood %d", s, h, m);
                go(node, op, &(plan_t){ .from = 1, .to = 1 << 30, .what = WRITES | ERASES, .how = h, .where = 1 << s, .mood = m });
            }
            for (int s = 0; !getenv("ALIVE") && s < 3; s++) for (int h = 0; h < 2; h++) if (kind != READS && where == 1 << s) {
                snprintf(what, sizeof what, "sector %d dies at %ld (%d), mood %d", s, c, h, m);
                go(node, op, &(plan_t){ .from = c, .to = 1 << 30, .what = WRITES | ERASES, .how = h, .where = 1 << s, .mood = m, .dies = s + 1 });
            }
        }
    }
}
static void from_here(int i)                       // everything that can happen to this state
{
    for (int op = 0; op < OPS; op++) if (N[i].k.hurt < 2 || op == NONE || op == RESET) everything(i, op);
    hurt(i);
}
static void together(int from, int to, int cores)  // the same for these, shared between so many processes
{
    int back[64], known = nodes;
    pid_t who[64];
    assert(cores <= 64);
    fflush(stdout);
    for (int c = 0; c < cores; c++) {
        int way[2];
        if (pipe(way) || (who[c] = fork()) < 0) { perror("fork"); exit(1); }
        if (!who[c]) {
            close(way[0]); runs = 0;
            for (int i = from + c; i < to; i += cores) from_here(i);
            fflush(stdout);
            FILE *f = fdopen(way[1], "w"); const int n = nodes - known;
            const bool ok = f && fwrite(&runs, sizeof runs, 1, f) == 1 && fwrite(&n, sizeof n, 1, f) == 1 && fwrite(N + known, sizeof *N, (size_t)n, f) == (size_t)n && !fclose(f);
            _exit(ok ? 0 : 1);
        }
        close(way[1]); back[c] = way[0];
    }
    bool all = true;
    for (int c = 0; c < cores; c++) {
        FILE *f = fdopen(back[c], "r"); long r = 0; int n = 0, end = 1; node_t x;
        bool ok = f && fread(&r, sizeof r, 1, f) == 1 && fread(&n, sizeof n, 1, f) == 1;
        for (int i = 0; ok && i < n; i++) { ok = fread(&x, sizeof x, 1, f) == 1; if (ok) add(&x.k, x.from, x.how); }
        if (f) fclose(f);
        runs += r;
        all &= waitpid(who[c], &end, 0) == who[c] && !end && ok;
    }
    if (!all) { printf("FAILED: one of the processes has found something, or has not come to its end\n"); exit(1); }
}
static void search(void)
{
    N = calloc(NODES + 1, sizeof *N); table = calloc(4 * NODES, sizeof *table);
    assert(N && table);
    where = path; still_to_come = doubt;
    state_t k = { .kind = { GOOD, GOOD, GOOD }, .gen = { 1, 1, 1 } };
    if (!getenv("OLD") || *getenv("OLD") == '0') add(&k, -1, "as the installer leaves it");
    if (!getenv("OLD") || *getenv("OLD") == '1') for (int w = 0; w < 3; w++) for (int s = 0; s < 3; s++) if (s != w) {
        k = (state_t){ .old = (uint8_t)(1 + 3 * w + s) };
        k.kind[w] = WITNESS; k.kind[s] = GOOD; k.gen[s] = 1;
        add(&k, -1, "taken over from an older version");
    }
    // The same, and an earlier trial has left a copy with older settings, which nobody must ever see again. Its generation may be any
    if (!getenv("OLD") || *getenv("OLD") == '2') for (int w = 0; w < 3; w++) for (int s = 0; s < 3; s++) for (int gens = 0; gens < 3; gens++) if (s != w) {
        const int x = 3 - w - s;
        k = (state_t){ .old = (uint8_t)(1 + 3 * w + s) };
        k.kind[w] = WITNESS; k.kind[s] = GOOD; k.gen[s] = gens == 1 ? 2 : 1; k.kind[x] = GOOD; k.gen[x] = gens == 2 ? 2 : 1; k.id[x] = 1; k.kin[x] = 4 * OTHER_MARK;
        add(&k, -1, "taken over from an older version, after an earlier trial");
    }
    // MOST=n: only from the first n states on. CORES=n: n processes share the work, and what they find is put together after each round. It comes in another order then, and in the end it is the same
    const int most = getenv("MOST") ? atoi(getenv("MOST")) : NODES, cores = getenv("CORES") ? atoi(getenv("CORES")) : 1;
    int dead_ones = 0;
    for (int i = 0, end; i < nodes && i < most; i = end) {
        end = i + (cores > 1 ? 40 * cores : 1); if (end > nodes) end = nodes; if (end > most) end = most;
        if (cores > 1) together(i, end, cores); else from_here(i);
        for (int j = i; j < end; j++) dead_ones += N[j].k.dead != 0;
        if (getenv("SHOW") && (cores > 1 || i % 50 == 0)) printf("%d of %d states, %d with a dead sector, %ld runs\n", end, nodes, dead_ones, runs), fflush(stdout);
    }
    printf("%d states, %d of them with a dead sector, %ld runs%s\n", nodes, dead_ones, runs, most < nodes ? "" : ". Nothing new turns up any more");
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

// ---- trial: a new version takes over the settings of an older one ----
static uint8_t before[4][4096];
static int W, S, X;                                // the witness, the spare one, and the third one
// What is in these two. 0: a page of the old version. 1: nothing. 2 to 4: a copy that an earlier trial has left: with older settings, by a test build of 1.4 that knew no mark, or with the mark
// of the note that was there then; or by a trial with the very same note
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
        if (kind > 1) copy_of(chip[at], (uint32_t)kind + 1, c);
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
static void present(int photos, uint32_t gen)      // three copies as an installer or 1.4 has left them, and a new version on trial
{
    uint8_t c[144];
    frame_of_old(1, 2, 0, 0);
    told = number(1); told.photos = (uint8_t)photos;
    content_of(c, &told);
    for (int s = 0; s < 3; s++) copy_of(chip[s], gen, c);
}
static bool untouched(int s) { return !memcmp(chip[s], before[s], 4096); }
static char at_what[140];
static void sectors(void)
{
    for (int s = 0; s < 3; s++) { uint32_t w[3]; memcpy(w, chip[s], 12); printf("  sector %d: %08x %08x %u, %s\n", s, w[0], w[1], w[2], good(chip[s]) ? "good" : "no copy"); }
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
    for (int s = 0; s < 3; s++) if (!good(chip[s])) broken("sector %d has no copy after three starts", s);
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

// What cannot erase or write has not proven itself. And one access that goes wrong is no reason to go back: there is time for another try. missing: one place has no copy, and the two others are
// needed. Then a place that cannot be erased is that one, as far as anybody can say, and only a storage that cannot write is found out
static void too_good(bool kept, long c, int h, bool missing)
{
    if (kept && c == 1 && h >= CUTS + WAYS && LASTING[h - CUTS - WAYS].what & (missing ? WRITES : WRITES | ERASES)) broken("nothing can be erased or written, and it is kept");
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
            frame_of_old(w, s, spare, third);
            if (!goes_wrong(c, h)) continue;
            snprintf(at_what, sizeof at_what, "%s %ld (%d). In the spare one %d, in the third one %d", trouble_name(h), c, h, spare, third);
            const bool kept = start(RESTARTS);
            too_good(kept, c, h, false);
            after_trial(kept);
            tried++;
        }
    }
    // The same for an update from this format: three copies, or two and an old one, or two and something else. Of any origin: from an installer or a test build of 1.4 (no mark), taken over from
    // an older version with a note that nobody has any more, or after the owner has started over. That stays as it is
    for (int s = 0; s < 3; s++) for (int kind = 0; kind < 4; kind++) for (int from = 0; from < 4; from++) if (s == 0 || kind) {
        const uint32_t begins = from == 1 ? 0x12345678 : from == 3 ? UINT32_MAX : 0, times = from > 1 ? 77 : 0;
        long n = 1;
        for (long c = 0; c <= n; c++) for (int h = 0; h < (c ? TROUBLES : 1); h++) {
            uint8_t copy[144];
            present(PHOTOS_IN_USE, 5);
            const view_t v = number(9);
            content_of(copy, &told); marked(copy, begins, times);
            for (int i = 0; i < 3; i++) copy_of(chip[i], 5, copy);
            content_of(copy, &v); marked(copy, begins, times);
            if (kind == 1) copy_of(chip[s], 4, copy);
            if (kind == 2) memset(chip[s] + 4, 0, 160);
            if (kind == 3) memset(chip[s], 0xFF, 4096);
            frame_with(2, 255, 255, 5, 0);
            if (c && !goes_wrong(c, h)) continue;
            snprintf(at_what, sizeof at_what, "%s %ld (%d), an update from the present format, sector %d is %s, mark %d", c ? trouble_name(h) : "nothing goes wrong.", c, h, s, (const char *[]){ "good", "an old copy", "put aside", "blank" }[kind], from);
            const bool kept = start(RESTARTS);
            if (!c) n = look_back();
            if (!kept && !c) broken("it is not kept");
            too_good(kept, c, h, kind > 1);
            // whichever version it is now: the settings are there, and can be changed
            calm(); weaks = 0;
            if (!kept) record = ESP_OTA_IMG_VALID;
            if (!start(POWER_ON) || !first_known || sound() < 3) broken("the settings are not in order afterwards");
            view_t w = number(8);
            ask(&w); g_settings = w.s;
            answer(settings_save(), &w);
            if (!same(&told, &w) || !start(RESTARTS)) broken("nothing can be saved afterwards");
            for (int i = 0; i < 3; i++) if (word(chip[i] + 144) != begins || word(chip[i] + 148) != times) broken("the copies have another mark afterwards");
            tried++;
        }
    }
    printf("%ld trials\n", tried);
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
static void example(bool note, fmt_note_t *n, fmt_record_t *r, const fmt_settings_t *s, const uint8_t want[164], const char *title)
{
    uint8_t sector[4096], c[144];
    n->settings = r->settings = *s;
    if (note) format_note(sector, n); else format_settings(sector, r);
    if (memcmp(sector, want, 164)) broken("formats.h makes other bytes of: %s", title);
    for (int i = 164; i < 4096; i++) if (sector[i] != 0xFF) broken("the rest of the sector is not blank: %s", title);
    settings_t t = { .interval_s = s->interval, .shuffle = (uint8_t)s->shuffle, .battery_mark = (uint8_t)s->battery_mark, .daily_min = (uint16_t)s->daily_at,
                     .local = { .offset_min = (int16_t)s->zone, .offset_after_min = (int16_t)s->change[0].zone, .change_at = s->change[0].at } };
    for (int i = 0; i < 7; i++) t.local.more[i] = (tz_change_t){ .at = s->change[i + 1].at, .offset_min = (int16_t)s->change[i + 1].zone };
    snprintf(t.name, sizeof t.name, "%s", s->name);
    calm(); weaks = 0; forget(POWER_ON);
    if (note) {
        memcpy(mac, n->mac, 6); snprintf(build, sizeof build, "%s", n->build);
        memcpy(chip[NOTE], sector, 4096);
        const note_t *g = note_get();
        if (!g || g->kind != n->kind || g->records != n->records || g->photos != n->photos || g->erasing != n->erasing || g->spare != n->spare || g->witness != n->witness ||
            g->witness_crc != n->witness_crc || g->settings_gen != n->settings_gen || memcmp(&g->settings, &t, sizeof t)) broken("the firmware reads something else in: %s", title);
        return;
    }
    // what the firmware reads there, and what it writes itself when it has to say the same: a sector that is worthless gets the same bytes
    told = (view_t){ .s = t, .photos = (uint8_t)r->photos, .crashes = (uint8_t)r->crashes }; asks = 0;
    note_of(chip[NOTE], 1, 255, 255, 0, 1, &t);
    for (int i = 0; i < 3; i++) memcpy(chip[i], sector, 4096);
    memset(chip[1], 0, 200);
    settings_init(); settings_allow(true);
    if (!tell() || settings_generation() != r->generation) broken("the firmware does not know what is in: %s", title);
    if (memcmp(chip[1], sector, 4096)) broken("the firmware writes other bytes for: %s", title);
    content_of(c, &told); copy_of(sector, r->generation, c);
    if (memcmp(chip[1], sector, 4096)) broken("this test makes other bytes of: %s", title);
}
static void formats(void)
{
    FILE *f = fopen("formats.txt", "r");
    char l[1024], name[64], text[2][64], title[200] = "";
    fmt_settings_t s = { 0 }; fmt_note_t n = { 0 }; fmt_record_t r = { 0 };
    uint8_t want[164];
    int have = 0, seen = 0;
    bool note = false;
    where = at_nothing;
    assert(f);
    while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\n")] = 0;
        char *v = strchr(l, ' ');
        if (v) *v++ = 0; else v = l + strlen(l);
        const uint32_t u = (uint32_t)strtoul(v, NULL, 10);
        if (!strcmp(l, "note") || !strcmp(l, "settings")) { note = l[0] == 'n'; have = 0; snprintf(title, sizeof title, "%s", v); memset(&s, 0, sizeof s); memset(&n, 0, sizeof n); memset(&r, 0, sizeof r); }
#define KEY(k, set) if (!strcmp(l, #k)) { set; }
        KEY(generation, r.generation = u) KEY(interval, s.interval = u) KEY(shuffle, s.shuffle = (int)u) KEY(battery_mark, s.battery_mark = (int)u) KEY(name, s.name = keep_text(name, v)) KEY(daily_at, s.daily_at = (int)u)
        KEY(zone, char *e; s.zone = (int)strtol(v, &e, 10); for (int i = 0; *e; i++) { s.change[i].at = (uint32_t)strtoul(e, &e, 10); s.change[i].zone = (int)strtol(e, &e, 10); })
        KEY(photos, r.photos = (int)u; n.photos = u) KEY(crashes, r.crashes = (int)u) KEY(app, r.app = keep_text(text[0], v)) KEY(kind, n.kind = (int)u) KEY(build, n.build = keep_text(text[1], v))
        KEY(mac, for (int i = 0; i < 6; i++) n.mac[i] = (uint8_t)strtoul(v + 3 * i, NULL, 16)) KEY(records, n.records = u) KEY(erasing, n.erasing = u) KEY(spare, n.spare = (int)u)
        KEY(witness, n.witness = (int)u) KEY(witness_crc, n.witness_crc = (uint32_t)strtoul(v, NULL, 16)) KEY(settings_gen, n.settings_gen = u)
        if (strcmp(l, "bytes")) continue;
        for (; *v; v += 2) { const char hex[3] = { v[0], v[1], 0 }; assert(have < 164); want[have++] = (uint8_t)strtoul(hex, NULL, 16); }
        if (have == 164) { example(note, &n, &r, &s, want, title); seen++; }
    }
    fclose(f);
    if (seen < 5) broken("only %d examples", seen);
}

// ---- bits: every pair of wrong bits in a copy, and in the note ----
static void bits(void)
{
    uint8_t c[144], one[4096], note[4096];
    const view_t v = number(3);
    where = at_nothing;
    content_of(c, &v);
    copy_of(one, 5, c);
    note_of(note, 1, 255, 255, 0, 1, &v.s);
    for (int a = 0; a < 164 * 8; a++) for (int b = a; b < 164 * 8; b++) {          // a == b: a single one
        uint8_t x[164];
        memcpy(x, one, 164);
        x[a / 8] ^= (uint8_t)(1 << a % 8);
        if (b != a) x[b / 8] ^= (uint8_t)(1 << b % 8);
        // This copy and another one of the same: it must not count, or somebody would take it for the newest one. Next to two good ones it changes nothing
        const int step3 = (a * 31 + b) % 3;
        for (int others = 1; others < 3; others++) {
            calm(); weaks = 0;
            if (others == 2 && (a * 7 + b) % 5) break;                             // (that takes longer: the odd one is written anew)
            for (int s = 0; s < 3; s++) memcpy(chip[s], one, 4096);
            memcpy(chip[step3], x, 164);
            if (others == 1) memset(chip[(step3 + 1) % 3], 0xFF, 4096);
            memcpy(chip[NOTE], note, 4096);
            told = v; asks = 0;
            forget(POWER_ON);
            settings_init(); settings_allow(true);
            if (tell() != (others == 2)) broken("bits %d and %d are wrong: %s", a, b, others == 2 ? "the settings are not known, with two good copies" : "the copy still counts");
        }
        // The same two bits in the note
        memcpy(x, note, 164);
        x[a / 8] ^= (uint8_t)(1 << a % 8);
        if (b != a) x[b / 8] ^= (uint8_t)(1 << b % 8);
        memcpy(chip[NOTE], x, 164);
        if (note_get()) broken("bits %d and %d are wrong, and the note still counts", a, b);
        memcpy(chip[NOTE], note, 164);
    }
    // All three copies have the same two wrong bits, at least one of them in what stands before the content: then nobody knows the settings
    for (int a = 0; a < 16 * 8; a++) for (int b = a; b < 164 * 8; b++) {
        calm(); weaks = 0; forget(POWER_ON);
        for (int s = 0; s < 3; s++) { memcpy(chip[s], one, 4096); chip[s][a / 8] ^= (uint8_t)(1 << a % 8); if (b != a) chip[s][b / 8] ^= (uint8_t)(1 << b % 8); }
        told = v; asks = 0;
        settings_init(); settings_allow(true);
        if (tell()) broken("bits %d and %d are wrong in all three copies, and something is in force", a, b);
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
    present(PHOTOS_IN_USE, 5); chip[1][20] ^= 1; memset(chip[2], 0xFF, 4096); frame_with(2, 255, 255, 5, 0); goes_back("only one copy is left");
    // what fits is kept: a first installation, and an update, also when the settings are newer than the note
    for (int i = 0; i < 3; i++) {
        present(i ? PHOTOS_IN_USE : PHOTOS_NONE_YET, 5); frame_with(i ? 2 : 1, 255, 255, i == 2 ? 3 : 5, 0);
        snprintf(at_what, sizeof at_what, "everything fits (%d)", i);
        if (!start(RESTARTS) || !settings_loaded() || settings_generation() != 5) broken("it is not kept");
        if (!i && (settings_photos() != PHOTOS_NONE_YET || !settings_photos_begun() || settings_photos() != PHOTOS_IN_USE)) broken("the beginning of the photo list is not noted");
        if (!i) { told.photos = PHOTOS_IN_USE; if (!start(RESTARTS) || settings_photos() != PHOTOS_IN_USE || !settings_photos_begun()) broken("the photo list is forgotten"); }
    }
    // The note turns bad later. Once the copies are right nobody needs it. Before that there is one copy and the witness, and without the note they say nothing
    for (int early = 0; early < 2; early++) {
        frame_of_old(1, 2, 0, 0);
        snprintf(at_what, sizeof at_what, "the note is lost %s", early ? "before the second copy is written" : "later");
        if (early) { const view_t v = told; content_of(c, &v); marked(c, word(chip[NOTE] + 160), 0); copy_of(chip[S], 1, c); record = ESP_OTA_IMG_VALID; }
        else if (!start(RESTARTS)) broken("it is not kept");
        memcpy(before, chip, sizeof chip);
        memset(chip[NOTE], 0xFF, 4096);
        for (int i = 0; i < 3; i++) if (!start(i == 1 ? WAKES : RESTARTS) || settings_loaded() == early) broken(early ? "one copy is enough" : "the settings are gone with it");
        // It was only unreadable for a while: then everything is as before
        if (early && memcmp(before, chip, 3 * 4096)) broken("nobody knows the settings, and something is written");
        memcpy(chip[NOTE], before[NOTE], 4096);
        if (!start(RESTARTS) || !settings_loaded()) broken("the note is back, and the settings are not");
    }
}

// ---- floor: what a version was confirmed with is the least that it ever has. After the confirmation it does not look at the number in the note any more (settings.c, sensible), so that has to
// follow from the copies. From every frame that has just been confirmed: an update of 1.2.0 or 1.3.0, on what the real code of these versions has left in the three sectors (old_settings.txt),
// so that their entry is still in one of them, next to it the first copy, and in the third one what was there before, or the copy of an earlier trial; or three copies, one of them odd. Then it
// starts in any trouble, and once more: some sectors cannot be read, or look blank, or take nothing, and at the same time the power fails at any write or erasure of this start or of the first two
// savings. A sector is damaged at any time in between. Then all of them answer again together. Other than in the search the generations are the real ones here, and several things go wrong at
// once. (All three may do neither for a while, then it is the supply. A single sector that does neither is broken for good: that is the part "dead") ----
typedef struct {
    int chip[3];                                   // the number in S4
    struct { int s, bit; } weak[4];
    uint32_t gen;                                  // the generation that the frame has said last
    uint8_t weaks, hurt, least, chosen;            // of the choices 0, 1, 2 of the owner: what the frame has said last, and what he has asked for last
    uint8_t untold, none[3];                       // the entry of the older version was still there, as it was, and no two copies of this one, when a start began, and since then the frame has not said anything
} day_t;
enum { DAYS = 300000, S4S = 30000 };
static struct { day_t is; int from, depth; char how[sizeof at_what]; } *D;
static uint8_t (*S4)[4096];                        // every content that a sector has had
static int days, *day_at, s4s, *s4_at, today;
static long floors;
static day_t now;
static bool from_older;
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
    // As long as the old entry is there as it was, and not two copies of this version, nothing has been saved since, and the values are those of the note. Then the generations may begin anew
    if (now.untold && n) broken("choice %d is in force, and the entry of the older version was still there", n);
    if (!now.untold && settings_generation() < now.gen) broken("generation %u was in force already, and now it is %u", now.gen, settings_generation());
    now.untold = false;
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
static bool two_of_ours(void)                      // are there two copies with the same mark, or could there be, if weak cells say so? (The sector of the old entry may be the one that takes nothing any more)
{
    static uint8_t raw[4096];
    uint8_t mark[3][8];
    bool is[3] = { false };
    for (int s = 0; s < 3; s++) for (int c = 0; c < reading(s, raw, c); c++) if (good(raw)) { is[s] = true; memcpy(mark[s], raw + 144, 8); }
    for (int s = 0; s < 3; s++) if (is[s] && is[(s + 1) % 3] && !memcmp(mark[s], mark[(s + 1) % 3], 8)) return true;
    return false;
}
static void this_day(void)                         // what is there as it was
{
    now = D[today].is;
    for (int s = 0; s < 3; s++) memcpy(chip[s], S4[now.chip[s]], 4096);
    weaks = now.weaks;
    for (int i = 0; i < weaks; i++) { weak[i].s = now.weak[i].s; weak[i].bit = now.weak[i].bit; }
    calm();
    now.untold |= from_older && untouched(W) && !two_of_ours();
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
            for (long at = 0; at <= n; at++) for (int h = 0; h < (at ? CUTS : 1); h++) {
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
    calm(); forget(POWER_ON);
    if (hidden >= 0) { wrong.from = 1; wrong.to = 1 << 30; wrong.what = READS; wrong.how = 1; wrong.where = 1 << hidden; }
    settings_init(); settings_allow(false);
    if (!settings_prove() || memcmp(&g_settings, &v.s, sizeof v.s)) broken("a trial without any trouble does not prove the storage");
    calm();
}
static void floor_from_older(const uint8_t area[3][4096], int spares, const char *name)          // the real settings area of a frame. spares: the sectors that this version can do without (a bit for each)
{
    from_older = true;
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
    const int only = getenv("FROM") ? atoi(getenv("FROM")) : -1;            // one of the frames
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
        W = 3; S = s; from_older = false;
        told = number(20);
        content_of(c, &told);
        for (int i = 0; i < 3; i++) copy_of(chip[i], 5, c);
        content_of(c, &v);
        if (odd == 1) copy_of(chip[s], 4, c);
        if (odd == 2) memset(chip[s] + 4, 0, 160);
        if (odd == 3) memset(chip[s], 0xFF, 4096);
        if (odd == 4) copy_of(chip[s], 5, c), chip[s][30] ^= 1;
        frame_with(2, 255, 255, 5, 0);
        calm(); forget(POWER_ON); settings_init(); settings_allow(false);
        now.gen = 5;
        if (!settings_loaded() && odd != 3 && odd != 4) broken("the settings are not known while it is on trial");
        snprintf(at_what, sizeof at_what, "three copies, sector %d is %s", s, (const char *[]){ "as the others", "an older one", "put aside", "blank", "damaged" }[odd]);
        floor_from();
    }
    printf("%ld starts of versions that were confirmed just before: never an older choice, or a lower generation\n", floors);
}

// ---- dead: one sector is broken for good, from any moment on and in any way. The settings stay, and nothing wears out by trying. For four wake-ups nothing that is needed is written over, so
// the owner's changes are refused; and if something was being saved just then nobody knows the settings. After that everything is as before ----
static void naps(void) { for (int i = 0; i < 4; i++) if (!start(WAKES)) broken("it ends in its sleep"); }
static bool cut_off(int s)                         // besides sector s there is the new copy of a saving that has not come to its end, and one from before
{
    const uint8_t *a = chip[(s + 1) % 3], *b = chip[(s + 2) % 3];
    return good(a) && good(b) && good(a) != good(b);
}
static bool chosen(const view_t *v) { ask(v); g_settings = v->s; const bool ok = settings_save(); answer(ok, v); return ok; }
static const struct { int what, how; } WAY[] = { { WRITES | ERASES, 0 }, { WRITES | ERASES, 1 }, { ERASES, 0 }, { ERASES, 1 }, { ERASES, 3 }, { ERASES, 4 }, { ERASES, 5 }, { WRITES, 0 }, { WRITES, 1 }, { WRITES, 4 }, { WRITES, 5 },
                                                 { READS, 0 }, { READS, 1 }, { READS, 2 }, { READS, 4 }, { READS, 6 }, { 7, 0 }, { 7, 1 }, { WRITES, 6 }, { ERASES, 6 } };
static void dead_sector(void)
{
    long frames = 0, saved = 0, refused = 0, unknown = 0, tries = 0;
    where = at_trial;
    for (int s = 0; s < 3; s++) for (size_t i = 0; i < sizeof WAY / sizeof *WAY; i++) for (long from = 1, most = 1; from <= most; from++) {
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
        record = ESP_OTA_IMG_VALID;
        snprintf(at_what, sizeof at_what, "sector %d breaks at %ld: %d (%d)", s, from, WAY[i].what, WAY[i].how);
        wrong.from = from; wrong.to = 1 << 30; wrong.what = WAY[i].what; wrong.how = WAY[i].how; wrong.where = 1 << s;
        for (int n = 0; n < 12; n++) {             // it starts, and now and then the owner chooses something else
            const long worn = wear[s];
            if (!start(n % 3 == 1 ? WAKES : RESTARTS)) broken("start %d: it ends", n);
            if (wear[s] - worn > 6) broken("start %d erases the broken sector %ld times", n, wear[s] - worn);
            if (!settings_loaded()) broken("start %d: the settings are not known", n);
            if (n % 4) continue;
            view_t v = number(10 + n);
            if (chosen(&v)) { saved++; continue; }
            refused++;
            if (settings_loaded() ? !good(chip[(s + 1) % 3]) || !good(chip[(s + 2) % 3]) : !cut_off(s)) broken("start %d: a change is refused, and yet something that is needed was written over", n);
            unknown += !settings_loaded();
            naps();
            if (!settings_loaded()) broken("start %d: a change is refused, and after four wake-ups nobody knows the settings", n);
            v = number(30 + n);
            if (!chosen(&v)) broken("start %d: a change is refused, and after four wake-ups the next one, too", n);
        }
        // and then it only wakes up, for years. Now and then it tries again, only in the broken sector: 3 times in the first waking period, then after 1, 2, 4, 8, 16, 32, 64, 96 ... more
        const int naps = from % 40 == 1 ? 1000 : 40;
        long worn[3];
        memcpy(worn, wear, sizeof worn);
        for (int n = 0; n < naps; n++) if (!start(WAKES) || !settings_loaded()) broken("wake-up %d: the settings are not known", n);
        for (int i = 0; i < 3; i++) if (wear[i] - worn[i] > (i != s ? 0 : 2 * (3 + 5 + naps / 32))) broken("%d wake-ups erase sector %d %ld times, and sector %d is the broken one", naps, i, wear[i] - worn[i], s);
        if (wear[s] - worn[s] > tries) tries = wear[s] - worn[s];
        if (from == 1) most = 120;                 // the first start and the first saving
        frames++;
    }
    printf("%ld frames, %ld savings done at once, %ld refused, %ld of them left settings that nobody knew for four wake-ups; 1000 wake-ups erase the broken sector at most %ld times, and no other one\n", frames, saved, refused, unknown, tries);
}

// ---- owner: one sector takes nothing any more, whatever is in it and whatever it shows. For four wake-ups what the owner chooses may be refused, and then nothing that is needed is written over;
// after that it is saved. When nobody knows the settings he can start over at once, and an update is kept ----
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
    static const char *IN_IT[] = { "a good copy", "an older copy", "a newer copy with another mark", "nothing", "a sector that was put aside", "a page of an older version", "a damaged copy, older", "a damaged copy of the same generation",
                                   "a damaged copy, newer", "a damaged copy, with a generation that nobody ever has", "a damaged one with the highest generation" };
    static const uint32_t GEN[] = { 5, 4, 9, 9, 9, 9, 4, 5, 7, 0xFFFFFF07, 0xFFFFFFFE };
    long frames = 0, refused = 0;
    where = at_trial;
    for (int s = 0; s < 3; s++) for (int in = 0; in < 11; in++) for (int shows = 0; shows < 4; shows++) for (int yes = 0; yes < 2; yes++) for (int known = 0; known < 2; known++) {
        uint8_t c[144];
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
        record = ESP_OTA_IMG_VALID;
        snprintf(at_what, sizeof at_what, "sector %d takes nothing (%d), shows %d, and in it is %s%s", s, yes, shows, IN_IT[in], known ? "" : ". Another one is blank");
        { const view_t v = in ? number(9) : told; content_of(c, &v); }
        if (in == 2) marked(c, 0, 1234);
        copy_of(chip[s], GEN[in], c);
        if (in == 3) memset(chip[s], 0xFF, 4096);
        if (in == 4) memset(chip[s] + 4, 0, 160);
        if (in == 5) memcpy(chip[s], old_page(1), 4096);
        if (in > 5) chip[s][99] ^= 4;
        if (!known) memset(chip[(s + 1) % 3], 0xFF, 4096);
        // What earlier savings have left at the end of the two others, where they show that they take something: also with a hole in it, after a wrong reading
        static const uint32_t WORD[] = { 0xFFFFFFFF, 0x7FD7FFFE, 0x3FFFFBFC, 1, 0x80000001, 0xA5A5A5A5, 0, 0x18 };
        for (int o = 1; o < 3; o++) fmt_put(chip[(s + o) % 3] + 0xF00, WORD[(frames / 3 + o) % 8], 4);
        dead.place = s + 1; dead.shows = shows; dead.yes = yes;
        for (int i = 0; i < 6; i++) {
            if (!start(i ? RESTARTS : POWER_ON)) broken("start %d: it ends", i);
            // Something newer, and damaged, at least now and then. Is that the beginning of a saving that was cut off? Nobody can tell
            if (!settings_loaded() && known && !i && (in == 8 || (in == 2 && shows == 3))) naps();
            if (!settings_loaded() && (known || i)) broken("start %d: nobody knows the settings", i);
            if (!settings_loaded()) must_save("starting over, when nobody knows the settings", true);
            view_t v = told; v.s = number(900 + i).s;
            if (!chosen(&v)) {
                refused++;
                if (!settings_loaded() && !cut_off(s)) broken("a change is refused, and nobody knows the settings any more");
                if (!good(chip[(s + 1) % 3]) || !good(chip[(s + 2) % 3])) broken("a change is refused, and yet something that is needed was written over");
            }
            naps();
            must_save("a change after four wake-ups", false);
            if (i % 2) { must_save("starting over", true); must_save("a change after that", false); }
            if (i != 3) continue;
            record = ESP_OTA_IMG_PENDING_VERIFY;
            frame_with(2, 255, 255, settings_generation(), 0);
            if (!start(RESTARTS)) broken("an update goes back");
            naps();
            must_save("a change after an update, after four wake-ups", false);
        }
        frames++;
    }
    dead.place = 0;
    printf("%ld frames, %ld changes refused at first\n", frames, refused);
}

// ---- overlap: a sector stops working after a start, and that comes out while the next choice is saved. In the same moment, from any access on, the others stop working as well, or the power fails. And
// all of that passes. Then the settings are there, the last ones or the new ones. For a saving that finds a sector bad writes over nothing that is needed, and the next ones do not either, until the frame has
// woken up four times ----
static bool chooses(const view_t *v)               // true: it is saved. A power cut may end it
{
    if (setjmp(out)) return false;
    ask(v); g_settings = v->s;
    const bool ok = settings_save();
    answer(ok, v);
    return ok;
}
static void overlap(void)
{
    long frames = 0, refused = 0;
    where = at_trial;
    for (int older = 0; older < 4; older++) for (int s = 0; s < 3; s++) for (size_t i = 0; i < sizeof WAY / sizeof *WAY - 2; i++) for (long c = 0, n = 0; c <= n; c++) for (int h = 0; h < (c ? WAYS + CUTS : 1); h++) {
        uint8_t was[144];
        view_t v = number(9);
        content_of(was, &v);
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        if (older < 3) copy_of(chip[older], 4, was);
        snprintf(at_what, sizeof at_what, "sector %d has an older copy, sector %d stops working: %d (%d); and from access %ld on all of them: %d", older, s, WAY[i].what, WAY[i].how, c, h);
        calm();
        if (!start(POWER_ON) || !settings_loaded()) broken("it does not start");
        calm();
        wrong.from = 1; wrong.to = 1 << 30; wrong.what = WAY[i].what; wrong.how = WAY[i].how; wrong.where = 1 << s;
        if (c && h < WAYS) { wrong2.from = c; wrong2.to = 1 << 30; wrong2.what = 7; wrong2.how = h; wrong2.where = 7; }
        if (c && h >= WAYS) { cut = c; cut_how = h - WAYS; }
        v = number(77);
        bool ok = chooses(&v);
        if (!c) n = calls;
        for (int k = 0; !c && k < 4; k++) {        // and if only that sector does not work: when that comes out a change is refused, and after four wake-ups the next one is saved
            const bool late = !ok;
            if (late) naps();
            if (!settings_loaded()) broken("change %d after that: nobody knows the settings", k);
            v = number(78 + k);
            ok = chooses(&v);
            if (late && !ok) broken("change %d after that is refused, and it has woken up four times", k);
            refused += !ok;
        }
        calm();
        if (h < WAYS) weaks = 0;                   // (cells that stay in between would be damage that does not pass)
        for (mood = 0; mood < 2; mood++) if (!start(POWER_ON) || !settings_loaded()) broken("everything works again, and nobody knows the settings");
        frames++;
    }
    printf("%ld frames. A single sector was found %ld times by one of the later changes\n", frames, refused);
}

// ---- silent: one sector says nothing, or nonsense, for a whole start or for up to three wake-ups after it, and then it is as before. Meanwhile the power fails, some accesses go wrong anywhere, and
// the owner chooses something. That must never cost the settings: when it is over they are there, at once. (Nothing is damaged from outside, and it is one sector at a time. Then there is no excuse)
// First each case with one more thing that goes wrong, at every access; then random ones, with writing that fails one time in five, as in the lives of board/test_observer.c. Only there two power
// failures can come together that leave something behind: each in the last moment of writing a copy, so that both copies have a cell between 0 and 1. Then two places are damaged at the same time (DESIGN.md,
// section 10), and as long as both cells read wrong nobody knows the settings. Exactly that is allowed, and counted: with the cells as they should be the settings have to be there ----
static const struct { int what, how; } MUTE[] = { { READS, 0 }, { READS, 1 }, { READS, 2 }, { READS, 4 }, { READS, 6 }, { 7, 0 }, { 7, 1 } };
static const uint32_t LEFT[][3] = { { 5, 5, 5 }, { 6, 5, 5 }, { 5, 6, 5 }, { 5, 5, 6 }, { 6, 6, 5 }, { 6, 5, 6 }, { 5, 6, 6 } };         // as savings leave it that are done, or were cut off
static int mute = -1;                              // this sector is silent now
static void not_seen(void)                         // the one doubt that is left (DESIGN.md, section 10): the silent one still has the new copy of a saving that has not come to its end. Then
{                                                  // that may come to light, although the frame has said something else meanwhile
    view_t v = told;
    if (mute < 0 || good(chip[mute]) <= settings_generation()) return;
    memcpy(&v.s, chip[mute] + 16, sizeof v.s);
    if (!same(&v, &told)) ask(&v);
}
static void left_by(const uint32_t gen[3])         // the newest is told already if two have it
{
    uint8_t c[144];
    view_t v = number(3);
    present(PHOTOS_IN_USE, 5);
    for (int s = 0; s < 3; s++) if (gen[s] == 6) { content_of(c, &v); copy_of(chip[s], 6, c); }
    if (gen[0] + gen[1] + gen[2] > 16) told = v; else if (gen[0] + gen[1] + gen[2] > 15) ask(&v);
    frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
}
enum { USUAL_ONES = 1000 };                        // a choice: the owner wants the usual settings
static bool lives(start_t how, int choice)         // one waking period. false: it did not come to its end
{
    if (!start(how)) return false;
    if (setjmp(out)) return false;
    if (choice < 0) return true;
    view_t v = told; v.s = choice == USUAL_ONES ? usual(told.photos, told.crashes).s : number(20 + choice).s;
    if (settings_loaded()) { ask(&v); g_settings = v.s; const bool ok = choice == USUAL_ONES ? settings_reset() : settings_save(); answer(ok, &v); }
    for (int i = 0; i < 2; i++) { if (!settings_loaded()) settings_retry(); tell(); }
    return true;
}
// An earlier trouble says nothing about this one, and the count of waking periods must not go on. Either this sector could not be read, has lost its copy by that, works again, and the owner's
// change is what gives it one, before the frame has tried again. Or another sector has taken and said nothing, and this one follows without a pause
static void earlier(int s, bool same_one, int choice)
{
    for (int i = 0; i < (same_one ? 3 : 4); i++) {
        calm();
        wrong.from = 1; wrong.to = 1 << 30; wrong.what = same_one ? READS : 7; wrong.how = 0; wrong.where = 1 << (same_one ? s : (s + 1) % 3);
        if (!lives(i ? WAKES : POWER_ON, -1)) broken("it ends");
    }
    calm();
    if (same_one && !lives(WAKES, choice)) broken("it ends");
}
static long undecided;                             // so many times that was the reason
static bool two_between(void)
{
    unsigned places = 0;
    for (int i = 0; i < weaks; i++) if (weak[i].bit < 164 * 8 && good(chip[weak[i].s])) places |= 1u << weak[i].s;
    return places & (places - 1);
}
static void is_over(const char *text, bool twice)  // twice: more than one power failure
{
    int known = 0;
    calm(); mute = -1;
    for (mood = 0; mood < 2; mood++) {             // all such cells say 0, then all say 1
        if (!start(POWER_ON) || (!settings_loaded() && !(twice && two_between()))) broken("%s, and nobody knows the settings", text);
        known += settings_loaded();
    }
    mood = 0;
    if (!known) broken("%s, and nobody knows the settings, whatever the cells between 0 and 1 say", text);
    if (known < 2) undecided++;
    if (!start(RESTARTS) || (sound() < 3 && known == 2)) broken("%s, and there are not three copies", text);
}
static void silent(void)
{
    static bool dull[2048];                        // one of many equal readings in a row: the same as the first of them
    long frames = 0, most = 0, m_;
    where = at_trial; still_to_come = not_seen;
    for (int s = 0; s < 3; s++) for (size_t m = 0; m < sizeof MUTE / sizeof *MUTE; m++) for (size_t l = 0; l < sizeof LEFT / sizeof *LEFT; l++) for (int periods = 1; periods < 5; periods += 3) for (int owner = 0; owner < 2; owner++) for (int before = 0; before < (l || periods > 1 || !owner ? 1 : 3); before++) {
        // which: the waking period in which one more thing goes wrong. h: the power fails, or that access goes wrong, if it is one to the other sectors
        for (int which = 0; which < periods; which += 3) for (long c = 0, n = 0; c <= n; c++) for (int h = 0; h < (!c ? 1 : dull[c - 1] ? 0 : CUTS + WAYS); h++) {
            mute = -1; left_by(LEFT[l]);
            snprintf(at_what, sizeof at_what, "sector %d is silent, %d (%d), for %d starts%s, left are %u %u %u; in start %d, access %ld: %d; the owner %s", s, MUTE[m].what, MUTE[m].how, periods,
                     (const char *[]){ "", ", and it has been before", ", right after another one" }[before], LEFT[l][0], LEFT[l][1], LEFT[l][2], which, c, h, owner ? "chooses" : "is not there");
            if (before) earlier(s, before == 1, 40);
            for (int i = 0; i < periods; i++) {
                calm(); mute = s;
                wrong.from = 1; wrong.to = 1 << 30; wrong.what = MUTE[m].what; wrong.how = MUTE[m].how; wrong.where = 1 << s;
                if (c && i == which && h < CUTS) { cut = c; cut_how = h; }
                if (c && i == which && h >= CUTS) { wrong2.from = wrong2.to = c; wrong2.what = 7; wrong2.how = h - CUTS; wrong2.where = 7 & ~(1 << s); }
                const bool done = lives(i || before ? WAKES : POWER_ON, owner ? i : -1);
                if (!c && i == which) for (n = calls < 2048 ? calls : 2048, m_ = 0; m_ < n; m_++) dull[m_] = did[m_].what == READS && did[m_].at > 256 && did[m_].at < 3840;
                if (!done && end != POWER_CUT) broken("it ends");
                if (!done) { calm(); break; }      // (the next start is one after a power cut)
            }
            if (n > most) most = n;
            is_over("a sector was silent for a while, and one more thing went wrong", false);
            frames++;
        }
    }
    printf("%ld frames, up to %ld accesses\n", frames, most);
    // And the rule itself: nothing that is needed is written over in the start in which a trouble begins. A sector has lost its copy, and gets it back in a start in which another one is read wrong, twice in
    // the same way, at any access. In the next start it is silent again, and the owner chooses something, or wants the usual settings. That is a new trouble, so both others stay as they are
    long again = 0;
    for (int s = 0; s < 3; s++) for (int h = 0; h < WAYS; h++) for (int other = 0; other < 3; other++) for (int reset = 0; reset < 2; reset++) for (long c = 1, n = 1; other != s && c <= n; c++) {
        mute = -1; left_by(LEFT[0]);
        snprintf(at_what, sizeof at_what, "sector %d gets its copy back, and sector %d is read wrong (%d) at access %ld; then a %s", s, other, h, c, reset ? "reset" : "change");
        earlier(s, true, -1);
        calm(); wrong2.from = c; wrong2.to = c + 1; wrong2.what = READS; wrong2.how = h; wrong2.where = 1 << other;
        if (!lives(WAKES, -1)) broken("it ends");
        n = calls;
        if (!good(chip[s])) continue;              // it has not got it back: then it is the same trouble
        const long worn = wear[(s + 1) % 3] + wear[(s + 2) % 3];
        calm(); mute = s; wrong.from = 1; wrong.to = 1 << 30; wrong.what = READS; wrong.where = 1 << s;
        if (!lives(WAKES, reset ? USUAL_ONES : 60)) broken("it ends");
        if (wear[(s + 1) % 3] + wear[(s + 2) % 3] != worn) broken("a copy that is needed was written over in the start in which the trouble began");
        is_over("a sector was silent again", false);
        again++;
    }
    printf("%ld times a sector was silent again right after it had got its copy back\n", again);
}
static void silent_lives(void)
{
    const int first = getenv("SEED") ? atoi(getenv("SEED")) : 1, many = getenv("LIVES") ? atoi(getenv("LIVES")) : 3000;
    long starts = 0, cuts = 0, times = 0, saved = 0, refused = 0, unknown = 0;
    where = at_trial; still_to_come = not_seen;
    for (int seed = first; seed < first + many; seed++) {
        srand((unsigned)seed);
        left_by(LEFT[0]);
        snprintf(at_what, sizeof at_what, "seed %d", seed);
        int way = 0, naps_left = 0, ill[3] = { 0 };                          // ill: so many starts, one after the other, have left this sector without a copy that can be read
        mute = -1;
        start_t how = POWER_ON;
        for (int n = 0, choice = 0; n < 60; n++) {
            calm();
            // After four wake-ups in a row a sector is broken, whatever it was each time. So not that long. (Any other start begins the count anew)
            if (mute < 0 && !(rand() % 4)) { mute = rand() % 3; way = rand() % (int)(sizeof MUTE / sizeof *MUTE); naps_left = 1 + rand() % 3; if (ill[mute] + naps_left > 4) mute = -1; else times++; }
            if (mute >= 0) { wrong.from = 1; wrong.to = rand() % 3 ? 1 << 30 : 1 + rand() % 400; wrong.what = MUTE[way].what; wrong.how = MUTE[way].how; wrong.where = 1 << mute; }
            const int more = rand() % 4;
            if (more == 0) { cut = 1 + rand() % (rand() % 2 ? 80 : 500); cut_how = rand() % CUTS; }
            if (more == 1) { fails_one_in = 5; }
            if (more == 2) { wrong2.from = 1 + rand() % 200; wrong2.to = wrong2.from + rand() % 3; wrong2.what = READS; wrong2.how = rand() % WAYS; wrong2.where = 7; }
            const long before_it = settings_loaded() ? (long)settings_generation() : 0;
            const bool done = lives(how, rand() % 3 ? choice++ % 300 : -1);
            fails_one_in = 0; starts++;
            if (done) { if (!settings_loaded()) unknown++; else if ((long)settings_generation() > before_it) saved++; else refused++; }
            if (!done && end != POWER_CUT) broken("it ends");
            cuts += !done;
            for (int s = 0; s < 3; s++) ill[s] = s != mute && good(chip[s]) ? 0 : how == WAKES ? ill[s] + 1 : 1;
            how = !done ? POWER_ON : rand() % 5 ? WAKES : RESTARTS;
            if (mute >= 0 && !--naps_left) { mute = -1; if (rand() % 2) { is_over("a sector was silent for a while", true); how = WAKES; } }
        }
        is_over("in the end everything works again", true);
    }
    printf("%ld times nobody knew them, because two places had a cell between 0 and 1\n", undecided);
    printf("%d lives, %ld starts, %ld power cuts, %ld times a sector was silent; after %ld starts there were newer settings, after %ld the same, and after %ld nobody knew them for the moment\n", many, starts, cuts, times, saved, refused, unknown);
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
        for (long i = 0; i < calls && i < 2048; i++) if (did[i].what == LOADER && did[i].at) at = i + 1;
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
        naps();                                    // (then it is taken for broken, see "dead")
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
        naps();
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
            if (i % 2) { naps(); must_save("a change", false); }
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
    printf("%ld frames\n", frames);
}

// ---- again: the owner starts over again and again, and the source of random numbers gives the same one each time. The mark is a new one all the same ----
static void again(void)
{
    static const uint32_t AT[] = { 0, 1, 99, UINT32_MAX - 1, UINT32_MAX };
    where = at_trial;
    for (size_t i = 0; i < sizeof AT / sizeof *AT; i++) for (int damage = 0; damage < 4; damage++) for (int note = 0; note < 3; note++) {
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0);
        if (note == 1) memset(chip[NOTE], 0xFF, 4096);
        if (note == 2) { frame_of_old(1, 2, 1, 3); note_of(chip[NOTE], 2, 2, 1, 5, 0, &told.s); }
        record = ESP_OTA_IMG_VALID;
        stuck = 1; stuck_at = AT[i];
        for (int n = 0; n < 12; n++) {
            uint8_t was[3][4096];
            snprintf(at_what, sizeof at_what, "the random number is always %u; damage %d, note %d, number %d", AT[i], damage, note, n);
            for (int s = 0; s < 3; s++) if (damage == 3 || s != (n + damage) % 3) chip[s][damage ? 40 : 162] ^= 0x10;            // (their marks can be read)
            memcpy(was, chip, sizeof was);
            if (!start(POWER_ON) || settings_loaded()) broken("there is one copy at most, and the settings are known");
            must_save("starting over", true);
            for (int s = 0; s < 3; s++) for (int o = 0; o < 3; o++) if (good(chip[s]) && !memcmp(chip[s] + 144, was[o] + 144, 8)) broken("a mark that was there before");
            if (sound() < 3 || !word(chip[0] + 148)) broken("not three copies with a mark");
            must_save("a change", false);
        }
    }
    stuck = 0;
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
    long frames = 0, lost = 0;
    where = at_trial;
    for (int s = 0; s < 3; s++) for (int shows = 0; shows < 3; shows++) for (int in = 0; in < 3; in++) for (long c = 0, n = 0; c <= n; c++) for (int h = 0; h < (c ? CUTS : 1); h++) {
        present(PHOTOS_NONE_YET, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        if (in == 1) memset(chip[s], 0xFF, 4096);
        if (in == 2) chip[s][120] ^= 3;
        snprintf(at_what, sizeof at_what, "sector %d takes nothing, shows %d (%d), power cut at %ld (%d)", s, shows, in, c, h);
        dead.place = s + 1; dead.shows = shows; dead.yes = 0;
        if (!start(POWER_ON) || !settings_loaded()) broken("the settings are not known");
        view_t v = told;
        v.photos = PHOTOS_IN_USE;
        const long from = calls;
        if (c) { cut = from + c; cut_how = h; }
        ask(&v);
        const bool done = a_photo_comes(&v);
        if (!c) { n = calls - from; if (!done) broken("nothing goes wrong, and it is refused"); }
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
// ---- moment: a sector has only a bad moment, or some, and from then on the frame sleeps and wakes up for months, without a restart. Then it gets its copy back, or the next damage would
// be one too many. And what the frame has to note for itself is noted in the end ----
static void moment(void)
{
    char *const text = at_moment_text;
    const size_t room = sizeof at_moment_text;
    long frames = 0, longest = 0;
    where = at_moment;
    for (int s = 0; s < 3; s++) for (int kind = 1; kind < 8; kind++) for (int how = 0; how < WAYS; how++) for (int until = 1; until < 300; until += until < 60 ? 1 : 60) {
        // it is in one of the readings, or in the writing after a cell has changed; for the first accesses of a waking period, or for one waking period after the other
        const int periods = until < 60 ? 1 : until / 60 * 9 - 8;
        snprintf(text, room, "sector %d, accesses of kind %d go wrong (%d), up to number %d of each of %d wake-ups", s, kind, how, until, periods);
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        if (!start(POWER_ON) || !settings_loaded()) broken("it does not start");
        if (!(kind & READS)) chip[s][100] ^= 1;
        why = ESP_RST_DEEPSLEEP; woken = WAKE_TIMER;
        for (int i = 0; i < periods; i++) {
            calm(); wrong.from = 1; wrong.to = periods > 1 ? 1 << 30 : until; wrong.what = kind; wrong.how = how; wrong.where = 1 << s;
            if (!start(WAKES) || !settings_loaded()) broken("two others are good, and nobody knows the settings");
        }
        calm(); weaks = 0;                         // (no cell stays in between)
        long more = 0;
        do {
            if (++more > (periods > 1 ? 33 : 2)) broken("after %ld more wake-ups it still has no copy", more - 1);
            if (!start(WAKES) || !first_known) broken("the settings are gone");
        } while (sound() < 3);
        if (more > longest) longest = more;
        // weeks later a cell in another sector changes for good
        chip[(s + 1) % 3][60] ^= 8;
        if (!start(WAKES) || !first_known) broken("then a cell in another sector changes, and nobody knows the settings");
        if (sound() < 3) broken("then a cell in another sector changes, and that is not put right");
        frames++;
    }
    // The frame has something to note: that there is a list of photos now, and that it has crashed. For some waking periods nothing can be written
    for (int kind = 1; kind < 4; kind++) for (int how = 0; how < WAYS; how++) for (int periods = 1; periods < 80; periods += periods < 9 ? 1 : 10) {
        snprintf(text, room, "for %d waking periods accesses of kind %d go wrong (%d)", periods, 2 * kind, how);
        present(PHOTOS_NONE_YET, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        if (!start(POWER_ON) || !settings_loaded()) broken("it does not start");
        long more = 0;
        for (int i = 0; i < periods + 40; i++) {
            calm(); weaks = 0;
            if (i < periods) { wrong.from = 1; wrong.to = 1 << 30; wrong.what = 2 * kind; wrong.how = how; wrong.where = 7; }
            { view_t v = told; v.crashes = 1; ask(&v); v.photos = PHOTOS_IN_USE; ask(&v); v.crashes = told.crashes; ask(&v); }
            why = i ? ESP_RST_DEEPSLEEP : ESP_RST_PANIC; woken = i ? WAKE_TIMER : WAKE_RESET;
            if (!start(i ? WAKES : RESTARTS)) broken("it ends");
            { view_t v = told; v.photos = PHOTOS_IN_USE; ask(&v); }
            for (int k = 0; k < 20; k++) { settings_photos_begun(); if (!settings_loaded()) settings_retry(); tell(); }       // (main.c asks for that every five seconds)
            if (i >= periods && settings_photos() == PHOTOS_IN_USE && settings_crashes(build) == 1) break;
            more = i - periods + 1;
        }
        if (more > (periods == 1 ? 2 : 33)) broken("after %ld more wake-ups it is not noted that there are photos and that it has crashed", more);
        if (more > longest) longest = more;
        frames++;
    }
    printf("%ld frames, after at most %ld more wake-ups everything is in order again\n", frames, longest);
}
// ---- table: what counts, by the words of DESIGN.md: two good copies with the same mark are needed, the higher generation is in force, and the same generation with two contents is nothing.
// Every combination ----
static uint32_t MARKS[3][2];                       // three origins
static void counting(void)
{
    static char text[140];
    static uint8_t is[4][4096];
    where = at_nothing;
    MARKS[1][0] = 0x12345678; MARKS[2][1] = 99;
    for (int bad = 0; bad < 4; bad++) for (int marks = 0; marks < 27; marks++) for (int code = 0; code < 7 * 7 * 7; code++) {       // for each sector: nothing good, or generation 1 to 3 with one
        int gen[3], id[3], of[3], top = -1;                                                                                        // content or another
        uint8_t c[144];
        bool clash = false;
        present(PHOTOS_IN_USE, 1); frame_with(1, 255, 255, 1, 0);
        for (int s = 0, k = code, m = marks; s < 3; s++, k /= 7, m /= 3) {
            gen[s] = (k % 7 + 1) / 2; id[s] = k % 7 % 2; of[s] = m % 3;
            const view_t v = number(10 * gen[s] + id[s]);
            content_of(c, &v); marked(c, MARKS[of[s]][0], MARKS[of[s]][1]); copy_of(chip[s], gen[s] ? (uint32_t)gen[s] : 9, c);
            if (!gen[s] && bad == 0) memset(chip[s], 0xFF, 4096);
            if (!gen[s] && bad == 1) memset(chip[s], 0, 4096);
            if (!gen[s] && bad == 2) chip[s][99] ^= 4;                         // looks like a newer one, and is damaged
            if (!gen[s] && bad == 3) memset(chip[s] + 4, 0, 160);
        }
        for (int s = 0; s < 3; s++) for (int o = 0; o < 3; o++) if (o != s && gen[s] && gen[o] && of[s] == of[o] && (top < 0 || gen[s] > gen[top])) top = s;
        for (int s = 0; top >= 0 && s < 3; s++) clash |= of[s] == of[top] && gen[s] == gen[top] && id[s] != id[top];
        const bool should = top >= 0 && !clash;
        told = number(should ? 10 * gen[top] + id[top] : 0); asks = 0;
        memcpy(is, chip, sizeof is);
        snprintf(text, sizeof text, "generations %d %d %d, contents %d %d %d, marks %d %d %d", gen[0], gen[1], gen[2], id[0], id[1], id[2], of[0], of[1], of[2]);
        record = ESP_OTA_IMG_VALID; why = ESP_RST_POWERON;
        if (!start(POWER_ON)) broken("a confirmed version ends");
        if (settings_loaded() != should) broken("%s: %s", text, should ? "the settings are not known" : "something is in force");
        if (should) {
            // Then it is put right, and it can lose any one of the three
            memcpy(is, chip, sizeof is);
            for (int s = 0; s < 3; s++) {
                memcpy(chip, is, sizeof is); memset(chip[s], s ? 0xFF : 0, 4096);
                if (!start(POWER_ON) || !settings_loaded()) broken("%s: without sector %d they are gone", text, s);
            }
            continue;
        }
        view_t v = number(77);
        g_settings = v.s;
        if (settings_save() || settings_photos_begun() || settings_note_crashes(build, 2) || settings_prove()) broken("%s: nobody knows the settings, and something is saved", text);
        if (memcmp(is, chip, sizeof is)) broken("%s: nobody knows the settings, and something is written", text);
        v = usual(PHOTOS_IN_USE, 0); ask(&v);
        answer(settings_reset(), &v);
        if (!same(&told, &v)) broken("%s: a reset does not end it", text);
        for (int s = 0; s < 3; s++) for (int o = 0; o < 3; o++) if (word(is[o]) == 0x54534150 && !memcmp(is[o] + 144, chip[s] + 144, 8)) broken("%s: after a reset the copies have a mark that was there before", text);
        if (!start(POWER_ON) || !settings_loaded()) broken("%s: after a reset they are gone again", text);
    }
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

// ---- wear: a change costs three erasures, one of each sector, and one wrong reading none; and what is there already is not written again. With a sector that is broken for good it goes on as long, also when there is no
// place left for the question whether the others take something ----
static void wears(void)
{
    enum { N = 900 };
    where = at_nothing;
    present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
    if (!start(RESTARTS)) broken("it does not start");
    for (int again = 0; again < 2; again++) for (int i = 0; i < N; i++) {
        view_t v = told; v.s = number(i).s;
        if (again) v = told;
        ask(&v); g_settings = v.s;
        const bool ok = settings_save();
        answer(ok, &v);
        if (!ok) broken("change %d is not saved", i);
    }
    for (int s = 0; s < 3; s++) if (wear[s] != N) broken("%d changes erase sector %d %ld times", N, s, wear[s]);
    for (int s = 0; s < 3; s++) {
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        memset(chip[s], 0xFF, 4096);
        for (int o = 0; o < 3; o++) if (o != s) memset(chip[o] + 3840, 0, 256);
        dead.place = s + 1;
        if (!start(RESTARTS) || !settings_loaded()) broken("one sector is broken, and nobody knows the settings");
        naps();
        for (int i = 0; i < 3000; i++) { view_t v = told; v.s = number(i).s; ask(&v); g_settings = v.s; const bool ok = settings_save(); answer(ok, &v); if (!ok) broken("one sector is broken, and change %d is refused", i); }
        for (int o = 0; o < 3; o++) if (o != s && wear[o] > 3000) broken("3000 changes erase sector %d %ld times", o, wear[o]);
        dead.place = 0;
    }
    // One reading that goes wrong is no reason to erase anything: then it is read again
    for (int how = 0; how < WAYS; how++) for (long c = 1, n = 1; c <= n; c++) {
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        calm(); wrong.from = wrong.to = c; wrong.what = READS; wrong.how = how; wrong.where = 7;
        if (!start(RESTARTS) || !settings_loaded()) broken("access %ld goes wrong (%d), and nobody knows the settings", c, how);
        n = calls;
        if (wear[0] + wear[1] + wear[2]) broken("access %ld goes wrong (%d), and a sector is erased", c, how);
    }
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

// ---- crashes: how often it has crashed in a row is counted in memory, and in the settings for when the power fails. What cannot be read is no reason to begin anew; another program is ----
static void crashes(void)
{
    where = at_nothing;
    for (int blind = 0; blind < 3; blind++) for (int other = 0; other < 2; other++) {        // blind: the settings cannot be read, or not the memory
        present(PHOTOS_IN_USE, 5); frame_with(1, 255, 255, 5, 0); record = ESP_OTA_IMG_VALID;
        still_to_come = NULL;
        for (int i = 0; i < GUARD_LIMIT; i++) {
            why = i ? ESP_RST_PANIC : ESP_RST_POWERON;
            { view_t v = told; for (int n = 0; n <= GUARD_LIMIT; n++) { v.crashes = (uint8_t)n; ask(&v); } }
            if (!start(i ? RESTARTS : POWER_ON) || guard_count() != i || settings_crashes(build) != i) broken("crash %d is counted as %d, and noted as %d", i, guard_count(), settings_crashes(build));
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
// how many sectors have a sound copy: DESIGN.md says that two are enough ----
static uint64_t dice;
static uint32_t roll(uint32_t n) { dice = dice * 6364136223846793005u + 1442695040888963407u; return (uint32_t)(dice >> 33) % n; }
static struct { long starts, unknown, saved, refused, kept, back, cuts, resets, peeks, damaged, quiet; } L;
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
static bool enough(void)                           // for a confirmed version: two copies; or the witness, and a first copy with the values and the mark of the note
{
    bool first = false;
    for (int s = 0; s < 3; s++) {
        bool well = good(chip[s]) && !memcmp(chip[s] + 16, note + 56, 104) && chip[s][120] == PHOTOS_IN_USE && !chip[s][121] && word(chip[s] + 144) == word(note + 160) && !word(chip[s] + 148);
        for (int i = 0; i < weaks; i++) well &= weak[i].s != s || weak[i].bit >= 164 * 8;
        first |= well;
    }
    return sound() > 1 || (first && note_fits(true));
}

// What was there comes back after a look at what might be
__attribute__((no_sanitize("address"))) static void world(bool back)
{
    static char kept[150000];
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
    const uint32_t len = s == NOTE || (s == note[45] && !good(chip[s])) ? 4096 : 164, how = roll(6);
    if (how == 0) memset(chip[s], 0xFF, 4096);
    if (how == 1) memset(chip[s], 0, 4096);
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

static int guard_has = -1;                         // the crashes in a row that the guard has counted since this start, and writes down as soon as it can. -1: it goes by what the storage says
static uint8_t count(uint8_t n) { return guard_has >= 0 ? (uint8_t)guard_has : (why == ESP_RST_POWERON || woken == WAKE_BUTTON) && n > 3 ? 3 : n; }
static void ask_count(void)                        // so each of the records that may be in force may get this count
{
    for (int i = asks; i >= 0; i--) { view_t v = i ? asked[i - 1] : told; v.crashes = count(v.crashes); if (!same(&v, &told)) ask(&v); }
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
        const bool easy = !cut && !wrong.to && sound() == 3, alike = !memcmp(chip[0], chip[1], 164) && !memcmp(chip[0], chip[2], 164);
        const long worn = wear[0] + wear[1] + wear[2];
        const uint32_t what_now = roll(9);
        if (!settings_loaded() && roll(4)) { ask_count(); settings_retry(); guard_adopt(); happens("it looks for its settings again: %s", tell() ? "there they are" : "nobody knows them"); }
        else if (!settings_loaded() || what_now == 8) {
            if (settings_loaded() && roll(3)) continue;
            v = settings_loaded() ? usual(told.photos, told.crashes) : usual(PHOTOS_IN_USE, 0);
            happens("the owner wants the usual settings");
            ask(&v); ok = settings_reset(); L.resets++;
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
            if (easy && (!ok || (alike && wear[0] + wear[1] + wear[2] != worn))) broken("nothing has changed, and saving that %s", ok ? "costs erasures" : "is refused");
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
    for (int i = 0; i < 33; i++) {
        starts(WAKES);
        if (!start(WAKES) || !settings_loaded()) broken("wake-up %d of a quiet time: the settings are not known", i);
        counts();
    }
    if (sound() < 3) broken("after 33 quiet wake-ups there are not three copies");
    if (settings_crashes(build) != guard_count()) broken("after 33 quiet wake-ups the crashes in a row are not noted");
    view_t v = told; v.photos = PHOTOS_IN_USE;
    ask(&v);
    const bool ok = settings_photos_begun();
    answer(ok, &v);
    if (!ok) broken("after 33 quiet wake-ups the beginning of the photo list cannot be noted");
    L.quiet++;
}
static void one_life(void)
{
    dice = (uint64_t)seed * 0x9E3779B97F4A7C15u; entries = 0; builds = choices = 0; counted.there = false;      // nothing is left of the life before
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
    for (seed = from; seed < from + lives; seed++) one_life();
    printf("%ld lives: %ld starts, %ld of them without knowing the settings; %ld savings done, %ld refused; %ld new versions kept, %ld went back; %ld power cuts, %ld resets, %ld times damage; %ld looks ahead, %ld quiet times\n",
           lives, L.starts, L.unknown, L.saved, L.refused, L.kept, L.back, L.cuts, L.resets, L.damaged, L.peeks, L.quiet);
    if (lives > 500 && (L.saved < 5 * lives || L.refused < lives || L.kept < lives || L.back < lives || L.cuts < lives || L.unknown < lives / 10)) broken("too little has happened");
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } PART[] = { { "formats", formats }, { "bits", bits }, { "search", search }, { "trial", trial }, { "years", years }, { "notes", notes }, { "floor", lowest }, { "dead", dead_sector },
        { "table", counting }, { "values", values }, { "wear", wears }, { "without", without }, { "loader", loader }, { "crashes", crashes }, { "moment", moment }, { "owner", owner }, { "overlap", overlap }, { "silent", silent }, { "silent_lives", silent_lives }, { "later", later }, { "again", again }, { "begun", begun }, { "life", life } };
    if (argc < 2) return 1;
    for (size_t i = 0; i < sizeof PART / sizeof *PART; i++) if (!strcmp(argv[1], PART[i].name)) { forget(POWER_ON); PART[i].run(); printf("%s ok\n", argv[1]); return 0; }
    printf("no such part\n");
    return 1;
}
