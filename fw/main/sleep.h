// SPDX-License-Identifier: MIT
// Deep sleep, and noticing a USB cable while asleep.
//
// The board has no wire that tells the chip about USB power. While asleep, a tiny routine in RTC memory runs every few
// seconds for about a millisecond: it switches weak pull-ups onto the two USB data lines. A USB host pulls both lines
// down with 15 kOhm resistors, an open plug leaves them high. Only when a host seems to be there does the firmware start.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define USB_POLL_S 8

typedef enum { WAKE_RESET, WAKE_BUTTON, WAKE_TIMER, WAKE_USB } wake_t;

typedef struct {
    uint32_t polls;          // short checks during the last sleep
    uint32_t false_alarms;   // in a row: lines looked like a host but none answered
    uint8_t lines;           // last probe: bit 0 = D-, bit 1 = D+ (0 = pulled down by a host)
    uint32_t stub_us;        // CPU time of the last check
} sleep_info_t;

wake_t sleep_wake_reason(void);
sleep_info_t sleep_info(void);
void sleep_usb_result(bool host_found);              // after WAKE_USB: was there really a host?
uint64_t sleep_now_us(void);                         // clock that keeps running in deep sleep
// due_us: next automatic picture change on that clock, 0 = none. Does not return.
void sleep_enter(uint64_t due_us) __attribute__((noreturn));
void sleep_plain(uint32_t seconds) __attribute__((noreturn));   // safe mode: timer and button only
