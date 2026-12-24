// SPDX-License-Identifier: MIT
// The installer's note: docs/DESIGN.md, section 4. Whoever puts a program on a frame leaves a note in the last sector of its half: for which frame and which program it is, and what
// the version before has last said about photos and settings. A new version keeps itself only with its note, and only if everything is at least as new as that.
#pragma once
#include "settings.h"

enum { NOTE_FIRST = 1, NOTE_UPDATE = 2 };        // a first installation, or an update
#define NOTE_NOWHERE 255                         // spare, witness: the settings have the present format already
typedef struct {
    uint16_t kind;
    uint32_t records, photos, erasing;           // the generation of the photo list, the number of photos, and how many were still to be erased. 0 for a first installation
    uint32_t witness_crc, settings_gen;          // the generation of the settings if they have the present format, else 0
    uint8_t spare, witness;                      // sectors of the settings, 0 to 2: one that the version before does not need, and one that holds its values. Or both NOTE_NOWHERE
    settings_t settings;                         // as the version before has told them
    uint32_t sum;                                // the checksum of all this, which also stands for this note: two that differ in anything have different ones
} note_t;

// The note of the running program, on this frame, read from the flash each time. NULL: there is none that proves itself, or it cannot be read just now.
const note_t *note_get(void);
