// SPDX-License-Identifier: MIT
// Crash-loop guard. Several crashes in a row, however long each start has lived, put the frame in safe mode: no photo store, no pictures, only the USB
// protocol, so that new firmware can always be installed. The count is kept in RTC memory, which outlives a crash, and, once this version is
// confirmed, in flash, which outlives a power failure too. Before that nothing is written: the storage belongs to the version before.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "guard_core.h"

void guard_early(void);       // right after the start, before anything that could crash or hang: counts it
bool guard_settings(void);    // before settings_init. false = that is where the crashes come from: safe mode has to do without the settings
bool guard_boot(void);        // after settings_init; true = stay in safe mode
void guard_adopt(void);       // once this version is confirmed (if it was already, guard_boot has done it): its name and count go into the storage
version_t guard_version(void);                               // looks once more as long as it is not CONFIRMED
// A new version is on trial until this has been called with everything in order: until then a reset returns to the previous
// one. When something needed is broken it returns to the previous version by itself (does not come back then). When it cannot be
// found out whether this version is on trial, it restarts after 10 seconds as after a crash; four times lead to safe mode.
bool guard_confirm_update(health_t h, uint32_t up_ms, bool going_to_sleep);   // true = confirmed, now or earlier
void guard_drawing(bool on);  // a picture change is running, begun and not yet recorded as ended: see BOOT_DRAWING
void guard_healthy(void);     // the firmware has proven itself, see guard_proven: clears the crash count
void guard_clear(void);       // leave safe mode at the next boot
uint8_t guard_count(void);
