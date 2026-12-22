// SPDX-License-Identifier: MIT
// Button, status light and battery reading (the button and the battery share one pin).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"

typedef enum { BTN_NONE = 0, BTN_SHORT, BTN_LONG, BTN_VERY_LONG } button_event_t;
#define BTN_LONG_MS      1500   // light blinks once: release for the previous picture
#define BTN_VERY_LONG_MS 5000   // light stays on:    release for the info screen

void input_init(bool woke_by_button);        // measures the battery once if the button is up
button_event_t input_get(TickType_t wait);
bool input_button_down(void);
void led_blink(int times);                   // blocks 200 ms per blink
