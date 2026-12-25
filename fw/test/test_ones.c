// SPDX-License-Identifier: MIT
// three_core.c counts the ones of a page by words. That says the same as counting them one by one: whatever is in it, for every length up to two pages, and wherever it begins. (The function is its own, so the
// file is included here.) Each piece is exactly as long as it says: so a byte too many is found out, see run.sh
#include "../main/three_core.c"
#include <stdio.h>
#include <stdlib.h>

static int one_by_one(const uint8_t *b, uint32_t n) { int k = 0; for (uint32_t i = 0; i < 8 * n; i++) k += b[i / 8] >> i % 8 & 1; return k; }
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
    return 0;
}
