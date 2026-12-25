// SPDX-License-Identifier: MIT
// Crash-loop guard. Several crashes in a row, however long each start has lived, put the frame in safe mode: no photo store, no pictures, only the USB
// protocol, so that new firmware can always be installed. The count is kept in RTC memory, which outlives a crash, and, once this version is
// confirmed, in flash, which outlives a power failure too. Before that nothing is written: the storage belongs to the version before.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "guard_core.h"

uint32_t guard_app(void);     // a number that stands for this program, and for no other version of it
uint32_t guard_ran_last(void);// ... the one of the program that ran before this start, as far as anybody can tell. Before guard_early. What is in the memory that outlives a restart may be older (kept_core.h)
void guard_early(void);       // right after the start, before anything that could crash or hang: counts it
// The row of crashes is not over, but this start goes on as a normal one: somebody has pressed the button, then one more crash brings safe mode back. Or its time has come (awake_core.h, "after a row of crashes"):
// then the count stays as it is, so that after a crash it rests at once
void guard_try(bool button);
void guard_rest(void);        // from here on it goes to rest, after so many crashes
bool guard_rest_fails(void);  // ... and that is what it crashes from. Or nobody can count how often
bool guard_settings(void);    // before settings_init. false = that is where the crashes come from: safe mode has to do without the settings
bool guard_boot(void);        // after settings_init; the settings are read in it, see settings_allow. true = stay in safe mode
void guard_adopt(void);       // once this version is confirmed (if it was already, guard_boot has done it): its name and count go into the storage
version_t guard_version(void);                               // looks once more as long as it is not CONFIRMED
// To be called again and again until it says true: this version is confirmed, now or earlier. Until then it is on trial, and a reset returns to the
// previous one. If everything has worked for half a second, the installer's note is there (note.h), and the storage has proven itself, it stays. h is what main.c has
// found just now, for every call anew. If it does not come to that, it returns to the previous version by itself after 10 seconds (does not come back
// then). When it cannot be found out whether this version is on trial, it restarts after 10 seconds as after a crash; four times lead to safe mode.
bool guard_confirm_update(health_t h, uint32_t up_ms);
void guard_give_up(health_t h) __attribute__((noreturn));    // this version cannot work at all: the same end at once
void guard_drawing(bool on);  // a picture change is running, begun and not yet recorded as ended: see BOOT_DRAWING
void guard_healthy(void);     // the firmware has proven itself, at a computer: clears the crash count. (The proof on battery is the sleep: guard_early looks at that)
void guard_clear(void);       // leave safe mode at the next boot
uint8_t guard_count(void);
// false = this may be the thousandth crash in a row: the supply has broken down so far that RTC memory has forgotten the count, and the storage cannot be read, or does not take it.
// Then the frame sleeps before it does by itself what may have been the reason. After that RTC memory counts again
bool guard_remembers(void);
