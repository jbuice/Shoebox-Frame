// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define GUARD_LIMIT 4   // crashes in a row: safe mode
#define GUARD_DEAD  8   // not even safe mode works: it rests before anything else is touched, until the button is pressed or its time for another try has come, later and later (awake_core.h, "after a row of crashes")
#define GUARD_DEAD_USB 16   // the same while a computer seems to be there, which might repair it. One that is switched off and gives no power looks the same

// BOOT_DRAWING: a crash while a picture change was running, also one that the panel's watch (display.h) has ended. The photo memory counts those
// (glass.stuck), and after SHOW_STUCK_MAX of them there is one drawing a day by itself. So they are never the last step to safe mode, where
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

// The settings have a copy of the count, as a reserve for the memory that outlives restarts, in case that gets lost. Each saving wears the flash. With a bad contact at the button, or a reason that comes and goes, the count goes
// up and down again thousands of times a day, and that can last for weeks. So only what the reserve is good for goes there. With that memory: that there is a row, from the second crash to safe mode. Without it nobody else can
// count, so every crash, as long as the number still changes anything (the pauses grow with it, see row_look in awake_core.h).
// That a row is over has to wait (guard_calm). For a day as long as that memory stays, for until then it knows better, and if it gets lost sooner the next crash counts on from the old number. But once it has been lost, only until
// it has stayed for 50 minutes, less than there is between two pictures: else crashes that take it along now and then, and have good starts between them, would add up to a row, and the frame would rest for days.
// That makes 4 savings a day at most, and 5 more for each time that this memory is lost; and if that comes again and again, sooner than after 50 minutes, GUARD_NOTED_MOST in all
// -> what the settings have to say from now on. The same as `noted`: nothing is saved
#define GUARD_NOTED_MOST (GUARD_DEAD_USB + 4)
#define GUARD_CALM_US (24 * 3600 * 1000000ull)
#define GUARD_CALM_NEW_US (3000 * 1000000ull)
static inline bool guard_calm(uint64_t us, bool lost) { return us >= (lost ? GUARD_CALM_NEW_US : GUARD_CALM_US); }      // so long nothing has been saved. lost: since that memory has begun anew
static inline uint8_t guard_note(uint8_t count, uint8_t noted, bool lost, bool calm)
{
    const uint8_t most = lost ? GUARD_NOTED_MOST : GUARD_LIMIT, n = count < most ? count : most;
    if (n > noted && (lost || n > 1)) return n;
    return !count && noted > 1 && calm ? 0 : noted;
}

// An update counts as good only when everything works that is needed to repair a bad one, and to keep the photos.
typedef struct { bool store, settings, tasks, usb; } health_t;
#define TRIAL_MIN_MS 500     // for so long everything has to work without a break before a new version is kept. It stays awake for that, whatever else there is to do
#define TRIAL_CHECKS 10      // ... and is looked at so often in this time
#define TRIAL_GAP_MS 250     // with no longer time between two looks: nobody has seen what was in it
#define TRIAL_MAX_MS 10000   // if it has not come to that by then, it goes back
typedef enum { UPDATE_WAIT, UPDATE_PROVE, UPDATE_KEEP, UPDATE_GO_BACK } update_t;
typedef struct { uint32_t since_ms, last_ms, checks; bool proven; } trial_t;       // the present time without a fault: when it began, the last look, and how many there were. {0} at the start
// One look. good: everything works, and that is certain. Whatever is missing or not known begins the time anew, and with it the proof of the storage. The end of the trial comes first:
// what is good too late is not good enough.
static inline update_t update_decide(trial_t *t, bool good, uint32_t up_ms)
{
    if (up_ms > TRIAL_MAX_MS) return UPDATE_GO_BACK;
    if (!good || (t->checks && up_ms - t->last_ms > TRIAL_GAP_MS)) *t = (trial_t){ 0 };
    if (!good) return UPDATE_WAIT;
    if (!t->checks++) t->since_ms = up_ms;
    t->last_ms = up_ms;
    if (t->checks < TRIAL_CHECKS || up_ms - t->since_ms < TRIAL_MIN_MS) return UPDATE_WAIT;
    return t->proven ? UPDATE_KEEP : UPDATE_PROVE;
}
// The storage has proven itself, and it is so late now. The next look decides: it is one more with fresh readings, and it must not come later than others.
static inline void update_proven(trial_t *t, uint32_t up_ms) { t->proven = true; t->last_ms = up_ms; }

// What the loader's records say about the running version. UNKNOWN = they cannot be read, or say something that a running version
// cannot be. Then nothing is changed on the frame: it may be on trial.
typedef enum { VERSION_UNKNOWN, VERSION_TRIAL, VERSION_CONFIRMED } version_t;
