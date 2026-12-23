// SPDX-License-Identifier: MIT
// Photo storage on raw flash. No ESP-IDF calls: the host tests run it on a simulated flash with power cuts and errors.
//
// Partition layout:  16 index sectors (4 KiB each), then N slots of 32 KiB.
//   Slot:  30,000 frame bytes at 0, header at 0x7800.
//   Index: the only authority on what a slot is for. One record holds everything that has to change together: the state of
//          every slot, the viewing order, the round (which photos have been shown and which come next), what is on the
//          screen, what is being drawn, and the next id. Each change writes a whole new record into the next sector in turn
//          (wear levelling) and reads it back; the newest valid one counts, so every change happens completely or not at all.
//
// Nothing is ever taken for free space because it cannot be read or makes no sense. Slots are
//   BLANK        erased by us and found blank afterwards
//   FOREIGN      never used by us: bytes of the original software. Only an explicit first use (no index, and the caller does
//                not know of an earlier one) or an index of version 1.x gives this state
//   LIVE         a photo. If its header cannot be read it is listed as damaged and its slot stays untouched
//   DIRTY        has to be erased: recorded BEFORE the first byte of an upload is programmed and before a deletion starts,
//                and kept until the slot has been read back as blank
//   QUARANTINE   holds something that nobody can explain. Never written; only "delete everything" ends it
//
// Upload: record "slot DIRTY, id used up" -> picture, read back -> header, read back -> record "LIVE". A failed attempt is erased
//   and the next one gets another slot and another id. Ids are never used twice. If only the last record is missing after a
//   power cut, the finished photo is recognised by the recorded slot and id, and kept.
// Delete: record "DIRTY, out of the order and the round" -> mark in the header -> erase -> read back.
//
// Reading errors: an error reported while mounting leaves the store closed (ready = false): nothing is listed or changed.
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

typedef enum { ST_OK = 0, ST_ERR_FLASH = -1, ST_ERR_FULL = -2, ST_ERR_NOT_FOUND = -3, ST_ERR_VERIFY = -4, ST_ERR_ARG = -5,
               ST_ERR_CLOSED = -6,
               ST_ERR_LOST = -7,      // the index is damaged beyond doubt, or gone: only st_start_over helps
               ST_ERR_UNSURE = -8 } st_err_t;      // cannot be said for certain: neither yes nor no
typedef enum { SL_BLANK, SL_DIRTY, SL_LIVE, SL_FOREIGN, SL_QUARANTINE } slot_state_t;

typedef struct {   // all return 0 on success; erase takes sector-aligned ranges
    int (*read)(void *ctx, uint32_t off, void *buf, uint32_t len);
    int (*write)(void *ctx, uint32_t off, const void *buf, uint32_t len);
    int (*erase)(void *ctx, uint32_t off, uint32_t len);
    void *ctx;
    uint32_t size;
    bool used;                            // there has been an index here before: not finding any is a loss, not a first use
    uint32_t (*random)(void);             // for the random order; NULL = a simple generator (tests)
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
static inline bool st_is_photo(uint32_t id) { return id && id < SHOWN_ANY; }

typedef enum { DRAW_IDLE, DRAW_RUNNING, DRAW_FAILED } st_draw_t;
typedef enum { HOW_SHOW, HOW_BACK } st_how_t;    // BACK: going back in the history, which stays as it is

#define ST_MAYBE 4
typedef struct {               // the screen; e-paper keeps its picture without power
    uint32_t shown;            // what a completed drawing has put there: photo id or SHOWN_*, 0 = not known for sure
    uint32_t photo;            // the last photo that was completely drawn
    uint32_t flight;           // being drawn, or not finished (draw != DRAW_IDLE); 0 = none
    uint8_t draw, how;         // st_draw_t, st_how_t
    uint8_t replace;           // 1 = a deleted photo may still be visible; only a completed drawing ends that
    uint8_t cut_off;           // drawings ended by a power failure, in a row
    uint8_t stuck;             // drawings that the panel did not end (the watch in display.c, a crash), in a row; only a completed drawing ends that
    uint8_t n_maybe;           // entries in maybe; ST_MAYBE + 1 = there were more, any photo may be visible
    uint16_t pad;
    uint32_t maybe[ST_MAYBE];  // photos that may be visible, whole or in part. Exactly the one drawn last after a completed drawing
} st_glass_t;
typedef enum { CUT_CRASH = 0, CUT_POWER = 1, CUT_RESTART = 2 } st_cut_t;      // what ended a drawing: the watch or a crash, the battery, somebody restarted the frame

typedef struct {
    st_flash_t f;
    bool ready;                           // false: not mounted, every operation is refused
    bool suspect;                         // the last record may or may not have been written: mount again before the next change
    bool stale;                           // memory knows something harmless that the newest record does not (see st_scrub_step)
    bool first;                           // there was no index, or an old one: nothing of ours has been written yet
    bool shuffle;                         // the order in which rounds are made up
    uint16_t slots, count;
    uint16_t to_scrub;                    // slots that still have to be erased
    uint16_t damaged;                     // photos whose header cannot be read + slots in quarantine
    uint32_t next_id, next_seq, index_seq;
    int index_sector;                     // sector holding the current index, -1 = none
    int last_slot;
    int alloc_slot;                       // the upload that was begun last ...
    uint32_t alloc_id;                    // ... and its id
    uint32_t id[ST_MAX_SLOTS];            // per slot, 0 = no photo
    uint32_t seq[ST_MAX_SLOTS];           // order of upload, used when mounting
    uint8_t state[ST_MAX_SLOTS];          // slot_state_t
    uint8_t mark[ST_MAX_SLOTS];           // M_* in store_core.c, not stored
    uint16_t order[ST_MAX_SLOTS];         // viewing order: slot numbers, count entries
    uint16_t round[ST_MAX_SLOTS];         // the same slots in the order of this round: `seen` that have had their turn, then the rest
    uint16_t seen;
    uint16_t hist[ST_HISTORY];            // slots shown last, newest at the end, for "previous"
    uint16_t hist_len;
    st_glass_t glass;
} store_t;

st_err_t st_mount(store_t *s, const st_flash_t *f);                  // reads only
// Only on the owner's explicit request to delete everything, and also possible when st_mount says ST_ERR_LOST: nothing that is there is
// trusted or kept, every slot is to be erased, and no id that may have been used before is used again.
st_err_t st_start_over(store_t *s, const st_flash_t *f);
st_err_t st_add(store_t *s, const st_meta_t *meta, const uint8_t *frame, uint32_t *id_out);
// The photo that an earlier upload with the same tx, crc and time has already stored; 0 with *err = ST_OK: surely none. *err = ST_ERR_UNSURE: a photo
// whose header cannot be read may be the one.
uint32_t st_find_upload(store_t *s, uint16_t tx, uint32_t crc, uint32_t added, st_err_t *err);
st_err_t st_meta(store_t *s, uint32_t id, st_meta_t *out);
st_err_t st_read(store_t *s, uint32_t id, uint32_t off, void *buf, uint32_t len);
st_err_t st_read_checked(store_t *s, uint32_t id, uint8_t *frame);   // whole frame, CRC checked
st_err_t st_delete(store_t *s, uint32_t id);                         // ST_OK = gone from the list and erased
// Put these ids first, in this order; photos not named keep their relative order after them. A new round begins.
st_err_t st_reorder(store_t *s, const uint32_t *ids, uint32_t n);
st_err_t st_clear(store_t *s);                                       // empty at once; the erasing is left to st_scrub_step
int st_free(const store_t *s);                                       // room for so many more photos
// Erase the next slot that needs it (once per mount, if it fails), at most half a second of work. When none is left, record that.
bool st_has_work(const store_t *s);
st_err_t st_scrub_step(store_t *s);
st_err_t st_checkpoint(store_t *s);                                  // write down what has been done so far (before sleeping); nothing to write is ST_OK
int st_foreign(const store_t *s);                                    // slots with bytes that belong to no photo in the list: of the original software, or unexplained. st_clear erases them
int st_unreadable(const store_t *s);                                 // photos that have been set aside because their picture cannot be read, see show_core.h
int st_index_of(const store_t *s, uint32_t id);                      // position in the viewing order, -1 = none
static inline uint32_t st_id_at(const store_t *s, int pos) { return s->id[s->order[pos]]; }

// ---- rounds: every photo once before any photo again ----
// A photo has had its turn when a drawing of it was completed, for whatever reason it was drawn. A new round is made up only when
// a next photo is asked for and all have had their turn; it never begins with the photo that was shown last. New photos join
// the running round, deleted ones leave it, reordering begins a new one.
//
// The n-th of the photos still to come (n = 1: the next one). It is only looked up: the ones before it stay in line. n beyond the
// end of the round counts from its beginning again. Begins a new round in memory if necessary. 0 = no photos.
uint32_t st_next(store_t *s, int n);
uint32_t st_peek(const store_t *s, int n);                           // the same without beginning a round: SHOWN_ANY instead
void st_defer(store_t *s, uint32_t id);                              // cannot be read: move it to the end of the round
void st_pass(store_t *s, uint32_t id);                               // still not: do without it in this round
uint32_t st_back(const store_t *s);                                  // the photo shown before the present one, 0 = none
st_err_t st_set_shuffle(store_t *s, bool on);                        // the photos still to come get mixed, or sorted
// Drawing is journalled: recorded before it begins, and again when it is known how it ended. Only success moves the round on.
st_err_t st_draw_begin(store_t *s, uint32_t id, st_how_t how);
st_err_t st_draw_end(store_t *s, bool ok);
st_err_t st_draw_cut(store_t *s, st_cut_t why);                      // after a restart in the middle of a drawing
void st_import(store_t *s, uint32_t shown, uint32_t photo);          // what version 1.1 had noted elsewhere; only while s->first
