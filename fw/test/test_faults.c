// SPDX-License-Identifier: MIT
// Review findings B4 and M6: reading errors must never cost a photo, deleting must erase. Uses only functions that
// version 1.0 had as well, so tests/on_old_code.sh can show that it failed there. Runs one part: test_faults PART
#include "simflash.h"

static store_t s;
static uint32_t id[SLOTS];
static void fill(int n)
{
    heal();
    memset(mem, 0xFF, SIZE);
    assert(!st_mount(&s, &FL));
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
    for (int kind = 0; kind < 4; kind++) for (int op = 0; op < 4; op++) for (long k = 0; ; k++) {
        fill(5);
        st_meta_t m = meta(9);
        uint32_t neu = 0;
        long *t = kind == 0 ? &bad_read : kind == 1 ? &bad_read : kind == 2 ? &bad_write : &bad_erase;
        *t = k; flip = kind == 1;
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
    printf("  %ld runs with one failing flash access each: nothing lost, nothing half cleared\n", runs);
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

int main(int c, char **v)
{
    const char *p = c > 1 ? v[1] : "";
    srand(2);
    if (!*p || !strcmp(p, "mount")) mount_errors(false);
    if (!*p || !strcmp(p, "disturbed")) mount_errors(true);
    if (!*p || !strcmp(p, "live")) live_errors();
    if (!*p || !strcmp(p, "erased")) erased();
    puts("store faults ok");
}
