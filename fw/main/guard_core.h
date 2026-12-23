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

// An update counts as good only when everything works that is needed to repair a bad one, and to keep the photos.
typedef struct { bool store, settings, tasks, usb; } health_t;
typedef enum { UPDATE_KEEP, UPDATE_WAIT, UPDATE_GO_BACK } update_t;
static inline update_t update_decide(health_t h, uint32_t up_ms, bool going_to_sleep)
{
    if (h.store && h.settings && h.tasks && h.usb) return UPDATE_KEEP;
    return up_ms > 10000 || going_to_sleep ? UPDATE_GO_BACK : UPDATE_WAIT;
}
