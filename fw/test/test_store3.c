// SPDX-License-Identifier: MIT
// Third review, S2, S7, S8. No damage, no power cut, no worn sector, and no two of them together may bring a deleted photo back, erase one that is there, use an
// id twice or go on erasing for ever. A plan of operations, and at each of its steps everything that can go wrong; the outcome is compared with what a store that
// nothing happened to says, with a list of its own, and with the raw bytes. Fourth review, Q1: nor may a list be inferred from not finding one, or an older one take the
// place of the newest. test_store3 [PART [FROM TO]] | life SEED EVENTS
#include "simflash.h"

static store_t s, t, ref;
static uint8_t snap[SIZE], snap2[SIZE];
static void keep(void) { memcpy(snap, mem, SIZE); }
static void back(void) { memcpy(mem, snap, SIZE); sim_erased_now(0, SIZE); }      // (cells that hang belong to what was there before)

// ---- the photos that have to be there ----
typedef struct { int n; uint32_t id[SLOTS], seed[SLOTS]; } list_t;
static list_t L;
static uint32_t top;                                          // the highest id that was ever used
static void in_list(list_t *l, uint32_t id, uint32_t seed) { l->id[l->n] = id; l->seed[l->n++] = seed; }
static uint32_t put(store_t *x, uint32_t seed) { st_meta_t m = meta(seed); uint32_t id; assert(!st_add(x, &m, frame(seed), &id)); return id; }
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
// Without power the chip keeps nothing but the flash
extern uint8_t __start_rtc[], __stop_rtc[];
static void forget(void) { memset(__start_rtc, 0, (size_t)(__stop_rtc - __start_rtc)); }
// But the settings are in another part of the flash, and they remember from which number on a list counts, 0 = they know nothing. They learn it as in the program (store_keep_number in fw/main/store.c): when everything has
// been deleted, before anybody is told so; and at any other time if the list that is there shows by its number that it is another one. It never goes down. true: there was something to write
static uint32_t list_from;
#ifdef V14
static bool remember(const store_t *x, bool asked) { (void)asked; return x->ready; }      // those of version 1.4.0 do not (tests/old/round5_store.sh)
#else
static bool remember(const store_t *x, bool asked)
{
    if (!x->ready || x->suspect || !(asked || st_begun_since(x, list_from)) || x->index_seq <= list_from) return false;
    list_from = x->index_seq;
    if (FL.at_least < list_from) FL.at_least = list_from;
    return true;
}
#endif
static void from_the_start(void)
{
    heal();
    forget();
    srand(3);
    memset(mem, 0xFF, SIZE);
    memset(&L, 0, sizeof L);
    top = 0;
    FL.at_least = list_from = 0;
    assert(!sim_first(&s));
}

// ---- two stores that say the same ----
static bool equal(const store_t *a, const store_t *b)
{
#define SAME(field) (!memcmp(&a->field, &b->field, sizeof a->field))
    return a->ready && b->ready && SAME(slots) && SAME(count) && SAME(to_scrub) && SAME(damaged) && SAME(next_id) && SAME(next_seq) && SAME(last_slot) && SAME(id)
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

static int find(uint32_t seed) { for (int i = 0; i < SLOTS; i++) if (slot_holds(i, seed)) return i; assert(0); return -1; }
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
    uint32_t anew = t.index_seq;
    assert(st_mount(&t, &FL) == ST_OK && !t.count && t.to_scrub == SLOTS && t.glass.replace && t.next_id > top);
    m = meta(77);
    assert(!st_add(&t, &m, frame(77), &id) && id > top);
    work_off(&t);
    assert(!an_older_list(anew) && !st_mount(&t, &FL) && t.count == 1 && !t.to_scrub);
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
            assert(!st_settled(&t) && st_has_work(&t));
            if (d == D_MIDDLE || d == D_ZERO) {
                // it is put right with the first step, before anything is erased, and in all pairs. Then the other copy may go, too.
                long e = erase_calls;
                assert(!st_scrub_step(&t) && erase_calls == e + 16 && st_settled(&t));
                damage(a + !copy, d);
                assert(st_mount(&t, &FL) == ST_OK && is_list(&t, &L));
            }
            back();
            one++;
        }
        for (int d = D_MAGIC; d <= D_HEAD; d++) for (int d2 = D_MAGIC; d2 <= D_HEAD; d2++) {
            damage(a, d);
            damage(a + 1, d2);
            st_err_t e = st_mount(&t, &FL);
            both++;
            // a wrong bit in the CRC itself leaves the rest proven, and what comes just before it is only said for the second time
            if (d == D_CRC || d2 == D_CRC || d == D_BACK || d2 == D_BACK || first) assert(e == ST_OK && equal(&t, &ref));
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
    sim_hang = cut % 2;                                       // every second time some cells are left between 0 and 1
    budget = cut;
    srand(5 + (unsigned)cut);
    st_err_t e = step(&t, k, &l);
    bool finished = !dead;
    sim_hang = false;
    assert(finished == (e == ST_OK) || PLAN[k].op == SCRUB);      // a slot that could not be erased is no error there
    budget = -1; dead = false;
    forget();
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
                {   // what has been said once stays so, also if the cells that hang make up their minds later. That takes one record before the first answer
                    memcpy(snap2, mem, SIZE);
                    sim_fault_t hanging[8];
                    memcpy(hanging, sim_fault, sizeof hanging);
                    list_t said = { 0 };
                    assert(!st_settle(&t) && st_settled(&t));
                    for (int j = 0; j < t.count; j++) in_list(&said, st_id_at(&t, j), 0);
                    for (int again = 0; again < 3; again++) {
                        if (again == 1) memset(sim_fault, 0, sizeof sim_fault);
                        st_err_t me = st_mount(&t, &FL);
                        if (me || t.count != said.n) { printf("step %d (%s) cut %ld, %d: mount %d, %d photos, %d said, renew %d fill %d\n", k, NAME[PLAN[k].op], points[i], again, me, t.count, said.n, t.renew, t.fill);
                            for (int j = 0; j < 8; j++) if (hanging[j].times) printf(" hangs at 0x%x, %u\n", hanging[j].at, hanging[j].n); }
                        assert(!me && t.count == said.n);
                        for (int j = 0; j < said.n; j++) assert(st_id_at(&t, j) == said.id[j]);
                    }
                    memcpy(mem, snap2, SIZE);
                    memcpy(sim_fault, hanging, sizeof hanging);
                    assert(!st_mount(&t, &FL));
                }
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
                if (!sim_firm(0, SIZE)) for (int j = 0; j < 8; j++) if (sim_fault[j].times) printf("step %d (%s) cut %ld: hangs at 0x%x, %u, slot %d state %d\n", k, NAME[PLAN[k].op], points[i], sim_fault[j].at, sim_fault[j].n, (int)(sim_fault[j].at / 4096 - 16) / 8, sim_fault[j].at < 65536 ? -1 : t.state[(sim_fault[j].at / 4096 - 16) / 8]);
                assert(before_or_after(&t, k, made) && only_these(&t) && sim_firm(0, SIZE));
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

// ---- lists of versions 1.0 to 1.2, built here from their description ----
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
// A frame that has been working with an older version: n records, the last one about the deletion of photo 2. B = the list before it, A = L = after it. The installer has asked
// version 1.2 for the number of its last record, and noted it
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
    FL.at_least = deleted ? n : n - 1;
}
static bool as_before(const store_t *x)                       // everything that the record of version 1.2 knew
{
    if (x->next_id != top + 1 || x->last_slot != (int)top - 1) return false;
    for (int i = 0; i < x->count; i++) if (x->round[i] != o3.round[i]) return false;
    return x->seen == 2 && x->shuffle && x->hist_len == 1 && x->hist[0] == o3.hist[0] && x->glass.shown == o3.shown && x->glass.photo == o3.photo && x->glass.n_maybe == 1 && x->glass.maybe[0] == o3.shown;
}
static void part_old(void)
{
    enum { version = 3 };
    long flips = 0, cut = 0, torn = 0, hits = 0, unclear = 0, twice = 0, unproven = 0;
    static const uint32_t RECORDS[] = { 1, 2, 7, 15, 16, 17, 32, 33 };
    for (unsigned r = 0; r < sizeof RECORDS / sizeof RECORDS[0]; r++) {
        uint32_t n = RECORDS[r], at = (n - 1) % 16 * ST_SECTOR;
        old_frame(version, n, true);
        assert(!st_mount(&t, &FL) && is_list(&t, &L) && as_before(&t));
        keep();
        // Which one is the newest? Nothing in the flash says so: without somebody who knows how new it has to be none counts, nor if it is not as new as that. Nor if the last one,
        // the last few, or all but one read as blank for a while, whatever the others say
        for (uint32_t least = 0; least <= n + 1; least += least ? 1 : n > 16 ? n - 14 : 1) { FL.at_least = least; assert(st_mount(&t, &FL) == (least && least <= n ? ST_OK : ST_ERR_LOST)); }
        FL.at_least = n;
        for (uint32_t gone = 1; gone <= (n < 16 ? n : 16); gone++, unproven++) {
            for (uint32_t i = 0; i < gone; i++) memset(mem + (n - 1 - i) % 16 * ST_SECTOR, 0xFF, ST_SECTOR);
            assert(st_mount(&t, &FL) == ST_ERR_LOST);
            is_lost(false);
            back();
        }
        for (uint32_t only = 0; only < 16 && n > 1; only++, unproven++) {                          // and if just one is left, also the newest one: the others may have been hidden, too
            for (uint32_t i = 0; i < 16; i++) if (i != only) memset(mem + i * ST_SECTOR, 0xFF, ST_SECTOR);
            assert(st_mount(&t, &FL) == (n == 2 && only == 1 ? ST_OK : ST_ERR_LOST));                 // (there have been no others)
            back();
        }
        // one wrong bit anywhere in the newest record: noticed. In its CRC, or in the zeros before it that were written together with it: harmless
        for (uint32_t i = r % 4; i < old_size(version); i += n == 1 || n == 17 ? 1 : 4) {
            mem[at + i] ^= (uint8_t)(1 << rand() % 8);
            st_err_t e = st_mount(&t, &FL);
            if (i >= (old_size(version) - 4) / 64 * 64) assert(!e && is_list(&t, &L)); else assert(e == ST_ERR_LOST);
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
            assert(before_or_after(&t, k, made) && st_settled(&t));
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
            back();
            memset(mem + at, 0xFF, ST_SECTOR);
            memcpy(mem + at, rec, i);
            mem[at + i] = rec[i] | (uint8_t)rand();                                                   // half programmed
            if (mem[at + i] == rec[i] && i + 1 == old_size(version)) continue;                       // or completely, after all
            st_err_t e = st_mount(&t, &FL);
            assert(!e && (is_list(&t, &L) || i + 1 == old_size(version)));
            torn++;
        }
        for (uint32_t i = 0; i < 400; i++) {                                                          // 64 bytes at once, some of their cells between 0 and 1
            back();
            uint32_t from = (i % 4 ? (old_size(version) - 1) / 64 : (uint32_t)rand() % (old_size(version) / 64)) * 64, to = from + 64 < old_size(version) ? from + 64 : old_size(version);
            memset(mem + at, 0xFF, ST_SECTOR);
            memcpy(mem + at, rec, from);
            int far = rand() % 101;
            for (uint32_t j = from; j < to; j++) for (int b = 0; b < 8; b++) if (!(rec[j] >> b & 1) && rand() % 100 < far) mem[at + j] &= (uint8_t)~(1 << b);
            sim_hang = i % 2; sim_hangs(at + from, at + to, rec + from); sim_hang = false;
            // Complete but for the zeros before the CRC: that may count. And if all of those are there, but not the CRC, nobody can tell this from a damaged one
            uint32_t crc[2]; memcpy(&crc[0], mem + at + old_size(version) - 4, 4); memcpy(&crc[1], rec + old_size(version) - 4, 4);
            bool enough = from == (old_size(version) - 1) / 64 * 64 && __builtin_popcount(crc[0] ^ crc[1]) <= 1, zeros = from == (old_size(version) - 1) / 64 * 64 && !memcmp(mem + at + from, rec + from, to - 4 - from);
            st_err_t e = st_mount(&t, &FL);
            for (int j = 0; j < 5 && e; j++) e = st_mount(&t, &FL);                                   // like store_init(). One that hangs may be right now and wrong a moment later
            if (e == ST_ERR_LOST && zeros && !enough) { unclear++; continue; }
            if (e || (!is_list(&t, &L) && from != (old_size(version) - 1) / 64 * 64)) { printf("  version 1.%d, %u records, piece %u of the next one, %d %% of its bits: %d\n", version - 1, n, from / 64, far, e); assert(0); }
            torn++;
        }
        for (int i = 0; i < 100; i++) {                                                               // or while it erased the sector
            back();
            for (int j = 0; j < ST_SECTOR; j++) for (int b = 0; b < 8; b++) if (rand() % 100 <= i) mem[at + (uint32_t)j] |= (uint8_t)(1 << b);
            sim_hang = i % 4; sim_hangs(at, at + ST_SECTOR, NULL); sim_hang = false;
            assert(!st_mount(&t, &FL) && is_list(&t, &L));
            torn++;
        }
        // The old version was cut off, and the new one as well, up to three times, while it writes its first records: then two sectors hang, and all others can be read
        for (uint32_t i = 0; i < 300; i++) {
            back();
            uint32_t from = 0, to = ST_SECTOR;                                                        // in erasing, or in programming any 64 bytes but the last ones
            if (i % 2) { from = (uint32_t)rand() % (old_size(version) / 64 - 1) * 64; to = from + 64; memset(mem + at, 0xFF, ST_SECTOR); memcpy(mem + at, rec, from); }
            else for (uint32_t j = 0; j < ST_SECTOR; j++) mem[at + j] |= (uint8_t)(rand() & rand());
            sim_hang = true;
            do { memset(sim_fault, 0, sizeof sim_fault); sim_hangs(at + from, at + to, i % 2 ? rec + from : NULL); } while (sim_fault[0].n < 16);
            for (uint32_t c = 0; c <= i % 3; c++) {
                assert(!st_mount(&t, &FL) && is_list(&t, &L));
                sim_erased = rand() % 101;
                budget = i % 5 ? rand() % 66000 : rand() % 64;                                    // of all that it writes, or of the first erasing
                st_err_t e = st_set_shuffle(&t, !t.shuffle);
                assert(!e == !dead);
                if (dead) forget();
                budget = -1; dead = false;
                twice++;
            }
            sim_hang = false;
            for (int c = 0; c < 5; c++) assert(!st_mount(&t, &FL) && is_list(&t, &L) && "closed, and it would stay so");
            work_off(&t);
            assert(!st_mount(&t, &FL) && is_list(&t, &L) && st_settled(&t) && only_these(&t));
        }
        heal();
    }
    printf("  version 1.2: list, round and screen are taken over; %ld times the newest records read as blank: lost, never an older list; %ld single wrong bits in the newest record noticed; %ld power cuts during the change, "
           "%ld times with a damaged sector; %ld records or erasings that the old version did not finish: no loss, but %ld times, when only the last word was not finished; %ld power cuts in the new version on top of that: nothing lost, and it opens\n",
           unproven, flips, cut, hits, torn, unclear, twice);
    assert(unclear * 200 < torn);
}

// ---- new, or lost? ----
// Nothing that is, or is not, in the flash says that there has never been a list. Somebody has to know that; and then nothing that looks like one may be there
static uint32_t ANY_ID;
static uint32_t any_id(void) { return ANY_ID; }
static void part_new(void)
{
    long cut = 0, complete = 0, traces_of = 0;
    st_flash_t known = FL;
    known.none_yet = true;
    known.random = any_id;
    for (int what = 0; what < 4; what++) {                    // zeros, blank, anything; and complete photos of an earlier life, with their headers
        from_the_start();
        if (what == 3) for (uint32_t i = 1; i <= 5; i++) put(&s, i);
        for (uint32_t i = 0; i < SIZE; i++) if (what < 3 || i < ST_INDEX_BYTES) snap[i] = what == 0 ? 0 : what % 2 ? 0xFF : (uint8_t)rand(); else snap[i] = mem[i];
        back();
        assert(st_mount(&t, &FL) == ST_ERR_LOST);
        is_lost(false);
        long w = writes + erase_calls;
        assert(st_mount(&t, &known) == ST_ERR_NEW && !t.ready && !t.count && st_add(&t, &(st_meta_t){ 0 }, frame(1), NULL) == ST_ERR_CLOSED && writes + erase_calls == w && !memcmp(snap, mem, SIZE));
        for (int k = 0; k < 40; k++) {                        // the number of its first photo: any, but far away from those that can still be read
            back();
            ANY_ID = k ? (uint32_t)rand() * 2654435761u : 0;
            assert(!st_begin(&t, &known) && t.ready && st_settled(&t) && !t.count && !t.to_scrub && st_foreign(&t) == SLOTS && st_free(&t) == SLOTS);
            uint32_t first = t.next_id;
            assert(first && first < 0x7FF00000u && (what < 3 ? first == 1 + ANY_ID % (0x80000000u - 2000000u) : first >= 1000005));
            assert(!st_mount(&t, &FL) && t.next_id == first && put(&t, 9) == first && t.count == 1);
        }
        back();
        sim_spent = sim_marks = 0;
        assert(!st_begin(&t, &known));
        n_points = cut_points(points, 8000);
        for (int i = 0; i < n_points; i++) {
            back();
            sim_erased = rand() % 101;
            sim_hang = i % 2;
            budget = points[i];
            for (int again = 0; again <= i % 3; again++) {    // and once more, and again
                assert(st_begin(&t, &known) && dead && !t.ready);
                budget = -1; dead = false;
                st_err_t e = st_mount(&t, &known);
                assert(e == ST_ERR_NEW || (!e && !t.count && st_foreign(&t) == SLOTS));
                complete += !e;
                e = st_mount(&t, &FL);                        // if the settings say already that it is in use, the beginning must have been completed
                assert(e == ST_ERR_LOST || !e);
                cut++;
                if (!e) break;
                budget = rand() % 60000;
            }
            budget = -1; dead = sim_hang = false;
            assert(!st_begin(&t, &known) && !st_settle(&t) && !t.count && !st_mount(&t, &FL) && !t.count && st_foreign(&t) == SLOTS && st_settled(&t));
            uint32_t id = put(&t, 5);
            assert(!st_mount(&t, &FL) && t.count == 1);
            check(&t, id, 5);
        }
    }
    // Anything that has been a list, whole or damaged, and is not the newest one for certain: lost, never new. If it is, it counts
    for (int version = 1; version <= 3; version++) for (uint32_t n = 1; n <= 20; n += 19) {
        old_frame(version, n, true);
        FL.at_least = 0;
        keep();
        for (int bad = -1; bad < 16; bad++, traces_of++) {
            if (bad >= 0) damage(bad, D_BLANK);
            bool any = n > 1 || bad;
            assert(st_mount(&t, &FL) == ST_ERR_LOST && st_mount(&t, &known) == (any ? ST_ERR_LOST : ST_ERR_NEW));
            memcpy(snap2, mem, SIZE);
            if (any) assert(st_begin(&t, &known) == ST_ERR_LOST && !memcmp(snap2, mem, SIZE));
            back();
        }
        if (version < 3) for (uint32_t least = 1; least < 22; least++) { FL.at_least = least; assert(st_mount(&t, &FL) == ST_ERR_LOST); }                     // these are not read any more
    }
    for (int kind = D_MAGIC; kind <= D_HEAD; kind++) {
        from_the_start();
        for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
        keep();
        assert(!st_mount(&t, &known) && is_list(&t, &L) && !st_begin(&t, &known) && is_list(&t, &L) && !memcmp(snap, mem, SIZE));
        for (int i = 0; i < 16; i++) damage(i, kind == D_LAST ? D_MIDDLE : kind);
        st_err_t e = st_mount(&t, &known), f = st_mount(&t, &FL);
        if (kind == D_CRC || kind == D_BACK) assert(!e && !f && is_list(&t, &L));
        else assert(f == ST_ERR_LOST && e == (kind < D_BITS ? ST_ERR_LOST : e) && e && e != ST_ERR_FLASH);
        traces_of++;
        back();
        damage(s.index_sector & ~1, kind); damage(s.index_sector | 1, kind == D_LAST ? D_MIDDLE : kind);                                                    // only the newest one
        e = st_mount(&t, &known);
        assert(kind == D_CRC || kind == D_BACK ? !e : e == ST_ERR_LOST);
    }
    // A sector that does not take its record of the first list is written over with zeros, in pieces, and not every piece may take them. Whatever is left there, one or two of them are not a list
    // that has been in use. One such list, whole or damaged, in any other sector is: then nothing may be begun (life 9772 of the observer)
    static uint8_t used[ST_SECTOR];
    long pieces = 0;
    from_the_start();
    keep();                                                   // the first one is in all sectors
    put(&s, 1);
    memcpy(used, mem + s.index_sector * ST_SECTOR, ST_SECTOR);
    for (int n = 0; n < 1000; n++, pieces++) {
        int got = 1 + rand() % 10, was_in_use = rand() % got;  // it has got so far
        back();
        memset(mem + got * ST_SECTOR, 0xFF, (size_t)(16 - got) * ST_SECTOR);
        for (int k = 0; k <= n % 2; k++) { int at = rand() % got; for (int i = 0; i < 16; i++) if (rand() & 64) memset(mem + at * ST_SECTOR + i * 256, 0, 256); }
        memcpy(snap2, mem, SIZE);
        if (st_mount(&t, &known) != ST_ERR_NEW) printf("%d sectors have got the first list, some pieces are zeros: a new frame says that its list is lost\n", got);
        assert(st_mount(&t, &known) == ST_ERR_NEW && st_mount(&t, &FL) == ST_ERR_LOST);
        memcpy(mem + was_in_use * ST_SECTOR, used, ST_SECTOR);
        if (n % 3) damage(was_in_use, n % 3 == 1 ? D_MIDDLE : D_FRONT);
        assert(st_mount(&t, &known) == ST_ERR_LOST && st_begin(&t, &known) == ST_ERR_LOST);
        memcpy(mem, snap2, SIZE);
        assert(!st_begin(&t, &known) && st_settled(&t) && !t.count && st_foreign(&t) == SLOTS && !st_mount(&t, &FL) && !t.count);
    }
    // If the flash does not answer properly nothing is certain
    from_the_start();
    memset(mem, 0xFF, SIZE);
    sim_fault[0] = (sim_fault_t){ .at = 5 * ST_SECTOR, .n = ST_SECTOR, .error = true, .times = -1 };
    assert(st_mount(&t, &known) == ST_ERR_FLASH && st_begin(&t, &known) == ST_ERR_FLASH && st_mount(&t, &FL) == ST_ERR_FLASH);
    heal();
    for (int i = 0; i < 3; i++) sim_fault[i] = (sim_fault_t){ .at = (uint32_t)i * 3 * ST_SECTOR, .n = 200, .times = -1 };
    assert(st_mount(&t, &known) == ST_ERR_FLASH && st_mount(&t, &FL) == ST_ERR_FLASH);
    heal();
    printf("  never a list before, and that is known: %ld power cuts while the first one is written: it is begun again, or complete (%ld times). %ld remains of older lists, whole and damaged: lost, never new; %ld remains of a first list with zeros over any part of it: new\n", cut, complete, traces_of, pieces);
    assert(cut > 1000 && complete > 20);
}

// ---- deleting everything, also when the list is lost ----
static void part_over(int from, int to)
{
    static const char *WHAT[] = { "in order", "lost", "version 1.0", "version 1.1", "version 1.2", "lost, version 1.2", "headers only" };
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
        st_err_t was = st_mount(&t, &FL);
        assert(was == (what % 4 ? ST_ERR_LOST : ST_OK) && (was || is_list(&t, &L)));
        uint32_t used = top;
        keep();
        sim_spent = sim_marks = 0;
        assert(!st_start_over(&t, &FL));
        n_points = cut_points(points, 8000);
        for (int i = 0; i <= n_points; i += 2) {
            back();
            sim_erased = rand() % 101;
            sim_hang = i % 4;
            budget = i < n_points ? points[i] : -1;
            st_err_t e = st_start_over(&t, &FL);
            assert((e == ST_OK) == !dead && t.ready == !e);
            budget = -1; dead = sim_hang = false;
            bool done = !e;
            e = st_mount(&t, &FL);
            assert(!done || !e);
            if (e || t.count) {                               // cut off, and as before: the list is still there, or still lost. It has to be asked for again
                assert(e == was && (e || is_list(&t, &L)));
                assert(!st_start_over(&t, &FL));
            }
            uint32_t anew = t.index_seq;
            assert(!t.count && t.to_scrub == SLOTS && t.glass.replace && t.next_id > used && !t.damaged && !st_foreign(&t));
            // now and then the newest record is destroyed while the photos are being erased: lost, but nothing comes back
            for (int n = 0; st_has_work(&t); n++) {
                assert(!st_scrub_step(&t));
                assert(n < 60);
                if (rand() % 8) continue;
                memcpy(snap2, mem, SIZE);
                damage(t.index_sector & ~1, D_ZERO); damage(t.index_sector | 1, rand() % 2 ? D_ZERO : D_MIDDLE);
                e = st_mount(&t, &FL);
                assert(e == ST_ERR_LOST || (!e && !t.count));
                memcpy(mem, snap2, SIZE);
                assert(!st_mount(&t, &FL) && !t.count);
            }
            for (int k = 0; k < SLOTS; k++) assert(slot_blank(k));
            assert(!an_older_list(anew));
            st_meta_t m = meta(5); uint32_t id;
            assert(!st_add(&t, &m, frame(5), &id) && id > used && !st_mount(&t, &FL) && t.count == 1);
            runs++;
        }
        printf("  delete everything, %s: %ld power cuts: as before, or empty for good; everything gets erased, no number is used again\n", WHAT[what], runs);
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
static const char *HOW[] = { "", "cannot be erased", "is not erased and does not say so", "cannot be written", "has a byte that stays 0", "takes nothing at all any more" };
static int out_of_use(void) { int n = 0; for (int p = 0; p < 8; p++) n += s.bad >> p & 1; return n; }
static void part_worn(void)
{
    for (int kind = WORN_ERASE; kind < WORN_KINDS; kind++) {
        int most = 0;
        for (int x = 0; x < 16; x++) for (int asleep = 0; asleep < 2; asleep++) {
            int e = whole_plan((x + kind) % 9, kind, 1u << x, asleep);
            if (e > most) most = e;
            assert(e >= 1 && e <= 2 && s.bad == 1 << x / 2);
            for (int i = x & ~1; i <= (x | 1); i++) { uint32_t m; memcpy(&m, mem + i * ST_SECTOR, sizeof m); assert((kind == WORN_DEAD || (m & 0xFFFFFF) != 0x495050) && "a list is left in it"); }
            // out of use means: not one more erasing. Only of a sector that keeps its old list the frame tries once after each power failure to get rid of that
            uint32_t was = erases[x] + erases[x ^ 1];
            long calls = erase_calls;
            for (int i = 0; i < 40; i++) assert(!st_set_shuffle(&s, !s.shuffle));
            assert(erase_calls - calls - 80 == (kind == WORN_DEAD && asleep) && erases[x] + erases[x ^ 1] == was);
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

// ---- index sectors that keep what they hold, or lose it ----
// The frame starts again and again, as often as it wakes up in weeks, and has nothing to do. What does it erase meanwhile?
static long starts(int n)
{
    long e = erase_calls;
    for (int i = 0; i < n; i++) { assert(!st_mount(&s, &FL) && is_list(&s, &L)); finish_work(&s); }
    return erase_calls - e;
}
// An index sector can neither be erased nor written any more, and the old list in it stays. Its pair is taken out of use
static void part_dead(void)
{
    long most = 0, again = 0;
    for (int x = 0; x < 16; x++) {
        from_the_start();
        for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
        for (int i = 0; i < 8; i++) assert(!st_set_shuffle(&s, !s.shuffle));
        sim_worn[x] = WORN_DEAD;
        for (int i = 0; i < 20; i++) if (st_set_shuffle(&s, !s.shuffle)) assert(!st_mount(&s, &FL));
        assert(s.bad == 1 << x / 2);
        long n = starts(100);
        if (n > most) most = n;
        forget();                                             // only a power failure gives it one more try
        n = starts(100);
        if (n > again) again = n;
    }
    printf("  each index sector dead once, its old list stays in it: 100 starts erase %ld times at most, and %ld times after a power failure\n", most, again);
    assert(!most && again <= 2);
}

// As the firmware does it: the list is settled first, and if that is not possible nobody is sure of it (store_settle, cmd_clear). true: it is reported as done
static bool deletes_everything(void)
{
    for (int i = 0; i < 2; i++) { if (!s.ready || s.suspect) st_mount(&s, &FL); if (!s.ready || st_settled(&s)) break; st_settle(&s); }
    return !(s.ready && !s.suspect ? st_clear(&s) : st_start_over(&s, &FL));
}
static void use_only(uint8_t pairs)              // the others are put out of use by failures that pass
{
    for (int p = 0; p < 8; p++) {
        if (pairs >> p & 1) continue;
        sim_worn[2 * p] = WORN_DEAD;
        for (int i = 0; !(s.bad >> p & 1); i++) { assert(i < 40); if (st_set_shuffle(&s, !s.shuffle)) assert(!st_mount(&s, &FL)); }
        sim_worn[2 * p] = 0;
    }
}

// Six healthy pairs have been taken out of use by failures that have passed, and in one of the last two a sector wears out. Then nothing can be changed any more. The photos can be read as long as
// nobody deletes them all, and that works, also if the sector keeps what it holds: the frame is as good as before, but for this one pair
static void part_cornered(void)
{
    int refused = 0, most = 0;
    for (int kind = WORN_ERASE; kind < WORN_KINDS; kind++) for (int x = 0; x < 16; x++) for (int asleep = 0; asleep < 2; asleep++) {
        from_the_start();
        for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
        use_only((uint8_t)(1 << x / 2 | 1 << (x / 2 + 7) % 8));
        sim_worn[x] = (uint8_t)kind;
        for (int i = 0; i < 6; i++) if (st_set_shuffle(&s, !s.shuffle)) assert(!st_mount(&s, &FL));
        for (int i = 0; i < 20; i++) {
            if (asleep) forget();
            assert(!st_mount(&s, &FL) && is_list(&s, &L));
            refused += st_set_shuffle(&s, !s.shuffle) != ST_OK;                    // (a byte that stays 0 may be right by chance)
        }
        int tries = 1;
        for (; !deletes_everything(); tries++) assert(tries < 3 && "nothing can be deleted for ever");
        if (tries > most) most = tries;
        assert(s.next_id > top + 1000);
        finish_work(&s);
        for (int i = 0; i < 8; i++) if (st_set_shuffle(&s, !s.shuffle)) assert(!st_mount(&s, &FL));
        assert(s.bad == 1 << x / 2 && !s.count && !s.to_scrub);
        L.n = 0;
        uint32_t id = put(&s, 500);
        in_list(&L, id, 500);
        if (asleep) forget();
        assert(!st_mount(&s, &FL) && is_list(&s, &L) && only_these(&s));
    }
    printf("  six pairs out of use and one of the last two worn out: %d changes refused, the photos stay; deleting them all works, at most at attempt %d, and then all healthy pairs are in use\n", refused, most);
    assert(refused > 5 * 16 * 2 * 19);
}

// Everything is deleted while the pairs that hold the list take nothing. Then a new list can begin in pairs that had been out of use, and the old one stays whole beside it. Once this has been
// reported as done the old one must never count again, whichever sectors cannot be read one day. And when all of them work again it is done, at the second attempt at the latest. If only one pair
// is broken for good and keeps the old list, it has to work as well: nobody can prove a list with one pair
static long looks;
static void never_again(void)
{
    static uint8_t ring[ST_INDEX_BYTES];
    memcpy(ring, mem, sizeof ring);
    assert(!st_mount(&t, &FL) && !t.count);
    const uint8_t bad = t.bad;
    for (int k = 0; k < 256 + 20; k++) {
        const uint32_t some = (uint32_t)rand();
        if (k < 256 && (k & ~bad)) continue;                  // all pairs in use, and any of the others; or just any sectors
        for (int i = 0; i < ST_INDEX_SECTORS; i++) if (k < 256 ? (k | (uint8_t)~bad) >> i / 2 & 1 : some >> i & 1) memset(mem + i * ST_SECTOR, 0xFF, ST_SECTOR);
        const st_err_t e = st_mount(&t, &FL);
        assert((e == ST_ERR_LOST || (!e && !t.count)) && "the photos of before are back");
        memcpy(mem, ring, sizeof ring);
        looks++;
    }
}
static void part_behind(void)
{
    static const uint8_t USED[] = { 0xD0, 0x0B, 0xA4, 0x90, 0x03, /* and all of them: */ 0xFF };
    long done = 0, refused = 0, never = 0, cases = 0;
    for (unsigned u = 0; u < sizeof USED; u++) for (int turn = 0; turn < 4; turn++) {
        from_the_start();
        for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
        use_only(USED[u]);
        for (int k = 0; k < 8 + turn && turn < 3; k++) assert(!st_set_shuffle(&s, !s.shuffle));              // the newest record is in another pair each time, or in all of them
        assert(s.bad == (uint8_t)~USED[u] && L.n);
        keep();
        for (uint32_t set = 1; set < 1u << 16; set++) {
            int spared = 0, other = 0, kinds = 0, pairs = 0;  // all pairs in use, or all but one, each in one of its sectors or in both. With eight of them the same in all
            for (int p = 0; p < 8; p++) { const int two = set >> 2 * p & 3, in = USED[u] >> p & 1; other += !in && two; spared += in && !two; pairs += two != 0; if (two) kinds |= 1 << two; }
            if (other || spared > 1 || (USED[u] == 0xFF && (kinds & (kinds - 1)))) continue;
            for (int kind = 0; kind < 3; kind++) {
                back();
                heal();
                forget();
                assert(!st_mount(&s, &FL) && is_list(&s, &L));
                sim_bad.from = 0; sim_bad.to = ST_INDEX_BYTES; sim_bad.in = 1; sim_bad.times = 0; sim_bad.set = set;
                if (kind < 2) sim_bad.kind = kind ? BAD_SILENT : BAD_REFUSED;
                else for (int i = 0; i < ST_INDEX_SECTORS; i++) if (set >> i & 1) sim_worn[i] = WORN_DEAD;                // for good
                bool ok = false;
                for (int n = 0; n < 3 && !ok; n++) { ok = deletes_everything(); if (!ok) refused++; }
                cases++;
                if (ok) { done++; never_again(); }
                if (kind == 2) { assert((ok || pairs > 1) && "one pair is broken, and nothing can be deleted for ever"); never += !ok; continue; }
                sim_bad.kind = BAD_NOT;
                if (set % 2) forget();
                assert((deletes_everything() || deletes_everything()) && !s.count);
                never_again();
                assert(!st_mount(&s, &FL));
                work_off(&s);
                assert(st_settled(&s) && !s.count && !s.to_scrub);
                never_again();
            }
        }
        sim_bad.set = 0;
    }
    printf("  the pairs that hold the list take nothing while everything is deleted, %ld times: reported as done %ld times, as failed %ld times (%ld times for good, with dead sectors). "
           "Then %ld looks at it with some sectors hidden: never a photo of before\n", cases, done, refused, never, looks);
}

// A cell in an index sector loses its charge: what is written there can be read back, and some starts later one bit of it is wrong. Once in a while that can happen anywhere
static void part_drift(void)
{
    static const int AFTER[] = { 1, 2, 3, 6 };
    long most = 0, last = 0;
    int cured = 0, left_out = 0;
    for (int x = 0; x < 16; x++) for (int d = 0; d < 4; d++) {
        from_the_start();
        for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
        starts(1);
        while (s.index_sector / 2 != x / 2) assert(!st_set_shuffle(&s, !s.shuffle));       // it holds the newest record, and there is nothing else to do
        long n = 0;
        uint32_t was = erases[x];
        for (int i = 1, age = 1; i <= 100; i++, age++) {
            if (erases[x] != was) { was = erases[x]; age = 1; }
            if (age == AFTER[d]) damage(x, D_MIDDLE);
            n += starts(1);
            if (i == 50) last -= n;
        }
        last += n;
        if (n > most) most = n;
        left_out += s.bad == 1 << x / 2;
    }
    for (int x = 0; x < 16; x++) {
        from_the_start();
        for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
        for (int i = 0; i < 12; i++, cured++) { damage(x, D_MIDDLE); starts(3); for (int k = 0; k < 9; k++) assert(!st_set_shuffle(&s, !s.shuffle)); }
        assert(!s.bad);
    }
    for (int x = 0; x < 6; x++, cured++) {                    // nor has a pair lost anything that a filling had not got to when the power failed
        from_the_start();
        for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
        damage((s.index_sector + 4) % 16, D_ZERO);
        assert(!st_mount(&s, &FL) && s.fill);
        int first = (s.index_sector / 2 + 1) % 8;
        budget = 3 * 4096;
        assert(st_settle(&s) && dead);
        budget = -1; dead = false;
        forget();
        starts(1);
        damage(2 * ((first + 2 + x) % 8), D_ZERO);
        starts(1);
        assert(!s.bad);
    }
    printf("  each index sector with a cell that loses its charge after 1 to 6 starts: 100 starts erase %ld sectors at most, %ld of all these in the second half; %d of 64 times its pair was left out. "
           "%d times such a loss that does not come again at once: no pair is left out\n", most, last, left_out, cured);
    assert(most <= 32 && !last && left_out == 64);
    // in all pairs at once: half of them stay in use, so that others can still be left out that take no records at all
    from_the_start();
    for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
    for (int i = 0; i < 20; i++) { for (int p = 0; p < 8; p++) damage(2 * p + p % 2, D_MIDDLE); starts(1); }
    int out = out_of_use(), errors = 0;
    sim_worn[s.index_sector] = WORN_ERASE;
    for (int i = 0; i < 20; i++) if (st_set_shuffle(&s, !s.shuffle)) { errors++; assert(!st_mount(&s, &FL) && is_list(&s, &L)); }
    printf("  such a cell in every pair: %d pairs are left out. Then a sector of another one takes no records any more: %d errors, %d pairs are left out, and 20 changes later the list is whole\n", out, errors, out_of_use());
    assert(out == 4 && errors <= 2 && out_of_use() == 5 && is_list(&s, &L));
}

// ---- one thing after the other ----
// One sector of any pair is damaged as a whole. The frame starts, and has time for its work. Later the other sector of that pair goes, too. When the ring has come round to
// it, some changes later, the frame must not believe that the newest list is lost
static void part_aged(void)
{
    static const uint8_t HOW[] = { D_MIDDLE, D_FRONT, D_BACK, D_BITS, D_ZERO, D_BLANK, D_NOISE };
    enum { KINDS = sizeof HOW };
    long runs = 0;
    from_the_start();
    for (int k = 0; k < 21; k++) {
        assert(!step(&s, k, &L));
        if (k % 5) continue;
        keep();
        for (int x = 0; x < 16; x++) for (int d = 0; d < KINDS * KINDS; d++) {
            back();
            damage(x, HOW[d % KINDS]);
            assert(!st_mount(&t, &FL) && is_list(&t, &L));
            work_off(&t);
            damage(x ^ 1, HOW[d / KINDS]);
            for (int i = 0; i < 10; i++) { assert(!st_mount(&t, &FL) && "the newest list is there twice" && is_list(&t, &L)); assert(!st_set_shuffle(&t, !t.shuffle)); }
            runs++;
        }
        // The same if the first one is not damaged but was cut off: the second copy of a record. The first copy is damaged later
        A = B = L;
        find_points(k + 1);
        if (PLAN[k + 1].op != ADD) apply(k + 1, &B, 0);
        uint32_t made; { back(); assert(!st_mount(&t, &FL)); made = t.next_id; }
        for (int i = 0; i < n_points; i += 3) {
            cut_step(k + 1, points[i]);
            assert(before_or_after(&t, k + 1, made));
            list_t now = is_list(&t, &A) ? A : B;
            work_off(&t);
            damage((t.index_sector & ~1) + i % 2, HOW[i % KINDS]);
            for (int j = 0; j < 10; j++) { assert(!st_mount(&t, &FL) && is_list(&t, &now)); if (j % 3 == 0) work_off(&t); assert(!st_set_shuffle(&t, !t.shuffle)); }
            runs++;
        }
        back();
        assert(!st_mount(&s, &FL));
    }
    printf("  one sector of a pair damaged or cut off, a start, then the other one: %ld times, and the ring has come round to them. Nobody has noticed\n", runs);
}

// ---- a change that has failed ----
// While it was written, one of its records could not be read back: one bit is read wrong for a while. The change is reported as failed, the list is asked for. When the bit is
// read right again, that record is a valid one, with the highest number. It must not come to life then
static void part_late(void)
{
    static const uint16_t WHERE[] = { 1, 5, 1000, 3000, 4033, 4041 };
    long failed = 0, runs = 0, after = 0;
    from_the_start();
    for (int k = 0; k < STEPS; k++) {
        keep();
        A = B = L;
        for (int c = 0; c < 2 * 6 * 2 && PLAN[k].op != SCRUB; c++) {
            back();
            forget();
            assert(!st_mount(&t, &FL));
            uint32_t made = t.next_id;
            int first = k ? (t.index_sector / 2 + 1) % 8 * 2 : 0;
            sim_fault[0] = (sim_fault_t){ .at = (uint32_t)(first + c % 2) * ST_SECTOR + WHERE[c / 2 % 6], .n = 1, .bits = c < 12 ? 1 : 0, .times = -1 };
            list_t l = L;
            B = L;
            if (PLAN[k].op != ADD) apply(k, &B, 0);
            st_err_t e = step(&t, k, &l);
            runs++;
            if (e) {
                failed++;
                assert(e == ST_ERR_FLASH && t.suspect);
                // like store_settle(): what is said after that holds
                for (int i = 0; t.suspect || !st_settled(&t); i++) { assert(i < 3); if (t.suspect) assert(!st_mount(&t, &FL)); st_settle(&t); }
                assert(before_or_after(&t, k, made));
                l = is_list(&t, &A) ? A : B;
                after += l.n != A.n;
            }
            heal();
            for (int i = 0; i < 4; i++) { assert(!st_mount(&t, &FL) && is_list(&t, &l) && "a change that had failed has come to life"); work_off(&t); assert(is_list(&t, &l) && only_these(&t)); }
        }
        back();
        forget();
        assert(!st_mount(&s, &FL) && !step(&s, k, &L));
    }
    printf("  %ld changes whose record could not be read back in one place, %ld of them reported as failed: afterwards the list says what it had said then (%ld times the change had been made all the same)\n", runs, failed, after);
    assert(failed > 300);
}

// ---- the next pair cannot be read ----
// The newest list is there twice, but for a while neither sector of the pair that is next can show that nothing newer has been in it: from the beginning, or one of them
// since a record did not get in there. If the next record took away what they hold and did not get in either, the list would count as lost, also when both can be read again
static void part_proof(void)
{
    long runs = 0, refused = 0, out = 0;
    from_the_start();
    for (int k = 0; k < STEPS; k++) {
        keep();
        A = B = L;
        for (int c = 0; k && c < 3 * 3 * 3 * 2 && PLAN[k].op != SCRUB; c++) {
            int how = c % 3, one = c / 3 % 3, two = c / 9 % 3, both = c / 27;
            back();
            forget();
            assert(!st_mount(&t, &FL));
            uint32_t made = t.next_id, first = (uint32_t)(t.index_sector / 2 + 1) % 8 * 2;
            sim_fault_t wrong[3] = { { .at = 1000, .n = 1, .bits = 4, .times = -1 }, { .at = 0, .n = ST_SECTOR, .times = -1 }, { .at = 0, .n = ST_SECTOR, .error = true, .times = -1 } };
            wrong[one].at += (first + (how == 2)) * ST_SECTOR;
            sim_fault[0] = wrong[one];
            wrong[one].at %= ST_SECTOR;
            list_t l = L;
            B = L;
            if (PLAN[k].op != ADD) apply(k, &B, 0);
            if (how) {                                        // first a change that does not get in
                if (step(&t, k, &l)) { refused++; assert(t.suspect && !st_mount(&t, &FL) && before_or_after(&t, k, made)); }
                l = is_list(&t, &A) ? A : B;
                if ((uint32_t)(t.index_sector / 2 + 1) % 8 * 2 != first) continue;          // it did
            }
            wrong[two].at += (first + (how != 2)) * ST_SECTOR;
            sim_fault[1] = wrong[two];
            for (int i = 0; i <= both; i++) if (st_set_shuffle(&t, !t.shuffle)) { assert(t.suspect); if (st_mount(&t, &FL)) break; }
            out += t.ready && t.bad;
            heal();
            runs++;
            assert(!st_mount(&t, &FL) && is_list(&t, &l) && "the list was whole, and it is lost");
            work_off(&t);
            assert(!st_mount(&t, &FL) && is_list(&t, &l) && only_these(&t));
        }
        back();
        forget();
        assert(!st_mount(&s, &FL) && !step(&s, k, &L));
    }
    printf("  neither sector of the next pair can be read for a while, a change, then both can: %ld times, %ld of them after a change that did not get in there. The list is whole; %ld times the pair was left out\n", runs, refused, out);
    assert(runs > 500 && refused > 100 && out > 100);
}

// The same when six pairs are out of use, so that these two are all there is, one of the four sectors has been damaged for good, and for a while the pair with that one cannot be read at all. Of
// two both have to speak: a record that takes away what the good sector there holds, and does not get in, leaves the list in the other pair only, and that proves nothing. It is there twice,
// whole, and would count as lost for good
static void part_last_two(void)
{
    static const uint8_t KIND[] = { BAD_BLANK, BAD_ZERO, BAD_ERROR, BAD_NOISE };
    long runs = 0, refused = 0;
    for (int set = 0; set < 16; set++) {
        const int one = set % 8, two = (one + 1 + 2 * (set / 8)) % 8;
        from_the_start();
        for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
        use_only((uint8_t)(1 << one | 1 << two));
        keep();
        for (int c = 0; c < 4 * 3 * 4 * 2; c++) {
            const int hurt = c % 4, how = c / 4 % 3, kind = c / 12 % 4, change = c / 48;
            back();
            forget();
            assert(!st_mount(&s, &FL) && is_list(&s, &L));
            const int newest = s.index_sector / 2, p = hurt / 2 ? newest : one + two - newest, x = 2 * p + hurt % 2;
            if (how == 1) bit((uint32_t)x * ST_SECTOR + 500);
            if (how == 2) memset(mem + x * ST_SECTOR, 0xFF, ST_SECTOR);              // (0: nothing is damaged)
            assert(!st_mount(&s, &FL) && is_list(&s, &L));
            sim_bad.kind = KIND[kind]; sim_bad.from = 0; sim_bad.to = ST_INDEX_BYTES; sim_bad.in = 1; sim_bad.times = 0; sim_bad.set = 3u << 2 * p;
            for (int i = 0; i < 3 && s.ready; i++) {
                refused += (change ? st_set_shuffle(&s, !s.shuffle) : st_settle(&s)) != ST_OK;
                if (s.suspect && st_mount(&s, &FL)) break;
            }
            heal();
            runs++;
            if (set % 2) forget();
            assert(!st_mount(&s, &FL) && is_list(&s, &L) && "the list was there twice, and it is lost");
            for (int i = 0; i < 3; i++) assert(!st_set_shuffle(&s, !s.shuffle) && !st_mount(&s, &FL) && is_list(&s, &L));
            work_off(&s);
            assert(only_these(&s) && __builtin_popcount(s.bad) == 6);
        }
    }
    sim_bad.set = 0;
    printf("  the same %ld times when only two pairs are in use: %ld times nothing could be written, and the list is whole\n", runs, refused);
    assert(refused > runs / 2);
}

// Only one pair is in trouble. A change got into one of its sectors. In the other one the erasing was not complete, and nobody said so: there is the beginning of the new record, and the end of the
// old one. When the frame starts again, for a while the good sector cannot be read, nor that beginning. So the pair shows its older number, and the list of before counts. But what is damaged may say
// something else at the next start: if the frame begins with this pair now, and the power fails there, the list is whole, twice, in the pair before, and nothing proves it any more
static void half_a_pair(int x, int kind)
{
    static const uint8_t KIND[] = { BAD_BLANK, BAD_ZERO, BAD_ERROR, BAD_NOISE };
    back();
    forget();
    sim_bad.kind = KIND[kind]; sim_bad.from = 0; sim_bad.to = ST_INDEX_BYTES; sim_bad.in = 1; sim_bad.times = 0; sim_bad.set = 1u << x;
    sim_fault[0] = (sim_fault_t){ .at = (uint32_t)(x ^ 1) * ST_SECTOR + 5, .n = 1, .bits = 4, .times = -1 };
    assert(!st_mount(&t, &FL) && is_list(&t, &L) && !st_settled(&t));
}
static void part_half(void)
{
    long runs = 0;
    from_the_start();
    for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
    for (int c = 0; c < 4 * 8; c++) {                         // four times round the ring
        const int x = (s.index_sector / 2 + 1) % 8 * 2 + c / 8 % 2, kind = (c + c / 8) % 4;
        uint8_t was[ST_SECTOR];
        memcpy(was, mem + (x ^ 1) * ST_SECTOR, ST_SECTOR);
        assert(!st_set_shuffle(&s, !s.shuffle));
        memcpy(mem + (x ^ 1) * ST_SECTOR + 256, was + 256, ST_SECTOR - 256);
        keep();
        half_a_pair(x, kind);
        sim_spent = sim_marks = 0;
        st_settle(&t);
        const int n = sim_marks;
        static long mark[257];
        memcpy(mark, sim_mark, sizeof sim_mark);
        mark[n] = sim_spent;
        for (int i = c / 16; i < 2 * n; i += 2) {             // the beginning or the middle of every access
            half_a_pair(x, kind);
            sim_erased = rand() % 101;
            budget = i % 2 ? (mark[i / 2] + mark[i / 2 + 1]) / 2 : mark[i / 2];
            st_settle(&t);
            heal();
            forget();
            runs++;
            assert(!st_mount(&t, &FL) && is_list(&t, &L) && "the list was there twice, and it is lost");
            work_off(&t);
            assert(!st_mount(&t, &FL) && is_list(&t, &L) && only_these(&t));
        }
        back();
        heal();
        assert(!st_mount(&s, &FL) && is_list(&s, &L));
        work_off(&s);
    }
    sim_bad.set = 0;
    printf("  half a pair shows an older number, as long as the other half cannot be read: %ld power cuts while the next record is written, and the list is whole\n", runs);
    assert(runs > 2000);
}

// Nothing at all of the old list can be read when its owner gives it up, so nobody knows its number. While the new one is being written the memory answers again. But not one of the last pairs of the
// old list: that takes nothing either, and is left out. Some day it can be read again, and then the old list must not be the newer one. The deleted photos would be back, and what has been sent since
// would be gone. Then the same happens to that new list, and to the one after it. These have numbers that nobody can foresee: only the settings know them
static void part_unseen(void)
{
    static const uint8_t KIND[] = { BAD_BLANK, BAD_ZERO, BAD_ERROR };
    long runs = 0, blind[3] = { 0 };
    from_the_start();
    for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
    for (int c = 0; c < 24; c++) {
        do assert(!st_set_shuffle(&s, !s.shuffle)); while (s.index_sector / 2 != c % 8);
        keep();
        for (int n = 1; n < 120; n += 1 + n / 60) {           // so many times nothing can be read
            back();
            t = s;
            FL.at_least = list_from = 0;                      // the settings are still those of version 1.4
            for (int again = 0; again < 3; again++) {
                const uint32_t old = t.index_seq, known = list_from;
                const int pair = 2 * ((t.index_sector / 2 + 8 - c / 8) % 8);               // the newest one, or one of the two before it
                heal();
                forget();
                sim_bad.kind = KIND[c % 3]; sim_bad.from = 0; sim_bad.to = ST_INDEX_BYTES; sim_bad.in = 1; sim_bad.times = again ? 1 + rand() % 119 : n; sim_bad.set = 0;
                sim_fault[0] = (sim_fault_t){ .at = (uint32_t)pair * ST_SECTOR, .n = 2 * ST_SECTOR, .times = -1, .error = true };
                sim_worn[pair] = sim_worn[pair + 1] = WORN_DEAD;
                runs++;
                if (st_start_over(&t, &FL)) break;            // nobody has said that it was done
                uint32_t id;
                st_meta_t m = meta(77 + (uint32_t)again);
                remember(&t, true);
                blind[again] += sim_bad.kind == BAD_NOT && t.index_seq - known > 16000000;
                assert(!t.count && t.bad == 1 << pair / 2 && !st_add(&t, &m, frame(77 + (uint32_t)again), &id));
                heal();
                forget();
                assert(!st_mount(&t, &FL) && t.count == 1 && st_id_at(&t, 0) == id && "the old list is back");
                work_off(&t);
                assert(!st_mount(&t, &FL) && t.count == 1 && !an_older_list(old + 1));
            }
        }
        back();
        heal();
        forget();
        FL.at_least = list_from = 0;
        assert(!st_mount(&s, &FL) && is_list(&s, &L));
    }
    printf("  \"delete all\" while nothing of the old list can be read, and one of its newest pairs takes nothing: %ld times. Without knowing its number: %ld times, then %ld times on the same frame for the second time, and %ld times "
           "for the third. It never counts again\n", runs, blind[0], blind[1], blind[2]);
    assert(blind[0] > 100 && blind[1] > 100 && blind[2] > 100);
}

// The only pairs that the list is in can be neither read nor written while everything is deleted. The new one gets into the others, which had been out of use, and nobody can see that the old one is still whole: so this is
// reported as done. One day the old pairs can be read again, and at some start the new ones cannot. No ring can know then that there has been something newer. The settings can. Nor may the old ones be in the way of the
// new list then, if they still take nothing. The same with a list that is still in the format of version 1.2
static void part_hidden(void)
{
    static const uint8_t USED[] = { 1 << 7 | 1 << 6 | 1 << 4, 1 << 3 | 1 << 1 | 1, 1 << 7 | 1 << 5 | 1 << 2, 1 << 7 | 1 << 4, 1 << 1 | 1, 1 << 6 | 1 << 5 }, KIND[] = { BAD_BLANK, BAD_ZERO, BAD_ERROR, BAD_NOISE };      // the pairs in use, one bit each
    long done = 0;
    looks = 0;
    for (unsigned c = 0; c < 2 * sizeof USED * 64; c++) {
        const uint8_t used = USED[c / 64 % sizeof USED];
        const bool for_good = c % 2, old = c / 64 >= sizeof USED;                                              // they take nothing any more, also when they can be read again
        if (old) { old_frame(3, 20 + c / 8 % 4, true); assert(!st_mount(&s, &FL) && !remember(&s, false)); }  // the newest record is in another pair each time
        else {
            from_the_start();
            for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
            use_only(used);
            for (unsigned k = 0; k < c / 8 % 4; k++) assert(!st_set_shuffle(&s, !s.shuffle));
            assert(s.bad == (uint8_t)~used && remember(&s, false));
        }
        forget();
        sim_bad.kind = KIND[c / 2 % 4]; sim_bad.from = 0; sim_bad.to = ST_INDEX_BYTES; sim_bad.in = 1; sim_bad.times = 0; sim_bad.set = 0;
        for (int i = 0; i < ST_INDEX_SECTORS; i++) if (used >> i / 2 & 1) { sim_bad.set |= 1u << i; sim_worn[i] = WORN_DEAD; }
        if (c / 32 % 2) st_mount(&s, &FL);                    // it starts like that. Or it was awake already when that began
        bool ok = false;
        for (int n = 0; n < 8 && !ok; n++) ok = deletes_everything();
        assert(ok && !s.count && "nothing can be deleted for ever");
        assert(remember(&s, true));
        done++;
        sim_bad.kind = BAD_NOT;
        if (!for_good) memset(sim_worn, 0, sizeof sim_worn);
        never_again();
        // And the new one goes on, whatever the old pairs show
        forget();
        for (int i = 0; i < 12; i++) if (!st_mount(&s, &FL) && !st_settle(&s)) break;
        uint32_t id;
        st_meta_t m = meta(500);
        assert(s.ready && !s.suspect && st_settled(&s) && !s.count && "the new list does not work any more");
        assert(!st_add(&s, &m, frame(500), &id));
        work_off(&s);
        forget();
        assert(!st_mount(&s, &FL) && s.count == 1 && st_id_at(&s, 0) == id && st_settled(&s));
    }
    printf("  the only pairs of the list can be neither read nor written while everything is deleted, %ld times. Later they can be read again: %ld looks at it with some sectors hidden, never a photo of before\n", done, looks);
}

// The settings are told the number of a list once, and then never again as long as it lasts, whatever is changed and however often the power fails: not before the list is complete in the present format. After "delete all" they
// are told the next one, also if the power has failed before that. Then nobody has been told that it is done, but the frame has no photos when it starts again, and that looks the same. So from then on none of them may come back,
// whatever can still be read in the place of any pair
static void part_noted(void)
{
    static const char *FROM[] = { "a new frame", "a frame with version 1.2", "a list from version 1.4 that has been emptied some times" };
    for (int from = 0; from < 3; from++) {
        long changes = 0, cuts = 0;
        if (from == 1) old_frame(3, 20, true); else from_the_start();
        if (from == 2) for (int i = 0; i < 5; i++) assert(!st_clear(&s));
        L.n = 0;
        assert(!st_mount(&s, &FL));
        if (from == 1) { L = A; assert(!st_settled(&s) && !remember(&s, false)); assert(!st_settle(&s)); }
        assert(remember(&s, false) && list_from == s.index_seq && !remember(&s, false));
        for (int i = 0; i < 300; i++) {
            const uint32_t seed = 600 + (uint32_t)i;
            if (L.n < 3 || (i % 3 == 0 && L.n < SLOTS - 1)) { const uint32_t id = put(&s, seed); in_list(&L, id, seed); }
            else if (i % 3 == 1) { assert(!st_delete(&s, L.id[0])); out_of_list(&L, 0); }
            else { assert(!st_draw_begin(&s, L.id[i % L.n], HOW_SHOW)); if (s.count) assert(!st_draw_end(&s, i % 4)); }
            changes++;
            assert(!remember(&s, false));
            if (i % 5) continue;
            budget = rand() % 9000;                           // a change that alters nothing in the list of photos, and the power fails in the middle of it, or shortly after
            st_set_shuffle(&s, !s.shuffle);
            budget = -1; dead = false;
            cuts++;
            forget();
            assert(!st_mount(&s, &FL) && is_list(&s, &L) && !remember(&s, false));
            assert(!st_settle(&s) && !remember(&s, false));
        }
        assert(is_list(&s, &L));
        printf("  %s: once it is settled the settings are told where the list begins. Then %ld changes and %ld power cuts, and there is nothing more to tell\n", FROM[from], changes, cuts);
    }
    static const char *WAY[] = { "\"delete all\"", "\"delete all\" of a lost list" };
    for (int way = 0; way < 2; way++) {
        long runs = 0, there = 0, none = 0, mixed = 0;
        static long mark[257];
        from_the_start();
        for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
        assert(remember(&s, false));
        const uint32_t known = list_from;
        keep();                                               // the old list, as it was
        const int newest = s.index_sector & ~1;
        for (int i = -1, n = 0; i < 8 * n || i < 0; i++) {    // first without a cut, to see where the accesses begin. Then at the beginning of each, and at seven places in it
            back();
            FL.at_least = list_from = known;
            forget();
            if (way) memset(mem + newest * ST_SECTOR, 0, 2 * ST_SECTOR);
            assert(st_mount(&t, &FL) == (way ? ST_ERR_LOST : ST_OK));
            sim_spent = sim_marks = 0;
            if (i >= 0) { sim_erased = rand() % 101; budget = mark[i / 8] + (mark[i / 8 + 1] - mark[i / 8]) * (i % 8) / 8; }
            const st_err_t e = way ? st_start_over(&t, &FL) : st_clear(&t);
            assert(i >= 0 ? e || !dead : !e);
            if (i < 0) { n = sim_marks; memcpy(mark, sim_mark, sizeof sim_mark); mark[n] = sim_spent; }
            budget = -1; dead = false;
            forget();                                         // and the settings know nothing of it yet
            runs++;
            const st_err_t now = st_mount(&t, &FL);
            if (now) { assert(way && now == ST_ERR_LOST); none++; continue; }            // it is as lost as before
            if (t.count) { assert(!way && is_list(&t, &L) && !st_settle(&t) && !remember(&t, false)); there++; continue; }        // nothing has happened
            assert(!st_settle(&t) && remember(&t, false) && "nobody has noticed that everything was deleted");
            memcpy(snap2, mem, SIZE);
            for (int k = 0; k < 40; k++) {
                const uint32_t old = k ? (uint32_t)rand() : 0xFFFF, gone = k ? (uint32_t)rand() & (uint32_t)rand() : 0;
                for (int x = 0; x < ST_INDEX_SECTORS; x++) {
                    if (old >> x & 1) memcpy(mem + x * ST_SECTOR, snap + x * ST_SECTOR, ST_SECTOR);
                    if (gone >> x & 1) memset(mem + x * ST_SECTOR, 0xFF, ST_SECTOR);
                }
                const st_err_t what = st_mount(&t, &FL);
                assert((what == ST_ERR_LOST || (!what && !t.count)) && "the photos of before are back");
                memcpy(mem, snap2, SIZE);
                mixed++;
            }
        }
        printf("  %s, and the power fails: %ld cuts. %ld times nothing has happened, %ld times the list is as lost as before. Otherwise the settings are told at the next start, and after that %ld mixtures of the old list and the new one "
               "bring no photo back\n", WAY[way], runs - 1, there, none, mixed);
        assert(runs > (way ? 250 : 30) && mixed > 500);
    }
}

// Not even somebody who deletes everything again and again comes to the end of the numbers: behind the last one no list would ever count again. First nothing of the list before can ever be seen, and in the upper half the list is
// always there
static void part_numbers(void)
{
    long far = 0;
    from_the_start();
    for (int i = 0; i < 400; i++) {
        const uint32_t before = list_from;
        memset(mem, 0xFF, ST_INDEX_BYTES);
        forget();
        assert(!st_start_over(&t, &FL) && t.index_seq > before && remember(&t, true));
        far += t.index_seq - before > 16000000;
        assert(!st_mount(&t, &FL) && !t.count && st_settled(&t));
    }
    const uint32_t reached = list_from;
    assert(far > 60 && reached > UINT32_MAX / 2);
    FL.at_least = list_from = UINT32_MAX - 100000000;
    assert(!st_start_over(&t, &FL));
    for (int i = 0; i < 400; i++) {
        const uint32_t before = list_from;
        assert(remember(&t, true) && list_from > before);
        if (i % 3 == 0) forget();
        assert(!st_mount(&t, &FL) && !t.count && !st_clear(&t));
    }
    printf("  a list that nobody can see is deleted 400 times on the same frame: %ld of the new ones begin far above it, and the last one has the number %u. Near the end of the numbers a list is emptied 400 times, "
           "and the last one has %u\n", far, reached, t.index_seq);
    FL.at_least = list_from = 0;
}

// Random: up to four times on the same frame its owner gives up a list that cannot be read, or not well, and each pair has a trouble of its own that ends when it likes, or lasts until long after. In between all is well, people send photos
// and change things, the power fails, and now and then somebody starts over with the settings. Whatever has been reported as done: afterwards there is a list, it is the new one, and no photo of before comes back, whichever
// sectors cannot be read at some start
static void part_again(int from, int to)
{
    long asked = 0, done = 0, later = 0, sent = 0, hides = 0, lost = 0, second = 0, forgot = 0;
    for (int seed = from; seed < to; seed++) {
        from_the_start();
        srand((unsigned)seed + 1);
        for (int k = 0; k < 11; k++) assert(!step(&s, k, &L));
        if (rand() % 3 == 0) use_only((uint8_t)(rand() | 1 << rand() % 4 | 16 << rand() % 4));
        if (rand() % 4) remember(&s, false);                  // otherwise the settings are still those of version 1.4
        for (int round = 0, before = 0; round < 1 + seed % 4; round++) {
            for (int i = rand() % 20; i > 0; i--) assert(!st_set_shuffle(&s, !s.shuffle));
            if (round && rand() % 8 == 0) { list_from = FL.at_least = 0; assert(remember(&s, false)); forgot++; }
            const int stuck = rand() % 8, other = rand() % 3 ? stuck : rand() % 8, all = rand() % 2 ? 0 : 1 + rand() % 200;
            if (rand() % 6) forget();
            for (int p = 0; p < 8; p++) {
                const bool bad = p == stuck || p == other;
                sim_fault[p] = (sim_fault_t){ .at = 2 * (uint32_t)p * ST_SECTOR, .n = 2 * ST_SECTOR, .times = bad ? -1 : rand() % 5 ? rand() % 60 : 0, .error = rand() % 3 };
                if (bad || rand() % 12 == 0) for (int x = 0; x < 2; x++) if (rand() % 6) sim_worn[2 * p + x] = (uint8_t)(rand() % 3 ? WORN_DEAD : 1 + rand() % (WORN_KINDS - 1));
            }
            if (all) { sim_bad.kind = (uint8_t)(BAD_BLANK + rand() % 3); sim_bad.from = 0; sim_bad.to = ST_INDEX_BYTES; sim_bad.in = 1; sim_bad.times = all; sim_bad.set = 0; }
            if (rand() % 4) st_mount(&s, &FL);                // it starts like that. Or it was awake already when that began
            bool ok = false;
            for (int n = 0; n < 4 && !ok; n++) { ok = deletes_everything(); asked++; }
            const bool cut = rand() % 6 == 0;                 // the power fails before the settings know it
            uint32_t id = 0;
            if (ok) { assert(!s.count); done++; second += before++ > 0; }
            if (ok && !cut) remember(&s, true);
            if (ok && !cut && rand() % 2) { st_meta_t m = meta(900); if (st_add(&s, &m, frame(900), &id)) id = 0; else sent++; }
            // all is well again
            heal();
            forget();
            for (int i = 0; i < 12; i++) if (!st_mount(&s, &FL) && !st_settle(&s)) break;
            assert((!ok || (s.ready && !s.suspect && st_settled(&s))) && "there is no list any more");
            if (!s.ready || s.suspect || !st_settled(&s)) { lost++; assert(!st_start_over(&s, &FL)); remember(&s, true); }                    // it was not done, and is now
            if (!ok) { while (s.count) assert(!st_delete(&s, st_id_at(&s, 0))); }
            else {
                const bool sees = s.count == 1 && id && st_id_at(&s, 0) == id;
                assert((sees || !s.count) && "the photos of before are back");
                assert((sees || !id) && "a photo that was sent since is gone");
                if (cut) { later++; assert(remember(&s, false) || list_from == s.index_seq); }
            }
            // whichever sectors cannot be read at some start
            memcpy(snap2, mem, SIZE);
            for (int k = 0; k < 6; k++) {
                const uint32_t some = k % 2 ? (uint32_t)rand() : (uint32_t)rand() | (uint32_t)rand();
                for (int x = 0; x < ST_INDEX_SECTORS; x++) if (some >> x & 1) memset(mem + x * ST_SECTOR, rand() % 2 ? 0 : 0xFF, ST_SECTOR);
                const st_err_t e = st_mount(&t, &FL);
                assert((e == ST_ERR_LOST || (!e && t.count <= 1 && (!t.count || st_id_at(&t, 0) == id))) && "the photos of before are back");
                memcpy(mem, snap2, SIZE);
                hides++;
            }
            L.n = 0;
            if (s.count) in_list(&L, id, 900);
            while (L.n < 3) { const uint32_t seen = 1000 + (uint32_t)L.n + 10 * (uint32_t)round; in_list(&L, put(&s, seen), seen); }
            if (rand() % 2) work_off(&s);
            assert(!st_mount(&s, &FL) && is_list(&s, &L));
            if (!st_settled(&s)) assert(!st_settle(&s));
        }
    }
    printf("  lives %d to %d: %ld times \"delete all\" is asked for, %ld times it is reported as done, %ld of these for the second time or later on the same frame; %ld times the settings hear of it only at the next start, %ld times "
           "they have forgotten everything. %ld photos sent since are there, %ld times it has to be asked for once more when all is well, and in %ld looks with some sectors hidden no photo of before is back\n",
           from, to - 1, asked, done, second, later, forgot, sent, lost, hides);
}

// After the update from version 1.2 all pairs get their first record of the present format. The old list had n records, so there may be places that have never been written: they prove that nothing newer has
// been there, but only as long as none of the old records is missing. One pair is worn out for writing, and hard to read: now one of its sectors shows nothing, now the other one, now both. Whatever
// it shows, it must not lose both by our own doing: the list is in all the others then, and lost all the same
static void part_unwritten(void)
{
    static const uint32_t RECORDS[] = { 1, 2, 5, 8, 12, 14, 15, 16, 17 };
    long tries = 0, waits = 0;
    for (unsigned r = 0; r < sizeof RECORDS / sizeof RECORDS[0]; r++) for (int q = 0; q < 8 && 2 * q < (int)RECORDS[r]; q++) for (int looks = 0; looks < 16; looks++) {
        old_frame(3, RECORDS[r], true);
        forget();
        sim_worn[2 * q] = sim_worn[2 * q + 1] = WORN_WRITE;
        for (int k = 0; k < 5; k++) {                         // which of the two cannot be read at the first and at the second try. After that it goes better
            assert(!st_mount(&t, &FL) && is_list(&t, &L) && "the list is in all the others, and lost");
            const int now = looks >> 2 * k & 3;
            for (int i = 0; i < 2; i++) if (now >> i & 1) sim_fault[i] = (sim_fault_t){ .at = (uint32_t)(2 * q + i) * ST_SECTOR, .n = ST_SECTOR, .times = -1, .error = true };
            const st_err_t e = st_settle(&t);
            memset(sim_fault, 0, sizeof sim_fault);
            tries++;
            waits += e != ST_OK;
        }
        assert(!st_mount(&t, &FL) && is_list(&t, &L) && st_settled(&t) && t.bad == 1 << q);
        work_off(&t);
        assert(!st_mount(&t, &FL) && is_list(&t, &L));
    }
    printf("  the first records after version 1.2, and one pair takes none and shows nothing now and then: %ld tries, %ld in vain. The list is there, and the pair is left out in the end\n", tries, waits);
}

// ---- the place of a deleted photo cannot be erased ----
// One of its eight sectors is worn out. Nothing of the photo may stay that can be got rid of, in the other sectors nothing at all; and it is not tried for ever
static void part_left(void)
{
    for (int kind = WORN_ERASE; kind < WORN_KINDS; kind++) {
        long tries = 0;
        for (int bad = 0; bad < 8; bad++) for (int how = 0; how < 3; how++) {
            from_the_start();
            for (uint32_t i = 1; i <= 4; i++) { st_meta_t m = meta(i); uint32_t id; assert(!st_add(&s, &m, frame(i), &id)); if (i != 2 && how < 2) in_list(&L, id, i); }
            int slot = find(2), x = 16 + 8 * slot + bad;
            sim_worn[x] = (uint8_t)kind;
            st_err_t e = how < 2 ? st_delete(&s, 2) : st_clear(&s);       // on its own; the same with a sleep after every step; or with all others
            bool fails = kind != WORN_WRITE;
            assert(how == 2 ? !e : e == (fails ? ST_ERR_FLASH : ST_OK));
            for (int n = 0; ; n++) {
                assert(n < 40 && "it never ends");
                if (how == 1 || !st_has_work(&s)) { assert(!st_mount(&s, &FL)); if (!st_has_work(&s)) break; }
                assert(!st_scrub_step(&s));
            }
            assert(!st_mount(&s, &FL) && is_list(&s, &L) && !st_has_work(&s));
            assert(s.state[slot] == (fails ? SL_QUARANTINE : SL_BLANK) && s.damaged == fails);
            for (int i = 0; i < 8; i++) {
                const uint8_t *p = mem + (16 + 8 * slot + i) * ST_SECTOR;
                bool blank = true, zero = true;
                for (int o = 0; o < ST_SECTOR; o++) { blank &= p[o] == 0xFF; zero &= !p[o]; }
                assert(blank || (fails && i == bad && (zero || kind == WORN_DEAD)));
            }
            assert((kind == WORN_DEAD || !traces(2)));
            // left alone from now on, whatever happens: not one more erasing, and no photo is put there
            uint32_t was = erases[x];
            long calls = erase_calls;
            for (int i = 0; i < 5; i++) { assert(!st_mount(&s, &FL)); while (st_has_work(&s)) assert(!st_scrub_step(&s)); }
            assert(erase_calls == calls);
            for (uint32_t i = 5; s.count < SLOTS - 1; i++) { st_meta_t m = meta(i); uint32_t id; assert(!st_add(&s, &m, frame(i), &id)); in_list(&L, id, i); }
            assert(is_list(&s, &L) && erases[x] <= was + !fails);
            if (fails) { st_meta_t m = meta(1); assert(!st_free(&s) && st_add(&s, &m, frame(1), NULL) == ST_ERR_FULL); }
            // "delete everything" gives it another chance
            assert(!st_clear(&s) && !st_mount(&s, &FL) && !s.count && s.to_scrub >= SLOTS - 1);
            memset(sim_worn, 0, sizeof sim_worn);
            work_off(&s);
            assert(only_these(&s) && !s.to_scrub && !st_foreign(&s) && st_free(&s) == SLOTS && slot_blank(slot));
            tries++;
        }
        printf("  one sector of a deleted photo %s: %ld times, nothing of the photo is left%s, and its place is left alone in the end\n", HOW[kind], tries, kind == WORN_DEAD ? " but this" : "");
    }
}

// ---- whose fault it is ----
// For some starts the whole memory of the pictures takes nothing, or cannot be read. That says nothing about the single places: none is given up, the frame does not call itself full, and as soon
// as it works again everything can be used, and nothing is left of what was deleted. (One place that is worn out is another matter: see part_left)
static void part_blame(void)
{
    static const struct { const char *what; uint8_t kind; int in; } HOW_BAD[] = {
        { "every erasing and writing is refused", BAD_REFUSED, 1 }, { "nothing is erased or written, and nobody is told", BAD_SILENT, 1 }, { "reading reports errors", BAD_ERROR, 1 },
        { "it reads as zeros", BAD_ZERO, 1 }, { "every reading has wrong bits", BAD_NOISE, 1 }, { "every second erasing or writing is refused", BAD_REFUSED, 2 }, { "every tenth reading has a wrong bit", BAD_BIT, 10 } };
    for (unsigned h = 0; h < sizeof HOW_BAD / sizeof HOW_BAD[0]; h++) {
        long given_up = 0, tried = 0;
        for (int how = 0; how < 4; how++) for (int starts = 1; starts <= 8; starts++) {
            srand((unsigned)(how * 8 + starts));
            from_the_start();
            for (uint32_t i = 1; i <= 4; i++) { st_meta_t m = meta(i); uint32_t id; assert(!st_add(&s, &m, frame(i), &id)); if (how == 3 || (how != 1 && i != 2)) in_list(&L, id, i); }
            sim_bad.kind = HOW_BAD[h].kind; sim_bad.in = HOW_BAD[h].in; sim_bad.times = 0; sim_bad.set = 0; sim_bad.from = ST_INDEX_BYTES; sim_bad.to = SIZE;
            if (how == 1) assert(!st_clear(&s)); else if (how != 3) st_delete(&s, 2);        // one photo is deleted; or all; or one, and there is only time for one step at each start; or none
            for (int n = 0; n < starts; n++) {
                assert(!st_mount(&s, &FL));
                long calls = erase_calls;
                for (int k = 0; st_has_work(&s) && (how != 2 || !k); k++) { assert(k < 80 && "it never ends"); assert(!st_scrub_step(&s)); }
                if (HOW_BAD[h].in == 1 && h != 1) assert(erase_calls <= calls + 3 * 8 + 40);          // not one place after the other: that would take minutes. (1: those that are blank already look erased)
                const int free = s.slots - s.count;
                if (HOW_BAD[h].in == 1) assert(!s.to_scrub || st_free(&s) == free);
                if (how != 2 && s.count < SLOTS && HOW_BAD[h].in == 1) { st_meta_t m = meta(9); st_err_t e = st_add(&s, &m, frame(9), NULL); assert(e && e != ST_ERR_FULL && e != ST_ERR_UNSURE); tried++; }
            }
            sim_bad.kind = BAD_NOT;
            for (int n = 0; n < (how == 2 ? 40 : 1); n++) { assert(!st_mount(&s, &FL)); for (int k = 0; st_has_work(&s) && (how != 2 || !k); k++) assert(!st_scrub_step(&s)); }
            for (int i = 0; i < SLOTS; i++) given_up += s.state[i] == SL_QUARANTINE;
            if (HOW_BAD[h].in > 1) continue;
            assert(!s.to_scrub && !st_has_work(&s) && !s.damaged && st_free(&s) == s.slots - s.count && "a place is given up that is all right");
            assert(is_list(&s, &L) && only_these(&s));
        }
        printf("  %s, at one to eight starts: %ld photos refused meanwhile, never as if the frame were full. %ld places given up\n", HOW_BAD[h].what, tried, given_up);
        assert(!given_up);
    }
    // More than two sectors of one place are broken for good. Nobody can tell that from a flash that does not work just now, so it is tried again with each start, three times at most. All others
    // can be used, and nothing is left of the photo where it can be erased
    for (int broken = 3; broken <= 8; broken++) {
        from_the_start();
        for (uint32_t i = 1; i <= 4; i++) { st_meta_t m = meta(i); uint32_t id; assert(!st_add(&s, &m, frame(i), &id)); if (i != 2) in_list(&L, id, i); }
        const int slot = find(2);
        for (int i = 0; i < broken; i++) sim_worn[16 + 8 * slot + i] = WORN_ERASE;
        assert(st_delete(&s, 2) == ST_ERR_FLASH && !traces(2));
        for (int n = 0; n < 6; n++) {
            assert(!st_mount(&s, &FL));
            long calls = erase_calls;
            for (int k = 0; st_has_work(&s); k++) { assert(k < 10 && "it never ends"); assert(!st_scrub_step(&s)); }
            assert(s.state[slot] == SL_DIRTY && erase_calls <= calls + 3 * (8 + 2));
        }
        for (uint32_t i = 5; s.count < SLOTS - 1; i++) { st_meta_t m = meta(i); uint32_t id; assert(!st_add(&s, &m, frame(i), &id)); in_list(&L, id, i); }
        assert(is_list(&s, &L) && s.to_scrub == 1);
    }
    puts("  three to eight sectors of one place broken for good: tried again with each start, three times at most. All other places can be used");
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
            assert(erase_calls <= e + 16);
            if (how == 1 && !dead) assert(!st_checkpoint(&s));                             // with one, for comparison
            budget = -1; dead = false;
        }
        assert((s.state[5] == SL_QUARANTINE) == (how == 2));                           // that one cannot be erased. A few more tries, one with each start, and it is left alone for good
        uint32_t most = 0, there = 0;
        for (int i = 16; i < SIZE / ST_SECTOR; i++) { uint32_t *x = how == 2 && (i - 16) / 8 == 5 ? &there : &most; if (erases[i] > *x) *x = erases[i]; }
        for (int i = 0; i < SLOTS; i++) assert(slot_blank(i) || (how == 2 && i == 5));
        static const char *HOW[] = { "one step each", "one step each, and a record before sleeping", "one of them cannot be erased", "every second one ended by a power cut" };
        printf("  %d photos deleted, %s: erased after %d waking periods, each sector %u times at most\n", SLOTS, HOW[how], periods, most);
        assert(most <= (how < 3 ? 1 : 20) && there <= 4 * ST_MISSES);                    // each one that is erased is written down at once. (there: some more tries show that it is this place, and not the flash)
        (void)cut;
    }
}

// ---- uploads that were cut off ----
// The power fails during an upload, and at the next starts its place is read wrong, or right. Only the record says whether the photo is stored, never what its place looks like: without the
// record it is not, however complete it may be there. The first answer stays the answer, the place gets erased, and the others are not concerned
static void part_doubt(void)
{
    enum { AT = 7 };                                          // this step adds a photo
    static const struct { uint32_t at; uint8_t bits; bool error; } WRONG[] = {
        { ST_HDR_OFF, 0, true }, { ST_HDR_OFF, 1, false }, { ST_HDR_OFF + 5, 4, false }, { ST_HDR_OFF + 14, 64, false }, { ST_HDR_OFF + 97, 1, false }, { ST_HDR_OFF + 100, 2, false },
        { ST_HDR_OFF + 101, 0, false }, { 0, 0, true }, { 777, 1, false }, { ST_FRAME_BYTES - 1, 0, false } };
    enum { WRONGS = sizeof WRONG / sizeof WRONG[0] };
    long runs = 0, stored = 0, whole = 0, replaced = 0, left = 0;
    from_the_start();
    for (int k = 0; k < AT; k++) assert(!step(&s, k, &L));
    keep();
    A = B = L;
    assert(!st_mount(&ref, &FL));
    const uint32_t made = ref.next_id, crc = crc32_update(0, frame(seed_at(AT)), ST_FRAME_BYTES);
    { list_t l = L; assert(!step(&ref, AT, &l)); B = l; }
    int slot = ref.order[ref.count - 1];
    uint32_t base = ST_INDEX_BYTES + (uint32_t)slot * ST_SLOT_BYTES;
    uint8_t header[104];
    memcpy(header, mem + base + ST_HDR_OFF, sizeof header);
    find_points(AT);
    for (int i = 0; i < n_points; i++) for (unsigned f = 0; f <= WRONGS; f++) for (int starts = 1; starts <= ST_MISSES; starts++, runs++) {
        cut_step(AT, points[i]);
        memset(sim_fault, 0, sizeof sim_fault);               // its cells hang, or they do not
        assert(!st_mount(&t, &FL) && !st_settle(&t));         // nothing is said before that
        const bool complete = slot_holds(slot, seed_at(AT)) && !memcmp(header, mem + base + ST_HDR_OFF, sizeof header), listed = st_index_of(&t, made) >= 0;
        assert(!listed || complete);
        if (f < WRONGS) sim_fault[0] = (sim_fault_t){ .at = base + WRONG[f].at, .n = 1, .bits = WRONG[f].bits, .error = WRONG[f].error, .times = -1 };
        for (int n = 1; n <= starts; n++) {
            assert(!st_mount(&t, &FL) && t.count == A.n + listed && (st_index_of(&t, made) >= 0) == listed);
            for (int j = 0; j < A.n; j++) check(&t, A.id[j], A.seed[j]);
            st_err_t e = 99;                                  // it is asked for at once, or later, or never
            if ((i + f + (unsigned)n) % 3) assert(st_find_upload(&t, AT + 1, crc, seed_at(AT) + 1, &e) == (listed ? made : 0) && !e && st_settled(&t));
            for (int j = 0; j < 6 && st_has_work(&t) && (i + n) % 2; j++) assert(!st_scrub_step(&t));
            if (listed) assert(slot_holds(slot, seed_at(AT)) && !memcmp(header, mem + base + ST_HDR_OFF, sizeof header));
        }
        whole += complete && !listed; stored += listed;
        list_t now = listed ? B : A;
        if (!listed && (i + starts) % 2) {                    // its sender tries once more. It gets another number if this one was used
            st_meta_t m = meta(seed_at(AT)); uint32_t id, next = t.next_id;
            m.tx = AT + 1;
            assert(next >= made && !st_add(&t, &m, frame(seed_at(AT)), &id) && id >= next);
            in_list(&now, id, seed_at(AT));
            replaced++;
        }
        heal();
        assert(!st_mount(&t, &FL) && is_list(&t, &now));
        work_off(&t);
        for (int n = 0; n < 2 && t.to_scrub; n++) { assert(!st_mount(&t, &FL)); work_off(&t); }          // what could not be erased while it was read wrong gets another try with each start
        assert(!st_mount(&t, &FL) && is_list(&t, &now) && only_these(&t) && t.next_id >= made);
        if (t.state[slot] == SL_QUARANTINE) { assert(starts > 1 && !traces(seed_at(AT))); left++; } else assert(t.state[slot] == SL_LIVE || slot_blank(slot));
    }
    printf("  %ld times the power fails during an upload, then its place is read wrong at one to three starts: %ld photos were in the list, and stay there. %ld others were complete but for the record: they are "
           "erased like those that were not. %ld senders tried once more. %ld times the place is not used any more, because it could not be found blank at three starts\n", runs, stored, whole, replaced, left);
    assert(stored > 100 && whole > 100 && replaced > 100);
}

// ---- cells that are not firm ----
// What the power has cut off may look finished, and turn out not to be some day later. Until `awake`, such cells are read as if nothing were wrong with them
static void asleep(void) { for (int k = 0; k < 8; k++) if (sim_fault[k].hang) sim_fault[k].times = 0; }
static void awake(void) { for (int k = 0; k < 8; k++) if (sim_fault[k].hang) sim_fault[k].times = -1; }
// Every place that counts as free gets a photo. Can all of them still be read when those cells are awake?
static bool holds_photos(void)
{
    static uint8_t got[ST_FRAME_BYTES];
    bool well = true;
    while (st_free(&t)) put(&t, 200 + t.next_id);
    awake();
    assert(!st_mount(&t, &FL));
    for (int i = 0; i < t.count; i++) for (int n = 0; n < 5; n++) well &= !st_read_checked(&t, st_id_at(&t, i), got);
    return well;
}
// An upload is cut off in the first 64 bytes of its picture: that place looks blank. Or the erasing of a place that could not be erased before, a sector of which looks blank then
static void part_begun(void)
{
    long cut[2] = { 0 }, blank[2] = { 0 }, lost[2] = { 0 };
    for (unsigned i = 0; i < 400; i++) {
        from_the_start();
        srand(i);
        int again = i % 2, slot = 3, x = 16 + 8 * slot + rand() % 7;
        for (uint32_t k = 1; k <= 3; k++) put(&s, k);
        if (again) {                                          // one sector of a deleted photo refuses to be erased, and at the next start it does not any more
            put(&s, 4);
            sim_worn[x] = WORN_ERASE;
            assert(st_delete(&s, 4) == ST_ERR_FLASH && !st_mount(&s, &FL) && !st_scrub_step(&s) && s.miss[slot] == 1);
            sim_worn[x] = 0;
            assert(!st_checkpoint(&s) && !st_mount(&s, &FL));
        }
        keep();
        t = s;
        sim_spent = sim_marks = 0;
        st_meta_t m = meta(5);
        if (again) assert(!st_scrub_step(&t)); else put(&t, 5);
        long at = 0;
        for (int k = 0; k < sim_marks; k++) if (sim_mark[k + 1] - sim_mark[k] == ST_FRAME_BYTES) at = sim_mark[k];
        back();
        budget = again ? rand() % (8 * 64) : at + rand() % 2;
        sim_erased = 100;
        sim_hang = true;
        if (again) st_scrub_step(&s); else assert(st_add(&s, &m, frame(5), NULL));
        bool was = dead;
        budget = sim_erased = -1; dead = sim_hang = false;
        asleep();
        uint32_t from = again ? (uint32_t)x * ST_SECTOR : ST_INDEX_BYTES + (uint32_t)slot * ST_SLOT_BYTES, to = from + (again ? ST_SECTOR : 64);
        while (from < to && mem[from] == 0xFF) from++;
        cut[again] += was;
        blank[again] += was && from == to;
        assert(!st_mount(&t, &FL));
        work_off(&t);
        for (int k = 0; k < 2 && t.to_scrub; k++) { assert(!st_mount(&t, &FL)); work_off(&t); }
        assert(!t.to_scrub && t.count == 3);
        lost[again] += !holds_photos();
    }
    for (int k = 0; k < 2; k++)
        printf("  %ld %s cut off, and %ld times it looked blank there, with cells that are not firm: %ld times a photo that was put there later was lost\n",
               cut[k], k ? "times the erasing of a place that had failed before was" : "uploads were", blank[k], lost[k]);
    assert(blank[0] > 50 && blank[1] > 50 && !lost[0] && !lost[1]);
}

// The erasing of one sector reports an error. It looks blank all the same, but its cells are not firm. Then the power fails, at any point until this step of the work is done
static void blank_but_refused(void)
{
    long cut = 0, blank = 0, left = 0;
    from_the_start();
    for (uint32_t i = 1; i <= 3; i++) put(&s, i);
    assert(!st_clear(&s));
    keep();
    for (int x = 16; x < 24; x++) for (int i = -1; i < n_points; i++) {                              // each sector of the place that is erased first
        back();
        memset(mem + x * ST_SECTOR, 0xFF, ST_SECTOR);
        sim_hang = true;
        sim_hangs((uint32_t)x * ST_SECTOR, (uint32_t)(x + 1) * ST_SECTOR, NULL);
        asleep();
        sim_worn[x] = WORN_ERASE;
        assert(!st_mount(&t, &FL));
        sim_spent = sim_marks = 0;
        sim_erased = 100;
        budget = i < 0 ? -1 : points[i];
        st_scrub_step(&t);
        if (i < 0) n_points = cut_points(points, 8000);
        cut += dead;
        budget = sim_erased = -1; dead = sim_hang = false;
        sim_worn[x] = 0;
        asleep();
        blank += slot_blank(0);
        for (int k = 0; k < ST_MISSES; k++) { assert(!st_mount(&t, &FL)); work_off(&t); }
        assert(!t.to_scrub && t.state[0] == SL_BLANK);
        bool firm = true;
        for (int k = 0; k < 8; k++) firm &= !sim_fault[k].hang;
        left += !firm;
    }
    printf("  the erasing of one sector reports an error, but it looks blank, and then the power is cut off, %ld times: %ld times the whole place looked blank, "
           "and %ld times it counted as blank in the end with cells that are not firm\n", cut, blank, left);
    assert(cut > 1000 && blank > 10 && !left);
}

// ---- the flash does not answer for a moment ----
// Everything looks blank then, and what is to be erased is not. One photo, or all of them, are deleted meanwhile, and the frame goes on as main.c does
static void part_moment(void)
{
    static const int LONG[] = { 1, 5, 6, 7, 8, 9, 30, 66, 200 };
    long runs = 0, left = 0, out = 0;
    from_the_start();
    for (uint32_t i = 1; i <= 5; i++) { uint32_t id = put(&s, i); if (i != 2) in_list(&L, id, i); }
    keep();
    for (int all = 0; all < 2; all++) for (unsigned k = 0; k < sizeof LONG / sizeof LONG[0]; k++) for (long at = k % 3, end = at + 1; at < end; at += 3) {
        back();
        forget();
        assert(!st_mount(&t, &FL));
        reads = 0;
        sim_gone = at; sim_gone_for = LONG[k];
        int wanted = all ? 0 : 4;
        for (int i = 0; t.suspect || !t.ready || t.count != wanted || st_has_work(&t); i++) {
            assert(i < 1000 && "it never ends");
            if (t.suspect || !t.ready) st_mount(&t, &FL);
            else if (t.count != wanted) { if (all) st_clear(&t); else st_delete(&t, 2); }
            else st_scrub_step(&t);
        }
        end = reads;
        sim_gone = -1;
        for (int i = 0; i < ST_MISSES; i++) { assert(!st_mount(&t, &FL)); work_off(&t); }                     // what could not be erased gets another try with each start
        assert(all ? !t.count : is_list(&t, &L));
        left += !only_these(&t) || t.to_scrub || t.damaged;
        out += t.bad != 0;
        runs++;
    }
    // (A pair is still left out if the flash is away for just the readings that ask it, and back when the index is looked at after them. That costs one of eight, no photo)
    printf("  the flash does not answer for %d to %d readings while photos are deleted, %ld times: %ld times the remains of one stay in a place that counts as blank. %ld times a pair of the index was left out\n",
           LONG[0], LONG[sizeof LONG / sizeof LONG[0] - 1], runs, left, out);
    assert(runs > 2000 && !left && out <= 3);
    // Now again and again at the same moment of a change, whichever moment that is, and for about as long as a record is tried: no sector is to blame for that
    back();
    forget();
    assert(!st_mount(&t, &FL));
    reads = 0;
    assert(!st_set_shuffle(&t, !t.shuffle));
    const long one = reads;
    for (long at = 0; at < one; at++) for (int gone = 11; gone < 32; gone += 4) {
        back();
        forget();
        for (int i = 0; i < 4; i++) {
            assert(!st_mount(&t, &FL));
            reads = 0;
            sim_gone = at; sim_gone_for = gone;
            st_set_shuffle(&t, !t.shuffle);
            sim_gone = -1;
        }
        assert(!st_mount(&t, &FL) && !t.bad && "a pair is left out because nothing could be read for a moment");
    }
}

// ---- places that refuse to be erased ----
// Trying one of them takes seconds. How many does one upload try, and what does it say then? It must not be "full" as long as there are others
static void part_refuse(void)
{
    static const struct { int deleted, refuse, blank; st_err_t first, second; } CASE[] = {
        { SLOTS, SLOTS, 0, ST_ERR_FLASH, ST_ERR_FLASH }, { SLOTS, 4, 0, ST_ERR_FLASH, ST_OK }, { SLOTS - 1, SLOTS - 1, 1, ST_OK, ST_ERR_FLASH }, { 2, 2, 0, ST_ERR_FULL, ST_ERR_FULL } };
    for (unsigned c = 0; c < sizeof CASE / sizeof CASE[0]; c++) {
        from_the_start();
        for (uint32_t i = 1; i <= SLOTS; i++) put(&s, i);
        if (CASE[c].blank) assert(!st_delete(&s, SLOTS));
        for (int i = 0; i < CASE[c].deleted; i++) { sim_worn[16 + 9 * i % 8 + 8 * i] = WORN_ERASE; assert(st_delete(&s, (uint32_t)i + 1) == ST_ERR_FLASH); }
        for (int i = CASE[c].refuse; i < CASE[c].deleted; i++) sim_worn[16 + 9 * i % 8 + 8 * i] = 0;
        assert(!st_mount(&s, &FL) && s.to_scrub == CASE[c].deleted);
        int tried[2] = { 0 };
        st_err_t says[2];
        for (int k = 0; k < 2; k++) {
            uint32_t was[sizeof erases / sizeof erases[0]];
            memcpy(was, erases, sizeof was);
            st_meta_t m = meta(50);
            says[k] = st_add(&s, &m, frame(50), NULL);
            assert(!s.suspect);
            for (int i = 0; i < SLOTS; i++) tried[k] += memcmp(&was[16 + 8 * i], &erases[16 + 8 * i], 8 * sizeof was[0]) != 0;
        }
        printf("  %d places are to be erased, %d of them refuse, %d other%s free: the first upload tries to erase %d and says %d, the second one %d and %d\n",
               CASE[c].deleted, CASE[c].refuse, CASE[c].blank, CASE[c].blank == 1 ? " is" : "s are", tried[0], says[0], tried[1], says[1]);
        for (int k = 0; k < 2; k++) assert(tried[k] <= 3 && says[k] == (k ? CASE[c].second : CASE[c].first));
    }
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
static struct { long steps, cuts, errors, damages, losses, starts, worn, lists, told; } N;          // lists: new or emptied ones; told: so often the settings had to be told where one begins
static list_t life_after;
static struct { uint32_t from, to; } was_used[200]; static int n_used;               // the numbers of the photos of lists that have been lost
static bool same_list(store_t *x, const list_t *l)            // without reading the photos: some of them are read wrong just now
{
    if (x->count != l->n) return false;
    for (int i = 0; i < l->n; i++) if (st_id_at(x, i) != l->id[i] || !slot_holds(x->order[i], l->seed[i])) return false;
    return true;
}
static void life_start(void)                                  // and what the list says then: as before the step that was not finished, or as after it
{
    N.starts++;
    budget = -1; dead = sim_hang = false; bad_read = bad_write = bad_erase = -1;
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
    assert(same_list(&s, &L));
    life_after = L;
    if (s.next_id > top + 1) top = s.next_id - 1;
}
static void part_life(int seed, int events)
{
    from_the_start();
    srand((unsigned)seed);
    uint32_t spoiled = 0;                                     // the generation that has got only one good copy
    int worn_pairs = 0, worn_slots = 0;
    uint32_t first_number = 1;
    bool worn_pair[8] = { false }, ill[SLOTS] = { false };    // ill: this place has been read wrong for a while, or it is worn out. It may be given up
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
            int slot = rand() % SLOTS;
            ill[slot] = true;
            sim_fault[i] = (sim_fault_t){ .at = ST_INDEX_BYTES + (uint32_t)slot * ST_SLOT_BYTES + (rand() % 2 ? ST_HDR_OFF + (uint32_t)rand() % 104 : (uint32_t)rand() % ST_FRAME_BYTES),
                                          .n = 1, .bits = (uint8_t)(1 << rand() % 8), .error = rand() % 3 == 0, .times = -1 };
            break;
        }
        if (rand() % 40 == 0) memset(sim_fault, 0, sizeof sim_fault);
        if (rand() % 15 == 0 && s.index_seq != spoiled && s.index_sector >= 0 && st_settled(&s) && !s.suspect) { damage((s.index_sector & ~1) + rand() % 2, rand() % 12); spoiled = s.index_seq; N.damages++; }
        if (rand() % 600 == 0 && worn_pairs < 5) { int x = rand() % 16; if (!worn_pair[x / 2]) { worn_pair[x / 2] = true; worn_pairs++; N.worn++; sim_worn[x] = (uint8_t)(1 + rand() % (WORN_KINDS - 1)); } }
        if (rand() % 900 == 0 && worn_slots < 3) { int x = 16 + rand() % SLOTS * 8 + rand() % 8; if (!sim_worn[x]) { sim_worn[x] = (uint8_t)(1 + rand() % (WORN_KINDS - 1)); worn_slots++; ill[(x - 16) / 8] = true; } }
        int trouble = rand() % 10;
        if (trouble == 0) { sim_erased = rand() % 101; sim_hang = rand() % 2; budget = rand() % 3 ? rand() % 9000 : rand() % 40000; }
        if (trouble == 1) { long at = rand() % 12; int which = rand() % 4; flip = which == 3; *(which == 0 ? &bad_write : which == 1 ? &bad_erase : &bad_read) = which > 1 ? at * 9 : at; bad_run = rand() % 2 ? 1 : 3; }
        // the step
        life_after = L;
        uint32_t made = s.next_id;
        apply(ANY, &life_after, made);
        N.steps++;
        list_t l = L;
        st_err_t e = step(&s, ANY, &l);
        flip = false; bad_read = bad_write = bad_erase = -1; bad_run = 1; bad_done = 0;
        if (op == CLEAR) N.lists++;
        if (!e && !dead) {
            if (op == CLEAR && k % 5) N.told += remember(&s, true);          // the settings may not take it just then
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
        if (k % 3) N.told += remember(&s, false);
        if (rand() % 12 == 0) { if (rand() % 2 && st_checkpoint(&s)) s.suspect = true; life_after = L; life_start(); }
        // everything: nothing is disturbed, the work is finished, and every byte is where it belongs
        if (k % 25 == 24) {
            memset(sim_fault, 0, sizeof sim_fault);
            life_after = L; life_start();
            assert(is_list(&s, &L));
            for (int n = 0; st_has_work(&s); n++) { assert(n < 80 && "it never ends"); if (st_scrub_step(&s)) life_start(); }
            assert(is_list(&s, &L) && only_these(&s) && st_settled(&s) && !s.wipe);
            for (int i = 0; i < SLOTS; i++) if (s.state[i] == SL_DIRTY || s.state[i] == SL_QUARANTINE) assert(ill[i]);
            store_t now = s;                                  // and the next start finds the same. That a place could not be erased since the last start is not recorded
            for (int i = 0; i < SLOTS; i++) if (now.state[i] == SL_DIRTY) now.mark[i] = 0;
            assert(!st_mount(&t, &FL) && equal(&t, &now));
        }
        // the list is lost: nothing of it comes back
        if (rand() % 700 == 0 && s.index_sector >= 0 && st_settled(&s)) {                          // otherwise a change that was cut off may still turn out as not done
            keep();
            damage(s.index_sector & ~1, D_ZERO); damage(s.index_sector | 1, rand() % 2 ? D_ZERO : D_MIDDLE);
            st_err_t lost = st_mount(&t, &FL);
            if (!lost) { assert(same_list(&t, &L) && t.index_seq == s.index_seq); back(); continue; }         // it is in all pairs: one of them has just been taken out of use
            assert(lost == ST_ERR_LOST);
            heal();                                           // another flash chip, so to speak
            memset(worn_pair, 0, sizeof worn_pair); worn_pairs = worn_slots = 0;
            assert(!st_start_over(&s, &FL) && !s.count && n_used < 200);
            was_used[n_used].from = first_number; was_used[n_used++].to = top;
            for (int i = 0; i < n_used; i++) assert(s.next_id + 100000 < was_used[i].from || s.next_id > was_used[i].to + 100000);
            first_number = s.next_id;
            top = s.next_id - 1;
            L.n = 0; life_after = L;
            N.losses++;
            N.lists++;
        }
    }
    assert(N.told <= N.lists + 1 && N.told > 0 && "the settings are told more than once in the life of a list");
    printf("  seed %d: %ld changes, %ld power cuts, %ld errors, %ld times one copy of the list damaged, %ld index sectors worn out, %ld starts, %ld times the list lost, the settings told %ld times where one of %ld begins: what was done is done, and nothing else\n",
           seed, N.steps, N.cuts, N.errors, N.damages, N.worn, N.starts, N.losses, N.told, N.lists + 1);
}

int main(int c, char **v)
{
    static const part_t P[] = {
        STEPPED(damage, part_damage, STEPS, STEPS), STEPPED(cuts, part_cuts, STEPS, 7), STEPPED(weak, part_weak, STEPS, 7), STEPPED(over, part_over, STEPS, STEPS),
        PART(old, part_old), PART(new, part_new), PART(worn, part_worn), PART(dead, part_dead), PART(cornered, part_cornered), PART(behind, part_behind), PART(drift, part_drift), PART(aged, part_aged), PART(late, part_late), PART(proof, part_proof),
        PART(last_two, part_last_two), PART(half, part_half), PART(unseen, part_unseen), PART(hidden, part_hidden), PART(noted, part_noted), PART(numbers, part_numbers), STEPPED(again, part_again, 800, 200), PART(unwritten, part_unwritten), PART(left, part_left), PART(blame, part_blame), PART(short, part_short), PART(doubt, part_doubt), PART(begun, part_begun), PART(refused, blank_but_refused), PART(moment, part_moment), PART(refuse, part_refuse),
        PART(asked, part_asked), PART(visible, part_visible), STEPPED(life, part_life, 0, 0) };
    return sim_parts(c, v, P, sizeof P / sizeof *P);
}
