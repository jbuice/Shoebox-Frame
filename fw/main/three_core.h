// SPDX-License-Identifier: MIT
// One small record in three sectors of the flash, of which two must agree: docs/DESIGN.md, section 3. No ESP-IDF calls: the host tests run it on a simulated flash.
//
// A copy counts if its checksum is right, and if there is a second good copy with the same mark. Of these the one with the higher generation is in force. Otherwise nobody knows the record:
// then nothing is written, and it is read again later. What cannot be read, is blank, or reads differently each time is never more than "no good copy here".
//
// Why an older record can never pass for the newest one: something is said about a record only when two copies of it have been read back, and from then on they are only written over by
// newer ones. So of any two good copies at least one is the newest that was ever told, or newer. The two things to keep to are in one function each: needed() says which sector may be
// erased, so that a power cut at any moment leaves two good copies; and three_safe() says whether something may be said about the record. For a saving that was cut off leaves one copy
// of the new record next to two of the old one: if that one were lost, the old one would be back.
//
// The mark says where a record comes from, and every later one has it from the one before. It is a new one whenever the values do not come from the copies that are there: after an older
// version, and when the owner starts over because nobody knows the record. So what was there before, and cannot be read just then or not be erased, never finds a second copy that agrees with
// it, whenever it comes to light, and whatever its generation is.
//
// Before all this there may be the format of an older version. Its values come from the installer's note (note.h). As long as that is the note of the running program only copies with its
// mark count. When there are two of them they do. Before that the values of the note are in force: if there is a first copy, which says the same, and the witness, a sector with that version's
// own values, is still what the note says. For whoever saves something writes over one of the two.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define THREE_SECTOR 4096
#define THREE_NEVER  0
#define THREE_MAYBE  UINT32_MAX
#define THREE_LEN    144              // the content that this version knows. Later ones may append something: such copies are good, and the rest is ignored
#define THREE_MARK   128              // the place of the mark in it, two numbers: the note that the record began with, 0 = it began with three copies from the installer. And which time the
                                      // owner has started over, a number that is a new one each time, 0 = never
#define THREE_ANY    UINT32_MAX       // instead of the first one: he has started over, and there was no note to be read. That counts with every note

typedef struct {                      // sector: 0 to 2. 0 = done
    int (*read)(int sector, uint32_t at, void *to, uint32_t n);
    int (*write)(int sector, uint32_t at, const void *from, uint32_t n);
    int (*erase)(int sector);
} three_flash_t;

typedef struct { uint32_t gen; uint8_t content[THREE_LEN]; } three_copy_t;       // gen 0 = no good copy
typedef struct { uint8_t spare, witness; uint32_t crc; uint8_t content[THREE_LEN]; } three_old_t;             // crc: of all 4096 bytes of the witness. content: as in the first copies

typedef struct {
    three_flash_t f;
    const three_old_t *old;           // what the note says about an older format, NULL = there was none, or there is no note
    bool trial;                       // the running version is on trial: it has not written the first copy yet, and has saved nothing for sure. So the witness alone is enough
    three_copy_t copy[3];             // as they have been read last
    uint32_t claims[3];               // the generation of what is there, or might come to light there one day. THREE_NEVER = nothing but erasing it could make a copy of it, THREE_MAYBE =
                                      // who knows
    bool witness;                     // the witness is what the note says
    three_copy_t now;                 // the record in force, gen 0 = nobody knows it
    bool lost_one;                    // see three_prove: a place that had a copy has not taken another one. Then it is not that one place, then the storage does not work
} three_t;

bool three_read(three_t *t);          // reads everything anew and changes nothing. true: there is a record in force
// May the record in force be told? Yes, if whatever is lost or comes to light later, it stays, or nobody knows it, and no other one takes its place. tried: it could not be put right.
// Then one doubt no longer counts: that a sector might have a good copy although it looks like nothing. It is broken for good
bool three_safe(const three_t *t, bool tried);
bool three_right(const three_t *t);   // nothing has to be put right: all three hold the record in force
int three_odd(const three_t *t);      // the one place, counted from 1, that has neither the record in force nor an older one of the same origin. 0 = there is none, or more than one

// All of these read everything again at the end: whatever has happened, `now` is what a restart would find.
// regardless: one place takes nothing any more, and only two are left. Then these are written over one after the other, although both are needed. If the power fails while one of them is
// blank, nobody knows the record. That is for what the owner has asked for, for he can choose again; and to put right what would otherwise stay unknown for ever. And never before the trouble has
// lasted for long: three_odd() says where it is
bool three_put_right(three_t *t, bool regardless);     // writes the odd copies anew; after an older format also the first ones. true: now it is right
bool three_save(three_t *t, const uint8_t content[THREE_LEN], bool regardless);        // with the mark as it was. true: two copies have been read back. false: `now` may be the old record,
                                                                                       // the new one, or none. regardless is for a place that was known to be bad before
bool three_prove(three_t *t);         // the storage takes something and gives it back: twice, where nothing is needed; a good copy of the record in force stays there
bool three_start_over(three_t *t, const uint8_t content[THREE_LEN]);     // the owner gives up what nobody knows. With a mark that no sector has, as far as they can be read: the second number
                                                                         // is counted up until that is so
