// SPDX-License-Identifier: MIT
// Crash-loop guard. Several crashes in a row put the frame in safe mode: no panel, no sleep while USB is connected, only
// the USB protocol, so that new firmware can always be installed.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "guard_core.h"

bool guard_boot(void);        // call first; true = stay in safe mode
void guard_confirm_update(void);   // main loop and USB work: from now on a reset no longer returns to the previous version
void guard_healthy(void);     // the firmware has proven itself: also clears the crash count
void guard_clear(void);       // leave safe mode at the next boot
uint8_t guard_count(void);
