// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "schedule_core.h"

#define NAME_MAX_LEN 32

typedef struct {
    uint32_t interval_s;       // automatic picture change: see interval_ok(), 0 = off
    uint8_t shuffle;           // 1 = random order
    uint8_t battery_mark;      // 1 = draw a small mark on the picture when the battery is low
    char name[NAME_MAX_LEN];   // UTF-8, zero terminated
    uint16_t daily_min;        // "daily": minutes after midnight, local time
    local_time_t local;
    // New fields go here, at the end: settings saved by an older version keep their values.
} settings_t;

_Static_assert(sizeof(settings_t) == 104 && offsetof(settings_t, local) == 40, "no padding: append new fields");
extern settings_t g_settings;

// Reading tells three things apart: there, never written (then that is certain), and there but not readable or not usable. The last one is never
// treated like the second.
typedef enum { CFG_OK, CFG_ABSENT, CFG_FAIL } cfg_t;
cfg_t cfg_get(const char *key, void *buf, size_t cap, size_t *len);     // changes nothing. buf is touched only by CFG_OK; longer than cap = CFG_FAIL
// true = written, and the same was read back, and all other values are still there. false = refused (before settings_allow, or while the saved
// settings cannot be used), or it failed: then all values are as they were.
bool cfg_set(const char *key, const void *buf, size_t len);

void settings_init(void);                                   // partition "cfg"; must be the first call. Reads only
// Writing. Off after the start: a version on trial cannot change the settings, whatever command arrives or whatever mistake it has. guard.c
// switches it on when this version is confirmed. The one exception: settings_prove.
void settings_allow(bool on);
// The storage keeps what it is given: writes a new value under a key of its own and reads it back. And the settings in use are the saved ones.
bool settings_prove(void);
void settings_retry(void);                                  // call now and then while !settings_loaded()
// true: the storage works, the saved settings have been read (or none have ever been saved), and the last saving succeeded.
// Settings that are there but cannot be read or make no sense are never corrected or written over; the frame uses the defaults meanwhile.
bool settings_ok(void);
bool settings_loaded(void);                                 // g_settings are the owner's settings, not a substitute
bool settings_reset(void);                                  // erase and start with defaults; only on the owner's request
bool settings_set(const char *key, const char *value);      // false = unknown key or bad value
bool settings_save(void);                                   // false = not saved
// Has the photo area had an index of ours before? If that cannot be read the answer is yes.
bool settings_store_used(void);
void settings_mark_store_used(void);
void settings_old_screen(uint32_t *shown, uint32_t *photo); // what version 1.1 had noted about the screen, 0 = nothing
void sanitize_text(char *dst, const char *src, size_t cap); // drops control characters, quotes and backslashes; cuts at a UTF-8 boundary
