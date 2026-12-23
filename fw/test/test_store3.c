// SPDX-License-Identifier: MIT
// Third review, S2, S7, S8. No damage, no power cut, no worn sector, and no two of them together may bring a deleted photo back, erase one that is there, use an
// id twice or go on erasing for ever. A plan of operations, and at each of its steps everything that can go wrong; the outcome is compared with what a store that
// nothing happened to says, with a list of its own, and with the raw bytes. test_store3 PART [FROM TO]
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
static const struct { uint8_t op, a; } PLAN[] = {
    { NOTE, 0 }, { ADD, 0 }, { ADD, 0 }, { ADD, 0 }, { TURN, 0 }, { BEGIN, 0 }, { DONE, 0 }, { ADD, 0 }, { BEGIN, 1 }, { DONE, 0 }, { DEL, 1 }, { SCRUB, 0 }, { BEGIN, 0 }, { FAILED, 0 },
    { DEL, 0 }, { BEGIN, 0 }, { POWER, 0 }, { MIX, 1 }, { ADD, 0 }, { BEGIN, 1 }, { DONE, 0 }, { CLEAR, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { NOTE, 0 }, { ADD, 0 }, { SCRUB, 0 },
    { ADD, 0 }, { TURN, 0 }, { MIX, 0 }, { DEL, 0 }, { ADD, 0 }, { ADD, 0 }, { CLEAR, 0 }, { ADD, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 },
    { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { SCRUB, 0 }, { ADD, 0 }, { DEL, 0 } };
#define STEPS ((int)(sizeof PLAN / sizeof PLAN[0]))
static const char *NAME[] = { "add", "delete", "clear", "reorder", "draw", "drawn", "failed", "cut off", "mix", "scrub", "note" };
static uint32_t seed_at(int k) { return 100 + (uint32_t)k; }

// One step. If it is reported as done, the list changes as well.
static st_err_t step(store_t *x, int k, list_t *l)
{
    int a = PLAN[k].a % (l->n ? l->n : 1);
    st_err_t e = ST_OK;
    uint32_t id, ids[SLOTS];
    st_meta_t m = meta(seed_at(k));
    switch (PLAN[k].op) {
    case ADD:
        m.tx = (uint16_t)(k + 1);
        if (!(e = st_add(x, &m, frame(seed_at(k)), &id))) in_list(l, id, seed_at(k));
        break;
    case DEL: if (!(e = st_delete(x, l->id[a]))) out_of_list(l, a); break;
    case CLEAR: if (!(e = st_clear(x))) l->n = 0; break;
    case TURN:
        for (int i = 0; i < l->n; i++) ids[i] = l->id[l->n - 1 - i];
        if (!(e = st_reorder(x, ids, (uint32_t)l->n))) { list_t old = *l; for (int i = 0; i < l->n; i++) { l->id[i] = old.id[l->n - 1 - i]; l->seed[i] = old.seed[l->n - 1 - i]; } }
        break;
    case BEGIN: e = st_draw_begin(x, l->n ? l->id[a] : SHOWN_WELCOME, HOW_SHOW); break;
    case DONE: case FAILED: e = st_draw_end(x, PLAN[k].op == DONE); break;
    case POWER: e = st_draw_cut(x, CUT_POWER); break;
    case MIX: e = st_set_shuffle(x, PLAN[k].a); break;
    case SCRUB: e = st_scrub_step(x); break;
    case NOTE: e = st_checkpoint(x); break;
    }
    if (x->ready && x->next_id > top + 1) top = x->next_id - 1;
    return e;
}
static void from_the_start(void)
{
    heal();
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
    int n = 0;
    while (st_has_work(&t)) { assert(!st_scrub_step(&t)); assert(++n < 60); }
    assert(!st_mount(&t, &FL) && t.count == 1 && !t.to_scrub);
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
        int a = ref.index_sector & ~1, first = k == 0;                                        // the first record of all goes into all pairs
        for (int copy = 0; copy < 2; copy++) for (int d = D_MAGIC; d <= D_HEAD; d++) {
            damage(a + copy, d);
            assert(st_mount(&t, &FL) == ST_OK && equal(&t, &ref));
            assert(t.thin == (d != D_CRC) && (d == D_CRC || st_has_work(&t)));               // a wrong bit in the CRC itself leaves the rest proven
            if (d == D_MIDDLE || d == D_ZERO) {
                // it is put right with the first step, before anything is erased. Then the other copy may go, too.
                long e = erase_calls;
                assert(!st_scrub_step(&t) && erase_calls == e + 2 && !t.thin);
                damage(a + !copy, d);
                assert(st_mount(&t, &FL) == ST_OK && is_list(&t, &L) && !t.thin);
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
static void work_off(store_t *x) { int n = 0; while (st_has_work(x)) { assert(!st_scrub_step(x)); assert(++n < 60 && "it never ends"); } }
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

int main(int c, char **v)
{
    const char *p = c > 1 ? v[1] : "";
    int from = c > 3 ? atoi(v[2]) : 0, to = c > 3 ? atoi(v[3]) : STEPS;
    if (!*p || !strcmp(p, "damage")) part_damage(from, to);
    if (!*p || !strcmp(p, "cuts")) part_cuts(from, to);
    if (!*p || !strcmp(p, "weak")) part_weak(from, to);
    puts("store, third review ok");
}
