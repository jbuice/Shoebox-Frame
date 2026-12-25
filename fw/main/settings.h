// SPDX-License-Identifier: MIT
// The owner's settings, and what has to be kept as safely as they are: whether a list of photos has ever been begun on this frame, and the crashes in a row. All of it is one record,
// kept as a log in three places (docs/DESIGN.md, sections 3 and 4; three_core.h). There are no "usual settings" that would take the place of settings that cannot be read:
// a frame gets its first ones from the installer. Either they are known, or the frame says that they are not.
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
} settings_t;                  // The same bytes in the flash, in the installer's note, and in the page (web/src/note.js). What is new goes into the record behind it

_Static_assert(sizeof(settings_t) == 104 && offsetof(settings_t, local) == 40, "no padding");

// In force while settings_loaded() says true. Otherwise nobody knows the settings, and this must not be used, or be told to anybody. It then holds values that change nothing (no
// automatic change, no random order, no mark, no name), so that a mistake is harmless; they are not the owner's, and not usual ones either.
extern settings_t g_settings;

void settings_init(void);                                   // before all that follows. Says only where they are. Without it nothing is read, and nobody knows the settings
// What this version may do with them. guard_boot says that, and only then they are read for the first time: true = it is confirmed. false = it is on trial, or nobody knows: then it
// cannot change them, whatever command arrives or whatever mistake it has. guard.c switches it on when this version is confirmed later. Then, or when the settings can be read if that
// comes later, it is made sure that every later start finds the same, if a power cut or some damage has left that open: before anything is said about the settings. Said once more it puts
// the three places in order, if there is something to do since the last time
void settings_allow(bool on);
bool settings_loaded(void);                                 // they are settled: the next start finds them as well
void settings_retry(void);                                  // reads them again: call now and then while !settings_loaded()

// Changes g_settings. false = unknown key or bad value
bool settings_set(const char *key, const char *value);
// true: g_settings are saved, and no later start finds anything else. One place out of order does not matter for that. false: they are not. Then everything has been read again, and g_settings
// holds what is in force from now on: the old values, which stay so, or in rare cases the new ones; or settings_loaded() is false, until it is clear again which ones
bool settings_save(void);
// The usual settings, saved. Only on the owner's request, and only after settings_allow: the one way to go on when nobody knows the settings any more. Answers like settings_save
bool settings_reset(void);
// Does the storage take something and give it back? Tried twice where nothing is needed, also on trial. The settings in force stay as they are, for the version before, too
bool settings_prove(void);
uint32_t settings_generation(void);                         // goes up with every saving, and when a place is renewed. 0 = nobody knows the settings
int settings_places(void);                                  // so many of the three places are in order, as far as the last look has shown. 0 = nobody knows the settings

// Has a list of photos ever been begun on this frame? "No" is something that the installer has written down, never a conclusion from not finding one.
typedef enum { PHOTOS_UNKNOWN, PHOTOS_NONE_YET, PHOTOS_IN_USE } photos_t;
photos_t settings_photos(void);
bool settings_photos_begun(void);                           // NONE YET -> IN USE. true: it is saved, or was already. Only then may a photo be taken. Not tried more than 3 times in a waking period
void settings_photos_wanted(void);                          // somebody wants to send a photo. So it is tried once more

// From which number on a list of photos counts: one with a lower number is from before the owner has deleted everything, and never counts again, whatever can be read one day (docs/DESIGN.md,
// section 5). 0 = not known. While nobody knows the settings it is what they said last, as long as the frame only sleeps and wakes up
uint32_t settings_list_from(void);
// true: it is saved, or was already; it never goes down. asked: the owner has just deleted everything, and waits for the answer. Else it is tried once in a waking period at most, later less often, and only while all three
// places are in order. What cannot be saved like that is not lost: the next settings_save or settings_reset takes it along
bool settings_list_begins(uint32_t number, bool asked);

// For guard.c: the crashes in a row, and the program that has counted them. Only while settings_loaded(). Another program's crashes are not ours: 0
uint8_t settings_crashes(const char *app);
bool settings_note_crashes(const char *app, uint8_t n);     // app: up to 16 characters

bool settings_usable(const settings_t *s);                  // can these have been saved? Nothing is ever corrected
void sanitize_text(char *dst, const char *src, size_t cap); // drops control characters, quotes and backslashes; cuts at a UTF-8 boundary
