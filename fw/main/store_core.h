// SPDX-License-Identifier: MIT
// Photo storage on raw flash. No ESP-IDF calls: the host tests run it on a simulated flash with power cuts and errors.
//
// Partition layout:  16 index sectors (4 KiB each), then N slots of 32 KiB.
//   Slot:  30,000 frame bytes at 0, header at 0x7800. The header is written last, after the frame has been read back
//          and its CRC checked, so a photo exists only when it is complete.
//   Index: the viewing order, the highest ids and the place of the last write. Each change goes to the next index sector
//          in turn (wear levelling); the newest valid one counts. Photos that are not in it are appended in upload order,
//          so losing an index write loses nothing.
//   New photos go to the next free slot after the most recent one, which spreads the wear over the whole partition, also
//   when the frame is emptied and filled again and again.
//
// Reading errors: a slot counts as free only after its header has been read successfully. Any error while mounting leaves
// the store closed (ready = false): no photo is listed, nothing can be written or erased, and the caller may try again.
//
// Deleting: the header is marked first (one word, survives a power cut either way), then the slot is erased, picture first
// and header last. If the power fails in between, st_mount finds the mark and st_scrub_step finishes the job.
// Deleting everything is one index write (floor_id); the erasing follows step by step and also covers slots that hold
// something else, such as parts of an upload that was cut off.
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

typedef enum { ST_OK = 0, ST_ERR_FLASH = -1, ST_ERR_FULL = -2, ST_ERR_NOT_FOUND = -3, ST_ERR_VERIFY = -4, ST_ERR_ARG = -5,
               ST_ERR_CLOSED = -6 } st_err_t;

typedef struct {   // all return 0 on success; erase takes sector-aligned ranges
    int (*read)(void *ctx, uint32_t off, void *buf, uint32_t len);
    int (*write)(void *ctx, uint32_t off, const void *buf, uint32_t len);
    int (*erase)(void *ctx, uint32_t off, uint32_t len);
    void *ctx;
    uint32_t size;
} st_flash_t;

typedef struct {
    uint32_t id, crc;           // crc32 of the frame
    uint32_t taken, added;      // unix time, 0 = unknown
    uint8_t orientation;        // how far the picture was turned clockwise to fit 400x300: 0, 1, 2, 3 quarter turns
    uint8_t flags;
    uint16_t tx;                // number chosen by the sender for this upload, 0 = none: recognises a repeated upload
    char title[ST_TITLE_MAX];
} st_meta_t;

typedef struct {
    st_flash_t f;
    bool ready;                           // false: not mounted, every operation is refused
    bool suspect;                         // a write or erase failed: mount again before the next change
    bool scrub_all;                       // "delete everything" is still erasing
    uint16_t slots, count;
    uint16_t to_scrub;                    // slots that still have to be erased
    uint32_t next_id, next_seq, index_seq, floor_id;
    int index_sector;                     // sector holding the current index, -1 = none
    int last_slot;
    uint32_t id[ST_MAX_SLOTS];            // per slot, 0 = free
    uint32_t seq[ST_MAX_SLOTS];
    uint8_t dirty[(ST_MAX_SLOTS + 7) / 8];// free slots with something to erase
    uint16_t order[ST_MAX_SLOTS];         // viewing order: slot numbers, count entries
} store_t;

st_err_t st_mount(store_t *s, const st_flash_t *f);
st_err_t st_add(store_t *s, const st_meta_t *meta, const uint8_t *frame, uint32_t *id_out);
// The photo that an earlier upload with the same tx, crc and time has already stored; 0 = none. *err tells reading errors.
uint32_t st_find_upload(store_t *s, uint16_t tx, uint32_t crc, uint32_t added, st_err_t *err);
st_err_t st_meta(store_t *s, uint32_t id, st_meta_t *out);
st_err_t st_read(store_t *s, uint32_t id, uint32_t off, void *buf, uint32_t len);
st_err_t st_read_checked(store_t *s, uint32_t id, uint8_t *frame);   // whole frame, CRC checked
st_err_t st_delete(store_t *s, uint32_t id);                         // ST_OK = gone from the list and erased
// Put these ids first, in this order; photos not named keep their relative order after them.
st_err_t st_reorder(store_t *s, const uint32_t *ids, uint32_t n);
st_err_t st_clear(store_t *s);                                       // empty at once; the erasing is left to st_scrub_step
// Erase the next slot that needs it, at most half a second of work. Call until s->to_scrub is 0.
st_err_t st_scrub_step(store_t *s);
int st_index_of(const store_t *s, uint32_t id);                      // position in the viewing order, -1 = none
static inline uint32_t st_id_at(const store_t *s, int pos) { return s->id[s->order[pos]]; }
