// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define GUARD_LIMIT 4   // crashes in a row: safe mode
#define GUARD_DEAD  8   // not even safe mode works: it sleeps until the button is pressed, before anything else is touched
#define GUARD_DEAD_USB 16   // the same while a computer seems to be there, which might repair it. One that is switched off and gives no power looks the same

// BOOT_DRAWING: a crash while a picture change was running, also one that the panel's watch (display.h) has ended. The photo memory counts those
// (glass.stuck), and after SHOW_STUCK_MAX of them nothing is drawn by itself any more. So they are never the last step to safe mode, where
// the photos could not be managed, only because the panel is broken.
typedef enum { BOOT_NORMAL, BOOT_CRASH, BOOT_DRAWING, BOOT_POWER_ON } guard_reason_t;
typedef struct { uint8_t count; bool safe; } guard_result_t;

static inline guard_result_t guard_decide(uint8_t count, guard_reason_t why)
{
    if (why == BOOT_CRASH && count < 255) count++;
    if (why == BOOT_DRAWING && count < GUARD_LIMIT - 1) count++;
    // Power removed and restored, or the button pressed while asleep: allow one normal attempt, one more crash brings safe mode back.
    if (why == BOOT_POWER_ON && count >= GUARD_LIMIT) count = GUARD_LIMIT - 1;
    return (guard_result_t){ .count = count, .safe = count >= GUARD_LIMIT };
}

// What ends a row of crashes? Not time: a start can go wrong after any time. Only the proof that a start has come to its proper end, which is a
// wake-up from a deep sleep that the program had entered in order out of normal operation. A frame at a computer does not sleep: there it has to
// run for well over the time that the panel's watch allows, with no picture change open.
#define GUARD_PROOF_MS 120000
static inline bool guard_proven(bool slept_in_order, bool host, uint32_t up_ms, bool drawing)
{
    return slept_in_order || (host && !drawing && up_ms >= GUARD_PROOF_MS);
}

// An update counts as good only when everything works that is needed to repair a bad one, and to keep the photos.
typedef struct { bool store, settings, tasks, usb; } health_t;
#define TRIAL_MIN_MS 500     // for so long everything has to work without a break before a new version is kept. It stays awake for that, whatever else there is to do
#define TRIAL_CHECKS 10      // ... and is looked at so often in this time
#define TRIAL_MAX_MS 10000   // if it has not come to that by then, it goes back
typedef enum { UPDATE_KEEP, UPDATE_WAIT, UPDATE_GO_BACK } update_t;
typedef struct { uint32_t since_ms, checks; } trial_t;       // the present time without a fault: when it began, and how often that was seen. {0} at the start
static inline update_t update_decide(trial_t *t, health_t h, uint32_t up_ms)
{
    if (!(h.store && h.settings && h.tasks && h.usb)) t->checks = 0;
    else if (!t->checks++) t->since_ms = up_ms;
    if (t->checks >= TRIAL_CHECKS && up_ms - t->since_ms >= TRIAL_MIN_MS) return UPDATE_KEEP;
    return up_ms > TRIAL_MAX_MS ? UPDATE_GO_BACK : UPDATE_WAIT;
}

// What the loader's records say about the running version. UNKNOWN = they cannot be read, or say something that a running version
// cannot be. Then nothing is changed on the frame: it may be on trial.
typedef enum { VERSION_UNKNOWN, VERSION_TRIAL, VERSION_CONFIRMED } version_t;
