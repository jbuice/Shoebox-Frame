// SPDX-License-Identifier: MIT
// Deep sleep. Only the button and the timer of the next picture change wake the frame up; nothing runs in between.
// While something presses on the button for good, the release takes the place of the press as wake-up signal.
//
// The board has no wire that tells the chip about USB power (see docs/DEVELOPER.md), so after plugging in the cable the
// owner presses the button once. The USB data lines tell whether a computer is there: its 15 kOhm resistors hold them low,
// an open plug or a phone charger leaves them high. After a wake-up both lines are looked at for 0.1 ms before the USB block
// starts; later sleep_usb_line_held looks at one of them without disturbing the connection.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { WAKE_RESET, WAKE_BUTTON, WAKE_TIMER, WAKE_RELEASE } wake_t;   // RELEASE: a stuck button came free, or the rest is over (AFTER_REST)
                                                                              // TIMER and BUTTON also after the last resort of sleep_enter, where the watchdog was the alarm clock
#define WAKE_NAMES { "reset", "button", "timer", "release" }

typedef struct { uint8_t why, draws; uint16_t boot_ms; uint32_t awake_ms, light_ms; } wake_log_t;
#define WAKE_LOG 6
typedef struct {
    uint8_t lines;           // USB data lines at the last wake-up: bit 0 = D-, bit 1 = D+ (0 = held low by a computer)
    uint8_t lines_driven;    // the same with the chip's strong D+ pull-up on: shows that "high" can be read at all
    uint32_t check_us;       // how long that look took
    uint32_t boot_ms;        // from the wake-up to the start of the application
    uint32_t wakes;
    uint32_t cal_sleep, cal_cold;   // oscillator as measured before and after the last deep sleep (clock_core.h)
    int32_t fix_ms;          // how far that moved the clock
    wake_log_t log[WAKE_LOG];       // the last waking periods, newest first: application time and the part in light sleep
    // switched off for sleeping? Kept over deep sleep so that INFO can tell later
    uint8_t imu_id; bool imu_off;
    bool panel_off;                 // the panel had confirmed its own deep sleep
    bool wake_ok;                   // every wake-up source that was needed could be switched on
    uint32_t arm_fails;             // times in a row that this was not so; survives a crash
} sleep_info_t;

// The end of a waking period that nothing in this program can put off: after so many milliseconds the watchdog that has a clock of its own restarts the chip, also out of
// light sleep, and that counts as a crash. 0 = never. sleep_watch_again: the same time from now on; only a computer that is there may do that. See awake_core.h
void sleep_watch(uint32_t ms);
#define LOADER_MS 9000      // the loader's own watchdog waits for so long (CONFIG_BOOTLOADER_WDT_TIME_MS). In the first steps of the program, until sleep_init is through, this one has to be set to the same: until then nothing
                            // is written down about this start, and the next one takes whatever has ended it for the loader's
void sleep_watch_again(void);
void sleep_init(void);                               // once, at the start
wake_t sleep_wake_reason(void);
wake_t sleep_ended_by(void);                         // the chip's own word about that, also before sleep_init: the button (or its release), the timer, or RESET: it was no deep sleep
bool sleep_was_last_resort(void);                    // it was no wake-up, but the end of the last resort: see sleep_enter
bool sleep_was_deaf(void);                           // the button could not be switched on for that sleep: whoever has pressed it since has not been heard
bool sleep_in_order(void);                           // woken up from a sleep that was entered in order, see sleep_enter
// The account of the time asleep. It is settled as the first thing after the start, and outlives whatever ends this start (sleep.c, settle)
bool sleep_remembers(void);                          // false: the memory about that is gone. How long the chip was away, and whether it slept, nobody knows
uint64_t sleep_slept_us(void);                       // all the deep sleep since the last failure of the supply, up to this start
bool sleep_proven(void);                             // since the last sleep_proof_taken a sleep has ended that was entered in order: also if the start after it came to grief at once
void sleep_proof_taken(void);
void sleep_simulate(wake_t why);                     // bench only
bool sleep_computer_likely(void);                    // at the start: is there a reason to wait for a computer?
bool sleep_usb_line_held(void);                      // right now: does a computer or hub hold the data line low?
sleep_info_t *sleep_info(void);
void sleep_add_draw(void);
// Light sleep, for the time that the panel needs: until this pin is high, somebody presses the button, or a second has passed. USB drops out meanwhile.
void sleep_light(int pin);
uint64_t sleep_now_us(void);                         // clock that keeps running in deep sleep
// What may the button do meanwhile? ON_PRESS: a press wakes the frame; a button that is still down does it by its release. ON_RELEASE: it is held for good, and nothing
// but its release counts. AFTER_REST: for five seconds nothing at all. A bad contact that opens and closes all the time would start the chip each time. Then the timer
// wakes the frame up for WAKE_RELEASE, so that it can go to sleep as usual.
typedef enum { ON_PRESS, ON_RELEASE, AFTER_REST } button_wakes_t;
// due_us: when the timer is to wake the frame, 0 = the button alone. in_order: out of normal operation, which
// proves that this start has come to its proper end (guard_core.h). The panel is put to sleep first if it is not.
// If one of the two cannot be switched on, a restart may put that right: it gets one, which counts as a crash. If it still cannot then, the button alone has to
// do without the timer, or the timer alone, within an hour, without the button. If neither can, the last resort: three tries of light sleep, which has a way of its own to
// wake up by the button, then deep sleep with the watchdog as the alarm clock. It restarts the chip every minute; who holds the button for so long gets the frame back.
void sleep_enter(uint64_t due_us, button_wakes_t button, bool in_order) __attribute__((noreturn));
// The same with as little as possible, before sleep_init, for a program whose starts crash before anybody can count them, or on their way to rest (guard_begin). button: a press ends it as well. again: the last start has not come
// through here, so this one takes the shortest way
void sleep_blind(uint64_t us, bool button, bool again) __attribute__((noreturn));
