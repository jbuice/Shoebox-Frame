// SPDX-License-Identifier: MIT
// Third review, S2, S7, S8. No damage, no power cut, no worn sector, and no two of them together may bring a deleted photo back, erase one that is there, use an
// id twice or go on erasing for ever. A plan of operations, and at each of its steps everything that can go wrong; the outcome is compared with what a store that
// nothing happened to says, with a list of its own, and with the raw bytes. test_store3 PART [FROM TO] | life SEED EVENTS
#include "simflash.h"

static store_t s, t, ref;
static uint8_t snap[SIZE], snap2[SIZE];
static void keep(void) { memcpy(snap, mem, SIZE); }
static void back(void) { memcpy(mem, snap, SIZE); }

// ---- the photos that have to be there ----
typedef struct { int n; uint32_t id[SLOTS], seed[SLOTS]; } list_t;
static list_t L;
static uint32_t top;                                          // the highest id that was ever used
static void in_list(list_t *l, uint32_t id, uint32_t seed) { l->id[l->n] = id; l->seed[l->n++] = seed; }
static void out_of_list(list_t *l, int at) { l->n--; for (int i = at; i < l->n; i++) { l->id[i] = l->id[i + 1]; l->seed[i] = l->seed[i + 1]; } }
static bool is_list(store_t *x, const list_t *l)              // exactly these, in this order, and every byte of them
{
    if (!x->ready || x->count != l->n) return false;
    for (int i = 0; i < l->n; i++) if (st_id_at(x, i) != l->id[i]) return false;
    for (int i = 0; i < l->n; i++) { check(x, l->id[i], l->seed[i]); assert(slot_holds(x->order[i], l->seed[i])); }
    return true;
}

// ---- the plan ----
enum { ADD, DEL, CLEAR, TURN, BEGIN, DONE, FAILED, POWER, MIX, SCRUB, NOTE };
static struct { uint8_t op, a; } PLAN[] = {
    { NOTE, 0 }, { ADD, 0 }, { ADD, 0 }, { ADD, 0 }, { TURN, 0 }, { BEGIN, 0 }, { DONE, 0 }, { ADD, 0 }, { BEGIN, 1 }, { DONE, 0 }, { DEL, 1 }, { SCRUB, 0 }, { BEGIN, 0 }, { FAILED, 0 },
    { DEL, 0 }, { BEGIN, 0 }, { POWER, 0 }, { MIX, 1 }, { ADD, 0 }, { BEGIN, 1 }, { DONE, 0 }, { CLEAR, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { NOTE, 0 }, { ADD, 0 }, { SCRUB, 0 },
    { ADD, 0 }, { TURN, 0 }, { MIX, 0 }, { DEL, 0 }, { ADD, 0 }, { ADD, 0 }, { CLEAR, 0 }, { ADD, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 },
    { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { ADD, 0 }, { DEL, 0 },
    { NOTE, 0 } };                                            // the last one is not part of the plan: it is made up again and again (see part_life)
#define STEPS ((int)(sizeof PLAN / sizeof PLAN[0]) - 1)
#define ANY STEPS
static uint32_t any_seed = 1000;                              // the photo that ANY adds
static const char *NAME[] = { "add", "delete", "clear", "reorder", "draw", "drawn", "failed", "cut off", "mix", "scrub", "note" };
static uint32_t seed_at(int k) { return k == ANY ? any_seed : 100 + (uint32_t)k; }

// What step k makes of the list. made: the id of the photo that it adds
static int which(int k, const list_t *l) { return PLAN[k].a % (l->n ? l->n : 1); }
static void apply(int k, list_t *l, uint32_t made)
{
    list_t old = *l;
    if (PLAN[k].op == ADD) in_list(l, made, seed_at(k));
    if (PLAN[k].op == DEL) out_of_list(l, which(k, l));
    if (PLAN[k].op == CLEAR) l->n = 0;
    for (int i = 0; PLAN[k].op == TURN && i < l->n; i++) { l->id[i] = old.id[l->n - 1 - i]; l->seed[i] = old.seed[l->n - 1 - i]; }
}
// One step. If it is reported as done, the list changes as well.
static st_err_t step(store_t *x, int k, list_t *l)
{
    int a = which(k, l);
    st_err_t e = ST_OK;
    uint32_t id = 0, ids[SLOTS];
    st_meta_t m = meta(seed_at(k));
    switch (PLAN[k].op) {
    case ADD: m.tx = (uint16_t)(k + 1); e = st_add(x, &m, frame(seed_at(k)), &id); break;
    case DEL: e = st_delete(x, l->id[a]); break;
    case CLEAR: e = st_clear(x); break;
    case TURN: for (int i = 0; i < l->n; i++) ids[i] = l->id[l->n - 1 - i]; e = st_reorder(x, ids, (uint32_t)l->n); break;
    case BEGIN: e = st_draw_begin(x, l->n ? l->id[a] : SHOWN_WELCOME, HOW_SHOW); break;
    case DONE: case FAILED: e = st_draw_end(x, PLAN[k].op == DONE); break;
    case POWER: e = st_draw_cut(x, CUT_POWER); break;
    case MIX: e = st_set_shuffle(x, PLAN[k].a); break;
    case SCRUB: e = st_scrub_step(x); break;
    case NOTE: e = st_checkpoint(x); break;
    }
    if (!e) apply(k, l, id);
    if (x->ready && x->next_id > top + 1) top = x->next_id - 1;
    return e;
}
// Asleep, the chip keeps nothing but the flash. What the store remembers beside store_t is overwritten here by the work of another one, on a flash without a fault
static void forget(void)
{
    static store_t other;
    static uint8_t was[SIZE], was_worn[sizeof sim_worn];
    static uint32_t was_erased[sizeof erases / sizeof erases[0]];
    memcpy(was, mem, SIZE); memcpy(was_worn, sim_worn, sizeof was_worn); memcpy(was_erased, erases, sizeof erases);
    memset(mem, 0xFF, SIZE); memset(sim_worn, 0, sizeof sim_worn);
    assert(!st_mount(&other, &FL));
    for (int i = 0; i < 9; i++) assert(!st_set_shuffle(&other, !other.shuffle));              // the first record goes into all sectors, the others into the pairs in turn
    memcpy(mem, was, SIZE); memcpy(sim_worn, was_worn, sizeof was_worn); memcpy(erases, was_erased, sizeof erases);
}
static void from_the_start(void)
{
    heal();
    forget();
    srand(3);
    memset(mem, 0xFF, SIZE);
    memset(&L, 0, sizeof L);
    top = 0;
    assert(!st_mount(&s, &FL));
}

// ---- two stores that say the same ----
static bool equal(const store_t *a, const store_t *b)
{
#define SAME(field) (!memcmp(&a->field, &b->field, sizeof a->field))
    return a->ready && b->ready && SAME(slots) && SAME(count) && SAME(to_scrub) && SAME(damaged) && SAME(next_id) && SAME(next_seq) && SAME(last_slot) && SAME(alloc_slot) && SAME(id)
        && SAME(state) && SAME(mark) && SAME(miss) && !memcmp(a->order, b->order, a->count * sizeof a->order[0]) && !memcmp(a->round, b->round, a->count * sizeof a->round[0])
        && SAME(seen) && SAME(hist_len) && !memcmp(a->hist, b->hist, a->hist_len * sizeof a->hist[0]) && SAME(glass) && SAME(due) && SAME(shuffle) && SAME(done);
}

// ---- damage ----
enum { D_MAGIC, D_FRONT, D_MIDDLE, D_BACK, D_CRC, D_LAST, D_BITS, D_ZERO, D_BLANK, D_NOISE, D_TAIL, D_HEAD };
static void bit(uint32_t at) { mem[at] ^= (uint8_t)(1 << rand() % 8); }
static void damage(int sector, int kind)
{
    uint32_t o = (uint32_t)sector * ST_SECTOR;
    switch (kind) {
    case D_MAGIC: bit(o + (uint32_t)rand() % 4); break;
    case D_FRONT: bit(o + 4 + (uint32_t)rand() % 8); break;
    case D_MIDDLE: bit(o + 12 + (uint32_t)rand() % 4020); break;
    case D_BACK: bit(o + 4032 + (uint32_t)rand() % 8); break;
    case D_CRC: bit(o + 4040 + (uint32_t)rand() % 4); break;
    case D_LAST: memset(mem + o + 4040, 0xFF, 4); break;                      // as if its last word had never been written
    case D_BITS: for (int i = 0; i < 40; i++) bit(o + (uint32_t)rand() % ST_SECTOR); break;
    case D_ZERO: memset(mem + o, 0, ST_SECTOR); break;
    case D_BLANK: memset(mem + o, 0xFF, ST_SECTOR); break;
    case D_NOISE: for (int i = 0; i < ST_SECTOR; i++) mem[o + (uint32_t)i] = (uint8_t)rand(); break;
    case D_TAIL: { int from = 100 + rand() % 3900; memset(mem + o + from, 0xFF, (size_t)(ST_SECTOR - from)); break; }
    case D_HEAD: memset(mem + o, 0xFF, (size_t)(1 + rand() % 4000)); break;
    }
}

static void work_off(store_t *x) { int n = 0; while (st_has_work(x)) { assert(!st_scrub_step(x)); assert(++n < 60 && "it never ends"); } }
// Is there a list from before this generation in one of the index sectors, whether it counts or not? All formats have their number at the same place
static bool an_older_list(uint32_t than)
{
    for (int i = 0; i < 16; i++) { uint32_t x[2]; memcpy(x, mem + i * ST_SECTOR, sizeof x); if ((x[0] & 0xFFFFFF) == 0x495050 && x[1] < than) return true; }
    return false;
}

// The list is lost: nothing is shown, nothing can be changed, not one byte is written. Deleting everything is the way out, and then nothing of before is left.
static void is_lost(bool to_the_end)
{
    memcpy(snap2, mem, SIZE);
    long w = writes, e = erase_calls;
    assert(!t.ready && !t.count && !t.slots && !st_has_work(&t) && !st_free(&t) && st_foreign(&t) == 0);
    st_meta_t m = meta(1); st_err_t err; uint32_t id;
    assert(st_add(&t, &m, frame(1), NULL) == ST_ERR_CLOSED && st_clear(&t) == ST_ERR_CLOSED && st_scrub_step(&t) == ST_ERR_CLOSED && st_checkpoint(&t) == ST_ERR_CLOSED);
    assert(st_draw_begin(&t, SHOWN_INFO, HOW_SHOW) == ST_ERR_CLOSED && !st_find_upload(&t, 1, 1, 1, &err) && err == ST_ERR_CLOSED && !st_next(&t, 1) && !st_back(&t));
    assert(writes == w && erase_calls == e && !memcmp(snap2, mem, SIZE));
    if (!to_the_end) return;
    assert(st_start_over(&t, &FL) == ST_OK && !t.count && t.to_scrub == SLOTS && t.glass.replace);
    assert(st_mount(&t, &FL) == ST_OK && !t.count && t.to_scrub == SLOTS && t.glass.replace && t.next_id > top);
    m = meta(77);
    assert(!st_add(&t, &m, frame(77), &id) && id > top);
    work_off(&t);
    assert(!an_older_list(1000000) && !st_mount(&t, &FL) && t.count == 1 && !t.to_scrub);
    check(&t, id, 77);
    for (int i = 0; i < SLOTS; i++) assert(slot_blank(i) || i == t.order[0]);
}

// After every single step: one copy of the newest record destroyed, then both, in every way
static void part_damage(int from, int to)
{
    long one = 0, both = 0, lost = 0, old = 0;
    from_the_start();
    for (int k = 0; k < STEPS && k < to; k++) {
        assert(step(&s, k, &L) == ST_OK);
        assert(!st_mount(&ref, &FL) && is_list(&ref, &L));
        if (k < from) continue;
        keep();
        if (PLAN[k].op == CLEAR) { assert(!st_mount(&t, &FL) && an_older_list(ref.index_seq)); work_off(&t); assert(!an_older_list(ref.index_seq)); back(); }
        int a = ref.index_sector & ~1, first = k == 0;                                        // the first record of all goes into all pairs
        for (int copy = 0; copy < 2; copy++) for (int d = D_MAGIC; d <= D_HEAD; d++) {
            damage(a + copy, d);
            assert(st_mount(&t, &FL) == ST_OK && equal(&t, &ref));
            assert(t.thin == (d != D_CRC) && (d == D_CRC || st_has_work(&t)));               // a wrong bit in the CRC itself leaves the rest proven
            if (d == D_MIDDLE || d == D_ZERO) {
                // it is put right with the first step, before anything is erased. Then the other copy may go, too.
                long e = erase_calls;
                assert(!st_scrub_step(&t) && erase_calls == e + (first ? 16 : 2) && !t.thin && !t.fill);
                damage(a + !copy, d);
                assert(st_mount(&t, &FL) == ST_OK && is_list(&t, &L) && (first || !t.thin));
            }
            back();
            one++;
        }
        for (int d = D_MAGIC; d <= D_HEAD; d++) for (int d2 = D_MAGIC; d2 <= D_HEAD; d2++) {
            damage(a, d);
            damage(a + 1, d2);
            st_err_t e = st_mount(&t, &FL);
            both++;
            if (d == D_CRC || d2 == D_CRC || first) assert(e == ST_OK && equal(&t, &ref));
            else { assert(e == ST_ERR_LOST); is_lost(d == d2 && (d == D_MIDDLE || d == D_ZERO)); lost++; }
            back();
        }
        // the oldest records, which nobody needs any more: with single bits wrong they still say how old they are
        for (int p = 1; p < 8; p++) for (int d = D_MAGIC; d <= D_CRC; d++) for (int d2 = D_MAGIC; d2 <= D_CRC; d2++) {
            damage((a + 2 * p) % 16, d);
            damage((a + 2 * p) % 16 + 1, d2);
            assert(st_mount(&t, &FL) == ST_OK && equal(&t, &ref));
            back();
            old++;
        }
    }
    printf("  steps %d to %d: %ld times one copy damaged: nothing changes. %ld times both: %ld times noticed as lost, never an older list. %ld times both copies of an old record: no false alarm\n",
           from, to < STEPS ? to - 1 : STEPS - 1, one, both, lost, old);
}

// ---- power cuts ----
// All points where it matters: the beginning, the middle and the end of every access, and for erasing how far it got
static int cut_points(long *at, int most)
{
    int n = 0;
    for (int i = 0; i < sim_marks; i++) {
        long a = sim_mark[i], len = (i + 1 < sim_marks ? sim_mark[i + 1] : sim_spent) - a;
        static const long OFF[] = { 0, 1, 2, 4, 6, 8, 11, 12, -13, -12, -9, -8, -5, -4, -3, -2, -1 };
        for (unsigned k = 0; k < sizeof OFF / sizeof OFF[0] && n < most; k++) { long o = OFF[k] < 0 ? len + OFF[k] : OFF[k]; if (o >= 0 && o < len) at[n++] = a + o; }
        if (len > 64 && n < most) at[n++] = a + len / 2;
    }
    return n;
}
static long points[8000]; static int n_points;
static void find_points(int k)                                // of step k, beginning with snap
{
    list_t l = L;
    back();
    assert(!st_mount(&t, &FL));
    sim_spent = sim_marks = 0;
    srand(5);
    assert(step(&t, k, &l) == ST_OK);
    n_points = cut_points(points, 8000);
    back();
}
// Step k is cut off after `cut`. Then: done or not done, nothing else, and never lost
static list_t A, B;                                           // the list before and after
static int hit[2] = { -1, -1 }, hit_kind[2];                  // these sectors get damaged while the store is in use
static bool cut_step(int k, long cut)
{
    back();
    assert(!st_mount(&t, &FL));
    for (int i = 0; i < 2; i++) if (hit[i] >= 0) damage(hit[i], hit_kind[i]);
    list_t l = L;
    sim_erased = rand() % 101;
    budget = cut;
    srand(5);
    st_err_t e = step(&t, k, &l);
    bool finished = !dead;
    assert(finished == (e == ST_OK) || PLAN[k].op == SCRUB);      // a slot that could not be erased is no error there
    budget = -1; dead = false;
    st_err_t m = st_mount(&t, &FL);
    if (m) printf("step %d (%s), cut after %ld: mount %d\n", k, NAME[PLAN[k].op], cut, m);
    assert(m == ST_OK);
    return finished;
}
static bool before_or_after(store_t *x, int k, uint32_t made)  // made: the id of the photo that step k adds
{
    if (PLAN[k].op == ADD && x->ready && x->count == A.n + 1) { B = A; in_list(&B, made, seed_at(k)); }
    return is_list(x, &A) || is_list(x, &B);
}
static bool only_these(store_t *x)                            // when the work is done: photos in their slots, all other slots blank
{
    for (int i = 0; i < SLOTS; i++) { bool there = false; for (int k = 0; k < x->count; k++) there |= x->order[k] == i; if (!there && x->state[i] == SL_BLANK && !slot_blank(i)) return false; }
    return true;
}
static void part_cuts(int from, int to)
{
    long runs = 0, hits = 0, lost = 0;
    from_the_start();
    for (int k = 0; k < STEPS && k < to; k++) {
        keep();
        A = B = L;
        if (k >= from) {
            find_points(k);
            uint32_t made = ref.next_id;
            { list_t l = L; assert(!st_mount(&ref, &FL)); made = ref.next_id; assert(!step(&ref, k, &l)); if (PLAN[k].op != ADD) B = l; back(); }
            for (int i = 0; i < n_points; i++) {
                cut_step(k, points[i]);
                assert(before_or_after(&t, k, made));
                runs++;
                // and now one index sector gets damaged as well, before anything could be put right: the list before, the one after, or lost. No other one
                memcpy(snap2, mem, SIZE);
                int near = t.index_sector & ~1;
                for (int x = 0; x < 6; x++) for (int d = 0; d < 2; d++) {
                    memcpy(mem, snap2, SIZE);
                    damage((near + x + 14) % 16, d ? D_ZERO : D_MIDDLE);
                    st_err_t e = st_mount(&t, &FL);
                    assert(e == ST_ERR_LOST || (!e && before_or_after(&t, k, made)));
                    hits++; lost += e != 0;
                }
                // without damage the work goes on to its end, and after that one damaged copy changes nothing any more
                memcpy(mem, snap2, SIZE);
                assert(!st_mount(&t, &FL));
                uint32_t next = t.next_id;
                work_off(&t);
                assert(before_or_after(&t, k, made) && only_these(&t));
                damage((t.index_sector & ~1) + i % 2, i % 3 ? D_MIDDLE : D_ZERO);
                assert(!st_mount(&t, &FL) && before_or_after(&t, k, made) && t.next_id >= next);
            }
            back();
            assert(!st_mount(&s, &FL));
        }
        assert(step(&s, k, &L) == ST_OK);
    }
    printf("  steps %d to %d: %ld power cuts, each time done or not done, never lost; %ld times a damaged sector on top: the same, or noticed as lost (%ld)\n", from, to < STEPS ? to - 1 : STEPS - 1, runs, hits, lost);
}

// First damage, before the start or while the store is in use, then a power cut: a copy that is damaged already must not turn the cut into a loss
static void part_weak(int from, int to)
{
    long runs = 0;
    from_the_start();
    for (int k = 0; k < STEPS && k < to; k++) {
        if (k >= from) {
            keep();
            A = B = L;
            { list_t l = L; assert(!st_mount(&ref, &FL)); assert(!step(&ref, k, &l)); if (PLAN[k].op != ADD) B = l; back(); }
            assert(!st_mount(&ref, &FL));
            uint32_t made = ref.next_id;
            int a = ref.index_sector & ~1;
            memcpy(snap2, mem, SIZE);
            for (int x = 0; x < 6 && k; x++) for (int d = 0; d < 3; d++) for (int late = 0; late < 2; late++) {
                // one of the two newest, one of the two oldest, or both of these: one of them can still say how old it is
                int kind = d ? D_ZERO : D_MIDDLE;
                hit[0] = (a + (x < 5 ? x & 3 : 2)) % 16; hit_kind[0] = x == 5 ? D_MIDDLE : kind;
                hit[1] = x < 4 ? -1 : (a + 3) % 16; hit_kind[1] = x == 4 ? D_MIDDLE : kind;
                if (x == 4) hit[0] = (a + 2) % 16;
                memcpy(mem, snap2, SIZE);
                if (!late) { for (int i = 0; i < 2; i++) if (hit[i] >= 0) damage(hit[i], hit_kind[i]); hit[0] = hit[1] = -1; }
                keep();
                find_points(k);
                for (int i = (d + late) % 3; i < n_points; i += 3) { cut_step(k, points[i]); assert(before_or_after(&t, k, made)); runs++; }
            }
            hit[0] = hit[1] = -1;
            memcpy(snap, snap2, SIZE);
            back();
            assert(!st_mount(&s, &FL));
        }
        assert(step(&s, k, &L) == ST_OK);
    }
    printf("  steps %d to %d: %ld power cuts with one copy, or an old record, damaged before: done or not done, never lost\n", from, to < STEPS ? to - 1 : STEPS - 1, runs);
}

// ---- indexes of versions 1.0 to 1.2, built here from their description ----
static struct { uint32_t magic, seq, next_id, count, ids[ST_MAX_SLOTS], crc; } o1;
static struct { uint32_t magic, seq, next_id, count, next_seq, floor_id; uint16_t cursor, flags; uint32_t ids[ST_MAX_SLOTS], crc; } o2;
static struct {
    uint32_t magic, seq, next_id, next_seq;
    uint16_t count, seen, cursor, flags;
    uint32_t alloc_id;
    uint16_t alloc_slot, hist_len;
    uint32_t shown, photo, flight;
    uint8_t draw, how, replace, cut_off;
    uint16_t hist[16];
    uint32_t id[ST_MAX_SLOTS];
    uint8_t state[ST_MAX_SLOTS / 2];
    uint16_t order[ST_MAX_SLOTS], round[ST_MAX_SLOTS], pad;
    uint32_t crc;
} o3;
static uint32_t old_size(int version) { return version == 1 ? sizeof o1 : version == 2 ? sizeof o2 : sizeof o3; }
static const uint8_t *old_record(int version, uint32_t seq, const list_t *l)         // the photo with id x lies in slot x - 1
{
    memset(&o1, 0, sizeof o1); memset(&o2, 0, sizeof o2); memset(&o3, 0, sizeof o3);
    o1.magic = 0x31495050; o2.magic = 0x32495050; o3.magic = 0x33495050;
    o1.seq = o2.seq = o3.seq = seq;
    o1.next_id = o2.next_id = o3.next_id = top + 1;
    o1.count = o2.count = (uint32_t)l->n; o3.count = (uint16_t)l->n;
    o2.next_seq = o3.next_seq = top + 1;
    o2.cursor = o3.cursor = (uint16_t)(top - 1);
    o3.alloc_slot = 0xFFFF;
    o3.flags = 1;                                             // random order
    o3.seen = 2; o3.hist_len = 1; o3.shown = o3.photo = l->id[1];
    o3.hist[0] = (uint16_t)(l->id[1] - 1);
    for (int i = 0; i < SLOTS; i++) o3.state[i / 2] |= (uint8_t)((i < (int)top ? SL_BLANK : SL_FOREIGN) << (i % 2 * 4));
    for (int i = 0; i < l->n; i++) {
        uint16_t slot = (uint16_t)(l->id[i] - 1);
        o1.ids[i] = o2.ids[i] = o3.id[slot] = l->id[i];
        o3.state[slot / 2] = (uint8_t)((o3.state[slot / 2] & (slot % 2 ? 15 : 240)) | SL_LIVE << (slot % 2 * 4));
        o3.order[i] = slot;
        o3.round[l->n - 1 - i] = slot;
    }
    o1.crc = crc32_update(0, &o1, sizeof o1 - 4); o2.crc = crc32_update(0, &o2, sizeof o2 - 4); o3.crc = crc32_update(0, &o3, sizeof o3 - 4);
    return version == 1 ? (uint8_t *)&o1 : version == 2 ? (uint8_t *)&o2 : (uint8_t *)&o3;
}
static void old_write(int version, uint32_t seq, const list_t *l)
{
    uint8_t *at = mem + (seq - 1) % 16 * ST_SECTOR;
    memset(at, 0xFF, ST_SECTOR);
    memcpy(at, old_record(version, seq, l), old_size(version));
}
// A frame that has been working with an older version: n records, the last one about the deletion of photo 2. B = the list before it, A = L = after it
static void old_frame(int version, uint32_t n, bool deleted)
{
    from_the_start();
    for (uint32_t i = 1; i <= 6; i++) { st_meta_t m = meta(i); uint32_t id; assert(!st_add(&s, &m, frame(i), &id) && id == i); }
    top = 6;
    memset(&A, 0, sizeof A); memset(&B, 0, sizeof B);
    static const uint32_t ORDER[] = { 4, 1, 2, 6, 3, 5 };
    for (int i = 0; i < 6; i++) { in_list(&B, ORDER[i], ORDER[i]); if (ORDER[i] != 2) in_list(&A, ORDER[i], ORDER[i]); }
    if (deleted) memset(mem + ST_INDEX_BYTES + ST_SLOT_BYTES, 0xFF, ST_SLOT_BYTES);
    memset(mem, 0xFF, ST_INDEX_BYTES);
    for (uint32_t k = n > 16 ? n - 15 : 1; k < n; k++) old_write(version, k, &B);
    if (deleted) old_write(version, n, &A);
    L = deleted ? A : B;
}
static bool as_before(int version, const store_t *x)          // everything that the old record knew
{
    if (x->first != (version < 3) || x->next_id != top + 1 || x->last_slot != (int)top - 1) return false;
    if (version < 3) return x->seen == 0 && !x->shuffle && !memcmp(x->round, x->order, x->count * sizeof x->order[0]);
    for (int i = 0; i < x->count; i++) if (x->round[i] != o3.round[i]) return false;
    return x->seen == 2 && x->shuffle && x->hist_len == 1 && x->hist[0] == o3.hist[0] && x->glass.shown == o3.shown && x->glass.photo == o3.photo && x->glass.n_maybe == 1 && x->glass.maybe[0] == o3.shown;
}
static void part_old(int version)
{
    long flips = 0, cut = 0, torn = 0, hits = 0;
    static const uint32_t RECORDS[] = { 1, 2, 7, 15, 16, 17, 32, 33 };
    for (unsigned r = 0; r < sizeof RECORDS / sizeof RECORDS[0]; r++) {
        uint32_t n = RECORDS[r], at = (n - 1) % 16 * ST_SECTOR;
        old_frame(version, n, true);
        assert(!st_mount(&t, &FL) && is_list(&t, &L) && as_before(version, &t));
        keep();
        // one wrong bit anywhere in the newest record: noticed. In its CRC: harmless
        for (uint32_t i = r % 4; i < old_size(version); i += n == 1 || n == 17 ? 1 : 4) {
            mem[at + i] ^= (uint8_t)(1 << rand() % 8);
            st_err_t e = st_mount(&t, &FL);
            if (i >= old_size(version) - 4) assert(!e && is_list(&t, &L)); else assert(e == ST_ERR_LOST);
            mem[at + i] = snap[at + i];
            flips++;
        }
        // the first change, cut off anywhere: the first record goes into all pairs. With one more damaged sector: the same, or lost
        static const uint8_t FIRST[] = { NOTE, DEL, BEGIN, ADD };
        int k = 0;
        while (PLAN[k].op != FIRST[r % 4] || (PLAN[k].op == NOTE && k)) k++;
        A = B = L;
        uint32_t made = top + 1;
        { list_t l = L; assert(!st_mount(&t, &FL) && !step(&t, k, &l)); if (PLAN[k].op != ADD) B = l; back(); }
        find_points(k);
        for (int i = (int)r % 5; i < n_points; i += 5) {
            cut_step(k, points[i]);
            assert(before_or_after(&t, k, made));
            memcpy(snap2, mem, SIZE);
            for (int x = i % 3; x < 16; x += 3) {
                memcpy(mem, snap2, SIZE);
                damage(x, D_MIDDLE);
                st_err_t e = st_mount(&t, &FL);
                assert(e == ST_ERR_LOST || (!e && before_or_after(&t, k, made)));
                hits++;
            }
            memcpy(mem, snap2, SIZE);
            assert(!st_mount(&t, &FL));
            work_off(&t);
            assert(before_or_after(&t, k, made) && !t.fill);
            assert(!st_mount(&t, &FL) && before_or_after(&t, k, made));
            for (int j = 0; j < 16; j++) assert(memcmp(mem + j * ST_SECTOR, "PPI", 3) || mem[j * ST_SECTOR + 3] == '4');       // nothing of the old version is left
            cut++;
        }
        // the old version was cut off while it wrote the last record: then the one before counts, and photo 2 is still there. That is no loss
        if (n < 2) continue;
        old_frame(version, n, false);
        assert(!st_mount(&t, &FL) && is_list(&t, &L));
        keep();
        const uint8_t *rec = old_record(version, n, &A);
        for (uint32_t i = 0; i < old_size(version); i += i + 16 >= old_size(version) || i < 16 ? 1 : 61) {
            memset(mem + at, 0xFF, ST_SECTOR);
            memcpy(mem + at, rec, i);
            mem[at + i] = rec[i] | (uint8_t)rand();                                                   // half programmed
            if (mem[at + i] == rec[i] && i + 1 == old_size(version)) continue;                       // or completely, after all
            st_err_t e = st_mount(&t, &FL);
            assert(!e && (is_list(&t, &L) || i + 1 == old_size(version)));
            torn++;
        }
        for (int i = 0; i < 100; i++) {                                                               // or while it erased the sector
            back();
            for (int j = 0; j < ST_SECTOR; j++) for (int b = 0; b < 8; b++) if (rand() % 100 <= i) mem[at + (uint32_t)j] |= (uint8_t)(1 << b);
            assert(!st_mount(&t, &FL) && is_list(&t, &L));
            torn++;
        }
    }
    printf("  version 1.%d: list, round and screen are taken over; %ld single wrong bits in the newest record noticed; %ld power cuts during the change, %ld times with a damaged sector; %ld records or erasings that the old version did not finish: no loss\n",
           version - 1, flips, cut, hits, torn);
}

// Version 1.0 wrote no index before the first deletion or new order. And a frame whose index has gone completely must not look like that, if somebody knows that there was one
static void part_none(void)
{
    from_the_start();
    for (uint32_t i = 1; i <= 5; i++) { st_meta_t m = meta(i); uint32_t id; assert(!st_add(&s, &m, frame(i), &id)); in_list(&L, i, i); }
    top = 5;
    memset(mem, 0xFF, ST_INDEX_BYTES);
    memset(mem + ST_INDEX_BYTES + ST_SLOT_BYTES + ST_HDR_OFF + 100, 0, 4);                             // photo 2 was deleted: version 1.0 only marked it
    out_of_list(&L, 1);
    assert(!st_mount(&t, &FL) && is_list(&t, &L) && t.to_scrub == 1 && t.first && t.next_id == 6);
    keep();
    A = B = L;
    find_points(0);
    for (int i = 0; i < n_points; i += 3) { cut_step(0, points[i]); assert(is_list(&t, &A)); work_off(&t); assert(is_list(&t, &A) && slot_blank(1)); }
    st_flash_t known = FL;
    known.used = true;
    back();
    assert(st_mount(&t, &known) == ST_ERR_LOST);
    memset(mem, 0xFF, SIZE);                                  // also without any photo: something was here
    assert(st_mount(&t, &known) == ST_ERR_LOST && !st_mount(&t, &FL) && !t.count);
    for (int kind = D_MAGIC; kind <= D_BITS; kind++) {        // or if a damaged record can be found
        from_the_start();
        for (int k = 0; k < 3; k++) assert(!step(&s, k, &L));
        for (int i = 0; i < 16; i++) damage(i, kind == D_LAST ? D_MIDDLE : kind);
        st_err_t e = st_mount(&t, &FL);
        assert(kind == D_CRC ? !e : e == ST_ERR_LOST);
    }
    puts("  no index: the photos of version 1.0 are listed by their headers, a deleted one is erased. If there has been an index: lost, with photos or without");
}

// ---- deleting everything, also when the list is lost ----
#define UNPROGRAMMED 0xFFFFFFFFu
static void part_over(int from, int to)
{
    static const char *WHAT[] = { "in order", "lost", "version 1.0", "version 1.1", "version 1.2", "lost, version 1.2", "headers only" };
    st_flash_t f = FL;
    f.used = true;
    for (int what = from; what < 7 && what < to; what++) {
        long runs = 0;
        if (what >= 2 && what <= 5) old_frame(what > 3 ? 3 : what - 1, 20, true);
        else { from_the_start(); for (int k = 0; k < 20; k++) assert(!step(&s, k, &L)); }
        if (what == 1 || what == 6) {                         // the last number was given to a photo that is gone: only the list still knows of it
            st_meta_t m = meta(6); uint32_t id;
            assert(!st_add(&s, &m, frame(6), &id) && id > top && !st_delete(&s, id));
            top = id;
        }
        if (what == 1) for (int i = 2; i < 16; i++) damage((s.index_sector + i + 2) % 16, i % 2 ? D_ZERO : D_MIDDLE);              // but the oldest one, which knows nothing of it
        if (what == 5) damage(19 % 16, D_MIDDLE);
        if (what == 6) memset(mem, 0xFF, ST_INDEX_BYTES);
        st_err_t was = st_mount(&t, &f);
        assert(was == (what == 1 || what >= 5 ? ST_ERR_LOST : ST_OK) && (was || is_list(&t, &L)));
        uint32_t used = top;
        keep();
        sim_spent = sim_marks = 0;
        assert(!st_start_over(&t, &f));
        n_points = cut_points(points, 8000);
        for (int i = 0; i <= n_points; i += 2) {
            back();
            sim_erased = rand() % 101;
            budget = i < n_points ? points[i] : -1;
            st_err_t e = st_start_over(&t, &f);
            assert((e == ST_OK) == !dead && t.ready == !e);
            budget = -1; dead = false;
            bool done = !e;
            e = st_mount(&t, &f);
            if (!done && (e || t.count)) {                    // it had not begun: the first record of the new list is not complete
                for (int p = 0; p < 16; p += 2) { uint32_t n; memcpy(&n, mem + p * ST_SECTOR + 4, sizeof n); assert(n < 1000000 || n == UNPROGRAMMED || memcmp(mem + p * ST_SECTOR, mem + (p + 1) * ST_SECTOR, ST_SECTOR)); }
                assert(e == was && (e || is_list(&t, &L)));
                assert(!st_start_over(&t, &f));
            }
            assert(!t.count && t.to_scrub == SLOTS && t.glass.replace && t.next_id > used && !t.damaged && !st_foreign(&t));
            // now and then the newest record is destroyed while the photos are being erased: lost, but nothing comes back
            for (int n = 0; st_has_work(&t); n++) {
                assert(!st_scrub_step(&t));
                assert(n < 60);
                if (rand() % 8) continue;
                memcpy(snap2, mem, SIZE);
                damage(t.index_sector & ~1, D_ZERO); damage(t.index_sector | 1, rand() % 2 ? D_ZERO : D_MIDDLE);
                e = st_mount(&t, &f);
                assert(e == ST_ERR_LOST || (!e && !t.count));
                memcpy(mem, snap2, SIZE);
                assert(!st_mount(&t, &f) && !t.count);
            }
            for (int k = 0; k < SLOTS; k++) assert(slot_blank(k));
            assert(!an_older_list(1000000));
            st_meta_t m = meta(5); uint32_t id;
            assert(!st_add(&t, &m, frame(5), &id) && id > used && !st_mount(&t, &f) && t.count == 1);
            runs++;
        }
        printf("  delete everything, %s: %ld power cuts: not begun or empty for good, everything gets erased, no number is used again\n", WHAT[what], runs);
    }
}

// ---- worn out sectors ----
// Like main.c: after an error the store is mounted again, and then the next change comes. How many errors have there been?
static int insist(store_t *x, int k, list_t *l)
{
    bool shows = PLAN[k].op <= TURN;             // whether it has happened. Anything else is done once more
    for (int i = 0; ; i++) {
        uint32_t made = x->next_id;
        if (!step(x, k, l)) return i;
        if (!x->suspect) { assert(PLAN[k].op == DEL && st_index_of(x, l->id[which(k, l)]) < 0); apply(k, l, 0); return i + 1; }        // only its slot cannot be erased
        assert(st_mount(x, &FL) == ST_OK && "an error became a loss");
        list_t after = *l;
        apply(k, &after, made);
        if (shows && is_list(x, &after)) { *l = after; return i + 1; }        // it had happened all the same
        assert(is_list(x, l));
        assert(i < 16 && "it never recovers");                       // each sector may cost one error
    }
}
static int finish_work(store_t *x)
{
    int errors = 0;
    for (int n = 0; st_has_work(x); n++) { if (st_scrub_step(x)) { errors++; assert(!st_mount(x, &FL)); } assert(n < 80 && "it never ends"); }
    return errors;
}
// The whole plan with these sectors worn out from step `since` on. asleep: the frame sleeps after every step
static int whole_plan(int since, int kind, uint32_t sectors, bool asleep)
{
    int errors = 0;
    from_the_start();
    for (int k = 0; k < STEPS; k++) {
        if (k == since) for (int i = 0; i < 16; i++) if (sectors >> i & 1) sim_worn[i] = (uint8_t)kind;
        errors += insist(&s, k, &L);
        assert(is_list(&s, &L));
        if (asleep) forget();
        if (asleep || k % 5 == 0) assert(!st_mount(&s, &FL) && is_list(&s, &L));
    }
    return errors;
}
static int out_of_use(void) { int n = 0; for (int p = 0; p < 8; p++) n += s.bad >> p & 1; return n; }
static void part_worn(void)
{
    static const char *HOW[] = { "", "cannot be erased", "is not erased and does not say so", "cannot be written", "has a byte that stays 0" };
    for (int kind = WORN_ERASE; kind < WORN_KINDS; kind++) {
        int most = 0;
        for (int x = 0; x < 16; x++) for (int asleep = 0; asleep < 2; asleep++) {
            int e = whole_plan((x + kind) % 9, kind, 1u << x, asleep);
            if (e > most) most = e;
            assert(e >= 1 && e <= 2 && s.bad == 1 << x / 2);
            for (int i = x & ~1; i <= (x | 1); i++) { uint32_t m; memcpy(&m, mem + i * ST_SECTOR, sizeof m); assert((m & 0xFFFFFF) != 0x495050 && "a list is left in it"); }
            // out of use means: not one more erasing
            uint32_t was = erases[x] + erases[x ^ 1];
            long calls = erase_calls;
            for (int i = 0; i < 40; i++) assert(!st_set_shuffle(&s, !s.shuffle));
            assert(erase_calls == calls + 80 && erases[x] + erases[x ^ 1] == was);
            // and the rule about lost lists still holds
            keep();
            damage(s.index_sector & ~1, D_ZERO);
            assert(!st_mount(&t, &FL) && is_list(&t, &L));
            damage(s.index_sector | 1, D_ZERO);
            assert(st_mount(&t, &FL) == ST_ERR_LOST);
            // starting over gives it another chance
            assert(!st_start_over(&t, &FL) && !t.count && finish_work(&t) <= 2 && !st_mount(&t, &FL) && !t.count && !t.to_scrub);
        }
        printf("  each of the 16 index sectors once, one that %s, awake all the time or asleep after every step: %d errors at most, then its pair is out of use and everything goes on\n", HOW[kind], most);
    }
    // a failure that passes costs one error and no pair, however often that happens: the sector has taken a record since
    for (int x = 0; x < 16; x++) for (int asleep = 0; asleep < 2; asleep++) {
        from_the_start();
        int errors = 0, well = 0;
        for (int i = 0; i < 64; i++) {
            sim_worn[x] = well > 8 ? WORN_WRITE : 0;
            if (!st_set_shuffle(&s, !s.shuffle)) well++; else { errors++; well = 0; sim_worn[x] = 0; assert(!st_mount(&s, &FL)); }
            if (asleep) { forget(); assert(!st_mount(&s, &FL)); }
        }
        assert(errors >= 3 && errors <= 7 && !s.bad);
    }
    puts("  a sector that fails now and then, and takes a record in between: one error each time, and its pair stays in use");
    int runs = 0, few = 0;
    for (int r = 0; r < 60; r++) {                            // several of them
        srand((unsigned)r);
        uint32_t sectors = 0;
        int n = 2 + rand() % 7, pairs = 0;
        while (n--) sectors |= 1u << rand() % 16;
        for (int p = 0; p < 8; p++) pairs += (sectors >> 2 * p & 3) != 0;
        if (pairs > 6) { few++; continue; }                   // two pairs have to remain
        int since = rand() % 30, kind = 1 + rand() % (WORN_KINDS - 1);
        whole_plan(since, kind, sectors, r % 2);
        for (int i = 0; i < 30; i++) if (st_set_shuffle(&s, !s.shuffle)) assert(!st_mount(&s, &FL) && is_list(&s, &L));
        assert(out_of_use() == pairs);
        keep();
        damage(s.index_sector & ~1, D_ZERO); damage(s.index_sector | 1, D_ZERO);
        assert(st_mount(&t, &FL) == ST_ERR_LOST);
        runs++;
    }
    // more than that: no change is possible any more, but the list stays, whatever is tried
    from_the_start();
    for (int k = 0; k < 9; k++) assert(!step(&s, k, &L));
    for (int i = 0; i < 16; i++) sim_worn[i] = WORN_ERASE;
    for (int i = 0; i < 40; i++) { assert(st_delete(&s, L.id[0]) != ST_OK); assert(!st_mount(&s, &FL) && is_list(&s, &L)); }
    printf("  %d times two to eight of them: the same. All of them: no change is possible, and nothing is lost\n", runs);
    assert(runs > 40 && few < 20);

    // the power fails while a pair is taken out of use
    long cut = 0;
    for (int kind = WORN_ERASE; kind < WORN_KINDS; kind++) for (int k = 5; k < STEPS; k += 6) {
        from_the_start();
        for (int i = 0; i < k; i++) assert(!step(&s, i, &L));
        assert(!st_mount(&s, &FL));
        int x = (s.index_sector / 2 + 1) % 8 * 2;             // the next one to be written
        A = B = L;
        uint32_t made = s.next_id;
        apply(k, &B, made);
        keep();
        for (int i = -1; i < n_points; i += 3) {
            back();
            memset(sim_worn, 0, sizeof sim_worn);
            sim_worn[x] = (uint8_t)kind;
            assert(!st_mount(&t, &FL));
            list_t l = L;
            if (step(&t, k, &l)) { assert(!st_mount(&t, &FL)); l = L; }
            sim_spent = sim_marks = 0;
            if (i >= 0) budget = points[i];
            st_err_t e = is_list(&t, &L) ? step(&t, k, &l) : ST_OK;
            if (i < 0) {
                if (PLAN[k].op == SCRUB && !t.bad) break;     // it has only erased a slot
                assert(!e && t.bad == 1 << x / 2);
                n_points = cut_points(points, 8000);
                i = k % 3 - 1;
            }
            budget = -1; dead = false;
            assert(!st_mount(&t, &FL) && (is_list(&t, &A) || is_list(&t, &B)));
            finish_work(&t);
            assert(!st_mount(&t, &FL) && (is_list(&t, &A) || is_list(&t, &B)));
            cut++;
        }
    }
    printf("  %ld power cuts while a pair is taken out of use: done or not done, never lost\n", cut);
}

// ---- short waking periods ----
// Many deleted photos, and each time there is only time for one step, without anything written down before sleeping
static void part_short(void)
{
    for (int how = 0; how < 4; how++) {
        from_the_start();
        for (int i = 0; i < SLOTS; i++) { st_meta_t m = meta((uint32_t)i); assert(!st_add(&s, &m, frame((uint32_t)i), NULL)); }
        assert(!st_clear(&s) && s.to_scrub == SLOTS);
        if (how == 2) sim_worn[16 + 5 * 8 + 3] = WORN_ERASE;
        memset(erases, 0, sizeof erases);
        int periods = 0, left = SLOTS;
        long cut = 0;
        for (;; periods++) {
            assert(periods < 80 && "it never ends");
            assert(!st_mount(&s, &FL) && !s.count && s.to_scrub <= left);
            left = s.to_scrub;
            if (!st_has_work(&s)) break;
            if (how == 3 && periods % 2 == 0) { budget = rand() % 700; cut++; }          // every second time the battery gives way
            long e = erase_calls;
            st_scrub_step(&s);
            assert(erase_calls <= e + 8 + 2);
            if (how == 1 && !dead) assert(!st_checkpoint(&s));                             // with one, for comparison
            budget = -1; dead = false;
            if (how == 2 && left == 1 && s.to_scrub == 1 && !st_has_work(&s)) break;       // that one cannot be erased. It is tried again with every start, not more often
        }
        uint32_t most = 0;
        for (int i = 16; i < SIZE / ST_SECTOR; i++) if (erases[i] > most) most = erases[i];
        for (int i = 0; i < SLOTS; i++) assert(slot_blank(i) || (how == 2 && i == 5));
        static const char *HOW[] = { "one step each", "one step each, and a record before sleeping", "one of them cannot be erased", "every second one ended by a power cut" };
        printf("  %d photos deleted, %s: erased after %d waking periods, each sector %u times at most\n", SLOTS, HOW[how], periods, most);
        assert(most <= (how == 3 ? 6 : how == 2 ? 40 : 1));
        (void)cut;
    }
}

// ---- uploads that were cut off ----
// The power fails at the end of an upload, and at the next starts the header, or the picture, is read wrong. Whether the photo is complete cannot be said then, so
// nothing is erased. As soon as it can be read well: complete and in the list, or not and erased. Only at the third start it is given up, or if another upload comes
static void part_doubt(void)
{
    enum { AT = 7 };                                          // this step adds a photo
    static const struct { uint32_t at; uint8_t bits; bool error; } WRONG[] = {
        { ST_HDR_OFF, 0, true }, { ST_HDR_OFF, 1, false }, { ST_HDR_OFF + 5, 4, false }, { ST_HDR_OFF + 14, 64, false }, { ST_HDR_OFF + 97, 1, false }, { ST_HDR_OFF + 100, 2, false },
        { ST_HDR_OFF + 101, 0, false }, { 0, 0, true }, { 777, 1, false }, { ST_FRAME_BYTES - 1, 0, false } };
    long adopted = 0, erased = 0, given_up = 0, recorded = 0, replaced = 0, promised = 0;
    from_the_start();
    for (int k = 0; k < AT; k++) assert(!step(&s, k, &L));
    keep();
    A = B = L;
    assert(!st_mount(&ref, &FL));
    uint32_t made = ref.next_id;
    { list_t l = L; assert(!step(&ref, AT, &l)); B = l; }
    int slot = ref.order[ref.count - 1];
    uint32_t base = ST_INDEX_BYTES + (uint32_t)slot * ST_SLOT_BYTES;
    uint8_t header[104];
    memcpy(header, mem + base + ST_HDR_OFF, sizeof header);
    find_points(AT);
    for (int i = 0; i < n_points; i++) for (unsigned f = 0; f < sizeof WRONG / sizeof WRONG[0]; f++) for (int starts = 1; starts <= 4; starts++) {
        if (starts == 4 && (i + f) % 3) continue;
        cut_step(AT, points[i]);
        bool complete = slot_holds(slot, seed_at(AT)) && !memcmp(header, mem + base + ST_HDR_OFF, sizeof header), listed = false;
        if (starts == 4 && complete) {                        // a good start before: the frame says that the photo is stored. From then on nothing can take that back
            st_err_t e;
            assert(!st_mount(&t, &FL) && st_find_upload(&t, AT + 1, crc32_update(0, frame(seed_at(AT)), ST_FRAME_BYTES), seed_at(AT) + 1, &e) == made && !e && !t.adopted);
            listed = true;
            promised++;
        }
        sim_fault[0] = (sim_fault_t){ .at = base + WRONG[f].at, .n = 1, .bits = WRONG[f].bits, .error = WRONG[f].error, .times = -1 };
        for (int n = 1; n <= starts; n++) {
            assert(!st_mount(&t, &FL));
            for (int j = 0; j < A.n; j++) check(&t, A.id[j], A.seed[j]);          // the others are not concerned
            assert(!listed || st_index_of(&t, made) >= 0);
            listed = st_index_of(&t, made) >= 0;                                 // its last record had been written, or it could be read after all
            assert(t.count == A.n + listed && (!listed || complete) && st_find_upload(&t, AT + 1, crc32_update(0, frame(seed_at(AT)), ST_FRAME_BYTES), seed_at(AT) + 1, &(st_err_t){ 0 }) == (listed ? made : 0));
            for (int j = 0; j < 6 && st_has_work(&t); j++) assert(!st_scrub_step(&t));
            if (complete && (listed || n < ST_MISSES)) assert(slot_holds(slot, seed_at(AT)) && !memcmp(header, mem + base + ST_HDR_OFF, sizeof header));
        }
        bool again = starts < ST_MISSES && f % 3 == 0 && !listed;
        if (again) {                                          // its sender tries once more: from now on only that one counts. It gets another number if this one was used
            st_meta_t m = meta(seed_at(AT)); uint32_t id;
            bool begun = t.next_id > made;
            m.tx = AT + 1;
            assert(!st_add(&t, &m, frame(seed_at(AT)), &id) && (begun ? id > made : id >= made && !complete));
            heal();
            assert(!st_mount(&t, &FL));
            B = A; in_list(&B, id, seed_at(AT));
            assert(is_list(&t, &B));
            work_off(&t);
            assert(!st_mount(&t, &FL) && is_list(&t, &B) && only_these(&t) && (slot_blank(slot) || t.order[t.count - 1] == slot));
            B = A; in_list(&B, made, seed_at(AT));
            replaced++;
            continue;
        }
        heal();
        assert(!st_mount(&t, &FL));
        bool there = st_index_of(&t, made) >= 0;
        if (complete && (listed || starts < ST_MISSES)) assert(there);
        if (!complete || (!listed && starts >= ST_MISSES)) assert(!there);
        assert(is_list(&t, there ? &B : &A));
        work_off(&t);
        assert(!st_mount(&t, &FL) && is_list(&t, there ? &B : &A) && only_these(&t) && t.next_id >= made + there && (there || slot_blank(slot)));
        if (listed) recorded++; else if (there) adopted++; else if (complete) given_up++; else erased++;
    }
    printf("  the power fails during an upload, then its place is read wrong at one to four starts: %ld complete photos were taken as soon as they could be read, %ld that were not complete got erased, "
           "%ld were given up at the third start, %ld when their sender came again, %ld were in the list already, %ld of them only since the frame had said so\n", adopted, erased, given_up, replaced, recorded, promised);
    assert(adopted > 100 && erased > 100 && given_up > 50 && replaced > 100 && promised > 50);
}

// ---- "is this photo stored already?" ----
static uint32_t crc_of(uint32_t seed) { return crc32_update(0, frame(seed), ST_FRAME_BYTES); }
static void ask(store_t *x, uint32_t seed, uint32_t id, st_err_t want)
{
    st_err_t e = 99;
    uint32_t got = st_find_upload(x, (uint16_t)seed, crc_of(seed), seed + 1, &e);
    assert(got == id && e == want);
}
static void part_asked(void)
{
    long asked = 0, unsure = 0;
    from_the_start();
    for (uint32_t i = 1; i <= SLOTS; i++) { st_meta_t m = meta(i); m.tx = (uint16_t)i; uint32_t id; assert(!st_add(&s, &m, frame(i), &id) && id == i); }
    // one after the other becomes unreadable: the last eight uploads are answered without looking, the others cannot be ruled out
    for (int restart = 0; restart < 2; restart++) for (uint32_t ill = 0; ill <= SLOTS; ill++) for (int kind = 0; kind < 3; kind++) for (int begun = 0; begun < 2; begun++) {
        heal();
        if (restart) assert(!st_mount(&s, &FL));
        if (ill) sim_fault[0] = (sim_fault_t){ .at = ST_INDEX_BYTES + (ill - 1) * ST_SLOT_BYTES + ST_HDR_OFF + (kind ? 100 : 9), .n = 1, .bits = 1, .error = kind == 2, .times = -1 };
        if (restart && ill % 2) { assert(!st_mount(&s, &FL)); assert(s.damaged == 1); }                  // it is unreadable from the start on
        if (begun) st_upload_begins(&s); else s.begun = 0;
        bool known = ill > SLOTS - ST_JOURNAL, doubt = ill && !known && !begun;                       // begun: all of them were there before this upload, so none can be it
        for (uint32_t i = 1; i <= SLOTS; i++, asked++) if (i != ill || known) ask(&s, i, i, ST_OK); else ask(&s, i, 0, doubt ? ST_ERR_UNSURE : ST_OK);
        ask(&s, 99, 0, doubt ? ST_ERR_UNSURE : ST_OK);
        unsure += doubt;
        // the same picture under another number, or with another time: another upload
        st_err_t e;
        assert(!st_find_upload(&s, 77, crc_of(3), 4, &e) && !st_find_upload(&s, 3, crc_of(3), 5, &e) && !st_find_upload(&s, 0, crc_of(3), 4, &e));
    }
    heal();
    // one that comes during the upload is not among those that were there before it
    assert(!st_delete(&s, 1) && !st_delete(&s, 12));
    ask(&s, 12, 0, ST_OK);                                    // deleted: not there, although it is among the last uploads
    st_upload_begins(&s);
    { st_meta_t m = meta(50); m.tx = 50; uint32_t id; assert(!st_add(&s, &m, frame(50), &id) && id == 13 && !s.begun); ask(&s, 50, 13, ST_OK); }
    assert(!st_mount(&s, &FL)); ask(&s, 50, 13, ST_OK); ask(&s, 12, 0, ST_OK); ask(&s, 11, 11, ST_OK);
    assert(!st_clear(&s)); for (uint32_t i = 1; i <= 50; i++) ask(&s, i, 0, ST_OK);
    assert(!st_mount(&s, &FL)); ask(&s, 50, 0, ST_OK);
    // the store cannot say anything: no answer is not "no"
    s.suspect = true; ask(&s, 50, 0, ST_ERR_CLOSED);
    // photos of version 1.2 are only known by their headers
    old_frame(3, 20, true);
    assert(!st_mount(&s, &FL));
    st_err_t e;
    assert(!st_find_upload(&s, 9, crc_of(4), 5, &e) && !e);
    sim_fault[0] = (sim_fault_t){ .at = ST_INDEX_BYTES + 3 * ST_SLOT_BYTES + ST_HDR_OFF, .n = 1, .bits = 1, .times = -1 };
    assert(!st_find_upload(&s, 9, crc_of(4), 5, &e) && e == ST_ERR_UNSURE);
    printf("  is it stored already? %ld questions with one unreadable header: always right, or \"cannot say\" (%ld times for a photo that is not there)\n", asked, unsure);
}

// ---- what may still be visible ----
// Drawings that succeed, fail or are cut off, photos deleted in between, restarts: a list of its own says whose pixels may be on the e-paper
static void part_visible(void)
{
    long warned = 0, checks = 0, many = 0;
    for (unsigned seed = 0; seed < 240; seed++) {
        from_the_start();
        srand(seed);
        for (uint32_t i = 1; i <= 7; i++) { st_meta_t m = meta(i); assert(!st_add(&s, &m, frame(i), NULL)); }
        uint32_t may[80]; int n = 0;                          // may be on the screen, whole or in part
        bool lost_count = false;                              // more than the store can remember: then a warning too many is right as well
        for (int k = 0; k < 70; k++) {
            int what = rand() % 12;
            if (what < 6) {
                uint32_t id = s.count && rand() % 5 ? st_id_at(&s, rand() % s.count) : rand() % 2 ? SHOWN_INFO : SHOWN_WELCOME;
                assert(!st_draw_begin(&s, id, (st_how_t)(rand() % 4)));
                bool known = !st_is_photo(id);
                for (int i = 0; i < n; i++) known |= may[i] == id;
                if (!known) may[n++] = id;
                lost_count |= n > ST_MAYBE;
                if (rand() % 6 == 0 && st_is_photo(id)) assert(!st_delete(&s, id));                 // while it is being drawn
                switch (rand() % (seed % 2 ? 5 : 3)) {
                case 0: assert(!st_draw_end(&s, false)); break;
                case 1: assert(!st_mount(&s, &FL) && !st_draw_cut(&s, (st_cut_t)(rand() % 3))); break;
                default: assert(!st_draw_end(&s, true)); n = 0; if (st_is_photo(id)) may[n++] = id; lost_count = false;
                }
            } else if (what < 8 && s.count) assert(!st_delete(&s, st_id_at(&s, rand() % s.count)));
            else if (what == 8 && rand() % 4 == 0) assert(!st_clear(&s));
            else if (what < 11 && s.count < 8 && st_free(&s)) { st_meta_t m = meta(1); assert(!st_add(&s, &m, frame(1), NULL)); }
            else if (rand() % 2) assert(!st_mount(&s, &FL)); else assert(!st_scrub_step(&s));
            bool gone = false;
            for (int i = 0; i < n; i++) gone |= st_index_of(&s, may[i]) < 0;
            assert(gone ? s.glass.replace : !s.glass.replace || lost_count);
            warned += gone; many += lost_count; checks++;
        }
    }
    printf("  %ld times looked whether a deleted photo may still be on the e-paper: %ld times yes, and the store says so each time, over restarts too; never without a reason (%ld times it had lost count of more than four)\n", checks, warned, many);
    assert(warned > 2000 && many > 100);
}

// ---- a long life, everything mixed ----
// Random changes. The power fails now and then, single accesses fail, headers are read wrong for a while, one copy of the newest record gets damaged, index sectors
// and places of photos wear out, and sometimes the list is lost altogether. What was reported as done is done, and nothing else has changed
static struct { long steps, cuts, errors, damages, losses, starts, worn; } N;
static list_t life_after;
static uint32_t loose, loose_seed;                            // a photo that was recognised at a start, but no record says so yet, and nobody was told: at the next one it may be doubtful
static void still_loose(void)
{
    bool there = st_index_of(&s, loose) >= 0;
    if (there ? !s.adopted : s.alloc_slot < 0) loose = 0;     // recorded, or given up
}
static bool same_list(store_t *x, const list_t *l)            // without reading the photos: some of them are read wrong just now
{
    if (x->count != l->n) return false;
    for (int i = 0; i < l->n; i++) if (st_id_at(x, i) != l->id[i] || !slot_holds(x->order[i], l->seed[i])) return false;
    return true;
}
static void life_start(void)                                  // and what the list says then: as before the step that was not finished, or as after it
{
    N.starts++;
    budget = -1; dead = false; bad_read = bad_write = bad_erase = -1;
    if (rand() % 2) forget();
    for (int i = 0; ; i++) {
        budget = -1; dead = false; bad_read = bad_write = bad_erase = -1;
        st_err_t e = st_mount(&s, &FL);
        if (e) printf("mount says %d after %ld steps\n", e, N.steps);
        assert(!e);
        if (s.glass.draw != DRAW_RUNNING || !st_draw_cut(&s, (st_cut_t)(rand() % 3))) break;
        assert(i < 16);
    }
    // On a bad place a new photo gets another number for the next try
    if (PLAN[ANY].op == ADD && s.count == life_after.n && life_after.n > L.n && st_id_at(&s, L.n) - life_after.id[L.n] < 3) life_after.id[L.n] = st_id_at(&s, L.n);
    if (same_list(&s, &life_after)) L = life_after;
    if (loose && L.n && L.id[L.n - 1] == loose && s.count == L.n - 1) L.n--;                          // it is
    else if (loose && s.count == L.n + 1 && st_id_at(&s, L.n) == loose) in_list(&L, loose, loose_seed);        // and now it is not any more
    assert(same_list(&s, &L));
    life_after = L;
    if (s.adopted) {
        loose = s.adopted; loose_seed = L.seed[L.n - 1];
        assert(loose == L.id[L.n - 1]);
        st_err_t e;                                           // the answer "yes" is a promise
        if (rand() % 2) { uint32_t x = st_find_upload(&s, ANY + 1, crc32_update(0, frame(loose_seed), ST_FRAME_BYTES), loose_seed + 1, &e); assert(x ? x == loose && !e && !s.adopted : e != ST_OK); }
        if (s.suspect) assert(!st_mount(&s, &FL));
    }
    if (loose) still_loose();
    if (s.next_id > top + 1) top = s.next_id - 1;
}
static void part_life(unsigned seed, int events)
{
    from_the_start();
    srand(seed);
    uint32_t spoiled = 0;                                     // the generation that has got only one good copy
    int worn_pairs = 0, worn_slots = 0;
    bool worn_pair[8] = { false };
    for (int k = 0; k < events; k++) {
        static const uint8_t OPS[] = { ADD, ADD, ADD, ADD, DEL, DEL, TURN, BEGIN, BEGIN, BEGIN, MIX, SCRUB, SCRUB, SCRUB, NOTE };
        int op = OPS[(unsigned)rand() % sizeof OPS];
        if (rand() % 150 == 0) op = CLEAR;
        if (s.glass.draw == DRAW_RUNNING && rand() % 3) op = rand() % 4 ? DONE : FAILED;
        if (op == ADD && L.n >= 6 + rand() % (SLOTS - 6)) op = DEL;
        if (op == DEL && !L.n) op = ADD;
        PLAN[ANY].op = (uint8_t)op; PLAN[ANY].a = op == MIX ? !s.shuffle : (uint8_t)rand();
        any_seed++;
        // faults
        if (rand() % 25 == 0) for (int i = 0; i < 8; i++) if (!sim_fault[i].times) {                  // a photo, or the place of one, is read wrong for a while
            sim_fault[i] = (sim_fault_t){ .at = ST_INDEX_BYTES + (uint32_t)(rand() % SLOTS) * ST_SLOT_BYTES + (rand() % 2 ? ST_HDR_OFF + (uint32_t)rand() % 104 : (uint32_t)rand() % ST_FRAME_BYTES),
                                          .n = 1, .bits = (uint8_t)(1 << rand() % 8), .error = rand() % 3 == 0, .times = -1 };
            break;
        }
        if (rand() % 40 == 0) memset(sim_fault, 0, sizeof sim_fault);
        if (rand() % 15 == 0 && s.index_seq != spoiled && s.index_sector >= 0 && !s.thin && !s.fill && !s.suspect) { damage((s.index_sector & ~1) + rand() % 2, rand() % 12); spoiled = s.index_seq; N.damages++; }
        if (rand() % 600 == 0 && worn_pairs < 5) { int x = rand() % 16; if (!worn_pair[x / 2]) { worn_pair[x / 2] = true; worn_pairs++; N.worn++; sim_worn[x] = (uint8_t)(1 + rand() % (WORN_KINDS - 1)); } }
        if (rand() % 900 == 0 && worn_slots < 3) { int x = 16 + rand() % SLOTS * 8 + rand() % 8; if (!sim_worn[x]) { sim_worn[x] = (uint8_t)(1 + rand() % (WORN_KINDS - 1)); worn_slots++; } }
        int trouble = rand() % 10;
        if (trouble == 0) { sim_erased = rand() % 101; budget = rand() % 3 ? rand() % 9000 : rand() % 40000; }
        if (trouble == 1) { long at = rand() % 12; int which = rand() % 4; flip = which == 3; *(which == 0 ? &bad_write : which == 1 ? &bad_erase : &bad_read) = which > 1 ? at * 9 : at; }
        // the step
        life_after = L;
        uint32_t made = s.next_id;
        apply(ANY, &life_after, made);
        N.steps++;
        list_t l = L;
        st_err_t e = step(&s, ANY, &l);
        flip = false; bad_read = bad_write = bad_erase = -1;
        if (!e && !dead && loose) still_loose();
        if (!e && !dead) {
            if (op == ADD) { assert(l.id[l.n - 1] >= made); life_after = l; }
            L = l;
            assert(same_list(&s, &L));
            life_after = L;
        } else if (dead) { N.cuts++; life_start(); }
        else {
            N.errors++;
            if (e != ST_ERR_FLASH) life_after = L;                                                                  // every other error says that nothing has changed, and nobody looks again
            if (op == ADD && !s.suspect) { assert(same_list(&s, &L)); life_after = L; }                              // no room, or no good place: nothing has changed
            else if (op == DEL && !s.suspect) { assert(same_list(&s, &life_after)); L = life_after; }                // it is gone, only its place could not be erased
            else life_start();
        }
        budget = -1;
        if (rand() % 12 == 0) { if (rand() % 2 && st_checkpoint(&s)) s.suspect = true; life_after = L; life_start(); }
        // everything: nothing is disturbed, the work is finished, and every byte is where it belongs
        if (k % 25 == 24) {
            memset(sim_fault, 0, sizeof sim_fault);
            life_after = L; life_start();
            assert(is_list(&s, &L));
            for (int n = 0; st_has_work(&s); n++) { assert(n < 80 && "it never ends"); if (st_scrub_step(&s)) life_start(); }
            assert(is_list(&s, &L) && only_these(&s) && !s.thin && !s.fill && !s.wipe);
            for (int i = 0, bad = 0; i < SLOTS; i++) if (s.state[i] == SL_DIRTY || s.state[i] == SL_QUARANTINE) assert(++bad <= worn_slots);
            store_t now = s;                                  // and the next start finds the same. That a place could not be erased since the last start is not recorded
            for (int i = 0; i < SLOTS; i++) if (now.state[i] == SL_DIRTY) now.mark[i] = 0;
            assert(!st_mount(&t, &FL) && equal(&t, &now));
        }
        // the list is lost: nothing of it comes back
        if (rand() % 700 == 0 && s.index_sector >= 0 && !s.fill && !s.thin) {                    // thin: of a change that was cut off there is only one copy, and it may still turn out as not done
            keep();
            damage(s.index_sector & ~1, D_ZERO); damage(s.index_sector | 1, rand() % 2 ? D_ZERO : D_MIDDLE);
            st_err_t lost = st_mount(&t, &FL);
            if (!lost) { assert(same_list(&t, &L) && t.index_seq == s.index_seq); back(); continue; }         // it is in all pairs: one of them has just been taken out of use
            assert(lost == ST_ERR_LOST);
            heal();                                           // another flash chip, so to speak
            loose = 0;
            memset(worn_pair, 0, sizeof worn_pair); worn_pairs = worn_slots = 0;
            assert(!st_start_over(&s, &FL) && !s.count && s.next_id > top);
            top = s.next_id - 1;
            L.n = 0; life_after = L;
            N.losses++;
        }
    }
    printf("  seed %u: %ld changes, %ld power cuts, %ld errors, %ld times one copy of the list damaged, %ld index sectors worn out, %ld starts, %ld times the list lost: what was done is done, and nothing else\n",
           seed, N.steps, N.cuts, N.errors, N.damages, N.worn, N.starts, N.losses);
}

int main(int c, char **v)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *p = c > 1 ? v[1] : "";
    int from = c > 3 ? atoi(v[2]) : 0, to = c > 3 ? atoi(v[3]) : STEPS;
    if (!*p || !strcmp(p, "damage")) part_damage(from, to);
    if (!*p || !strcmp(p, "cuts")) part_cuts(from, to);
    if (!*p || !strcmp(p, "weak")) part_weak(from, to);
    for (int i = 1; i <= 3; i++) if (!*p || (!strcmp(p, "old") && (c < 3 || atoi(v[2]) == i))) part_old(i);
    if (!*p || !strcmp(p, "none")) part_none();
    if (!*p || !strcmp(p, "over")) part_over(from, to);
    if (!*p || !strcmp(p, "worn")) part_worn();
    if (!*p || !strcmp(p, "short")) part_short();
    if (!*p || !strcmp(p, "doubt")) part_doubt();
    if (!*p || !strcmp(p, "asked")) part_asked();
    if (!*p || !strcmp(p, "visible")) part_visible();
    if (!strcmp(p, "life")) part_life((unsigned)from, to);
    puts("store, third review ok");
}
