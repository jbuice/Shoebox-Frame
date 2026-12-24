// SPDX-License-Identifier: MIT
// The owner's settings, and what has to be kept as safely as they are: whether a list of photos has ever been begun on this frame, and the crashes in a row. All of it is one record,
// in three sectors of which two must agree (docs/DESIGN.md, sections 3 and 4; three_core.h). There are no "usual settings" that would take the place of settings that cannot be read:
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
// comes later, the three copies are put right if a power cut or some damage has left them different: before anything is said about the settings, or what is said now would not be sure to
// hold. If that does not work it is tried again after more and more wake-ups from deep sleep.
void settings_allow(bool on);
bool settings_loaded(void);
void settings_retry(void);                                  // reads them again: call now and then while !settings_loaded()
bool settings_waiting(void);                                // one of the three sectors is in trouble, and what that means is only known after some more wake-ups (see settings_save): four at most

// Changes g_settings. false = unknown key or bad value
bool settings_set(const char *key, const char *value);
// true: g_settings are saved; two copies have been read back. Anything else is false. That does not mean that nothing has changed: nobody can know that after a failure. So everything has
// been read again, and g_settings holds what is in force from now on, the old values or the new ones; or settings_loaded() is false.
// If one of the three sectors does not answer or takes nothing, the two others are all there is, and that may pass. So nothing is saved then, until the frame has slept and woken up four times
// and it is still that sector: a restart, or another sector, begins the count anew. From then on it is taken for broken, and the two others are written one after the other. If the power fails
// just there, nobody knows the settings, and the owner chooses them again. (Only what he asks for is worth that: the count of crashes is not saved then)
bool settings_save(void);
// The usual settings, saved. Only on the owner's request, and only after settings_allow: the one way to go on when nobody knows the settings any more. Answers like settings_save
bool settings_reset(void);
// Does the storage take something and give it back? Tried twice where nothing is needed, also on trial. The settings in force stay as they are, for the version before, too
bool settings_prove(void);
uint32_t settings_generation(void);                         // goes up with every saving. 0 = nobody knows the settings

// Has a list of photos ever been begun on this frame? "No" is something that the installer has written down, never a conclusion from not finding one.
typedef enum { PHOTOS_UNKNOWN, PHOTOS_NONE_YET, PHOTOS_IN_USE } photos_t;
photos_t settings_photos(void);
bool settings_photos_begun(void);                           // NONE YET -> IN USE. true: it is saved, or was already. Only then may a photo be taken. Not tried more than 3 times in a waking period
void settings_photos_wanted(void);                          // somebody wants to send a photo. So it is tried once more, also with a sector that takes nothing, and at once: there is little to lose

// For guard.c: the crashes in a row, and the program that has counted them. Only while settings_loaded(). Another program's crashes are not ours: 0
uint8_t settings_crashes(const char *app);
bool settings_note_crashes(const char *app, uint8_t n);     // app: up to 16 characters

bool settings_usable(const settings_t *s);                  // can these have been saved? Nothing is ever corrected
void sanitize_text(char *dst, const char *src, size_t cap); // drops control characters, quotes and backslashes; cuts at a UTF-8 boundary
