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
// true = written, and the next start will find it, together with all other values. false = refused (before settings_allow, or while the saved settings cannot
// be used), or it failed: then all values are as they were. Only when the flash stops answering in the middle it is open whether the new value counts; then
// settings_loaded() is false too, until settings_retry has read what is there. After three failures in a row it is refused, too, except for the owner's settings:
// until one of those has been saved, or until the next restart (a wake-up from deep sleep is none).
// The keys that can be written are listed in settings.c. Each change erases one sector; writing what is already there costs nothing.
bool cfg_set(const char *key, const void *buf, size_t len);

// Before settings_init: must there be something in the storage? Every version writes its own name there at its first start, before there is a list of photos. So where
// such a list exists, storage in which nothing is to be found cannot be read. It is not "never written".
void settings_expect(bool something);
void settings_init(void);                                   // partition "cfg"; before all that follows. Reads only
// Writing. Off after the start: a version on trial cannot change the settings, whatever command arrives or whatever mistake it has. guard.c
// switches it on when this version is confirmed. Then, or when the settings are loaded if that comes later, what a power cut has left behind is put away, and a sector
// with a wrong bit, or whose last bit may have been cut off, is written anew: once after a restart, not at every wake-up from deep sleep. The one exception: settings_prove.
void settings_allow(bool on);
// True when the settings in use are exactly the saved ones, and the storage keeps what it is given: a new value of its own is written into a sector in which
// nothing is in force, read back and taken away again. All other values stay as they are, byte for byte. If there is no such sector, the answer is no.
bool settings_prove(void);
void settings_retry(void);                                  // call now and then while !settings_loaded()
// true: g_settings are the owner's settings, as they are in the storage (or none have ever been saved there), also after a saving that failed.
// Settings that are there but cannot be read or make no sense are never corrected or written over; the frame uses the defaults meanwhile.
bool settings_loaded(void);
// The defaults, saved. Only on the owner's request, and only after settings_allow. The one way to go on when the saved settings cannot be read or used.
bool settings_reset(void);
bool settings_set(const char *key, const char *value);      // false = unknown key or bad value
bool settings_save(void);                                   // false = not saved
// Has the photo area had an index of ours before? If that cannot be read the answer is yes.
bool settings_store_used(void);
void settings_mark_store_used(void);
void settings_old_screen(uint32_t *shown, uint32_t *photo); // what version 1.1 had noted about the screen, 0 = nothing
void sanitize_text(char *dst, const char *src, size_t cap); // drops control characters, quotes and backslashes; cuts at a UTF-8 boundary
