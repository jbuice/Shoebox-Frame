// SPDX-License-Identifier: MIT
// One small record, kept as a log in three sectors of the flash, the places. No ESP-IDF calls: the host tests run it on a simulated flash.
//
// Every page of a place holds one entry, in the order of time. An entry is prepared on at least two places, read back, and only then sealed; so a saving that was cut off can be told from one that
// was done. What is in force is settled when two places have it as their last word, or the one place that it names itself. Only then anything is said about it. Otherwise either exactly one place
// could know something newer: then it is right, and has to be settled first. Or nobody knows: then nothing is written, and it is read again later. No number of tries or restarts stands for a
// proof.
//
// Nothing is written over or erased except by a renewal, and that is announced in an entry before: which place, since when what it holds is given up, and how often in a row it has been tried.
// The entry that takes the place in again closes it. A place that could only not be read is left alone, for it may have the best copy one moment later.
//
// The rules were tried out on a model before this was written, millions of lives long, with trouble at every access. Each of them is there because something went wrong without it. So none of
// them is as odd as it looks. Whoever changes something here takes those tests again from the branch test-archive (fw/test/run.sh there) and runs them.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define THREE_PAGE   256
#ifndef THREE_PAGES                   // (the tests in the branch test-archive that go through every case take less of everything in here)
#define THREE_PAGES  15               // so many pages of a place hold entries, the last one is for tests of the place
#endif
#ifndef THREE_SECTOR
#define THREE_SECTOR 4096
#endif
#ifndef THREE_TRIES
#define THREE_TRIES  4                // so often in a row a renewal may fail, then the next try comes later and later: after THREE_PAUSE starts, then after twice as many, up to THREE_LONGEST
#define THREE_PAUSE  8
#define THREE_LONGEST 1024
#endif
#define THREE_LEN    144              // the content that this version knows. Later ones may append something: such entries are good, and the rest is ignored
#define THREE_MARK   128              // the place of the mark in it, two numbers that say where the record comes from: the note that it began with, 0 = it began with three entries from the
                                      // installer. And which time the owner has started over, a number that is a new one each time, 0 = never
#define THREE_ANY    UINT32_MAX       // instead of the first one: the owner has started over, and there was no note to be read. That counts with every note

typedef struct {                      // sector: 0 to 2. 0 = done
    int (*read)(int sector, uint32_t at, void *to, uint32_t n);
    int (*write)(int sector, uint32_t at, const void *from, uint32_t n);
    int (*erase)(int sector);
} three_flash_t;

typedef struct {
    uint32_t gen, given[3];           // the generation, from 1. And with which one the older content of each place was given up, 0 = never
    uint8_t sole, tries[3];           // the word of this place alone is enough, counted from 1, 0 = none. And how often in a row the renewal of each place was begun and has not come to its end
    uint8_t content[THREE_LEN];
} three_entry_t;

typedef struct {                      // what a place says, as far as two readings of different kind agree
    bool silent;                      // the flash says that it cannot be read
    bool word, clean;                 // there is a good sealed entry, w is the last one of them. clean: nothing is behind it, and its seal is complete
    bool good;                        // there is a good entry, sealed or not
    bool lost, gap;                   // something sealed behind the word cannot be read, or is missing: it may have known something newer. gap: a page is missing anywhere
    bool spoilt;                      // it was about to be erased: nothing in it counts
    bool ends;                        // the very last thing in it is a good entry, `end`, in page `at`, sealed or not
    bool old, alien;                  // it begins with a record of version 1.4. Its word has another mark than the one that counts
    uint8_t free, bad, at, laters;    // blank pages behind the last one that counts; damaged ones
    uint16_t blank, passed;           // a bit for each of the blank ones behind it. And for each page that has not shown a good entry in any reading
    uint32_t top, proof, first;       // the highest generation; the highest one that is sealed, also in a place that was about to be erased; and that of page 0: since when it has been begun anew
    uint32_t given, since[3];         // the same, by its own words; and what its entries say of all three: given up since
    uint32_t from, proven;            // stand for the mark, of the word and of `proof`
    three_entry_t w, end;
    struct { uint32_t gen, sum; uint8_t sole; } later[THREE_PAGES];       // the good entries behind the word, never sealed as far as can be seen. sum: stands for the content
} three_view_t;

typedef struct {                      // for the memory that outlives sleep and crashes, all zeros after power-on
    uint32_t least, from, sum;        // the generation that was settled last, and what stands for its mark and for its content
    uint32_t sealing, tried;          // the highest generation with other settings than those in force whose sealing was begun: above `least` nobody has seen yet how that ended. And the highest one that was tried
    uint16_t rest[3], pause[3];       // a place that has had its tries gets another one after so many starts; and how long this pause is, each time twice as long as the one before
    uint8_t seen_bad[3], tired[3], zero[2];        // for so many starts in a row a place has shown nothing good; and so many erases of it could not be written down anywhere
} three_kept_t;

typedef struct { uint8_t spare, witness; uint32_t crc; uint8_t content[THREE_LEN]; } three_old_t;             // crc: of all 4096 bytes of the witness. content: as in the first entry

typedef struct {
    three_flash_t f;
    three_kept_t *kept;
    const three_old_t *old;           // what the note says about the format of 1.2 and 1.3, NULL = there was none, or there is no note
    bool trial;                       // the running version is on trial: then nothing is changed but by three_prove. And only the note has the settings of such a version, as long as the witness, a sector
    bool by_note;                     // with its own values, is what it says: by_note
    enum { THREE_NOBODY, THREE_OPEN, THREE_SETTLED } known;      // nobody knows it; it is right, but has to be settled before it may be told; it may be told
    bool recalled;                    // OPEN, but the pages alone do not say so: only the memory does, and that is gone after a failure of the supply
    three_entry_t now;                // the entry in force, all zeros if nobody knows it
    three_view_t v[3];
    bool dull[3], told[3];            // during one work: this place did not take an entry, or let itself be erased, and is not asked again. And this work has just announced that it is given up
    bool no_other_way;                // see THREE_LAST_WAY
    bool text[3], holds[3], flaky[3]; // the last page is as it was left, with the text by which a place shows that it can be read. There is an entry in it, or something like one. And its reading fails now and then, see wavers
    uint8_t asked;                    // a bit for each place: since the start its text was missing, and has been written. From bit 4 on: and so have zeros, see gives_way
} three_t;

// All of these read everything again at the end: whatever has happened, `now` and `known` are what a restart would find
bool three_read(three_t *t);          // changes nothing. true: the record may be told
bool three_put_right(three_t *t, bool start);                // settles what is in force, and renews what has to be renewed. start: the first time since the frame has started. true: it may be told
// true: it is settled. false: `now` may be the old record, the new one, or none. If somebody has asked for it and it could not be done, INSIST: places that rest get their next try at once. And then LAST_WAY:
// one place shows what is in force and takes nothing any more, another one is out of order, and the third one has to be enough while that one is renewed
typedef enum { THREE_USUAL, THREE_INSIST, THREE_LAST_WAY } three_how_t;
bool three_save(three_t *t, const uint8_t content[THREE_LEN], three_how_t how);
bool three_prove(three_t *t);         // the storage takes something and gives it back: one place, twice. What stands there then is the entry in force, byte for byte
bool three_start_over(three_t *t, const uint8_t content[THREE_LEN]);          // the owner gives up what nobody knows. With a mark that no place has, as far as they can be read: the second number
                                                                              // is counted up until that is so
int three_places(const three_t *t);   // so many places are in order
