// SPDX-License-Identifier: MIT
#include "store_core.h"
#include "proto_core.h"   // crc32_update
#include <stddef.h>
#include <string.h>
#if __has_include("esp_attr.h")
#include "esp_attr.h"                                // the one thing from the chip: memory that outlives deep sleep
#endif
#ifndef RTC_DATA_ATTR
#define RTC_DATA_ATTR
#endif

#define SLOT_MAGIC   0x31485050u  // "PPH1"
#define INDEX1_MAGIC 0x31495050u  // "PPI1", written by version 1.0
#define INDEX2_MAGIC 0x32495050u  // "PPI2", written by version 1.1
#define INDEX3_MAGIC 0x33495050u  // "PPI3", written by version 1.2
#define INDEX_MAGIC  0x34495050u  // "PPI4"
#define NO_SLOT      0xFFFFu
#define UNWRITTEN    0xFFFFFFFFu
#define PAIRS        (ST_INDEX_SECTORS / 2)
#define JUMP         1000000u     // more ids, and more records, than a frame can have used in its life

#define F_SHUFFLE 1u
#define F_DUE     2u
#define F_FILL    4u              // this record goes into all pairs, beginning with `from`

#define M_BAD    1u               // LIVE, but the header cannot be read
#define M_TRIED  2u               // erasing failed since the last mount
#define M_DOUBT  4u               // the upload that was begun: it may be complete
#define M_ODD    8u               // BLANK or FOREIGN, but it does not look like that
#define M_MISSED 16u              // the picture could not be read in this search ...
#define M_NOTED  32u              // ... and that has been counted

typedef struct {
    uint32_t magic, id, seq, len, data_crc, taken, added;
    uint8_t orientation, flags;
    uint16_t tx;
    char title[ST_TITLE_MAX];
    uint32_t hdr_crc;     // over everything above
    uint32_t live;        // erased state = live, 0 = deleted
} slot_hdr_t;

typedef struct {
    uint32_t magic, seq, next_id, count;
    uint32_t ids[ST_MAX_SLOTS];
    uint32_t crc;         // over everything above
} index1_rec_t;
typedef struct {
    uint32_t magic, seq, next_id, count;
    uint32_t next_seq;
    uint32_t floor_id;    // photos with smaller ids were deleted all at once
    uint16_t cursor, flags;
    uint32_t ids[ST_MAX_SLOTS];
    uint32_t crc;         // over everything above
} index2_rec_t;
typedef struct { uint32_t shown, photo, flight; uint8_t draw, how, replace, cut_off; } old_glass_t;
typedef struct {
    uint32_t magic, seq, next_id, next_seq;
    uint16_t count, seen, cursor, flags;
    uint32_t alloc_id;
    uint16_t alloc_slot, hist_len;
    old_glass_t glass;
    uint16_t hist[ST_HISTORY];
    uint32_t id[ST_MAX_SLOTS];                      // per slot
    uint8_t state[ST_MAX_SLOTS / 2];                // two slots per byte
    uint16_t order[ST_MAX_SLOTS], round[ST_MAX_SLOTS];
    uint16_t pad;
    uint32_t crc;         // over everything above
} index3_rec_t;
typedef struct { uint32_t seq, inverse; } stamp_t;  // the generation. Proves itself, also in a record that is damaged elsewhere
typedef struct {
    uint32_t magic;
    stamp_t front;
    uint32_t next_id, next_seq, base;
    uint16_t count, seen, cursor, hist_len, alloc_slot;
    uint8_t flags, bad, from, wipe;
    uint16_t failed;                                // sectors, see s_failed
    st_upload_t alloc, done[ST_JOURNAL];
    st_glass_t glass;
    uint16_t hist[ST_HISTORY];
    uint32_t id[ST_MAX_SLOTS];                      // per slot
    uint8_t state[ST_MAX_SLOTS];                    // slot_state_t + 16 * miss
    uint16_t order[ST_MAX_SLOTS], round[ST_MAX_SLOTS];
    stamp_t back;
    uint32_t crc;         // over everything above
} index_rec_t;
typedef union { index_rec_t v4; index3_rec_t v3; index2_rec_t v2; index1_rec_t v1; uint32_t head[2]; } any_index_t;

_Static_assert(sizeof(slot_hdr_t) == 104, "on-flash format");
_Static_assert(sizeof(old_glass_t) == 16 && sizeof(st_glass_t) == 36 && sizeof(st_upload_t) == 16, "on-flash format");
_Static_assert(sizeof(index_rec_t) == 4044 && sizeof(index_rec_t) == offsetof(index_rec_t, crc) + 4, "on-flash format");
_Static_assert(sizeof(any_index_t) <= ST_SECTOR, "index must fit one sector");
_Static_assert(offsetof(index_rec_t, front) == 4, "all formats have their number at the same place");
_Static_assert(ST_FRAME_BYTES <= ST_HDR_OFF, "frame must end before the header");
_Static_assert(ST_MISSES < 16, "four bits");

static const struct { uint32_t magic, crc_at; } FORMAT[] = {       // by version
    { INDEX1_MAGIC, offsetof(index1_rec_t, crc) }, { INDEX2_MAGIC, offsetof(index2_rec_t, crc) },
    { INDEX3_MAGIC, offsetof(index3_rec_t, crc) }, { INDEX_MAGIC, offsetof(index_rec_t, crc) } };

// Too big for a task stack; the store is used from one task at a time
static any_index_t s_rec;
static uint16_t s_tmp[ST_MAX_SLOTS];

static int bits(uint32_t x) { int n = 0; for (; x; x &= x - 1) n++; return n; }
static uint32_t slot_off(int slot) { return ST_INDEX_BYTES + (uint32_t)slot * ST_SLOT_BYTES; }

static int find_slot(const store_t *s, uint32_t id)
{
    if (id) for (int i = 0; i < s->slots; i++) if (s->id[i] == id) return i;
    return -1;
}

int st_index_of(const store_t *s, uint32_t id)
{
    if (id) for (int i = 0; i < s->count; i++) if (s->id[s->order[i]] == id) return i;
    return -1;
}

// The CRC is the last word of a record, and of a header. A power cut leaves its last bytes unwritten, and only that proves the writing to be unfinished. One wrong
// bit in it is a damage of the CRC itself: up to two wrong bits elsewhere would change more of it than that.
typedef enum { FITS, CUT_OFF, WRONG } fit_t;
static fit_t crc_fits(uint32_t stored, uint32_t right)
{
    if (bits(stored ^ right) <= 1) return FITS;
    while ((stored & 0xFF) == (right & 0xFF)) { stored = stored >> 8 | 0xFF000000; right >>= 8; }        // written byte by byte, the lowest one first
    return stored >> 8 == UNWRITTEN >> 8 && (stored & right & 0xFF) == (right & 0xFF) ? CUT_OFF : WRONG;  // programming only clears bits
}

// ---- headers and pictures ----

static bool hdr_whole(const slot_hdr_t *h)
{
    return h->magic == SLOT_MAGIC && h->id && h->len == ST_FRAME_BYTES && h->hdr_crc == crc32_update(0, h, offsetof(slot_hdr_t, hdr_crc));
}
static bool hdr_valid(const slot_hdr_t *h) { return h->live == UNWRITTEN && hdr_whole(h); }
static bool hdr_cut_off(const slot_hdr_t *h) { return crc_fits(h->hdr_crc, crc32_update(0, h, offsetof(slot_hdr_t, hdr_crc))) == CUT_OFF; }
static bool hdr_blank(const slot_hdr_t *h)
{
    const uint8_t *p = (const uint8_t *)h;
    for (unsigned i = 0; i < sizeof *h; i++) if (p[i] != 0xFF) return false;
    return true;
}
// Damaged, but it looks as if it had been one of our headers
static bool hdr_resembles(const slot_hdr_t *h)
{
    slot_hdr_t fixed = *h;
    fixed.magic = SLOT_MAGIC;
    fixed.len = ST_FRAME_BYTES;
    return (bits(h->magic ^ SLOT_MAGIC) <= 3) + (bits(h->len ^ ST_FRAME_BYTES) <= 3) + (h->live == UNWRITTEN || !h->live)
         + 2 * (h->hdr_crc == crc32_update(0, &fixed, offsetof(slot_hdr_t, hdr_crc))) >= 2 && !hdr_blank(h);
}

// A valid header proves itself by its CRC. Anything else is read again until it looks the same twice, which sorts out passing
// disturbances. Lasting ones remain: that is why an invalid header never means that a slot is free. An error: there is no reading it.
static st_err_t read_hdr(store_t *s, int slot, slot_hdr_t *h)
{
    slot_hdr_t before;
    bool again = false;
    for (int i = 0; i < 6; i++) {
        if (s->f.read(s->f.ctx, slot_off(slot) + ST_HDR_OFF, h, sizeof *h)) { again = false; continue; }
        if (hdr_valid(h) || (again && !memcmp(h, &before, sizeof before))) return ST_OK;
        before = *h;
        again = true;
    }
    return ST_ERR_FLASH;
}

static bool picture_ok(store_t *s, int slot, uint32_t want)
{
    uint8_t buf[512];
    for (int t = 0; t < 3; t++) {                // a disturbed reading is no reason to give it up
        uint32_t crc = 0, o = 0;
        for (uint32_t n; o < ST_FRAME_BYTES; o += n) {
            n = ST_FRAME_BYTES - o < sizeof buf ? ST_FRAME_BYTES - o : sizeof buf;
            if (s->f.read(s->f.ctx, slot_off(slot) + o, buf, n)) break;
            crc = crc32_update(crc, buf, n);
        }
        if (o >= ST_FRAME_BYTES && crc == want) return true;
    }
    return false;
}

static bool blank_at(store_t *s, uint32_t at, uint32_t len)
{
    uint32_t buf[128];
    for (uint32_t o = 0; o < len; o += sizeof buf) {
        if (s->f.read(s->f.ctx, at + o, buf, sizeof buf)) return false;
        for (unsigned i = 0; i < sizeof buf / 4; i++) if (buf[i] != UNWRITTEN) return false;
    }
    return true;
}

static void set_state(store_t *s, int slot, slot_state_t to)
{
    s->to_scrub = (uint16_t)(s->to_scrub + (to == SL_DIRTY) - (s->state[slot] == SL_DIRTY));
    s->damaged = (uint16_t)(s->damaged + (to == SL_QUARANTINE) - (s->state[slot] == SL_QUARANTINE) - !!(s->mark[slot] & M_BAD));
    s->mark[slot] = s->miss[slot] = 0;
    s->state[slot] = (uint8_t)to;
}
static void set_bad(store_t *s, int slot) { s->mark[slot] |= M_BAD; s->damaged++; }
static st_err_t broken(store_t *s, st_err_t e) { s->suspect = true; return e; }   // flash and memory may differ now
static bool flash_works(const store_t *s)        // or is there more wrong than this one sector or slot?
{
    uint32_t x;
    return !s->f.read(s->f.ctx, s->index_sector < 0 ? 0 : (uint32_t)s->index_sector * ST_SECTOR, &x, sizeof x);
}
// Can the newest record be seen, in one of its two sectors? While the flash does not answer everything looks blank, and no error is reported
static bool sees_index(const store_t *s)
{
    uint32_t magic;
    for (uint32_t i = 0; i < 2; i++) if (!s->f.read(s->f.ctx, ((uint32_t)s->index_sector ^ i) * ST_SECTOR, &magic, sizeof magic) && magic == INDEX_MAGIC) return true;
    return false;
}
static st_err_t usable(const store_t *s) { return s->ready && !s->suspect ? ST_OK : ST_ERR_CLOSED; }

// ---- reading the index ----

// What the last look at the ring has found, sector by sector
static struct {
    uint8_t version[ST_INDEX_SECTORS];           // of the valid record, 0 = none
    uint32_t number[ST_INDEX_SECTORS];           // its number
    uint16_t error;                              // sectors that cannot be read at all
    uint16_t hangs;                              // sectors that read differently each time
    bool unsteady;                               // another one has done so, too, but not every time
    bool trace;                                  // a damaged record that had been complete: the store has been in use
} R;
enum { HANGS = -1, ERROR = -2 };

static uint32_t word(uint32_t at) { uint32_t x; memcpy(&x, (const uint8_t *)&s_rec + at, sizeof x); return x; }

// s_rec, taken as a record of version v + 1: is it right, cut off, or damaged? The chip programs up to 64 bytes at once, all their bits side by side. In the last
// such piece there is the CRC, and before it nothing that is not known: zeros in the old formats (no frame has that many slots), the generation once more in the
// present one. So damage there does no harm. And if bits are missing there, and in the CRC as well, the writing was cut off just then. FITS: s_rec is put right
static bool s_exact;                             // ... and there was nothing to put right
static fit_t record_fits(int v)
{
    uint32_t at = FORMAT[v].crc_at, from = at / 64 * 64, magic = s_rec.head[0], stored = word(at), right;
    uint8_t *tail = (uint8_t *)&s_rec + from, was[64], want[64] = { 0 };
    if (v == 3) memcpy(want, &s_rec.v4.front, sizeof(stamp_t));
    memcpy(was, tail, at - from);
    memcpy(tail, want, at - from);
    s_rec.head[0] = FORMAT[v].magic;
    right = crc32_update(0, &s_rec, at);
    fit_t f = crc_fits(stored, right);
    s_exact = stored == right && !memcmp(was, want, at - from);
    if (f == FITS) return f;
    if ((v == 3 || memcmp(was, want, at - from)) && (stored & right) == right) f = CUT_OFF;       // programming only clears bits
    memcpy(tail, was, at - from);
    s_rec.head[0] = magic;
    return f;
}

// Reads index sector i into s_rec. 1 to 4 = version of the valid record, 0 = there is none, HANGS = there is none, and s_rec holds one of many readings: that is
// what an erase leaves behind that was cut off, cells between 0 and 1. ERROR = the sector cannot be read
static int read_index(store_t *s, int i)
{
    uint32_t before = 0;
    bool again = false;
    for (int t = 0; t < 6; t++) {                // like read_hdr: valid, or twice the same
        if (s->f.read(s->f.ctx, (uint32_t)i * ST_SECTOR, &s_rec, sizeof s_rec)) { again = false; continue; }
        for (int v = 0; v < 4; v++) if (s_rec.head[0] == FORMAT[v].magic && record_fits(v) == FITS && (v > 1 || s_rec.v1.count <= ST_MAX_SLOTS)) { R.unsteady |= t > 0; return v + 1; }
        uint32_t c = crc32_update(0, &s_rec, sizeof s_rec);
        if (again && c == before) { R.unsteady |= t > 1; return 0; }
        before = c;
        again = true;
    }
    return again ? HANGS : ERROR;
}
// One sector that hangs is damaged. Two can be so as well: where an older version was cut off, and where the change from it was. All others can be read at once then.
// If not, or if there are more of them, the flash does not work properly just now
static bool disturbed(void) { return bits(R.hangs) > (R.unsteady ? 1 : 2); }

// s_rec holds something invalid. Was it a complete record of ours that got damaged? 0 = no, or its version. Bits of the first word may be wrong as well, and one
// of them makes another version of it: so first the question whether everything else is right.
static int was_complete(void)
{
    uint32_t magic = s_rec.head[0];
    int v = 0;
    for (int k = 0; k < 4; k++) {
        if (bits(magic ^ FORMAT[k].magic) < bits(magic ^ FORMAT[v].magic)) v = k;
        if (record_fits(k) == FITS) return k + 1;
    }
    return bits(magic ^ FORMAT[v].magic) > 2 || record_fits(v) == CUT_OFF ? 0 : v + 1;
}

static void look_at(store_t *s, int i)
{
    int v = read_index(s, i);
    const index_rec_t *r = &s_rec.v4;
    s->gen[i] = 0;
    s->sick |= (uint16_t)(1u << i);
    if (v == ERROR) { R.error |= (uint16_t)(1u << i); return; }
    if (v == HANGS) R.hangs |= (uint16_t)(1u << i);
    if (v == 4) { s->gen[i] = s_rec.head[1]; if (s_exact) s->sick &= (uint16_t)~(1u << i); }
    if (v > 0) { R.version[i] = (uint8_t)v; R.number[i] = s_rec.head[1]; return; }
    if (r->front.seq == ~r->front.inverse) s->gen[i] = r->front.seq;
    else if (r->back.seq == ~r->back.inverse) s->gen[i] = r->back.seq;
    if (was_complete()) R.trace = true;
}

// ---- writing the index ----

// Sectors that did not take the last record that was meant for them. Outlives mounting again and deep sleep: on battery the frame often sleeps right after a failure, and
// would begin with the same worn-out sector again and again. After a power failure it begins anew. One bit too many costs a pair at most, and two always remain.
static RTC_DATA_ATTR uint16_t s_failed;
// Sectors that had lost their record when the frame started, and have taken another one since. If that is lost, too, before the next one takes its place, a cell there does
// not keep its charge, and its pair is better left out: otherwise all pairs are written anew with every start, for years
static RTC_DATA_ATTR uint16_t s_cured;
// Sectors out of use that have been erased and written over as well as they let it happen. If one still shows its old list after that it is dead, and left in peace
static RTC_DATA_ATTR uint16_t s_dropped;

static int good_pairs(const store_t *s) { return PAIRS - bits(s->bad); }
static int next_pair(const store_t *s, int p) { do p = (p + 1) % PAIRS; while (s->bad >> p & 1); return p; }

static void make_record(const store_t *s, uint32_t seq, int from, int p)
{
    index_rec_t *r = &s_rec.v4;
    memset(&s_rec, 0, sizeof s_rec);
    r->magic = INDEX_MAGIC;
    r->front = r->back = (stamp_t){ seq, ~seq };
    r->next_id = s->next_id;
    r->next_seq = s->next_seq;
    r->base = s->base;
    r->count = s->count;
    r->seen = s->seen;
    r->cursor = s->last_slot < 0 ? NO_SLOT : (uint16_t)s->last_slot;
    r->hist_len = s->hist_len;
    r->alloc_slot = s->alloc_slot < 0 ? NO_SLOT : (uint16_t)s->alloc_slot;
    r->flags = (uint8_t)((s->shuffle ? F_SHUFFLE : 0) | (s->due ? F_DUE : 0) | (s->fill ? F_FILL : 0));
    r->bad = s->bad;
    r->from = (uint8_t)from;
    r->wipe = s->fill || !s->wipe ? 0 : (uint8_t)(s->wipe - 1);
    r->failed = s_failed & (uint16_t)~(3u << 2 * p);               // where this can be read, it has been taken
    r->alloc = s->alloc;
    memcpy(r->done, s->done, sizeof r->done);
    r->glass = s->glass;
    memcpy(r->hist, s->hist, sizeof r->hist);
    memcpy(r->id, s->id, sizeof r->id);
    for (int i = 0; i < s->slots; i++) r->state[i] = (uint8_t)(s->state[i] | s->miss[i] << 4);
    memcpy(r->order, s->order, s->count * sizeof s->order[0]);
    memcpy(r->round, s->round, s->count * sizeof s->round[0]);
    r->crc = crc32_update(0, r, offsetof(index_rec_t, crc));
}

static void overwrite(store_t *s, uint32_t at, uint32_t len)       // with zeros: programming needs no erasing before, and may work where erasing does not
{
    static const uint32_t zero[64];
    for (uint32_t o = 0; o < len; o += sizeof zero) s->f.write(s->f.ctx, at + o, zero, sizeof zero);
}

// s_rec into one sector, and read back. A disturbed reading does not make the sector a bad one. A record that reads wrong is a flash error like any other, never
// ST_ERR_VERIFY: that says "nothing has changed", and the other sector may have taken this record. It is spoilt at once: read right again one day, it would count
static st_err_t put_record(store_t *s, int sector)
{
    const uint8_t *want = (const uint8_t *)&s_rec.v4;
    uint32_t off = (uint32_t)sector * ST_SECTOR, n;
    uint8_t buf[256];
    uint16_t bit = (uint16_t)(1u << sector), wrong = s->wrong & bit;
    s->gen[sector] = 0;
    s->sick |= bit;
    s->wrong &= (uint16_t)~bit;
    s_cured &= (uint16_t)~bit;
    if (s->f.erase(s->f.ctx, off, ST_SECTOR)) return ST_ERR_FLASH;
    bool written = !s->f.write(s->f.ctx, off, want, sizeof s_rec.v4), same = false;
    for (int t = 0; t < 3 && written && !same; t++) {
        same = true;
        for (uint32_t o = 0; o < sizeof s_rec.v4 && same; o += n) {
            n = sizeof s_rec.v4 - o < sizeof buf ? sizeof s_rec.v4 - o : sizeof buf;
            same = !s->f.read(s->f.ctx, off + o, buf, n) && !memcmp(buf, want + o, n);
        }
    }
    if (!same) { overwrite(s, off, ST_SECTOR); return ST_ERR_FLASH; }
    s->gen[sector] = s_rec.v4.front.seq;
    s->sick &= (uint16_t)~bit;
    s_failed &= (uint16_t)~bit;
    s_dropped &= (uint16_t)~bit;
    s_cured |= wrong;
    return ST_OK;
}

// What a sector is good for before it is written over: 2 = a valid older record, 1 = one that is damaged, but surely an older one
static int worth(const store_t *s, int sector) { return !(s->sick >> sector & 1) ? 2 : s->gen[sector] && s->gen[sector] <= s->index_seq; }

// The list in a pair that is out of use must never be taken for the newest one. If it cannot be erased, writing may still spoil it.
static void drop_relics(store_t *s)
{
    for (int i = 0; i < ST_INDEX_SECTORS; i++) {
        if (!(s->relic >> i & 1)) continue;
        s->f.erase(s->f.ctx, (uint32_t)i * ST_SECTOR, ST_SECTOR);
        overwrite(s, (uint32_t)i * ST_SECTOR, 256);
    }
    s_dropped |= s->relic;
    s->relic = 0;
}

static void leave_out(store_t *s, int pair)
{
    s->bad |= (uint8_t)(1u << pair);
    s->relic |= (uint16_t)(3u << 2 * pair);
    s->fill = true;
}

static void make_firm(store_t *s);               // the header of an upload that was cut off: see decide_upload

// What memory says becomes the next generation: in both sectors of the next pair, or, to fill the ring, in those of all pairs. The sector that is worth less goes
// first, so that the other one shows that nothing newer has been here until the new record is complete. Both are looked at just before: weeks may have passed
// since the last look. If neither of them shows it any more, and the next start will ask for it, the list is lost unless the new record gets in; and they may only be
// hard to read for a while. So they are left as they are, and that pair is out of use.
static st_err_t write_index(store_t *s)
{
    if (s->adopted) make_firm(s);
    int p = next_pair(s, s->index_sector < 0 ? PAIRS - 1 : s->index_sector / 2), from = p, done = 0;
    uint32_t seq = s->index_seq + 1;
    bool asked = s->asked;
    for (int left = s->fill ? good_pairs(s) : 1; left;) {
        look_at(s, 2 * p);
        look_at(s, 2 * p + 1);
        int a = worth(s, 2 * p), b = worth(s, 2 * p + 1), x = 2 * p + (b < a);
        bool silent = asked && !a && !b && good_pairs(s) > 2;
        if (silent && !sees_index(s)) return broken(s, ST_ERR_FLASH);              // not the sectors' fault
        asked = false;
        if (!silent) {
            make_record(s, seq, from, p);
            st_err_t e = put_record(s, x);
            if (!e) e = put_record(s, x ^= 1);
            if (!e) { done = p; p = next_pair(s, p); left--; continue; }
            if (!flash_works(s)) return broken(s, e);              // not the sector's fault
            if (!(s_failed >> x & 1) || good_pairs(s) <= 2) { s_failed |= (uint16_t)(1u << x); return broken(s, e); }
        }
        // Or for the second time: this sector takes no records any more, and its pair is left out from now on. It may hold this generation once, so the next one
        // begins, and goes into all the others.
        leave_out(s, p);
        from = p = next_pair(s, p);
        left = good_pairs(s);
        seq++;
    }
    s->index_sector = 2 * done;
    s->index_seq = seq;
    s->wipe = s_rec.v4.wipe;
    s->erased = 0;
    s->base = 0;
    s->asked = true;
    s->fill = s->renew = s->stale = s->first = false;
    if (s->relic) drop_relics(s);
    return ST_OK;
}

// ---- what the ring says ----

static void look_at_ring(store_t *s)
{
    memset(&R, 0, sizeof R);
    for (int i = 0; i < ST_INDEX_SECTORS; i++) look_at(s, i);
}

// The sector with the highest number: of the present format, or of the older ones, -1 = none. What a pair out of use still holds of those does not count.
static int newest(const store_t *s, bool present)
{
    int best = -1;
    for (int i = 0; i < ST_INDEX_SECTORS; i++)
        if (R.version[i] && (R.version[i] == 4) == present && (present || !(s->bad >> i / 2 & 1)) && (best < 0 || R.number[i] > R.number[best])) best = i;
    return best;
}
// The record that was found there, into s_rec. One that hangs may need some more tries
static bool fetch(store_t *s, int i)
{
    for (int t = 0; t < 10; t++) if (read_index(s, i) == R.version[i] && s_rec.head[1] == R.number[i]) return true;
    return false;
}
// The newest one and its record. If that is not valid any more, it does not count, and proves nothing
static int fetch_newest(store_t *s, bool present)
{
    for (;;) {
        int i = newest(s, present);
        if (i < 0 || fetch(s, i)) return i;
        R.version[i] = 0;
        R.number[i] = s->gen[i] = 0;
        R.hangs |= (uint16_t)(1u << i);
        s->sick |= (uint16_t)(1u << i);
    }
}

static bool holds(const store_t *s, int pair, uint32_t from, uint32_t to)          // does it prove to have held one of these generations last?
{
    for (int i = 2 * pair; i < 2 * pair + 2; i++) if (s->gen[i] && s->gen[i] >= from && s->gen[i] <= to) return true;
    return false;
}

// s_rec holds the newest valid record. Was there ever a newer one? It would have been written over the oldest one.
static st_err_t ring_in_order(store_t *s, int best)
{
    const index_rec_t *r = &s_rec.v4;
    uint32_t g = s->index_seq;
    int p = best / 2, oldest;
    bool ok, filled = r->flags & F_FILL;
    uint8_t reached = 0xFF;                      // pairs that a filling has got to before it was cut off
    if (good_pairs(s) < 2 || r->from >= PAIRS || (s->bad >> r->from & 1)) return ST_ERR_LOST;
    if (filled) {                                // all pairs hold this one, or are going to: the first of them is the next to be written over
        oldest = r->from;
        ok = holds(s, oldest, g, g);
        reached = (uint8_t)(1u << oldest);
        for (p = oldest; next_pair(s, p) != oldest && holds(s, next_pair(s, p), g, g);) { p = next_pair(s, p); reached |= (uint8_t)(1u << p); }
    } else {
        oldest = next_pair(s, p);
        ok = holds(s, oldest, 1, g - 1);
    }
    s->asked = next_pair(s, p) == oldest;
    if (!ok) return (R.error >> 2 * oldest & 3) || disturbed() ? ST_ERR_FLASH : ST_ERR_LOST;
    s_failed |= r->failed;
    s->index_sector = 2 * p + (s->sick >> 2 * p & 1);
    // Every sector has to prove what it holds: the newest record itself in its own pair, and after a filling in all of them; elsewhere that it is an older one. One that
    // does not may be cut off, damaged, or unable to take records: the next one meant for it will show that. Until then it could be the record of a change that has failed,
    // and count as soon as it can be read again; or be missed as a proof when the ring has come round to it. So all of them are written anew, before anything else.
    for (int i = 0; i < ST_INDEX_SECTORS; i++) {
        if (s->bad >> i / 2 & 1) continue;
        if (filled || i / 2 == p ? !(s->sick >> i & 1) && s->gen[i] == g : s->gen[i] && s->gen[i] < g) continue;
        if (!filled && i / 2 == oldest) s->renew = true; else s->fill = true;              // the next record goes there anyway
        if (!(reached >> i / 2 & 1)) continue;
        s_failed |= (uint16_t)(1u << i);
        s->wrong |= (uint16_t)(1u << i);
        if ((s_cured >> i & 1) && good_pairs(s) > PAIRS / 2) leave_out(s, i / 2);          // the others may be needed for sectors that take no records at all
    }
    s->base = filled && s->fill ? r->base : 0;
    return ST_OK;
}

// The same question for versions 1.0 to 1.2. They wrote each record only once, one sector after the other. Another one after the newest valid one shows by its
// last word that it was complete, and by its number that it is not the one from the round before. One of the present format is only the beginning of the change
// to it, or the rest of an earlier one: nothing that the older version would have written. ST_ERR_UNSURE: it is valid after all, and has been noted
static st_err_t old_ring_in_order(store_t *s, int best)
{
    int next = (best + 1) % ST_INDEX_SECTORS;
    uint32_t n = R.number[best];
    if (R.version[next]) return ST_OK;
    for (int t = 0; t < 8; t++) {                // one that hangs may show only now and then what it is
        int v = read_index(s, next);
        if (v > 0) { R.version[next] = (uint8_t)v; R.number[next] = s_rec.head[1]; return ST_ERR_UNSURE; }
        if (v == ERROR || disturbed()) return ST_ERR_FLASH;
        if (!(v = was_complete()) || v == 4) return ST_OK;
        uint32_t number = s_rec.head[1];
        s_rec.head[1] = n + 1 - ST_INDEX_SECTORS;
        if (record_fits(v - 1) == FITS) return ST_OK;              // the old one, only its number is damaged
        s_rec.head[1] = n + 1;
        if (number != n + 1 && record_fits(v - 1) != FITS) return ST_OK;
    }
    return ST_ERR_LOST;
}

// ---- rounds ----

static uint32_t rnd(store_t *s, uint32_t n)      // 0 .. n-1
{
    static uint32_t x = 2463534242u;
    if (s->f.random) return s->f.random() % n;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return x % n;
}

static bool aside(const store_t *s, int slot) { return s->miss[slot] >= ST_MISSES; }
static bool missed(const store_t *s, int slot) { return s->mark[slot] & M_MISSED; }
static bool visible(const store_t *s, uint32_t id) { const st_glass_t *g = &s->glass; return g->shown == id && !g->replace && g->draw == DRAW_IDLE; }

static int round_place(const store_t *s, int slot)
{
    for (int i = 0; i < s->count; i++) if (s->round[i] == slot) return i;
    return -1;
}

static void round_move(store_t *s, int from, int to)
{
    uint16_t x = s->round[from];
    if (from > to) memmove(&s->round[to + 1], &s->round[to], (size_t)(from - to) * sizeof x);
    else memmove(&s->round[from], &s->round[from + 1], (size_t)(to - from) * sizeof x);
    s->round[to] = x;
}

// The photo shown last must not come next, unless there is no other one.
static void round_front(store_t *s)
{
    int i = s->seen, last = s->count - 1;
    while (i < last && (aside(s, s->round[i]) || missed(s, s->round[i]))) i++;
    if (i >= last || s->id[s->round[i]] != s->glass.photo) return;
    if (s->shuffle) {
        int k = i + 1 + (int)rnd(s, (uint32_t)(last - i));
        uint16_t first = s->round[i];
        s->round[i] = s->round[k];
        s->round[k] = first;
    } else round_move(s, i, last);               // in order: the round starts one photo later and ends with this one
}

static void mix(store_t *s, uint16_t *r, int n)
{
    for (int i = n - 1; i > 0; i--) { int k = (int)rnd(s, (uint32_t)i + 1); uint16_t t = r[i]; r[i] = r[k]; r[k] = t; }
}

// A new round is only a proposal until its first photo has been shown. If that drawing does not succeed, or photos are added meanwhile, the old round goes on. Those of the
// old one that have been given up get another try before the next proposal
static void round_new(store_t *s)
{
    memcpy(s->was, s->round, s->count * sizeof s->round[0]);
    s->was_seen = s->seen;
    s->anew = SHOWN_ANY;
    memcpy(s->round, s->order, s->count * sizeof s->order[0]);
    s->seen = 0;
    if (s->shuffle) mix(s, s->round, s->count);
    round_front(s);
}

static void round_old(store_t *s)
{
    if (!s->anew) return;
    memcpy(s->round, s->was, s->count * sizeof s->was[0]);
    s->seen = s->was_seen;
    s->anew = 0;
}
// To be asked first by everything that changes something
static st_err_t change(store_t *s)
{
    st_err_t e = usable(s);
    if (!e) round_old(s);
    return e;
}

static void round_saw(store_t *s, int slot)
{
    int i = round_place(s, slot);
    if (i >= s->seen) round_move(s, i, s->seen++);
}

static void append(store_t *s, int slot)         // a new photo: last in the viewing order, somewhere in the rest of the round
{
    s->order[s->count] = s->round[s->count] = (uint16_t)slot;
    s->count++;
    int last = s->count - 1;
    if (s->shuffle) round_move(s, last, s->seen + (int)rnd(s, (uint32_t)(s->count - s->seen)));
    else if (last > s->seen && s->glass.photo && s->id[s->round[last - 1]] == s->glass.photo) round_move(s, last, last - 1);   // before the one that is on the screen now
    round_front(s);
}

static void hist_drop(store_t *s, int at)
{
    memmove(&s->hist[at], &s->hist[at + 1], (size_t)(s->hist_len - at - 1) * sizeof s->hist[0]);
    s->hist_len--;
}

static bool may_be_visible(const st_glass_t *g, uint32_t id)
{
    if (g->n_maybe > ST_MAYBE) return true;
    for (int i = 0; i < g->n_maybe; i++) if (g->maybe[i] == id) return true;
    return false;
}
static void comes_up(st_glass_t *g, uint32_t id)                   // from now on this one may be visible, at least a part of it
{
    if (!st_is_photo(id) || may_be_visible(g, id)) return;
    if (g->n_maybe < ST_MAYBE) g->maybe[g->n_maybe] = id;
    g->n_maybe++;
}

static void leave(store_t *s, int slot)          // out of order, round and history
{
    int at = st_index_of(s, s->id[slot]), i = round_place(s, slot);
    memmove(&s->order[at], &s->order[at + 1], (size_t)(s->count - at - 1) * sizeof s->order[0]);
    memmove(&s->round[i], &s->round[i + 1], (size_t)(s->count - i - 1) * sizeof s->round[0]);
    s->count--;
    if (i < s->seen) s->seen--;
    for (int k = s->hist_len - 1; k >= 0; k--) if (s->hist[k] == slot) hist_drop(s, k);
    if (may_be_visible(&s->glass, s->id[slot])) s->glass.replace = 1;
    s->id[slot] = 0;
    if (!s->count) s->due = false;               // nothing left to wait for
    round_front(s);
}

// The place in the round of the n-th photo that may come next, -1 = none. When there is none left in line, those that have been set aside get their try. The one
// shown last comes only if there is no other one, and not while it is on the screen. all: also those that have been missed in this search
static int in_line(const store_t *s, int n, bool all)
{
    int k = 0, set_aside = -1, last = -1;
    for (int i = s->seen; i < s->count; i++) {
        int slot = s->round[i];
        if (!all && missed(s, slot)) continue;
        if (s->id[slot] == s->glass.photo) { if (!visible(s, s->id[slot])) last = i; }
        else if (!aside(s, slot)) s_tmp[k++] = (uint16_t)i;
        else if (set_aside < 0) set_aside = i;
    }
    return k ? s_tmp[(n - 1) % k] : set_aside >= 0 ? set_aside : last;
}

void st_search(store_t *s)
{
    round_old(s);
    for (int i = 0; i < s->slots; i++) s->mark[i] &= (uint8_t)~(M_MISSED | M_NOTED);
}

bool st_waits(const store_t *s)
{
    for (int i = s->seen; i < s->count; i++) if (missed(s, s->round[i]) && !aside(s, s->round[i])) return true;
    return false;
}

bool st_open(const store_t *s)
{
    const uint16_t *r = s->anew ? s->was : s->round;
    for (int i = s->anew ? s->was_seen : s->seen; i < s->count; i++) if (!aside(s, r[i])) return true;
    return false;
}

uint32_t st_next(store_t *s, int n)
{
    if (!s->ready || !s->count || n < 1) return 0;
    for (;;) {
        int i = in_line(s, n, false);
        if (i >= 0) {
            uint32_t id = s->id[s->round[i]];
            if (s->anew) s->anew = id;
            return id;
        }
        if (s->anew || st_waits(s)) return 0;
        round_new(s);
    }
}

uint32_t st_return(const store_t *s)
{
    const uint16_t *r = s->anew ? s->was : s->round;
    for (int i = !s->ready ? -1 : (s->anew ? s->was_seen : s->seen) - 1; i >= 0; i--) if (!missed(s, r[i])) return s->id[r[i]];
    return 0;
}

uint32_t st_peek(const store_t *s, int n)
{
    if (!s->ready || !s->count) return 0;
    int i = in_line(s, n, true);
    return i >= 0 ? s->id[s->round[i]] : SHOWN_ANY;
}

void st_missed(store_t *s, uint32_t id)
{
    int slot = find_slot(s, id), i;
    if (slot < 0) return;
    s->mark[slot] |= M_MISSED;
    if ((i = round_place(s, slot)) >= s->seen) round_move(s, i, s->count - 1);
}

void st_overdue(store_t *s, bool due)
{
    round_old(s);                                // the search has come to nothing
    if (s->due != due) s->stale = true;
    s->due = due;
}

bool st_count_misses(store_t *s, uint32_t *at, uint32_t now_ms)
{
    bool any = false;
    for (int i = 0; i < s->slots; i++) {
        if (!missed(s, i) || aside(s, i)) continue;
        if (!(s->mark[i] & M_NOTED)) {
            if (at[i] && now_ms - at[i] < ST_MISS_MS) continue;
            s->miss[i]++;
            s->mark[i] |= M_NOTED;
            any = s->stale = true;
        }
        at[i] = now_ms ? now_ms : UINT32_MAX;
    }
    return any;
}

int st_unreadable(const store_t *s)
{
    int n = 0;
    for (int i = 0; i < s->slots; i++) n += s->state[i] == SL_LIVE && aside(s, i);
    return n;
}

uint32_t st_back(const store_t *s)
{
    if (!s->ready || !s->count) return 0;
    int here = find_slot(s, s->glass.photo), i = s->hist_len - 1;
    while (i >= 0 && s->hist[i] != here) i--;
    if (here >= 0 && i > 0) return s->id[s->hist[i - 1]];
    if (here < 0) return s->hist_len ? s->id[s->hist[s->hist_len - 1]] : 0;   // it has been deleted
    if (s->count < 2) return 0;
    return st_id_at(s, (st_index_of(s, s->glass.photo) + s->count - 1) % s->count);      // nothing older is known: the one before it in the list
}

st_err_t st_set_shuffle(store_t *s, bool on)
{
    st_err_t e = change(s);
    if (e || s->shuffle == on) return e;
    s->shuffle = on;
    uint16_t *r = s->round + s->seen;
    int n = s->count - s->seen;
    if (on) mix(s, r, n);
    else for (int i = 0, k = 0; i < s->count && k < n; i++) {      // in the viewing order
        int at = round_place(s, s->order[i]);
        if (at >= s->seen + k) round_move(s, at, s->seen + k++);
    }
    round_front(s);
    return write_index(s);
}

st_err_t st_draw_begin(store_t *s, uint32_t id, st_how_t how)
{
    st_err_t e = usable(s);
    if (e) return e;
    st_glass_t *g = &s->glass;
    int slot = st_is_photo(id) ? find_slot(s, id) : -1;
    if (how == HOW_SHOW && s->anew == id) how = HOW_FIRST;
    round_old(s);
    if (slot >= 0) s->miss[slot] = 0;            // its picture has just been read
    g->flight = id;
    g->how = (uint8_t)how;
    if (how == HOW_INSTEAD) s->due = true;
    if (g->draw != DRAW_RUNNING && g->stuck < 255) g->stuck++;     // until it has ended: see st_glass_t. RUNNING: this record was written before, but with an error, so nothing was drawn
    g->draw = DRAW_RUNNING;
    comes_up(g, id);
    return write_index(s);
}

st_err_t st_draw_end(store_t *s, bool ok)
{
    st_err_t e = change(s);
    if (e) return e;
    st_glass_t *g = &s->glass;
    if (g->draw == DRAW_IDLE) return ST_OK;
    if (!ok) {                                   // nobody knows what is on the screen now. The round stays where it was.
        g->draw = DRAW_FAILED;
        g->shown = 0;
        return write_index(s);
    }
    int slot = st_is_photo(g->flight) ? find_slot(s, g->flight) : -1;
    g->shown = g->flight;
    g->replace = st_is_photo(g->flight) && slot < 0;               // deleted while it was being drawn
    g->n_maybe = 0;
    comes_up(g, g->flight);
    if (g->how == HOW_FIRST) { round_new(s); s->anew = 0; }        // now the new round has begun, also if somebody has deleted this photo while it was being drawn
    if (slot >= 0) {
        round_saw(s, slot);
        if ((g->how == HOW_SHOW || g->how == HOW_FIRST) && !(s->hist_len && s->hist[s->hist_len - 1] == slot)) {
            if (s->hist_len == ST_HISTORY) hist_drop(s, 0);
            s->hist[s->hist_len++] = (uint16_t)slot;
        }
    }
    if (st_is_photo(g->flight)) g->photo = g->flight;
    g->flight = 0;
    g->draw = DRAW_IDLE;
    g->cut_off = g->stuck = 0;                   // only a complete drawing proves that battery and panel can do it
    if (g->how != HOW_INSTEAD) s->due = false;
    round_front(s);
    return write_index(s);
}

st_err_t st_draw_cut(store_t *s, st_cut_t why)
{
    st_err_t e = change(s);
    st_glass_t *g = &s->glass;
    if (e || g->draw != DRAW_RUNNING) return e;
    g->draw = DRAW_FAILED;
    g->shown = 0;
    if (why != CUT_CRASH && g->stuck) g->stuck--;                  // the panel had no time to end it
    if (why == CUT_POWER && g->cut_off < 255) g->cut_off++;
    return write_index(s);
}

// ---- mounting ----

typedef struct {                                 // what the records of version 1.2 and of this one have in common
    uint32_t next_id, next_seq;
    uint16_t count, seen, cursor, hist_len;
    const uint16_t *hist, *order, *round;
    const uint32_t *id;
    const uint8_t *state;                        // slot_state_t + 16 * miss
} list_t;

static bool load_list(store_t *s, const list_t *r)
{
    static uint8_t in_order[ST_MAX_SLOTS], in_round[ST_MAX_SLOTS];
    memset(in_order, 0, sizeof in_order);
    memset(in_round, 0, sizeof in_round);
    if (r->count > s->slots || r->seen > r->count || r->hist_len > ST_HISTORY) return false;
    int live = 0;
    for (int i = 0; i < s->slots; i++) {
        uint8_t st = r->state[i] & 15;
        if (st > SL_QUARANTINE || (st == SL_LIVE) != (r->id[i] != 0) || r->id[i] >= r->next_id) return false;
        set_state(s, i, st);
        s->id[i] = r->id[i];
        s->miss[i] = r->state[i] >> 4;
        live += st == SL_LIVE;
    }
    if (live != r->count) return false;
    for (int i = 0; i < r->count; i++) {
        uint16_t a = r->order[i], b = r->round[i];
        if (a >= s->slots || b >= s->slots || !s->id[a] || !s->id[b] || in_order[a]++ || in_round[b]++) return false;
        s->order[i] = a;
        s->round[i] = b;
    }
    for (int i = 0; i < r->hist_len; i++) { if (r->hist[i] >= s->slots || !s->id[r->hist[i]]) return false; s->hist[i] = r->hist[i]; }
    s->count = r->count;
    s->seen = r->seen;
    s->hist_len = r->hist_len;
    s->next_id = r->next_id;
    s->next_seq = r->next_seq;
    s->last_slot = r->cursor < s->slots ? r->cursor : -1;
    return true;
}

static void set_alloc(store_t *s, uint16_t slot, st_upload_t u)
{
    s->alloc_slot = slot < s->slots && s->state[slot] == SL_DIRTY && u.id ? slot : -1;
    if (s->alloc_slot >= 0) s->alloc = u;
}

static bool load(store_t *s)
{
    const index_rec_t *r = &s_rec.v4;
    if (!load_list(s, &(list_t){ r->next_id, r->next_seq, r->count, r->seen, r->cursor, r->hist_len, r->hist, r->order, r->round, r->id, r->state })
        || r->glass.n_maybe > ST_MAYBE + 1) return false;
    s->glass = r->glass;
    s->shuffle = r->flags & F_SHUFFLE;
    s->due = r->flags & F_DUE;
    s->wipe = r->wipe;
    memcpy(s->done, r->done, sizeof s->done);
    set_alloc(s, r->alloc_slot, r->alloc);
    return true;
}

static bool load_v3(store_t *s)
{
    static uint8_t state[ST_MAX_SLOTS];
    const index3_rec_t *r = &s_rec.v3;
    const old_glass_t *o = &r->glass;
    st_glass_t *g = &s->glass;
    for (int i = 0; i < ST_MAX_SLOTS; i++) state[i] = r->state[i / 2] >> (i % 2 * 4) & 15;
    if (!load_list(s, &(list_t){ r->next_id, r->next_seq, r->count, r->seen, r->cursor, r->hist_len, r->hist, r->order, r->round, r->id, state })) return false;
    *g = (st_glass_t){ .shown = o->shown, .photo = o->photo, .flight = o->flight, .draw = o->draw, .how = o->how, .replace = o->replace, .cut_off = o->cut_off };
    if (g->draw != DRAW_IDLE) g->n_maybe = ST_MAYBE + 1;           // it did not note which ones may be visible after a drawing that did not succeed
    else comes_up(g, g->shown);
    s->shuffle = r->flags & F_SHUFFLE;
    set_alloc(s, r->alloc_slot, (st_upload_t){ .id = r->alloc_id });
    return true;
}

static void remember(store_t *s, st_upload_t u)
{
    memmove(&s->done[1], &s->done[0], sizeof s->done - sizeof s->done[0]);
    s->done[0] = u;
}

static void no_alloc(store_t *s)
{
    if (s->alloc_slot >= 0) s->miss[s->alloc_slot] = 0;
    s->alloc_slot = -1;
    s->alloc = (st_upload_t){ 0 };
}

// The power failed while this upload was being stored. If it is complete, only the record about it is missing. The header is written last, and its CRC last in it.
// h = NULL: the header cannot be read
static void decide_upload(store_t *s, const slot_hdr_t *h)
{
    int i = s->alloc_slot;
    bool ours = h && hdr_valid(h) && h->id == s->alloc.id;
    if (ours && picture_ok(s, i, h->data_crc)) {
        set_state(s, i, SL_LIVE);
        s->id[i] = h->id;
        remember(s, (st_upload_t){ .id = h->id, .crc = h->data_crc, .added = h->added, .tx = h->tx });
        append(s, i);
        s->adopted = h->id;
        no_alloc(s);
    } else if ((h && !ours && (hdr_cut_off(h) || !hdr_resembles(h))) || ++s->miss[i] >= ST_MISSES) no_alloc(s);      // it was not, or nobody will ever know
    else { s->mark[i] |= M_DOUBT; s->stale = true; return; }
    s->renew = true;                             // decided, and the next start has to find the same
}

// The power may have failed while the last cells of that header were being programmed: then it can be read today, and another day it cannot. Programming the same once more
// makes them firm. If that does not work the upload has failed: nobody has been told anything else, because the record comes first
static void make_firm(store_t *s)
{
    int slot = find_slot(s, s->adopted);
    slot_hdr_t h;
    s->adopted = 0;
    if (slot < 0) return;                        // deleted before any record had it
    if (!read_hdr(s, slot, &h) && hdr_valid(&h) && !s->f.write(s->f.ctx, slot_off(slot) + ST_HDR_OFF, &h, offsetof(slot_hdr_t, live))
        && !read_hdr(s, slot, &h) && hdr_valid(&h)) return;
    leave(s, slot);
    set_state(s, slot, SL_DIRTY);
}

static st_err_t check_slots(store_t *s)          // does every slot hold what the index says?
{
    for (int i = 0; i < s->slots; i++) {
        slot_hdr_t h;
        bool can = read_hdr(s, i, &h) == ST_OK;
        if (!can && !flash_works(s)) return ST_ERR_FLASH;
        switch (s->state[i]) {
        case SL_LIVE:
            if (can && hdr_valid(&h) && h.id == s->id[i]) break;
            if (can && hdr_whole(&h) && !h.live && h.id == s->id[i]) {        // marked as deleted: only the record about it is missing
                leave(s, i);
                set_state(s, i, SL_DIRTY);
                s->renew = true;
            } else set_bad(s, i);                                  // stays in the list and keeps its slot
            break;
        case SL_DIRTY:                                             // was deleted, or is an upload that failed: erased whatever it holds
            if (i == s->alloc_slot) decide_upload(s, can ? &h : NULL);
            break;
        case SL_BLANK: case SL_FOREIGN:
            if (!can || (s->state[i] == SL_BLANK ? !hdr_blank(&h) : hdr_resembles(&h))) s->mark[i] |= M_ODD;
            break;
        default: break;
        }
    }
    return ST_OK;
}

// A frame with an index of version 1.0 or 1.1, or with none. s_rec holds the old index (version 0 = none: version 1.0 wrote its first one only with the first
// deletion or a new order). These versions did not say what is in which slot, so the headers have to tell it. They did not list a photo before the next change after its
// upload, either: a header that cannot be read may always be that of a photo.
static st_err_t first_use(store_t *s, int version)
{
    enum { KNOWN, EMPTY, STRANGE, PERHAPS };     // what the header says: a photo or a deleted one; it is blank; something else; it is damaged, or cannot be read, and may be a photo's
    static uint32_t seq[ST_MAX_SLOTS];
    static uint8_t found[ST_MAX_SLOTS], header[ST_MAX_SLOTS], placed[ST_MAX_SLOTS];
    uint32_t n = version == 2 ? s_rec.v2.count : version ? s_rec.v1.count : 0, floor_id = version == 2 ? s_rec.v2.floor_id : 0;
    const uint32_t *ids = version == 2 ? s_rec.v2.ids : s_rec.v1.ids;
    bool scrub_all = version == 2 && (s_rec.v2.flags & 1);
    memset(found, 0, sizeof found);
    memset(placed, 0, sizeof placed);
    if (version) s->next_id = s_rec.v2.next_id;  // at the same place in both
    if (version == 2) { s->next_seq = s_rec.v2.next_seq; if (s_rec.v2.cursor < s->slots) s->last_slot = s_rec.v2.cursor; }
    if (!s->next_id) s->next_id = 1;
    if (!s->next_seq) s->next_seq = 1;
    for (int i = 0; i < s->slots; i++) {
        slot_hdr_t h;
        bool can = read_hdr(s, i, &h) == ST_OK, whole = can && hdr_whole(&h), listed = false;
        if (!can && !flash_works(s)) return ST_ERR_FLASH;
        // A damaged header, but its id is in the list and its mark says that it was not deleted
        bool damaged = can && !whole && hdr_resembles(&h) && bits(~h.live) <= 3;
        for (uint32_t k = 0; k < n && (whole || damaged); k++) if (ids[k] == h.id) { listed = true; found[k] = 1; }
        if (whole && h.id >= s->next_id) s->next_id = h.id + 1;
        header[i] = whole ? KNOWN : !can || damaged ? PERHAPS : hdr_blank(&h) ? EMPTY : STRANGE;
        int twin = whole || damaged ? find_slot(s, h.id) : -1;
        if (whole && h.id < floor_id) set_state(s, i, SL_DIRTY);
        else if (can && (hdr_valid(&h) || (damaged && listed && h.id >= floor_id))) {
            if (twin >= 0) {                     // version 1.0 could store an upload twice when its first try looked wrong. The one that is right stays
                bool better = whole && ((s->mark[twin] & M_BAD) || !picture_ok(s, twin, h.data_crc));
                int other = better ? twin : i;
                if (better) s->id[twin] = 0;
                set_state(s, other, SL_QUARANTINE);
                if (!better) continue;
            }
            set_state(s, i, SL_LIVE);
            s->id[i] = h.id;
            seq[i] = h.seq;
            if (damaged) set_bad(s, i);
            else if (h.seq >= s->next_seq) { s->next_seq = h.seq + 1; s->last_slot = i; }
        } else if (whole) set_state(s, i, SL_DIRTY);
        else set_state(s, i, !can || hdr_resembles(&h) ? SL_QUARANTINE : SL_FOREIGN);
    }
    // Is a photo listed, but nowhere to be found? If it is only one, and there is only one place where it could be, it stays in the list as damaged: perhaps the next start can
    // read it again. Otherwise nobody knows which of these places holds it, so none of them is erased or written to, not even if everything else is to be erased
    int missing = 0, places = 0, at = 0;
    uint32_t id = 0;
    for (uint32_t k = 0; k < n; k++) if (ids[k] && ids[k] >= floor_id && !found[k]) { missing++; id = ids[k]; }
    for (int i = 0; i < s->slots; i++) if (header[i] == PERHAPS && s->state[i] == SL_QUARANTINE) { places++; at = i; }
    if (missing == 1 && places == 1) { set_state(s, at, SL_LIVE); s->id[at] = id; set_bad(s, at); missing = 0; }
    for (int i = 0; i < s->slots; i++) {
        if (header[i] != EMPTY && header[i] != STRANGE) continue;
        if (scrub_all && !missing) set_state(s, i, SL_DIRTY);
        else if (header[i] == STRANGE && missing) set_state(s, i, SL_QUARANTINE);
    }
    for (uint32_t k = 0; k < n; k++) {
        int slot = find_slot(s, ids[k]);
        if (slot >= 0 && !placed[slot]) { placed[slot] = 1; s->order[s->count++] = (uint16_t)slot; }
    }
    for (;;) {   // the rest, oldest upload first
        int pick = -1;
        for (int i = 0; i < s->slots; i++) if (s->id[i] && !placed[i] && (pick < 0 || seq[i] < seq[pick])) pick = i;
        if (pick < 0) break;
        placed[pick] = 1;
        s->order[s->count++] = (uint16_t)pick;
    }
    memcpy(s->round, s->order, s->count * sizeof s->order[0]);
    s->first = true;
    return ST_OK;
}

void st_import(store_t *s, uint32_t shown, uint32_t photo)
{
    if (!s->ready || !s->first) return;
    st_glass_t *g = &s->glass;
    int pos = st_index_of(s, photo);
    g->shown = shown;
    g->photo = photo;
    if (shown) comes_up(g, shown); else g->n_maybe = ST_MAYBE + 1;
    g->replace = st_is_photo(shown) && st_index_of(s, shown) < 0;
    s->seen = (uint16_t)(pos + 1);               // it goes on where it was
}

static st_err_t begin(store_t *s, const st_flash_t *f)             // nothing known yet
{
    st_flash_t copy = *f;                        // f may lie inside *s when mounting again
    memset(s, 0, sizeof *s);
    s->f = copy;
    s->next_id = s->next_seq = 1;
    s->index_sector = s->last_slot = s->alloc_slot = -1;
    if (s->f.size < ST_INDEX_BYTES + ST_SLOT_BYTES) return ST_ERR_ARG;
    uint32_t n = (s->f.size - ST_INDEX_BYTES) / ST_SLOT_BYTES;
    s->slots = (uint16_t)(n > ST_MAX_SLOTS ? ST_MAX_SLOTS : n);
    return ST_OK;
}

static st_err_t finish(store_t *s, st_err_t e)   // nothing half known may be used
{
    if (e) { memset(s, 0, sizeof *s); s->index_sector = s->last_slot = s->alloc_slot = -1; }
    s->ready = !e;
    return e;
}

static st_err_t mount(store_t *s)
{
    st_err_t e;
    look_at_ring(s);
    int best = fetch_newest(s, true), old;
    if (best >= 0) {
        const index_rec_t *r = &s_rec.v4;
        s->index_seq = R.number[best];
        s->bad = r->bad;
        old = newest(s, false);
        for (int i = 0; i < ST_INDEX_SECTORS; i++) if ((s->bad >> i / 2 & 1) && R.version[i] && !(s_dropped >> i & 1)) s->relic |= (uint16_t)(1u << i);
        // Records of older versions beside it: the filling has not got there yet. Or else an older version has been at work since, and its record counts.
        if (old < 0 || ((r->flags & F_FILL) && R.number[old] <= r->base)) {
            if ((e = ring_in_order(s, best))) return e;
            return load(s) ? check_slots(s) : ST_ERR_LOST;
        }
    }
    s->fill = s->stale = true;
    int tries = 0;
    do {
        if ((old = fetch_newest(s, false)) < 0) {
            if (R.error || disturbed()) return ST_ERR_FLASH;
            return s->f.used || R.trace ? ST_ERR_LOST : first_use(s, 0);
        }
        e = old_ring_in_order(s, old);
    } while (e == ST_ERR_UNSURE && ++tries < 4);
    if (e || !fetch(s, old)) return e && e != ST_ERR_UNSURE ? e : ST_ERR_FLASH;
    // The pair of the next sector is the last one to be written over: as long as there is no new record, that sector has to be able to say what it was
    s->index_sector = (old + 1) % ST_INDEX_SECTORS;
    s->base = R.number[old];
    if (s->base > s->index_seq) s->index_seq = s->base;
    int version = R.version[old];
    if (version < 3) return first_use(s, version);
    return load_v3(s) ? check_slots(s) : ST_ERR_LOST;
}

st_err_t st_mount(store_t *s, const st_flash_t *f)
{
    st_err_t e = begin(s, f);
    return finish(s, e ? e : mount(s));
}

st_err_t st_start_over(store_t *s, const st_flash_t *f)
{
    st_err_t e = begin(s, f);
    if (e) return finish(s, e);
    look_at_ring(s);
    int last = newest(s, true);
    if (last < 0) last = newest(s, false);
    for (int i = 0; i < ST_INDEX_SECTORS; i++) {
        if (R.number[i] > s->index_seq) s->index_seq = R.number[i];
        if (s->gen[i] > s->index_seq) s->index_seq = s->gen[i];
        int v = R.version[i] ? read_index(s, i) : 0;
        uint32_t next = v == 4 ? s_rec.v4.next_id : v > 0 ? s_rec.v1.next_id : 0;           // at the same place in the older ones
        if (next > s->next_id) s->next_id = next;
        s->gen[i] = 0;
    }
    s->sick = (uint16_t)~0u;
    for (int i = 0; i < s->slots; i++) {
        slot_hdr_t h;
        if (read_hdr(s, i, &h) == ST_OK && hdr_whole(&h) && h.id >= s->next_id) s->next_id = h.id + 1;
        set_state(s, i, SL_DIRTY);
    }
    s->next_id += JUMP;
    s->index_seq += JUMP;
    s->index_sector = last;
    s->base = UINT32_MAX;                        // while filling, no older record counts, whatever its number
    s->fill = true;
    s->glass.replace = 1;                        // whatever is on the screen, it does not belong there any more
    s->glass.n_maybe = ST_MAYBE + 1;
    s->ready = true;
    if ((e = write_index(s))) { s->suspect = false; e = write_index(s); }          // a sector that fails twice is left out
    return finish(s, e);
}

// ---- changes ----

static void now_blank(store_t *s, int slot) { set_state(s, slot, SL_BLANK); s->erased++; s->stale = true; }

// Is all of this place blank? The index is looked at before and after each sector. If it cannot be seen, nothing is known about this place, and it is not its fault: the
// store has to be mounted again
static st_err_t ask_blank(store_t *s, int slot, bool *blank)
{
    for (int t = 0; t < 3; t++)                  // a disturbed reading is no reason to give it up
        for (uint32_t o = 0; sees_index(s); o += ST_SECTOR) {
            *blank = o == ST_SLOT_BYTES;
            if (*blank || !blank_at(s, slot_off(slot) + o, ST_SECTOR)) return ST_OK;
        }
    return broken(s, ST_ERR_FLASH);
}

// Only ever called for DIRTY slots, and when the list is settled. The address cannot leave the slot. BLANK afterwards means: read back as blank, and firmly so. A sector
// whose erasing was cut off may look blank and lose that again. So the last sector, with the header, holds something until all others are done: a slot that looks blank
// altogether (blank: ask_blank has just said so) has been erased but for the last moment of the last sector, and only that is done again. A sector that cannot be erased
// does not save the others, and what it holds is written over: programming may still work. At once, for it may look blank all the same.
static st_err_t erase_slot(store_t *s, int slot, bool blank)
{
    static const uint32_t zero;
    uint32_t from = slot_off(slot), refused = 0;
    if (s->state[slot] != SL_DIRTY || s->id[slot]) return ST_ERR_ARG;
    if (!blank) s->f.write(s->f.ctx, from + ST_HDR_OFF + offsetof(slot_hdr_t, live), &zero, sizeof zero);
    for (uint32_t o = blank ? ST_SLOT_BYTES - ST_SECTOR : 0; o < ST_SLOT_BYTES; o += ST_SECTOR) {
        if (!s->f.erase(s->f.ctx, from + o, ST_SECTOR)) continue;
        refused |= 1u << o / ST_SECTOR;
        overwrite(s, from + o, ST_SECTOR);
    }
    st_err_t e = ask_blank(s, slot, &blank);
    if (e) return e;
    if (blank && !refused) { now_blank(s, slot); return ST_OK; }
    for (uint32_t o = 0; o < ST_SLOT_BYTES; o += ST_SECTOR) if (!(refused >> o / ST_SECTOR & 1) && !blank_at(s, from + o, ST_SECTOR)) overwrite(s, from + o, ST_SECTOR);
    s->mark[slot] |= M_TRIED;
    return refused ? ST_ERR_FLASH : ST_ERR_VERIFY;
}

static bool to_erase(const store_t *s, int slot) { return s->state[slot] == SL_DIRTY && !(s->mark[slot] & (M_TRIED | M_DOUBT)); }
static bool unused(const store_t *s, int slot) { return (s->state[slot] == SL_BLANK || s->state[slot] == SL_FOREIGN) && !(s->mark[slot] & M_ODD); }

int st_free(const store_t *s)
{
    int n = 0;
    for (int i = 0; i < s->slots; i++) n += unused(s, i) || (s->state[i] == SL_DIRTY && !(s->mark[i] & M_TRIED));
    return n;
}

int st_foreign(const store_t *s)
{
    int n = 0;
    for (int i = 0; i < s->slots; i++) n += s->state[i] == SL_FOREIGN || s->state[i] == SL_QUARANTINE || (s->mark[i] & M_ODD);
    return n;
}

bool st_has_work(const store_t *s)
{
    if (!s->ready || s->suspect) return false;
    for (int i = 0; i < s->slots; i++) if (to_erase(s, i)) return true;
    return s->stale || !st_settled(s) || s->wipe || s->relic;
}

bool st_settled(const store_t *s) { return !s->renew && !s->fill; }

st_err_t st_settle(store_t *s)
{
    st_err_t e = change(s);
    return e || st_settled(s) ? e : write_index(s);
}

st_err_t st_scrub_step(store_t *s)
{
    st_err_t e = change(s);
    if (e) return e;
    if (!st_settled(s)) return write_index(s);   // first of all the list itself: what follows cannot be undone
    if (s->relic) { drop_relics(s); return ST_OK; }
    for (int i = 0; i < s->slots && s->erased < ST_NOTE; i++) {
        bool blank;                              // erased before, and there was no time to write that down
        if (!to_erase(s, i) || s->miss[i]) continue;
        if ((e = ask_blank(s, i, &blank))) return e;
        if (!(e = erase_slot(s, i, blank))) { if (blank) continue; return ST_OK; }
        if (s->suspect) return e;
        s->miss[i] = 1;                          // noted at once: after the next start, too, all others go first
        s->stale = true;
        break;
    }
    if (s->stale || s->wipe) return write_index(s);
    for (int i = 0; i < s->slots; i++) {         // nothing else is left but those that could not be erased before: a few more tries, one with each start
        if (!to_erase(s, i)) continue;
        e = erase_slot(s, i, false);
        if (s->suspect) return e;
        if (e && ++s->miss[i] >= ST_MISSES) set_state(s, i, SL_QUARANTINE);
        return write_index(s);                   // at once, or a frame that has time for only one step would go on for ever
    }
    return ST_OK;
}

st_err_t st_checkpoint(store_t *s)
{
    st_err_t e = change(s);
    return e || (!s->stale && st_settled(s)) ? e : write_index(s);
}

// The next slot to write to, going round: it must be free by the index AND look free. Each place that cannot be erased takes seconds: after three of them no others are
// tried, and if there is nothing else, that is a flash error. Whether the frame is full is not known then
static st_err_t find_room(store_t *s, int *slot)
{
    int refused = 0;
    for (int k = 1; k <= s->slots; k++) {
        int i = (s->last_slot + k + s->slots) % s->slots;
        if (to_erase(s, i) && refused < 3 && erase_slot(s, i, false)) refused++;
        if (s->suspect) return ST_ERR_FLASH;
        if (!unused(s, i)) continue;
        slot_hdr_t h;
        st_err_t e = read_hdr(s, i, &h);
        if (e && !flash_works(s)) return broken(s, e);
        if (e || (s->state[i] == SL_BLANK ? !hdr_blank(&h) : hdr_resembles(&h))) { s->mark[i] |= M_ODD; continue; }
        *slot = i;
        return ST_OK;
    }
    return refused < 3 ? ST_ERR_FULL : ST_ERR_FLASH;
}

static st_err_t write_slot(store_t *s, int slot, const slot_hdr_t *h, const uint8_t *frame)
{
    uint32_t base = slot_off(slot);
    slot_hdr_t back;
    bool blank;
    st_err_t e = ask_blank(s, slot, &blank);
    if (!e && !blank && !(e = erase_slot(s, slot, false))) set_state(s, slot, SL_DIRTY);           // as recorded
    if (e) return e;
    // Cells whose programming was cut off may be read as 1 today and as 0 later. This word is firm before the first of them: so the place cannot look blank any more
    static const uint32_t begun;
    if (s->f.write(s->f.ctx, base + ST_SLOT_BYTES - sizeof begun, &begun, sizeof begun)) return ST_ERR_FLASH;
    if (s->f.write(s->f.ctx, base, frame, ST_FRAME_BYTES)) return ST_ERR_FLASH;
    if (!picture_ok(s, slot, h->data_crc)) return ST_ERR_VERIFY;
    if (s->f.write(s->f.ctx, base + ST_HDR_OFF, h, offsetof(slot_hdr_t, live)) || read_hdr(s, slot, &back)) return ST_ERR_FLASH;
    return hdr_valid(&back) && back.id == h->id && back.hdr_crc == h->hdr_crc ? ST_OK : ST_ERR_VERIFY;
}

st_err_t st_add(store_t *s, const st_meta_t *meta, const uint8_t *frame, uint32_t *id_out)
{
    st_err_t e = st_settle(s), last = ST_ERR_FULL;             // the list first: making room cannot be undone
    if (e) return e;
    slot_hdr_t h = { .magic = SLOT_MAGIC, .len = ST_FRAME_BYTES,
                     .data_crc = crc32_update(0, frame, ST_FRAME_BYTES), .taken = meta->taken, .added = meta->added,
                     .orientation = meta->orientation & 3, .flags = meta->flags, .tx = meta->tx };
    for (int i = 0; i < ST_TITLE_MAX - 1 && meta->title[i]; i++) h.title[i] = meta->title[i];
    s->begun = 0;
    if (s->alloc_slot >= 0) {                    // one that may be complete: nobody was told so, and its sender is here again
        s->mark[s->alloc_slot] &= (uint8_t)~M_DOUBT;
        no_alloc(s);
    }
    for (int tries = 0; tries < 3 && !s->suspect; tries++) {       // on a bad slot, try the next free one
        int slot;
        if ((e = find_room(s, &slot))) { if (!tries) last = e; break; }
        h.id = s->next_id++;
        h.seq = s->next_seq++;
        h.hdr_crc = crc32_update(0, &h, offsetof(slot_hdr_t, hdr_crc));
        st_upload_t u = { .id = h.id, .crc = h.data_crc, .added = h.added, .tx = h.tx };
        set_state(s, slot, SL_DIRTY);
        s->alloc_slot = s->last_slot = slot;
        s->alloc = u;
        if ((e = write_index(s))) return e;      // from here on the slot is known to need erasing, and the id is used up
        last = write_slot(s, slot, &h, frame);
        no_alloc(s);                             // decided: an attempt that failed is never taken for a photo later
        if (last) {
            // Its remains go away before the next attempt. If that fails too, the record keeps the slot for later.
            if (s->state[slot] == SL_BLANK) set_state(s, slot, SL_DIRTY);
            if (!s->suspect) erase_slot(s, slot, false);
            s->stale = true;
            continue;
        }
        set_state(s, slot, SL_LIVE);
        s->id[slot] = h.id;
        remember(s, u);
        append(s, slot);
        if ((e = write_index(s))) return e;      // the photo is complete: mounting again finds it by the record before
        if (id_out) *id_out = h.id;
        return ST_OK;
    }
    if (s->suspect) return ST_ERR_FLASH;
    if (s->stale && last != ST_ERR_FULL && (e = write_index(s))) return e;
    return last;
}

void st_upload_begins(store_t *s) { s->begun = s->next_id; }

uint32_t st_find_upload(store_t *s, uint16_t tx, uint32_t crc, uint32_t added, st_err_t *err)
{
    *err = tx ? st_settle(s) : usable(s);        // whatever the answer is, it has to hold
    if (!tx || *err) return 0;
    const st_upload_t *a = &s->alloc;            // was cut off, and at this start it could not be read whether it is complete. Version 1.2 did not note what it was
    if (s->alloc_slot >= 0 && (s->mark[s->alloc_slot] & M_DOUBT) && (!s->begun || a->id >= s->begun)
        && (!a->tx || (a->tx == tx && a->crc == crc && a->added == added))) *err = ST_ERR_UNSURE;
    for (int k = 0; k < ST_JOURNAL; k++) {
        const st_upload_t *u = &s->done[k];
        if (u->tx == tx && u->crc == crc && u->added == added && find_slot(s, u->id) >= 0) { *err = ST_OK; return u->id; }
    }
    for (int i = s->count - 1; i >= 0; i--) {
        int slot = s->order[i], k = 0;
        slot_hdr_t h;
        while (k < ST_JOURNAL && s->done[k].id != s->id[slot]) k++;
        if (k < ST_JOURNAL) continue;            // known, and another one
        if (read_hdr(s, slot, &h) == ST_OK && hdr_valid(&h) && h.id == s->id[slot]) {
            if (h.tx == tx && h.data_crc == crc && h.added == added) { *err = ST_OK; return h.id; }
        } else if (!s->begun || s->id[slot] >= s->begun) *err = ST_ERR_UNSURE;
    }
    return 0;
}

st_err_t st_meta(store_t *s, uint32_t id, st_meta_t *out)
{
    if (!s->ready) return ST_ERR_CLOSED;
    int slot = find_slot(s, id);
    if (slot < 0) return ST_ERR_NOT_FOUND;
    slot_hdr_t h;
    st_err_t e = read_hdr(s, slot, &h);
    if (e) return e;
    if (!hdr_valid(&h) || h.id != id) return ST_ERR_VERIFY;
    *out = (st_meta_t){ .id = h.id, .crc = h.data_crc, .taken = h.taken, .added = h.added,
                        .orientation = h.orientation, .flags = h.flags, .tx = h.tx };
    memcpy(out->title, h.title, ST_TITLE_MAX);
    out->title[ST_TITLE_MAX - 1] = 0;
    return ST_OK;
}

st_err_t st_read(store_t *s, uint32_t id, uint32_t off, void *buf, uint32_t len)
{
    if (!s->ready) return ST_ERR_CLOSED;
    int slot = find_slot(s, id);
    if (slot < 0) return ST_ERR_NOT_FOUND;
    if (off > ST_FRAME_BYTES || len > ST_FRAME_BYTES - off) return ST_ERR_ARG;
    return s->f.read(s->f.ctx, slot_off(slot) + off, buf, len) ? ST_ERR_FLASH : ST_OK;
}

st_err_t st_read_checked(store_t *s, uint32_t id, uint8_t *frame)
{
    st_meta_t m;
    st_err_t e = st_meta(s, id, &m);
    if (!e) e = st_read(s, id, 0, frame, ST_FRAME_BYTES);
    if (!e && crc32_update(0, frame, ST_FRAME_BYTES) != m.crc) e = ST_ERR_VERIFY;
    return e;
}

st_err_t st_delete(store_t *s, uint32_t id)
{
    st_err_t e = change(s);
    if (e) return e;
    int slot = find_slot(s, id);
    if (slot < 0) return ST_ERR_NOT_FOUND;
    leave(s, slot);
    set_state(s, slot, SL_DIRTY);
    if ((e = write_index(s))) return e;          // decided. From here on the photo is gone, whatever happens to the rest
    return erase_slot(s, slot, false) ? ST_ERR_FLASH : ST_OK;       // it begins with a second, independent sign of it in the header
}

st_err_t st_reorder(store_t *s, const uint32_t *ids, uint32_t n)
{
    static uint8_t placed[ST_MAX_SLOTS];
    memset(placed, 0, sizeof placed);
    uint16_t k = 0;
    st_err_t e = change(s);
    if (e) return e;
    for (uint32_t i = 0; i < n; i++) {
        int slot = find_slot(s, ids[i]);
        if (slot < 0) return ST_ERR_NOT_FOUND;
        if (placed[slot]) return ST_ERR_ARG;
        placed[slot] = 1;
        s_tmp[k++] = (uint16_t)slot;
    }
    for (int i = 0; i < s->count; i++) if (!placed[s->order[i]]) s_tmp[k++] = s->order[i];
    memcpy(s->order, s_tmp, k * sizeof s_tmp[0]);
    if (!s->shuffle) {
        memcpy(s->round, s->order, k * sizeof s->order[0]);
        s->seen = s->count > 1 && s->id[s->order[0]] == s->glass.photo;
    }
    return write_index(s);
}

st_err_t st_clear(store_t *s)
{
    st_err_t e = change(s);
    if (e) return e;
    if (s->glass.n_maybe) s->glass.replace = 1;
    for (int i = 0; i < s->slots; i++) {
        if (s->state[i] != SL_BLANK || (s->mark[i] & M_ODD)) set_state(s, i, SL_DIRTY);
        s->id[i] = 0;
    }
    s->count = s->seen = s->hist_len = 0;
    s->due = false;
    memset(s->done, 0, sizeof s->done);
    no_alloc(s);
    s->wipe = (uint8_t)good_pairs(s);            // this record included
    return write_index(s);                       // all or nothing: this one record empties the frame
}
