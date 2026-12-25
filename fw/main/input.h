// SPDX-License-Identifier: MIT
// Button, status light and battery reading (the button and the battery share one pin).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "power_core.h"

typedef enum { BTN_NONE = 0, BTN_SHORT, BTN_LONG, BTN_VERY_LONG } button_event_t;

// false = out of memory. Measures the battery if the button is up. was_stuck: as input_button_stuck said before the sleep. for_a_minute: see BTN_MINUTE_MS
bool input_init(bool woke_by_button, bool was_stuck, bool for_a_minute);
int input_battery_now(void);                 // a fresh measurement, -1 = not possible (button down, or it failed three times)
button_event_t input_get(TickType_t wait);
bool input_button_down(void);                // false also when it is stuck
bool input_idle(void);                       // not pressed (or stuck), and no event waiting to be fetched
bool input_button_stuck(void);               // held for longer than any gesture; ends with the release
bool input_look(void);                       // is it down at this moment? With the pull-up, also before input_init. Takes some milliseconds
void led_blink(int times);                   // blocks 200 ms per blink
void input_flash(int times);                 // also before input_init: one short flash, or several clear ones, a fifth of a second for each
