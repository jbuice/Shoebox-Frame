// SPDX-License-Identifier: MIT
// Crash-loop guard. Several crashes in a row put the frame in safe mode: no panel, no photo store, only the USB protocol,
// so that new firmware can always be installed. The count is kept in flash and in RTC memory, so it works with broken settings.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "guard_core.h"

bool guard_boot(void);        // call first; true = stay in safe mode
version_t guard_version(void);                               // looks once more as long as it is not CONFIRMED
// A new version is on trial until this has been called with everything in order: until then a reset returns to the previous
// one. When something needed is broken it returns to the previous version by itself (does not come back then). When it cannot be
// found out whether this version is on trial, it restarts after 10 seconds as after a crash; four times lead to safe mode.
bool guard_confirm_update(health_t h, uint32_t up_ms, bool going_to_sleep);   // true = confirmed, now or earlier
void guard_healthy(void);     // the firmware has proven itself: clears the crash count
void guard_clear(void);       // leave safe mode at the next boot
uint8_t guard_count(void);
