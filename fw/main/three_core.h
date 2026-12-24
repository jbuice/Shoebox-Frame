// SPDX-License-Identifier: MIT
// One small record in three sectors of the flash, of which two must agree: docs/DESIGN.md, section 3. No ESP-IDF calls: the host tests run it on a simulated flash.
//
// A copy counts if its checksum is right. With two good copies the one with the higher generation is in force. With fewer nobody knows the record: then nothing is written, and it is
// read again later. What cannot be read, is blank, or reads differently each time is never more than "no good copy here".
//
// Why an older record can never pass for the newest one: something is said about a record only when two copies of it have been read back, and from then on they are only written over by
// newer ones. So of any two good copies at least one is the newest that was ever told, or newer. The two things to keep to are in one function each: needed() says which sector may be
// erased, so that a power cut at any moment leaves two good copies; and three_safe() says whether something may be said about the record. For a saving that was cut off leaves one copy
// of the new record next to two of the old one: if that one were lost, the old one would be back.
//
// Before all this there may be the format of an older version. Its values come from the installer's note (note.h), and they are in force as long as the witness, a sector with that
// version's own values, is still what the note says. For the first saving goes over the witness, or it does not take place. So as long as it is there, nothing has been saved since.
// An earlier trial that went back may have left a copy with older values. It must not win if the witness is lost or cannot be read: so the first copies get a generation above everything
// that is there, and above a number that the note gives for that; and what cannot be read is erased before they are written.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define THREE_SECTOR 4096
#define THREE_NEVER  0
#define THREE_MAYBE  UINT32_MAX
#define THREE_LEN    144              // the content that this version knows. Later ones may append something: such copies are good, and the rest is ignored

typedef struct {                      // sector: 0 to 2. 0 = done
    int (*read)(int sector, uint32_t at, void *to, uint32_t n);
    int (*write)(int sector, uint32_t at, const void *from, uint32_t n);
    int (*erase)(int sector);
} three_flash_t;

typedef struct { uint32_t gen; uint8_t content[THREE_LEN]; } three_copy_t;       // gen 0 = no good copy
typedef struct { uint8_t spare, witness; uint32_t crc, above; uint8_t content[THREE_LEN]; } three_old_t;      // crc: of all 4096 bytes of the witness. above: a number that earlier notes
                                                                                                             // did not come up to

typedef struct {
    three_flash_t f;
    const three_old_t *old;           // what the note says about an older format, NULL = there was none, or there is no note
    three_copy_t copy[3];             // as they have been read last
    uint32_t claims[3];               // the generation of what is there, or might come to light there one day. THREE_NEVER = nothing but erasing it could make a copy of it, THREE_MAYBE =
                                      // who knows
    bool witness;                     // the witness is what the note says: the record in force is that of the note
    three_copy_t now;                 // the record in force, gen 0 = nobody knows it
} three_t;

bool three_read(three_t *t);          // reads everything anew and changes nothing. true: there is a record in force
// May the record in force be told? Yes, if whatever is lost or comes to light later, it stays, or nobody knows it, and no other one takes its place. tried: it could not be put right.
// Then one doubt no longer counts: that there might be more in a sector than what it shows now, which is nothing like a copy. It is broken for good
bool three_safe(const three_t *t, bool tried);
bool three_right(const three_t *t);   // nothing has to be put right: two copies of the record in force, and the third one is good, too

// All of these read everything again at the end: whatever has happened, `now` is what a restart would find.
bool three_put_right(three_t *t);     // writes the odd copies anew; after an older format also the first ones. true: now it is right
bool three_save(three_t *t, const uint8_t content[THREE_LEN]);       // true: two copies have been read back. false: `now` may be the old record, the new one, or none
bool three_prove(three_t *t);         // the storage takes something and gives it back: twice, where nothing is needed; a good copy of the record in force stays there
bool three_start_over(three_t *t, const uint8_t content[THREE_LEN], uint32_t above);   // the owner gives up what nobody knows. The new generation is far above all known ones and `above`
