// SPDX-License-Identifier: MIT
// Photo storage on raw flash. No ESP-IDF calls: the host tests run it on a simulated flash with power cuts and errors.
//
// Partition layout:  16 index sectors (4 KiB each), then N slots of 32 KiB.
//   Slot:  30,000 frame bytes at 0, header at 0x7800. The last word is made 0 before the first of these bytes: where an upload has begun it never looks blank.
//   Index: the only authority on what a slot is for. One record holds everything that has to change together: the state of
//          every slot, the viewing order, the round (which photos have been shown and which come next), what is on the
//          screen, what is being drawn, the last uploads and the next id. Each change writes a whole new record, a new generation, twice:
//          into the two sectors of the next pair (8 pairs in turn: wear levelling). It is reported as done when both copies have been
//          read back. The newest valid generation counts, so every change happens completely or not at all.
//
// One damaged copy changes nothing. If both copies of a generation are gone, an older one must not take its place: deleted photos would come back. That is
// noticed (ST_ERR_LOST), because the pair after the newest generation always holds an older record, unless something newer was there. A power cut cannot
// look like that: of those two sectors the second one is erased only when the first one holds the new record. Each record says at both ends which generation
// it is, so also a damaged one can prove that it is an old one. After a loss nothing is listed or changed until the owner has everything deleted
// (st_start_over). The new list may then get into other pairs than the old one is in. As long as that one would prove itself without the new one, nothing is
// reported as done, and each new record tries to get into its pairs as well.
// But no ring can know what it cannot see just now, and may show again one day. So the settings remember, in another part of the flash, from which number on a list counts
// (at_least). For that a list that begins, and also one that the owner has emptied, is so far above everything before it that it can be told by its number (st_begun_since).
//
// So every sector has to prove what it holds. One that does not may be harmless now, and later cost all photos, or bring a change to life that was reported as failed:
// its record could not be read back then, but can be read again one day. That is looked at with every start, and put right with a new record (st_settle), in all
// pairs if necessary, before anything is said about the photos: an answer has to hold, whatever happens after it.
//
// The first record ever, and the first one after version 1.2, goes into all pairs before the change is reported as done: from then on the rule above holds.
// A sector that has failed is remembered. If it does not take the next record that is meant for it either, its pair is out of use, and the others are filled anew.
// The same if neither sector of the next pair holds a valid record any more that shows that it is the older one: one that fails there would take the last chance to see it later.
// And if a sector loses two records in a row that it had taken: otherwise one cell that does not keep its charge would have all pairs written anew with every start.
//
// Nobody infers a list from what is, or is not, to be seen in the flash. Finding none means that it is lost. That there has never been one has to be known for certain
// from elsewhere (none_yet: the settings), and then st_begin writes the first one. A list of version 1.2 was written once per change, so nothing in it shows
// whether a newer one has been there: it counts only if somebody else knows how new it has to be (at_least: the installer's note, or the settings).
// Photos get into the list by an upload and in no other way. Whatever the slots hold, nothing is ever concluded from it about the list.
//
// Slots are
//   BLANK        erased, all of it, and found blank after that. If one does not look like that at a start it becomes DIRTY
//   FOREIGN      never used by this list: bytes of the original software
//   LIVE         a photo. If its header cannot be read it is listed as damaged and its slot stays untouched
//   DIRTY        has to be erased: recorded BEFORE the first byte of an upload is programmed and before a deletion starts,
//                and kept until the slot has been erased and read back as blank
//   QUARANTINE   could not be erased at ST_MISSES starts, and that was its own fault: the rest of it could be erased at the same time. Never written or listed; only "delete everything"
//                ends it. If the flash as a whole takes nothing for a while no slot is given up: it is tried again with the next start
//
// Upload: record "slot DIRTY, id used up" -> picture, read back -> header, read back -> record "LIVE". Whatever ends it before the last record: it has not been
//   stored, its slot is erased, and its sender is told so. Ids are never used twice.
// Delete: record "DIRTY, out of the order and the round" -> mark in the header -> erase -> read back. A sector that cannot be erased is overwritten with zeros.
//
// Reading errors: if the flash reports errors for everything, or for what decides which record is the newest, the store stays closed (ready = false): nothing is
// listed or changed. A single slot or index sector with errors is treated like a damaged one, and so is one that reads differently each time: an erase that was
// cut off leaves cells between 0 and 1.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define ST_SECTOR        0x1000
#define ST_INDEX_SECTORS 16
#define ST_INDEX_BYTES   (ST_INDEX_SECTORS * ST_SECTOR)
#define ST_SLOT_BYTES    0x8000
#define ST_HDR_OFF       0x7800
#define ST_FRAME_BYTES   30000
#define ST_MAX_SLOTS     420
#define ST_TITLE_MAX     64    // bytes including the terminating zero
#define ST_HISTORY       16
#define ST_JOURNAL       8     // uploads remembered in the index
#define ST_MISSES        3     // so many starts try to erase a slot; and so many occasions are counted on which a photo could not be read

typedef enum { ST_OK = 0, ST_ERR_FLASH = -1, ST_ERR_FULL = -2, ST_ERR_NOT_FOUND = -3, ST_ERR_VERIFY = -4, ST_ERR_ARG = -5,
               ST_ERR_CLOSED = -6,
               ST_ERR_LOST = -7,      // there is no list that proves to be the newest one: if that stays so, only st_start_over helps
               ST_ERR_UNSURE = -8,    // cannot be said for certain: neither yes nor no
               ST_ERR_NEW = -9 } st_err_t;      // only from st_mount: it is certain that there has never been a list. st_begin writes the first one
typedef enum { SL_BLANK, SL_DIRTY, SL_LIVE, SL_FOREIGN, SL_QUARANTINE } slot_state_t;

typedef struct {   // all return 0 on success; erase takes sector-aligned ranges
    int (*read)(void *ctx, uint32_t off, void *buf, uint32_t len);
    int (*write)(void *ctx, uint32_t off, const void *buf, uint32_t len);
    int (*erase)(void *ctx, uint32_t off, uint32_t len);
    void *ctx;
    uint32_t size;
    // What is known for certain, and not from this flash area. If nobody can say: false, 0
    bool none_yet;                        // no list has ever been in use here
    uint32_t at_least;                    // the newest list has this number or a higher one
    uint32_t (*random)(void);             // for the random order and for the number of the first photo; NULL = a simple generator (tests)
} st_flash_t;

typedef struct {
    uint32_t id, crc;           // crc32 of the frame
    uint32_t taken, added;      // unix time, 0 = unknown
    uint8_t orientation;        // how far the picture was turned clockwise to fit 400x300: 0, 1, 2, 3 quarter turns
    uint8_t flags;
    uint16_t tx;                // number chosen by the sender for this upload, 0 = none: recognises a repeated upload
    char title[ST_TITLE_MAX];
} st_meta_t;

#define SHOWN_INFO    0xFFFFFFFEu
#define SHOWN_WELCOME 0xFFFFFFFDu
#define SHOWN_ANY     0xFFFFFFFCu     // the first photo of the next round, not chosen yet
#define SHOWN_NOTICE  0xFFFFFFFBu     // the page that says: the next photo cannot be read
static inline bool st_is_photo(uint32_t id) { return id && id < SHOWN_NOTICE; }

typedef enum { DRAW_IDLE, DRAW_RUNNING, DRAW_FAILED } st_draw_t;
typedef enum { HOW_SHOW, HOW_BACK, HOW_ONCE, HOW_FIRST } st_how_t;         // BACK: going back in the history, which stays as it is. ONCE: if it does not succeed it is not
                                                 // repeated, because there is a new order since (version 1.3 used this number for a photo in the place of the one that was due).
                                                 // FIRST: st_draw_begin makes this of a SHOW with which a new round is to begin. It does when the photo has been shown; until
                                                 // then the old round goes on

#define ST_MAYBE 4
typedef struct {               // the screen; e-paper keeps its picture without power
    uint32_t shown;            // what a completed drawing has put there: photo id or SHOWN_*, 0 = not known for sure
    uint32_t photo;            // the last photo that was completely drawn
    uint32_t flight;           // being drawn, or not finished (draw != DRAW_IDLE); 0 = none
    uint8_t draw, how;         // st_draw_t, st_how_t
    uint8_t replace;           // 1 = a deleted photo may still be visible; only a completed drawing ends that
    uint8_t cut_off;           // drawings ended by a power failure, in a row
    uint8_t stuck;             // drawings that the panel did not end (the watch in display.c, a crash), in a row. Counted when a drawing begins, so that not even
                               // one crash after the other is forgotten; taken back if it was the battery or a restart, 0 after a completed drawing
    uint8_t n_maybe;           // entries in maybe; ST_MAYBE + 1 = there were more, any photo may be visible
    uint16_t no;               // counts the drawings that have begun: tells this one from all others (show_keep_t)
    uint32_t maybe[ST_MAYBE];  // photos that may be visible, whole or in part. Exactly the one drawn last after a completed drawing
} st_glass_t;
typedef enum { CUT_CRASH = 0, CUT_POWER = 1, CUT_RESTART = 2 } st_cut_t;      // what ended a drawing: the watch or a crash, the battery, somebody restarted the frame

typedef struct { uint32_t id, crc, added; uint16_t tx, pad; } st_upload_t;

typedef struct {
    st_flash_t f;
    bool ready;                           // false: not mounted, every operation is refused
    bool suspect;                         // the last record may or may not have been written: mount again before anything else
    bool stale;                           // memory knows something harmless that the newest record does not (see st_scrub_step)
    bool shuffle;                         // the order in which rounds are made up
    uint16_t slots, count;
    uint16_t to_scrub;                    // slots that still have to be erased
    uint16_t damaged;                     // photos whose header cannot be read + slots in quarantine
    uint16_t refused;                     // so many slots in a row could not be erased since the start, through no fault of their own
    uint32_t next_id, next_seq, index_seq;
    int index_sector;                     // a sector holding the newest record, -1 = none; its pair is index_sector / 2
    int good;                             // a sector whose record has been read right: shows whether reading works. -1 = none
    int last_slot;
    uint32_t id[ST_MAX_SLOTS];            // per slot, 0 = no photo
    uint8_t state[ST_MAX_SLOTS];          // slot_state_t
    uint8_t mark[ST_MAX_SLOTS];           // M_* in store_core.c, not stored
    uint8_t miss[ST_MAX_SLOTS];           // LIVE: occasions in a row on which the picture could not be read (st_count_misses); DIRTY: starts at which it could not be erased
    uint16_t order[ST_MAX_SLOTS];         // viewing order: slot numbers, count entries
    uint16_t round[ST_MAX_SLOTS];         // the same slots in the order of this round: `seen` that have had their turn, then the rest
    uint16_t seen;
    uint32_t anew;                        // round is only the proposal for a new one, and st_next has named this photo of it (SHOWN_ANY: none yet). 0 = it is not
    uint16_t was[ST_MAX_SLOTS], was_seen; // ... then this is the round that goes on if the proposal comes to nothing
    uint16_t hist[ST_HISTORY];            // slots shown last, newest at the end, for "previous"
    uint16_t hist_len;
    uint16_t orders;                      // counts the new orders since the start, also one that may not have been recorded: what was asked for before was about another round
    st_glass_t glass;
    bool due;                             // a picture change is overdue because no photo of the round could be read
    st_upload_t done[ST_JOURNAL];         // the last completed uploads, newest first; id 0 = none
    uint32_t begun;                       // see st_upload_begins; 0 = not known
    // the ring of index sectors
    uint32_t gen[ST_INDEX_SECTORS];       // the generation in each sector, 0 = none of the present format
    uint16_t sick;                        // sectors without a valid record of the present format. gen: what a damaged one can still prove
    uint16_t wrong;                       // sectors that at this start did not hold what they should, and have not taken another record since
    uint16_t relic;                       // sectors of pairs out of use that may still hold an old list
    uint8_t bad;                          // pairs that take no records any more, one bit each
    uint8_t wipe;                         // after st_clear: so many pairs still hold older lists. They are overwritten by the next records
    uint32_t base;                        // while filling: the newest record of version 1.2 that is known. UINT32_MAX: this is the first filling of a new list
    bool asked;                           // the next start will ask the pair that is next whether it has held anything newer. Not in the middle of a filling
    bool fill;                            // the next record goes into all pairs. Nothing is certain before
    bool renew;                           // nor before the next record, wherever it goes: something else might count, or be found, at the next start
} store_t;

st_err_t st_mount(store_t *s, const st_flash_t *f);                  // reads only
// The first list, an empty one. Only when st_mount has said ST_ERR_NEW; it asks once more itself, and begins nothing if the answer is another one now.
st_err_t st_begin(store_t *s, const st_flash_t *f);
// Only on the owner's explicit request to delete everything, and also possible when st_mount says ST_ERR_LOST: nothing that is there is
// trusted or kept, every slot is to be erased, and no id that may have been used before is used again.
st_err_t st_start_over(store_t *s, const st_flash_t *f);
st_err_t st_add(store_t *s, const st_meta_t *meta, const uint8_t *frame, uint32_t *id_out);
// Will the next start find the same photos, whatever happens until then? If not, st_settle writes the record that is missing for that. Nothing may be said about the
// photos, to whoever asks, before.
bool st_settled(const store_t *s);
st_err_t st_settle(store_t *s);
// The photo that an earlier upload with the same tx, crc and time has already stored; 0 with *err = ST_OK: surely none. *err = ST_ERR_UNSURE: a photo whose
// header cannot be read may be the one. Settles first: "yes" and "no" hold for good.
uint32_t st_find_upload(store_t *s, uint16_t tx, uint32_t crc, uint32_t added, st_err_t *err);
// To be called when an upload begins: photos that are on the frame already cannot be this one, so an unreadable one among them leaves no
// doubt. Holds until the next st_add. If the question is about another upload than the running one, set s->begun = 0 before asking.
void st_upload_begins(store_t *s);
st_err_t st_meta(store_t *s, uint32_t id, st_meta_t *out);
st_err_t st_read(store_t *s, uint32_t id, uint32_t off, void *buf, uint32_t len);
st_err_t st_read_checked(store_t *s, uint32_t id, uint8_t *frame);   // whole frame, CRC checked
st_err_t st_delete(store_t *s, uint32_t id);                         // ST_OK = gone from the list and erased
// Put these ids first, in this order; photos not named keep their relative order after them. A new round begins, in just this order, also if rounds are mixed: the
// one after it is mixed again. If its first photo is the one on the screen, or was there until the drawing that is running, that was its turn.
st_err_t st_reorder(store_t *s, const uint32_t *ids, uint32_t n);
st_err_t st_clear(store_t *s);                                       // empty at once; the erasing is left to st_scrub_step
// Has this list begun, or been emptied, after the one that began with this number, and is it settled? 0 = nobody knows of any: then it has. If so its own number, index_seq, is
// the one to be remembered for at_least
bool st_begun_since(const store_t *s, uint32_t from);
int st_free(const store_t *s);                                       // room for so many more photos
// Unfinished work, in small steps: per call at most one slot is erased, and that written down, about half a second. So short waking periods get to the end, too: each one with a
// single step brings it nearer.
bool st_has_work(const store_t *s);
st_err_t st_scrub_step(store_t *s);                                  // an error means that the store has to be mounted again, not that a slot cannot be erased
st_err_t st_checkpoint(store_t *s);                                  // write down what has been done so far (before sleeping); nothing to write is ST_OK
int st_foreign(const store_t *s);                                    // slots with bytes that belong to no photo in the list: of the original software, or not to be erased. st_clear erases them
int st_unreadable(const store_t *s);                                 // photos whose picture could not be read when it was their turn last
int st_index_of(const store_t *s, uint32_t id);                      // position in the viewing order, -1 = none
static inline uint32_t st_id_at(const store_t *s, int pos) { return s->id[s->order[pos]]; }

// ---- rounds: every photo once before any photo again ----
// A photo has had its turn when a drawing of it was completed, for whatever reason it was drawn (timer, button, "show now", "previous"), and for no other
// reason; only a new order also counts its first photo if that is on the screen. Nothing takes a photo out of the running round but its deletion: one that cannot
// be read goes behind the others, and the round stays open for it, however long that takes. A new round is made up only when a next photo is asked for and all have
// had their turn; it does not begin with the photo that was shown last, unless there is no other one. It counts from the drawing of its first photo: if none of it
// can be read, the round before is still the running one. New photos join the running round.
//
// Looking for the next one: st_search, then st_next, and st_missed for every photo that cannot be read, until one can or st_next says 0.
void st_search(store_t *s);
// The n-th (n = 1: the next one) of those still to come that have not been missed in this search; beyond the last one it counts from the
// first again. It is only looked up: the ones before it stay in line. Never the one that is on the screen. If this round is complete it proposes a new
// one, which begins when the photo is drawn. 0 = none
uint32_t st_next(store_t *s, int n);
void st_missed(store_t *s, uint32_t id);
bool st_waits(const store_t *s);                                     // st_next said 0 only because photos could not be read ...
void st_overdue(store_t *s, bool due);                               // ... so the picture change is still due: remembered until something else than the notice has been drawn
// Notes the photos missed in this search. again: the last time was long enough ago for another occasion (show_core.h). Then those that had been missed before count once more, up to
// ST_MISSES. That decides nothing about the round, only when the owner gets told. true: something has been counted, and has to be recorded
bool st_count_misses(store_t *s, bool again);
int st_occasions(const store_t *s, uint32_t id);                     // on so many in a row this one could not be read
uint32_t st_blocked(const store_t *s);                               // the photo that keeps the round open: neither it nor any other one that is due could be read when it was tried last. 0 = none
uint32_t st_peek(const store_t *s, int n);                           // what st_next would try first; SHOWN_ANY: a new round has to begin
uint32_t st_back(const store_t *s);                                  // the photo shown before the present one, 0 = none
st_err_t st_set_shuffle(store_t *s, bool on);                        // the photos still to come get mixed, or sorted
// Drawing is journalled: recorded before it begins, and again when it is known how it ended. Only success moves the round on.
st_err_t st_draw_begin(store_t *s, uint32_t id, st_how_t how);
bool st_open(const store_t *s);                                      // is there a photo in the running round that has not had its turn?
st_err_t st_draw_end(store_t *s, bool ok);
st_err_t st_draw_cut(store_t *s, st_cut_t why);                      // after a restart in the middle of a drawing
