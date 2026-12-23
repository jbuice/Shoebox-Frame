// SPDX-License-Identifier: MIT
// Deep sleep. Only the button and the timer of the next picture change wake the frame up; nothing runs in between.
//
// The board has no wire that tells the chip about USB power (see docs/DEVELOPER.md), so after plugging in the cable the
// owner presses the button once. After such a wake-up a single look at the two USB data lines, 0.1 ms long, tells
// whether a computer is there: its 15 kOhm resistors hold both lines low, an open plug leaves them high.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { WAKE_RESET, WAKE_BUTTON, WAKE_TIMER } wake_t;

typedef struct {
    uint8_t lines;           // USB data lines at the last wake-up: bit 0 = D-, bit 1 = D+ (0 = held low by a computer)
    uint8_t lines_driven;    // the same with the chip's strong D+ pull-up on: shows that "high" can be read at all
    uint32_t check_us;       // how long that look took
    uint32_t boot_ms;        // from the wake-up to the start of the application
    uint32_t awake_ms;       // application time of the previous waking period, from start to deep sleep
    uint32_t light_ms;       // part of it spent in light sleep
    uint32_t wakes;
    uint32_t cal_sleep, cal_cold;   // oscillator as measured before and after the last deep sleep (clock_core.h)
    int32_t fix_ms;          // how far that moved the clock
} sleep_info_t;

void sleep_init(void);                               // once, first thing after the start
wake_t sleep_wake_reason(void);
bool sleep_computer_likely(void);                    // after a wake-up: are the data lines held low?
sleep_info_t sleep_info(void);
void sleep_add_light(uint32_t ms);                   // light sleep during this waking period
uint64_t sleep_now_us(void);                         // clock that keeps running in deep sleep
// due_us: next automatic picture change on that clock, 0 = none (button only). Does not return.
void sleep_enter(uint64_t due_us) __attribute__((noreturn));
