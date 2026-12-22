// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define GUARD_LIMIT 4   // crashes in a row

typedef enum { BOOT_NORMAL, BOOT_CRASH, BOOT_POWER_ON } guard_reason_t;
typedef struct { uint8_t count; bool safe; } guard_result_t;

static inline guard_result_t guard_decide(uint8_t count, guard_reason_t why, bool new_firmware)
{
    if (new_firmware) count = 0;
    if (why == BOOT_CRASH && count < 255) count++;
    // Power removed and restored, or the button pressed while asleep: allow one normal attempt, one more crash brings safe mode back.
    if (why == BOOT_POWER_ON && count >= GUARD_LIMIT) count = GUARD_LIMIT - 1;
    return (guard_result_t){ .count = count, .safe = count >= GUARD_LIMIT };
}
