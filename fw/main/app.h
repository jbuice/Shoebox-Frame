// SPDX-License-Identifier: MIT
// What the USB commands (and later a WiFi transport) can ask the application to do.
#pragma once
#include <stdbool.h>
#include <stdint.h>

void app_show(uint32_t id);                // this photo
void app_show_info(void);
void app_step(int n);                      // +1 next, -1 previous
void app_photos_changed(void);             // after delete, clear
void app_record(void);                     // if a drawing has just ended, that is written down now
void app_plan(bool clock);                 // other settings may be in force now, clock: or another time. The next automatic change follows them
uint32_t app_shown(void);                  // on the screen: photo id or SHOWN_*, 0 = not known for sure
uint32_t app_pending(void);                // being drawn or waiting for it: the same, 0 = none
bool app_drawing(void);                    // begun and not yet recorded as ended
int32_t app_next_change_s(void);           // seconds to the next automatic change, -1 = off
int32_t app_again_s(void);                 // after a row of crashes: seconds until the frame tries a normal start by itself, -1 = there is no such row
bool app_safe_mode(void);
const char *app_wake_name(void);
int app_battery_mv(void);
bool app_battery_locked(void);
uint32_t app_deferred(void);               // picture changes left out in a row, because the battery was low or could not be measured
bool app_update_confirmed(void);           // false: this version is, or may be, on trial: nothing may be changed yet
// The way into the chip's loader (DESIGN.md, section 9). true: the panel is off, everything is written down, and for so many seconds, or until the computer goes, nothing begins: no
// drawing, no erasing, no change; button and timer wait. false: not idle yet, ask again; meanwhile nothing new begins. 0 = let go
bool app_hold(uint32_t seconds);
uint32_t app_held(void);                   // seconds left, 0 = not held
void app_sleep_now(uint32_t seconds) __attribute__((noreturn));   // bench
void app_set_due(uint32_t seconds);                               // bench
