// SPDX-License-Identifier: MIT
// Fault injection and simulated battery wake-ups for tests on the bench. Compiled only into the bench build
// (fw/build.sh bench). In a release build every function here is an empty inline and the command does not exist;
// build.sh and tests/device.py check that.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "sleep.h"

#ifdef PICPAK_BENCH
#include "proto_core.h"
#define BENCH 1
wake_t bench_woke(wake_t why);            // before anybody asks why the frame has started: a finger may be behind the timer
void bench_boot(wake_t *why);             // may turn this start into a simulated one, as on battery
bool bench_battery(void);                 // behave as if no computer were connected
bool bench_button(void);                  // the simulated finger, held once or pressing again and again
int bench_adc(int real_mv);               // simulated battery voltage, -1 = measurement fails
bool bench_nvs_fails(bool write);         // called for every read of the settings, and for every write and erase there; may restart the chip in the middle of it
bool bench_ota_fails(void);               // the question whether this version is on trial
bool bench_read_fails(uint32_t off, uint32_t len);     // called for every read of the photo store
bool bench_write_fails(uint32_t off);     // called for every write and erase there; may restart the chip instead, in the middle of it
int bench_panel(void);                    // called once per refresh. 0 = normal, 1 = it reports an error, 2 = it never comes back
bool bench_arm_fails(bool timer);         // switching on a wake-up source reports an error: the timer, or the button
uint32_t bench_limit(uint32_t ms);        // the last watchdog of a simulated waking period, and ...
uint32_t bench_alarm(uint32_t ms);        // ... as the alarm clock: both may come sooner
bool bench_stays(void);                   // there is nothing left to do, and the frame does not go to sleep, as if the program had a fault; or it stands still in here
uint64_t bench_slept_us(void);            // a deep sleep counts as so much more
void bench_sleep(uint64_t *due_us, uint64_t *wake_us);           // a simulated waking period always ends with a timer, or nobody could get the frame back
void bench_last_chance(bool in_order, uint32_t alarm_ms);        // right before deep sleep: the same, whatever the program believes. alarm_ms: so long the watchdog waits before it restarts the chip, 0 = it does not
uint32_t bench_scrub_ms(uint32_t normal); // on battery: so long for erasing per waking period
bool bench_scrub_waits(void);             // while such a time is set, a computer's presence does not erase anything
// false = not a bench command. ack: called before something that does not return
bool bench_command(const proto_frame_t *f, void (*add)(const char *fmt, ...), void (*ack)(void), bool *ok);
#else
#define BENCH 0
static inline wake_t bench_woke(wake_t why) { return why; }
static inline void bench_boot(wake_t *why) { (void)why; }
static inline bool bench_battery(void) { return false; }
static inline bool bench_button(void) { return false; }
static inline int bench_adc(int real_mv) { return real_mv; }
static inline bool bench_nvs_fails(bool write) { (void)write; return false; }
static inline bool bench_ota_fails(void) { return false; }
static inline bool bench_read_fails(uint32_t off, uint32_t len) { (void)off; (void)len; return false; }
static inline bool bench_write_fails(uint32_t off) { (void)off; return false; }
static inline int bench_panel(void) { return 0; }
static inline bool bench_arm_fails(bool timer) { (void)timer; return false; }
static inline uint32_t bench_limit(uint32_t ms) { return ms; }
static inline uint32_t bench_alarm(uint32_t ms) { return ms; }
static inline bool bench_stays(void) { return false; }
static inline uint64_t bench_slept_us(void) { return 0; }
static inline void bench_sleep(uint64_t *due_us, uint64_t *wake_us) { (void)due_us; (void)wake_us; }
static inline void bench_last_chance(bool in_order, uint32_t alarm_ms) { (void)in_order; (void)alarm_ms; }
static inline uint32_t bench_scrub_ms(uint32_t normal) { return normal; }
static inline bool bench_scrub_waits(void) { return false; }
#endif
