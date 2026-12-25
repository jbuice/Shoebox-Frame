// SPDX-License-Identifier: MIT
// Two functions of three_core.c by themselves. (They are its own, so the file is included here.)
//   ones: it counts the ones of a page by words. That says the same as counting them one by one: whatever is in it, for every length up to two pages, and wherever it begins. Each piece is exactly as long as it says:
//   so a byte too many is found out, see run.sh
//   like_one: what only an entry can look like, also with some wrong bits. A place that has something like that is left alone when its reading fails; so what an erase of ours can leave must never look like it
#include "../main/three_core.c"
#include <stdio.h>
#include <stdlib.h>

static int one_by_one(const uint8_t *b, uint32_t n) { int k = 0; for (uint32_t i = 0; i < 8 * n; i++) k += b[i / 8] >> i % 8 & 1; return k; }
static void random_page(uint8_t b[THREE_PAGE], int percent) { for (int i = 0; i < THREE_PAGE; i++) { b[i] = 0; for (int k = 0; k < 8; k++) b[i] |= (uint8_t)((rand() % 100 < percent) << k); } }        // so many of 100 cells are ones
int main(void)
{
    long n = 0;
    for (uint32_t len = 0; len <= 2 * THREE_PAGE; len++) for (uint32_t from = 0; from < 8; from++) for (int kind = 0; kind < 5; kind++, n++) {
        uint8_t *const all = malloc(from + len + !(from + len)), *const b = all + from;
        for (uint32_t i = 0; i < len; i++) b[i] = kind == 0 ? 0 : kind == 1 ? 0xFF : kind == 2 ? (uint8_t)rand() : kind == 3 ? (uint8_t)(rand() % 40 ? 0xFF : ~(1 << rand() % 8)) : (uint8_t)(rand() % 40 ? 0 : 1 << rand() % 8);
        const int k = ones(b, len), slow = one_by_one(b, len);
        if (k != slow) { printf("FAILED: %u bytes from %u on, kind %d: %d ones, and there are %d\n", len, from, kind, k, slow); return 1; }
        free(all);
    }
    printf("%ld pieces of up to %d bytes: counted by words as one by one\n", n, 2 * THREE_PAGE);
    // Entries, and records of 1.4, with up to eight wrong bits anywhere; and pages that were zeros and are half erased, more and more of them, up to a blank one
    long entries = 0, others = 0;
    for (int k = 0; k < 40000; k++, entries++) {
        three_entry_t e = { .gen = 1 + (uint32_t)rand() % (k % 2 ? 100 : INT32_MAX), .sole = (uint8_t)(rand() % 4) };
        uint8_t b[THREE_PAGE];
        for (int i = 0; i < THREE_LEN; i++) e.content[i] = (uint8_t)rand();
        to_page(b, &e);
        if (k & 2) { wr32(b + 4, OLD); wr32(b + 12, THREE_LEN); memcpy(b + OLD_HEAD, e.content, THREE_LEN); memset(b + OLD_HEAD + THREE_LEN + 4, 0xFF, THREE_PAGE - OLD_HEAD - THREE_LEN - 4); }
        if (k & 4) memset(b + SEAL, 0, 4);
        for (int i = k / 8 % 9; i; i--) b[rand() % THREE_PAGE] ^= (uint8_t)(1 << rand() % 8);
        if (!like_one(b)) { printf("FAILED: an entry with %d wrong bits does not look like one\n", k / 8 % 9); return 1; }
    }
    for (int percent = 0; percent <= 100; percent += 5) for (int k = 0; k < 2000; k++, others++) {
        uint8_t b[THREE_PAGE];
        random_page(b, percent);
        if (like_one(b)) { printf("FAILED: a page of zeros that is half erased, %d of 100 cells, looks like an entry\n", percent); return 1; }
    }
    printf("%ld entries with up to 8 wrong bits look like one, and %ld pages that an erase has left do not\n", entries, others);
    return 0;
}
