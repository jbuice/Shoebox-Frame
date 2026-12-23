// SPDX-License-Identifier: MIT
// Memory that outlives a restart (RTC_NOINIT_ATTR): crashes, watchdogs, software and USB resets leave it alone, after a power failure it is
// random. Each such block begins with `magic`, a number that stands for its layout, and ends with `check`, a sum over everything before it.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static inline uint32_t kept_sum(const void *p, size_t n)       // FNV-1a
{
    uint32_t h = 2166136261u;
    for (const uint8_t *b = p; n--; b++) h = (h ^ *b) * 16777619u;
    return h;
}
#define KEPT_SUM(k)      kept_sum(&(k), offsetof(__typeof__(k), check))
#define KEPT_OK(k, m)    ((k).magic == (m) && (k).check == KEPT_SUM(k))
#define KEPT_SEAL(k, m) do { (k).magic = (m); (k).check = KEPT_SUM(k); } while (0)
