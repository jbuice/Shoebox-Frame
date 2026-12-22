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

typedef enum { TEST_CRASH = 1, TEST_SLEEP = 2, TEST_HANG = 3, TEST_BATTERY_CYCLE = 4, TEST_FAKE_MV = 5, TEST_PINS = 6, TEST_DUE = 7, TEST_BATTERY_WAKE = 8 } app_test_t;
bool app_test(app_test_t what, uint32_t arg);
