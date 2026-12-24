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

// ---- the ledger ----
typedef struct { settings_t s; uint8_t photos, crashes, none[2]; } view_t;         // what can be asked for and told
static view_t told, asked[4];
static int asks;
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
    return true;
}
static void ask(const view_t *v) { for (int i = 0; i < asks; i++) if (same(&asked[i], v)) return; assert(asks < 4); asked[asks++] = *v; }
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
static fmt_settings_t fmt_of(const settings_t *s)
{
    fmt_settings_t f = { .interval = s->interval_s, .shuffle = s->shuffle, .battery_mark = s->battery_mark, .daily_at = s->daily_min, .zone = s->local.offset_min, .name = s->name };
    f.change[0].at = s->local.change_at; f.change[0].zone = s->local.offset_after_min;
    for (int i = 0; i < 7; i++) { f.change[i + 1].at = s->local.more[i].at; f.change[i + 1].zone = s->local.more[i].offset_min; }
    return f;
}
static void note_of(uint8_t sector[4096], int kind, int spare, int witness, uint32_t crc, uint32_t gen, const settings_t *s)
{
    fmt_note_t n = { .kind = kind, .build = build, .spare = spare, .witness = witness, .witness_crc = crc, .settings_gen = gen, .settings = fmt_of(s) };
    if (kind == 2) { n.records = 77; n.photos = 5; n.erasing = 1; }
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
// with them is to compare, and to add 1), and number 0 is always what the frame has said last.
enum { BAD, GOOD, SHAKY, WITNESS, SHAKY_WITNESS };                        // SHAKY: one of its cells is weak, so it can be read as good or as bad
typedef struct { uint8_t kind[3], gen[3], id[3], old, note_id, asks, hurt, rtc[8]; } state_t;     // old: 0 = the note is for the present format, or 1 + 3 * witness + spare
typedef struct { state_t k; int from; char how[110]; } node_t;               // hurt: damage from outside. 1: in one sector. 2: in two, then nothing has to be known any more
enum { NONE, SAVE, OWN, RESET, UPDATE, OPS };                             // OWN: something of the frame itself. UPDATE: a new version proves the storage, and goes back, or stays
static const char *OP[] = { "", "save", "count a crash", "reset", "update" };
#define NODES 400000
static node_t *N;
static int nodes, *table, at_node, at_op;
static long runs, boot, total;                     // accesses until the operation begins, and until it is over
static bool given_up;                              // the owner has asked for the usual settings because nobody knew them. From then on the old ones may be lost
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
        for (int s = 0; s < 3; s++) printf(" %s(%u,%u)", (const char *[]){ "bad", "good", "shaky", "witness", "shaky witness" }[k->kind[s]], k->gen[s], k->id[s]);
        printf(" old %u note %u asks %u hurt %u rtc %u %u\n", k->old, k->note_id, k->asks, k->hurt, k->rtc[0], k->rtc[4]);
    }
}
static void build_node(const state_t *k)             // the flash, the ledger, and the memory for deep sleep, as the key says
{
    uint8_t c[144];
    view_t v;
    weaks = 0;
    asks = k->asks;
    told = number(0);
    for (int i = 0; i < asks; i++) asked[i] = number(1 + i);
    for (int s = 0; s < 3; s++) {
        v = number(k->id[s]);
        content_of(c, &v);
        copy_of(chip[s], k->gen[s], c);
        if (k->kind[s] == BAD) memset(chip[s] + 8, 0x31, 9);              // something that is no copy
        if (k->kind[s] == SHAKY) for (int b = 163 * 8; b >= 0; b--) if (!(chip[s][b / 8] >> b % 8 & 1)) { weaken(s, b); break; }
        if (k->kind[s] >= WITNESS) memcpy(chip[s], old_page(0), 4096);
        if (k->kind[s] == SHAKY_WITNESS) for (int b = 8 * 500;; b++) if (!(chip[s][b / 8] >> b % 8 & 1)) { weaken(s, b); break; }
    }
    v = number(k->note_id);
    if (k->old) note_of(chip[NOTE], 2, (k->old - 1) % 3, (k->old - 1) / 3, crc32_update(0, old_page(0), 4096), 0, &v.s);
    else note_of(chip[NOTE], 1, 255, 255, 0, 1, &v.s);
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
static void arrive(int from, bool slept)           // what is there now, as a state without names
{
    state_t k = { .old = N[from].k.old, .hurt = N[from].k.hurt };
    uint8_t list[12][144], raw[4096], note[144];
    uint32_t gen[3], all[4] = { 0 };
    int n = 0, sound = 0;
    content_of(raw, &told); number_of(list, &n, raw);
    uint8_t old_asked[4][144];
    for (int i = 0; i < asks; i++) content_of(old_asked[i], &asked[i]);
    uint8_t held[3][144];
    for (int s = 0; s < 3; s++) {
        int mine[4], m = 0, as_good = 0, as_witness = 0;
        for (int i = 0; i < weaks; i++) if (weak[i].s == s && m < 4) mine[m++] = weak[i].bit;
        gen[s] = 0;
        for (int c = 0; c < 1 << m; c++) {         // whatever its weak cells may say
            memcpy(raw, chip[s], 4096);
            for (int i = 0; i < m; i++) if (c >> i & 1) raw[mine[i] / 8] |= (uint8_t)(1 << mine[i] % 8); else raw[mine[i] / 8] &= (uint8_t)~(1 << mine[i] % 8);
            if (good(raw)) { as_good++; gen[s] = good(raw); memcpy(held[s], raw + 16, 144); }
            as_witness += k.old && !memcmp(raw, old_page(0), 4096);
        }
        k.kind[s] = as_good ? as_good == 1 << m ? GOOD : SHAKY : as_witness ? as_witness == 1 << m ? WITNESS : SHAKY_WITNESS : BAD;
        sound += k.kind[s] == GOOD;
    }
    // what was asked for matters only as long as it is somewhere in the flash
    for (int i = 0; i < asks; i++) for (int s = 0; s < 3; s++) if (gen[s] && !memcmp(held[s], old_asked[i], 144) && memcmp(list[0], held[s], 144)) { number_of(list, &n, held[s]); break; }
    k.asks = (uint8_t)(n - 1);
    if (k.old) { view_t v = number(N[from].k.note_id); content_of(note, &v); k.note_id = (uint8_t)number_of(list, &n, note); }
    for (int s = 0; s < 3; s++) if (gen[s]) k.id[s] = (uint8_t)number_of(list, &n, held[s]);
    for (int s = 0; s < 3; s++) {                  // the generations from 1, with gaps of at most 2
        uint32_t below = 0;
        for (int i = 0; i < 3; i++) if (gen[i] < gen[s] && gen[i] > below) below = gen[i];
        all[s] = !gen[s] ? 0 : !below ? 1 : gen[s] - below > 2 ? 2 : gen[s] - below;
    }
    for (int s = 0; s < 3; s++) { uint32_t g = all[s]; for (int i = 0; i < 3; i++) if (gen[i] && gen[i] < gen[s]) { bool twice = false; for (int j = 0; j < i; j++) twice |= gen[j] == gen[i]; if (!twice) g += all[i]; } k.gen[s] = (uint8_t)g; }
    k.hurt = sound == 3 ? 0 : given_up ? 2 : k.hurt;
    char how[110];
    snprintf(how, sizeof how, "%s%s%s", OP[at_op], *OP[at_op] ? ": " : "", what);
    add(&k, from, how);
    if (!slept) return;
    for (int i = 0; i < __stop_rtc_data - __start_rtc_data; i++) k.rtc[i] = (uint8_t)__start_rtc_data[i] > 4 ? 4 : (uint8_t)__start_rtc_data[i];      // failures are counted: more than 4 are like 4
    add(&k, from, how);
}

static void do_op(int op)
{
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
        if (!settings_loaded()) return;
        v.crashes = 1;
        ask(&v);
        ok = settings_note_crashes(build, 1);
        break;
    case RESET:
        given_up = !settings_loaded();
        v = given_up ? usual(PHOTOS_IN_USE, 0) : usual(told.photos, told.crashes);
        ask(&v);
        ok = settings_reset();
        break;
    default: return;
    }
    answer(ok, &v);
}
typedef struct { long cut, from, to, turn; int cut_how, what, how, where, mood; } plan_t;       // what goes wrong this time
static void go(int node, int op, const plan_t *p)
{
    const state_t k = N[node].k;
    const start_t start = k.rtc[0] || k.rtc[4] ? WAKES : RESTARTS;
    uint8_t keep[4096];
    runs++;
    at_node = node; at_op = op; given_up = false;
    build_node(&k);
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
            if (!known && !p->cut && !p->to && !p->mood && op == NONE && start == RESTARTS) {        // nothing is wrong just now. Then the settings are there, unless two copies are lost
                int sound = 0;
                for (int s = 0; s < 3; s++) sound += k.kind[s] == GOOD || (k.kind[s] == SHAKY && !k.hurt);
                if (!k.hurt || (k.hurt == 1 && sound > 1)) broken("the settings are not available");
            }
            do_op(op);
        }
        total = calls;
        assert(total < 2048);
        if (!p->cut && !p->to && !p->mood) for (long i = 0; i < total; i++) {
            plan[i].what = did[i].what; plan[i].where = (uint8_t)(1 << did[i].where); plan[i].same = did[i].what == READS && did[i].at > 256 && did[i].at < 3840;
        }
        calls = 0; memset(&wrong, 0, sizeof wrong); cut = 0;
        if (op == UPDATE) memcpy(chip[NOTE], keep, 4096);                 // (what comes next runs with the old note again: it says less)
        arrive(node, true);
        if (op != UPDATE && !settings_loaded()) { settings_retry(); tell(); arrive(node, true); }        // what was wrong is over, and the frame is still awake
        return;
    }
    if (op == UPDATE) memcpy(chip[NOTE], keep, 4096);
    arrive(node, false);
}
static void hurt(int node)                         // something from outside damages one sector, or two
{
    const state_t k = N[node].k;
    if (k.hurt > 1 || k.rtc[0] || k.rtc[4]) return;
    for (int s = 0; s < 3; s++) for (int how = 0; how < 2; how++) {
        state_t d = k;
        if (d.kind[s] == BAD || d.kind[s] == SHAKY || d.kind[s] == SHAKY_WITNESS) continue;
        d.kind[s] = how ? d.kind[s] == GOOD ? SHAKY : SHAKY_WITNESS : BAD;
        if (!how) d.gen[s] = d.id[s] = 0;
        d.hurt = k.hurt + 1;
        build_node(&d);
        snprintf(what, sizeof what, "sector %d is damaged%s", s, how ? ", it can be read now and then" : "");
        N[node].k.hurt = d.hurt;
        at_op = NONE; given_up = false;
        arrive(node, false);
        N[node].k.hurt = k.hurt;
    }
}
static void everything(int node, int op)
{
    static const struct { int what, how; } LASTING[] = { { 7, 0 }, { READS, 0 }, { WRITES | ERASES, 0 }, { WRITES | ERASES, 1 }, { ERASES, 0 }, { ERASES, 1 }, { ERASES, 4 }, { WRITES, 0 }, { WRITES, 1 }, { WRITES, 4 } };
    const state_t k = N[node].k;
    bool shaky = false;
    for (int s = 0; s < 3; s++) shaky |= k.kind[s] == SHAKY || k.kind[s] == SHAKY_WITNESS;
    total = boot = 0;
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
            for (int w = 1; w <= 8; w++) for (int until = 0; until < 2; until++) if (kind == READS && (w & where || (c == 1 && !until))) {
                snprintf(what, sizeof what, "sectors %d look blank %s %ld, mood %d", w, until ? "up to" : "from", c, m);
                go(node, op, &(plan_t){ .from = until ? 1 : c, .to = until ? c : 1 << 30, .what = READS, .how = 1, .where = w, .mood = m });
            }
            for (int s = 0; c == 1 && s < 3; s++) for (int h = 0; h < 2; h++) {
                snprintf(what, sizeof what, "sector %d takes nothing any more (%d), mood %d", s, h, m);
                go(node, op, &(plan_t){ .from = 1, .to = 1 << 30, .what = WRITES | ERASES, .how = h, .where = 1 << s, .mood = m });
            }
        }
    }
}
static void search(void)
{
    N = calloc(NODES + 1, sizeof *N); table = calloc(4 * NODES, sizeof *table);
    assert(N && table);
    where = path;
    state_t k = { .kind = { GOOD, GOOD, GOOD }, .gen = { 1, 1, 1 } };
    if (!getenv("OLD") || *getenv("OLD") == '0') add(&k, -1, "as the installer leaves it");
    if (!getenv("OLD") || *getenv("OLD") == '1') for (int w = 0; w < 3; w++) for (int s = 0; s < 3; s++) if (s != w) {
        k = (state_t){ .old = (uint8_t)(1 + 3 * w + s) };
        k.kind[w] = WITNESS; k.kind[s] = GOOD; k.gen[s] = 1;
        add(&k, -1, "taken over from an older version");
    }
    const char *most = getenv("MOST");
    for (int i = 0; i < nodes; i++) {
        if (most && i >= atoi(most)) break;
        for (int op = 0; op < OPS; op++) if (N[i].k.hurt < 2 || op == NONE || op == RESET) everything(i, op);
        hurt(i);
        if (getenv("SHOW") && i % 50 == 0) printf("%d of %d states, %ld runs\n", i, nodes, runs), fflush(stdout);
    }
    printf("%d states, %ld runs\n", nodes, runs);
}

// ---- main.c in short ----
static health_t all_good(uint32_t ms) { (void)ms; return (health_t){ .store = true, .settings = settings_loaded(), .tasks = true, .usb = true }; }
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
        if (guard_confirm_update(health(ms), ms)) { kept_at = ms; guard_adopt(); tell(); return true; }
    }
    broken("after 20 seconds it is still on trial");
}

// ---- trial: a new version takes over the settings of an older one ----
static uint8_t before[4][4096];
static int W, S, X;                                // the witness, the spare one, and the third one
static void frame_of_old(int w, int s, int spare, int third)               // what is in these two. 0: a page of the old version. 1: nothing. 2, 3: a copy that an earlier trial has left
{
    uint8_t c[144];
    calm(); weaks = 0; memset(wear, 0, sizeof wear);
    W = w; S = s; X = 3 - w - s;
    for (int i = 0; i < 2; i++) {
        const int at = i ? X : S, kind = i ? third : spare;
        const view_t left = number(kind + 3);
        content_of(c, &left);
        if (kind > 1) copy_of(chip[at], (uint32_t)kind + 1, c);
        else if (kind) memset(chip[at], 0xFF, 4096);
        else memcpy(chip[at], old_page(1 + i), 4096);
    }
    memcpy(chip[W], old_page(0), 4096);
    told = number(1);
    asks = 0;
    note_of(chip[NOTE], 2, S, W, crc32_update(0, chip[W], 4096), 0, &told.s);
    memcpy(before, chip, sizeof chip);
    record = ESP_OTA_IMG_PENDING_VERIFY; why = ESP_RST_SW; woken = WAKE_RESET; other_counts = false; health = all_good; step = 20;
}
static bool untouched(int s) { return !memcmp(chip[s], before[s], 4096); }
static char at_what[100];
static void at_trial(void) { printf("  witness %d, spare %d: %s\n", W, S, at_what); }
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
static void trial(void)
{
    static const struct { int what, how; } LASTING[] = { { 7, 0 }, { READS, 0 }, { READS, 1 }, { WRITES | ERASES, 0 }, { WRITES | ERASES, 1 }, { ERASES, 0 }, { ERASES, 1 }, { ERASES, 4 }, { WRITES, 0 }, { WRITES, 1 }, { WRITES, 4 } };
    static uint8_t seen[8192];
    where = at_trial;
    long tried = 0;
    for (int w = 0; w < 3; w++) for (int s = 0; s < 3; s++) for (int spare = 0; s != w && spare < 4; spare++) for (int third = 0; third < 4; third++) {
        snprintf(at_what, sizeof at_what, "nothing goes wrong. In the spare one %d, in the third one %d", spare, third);
        frame_of_old(w, s, spare, third);
        if (!start(RESTARTS) || !settings_loaded() || !first_known || view().photos != PHOTOS_IN_USE) broken("the settings are not taken over");
        if (kept_at > 1000) broken("an update without any trouble needs %u ms", kept_at);
        const long n = calls;
        assert(n < (long)sizeof seen && n < (long)(sizeof did / sizeof *did));
        for (long c = 0; c < n; c++) seen[c] = did[c].what == READS && did[c].at > 256 && did[c].at < 3840 ? 0 : did[c].what;
        after_trial(true);
        for (long c = 1; c <= n; c++) for (int h = 0; seen[c - 1] && h < CUTS + WAYS + (int)(sizeof LASTING / sizeof *LASTING); h++) {
            const int l = h - CUTS - WAYS;
            if ((h && h < CUTS && seen[c - 1] == READS) || (l >= 0 && !(LASTING[l].what & seen[c - 1]))) continue;
            snprintf(at_what, sizeof at_what, "%s %ld (%d). In the spare one %d, in the third one %d", h < CUTS ? "power cut at" : l < 0 ? "wrong at" : "wrong from", c, h, spare, third);
            frame_of_old(w, s, spare, third);
            if (h < CUTS) { cut = c; cut_how = h; }
            else if (l < 0) { wrong.from = wrong.to = c; wrong.what = 15; wrong.how = h - CUTS; wrong.where = 15; }
            else { wrong.from = c; wrong.to = 1 << 30; wrong.what = LASTING[l].what; wrong.how = LASTING[l].how; wrong.where = 15; }
            after_trial(start(RESTARTS));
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

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } PART[] = { { "search", search }, { "trial", trial }, { "years", years } };
    if (argc < 2) return 1;
    for (size_t i = 0; i < sizeof PART / sizeof *PART; i++) if (!strcmp(argv[1], PART[i].name)) { forget(POWER_ON); PART[i].run(); printf("%s ok\n", argv[1]); return 0; }
    printf("no such part\n");
    return 1;
}
