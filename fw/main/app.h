// SPDX-License-Identifier: MIT
// What the USB commands (and later a WiFi transport) can ask the application to do.
#pragma once
#include <stdbool.h>
#include <stdint.h>

void app_show(uint32_t id, bool force);    // photo id, SHOWN_INFO or SHOWN_WELCOME; force = redraw even if already shown
void app_step(int n);                      // +1 next, -1 previous
void app_photos_changed(void);             // after delete, clear, reorder
void app_plan_change(bool fresh);          // plan the next automatic change; fresh = forget the running rhythm
uint32_t app_pending(void);                // photo waiting to be drawn, 0 = none
int32_t app_next_change_s(void);           // seconds to the next automatic change, -1 = off
bool app_safe_mode(void);
const char *app_wake_name(void);
int app_battery_mv(void);
bool app_battery_locked(void);
uint32_t app_deferred(void);               // picture changes left out in a row, because the battery was low or could not be measured
bool app_replacing(void);                  // the photo on the screen has been deleted and still has to be drawn over
bool app_update_confirmed(void);           // false: this version is still on trial, nothing may be changed yet
void app_sleep_now(uint32_t seconds) __attribute__((noreturn));   // bench
void app_set_due(uint32_t seconds);                               // bench
