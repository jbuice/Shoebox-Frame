// SPDX-License-Identifier: MIT
// Memory that outlives a restart (RTC_NOINIT_ATTR): crashes, watchdogs, software and USB resets leave it alone, after a power failure it is
// random. Each such block begins with `magic`, a number that stands for its layout, and ends with `check`, a sum over everything before it.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

static inline uint32_t kept_sum(const void *p, size_t n)       // FNV-1a
{
    uint32_t h = 2166136261u;
    for (const uint8_t *b = p; n--; b++) h = (h ^ *b) * 16777619u;
    return h;
}
#define KEPT_SUM(k)      kept_sum(&(k), offsetof(__typeof__(k), check))
#define KEPT_OK(k, m)    ((k).magic == (m) && (k).check == KEPT_SUM(k))
#define KEPT_SEAL(k, m) do { (k).magic = (m); (k).check = KEPT_SUM(k); } while (0)

// What no crash may take along, not even one in the middle of writing it, is there twice. The older copy is written first, and it only counts when its magic number is back, at the very end; until then the
// other one counts. Then that one is written as well: so if one of them is damaged later nothing is lost, not even the last word. `app` is the program that has written it (guard_app). This memory outlives an
// update as well, and the way back: a copy counts only if it is from the program that ran last (guard_ran_last). Otherwise some other one has run since, and what is in here is over, however right its sum may
// be. A change of the layout, or of what a field means, needs another magic number.
typedef struct { uint32_t magic, no, app, check; } kept_head_t;
#define KEPT_TWICE(t) (2 * (sizeof(kept_head_t) + (sizeof(t) + 7) / 8 * 8) / 8)      // so many uint64_t
#ifndef KEPT_STEP                                                                    // (a test has a look at the memory here)
#define KEPT_STEP() __asm__ volatile("" ::: "memory")                                // what is before it has been written before anything after it
#endif
static inline kept_head_t *kept_copy(uint64_t *m, size_t n, int k) { return (kept_head_t *)(void *)(m + (size_t)k * (sizeof(kept_head_t) + (n + 7) / 8 * 8) / 8); }
static inline uint32_t kept_check(const kept_head_t *h, size_t n) { return (kept_sum(h + 1, n) ^ h->no) * 16777619u ^ h->app; }
static inline int kept_newest(uint64_t *m, uint32_t magic, uint32_t app, size_t n)       // 0 or 1; -1 = neither of them counts
{
    int best = -1;
    for (int k = 0; k < 2; k++) {
        const kept_head_t *h = kept_copy(m, n, k);
        if (h->magic == magic && h->app == app && h->check == kept_check(h, n) && (best < 0 || (int32_t)(h->no - kept_copy(m, n, 0)->no) > 0)) best = k;
    }
    return best;
}
static inline bool kept_get(uint64_t *m, uint32_t magic, uint32_t app, void *to, size_t n)
{
    const int k = kept_newest(m, magic, app, n);
    if (k >= 0) memcpy(to, kept_copy(m, n, k) + 1, n);
    return k >= 0;
}
static inline void kept_put(uint64_t *m, uint32_t magic, uint32_t app, const void *from, size_t n)
{
    const int newest = kept_newest(m, magic, app, n);
    const uint32_t no = newest < 0 ? 0 : kept_copy(m, n, newest)->no + 1;
    for (int i = 0, k = newest == 0; i < 2; i++, k = !k) {
        kept_head_t *h = kept_copy(m, n, k);
        h->magic = 0; KEPT_STEP();
        h->no = no; h->app = app; memcpy(h + 1, from, n); h->check = kept_check(h, n); KEPT_STEP();
        h->magic = magic; KEPT_STEP();
    }
}
