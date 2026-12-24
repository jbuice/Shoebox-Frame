// SPDX-License-Identifier: MIT
// The observer: random lives of a frame, watched from outside. It believes only what an owner can see: the answers over USB, the pictures on the panel
// and the time awake. It includes no header of the photo store, the rounds or the settings, so a mistake in them cannot be repeated here.
//
// A life: four days with visits of a computer, presses of the button (also many in a row), a schedule, uploads, deletions, new orders, settings, updates.
// In these four days faults are made at random, below the firmware, in the calls of the flash driver (gcc -Wl,--wrap):
//   - one start of the chip in three sees blank, zero, wrong or no bytes in some place, for some reads or some time; a place can say the same wrong
//     thing over several starts, too;
//   - in some lives writes and erasures fail, do nothing, or are done and called a failure;
//   - the power fails, the chip crashes or is reset: at any time, soon after a press, or in the middle of a write or an erasure;
//   - in some lives a bit is damaged for good, in one place or in several.
// Then it is quiet, for two rounds and a visit in which everything is asked for.
//
// What has to hold (docs/DESIGN.md, section 1):
//   - Before the computer changes anything it asks for the list and the settings. So at most one change is open at any time, and every later answer has
//     to be exactly the state before it or the state after it: the photos, their order, every byte of them, the settings. What has been answered once
//     holds for ever.
//   - No photo is drawn a second time before all others have been drawn. No exception for photos that cannot be read.
//   - After a new order from the computer the pictures come in that order, from its beginning.
//   - A number (id) belongs to one photo for ever. A deleted photo is never drawn again, cannot be read, and is erased in the end.
//   - A new version on trial keeps itself if nothing disturbs it; whether it stays or goes back, everything is as it was.
//   - No waking period on battery is longer than twelve minutes, whatever happens, and none longer than LINGER seconds if nobody presses the button.
//
// Where the judge allows two outcomes, because nobody outside can tell them apart or the firmware had no chance to know:
//   - A drawing may count as "not shown" if its record could not be written: the start ended by force within three seconds (or during the drawing), a
//     write of the photo list was made to fail in the next minute, or the list could not be read from its end until the power failed (or only in the
//     last 1.3 seconds before), or a part of it was read wrong for the twelve seconds in which the frame tries, and the power failed before the next
//     try. Then that photo may come again at once, and only that one.
//   - A new order that arrives while something is being drawn, soon after a drawing was cut off, or while a page with words is on the screen: the photo
//     on the screen may or may not count as the first of the new round. Several presses within 45 s look further ahead.
//   - The strict order after a new one from the computer is not asked for once a start was cut off or something in the slots was read wrong or is
//     damaged: then that photo comes later in its round. "No photo twice" is asked for all the same.
//   - "Next" from the computer counts as a press of the button.
//   - Each drawing whose record may have failed doubles the number of ways in which the round may have gone on. When there are more than 4096 the judge
//     has lost the thread, says so, and follows that round anew until a photo comes again.
//   - Something damaged for good (classes p and d): photos or settings may be lost, but nothing may be wrong, the frame has to say what is lost, and it
//     must be possible to begin anew. With one place (p) nothing may be lost, but for one case: two of the three copies of the settings in trouble
//     within one sleep (one was read wrong in the last waking period, another one is damaged before the next). Then nobody can know them.
//   - Lives that begin in an older version (observer.sh moves): while it runs nothing is disturbed, and drawings of 1.2.0, and those of 1.3.0 in the
//     classes p and d, are only followed, not judged. How far the round of the old version had got is learned from the first photo that comes again.
//
// usage: observer [-v] [-class LETTERS] FROM TO      seeds. The class of a seed is LETTERS[seed % length], without LETTERS "tttwwppd":
//        t = disturbed readings   w = writes that fail as well   p = one place damaged for good as well   d = two to four such places
//   OBSERVED = 12, 13, 14: the version that is being watched (build.sh in this folder with -DOBSERVED=..., see observer.sh)
#include "story.h"
#undef EXPECT
#define EXPECT(ok, ...) do { if (!(ok)) { printf("REASON "); printf(__VA_ARGS__); printf("   [%d: %s]\n", __LINE__, #ok); fflush(stdout); _exit(1); } } while (0)
#include "esp_partition.h"
#ifndef OBSERVED
#define OBSERVED 14
#endif

#define TROUBLE (4 * DAY)
#define LINGER 110
#define MAX 126
#define NOBODY 255
typedef unsigned __int128 set_t;
#define ONE(n) ((set_t)1 << (n))
typedef struct { uint8_t n, no[MAX]; } row_t;                               // photos in their order, by number
typedef struct { uint32_t interval; int shuffle, daily; char name[12]; int zone; } set_up_t;
enum { UPLOAD = 1, DELETE, CLEAR, REORDER, SET, ZONE, FORGET, SHOW, UPDATE };
// sure: 0 = never happened, 1 = did, 2 = nobody has said so yet. old: it was an older version
typedef struct { uint8_t what, no, sure, mixed; bool old; uint64_t from, to; } event_t;
typedef struct {
    uint32_t rnd, seed, next; char kind;
    // the state; what it is if the open change has happened; which kind of change that is, 0 = none
    row_t now, then; uint8_t open;
    set_up_t set, set_then;
    uint32_t id[MAX], ids_seen[200]; int n_ids; uint8_t turn[MAX];
    uint64_t since[MAX], gone_from[MAX], gone_by[MAX];                      // certainly there from; perhaps not there from; certainly gone from
    event_t ev[300]; int evs; row_t order[60]; int orders;                  // no: of REORDER: its place in order[]
    uint64_t bad_write[64]; int bad_writes;                                 // when a write or an erasure of the photo list was made to fail
    uint32_t strike_in; uint64_t strike_after; int strike_kind;             // the power fails at the so-many-th write or erasure after that time
    struct { uint64_t from, to; uint8_t kind, place; uint32_t which; } window[4]; int windows;
    uint32_t hurt[8]; int hurts;                                            // sectors with damage for good
    // when a settings sector was read wrong the last time. two_gone: another one was damaged for good before the frame woke up again
    uint64_t cfg_bad[3]; bool two_gone;
    int contacts, lists, reads, unanswered, lost; bool finished;
    // starts in which something in the slots was read wrong: a photo that cannot be read may come later in its round
    uint8_t dim[400];
    // versions on trial. clean: nothing was disturbed in that start; the note of the version before
    int updates, kept, went_back; bool clean; uint8_t note[164];
    // when the photo list has been read right the last time, the last time before this start, the first time in it; the same at each power failure
    uint64_t seen_right, seen_before, seen_first, seen_wrong;                 // seen_wrong: when something in it has been read wrong the last time
    struct { uint64_t at, seen, before, first, begun, wrong; } dark[48]; int darks;
    // old: this is a version before 1.4, and nothing is disturbed while it runs. At the so-many-th contact it is updated
    uint64_t begun; bool old, leaving, before_is_old; int leave_at, moves;
    struct { uint64_t at; bool own; } ran[24]; int rans;                      // when which program began. own: judged by its own rules only
} own_t;
_Static_assert(sizeof(own_t) <= sizeof((world_t *)0)->own, "own");
#define O ((own_t *)(void *)W->own)
static uint32_t mixed(uint32_t x) { x ^= x >> 16; x *= 0x7FEB352Du; x ^= x >> 15; x *= 0x846CA68Bu; return x ^ x >> 16; }
static uint32_t draw(uint32_t *r, uint32_t n) { uint32_t x = *r ? *r : 1; x ^= x << 13; x ^= x >> 17; x ^= x << 5; *r = x; return n ? x % n : 0; }
static uint32_t pick(uint32_t n) { return draw(&O->rnd, n); }
static uint64_t span(uint64_t from, uint64_t to) { return from + (uint64_t)((double)pick(1000000) / 1e6 * (double)(to - from)); }

// ---- faults, below the firmware ----
enum { P_CFG, P_CFG1, P_INDEX, P_PAIR, P_INDEX1, P_HEADS, P_SLOT, P_BOTH, P_CHIP, PLACES };
enum { K_BLANK, K_FAIL, K_NOISE, K_BIT, K_ZERO, KINDS };
#define INDEX_SIZE 0x10000
static const char *const PLACE_NAME[] = { "all settings", "settings sector", "the whole list", "list pair", "list sector", "all headers", "slot",
    "settings and list", "the whole chip" };
static const char *const KIND_NAME[] = { "blank", "fails", "noise", "one bit", "zero" };
static bool in_place(int place, uint32_t which, uint32_t at, uint32_t n)
{
    uint32_t end = at + n, a, b;
    bool cfg = at < CFG_OFFSET + CFG_SIZE && end > CFG_OFFSET, index = at < PHOTOS_OFFSET + INDEX_SIZE && end > PHOTOS_OFFSET, slots = end > PHOTOS_OFFSET + INDEX_SIZE;
    switch (place) {
    case P_CFG: return cfg;
    case P_CFG1: a = CFG_OFFSET + which % 3 * 0x1000; b = a + 0x1000; break;
    case P_INDEX: return index;
    case P_PAIR: a = PHOTOS_OFFSET + which % 8 * 0x2000; b = a + 0x2000; break;
    case P_INDEX1: a = PHOTOS_OFFSET + which % 16 * 0x1000; b = a + 0x1000; break;
    case P_HEADS: return slots && (at - PHOTOS_OFFSET - INDEX_SIZE) % 0x8000 >= 0x7000;
    case P_SLOT: a = PHOTOS_OFFSET + INDEX_SIZE + which % 24 * 0x8000; b = a + 0x8000; break;
    case P_BOTH: return cfg || index;
    default: return true;
    }
    return at < b && end > a;
}
static struct { bool on; uint8_t kind, place; uint32_t which, first, last; uint64_t from, to; } F[2]; static uint32_t accesses[2], chance_;   // of this start of the chip
static void draw_up(void)
{
    static bool done; if (done) return; done = true;
    if (W->reason == ESP_RST_POWERON && O->darks < 48) {
        O->dark[O->darks].at = W->now; O->dark[O->darks].begun = O->begun; O->dark[O->darks].before = O->seen_before;
        O->dark[O->darks].first = O->seen_first; O->dark[O->darks].wrong = O->seen_wrong; O->dark[O->darks++].seen = O->seen_right;
    }
    O->seen_before = O->seen_right; O->seen_first = 0; O->begun = W->now;
    chance_ = mixed(O->seed * 2654435761u + (uint32_t)W->starts * 40503u + 77); draw(&chance_, 0);
    if (W->now >= TROUBLE || O->old) return;
    const bool first = W->ota == ESP_OTA_IMG_NEW;                           // the first start of a new version is worth more trouble
    for (int k = 0; k < 2; k++) {
        static const uint8_t KIND[] = { K_BLANK, K_BLANK, K_BLANK, K_FAIL, K_FAIL, K_NOISE, K_BIT, K_ZERO };
        if (first ? !draw(&chance_, k ? 9 : 3) == !k : draw(&chance_, k ? 9 : 3)) continue;
        F[k].on = true; F[k].kind = KIND[draw(&chance_, sizeof KIND)]; F[k].place = (uint8_t)draw(&chance_, PLACES); F[k].which = draw(&chance_, 1000);
        F[k].first = draw(&chance_, 3) ? 0 : draw(&chance_, draw(&chance_, 2) ? 30 : 400); F[k].last = UINT32_MAX; F[k].from = 0; F[k].to = UINT64_MAX;
        static const uint32_t MANY[] = { 1, 2, 3, 4, 6, 12, 40, 200 }; static const uint32_t MS[] = { 10, 60, 300, 700, 2000, 7000, 12000, 60000, 600000 };
        if (draw(&chance_, 2)) F[k].last = F[k].first + MANY[draw(&chance_, 8)]; else F[k].to = W->boot + MS[draw(&chance_, 9)] * 1000ull;
        if (W->verbose) printf("%12.3f  FAULT %s in %s %u, readings %u to %u, until %.3f\n", W->now / 1e6, KIND_NAME[F[k].kind], PLACE_NAME[F[k].place],
            (unsigned)F[k].which, (unsigned)F[k].first, (unsigned)F[k].last, F[k].to == UINT64_MAX ? 0 : F[k].to / 1e6);
    }
}
static int read_fault(uint32_t at, uint32_t n)                              // which kind, -1 = none
{
    draw_up();
    if (W->now >= TROUBLE || O->old) return -1;
    for (int k = 0; k < 2; k++) {
        if (!F[k].on || !in_place(F[k].place, F[k].which, at, n)) continue;
        uint32_t c = accesses[k]++;
        if (c >= F[k].first && c < F[k].last && W->now < F[k].to) return F[k].kind;
    }
    for (int k = 0; k < O->windows; k++)
        if (W->now >= O->window[k].from && W->now < O->window[k].to && in_place(O->window[k].place, O->window[k].which, at, n)) return O->window[k].kind;
    return -1;
}
static bool is_index(uint32_t at) { return at >= PHOTOS_OFFSET && at < PHOTOS_OFFSET + INDEX_SIZE; }
static esp_err_t spoil(uint32_t at, uint8_t *b, uint32_t n, esp_err_t e)
{
    if (e != ESP_OK || !n) return e;
    int k = read_fault(at, n);
    if (k < 0 && is_index(at) && n > 4000) { O->seen_right = W->now; if (!O->seen_first) O->seen_first = W->now; }
    if (k >= 0) O->clean = false;
    if (k >= 0 && is_index(at)) O->seen_wrong = W->now;
    if (k >= 0) for (uint32_t c = 0; c < 3; c++) if (at < CFG_OFFSET + (c + 1) * 0x1000 && at + n > CFG_OFFSET + c * 0x1000) O->cfg_bad[c] = W->now;
    if (k >= 0 && at + n > PHOTOS_OFFSET + INDEX_SIZE && W->starts < 3200) O->dim[W->starts / 8] |= (uint8_t)(1 << W->starts % 8);
    if (W->verbose && k >= 0) printf("%12.3f  %s: %u bytes at %06x\n", W->now / 1e6, KIND_NAME[k], (unsigned)n, (unsigned)at);
    if (k == K_BLANK) memset(b, 0xFF, n);
    if (k == K_ZERO) memset(b, 0, n);
    if (k == K_BIT) b[draw(&chance_, n)] ^= (uint8_t)(1 << draw(&chance_, 8));
    if (k == K_NOISE) for (int i = 1 + (int)draw(&chance_, 40); i--;) b[draw(&chance_, n)] ^= (uint8_t)(1 << draw(&chance_, 8));
    return k == K_FAIL ? ESP_FAIL : e;
}
// 0 = none, 1 = fails and does nothing, 2 = is done, but called a failure, 3 = says yes and does nothing
static int write_fault(uint32_t at)
{
    if (O->old) return 0;
    if (O->strike_in && W->now >= O->strike_after && W->now < TROUBLE && !--O->strike_in) {
        W->strike[W->strikes].at = W->now + 1 + draw(&O->rnd, 45000); W->strike[W->strikes++].end = O->strike_kind;
        if (W->strikes < 60) {
            O->strike_in = 1 + draw(&O->rnd, 60); O->strike_after = W->now + draw(&O->rnd, 1 << 30) * 60ull;
            O->strike_kind = (const int[]){ END_CUT, END_CUT, END_RESET, END_CRASH }[draw(&O->rnd, 4)];
        }
    }
    draw_up();
    // quarters of an hour in which one in five fails
    if (O->kind != 'w' || W->now >= TROUBLE || (mixed(O->seed ^ (uint32_t)(W->now / (900 * SEC))) % 4) || draw(&chance_, 5)) return 0;
    if (is_index(at) && O->bad_writes < 64) O->bad_write[O->bad_writes++] = W->now;
    O->clean = false;
    return 1 + (int)draw(&chance_, 3);
}
#define WRAP_READ(name, how, ...) esp_err_t __real_##name(__VA_ARGS__); esp_err_t __wrap_##name(__VA_ARGS__) { return spoil(how, b, (uint32_t)n, __real_##name CALL); }
#define CALL (p, o, b, n)
WRAP_READ(esp_partition_read, p->address + (uint32_t)o, const esp_partition_t *p, size_t o, void *b, size_t n)
WRAP_READ(esp_partition_read_raw, p->address + (uint32_t)o, const esp_partition_t *p, size_t o, void *b, size_t n)
#undef CALL
#define CALL (c, b, at, n)
WRAP_READ(esp_flash_read, at, esp_flash_t *c, void *b, uint32_t at, uint32_t n)
#undef CALL
static void told(const char *what, uint32_t at, uint32_t n) {
    if (W->verbose && !O->old && ((at >= CFG_OFFSET && at < CFG_OFFSET + CFG_SIZE) || is_index(at)))
        printf("%12.3f  %s %u bytes at %06x\n", W->now / 1e6, what, (unsigned)n, (unsigned)at);
}
#define DO(at, real) do { \
    told(strstr(#real, "erase") ? "erase" : "write", at, (uint32_t)n); \
    int f = write_fault(at); if (f == 1) return ESP_FAIL; \
    if (f == 3) return ESP_OK; \
    esp_err_t e = real; return f == 2 ? ESP_FAIL : e; \
} while (0)
esp_err_t __real_esp_partition_write(const esp_partition_t *p, size_t o, const void *b, size_t n);
esp_err_t __wrap_esp_partition_write(const esp_partition_t *p, size_t o, const void *b, size_t n) {
    DO(p->address + (uint32_t)o, __real_esp_partition_write(p, o, b, n));
}
esp_err_t __real_esp_partition_write_raw(const esp_partition_t *p, size_t o, const void *b, size_t n);
esp_err_t __wrap_esp_partition_write_raw(const esp_partition_t *p, size_t o, const void *b, size_t n) {
    DO(p->address + (uint32_t)o, __real_esp_partition_write_raw(p, o, b, n));
}
esp_err_t __real_esp_flash_write(esp_flash_t *c, const void *b, uint32_t at, uint32_t n);
esp_err_t __wrap_esp_flash_write(esp_flash_t *c, const void *b, uint32_t at, uint32_t n) { DO(at, __real_esp_flash_write(c, b, at, n)); }
esp_err_t __real_esp_partition_erase_range(const esp_partition_t *p, size_t o, size_t n);
esp_err_t __wrap_esp_partition_erase_range(const esp_partition_t *p, size_t o, size_t n) { DO(p->address + (uint32_t)o, __real_esp_partition_erase_range(p, o, n)); }

// ---- a version on trial: what the original loader does ----
#define HALF 0x50000                                                        // the simulated board always runs the program in this half
#define NOTE_AT (HALF + 0x17F000)
static void first_try(void) { if (W->ota == ESP_OTA_IMG_NEW) { W->ota = ESP_OTA_IMG_PENDING_VERIFY; O->clean = !F[0].on && !F[1].on && !O->hurts; } }
esp_err_t __real_esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *st);
esp_err_t __wrap_esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *st) {
    draw_up(); first_try();
    return __real_esp_ota_get_state_partition(p, st);
}
esp_err_t __real_esp_ota_mark_app_valid_cancel_rollback(void);
esp_err_t __wrap_esp_ota_mark_app_valid_cancel_rollback(void) {
    bool trial = W->ota == ESP_OTA_IMG_PENDING_VERIFY; esp_err_t e = __real_esp_ota_mark_app_valid_cancel_rollback();
    if (!e && trial) O->kept++;
    return e;
}

// ---- the computer ----
static uint32_t crc_of(const uint8_t *p, int n)
{
    static uint32_t t[256];
    if (!t[1]) for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1;
        t[i] = c;
    }
    uint32_t c = ~0u; while (n--) c = c >> 8 ^ t[(c ^ *p++) & 255]; return ~c;
}
static uint32_t photo_of(int no, uint8_t *p)                                // its picture; every one is different in every part
{
    uint32_t x = mixed((uint32_t)no * 77777u + O->seed) | 1;
    for (int i = 0; i < 30000; i += 4) { draw(&x, 0); memcpy(p + i, &x, 4); }
    wr32(p, PHOTO_MARK + (uint32_t)no); return crc_of(p, 30000);
}
static void event(int what, int no, int sure, uint64_t from) {
    EXPECT(O->evs < 300, "more events than expected");
    O->ev[O->evs++] = (event_t){ (uint8_t)what, (uint8_t)no, (uint8_t)sure, (uint8_t)O->set.shuffle, O->old, from, W->now };
}
static void names(const row_t *r, char *t, size_t n) {
    size_t k = 0; *t = 0;
    for (int i = 0; i < r->n && k + 6 < n; i++) k += (size_t)snprintf(t + k, n - k, "%u ", r->no[i]);
}
static bool same(const row_t *a, const row_t *b) { return a->n == b->n && !memcmp(a->no, b->no, a->n); }
static int place_of(const row_t *r, int no) { for (int i = 0; i < r->n; i++) if (r->no[i] == no) return i; return -1; }
static void settle(bool happened)                                           // the open change has turned out to have happened, or not
{
    if (!O->open) return;
    int what = O->open; O->open = 0; event_t *e = &O->ev[O->evs - 1]; e->sure = happened; e->to = W->now;
    if (what == SET || what == ZONE) { if (happened) O->set = O->set_then; return; }
    if (!happened) { for (int i = 0; i < O->now.n; i++) O->gone_from[O->now.no[i]] = 0; return; }
    for (int i = 0; i < O->now.n; i++) if (place_of(&O->then, O->now.no[i]) < 0) O->gone_by[O->now.no[i]] = W->now;
    for (int i = 0; i < O->then.n; i++) if (place_of(&O->now, O->then.no[i]) < 0) O->since[O->then.no[i]] = W->now;
    O->now = O->then;
}
static void open_change(int what, int no) { O->open = (uint8_t)what; event(what, no, 2, W->now); }
// What does an answer to a change say? docs/PROTOCOL.md: 0 done; 6 and silence: nobody knows; everything else: nothing has changed
static int outcome(int s) { if (s == 0) settle(true); else if (s > 0 && s != 6) settle(false); else O->unanswered++; return s; }

static int look_at_list(void)                                               // 0: it is known now, and right
{
    static uint8_t want[30000]; row_t got = { 0 }; int total = 0; uint32_t crc[MAX], id[MAX];
    for (int k = 0; k == 0 || got.n < total;) {
        uint8_t q[2]; wr16(q, got.n); int s = ask(0x20, q, 2); if (s) return s;
        total = rd16(answer); int n = answer[4]; const uint8_t *e = answer + 5; k++;
        EXPECT(total < MAX, "%d photos in the list", total);
        for (int i = 0; i < n; i++, e += 19 + e[18]) {
            uint32_t at = rd32(e), no = rd32(e + 12);
            for (uint32_t j = 1; j < O->next; j++) if (O->id[j] == at) no = j;                 // its name may be damaged, but not its number
            // the answer to its upload was lost, and its name cannot be read now: there is only one that it can be
            if (!no || no >= O->next) {
                int found = 0;
                for (uint32_t j = 1; j < O->next; j++) if (!O->id[j] && place_of(&O->then, (int)j) >= 0) { no = j; found++; }
                if (found != 1) no = 0;
            }
            EXPECT(no && no < O->next, "a photo in the list that nobody has sent: id %u, %u", (unsigned)at, (unsigned)no);
            id[got.n] = at; crc[got.n] = rd32(e + 4); got.no[got.n++] = (uint8_t)no;
        }
        if (!n) break;
    }
    char a[600], b[600], c[600]; names(&got, a, sizeof a); names(&O->now, b, sizeof b); names(&O->then, c, sizeof c);
    bool before = same(&got, &O->now), change = O->open && O->open < SET, after = change && same(&got, &O->then);
    EXPECT(before || after, "the list is [ %s], but it has to be [ %s]%s%s%s", a, b, change ? " or, if the last change has happened, [ " : "", change ? c : "",
        change ? "]" : "");
    if (change) settle(after && !before);
    O->lists++;
    for (int i = 0; i < got.n; i++) {
        int no = got.no[i];
        if (!O->id[no]) {
            for (int j = 0; j < O->n_ids; j++) EXPECT(O->ids_seen[j] != id[i], "the number %u is given to a second photo", (unsigned)id[i]);
            O->id[no] = id[i];
            if (O->n_ids < 200) O->ids_seen[O->n_ids++] = id[i];
        }
        EXPECT(O->id[no] == id[i], "photo %d has another number: %u instead of %u", no, (unsigned)id[i], (unsigned)O->id[no]);
        if (crc[i] && pick(8) == 0) EXPECT(crc[i] == photo_of(no, want), "another checksum for photo %d", no);
    }
    return 0;
}
static bool value(const char *key, long *v)
{
    char k[24]; int n = snprintf(k, sizeof k, "\"%s\":", key); const char *p = memmem(answer, (size_t)answer_len, k, (size_t)n);
    if (p) *v = strtol(p + n + (p[n] == '['), NULL, 10);
    return p != NULL;
}
static bool as_set(const set_up_t *s)
{
    long i = -1, h = -1, d = -1, z = -1; char n[24]; snprintf(n, sizeof n, "\"name\":\"%s\"", s->name);
    return value("interval", &i) && value("shuffle", &h) && value("daily_at", &d) && value("zone", &z) &&
        i == (long)s->interval && h == s->shuffle && d == s->daily && z == s->zone && memmem(answer, (size_t)answer_len, n, strlen(n)) != NULL;
}
static int look_at_settings(void)                                           // 0: they are known now, and right
{
    int s = ask(1, NULL, 0); if (s) return s;
    EXPECT(!memmem(answer, (size_t)answer_len, "\"safe_mode\":false", 17) || memmem(answer, (size_t)answer_len, "\"settings_ok\":", 14), "INFO without settings_ok");
    if (!memmem(answer, (size_t)answer_len, "\"settings_ok\":true", 18)) return 10;
    bool before = as_set(&O->set), change = O->open == SET || O->open == ZONE, after = change && as_set(&O->set_then);
    EXPECT(before || after, "the frame calls its settings right, but they have to be every %u s, mixed %d, daily at %d, zone %d, name %s%s: %.*s",
        (unsigned)O->set.interval, O->set.shuffle, O->set.daily, O->set.zone, O->set.name, change ? " or the ones after the last change" : "",
        answer_len, (const char *)answer);
    if (change) settle(after && !before);
    return 0;
}
static bool confirmed(void) { return memmem(answer, (size_t)answer_len, "\"update\":\"confirmed\"", 20) != NULL; }
static bool all_known(void)                                                 // everything has been asked and answered; nothing is open
{
    return look_at_settings() == 0 && confirmed() && look_at_list() == 0 && !O->open;
}
// every byte. While readings are disturbed the frame cannot know; the page compares the checksum, and so does this
static int read_photo(int no, bool must)
{
    static uint8_t want[30000]; photo_of(no, want); bool good = true;
    for (int o = 0; o < 30000; o += 4096) {
        uint8_t q[10]; int n = 30000 - o > 4096 ? 4096 : 30000 - o; wr32(q, O->id[no]); wr32(q + 4, (uint32_t)o); wr16(q + 8, (uint16_t)n);
        int s = ask(0x21, q, 10);
        if (s) { EXPECT(!must || s < 0, "photo %d cannot be read: status %d", no, s); return s; }
        good &= answer_len == n && !memcmp(answer, want + o, (size_t)n);
        EXPECT(good || !must, "photo %d: the frame answers with other bytes than those that were sent, from %d on", no, o);
    }
    O->reads += good; return 0;
}

static void send(void)
{
    if (O->next >= MAX - 1 || O->now.n > 20) return;
    static uint8_t p[30000]; int no = (int)O->next++; uint32_t crc = photo_of(no, p);
    uint8_t h[60], d[4 + 4096]; char title[24]; int k = snprintf(title, sizeof title, "photo %d", no), s;
    memset(h, 0, sizeof h); wr32(h, 30000); wr32(h + 4, crc); wr32(h + 12, (uint32_t)no);
    h[16] = O->turn[no] = (uint8_t)pick(4); h[18] = (uint8_t)k; memcpy(h + 19, title, (size_t)k);
    wr16(h + 19 + k, (uint16_t)no);
    if ((s = ask(0x10, h, 21 + k))) { event(UPLOAD, no, 0, W->now); return; }
    for (int o = 0; o < 30000; o += 4096) {
        int n = 30000 - o > 4096 ? 4096 : 30000 - o; wr32(d, (uint32_t)o); memcpy(d + 4, p + o, (size_t)n);
        if (ask(0x11, d, 4 + n)) { event(UPLOAD, no, 0, W->now); return; }
    }
    O->then = O->now; O->then.no[O->then.n++] = (uint8_t)no; open_change(UPLOAD, no);
    uint8_t e[10]; wr16(e, (uint16_t)no); wr32(e + 2, crc); wr32(e + 6, (uint32_t)no);
    s = ask(0x12, e, 10);
    if (s == 0) {
        EXPECT(answer_len == 8 && rd32(answer + 4) == crc, "stored, but not what was sent");
        uint32_t id = rd32(answer); for (int j = 0; j < O->n_ids; j++) EXPECT(O->ids_seen[j] != id, "the number %u is given to a second photo", (unsigned)id);
        O->id[no] = id; if (O->n_ids < 200) O->ids_seen[O->n_ids++] = id;
    }
    if (s == 10) O->unanswered++; else outcome(s);                         // 10 = "nobody can say now" only here
}
static void take_away(void)
{
    if (!O->now.n) return;
    int k = (int)pick(O->now.n), no = O->now.no[k]; uint8_t b[4]; wr32(b, O->id[no]);
    O->then = O->now; memmove(O->then.no + k, O->then.no + k + 1, (size_t)(O->then.n - k - 1)); O->then.n--;
    O->gone_from[no] = W->now; open_change(DELETE, no); int s = outcome(ask(0x30, b, 4));
    EXPECT(s != 3, "photo %d is not there, says the frame, but it was in the list a moment ago", no);
}
static void clear_all(void)
{
    for (int i = 0; i < O->now.n; i++) O->gone_from[O->now.no[i]] = W->now;
    O->then.n = 0; open_change(CLEAR, 0); outcome(ask(0x32, "ERASE-ALL-PHOTOS", 16));
}
static void sort_anew(void)
{
    if (O->now.n < 2 || O->orders == 60) return;
    uint8_t b[4 * MAX]; O->then = O->now;
    for (int i = O->then.n - 1; i > 0; i--) { int j = (int)pick((uint32_t)i + 1); uint8_t x = O->then.no[i]; O->then.no[i] = O->then.no[j]; O->then.no[j] = x; }
    if (same(&O->then, &O->now)) { uint8_t x = O->then.no[0]; O->then.no[0] = O->then.no[1]; O->then.no[1] = x; }
    for (int i = 0; i < O->then.n; i++) wr32(b + 4 * i, O->id[O->then.no[i]]);
    O->order[O->orders] = O->then; open_change(REORDER, O->orders++); outcome(ask(0x31, b, 4 * O->then.n));
}
static void set_up(void)
{
    static const uint32_t EVERY[] = { 0, 3600, 3600, 7200, 14400, 86400 }; char t[90];
    O->set_then = O->set; O->set_then.interval = EVERY[pick(6)]; O->set_then.shuffle = (int)pick(2);
    O->set_then.daily = (int)pick(1440);
    snprintf(O->set_then.name, sizeof O->set_then.name, "N%u", (unsigned)pick(100000));
    int n = snprintf(t, sizeof t, "interval=%u\nshuffle=%d\ndaily_at=%d\nname=%s", (unsigned)O->set_then.interval, O->set_then.shuffle, O->set_then.daily,
        O->set_then.name);
    open_change(SET, 0); outcome(ask(0x50, t, n));
}
static void set_zone(void)
{
    uint8_t b[12] = { 0 }; O->set_then = O->set; O->set_then.zone = (int)pick(25) * 60 - 720;
    wr32(b, (uint32_t)(1800000000 + W->now / SEC)); wr16(b + 4, (uint16_t)O->set_then.zone); open_change(ZONE, 0); outcome(ask(0x51, b, 12));
}
// What an installer does (docs/DESIGN.md, sections 4 and 9), written from that text alone: hold the frame, ask it once more, leave the note, let the new version start
static uint32_t word(uint32_t at) { return rd32(W->flash + at); }
static bool leave_note(bool present)                                        // false: this cannot be done now. present: the settings have the present format
{
    long v = 0, n = 0; uint8_t b[164] = { 0 }; int spare = 255, witness = 255;
    if (!confirmed() || !memmem(answer, (size_t)answer_len, "\"settings_ok\":true", 18) || !memmem(answer, (size_t)answer_len, "\"store\":\"ok\"", 12) ||
        !value("records", &v)) return false;
    // the format of 1.2 and 1.3: a sector that is free (blank, or marked as past), and the one that is in use
    if (!present) {
        for (int i = 0; i < 3; i++) {
            uint32_t w = word(CFG_OFFSET + (uint32_t)i * 0x1000);
            if (w == 0xFFFFFFFE) witness = i;
            else if ((w == UINT32_MAX || w == 0x54534150) && spare == 255) spare = i;
        }
        if (spare == 255 || witness == 255) return false;
        wr32(b + 48, crc_of(W->flash + CFG_OFFSET + witness * 0x1000, 4096));
    } else { if (!value("settings_gen", &n) || !n) return false; wr32(b + 52, (uint32_t)n); }
    wr32(b, 0x31555050); wr16(b + 4, 160); wr16(b + 6, 2);
    const char *q = memmem(answer, (size_t)answer_len, "\"mac\":\"", 7);
    EXPECT(q, "no address");
    for (int i = 0; i < 6; i++) b[8 + i] = (uint8_t)strtol(q + 7 + 3 * i, NULL, 16);
    q = memmem(answer, (size_t)answer_len, "\"build\":\"", 9); EXPECT(q, "no build"); memcpy(b + 16, q + 9, 16);
    wr32(b + 32, (uint32_t)v); value("photos", &v); wr32(b + 36, (uint32_t)v); value("erasing", &v);
    wr32(b + 40, (uint32_t)v); b[44] = (uint8_t)spare; b[45] = (uint8_t)witness;
    value("interval", &v); wr32(b + 56, (uint32_t)v); value("shuffle", &v); b[60] = (uint8_t)v;
    value("battery_mark", &v); b[61] = (uint8_t)v; value("daily_at", &v); wr16(b + 94, (uint16_t)v);
    q = memmem(answer, (size_t)answer_len, "\"name\":\"", 8); for (int i = 0; q && i < 31 && q[8 + i] != '"'; i++) b[62 + i] = (uint8_t)q[8 + i];
    q = memmem(answer, (size_t)answer_len, "\"zone\":[", 8);
    EXPECT(q, "no time zone");
    char *e; long z[17] = { 0 }; int k = 0;
    for (q += 8; k < 17; q = e + 1) {
        z[k++] = strtol(q, &e, 10); if (*e != ',') break;
    }
    // the zone: minutes now, minutes after the first change, when that is; then the further changes
    wr16(b + 96, (uint16_t)z[0]); wr16(b + 98, (uint16_t)(k > 2 ? z[2] : z[0]));
    wr32(b + 100, k > 2 ? (uint32_t)z[1] : 0);
    EXPECT(k < 4, "a time zone this test has not set");
    wr32(b + 160, crc_of(b, 160));
    memcpy(O->note, W->flash + NOTE_AT, sizeof O->note); memset(W->flash + NOTE_AT, 0xFF, 4096); memcpy(W->flash + NOTE_AT, b, sizeof b); return true;
}
static void update(void)
{
    // not now, or a version that does not know the command
    uint8_t s = 30; long held = 0;
    if (ask(0x61, &s, 1) || ask(1, NULL, 0) || !value("held", &held) || held <= 0) return;
    if (!leave_note(true)) { s = 0; ask(0x61, &s, 1); return; }
    // it goes into the half where the old version was
    O->updates++; O->before_is_old = false; event(UPDATE, 0, 1, W->now); W->ota = ESP_OTA_IMG_NEW; hard_reset_now();
}
// a version before 1.4: it does not know how to be held, so the installer asks twice whether it is idle
static void leave(void)
{
    for (int k = 0; k < 2; k++) { if (ask(1, NULL, 0) || !shows("\"busy\":false") || !shows("\"pending\":0,")) return; pause_us(SEC); }
    if (ask(1, NULL, 0) || !leave_note(false)) return;
    O->updates++; O->leaving = true; event(UPDATE, 0, 1, W->now); W->ota = ESP_OTA_IMG_PENDING_VERIFY; hard_reset_now();
}
static void old_ones(void)                                                  // a photo that was deleted: cannot be read
{
    uint32_t no = 1 + pick(O->next); if (no >= O->next || !O->gone_by[no] || !O->id[no]) return;
    uint8_t q[10]; wr32(q, O->id[no]); wr32(q + 4, 0); wr16(q + 8, 64); int s = ask(0x21, q, 10);
    EXPECT(s != 0, "photo %u has been deleted, but the frame still gives its picture", (unsigned)no);
}
static void the_end(void)                                                   // the trouble has been over for a while
{
    if (O->finished) return;
    wait_idle(); int known = 0, s = 0;
    for (int k = 0; k < 40 && !known; k++) { known = all_known(); if (!known) pause_us(SEC); }
    if (!known && (O->kind == 'd' || O->two_gone)) {                        // lost for good: allowed here. But the owner can begin anew, and nothing old comes back
        if ((s = look_at_settings()) == 10) {
            O->lost++; s = ask(0x52, "RESET-SETTINGS", 14);
            EXPECT(!s, "the settings are lost, and cannot be made new: %d", s);
            if (O->open >= SET) O->open = 0;
            EXPECT(!ask(1, NULL, 0) && shows("\"settings_ok\":true"), "still not right");
        }
        if (O->kind == 'd' && look_at_list() == 10) {
            O->lost++; O->open = 0;
            for (int i = 0; i < O->now.n; i++) {
                int no = O->now.no[i]; O->gone_by[no] = W->now;
                if (!O->gone_from[no]) O->gone_from[no] = W->now;
            }
            s = ask(0x32, "ERASE-ALL-PHOTOS", 16);
            EXPECT(!s, "the list is lost, and cannot be begun anew: %d", s);
            O->now.n = 0;
        }
        EXPECT(!look_at_list(), "no list");
        if (O->now.n > 20) {
            take_away();
            EXPECT(!look_at_list() && O->now.n <= 20, "nothing can be deleted");
        }
        int n = O->now.n;
        if (O->next < MAX - 1) {
            send();
            EXPECT(O->now.n == n + 1 && !look_at_list(), "no photo can be sent any more");
        }
    } else {
        EXPECT(known, "five minutes after the last trouble the frame does not know its photos or its settings: settings %d, list %d: %.*s", look_at_settings(),
            look_at_list(), answer_len, (const char *)answer);
        for (int i = 0; i < O->now.n; i++) read_photo(O->now.no[i], O->kind != 'p' && O->kind != 'd');
    }
    for (int i = 0; i < 40; i++) old_ones();
    O->finished = true;
}
static void visit(void)
{
    if (W->now >= TROUBLE) { the_end(); return; }
    O->contacts++;
    for (int k = 0; k < 60 && connected(); k++) { if (all_known()) break; pause_us(span(SEC / 10, 2 * SEC)); }
    for (int k = 2 + (int)pick(10); k-- && connected();) {
        if (pick(3) == 0) pause_us(span(0, pick(4) ? 3 * SEC : 40 * SEC));
        if (!all_known()) { pause_us(SEC); continue; }                      // only one change at a time can be open
        switch (pick(16)) {
        default: send(); break;
        case 6: case 7: take_away(); break;
        case 8: if (!pick(5)) clear_all(); break;
        case 9: case 10: sort_anew(); break;
        case 11: set_up(); break;
        case 12: if (pick(2)) set_zone(); else set_up(); break;
        case 13: { uint8_t b[5] = { 1 }; uint64_t from = W->now; if (O->evs < 290) event(SHOW, 0, ask(0x40, b, 5) == 0 ? 1 : 2, from); break; }          // the next one
        case 14: if (O->now.n) read_photo(O->now.no[pick(O->now.n)], false); break;
        case 15: if (pick(2)) old_ones(); else update(); break;
        }
    }
    if (O->old && O->contacts >= O->leave_at && all_known()) leave();
    if (!pick(8)) { uint8_t b = 0; ask(0x60, &b, 1); }
}

// ---- the plan ----
static void hurt(uint32_t at)                                               // one bit there has changed for good
{
    if (O->hurts < 8) O->hurt[O->hurts++] = at / 4096;
    // Two of the three copies of the settings in trouble within one sleep: nobody can know them then, and the frame has to say so
    if (at >= CFG_OFFSET && at < CFG_OFFSET + CFG_SIZE)
        for (uint32_t c = 0; c < 3; c++) if (c != (at - CFG_OFFSET) / 0x1000 && O->cfg_bad[c] && O->cfg_bad[c] >= O->begun) O->two_gone = true;
    W->flash[at] ^= (uint8_t)(1 << pick(8));
    if (W->verbose) printf("%12.3f  one bit at %06x has changed for good\n", W->now / 1e6, (unsigned)at);
}
static uint64_t hurt_at[4]; static int hurts_planned;
static int by_time(const void *a, const void *b) { uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return x < y ? -1 : x > y; }
static void plan(uint32_t seed, char kind)
{
    world_new(); W->verbose = verbose; W->most = 2900; memset(O, 0, sizeof *O);
    O->seed = seed; O->kind = kind; O->rnd = mixed(seed * 2246822519u + 5) | 1; O->next = 1;
    uint64_t at[1000]; int n = 0;
    for (uint64_t t = 20 * SEC; t < TROUBLE - HOUR && W->cables < 14; t += span(1200 * SEC, 14 * HOUR)) {
        uint64_t end = t + span(40 * SEC, pick(4) ? 400 * SEC : 1500 * SEC); plug(t, end, COMPUTER);
        at[n++] = t + span(SEC, 10 * SEC);
        if (pick(2)) at[n++] = end + span(0, 20 * SEC);
        t = end;
    }
    for (uint64_t t = span(600 * SEC, 6 * HOUR); t < TROUBLE - HOUR && n < 900; t += span(60 * SEC, 9 * HOUR))
        for (int k = pick(3) ? 1 : 2 + (int)pick(7); k--; t += span(300000, pick(2) ? 2 * SEC : 45 * SEC)) at[n++] = t;
    qsort(at, (size_t)n, sizeof at[0], by_time);
    for (int i = 0; i < n; i++) if (!W->presses || at[i] > W->press[W->presses - 1].to + 60000) press(at[i], span(50000, 350000));
    for (int i = (int)pick(14); i--;) {                                     // blows, most of them soon after somebody has pressed the button
        uint64_t t = pick(4) ? W->press[pick((uint32_t)W->presses)].from + span(0, 60 * SEC) : span(0, TROUBLE); if (t >= TROUBLE) continue;
        W->strike[W->strikes].at = t; W->strike[W->strikes++].end = (const int[]){ END_CUT, END_RESET, END_CRASH }[pick(3)];
    }
    if (pick(3)) { O->strike_in = 1 + pick(40); O->strike_after = span(0, TROUBLE / 2); O->strike_kind = pick(2) ? END_CUT : END_RESET; }
    for (int k = (int)pick(4); k--;) {                                      // the same place says the same wrong thing over several starts
        static const uint32_t S[] = { 3, 8, 30, 120, 1200, 7200, 40000 };
        uint64_t t = pick(3) ? W->press[pick((uint32_t)W->presses)].from + span(0, 5 * SEC) : span(0, TROUBLE);
        static const uint8_t KIND[] = { K_BLANK, K_BLANK, K_FAIL, K_NOISE, K_BIT, K_ZERO };
        O->window[O->windows].from = t; O->window[O->windows].to = t + S[pick(7)] * SEC;
        O->window[O->windows].kind = KIND[pick(6)]; O->window[O->windows].place = (uint8_t)pick(PLACES);
        O->window[O->windows++].which = pick(1000);
    }
    hurts_planned = kind == 'p' ? 1 : kind == 'd' ? 2 + (int)pick(3) : 0; for (int i = 0; i < hurts_planned; i++) hurt_at[i] = span(HOUR, TROUBLE - HOUR);
    qsort(hurt_at, (size_t)hurts_planned, sizeof hurt_at[0], by_time);
}

// ---- the judge ----
#define WHYS 4096
static set_t why[WHYS], other[WHYS]; static int n_why, n_other;             // which photos may have had their turn in the present round? Several answers can be possible
// With each picture whose record may have failed there are twice as many. If they get too many the judge does not know any more how far the round has got, and follows it anew from there
static bool too_many; static int threads_lost;
static void possible(set_t h) { for (int i = 0; i < n_other; i++) if (other[i] == h) return; if (n_other < WHYS) other[n_other++] = h; else too_many = true; }
static void take(void) { memcpy(why, other, sizeof why[0] * (size_t)n_other); n_why = n_other; n_other = 0; }
static bool there(int no, uint64_t t) { return O->since[no] && O->since[no] < t && (!O->gone_from[no] || O->gone_from[no] > t); }
static void story_so_far(uint64_t until)
{
    static const char *WHAT[] = { "", "send", "delete", "delete all", "new order", "settings", "time zone", "", "show", "update" };
    printf("  seed %u%c:", (unsigned)O->seed, O->kind);
    for (uint64_t t = 0;;) {
        uint64_t next = until; char s[300] = "";
        #define COMES(when, ...) do { uint64_t a_ = (when); if (a_ > t && a_ < next) { next = a_; snprintf(s, sizeof s, __VA_ARGS__); } } while (0)
        for (int i = 0; i < W->pics; i++) COMES(W->pic[i].at, "[%d]", PHOTO(i));
        for (int i = 0; i < O->evs; i++) {
            event_t *e = &O->ev[i]; char r[260] = "";
            if (e->what == REORDER) names(&O->order[e->no], r, sizeof r);
            COMES(e->to + (uint64_t)i % 10 + 1, "%s%s %u %s%s", e->sure == 1 ? "" : e->sure ? "(perhaps) " : "(not) ", WHAT[e->what], e->no, r, ";");
        }
        for (int i = 0; i < W->starts; i++)
            if (W->start[i].end != END_SLEEP) COMES(W->start[i].at + W->start[i].awake, "(%s)", (const char *[])END_NAMES[W->start[i].end]);
        if (next == until) break;
        printf(" %.0f:%s", next / 1e6, s); t = next;
    }
    printf("\n");
}
// nobody could write down that it has been shown: the start ended a moment later, that write was made to fail, or the flash gave no answer until the
// power was gone
static bool no_record(uint64_t t)
{
    for (int k = 0; k < W->starts; k++) {
        const start_t *s = &W->start[k]; uint64_t end = s->at + s->awake;
        if (t >= s->at && t <= end + 20 * SEC && s->end != END_SLEEP && (t > end || end - t < 3 * SEC)) return true;
    }
    for (int k = 0; k < O->bad_writes; k++) if (O->bad_write[k] >= t && O->bad_write[k] < t + 60 * SEC) return true;
    // from the end of that drawing until the power failed the list could not be read once; or only in the last second, in which the record was being
    // written. (What is read just before the record is written does not help it. at: after the 0.3 s without power)
    for (int k = 0; k < O->darks; k++) {
        if (O->dark[k].at > t && O->dark[k].seen < t + 300000) return true;
        if (O->dark[k].begun > t && O->dark[k].before < t + 300000 && O->dark[k].at < O->dark[k].first + SEC + 300000) return true;
        // or a part of it was still read wrong when the frame went to sleep, after twelve seconds of trying, and the power failed before the next try, which comes after a quarter of an hour
        if (O->dark[k].begun <= t && O->dark[k].at > t && O->dark[k].wrong > t + 5 * SEC && O->dark[k].wrong > O->dark[k].at - 900 * SEC) return true;
    }
    return false;
}
// the button, or "next" from the computer; 0: something else
static uint64_t asked_at(int k) {
    return k < W->presses ? W->press[k].from : O->ev[k - W->presses].what == SHOW ? O->ev[k - W->presses].from : 0;
}
// a start was ended by force in between: a drawing may have been cut off, then the photo before is not on the screen any more
static bool disturbed(uint64_t from, uint64_t to)
{
    for (int k = 0; k < W->starts; k++) { uint64_t end = W->start[k].at + W->start[k].awake; if (W->start[k].end != END_SLEEP && end > from && end < to) return true; }
    return false;
}
static int judged, complete_rounds;
// Drawn by 1.2, or by 1.3 while something was damaged for good: only followed
static bool by_old_rules(uint64_t t)
{
    bool own = false;
    for (int k = 0; k < O->rans; k++) if (O->ran[k].at <= t) own = O->ran[k].own;
    return own;
}
static void rounds(void)
{
    int e = 0; uint64_t before = 0; int last = 0; bool last_lost = false; why[0] = 0; n_why = 1;
    bool page = false, unknown = false; set_t since = 0;       // unknown: how far the round had got when this version took over. since: what it has drawn itself
    // the order in which they have to come now, after a new one from the computer
    row_t want = { 0 }; int want_at = -1; uint64_t want_from = 0; bool mixed = false;
    for (int i = 0; i < W->pics; i++) {
        int p = PHOTO(i); uint64_t t = W->pic[i].at, begun = t - 18300000; if (!p) { page = true; continue; }
        // from a page back to the photo that was there before: the button does that
        const bool page_before = page, returned = page && p == last; page = false;
        judged++;
        #define FAULT(...) do { story_so_far(t + 1); EXPECT(false, __VA_ARGS__); } while (0)
        if (p >= (int)O->next) FAULT("a photo nobody has sent: %d", p);
        if (O->gone_by[p] && O->gone_by[p] < begun) FAULT("photo %d was deleted at %.0f s, but drawn at %.0f s", p, O->gone_by[p] / 1e6, t / 1e6);
        for (; e < O->evs && O->ev[e].from <= t; e++) {
            event_t *v = &O->ev[e]; if (!v->sure) continue;
            if (v->what != REORDER) { if (v->what < SET || v->what == SET) want_at = -1; continue; }
            // since the new order: nothing has been shown yet, but the one on the screen if it is the first
            const row_t *r = &O->order[v->no]; set_t fresh = last == r->no[0] ? ONE(last) : 0; bool sure = v->sure == 1 && v->to < begun && !v->old;
            // over: perhaps it was not on the screen any more. just_now: that drawing was not written down yet, so it is the first of the new round
            const bool over = page_before || begun < v->to + 100000 || disturbed(before, v->to), just_now = v->from < before + 300000;
            for (int k = 0; k < n_why; k++) { if (!sure) possible(why[k]); possible(fresh); if (over) possible(0); if (just_now) possible(ONE(last)); } take();
            if (too_many) { too_many = false; threads_lost++; n_why = 0; unknown = true; since = 0; }
            // only if it is clear what was on the screen, and nothing was being drawn
            want = *r; want_from = v->to; mixed = v->mixed;
            want_at = sure && !last_lost && v->from > before + 5 * SEC ? 0 : -1;
            if (want_at == 0 && last == want.no[0]) want_at = over ? -1 : 1;
        }
        bool lost = no_record(t), asked_twice = false;
        for (int k = 0; k < W->presses + O->evs; k++) for (int j = 0; j < W->presses + O->evs; j++) {
            uint64_t a = asked_at(k), b = asked_at(j); if (j != k && a > want_from && b > want_from && a <= t && b <= a && a - b < 45 * SEC) asked_twice = true;
        }
        for (int k = 0; k < W->starts; k++) {
            uint64_t end = W->start[k].at + W->start[k].awake;
            if (end > want_from && ((end < t && W->start[k].end != END_SLEEP) || (W->start[k].at < t && O->dim[k / 8] >> k % 8 & 1))) want_at = -1;
        }
        // (a blow in between: the drawing of another one may have been cut off; or something in the slots could not be read, and that photo comes later)
        for (int k = 0; k < O->hurts; k++) if (O->hurt[k] >= (PHOTOS_OFFSET + INDEX_SIZE) / 4096) want_at = -1;
        if (asked_twice || lost || last_lost) want_at = -1;                 // several presses in a row look further ahead
        if (want_at >= 0 && O->kind != 'w') {
            if (want_at < want.n) {
                if (p != want.no[want_at]) {
                    char r[300]; names(&want, r, sizeof r);
                    FAULT("the computer has sent a new order at %.0f s: [ %s]%s. At %.0f s photo %d was drawn instead of %u",
                        want_from / 1e6, r, mixed ? " (mixed)" : "", t / 1e6, p, want.no[want_at]);
                }
                want_at++;
            } else want_at = -1;
        }
        if (by_old_rules(t)) { n_why = 0; unknown = true; since = 0; before = t; last = p; last_lost = lost; continue; }
        // the rest of the round that was running, or the first of a new one; at the latest with the first that comes again a new one has begun
        if (unknown) {
            possible(ONE(p));
            if (since & ONE(p) && !returned && !(last_lost && p == last)) unknown = false;
            since |= ONE(p);
        }
        int first = 0;
        for (int k = 0; k < n_why; k++) {
            set_t h = why[k]; if (!(h & ONE(p))) { possible(h | ONE(p)); if (lost) possible(h); continue; }
            if ((last_lost || returned) && p == last) { possible(h); continue; }
            int left = 0; for (uint32_t q = 1; q < O->next && !left; q++) if (!(h & ONE(q)) && there((int)q, before) && there((int)q, t)) left = (int)q;
            if (left) { first = left; continue; }
            complete_rounds++; possible(ONE(p)); if (lost) possible(0);
        }
        if (too_many) { too_many = false; threads_lost++; n_other = 0; possible(ONE(p)); unknown = true; since = ONE(p); }
        if (!n_other && !unknown) FAULT("photo %d came again at %.0f s, but photo %d had not been shown yet (there since %.0f s)", p, t / 1e6, first,
            O->since[first] / 1e6);
        take(); before = t; last = p; last_lost = lost;
    }
}
static void awake(void)
{
    for (int i = 0; i < W->starts; i++) {
        const start_t *s = &W->start[i]; double a = s->alone / 1e6; uint64_t end = s->at + s->awake; bool pressed = false;
        if (a > 725) EXPECT(false, "awake for %.0f s without a computer, at %.0f s", a, s->at / 1e6);
        for (int k = 0; k < W->presses; k++) pressed |= W->press[k].from >= end - s->alone && W->press[k].from <= end;
        if (a > LINGER && !pressed)
            EXPECT(false, "awake for %.0f s without a computer, and nobody has pressed the button since %.0f s; it was drawing %d pictures, the start was at %.0f s",
                a, (end - s->alone) / 1e6, s->draws, s->at / 1e6);
    }
}
// The same frame with another program: everything that survives goes into a file, for the program that has the other version in it
static const char *file;
#define PART(at, n) { rc &= (out ? fwrite(at, 1, n, f) : fread(at, 1, n, f)) == (size_t)(n); }
static void pass_on(bool out)
{
    static struct { uint64_t at; uint32_t photo, host; } pic; static struct { uint64_t at, awake, light, alone; uint32_t reason, end, draws, host; } st;
    FILE *f = fopen(file, out ? "wb" : "rb"); bool rc = f != NULL; EXPECT(rc, "no file %s", file);
    PART(O, sizeof(own_t)); PART(&W->now, 8); PART(&W->pics, sizeof W->pics); PART(&W->starts, sizeof W->starts); PART(&W->ota, sizeof W->ota);
    for (int i = 0; i < W->pics; i++) {
        pic.at = W->pic[i].at; pic.photo = W->pic[i].photo; pic.host = W->pic[i].host; PART(&pic, sizeof pic);
        W->pic[i].at = pic.at; W->pic[i].photo = pic.photo; W->pic[i].host = pic.host;
    }
    for (int i = 0; i < W->starts; i++) {
        start_t *s = &W->start[i]; st.at = s->at; st.awake = s->awake; st.light = s->light; st.alone = s->alone;
        st.reason = s->reason; st.end = s->end; st.draws = s->draws; st.host = s->host; PART(&st, sizeof st);
        s->at = st.at; s->awake = st.awake; s->light = st.light; s->alone = st.alone; s->reason = (uint8_t)st.reason;
        s->end = (uint8_t)st.end; s->draws = (uint8_t)st.draws; s->host = st.host;
    }
    PART(W->flash + CFG_OFFSET, CFG_SIZE); PART(W->flash + PHOTOS_OFFSET, INDEX_SIZE + 404 * 0x8000); PART(W->flash + NOTE_AT, 4096);
    rc &= fclose(f) == 0; EXPECT(rc, "the file %s cannot be %s", file, out ? "written" : "read");
}
static void next_program(int code) { pass_on(true); fflush(stdout); _exit(code); }          // 10: the new version, on trial. 11: the old one again

// Like run_until_asleep. But when a version on trial goes back, or its only start ends too early, the version before runs on, with its own note
static void go(uint64_t from, uint64_t until)
{
    for (;;) {
        run_until_asleep(from, until);
        if (*W->error || (W->ota != ESP_OTA_IMG_ABORTED && W->ota != ESP_OTA_IMG_INVALID)) return;
        const start_t *s = &W->start[W->starts - 1]; W->now = s->at + s->awake; W->ota = ESP_OTA_IMG_VALID; W->sleeping = false; W->causes = 0; W->reason = ESP_RST_SW;
        if (O->leaving) { O->leaving = false; O->before_is_old = true; O->moves++; W->ota = ESP_OTA_IMG_NEW; next_program(10); }
        O->went_back++;
        if (W->verbose) printf("%12.3f  the version before is back\n", W->now / 1e6);
        EXPECT(!(O->clean && s->end == END_GO_BACK), "nothing was disturbed, and the new version has not kept itself at %.0f s", W->now / 1e6);
        if (O->before_is_old) next_program(11);                             // the one before is the old version, in its own program
        memcpy(W->flash + NOTE_AT, O->note, sizeof O->note);
    }
}
static void move_in(bool old)                                               // what has been passed on, in this program
{
    pass_on(false); O->old = old;
    if (O->rans < 24) { O->ran[O->rans].at = W->now; O->ran[O->rans++].own = old && (OBSERVED < 13 || O->kind == 'p' || O->kind == 'd'); }
    W->reason = ESP_RST_USB; W->sleeping = false; W->causes = 0;
    if (old) { O->leave_at = O->contacts + 1; W->strikes = 0; W->ota = ESP_OTA_IMG_VALID; return; }
    uint8_t *b = W->flash + NOTE_AT; char t[17] = ""; esp_app_get_elf_sha256(t, sizeof t); memset(b + 16, 0, 16);
    memcpy(b + 16, t, strlen(t)); esp_efuse_mac_get_default(b + 8); wr32(b + 160, crc_of(b, 160));
}
static char mode;
static void one(uint32_t seed, char kind)
{
    plan(seed, kind); computer = visit; O->set = (set_up_t){ 0 };
    // The usual settings are the only ones the judge has to be told about
    O->set = (set_up_t){ .interval = 86400, .shuffle = 0, .daily = 480, .name = "", .zone = 0 };
    // s: begins in an old version; o, n: goes on in the old, the new one
    if (mode == 's') {
        O->old = true; O->leave_at = 2 + (int)(mixed(seed) % 5); W->strikes = 0;
        O->ran[O->rans++].own = OBSERVED < 13 || kind == 'p' || kind == 'd';
    }
    if (mode == 'o' || mode == 'n') move_in(mode == 'o');
    for (int k = 0; k < hurts_planned; k++) {
        go(hurt_at[k], hurt_at[k] + DAY); sound(); if (!W->sleeping) break;
        uint32_t used = O->next > 1 ? pick(O->next) : 0;
        switch (pick(4)) {
        case 0: hurt(CFG_OFFSET + pick(3) * 0x1000 + (pick(3) ? pick(160) : pick(0x1000))); break;
        case 1: case 2: hurt(PHOTOS_OFFSET + pick(16) * 0x1000 + (pick(3) ? pick(300) : pick(0x1000))); break;
        case 3: hurt(PHOTOS_OFFSET + INDEX_SIZE + used % 24 * 0x8000 + (pick(2) ? 0x7800 + pick(64) : pick(30000))); break;
        }
    }
    go(TROUBLE + 120 * SEC, TROUBLE + 1800 * SEC); sound();
    EXPECT(W->sleeping, "half an hour after the last trouble it does not sleep");
    // Everybody has to have been there: the end of the open question, and nothing left of what was deleted
    uint64_t end = W->now + HOUR; plug(end, end + 600 * SEC, COMPUTER); press(end + 8 * SEC, 200000);
    press(end + 100 * SEC, 200000); run_until_asleep(end + 700 * SEC, end + 2500 * SEC); sound();
    EXPECT(O->finished, "it does not answer the computer any more");
    uint64_t quiet = W->now; uint32_t every = O->set.interval ? O->set.interval : 7200; int n = O->now.n;
    if (kind != 'd') {
        run(quiet + (uint64_t)every * SEC * (uint64_t)(2 * n + 2)); sound();
        int got = pictures(quiet, W->now), want = O->set.interval ? 2 * n + 2 : 0;
        if (n > 1 && (kind == 't' || kind == 'w')) EXPECT(got >= want - 2 && got <= want + 2, "%d pictures in the quiet time instead of %d", got, want);
        for (uint32_t q = 1; q < O->next; q++) {
            if (!O->gone_by[q] || place_of(&O->now, (int)q) >= 0) continue;
            for (uint32_t slot = PHOTOS_OFFSET + INDEX_SIZE; slot < PHOTOS_OFFSET + INDEX_SIZE + 404 * 0x8000; slot += 0x8000)
                EXPECT(rd32(W->flash + slot) != PHOTO_MARK + q || O->hurts, "photo %u is deleted, but still in the flash", (unsigned)q);
        }
    }
    rounds(); awake();
    sum_t a = sum(0, TROUBLE);
    SAID("  %u%c: %u photos sent, %d there, %d contacts, %d lists and %d photos read and right, %d answers missing, %d pictures judged, %d rounds, "
        "%d updates (%d kept, %d went back); %d starts, %d of them ended by force, longest %.0f s%s\n",
        (unsigned)seed, kind, (unsigned)O->next - 1, O->now.n, O->contacts, O->lists, O->reads, O->unanswered, judged, complete_rounds,
        O->updates, O->kept, O->went_back, a.starts, a.crashes, a.longest, O->lost ? "; something was lost, and the frame said so" : "");
    if (threads_lost) printf("  %u%c: the judge has lost the thread of a round %d times\n", (unsigned)seed, kind, threads_lost);
}
int main(int n, char **v)
{
    int bad = 0, k = 1; const char *kinds = "tttwwppd";
    if (k < n && !strcmp(v[k], "-v")) { verbose = true; k++; }
    if (k + 1 < n && !strcmp(v[k], "-class")) { kinds = v[k + 1]; k += 2; }
    if (k + 2 < n && (!strcmp(v[k], "-start") || !strcmp(v[k], "-old") || !strcmp(v[k], "-new"))) {         // one life in several programs: observer.sh
        mode = v[k][1]; file = v[k + 1]; uint32_t s = (uint32_t)atoi(v[k + 2]); one(s, kinds[s % strlen(kinds)]); return 0;
    }
    uint32_t from = k < n ? (uint32_t)atoi(v[k]) : 1, to = k + 1 < n ? (uint32_t)atoi(v[k + 1]) : from;
    for (uint32_t s = from; s <= to; s++) {
        fflush(stdout); pid_t p = fork(); int st;
        if (!p) { one(s, kinds[s % strlen(kinds)]); fflush(stdout); _exit(0); }
        waitpid(p, &st, 0); if (st) { bad++; printf("  FAILED: seed %u%c\n", (unsigned)s, kinds[s % strlen(kinds)]); }
    }
    printf(bad ? "OBSERVER: %d of %u FAILED\n" : "observer: %d complaints in %u lives of a frame\n", bad, (unsigned)(to - from + 1));
    return bad != 0;
}
