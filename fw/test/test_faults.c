// SPDX-License-Identifier: MIT
// Review findings B4 and M6, second review R3 and R4: reading errors must never cost a photo, deleting must erase. Uses only functions that
// version 1.0 had as well, so tests/on_old_code.sh can show that it failed there. Runs one part: test_faults PART
#include "simflash.h"

static store_t s;
static uint32_t id[SLOTS];
static void fill(int n)
{
    heal();
    memset(mem, 0xFF, SIZE);
    assert(!sim_first(&s));
    for (int i = 0; i < n; i++) { st_meta_t m = meta((uint32_t)i + 1); assert(!st_add(&s, &m, frame((uint32_t)i + 1), &id[i])); }
}
static void all_there(int n)
{
    heal();
    assert(st_mount(&s, &FL) == ST_OK && s.count >= n);
    for (int i = 0; i < n; i++) check(&s, id[i], (uint32_t)i + 1);
}

// Every single read of the start-up scan fails once. The program goes on regardless, as main.c of version 1.0 did.
static void mount_errors(bool rubbish)
{
    fill(5);
    assert(!st_reorder(&s, (uint32_t[]){ id[3] }, 1));
    static uint8_t snap[SIZE];
    memcpy(snap, mem, SIZE);
    reads = 0; assert(!st_mount(&s, &FL));
    long n = reads, failed = 0;
    for (long k = 0; k < n; k++) {
        memcpy(mem, snap, SIZE);
        bad_read = k; flip = rubbish;
        st_err_t e = st_mount(&s, &FL);
        heal();
        if (e) {
            failed++;
            assert(s.count == 0 && s.slots == 0);                       // not "an empty frame with room for 12"
        } else assert(s.count == 5 && st_id_at(&s, 0) == id[3]);        // a disturbance that was noticed and read again
        erase_calls = writes = 0;
        for (int i = 0; i < 9; i++) { st_meta_t m = meta(50); st_err_t a = st_add(&s, &m, frame(50), NULL); assert(e ? a != ST_OK : true); }
        if (e) assert(st_clear(&s) != ST_OK && st_delete(&s, id[0]) != ST_OK && !erase_calls && !writes);
        all_there(5);
        assert(st_id_at(&s, 0) == id[3]);
    }
    printf("  %ld reads of the start-up scan %s one at a time: %ld mounts refused, no photo lost\n", n, rubbish ? "disturbed" : "failed", failed);
}

// Reads, writes and erases that fail during normal work: nothing that was not deleted may go missing.
static void live_errors(void)
{
    long runs = 0;
    for (int kind = 0; kind < 6; kind++) for (int op = 0; op < 4; op++) for (long k = 0; ; k++) {
        fill(5);
        st_meta_t m = meta(9);
        uint32_t neu = 0;
        long *t = kind < 2 ? &bad_read : kind % 2 ? &bad_erase : &bad_write;
        *t = k; flip = kind == 1; bad_run = kind < 4 ? 1 : 3;
        if (op == 0) st_add(&s, &m, frame(9), &neu);
        else if (op == 1) st_delete(&s, id[4]);
        else if (op == 2) st_clear(&s);
        else st_reorder(&s, (uint32_t[]){ id[2], id[1] }, 2);
        bool hit = *t < 0;
        for (int i = 0; i < 3; i++) st_add(&s, &m, frame(9), NULL);     // go on working without a restart
        heal();
        assert(st_mount(&s, &FL) == ST_OK);
        for (int i = 0; i < s.count; i++) { uint32_t x = st_id_at(&s, i); check(&s, x, x <= id[4] ? x - id[0] + 1 : 9); }
        for (int i = 0; i < 5; i++) if (op != 2 && !(op == 1 && i == 4)) assert(st_index_of(&s, id[i]) >= 0);
        if (op == 2) { int left = 0; for (int i = 0; i < 5; i++) left += st_index_of(&s, id[i]) >= 0; assert(left == 0 || left == 5); }   // all or nothing
        runs++;
        if (!hit) break;
    }
    printf("  %ld runs with one failing flash access each, or three in a row: nothing lost, nothing half cleared\n", runs);
}

// Version 1.0 only marked deleted photos.
static void erased(void)
{
    fill(5);
    assert(traces(2));
    assert(st_delete(&s, id[1]) == ST_OK);
    assert(!traces(2) && traces(1) && traces(3));
    puts("  a deleted photo leaves no bytes behind, its neighbours are untouched");
}

// ---- second review: R3 and R4. The raw bytes are looked at after a restart, whatever the store itself says about them. ----
static long part;                                                       // byte of a header that is always read wrong (bit 0), -1 = none
static int sick_slot;
static uint8_t sick_bit = 1;
static int sick_read(void *c, uint32_t o, void *b, uint32_t n)
{
    int e = f_read(c, o, b, n);
    uint32_t at = ST_INDEX_BYTES + (uint32_t)sick_slot * ST_SLOT_BYTES + ST_HDR_OFF + (uint32_t)part;
    if (part >= 0 && at >= o && at < o + n) ((uint8_t *)b)[at - o] ^= sick_bit;
    return e;
}
static void scrub_all(void) { for (int i = 0; i < 2 * SLOTS; i++) st_scrub_step(&s); }

// A verification that fails once: the upload is repeated elsewhere. The first attempt must not stay behind as a second, forgotten copy.
static void copies(void)
{
    for (long k = 0; k < 1000; k++) {
        fill(0);
        bad_read = k;
        st_meta_t m = meta(1);
        uint32_t x;
        st_err_t e = st_add(&s, &m, frame(1), &x);
        bool hit = bad_read < 0;
        heal();
        if (e) assert(!st_mount(&s, &FL) && s.count < 2);               // the last record could not be read back: the photo is there after all
        if (!e) assert(s.count == 1 && st_id_at(&s, 0) == x);
        if (s.count) assert(!st_delete(&s, st_id_at(&s, 0)));
        assert(!st_mount(&s, &FL) && s.count == 0);
        scrub_all();
        assert(!st_mount(&s, &FL) && !traces(1));
        if (!hit) { printf("  %ld uploads with one failed reading, deleted, restarted: no copy left behind\n", k); return; }
    }
    assert(!"never ends");
}

// Erasing the last sector was cut off: header damaged, picture bytes still there. That slot is not free.
static void half_erased(void)
{
    static const long at[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
    for (unsigned k = 0; k < sizeof at / sizeof *at; k++) for (int damage = 0; damage < 3; damage++) {
        fill(1);
        bad_erase = at[k];
        bool gone = st_delete(&s, id[0]) == ST_OK;
        heal();
        uint8_t *h = mem + ST_INDEX_BYTES + ST_HDR_OFF;
        if (!gone && damage) for (int i = 0; i < 104; i++) h[i] |= damage == 1 ? 0x80 : (uint8_t)rand();
        assert(!st_mount(&s, &FL) && (s.count == 0 || s.count == 1));
        if (s.count) { assert(st_id_at(&s, 0) == id[0] && slot_holds(0, 1)); continue; }     // not deleted: then all of it is there (damaged = listed as that)
        scrub_all();
        assert(!st_mount(&s, &FL) && slot_blank(0));
    }
    puts("  erasing cut off at any sector, header damaged in three ways: erased to the last byte after the restart, or not deleted at all");
}

// A header that is read wrong, the same way every time: the slot is not free, the photo not deleted.
static void lasting_disturbance(void)
{
    static uint8_t snap[SIZE];
    st_flash_t sick = FL;
    sick.read = sick_read;
    part = -1;
    fill(SLOTS);
    memcpy(snap, mem, SIZE);
    long runs = 0;
    for (sick_slot = 0; sick_slot < SLOTS; sick_slot += SLOTS - 1) for (int b = 0; b < 108; b += b == 16 ? 24 : 1) {
        memcpy(mem, snap, SIZE);
        part = b;
        sick_bit = (uint8_t)(1u << (b % 8));
        if (st_mount(&s, &sick) == ST_OK) {
            st_meta_t m = meta(99);
            assert(st_add(&s, &m, frame(99), NULL) != ST_OK);           // the frame is full
            scrub_all();
            assert(s.count == SLOTS);
        }
        part = -1;
        all_there(SLOTS);
        assert(!memcmp(mem + ST_INDEX_BYTES, snap + ST_INDEX_BYTES, SIZE - ST_INDEX_BYTES));     // not one byte of any photo was touched
        runs++;
    }
    printf("  %ld headers with a bit that is always read wrong, frame full: nothing erased, nothing overwritten\n", runs);
}

// Deleting fails before anything is recorded: the id must not come again.
static void ids(void)
{
    for (long k = 0; k < 9; k++) for (int kind = 0; kind < 4; kind++) {
        fill(1);
        *(kind % 2 ? &bad_write : &bad_erase) = k;
        bad_run = kind < 2 ? 1 : 3;
        st_delete(&s, id[0]);
        heal();
        assert(!st_mount(&s, &FL));
        scrub_all();
        assert(!st_mount(&s, &FL));
        uint32_t x;
        st_meta_t m = meta(9);
        assert(!st_add(&s, &m, frame(9), &x) && x > id[0]);
    }
    puts("  deleting that fails at any step: ids are never used twice");
}

int main(int c, char **v)
{
    const char *p = c > 1 ? v[1] : "";
    srand(2);
    if (!*p || !strcmp(p, "mount")) mount_errors(false);
    if (!*p || !strcmp(p, "disturbed")) mount_errors(true);
    if (!*p || !strcmp(p, "live")) live_errors();
    if (!*p || !strcmp(p, "erased")) erased();
    if (!*p || !strcmp(p, "copies")) copies();
    if (!*p || !strcmp(p, "half")) half_erased();
    if (!*p || !strcmp(p, "lasting")) lasting_disturbance();
    if (!*p || !strcmp(p, "ids")) ids();
    puts("store faults ok");
}
