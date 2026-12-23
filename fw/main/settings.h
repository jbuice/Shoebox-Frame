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

typedef struct {               // what is on the glass; kept in flash because e-paper outlives power
    uint32_t shown_id;         // photo id or SHOWN_* below, 0 = unknown; while refreshing = the picture being drawn
    uint32_t last_photo;       // last photo on screen, for "next" and for returning from the info screen
    uint8_t refreshing;        // 1 while a refresh runs: still set at boot = the last refresh was cut off
    uint8_t cut_off;           // refreshes cut off in a row
    uint8_t pad[2];
} shown_t;
#define SHOWN_INFO    0xFFFFFFFEu
#define SHOWN_WELCOME 0xFFFFFFFDu

_Static_assert(sizeof(settings_t) == 104 && offsetof(settings_t, local) == 40, "no padding: append new fields");
extern settings_t g_settings;
extern shown_t g_shown;

void settings_init(void);                                   // NVS partition "cfg"; must be the first call
bool settings_ok(void);                                     // false: the storage cannot be used, everything is a default
bool settings_reset(void);                                  // erase it and start with defaults; only on the owner's request
bool settings_set(const char *key, const char *value);      // false = unknown key or bad value
bool settings_save(void);                                   // false = not saved
bool shown_save(void);
bool cfg_get(const char *key, void *buf, size_t len);       // leaves buf alone if missing or longer; a shorter one fills the start
bool cfg_set(const char *key, const void *buf, size_t len);
void sanitize_text(char *dst, const char *src, size_t cap); // drops control characters, quotes and backslashes; cuts at a UTF-8 boundary
