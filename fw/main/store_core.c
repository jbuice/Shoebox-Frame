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
#define INDEX3_MAGIC 0x33495050u  // "PPI3", written by version 1.2
#define INDEX_MAGIC  0x34495050u  // "PPI4"
#define NO_SLOT      0xFFFFu
#define UNWRITTEN    0xFFFFFFFFu
#define PAIRS        (ST_INDEX_SECTORS / 2)
#define REFUSED_MOST 3            // so many slots in a row that could not be erased, and were not to blame: then the others are left for the next start
#define JUMP         1000000u     // more ids, and more records, than a frame can use in its life
#define ID_MOST      (0x80000000u - 2 * JUMP)          // the ids of a new list begin at this one at the latest

#define F_SHUFFLE 1u
#define F_DUE     2u
#define F_FILL    4u              // this record goes into all pairs, beginning with `from`

#define M_BAD    1u               // LIVE, but the header cannot be read
#define M_TRIED  2u               // could not be erased since the last mount, and that is its own fault
#define M_MISSED 4u               // the picture could not be read in this search

typedef struct {
    uint32_t magic, id, seq, len, data_crc, taken, added;
    uint8_t orientation, flags;
    uint16_t tx;
    char title[ST_TITLE_MAX];
    uint32_t hdr_crc;     // over everything above
    uint32_t live;        // erased state = live, 0 = deleted
} slot_hdr_t;

typedef struct { uint32_t shown, photo, flight; uint8_t draw, how, replace, cut_off; } old_glass_t;
typedef struct {
    uint32_t magic, seq, next_id, next_seq;
    uint16_t count, seen, cursor, flags;
    uint32_t alloc_id;                              // an upload that was cut off: nobody was told that it is stored, so it is not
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
    st_upload_t alloc;                              // this and alloc_slot: only version 1.3, see alloc_id above
    st_upload_t done[ST_JOURNAL];
    st_glass_t glass;
    uint16_t hist[ST_HISTORY];
    uint32_t id[ST_MAX_SLOTS];                      // per slot
    uint8_t state[ST_MAX_SLOTS];                    // slot_state_t + 16 * miss
    uint16_t order[ST_MAX_SLOTS], round[ST_MAX_SLOTS];
    stamp_t back;
    uint32_t crc;         // over everything above
} index_rec_t;
typedef union { index_rec_t v4; index3_rec_t v3; uint32_t head[2]; } any_index_t;

_Static_assert(sizeof(slot_hdr_t) == 104, "on-flash format");
_Static_assert(sizeof(old_glass_t) == 16 && sizeof(st_glass_t) == 36 && sizeof(st_upload_t) == 16, "on-flash format");
_Static_assert(sizeof(index_rec_t) == 4044 && sizeof(index_rec_t) == offsetof(index_rec_t, crc) + 4, "on-flash format");
_Static_assert(sizeof(any_index_t) <= ST_SECTOR, "index must fit one sector");
_Static_assert(offsetof(index_rec_t, front) == 4 && offsetof(index3_rec_t, seq) == 4, "both formats have their number at the same place");
_Static_assert(ST_FRAME_BYTES <= ST_HDR_OFF, "frame must end before the header");
_Static_assert(ST_MISSES < 16, "four bits");

enum { V3, V4 };                                 // the formats: of version 1.2, and the present one
static const struct { uint32_t magic, crc_at; } FORMAT[] = { { INDEX3_MAGIC, offsetof(index3_rec_t, crc) }, { INDEX_MAGIC, offsetof(index_rec_t, crc) } };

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
static bool hdr_blank(const slot_hdr_t *h)
{
    const uint8_t *p = (const uint8_t *)h;
    for (unsigned i = 0; i < sizeof *h; i++) if (p[i] != 0xFF) return false;
    return true;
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
    int8_t format[ST_INDEX_SECTORS];             // V3 or V4: it holds a valid record of that, with this number. NONE, HANGS, ERROR: it does not
    uint32_t number[ST_INDEX_SECTORS];
    uint16_t error;                              // sectors that cannot be read at all
    uint16_t hangs;                              // sectors that read differently each time
    bool unsteady;                               // another one has done so, too, but not every time
    bool trace;                                  // there is something of a list, and more than the beginning of a first one
    uint8_t bad;                                 // pairs that are out of use, as the newest record says
} R;
enum { NONE = -1, HANGS = -2, ERROR = -3 };

static uint32_t word(uint32_t at) { uint32_t x; memcpy(&x, (const uint8_t *)&s_rec + at, sizeof x); return x; }

// s_rec, taken as a record of format v: is it right, cut off, or damaged? The chip programs up to 64 bytes at once, all their bits side by side. In the last
// such piece there is the CRC, and before it nothing that is not known: zeros in the old format (no frame has that many slots), the generation once more in the
// present one. So damage there does no harm. And if bits are missing there, and in the CRC as well, the writing was cut off just then. FITS: s_rec is put right
static bool s_exact;                             // ... and there was nothing to put right
static fit_t record_fits(int v)
{
    uint32_t at = FORMAT[v].crc_at, from = at / 64 * 64, magic = s_rec.head[0], stored = word(at), right;
    uint8_t *tail = (uint8_t *)&s_rec + from, was[64], want[64] = { 0 };
    if (v == V4) memcpy(want, &s_rec.v4.front, sizeof(stamp_t));
    memcpy(was, tail, at - from);
    memcpy(tail, want, at - from);
    s_rec.head[0] = FORMAT[v].magic;
    right = crc32_update(0, &s_rec, at);
    fit_t f = crc_fits(stored, right);
    s_exact = stored == right && !memcmp(was, want, at - from);
    if (f == FITS) return f;
    if ((v == V4 || memcmp(was, want, at - from)) && (stored & right) == right) f = CUT_OFF;       // programming only clears bits
    memcpy(tail, was, at - from);
    s_rec.head[0] = magic;
    return f;
}

static int read_once(const store_t *s, int i)    // sector i into s_rec: the format of the valid record, NONE or ERROR
{
    if (s->f.read(s->f.ctx, (uint32_t)i * ST_SECTOR, &s_rec, sizeof s_rec)) return ERROR;
    for (int v = V3; v <= V4; v++) if (s_rec.head[0] == FORMAT[v].magic && record_fits(v) == FITS) return v;
    return NONE;
}
// The same, but sure. NONE = there is no valid record, HANGS = there is none, and s_rec holds one of many readings: that is what an erase leaves behind that was cut
// off, cells between 0 and 1. ERROR = the sector cannot be read
static int read_index(const store_t *s, int i)
{
    uint32_t before = 0;
    bool again = false;
    for (int t = 0; t < 6; t++) {                // like read_hdr: valid, or twice the same
        int v = read_once(s, i);
        if (v == ERROR) { again = false; continue; }
        if (v >= 0) { R.unsteady |= t > 0; return v; }
        uint32_t c = crc32_update(0, &s_rec, sizeof s_rec);
        if (again && c == before) { R.unsteady |= t > 1; return NONE; }
        before = c;
        again = true;
    }
    return again ? HANGS : ERROR;
}
// Does reading work just now? Of this sector it is known that it holds a right record: it has to show it, three times in a row
static bool reading_works(const store_t *s)
{
    for (int t = 0; t < 3 && s->good >= 0; t++) if (read_once(s, s->good) < 0) return false;
    return true;
}
// One sector that hangs is damaged. Two can be so as well: where an older version was cut off, and where the change from it was. All others can be read at once then.
// If not, or if there are more of them, the flash does not work properly just now
static bool disturbed(void) { return bits(R.hangs) > (R.unsteady ? 1 : 2); }

// s_rec holds something invalid. Was it a complete record of ours that got damaged? NONE = no, or its format. Bits of the first word may be wrong as well, and one
// of them makes another format of it: so first the question whether everything else is right.
static int was_complete(void)
{
    uint32_t magic = s_rec.head[0];
    int v = bits(magic ^ FORMAT[V3].magic) < bits(magic ^ FORMAT[V4].magic) ? V3 : V4;
    for (int k = V3; k <= V4; k++) if (record_fits(k) == FITS) return k;
    return bits(magic ^ FORMAT[v].magic) > 2 || record_fits(v) == CUT_OFF ? NONE : v;
}

// Is what s_rec holds (v: see read_index) more than the beginning of a first list? That is an empty one, on its way into all pairs, with not a single slot ever used; or one
// that was cut off in the middle of the writing; or one that the next beginning was just erasing: that only sets bits, and leaves FOREIGN as it is. Whatever begins like a list of an
// older version, versions 1.0 and 1.1 included ("PPI1", "PPI2"), is something else. Only a new list goes into all pairs without knowing any number of before (see new_list). That is enough,
// whatever else is there: a sector that has not taken it gets written over with zeros, and may not take all of them either
static bool has_been_used(const store_t *s, int v)
{
    const index_rec_t *r = &s_rec.v4;
    uint32_t old = s_rec.head[0] - 0x31495050u;  // the last letter of the word is the digit. (One of another kind there: a "4" that has not been written to its end)
    if (!old || old == 1u << 24 || old == 2u << 24) return true;
    if (v < 0) v = was_complete();
    if (v != V4) return v == V3;
    if ((r->flags & F_FILL) && r->base == UINT32_MAX) return false;
    bool used = !(r->flags & F_FILL);
    for (int i = 0; i < s->slots; i++) used |= (r->state[i] & SL_FOREIGN) != SL_FOREIGN;
    return used;
}

static void look_at(store_t *s, int i)
{
    int v = read_index(s, i);
    const index_rec_t *r = &s_rec.v4;
    uint16_t bit = (uint16_t)(1u << i);
    s->gen[i] = 0;
    s->sick |= bit;
    R.format[i] = (int8_t)v;
    if (v == ERROR) { R.error |= bit; return; }
    if (v == HANGS) R.hangs |= bit;
    if (v >= 0) R.number[i] = s_rec.head[1];
    if (v == V4 && s_exact) s->sick &= (uint16_t)~bit;
    if (v != V3) s->gen[i] = v == V4 || r->front.seq == ~r->front.inverse ? r->front.seq : r->back.seq == ~r->back.inverse ? r->back.seq : 0;
    if (has_been_used(s, v)) R.trace = true;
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
// The highest number a record has been given since the power came, whether it got in or not. No number is used twice: a record that nobody could read back may be seen one day
static RTC_DATA_ATTR uint32_t s_number;
static uint16_t s_orders;                        // see store_t.orders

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
    r->alloc_slot = NO_SLOT;
    r->flags = (uint8_t)((s->shuffle ? F_SHUFFLE : 0) | (s->due ? F_DUE : 0) | (s->fill ? F_FILL : 0));
    r->bad = s->bad;
    r->from = (uint8_t)from;
    r->wipe = s->fill || !s->wipe ? 0 : (uint8_t)(s->wipe - 1);
    r->failed = s_failed & (uint16_t)~(3u << 2 * p);               // where this can be read, it has been taken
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

static bool holds_record(const store_t *s, int sector)             // the one in s_rec. What has been read right once is there
{
    const uint8_t *want = (const uint8_t *)&s_rec.v4;
    uint8_t buf[256];
    for (uint32_t o = 0, n; o < sizeof s_rec.v4; o += n) {
        int t = 0;
        n = sizeof s_rec.v4 - o < sizeof buf ? sizeof s_rec.v4 - o : sizeof buf;
        while (s->f.read(s->f.ctx, (uint32_t)sector * ST_SECTOR + o, buf, n) || memcmp(buf, want + o, n)) if (++t == 4) return false;
    }
    return true;
}

// The next generation into one sector, and read back. A weak battery can make any call fail, so that it is tried three times before the sector is to blame. And it is to blame only
// if reading works: ST_ERR_UNSURE = it does not, and nobody knows whether the record is there. That is no more than a power cut at this moment would leave behind.
// A sector that is to blame is spoilt at once: read right again one day, its record would count
static st_err_t put_record(store_t *s, int sector, uint32_t seq, int from)
{
    uint32_t off = (uint32_t)sector * ST_SECTOR;
    uint16_t bit = (uint16_t)(1u << sector), wrong = s->wrong & bit;
    s->gen[sector] = 0;
    s->sick |= bit;
    s->wrong &= (uint16_t)~bit;
    s_cured &= (uint16_t)~bit;
    if (s->good == sector) s->good ^= 1;         // the one that is worth more goes last, so the other one is right, too
    for (int t = 0; t < 3; t++) {
        make_record(s, seq, from, sector / 2);
        if (!s->f.erase(s->f.ctx, off, ST_SECTOR) && !s->f.write(s->f.ctx, off, &s_rec.v4, sizeof s_rec.v4) && holds_record(s, sector)) {
            s->index_sector = s->good = sector;                    // from here on it is the newest one
            s->index_seq = s->gen[sector] = seq;
            R.bad = s->bad;
            s->sick &= (uint16_t)~bit;
            s_failed &= (uint16_t)~bit;
            s_dropped &= (uint16_t)~bit;
            s_cured |= wrong;
            return ST_OK;
        }
        if (!reading_works(s)) return ST_ERR_UNSURE;
    }
    overwrite(s, off, ST_SECTOR);
    return ST_ERR_FLASH;
}

// Does this sector show that it holds a generation of the present format, and none after g? What it holds may be damaged otherwise
static bool older(const store_t *s, int sector, uint32_t g) { return s->gen[sector] && s->gen[sector] <= g; }
// What it is good for before it is written over: 2 = a valid older record, 1 = one that is damaged, but surely an older one
static int worth(const store_t *s, int sector)
{
    if (s->base && R.format[sector] == V3) return 2;
    return !older(s, sector, s->index_seq) ? 0 : s->sick >> sector & 1 ? 1 : 2;
}

// How many pairs in use, beside the ones in `but`, do not show that they hold nothing newer than g? This decides whether an old list can be taken for the newest one. When a pair is left out,
// all others get a newer record, and at least two of them always remain. So if everything newer cannot be seen just now, at least two pairs are silent. And as long as reading works no more than
// one ever is, whatever has failed: see write_index. Where the first filling after version 1.2 has not been yet there are that version's records, and nothing at all where it had not been either.
// But blank places prove something only as long as none of those records is missing
static int silent_pairs(const store_t *s, uint32_t g, uint8_t but)
{
    int silent = 0, unwritten = 0;
    for (int p = 0; p < PAIRS; p++) {
        int i = 2 * p;
        if ((s->bad | but) >> p & 1 || older(s, i, g) || older(s, i + 1, g)) continue;
        if (s->base && (R.format[i] == V3 || R.format[i + 1] == V3)) continue;
        if (s->base && (uint32_t)i >= s->base) unwritten++; else silent++;
    }
    return silent ? silent + unwritten : 0;
}
// Do all others speak now? If this one never does again, it is the one that is missing, and then places that have never been written prove nothing any more: so there must not be any
static bool others_speak(store_t *s, int pair)
{
    for (int i = 0; i < ST_INDEX_SECTORS; i++) if (i / 2 != pair) look_at(s, i);
    return !silent_pairs(s, s->index_seq, (uint8_t)(1u << pair)) && silent_pairs(s, s->index_seq, 0) <= 1;
}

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

static bool left_behind(store_t *s, uint8_t among);                // an old list: see below
static void leave_out(store_t *s, int pair)
{
    s->bad |= (uint8_t)(1u << pair);
    s->relic |= (uint16_t)(3u << 2 * pair);
    s->fill = true;
}

// What memory says becomes the next generation: in both sectors of the next pair, or, to fill the ring, in those of all pairs. Both are looked at just before, for weeks may have passed since
// the last look. The sector that is worth less goes first. So the other one shows that nothing newer has been here until the new record is complete, and whatever fails or is cut off, no pair
// becomes silent by our own doing. If neither of them shows anything, the one that would may only be hard to read just now. Then all other pairs have to speak, or it is not the time to write.
// If there are only two in use, as the newest record says, the next start asks both, and the list in the other one proves nothing without this one: so this is not the time either
// And if the next start will ask this very pair, it is the last one to be written: with the new record in another one nobody asks it any more. The same if what they show is damaged, for that may
// say something else at the next start
static st_err_t write_index(store_t *s)
{
    int p = next_pair(s, s->index_sector < 0 ? PAIRS - 1 : s->index_sector / 2), from = p;
    uint32_t seq = (s_number > s->index_seq ? s_number : s->index_seq) + 1;
    bool asked = s->asked;
    for (int left = s->fill ? good_pairs(s) : 1; left;) {
        look_at(s, 2 * p);
        look_at(s, 2 * p + 1);
        int a = worth(s, 2 * p), b = worth(s, 2 * p + 1), x = 2 * p + (b < a);
        if (a < 2 && b < 2 && s->base != UINT32_MAX) {             // (in a first list there is nothing to show)
            const bool others = bits(R.bad) < PAIRS - 2 && others_speak(s, p);
            if (!a && !b && !others) return broken(s, ST_ERR_FLASH);
            if (asked && others) {
                asked = false;
                s->fill = true;
                from = p = next_pair(s, p);
                left = good_pairs(s);
                continue;
            }
        }
        asked = false;
        s_number = seq;
        st_err_t e = put_record(s, x, seq, from);
        if (!e) e = put_record(s, x ^= 1, seq, from);
        if (!e) { p = next_pair(s, p); left--; continue; }
        if (e == ST_ERR_UNSURE) return broken(s, ST_ERR_FLASH);
        if (!(s_failed >> x & 1) || good_pairs(s) <= 2) { s_failed |= (uint16_t)(1u << x); return broken(s, e); }
        // For the second time: this sector takes no records any more, and its pair is left out from now on. It may hold this generation once, so the next one begins, and goes into
        // all the others.
        leave_out(s, p);
        asked = true;
        from = p = next_pair(s, p);
        left = good_pairs(s);
        seq++;
    }
    const bool all = s->fill;
    s->wipe = s_rec.v4.wipe;
    s->base = 0;
    s->asked = true;
    s->fill = s->renew = s->stale = false;
    if (s->relic) drop_relics(s);
    if (!all || !s->bad) return ST_OK;
    for (int i = 0; i < ST_INDEX_SECTORS; i++) if (s->bad >> i / 2 & 1) look_at(s, i);
    return left_behind(s, s->bad) ? broken(s, ST_ERR_FLASH) : ST_OK;
}

// ---- what the ring says ----

static void look_at_ring(store_t *s)
{
    memset(&R, 0, sizeof R);
    for (int i = 0; i < ST_INDEX_SECTORS; i++) look_at(s, i);
}

// The sector with the highest number in this format, -1 = none. What a pair out of use still holds of the old one does not count
static int newest(const store_t *s, int format)
{
    int best = -1;
    for (int i = 0; i < ST_INDEX_SECTORS; i++)
        if (R.format[i] == format && (format == V4 || !(s->bad >> i / 2 & 1)) && (best < 0 || R.number[i] > R.number[best])) best = i;
    return best;
}
// The record that was found there, into s_rec. One that hangs may need some more tries
static bool fetch(store_t *s, int i)
{
    for (int t = 0; t < 10; t++) if (read_index(s, i) == R.format[i] && s_rec.head[1] == R.number[i]) return true;
    return false;
}
// The newest one and its record. If that is not valid any more, it does not count, and proves nothing
static int fetch_newest(store_t *s, int format)
{
    for (;;) {
        int i = newest(s, format);
        if (i < 0 || fetch(s, i)) return i;
        R.format[i] = HANGS;
        R.number[i] = s->gen[i] = 0;
        R.hangs |= (uint16_t)(1u << i);
        s->sick |= (uint16_t)(1u << i);
    }
}

static bool holds(const store_t *s, int pair, uint32_t from, uint32_t to)          // does it prove to have held one of these generations last?
{
    for (int i = 2 * pair; i < 2 * pair + 2; i++) if (s->gen[i] >= from && older(s, i, to)) return true;
    return false;
}

// s_rec holds a valid record, the one of sector i. Was there ever a newer one? It would have been written over the oldest one. Unless that pair was not taking records any more, and was left out
// from then on: the records that say so are newer, too, and may be the ones that cannot be seen now, while the pairs that are out of use still show the old ones. Then more than one is silent.
// Of two both have to speak: otherwise one single sector that keeps for good what it holds could prove an old list
static bool proves_itself(store_t *s, int i)
{
    const index_rec_t *r = &s_rec.v4;
    const uint32_t g = R.number[i];
    const bool filled = r->flags & F_FILL;       // all pairs hold this one, or are going to: the first of them is the next to be written over
    s->bad = r->bad;
    s->base = filled ? r->base : 0;
    if (good_pairs(s) < 2 || r->from >= PAIRS || (s->bad >> r->from & 1)) return false;
    return (filled ? holds(s, r->from, g, g) : holds(s, next_pair(s, i / 2), 1, g - 1)) && silent_pairs(s, g, 0) <= (good_pairs(s) > 2);
}

// Is there an older list in the pairs that are out of use, and would it prove itself if nothing newer could be seen? Pairs that are left out one by one never hold one: at least two of those
// that it needs have got newer records. But a new list asks all pairs again, and may have got into others than the old one is in (see new_list). Then nothing may be answered yet: those of the
// old one are in use again, and the next record goes into all pairs. among: pairs that are out of use, and the others have got a newer record since.
// One that counts for nobody any more (at_least) is no reason for that. It may have shown up only now, in sectors that take nothing: then the new list would never be settled, and nothing be possible
static bool left_behind(store_t *s, uint8_t among)
{
    const uint8_t bad = s->bad;
    const uint32_t base = s->base;
    uint8_t old = 0;
    for (int i = 0; i < ST_INDEX_SECTORS && !old; i++)
        if ((among >> i / 2 & 1) && R.format[i] == V4 && R.number[i] >= s->f.at_least && fetch(s, i) && proves_itself(s, i)) old = among & (uint8_t)~s->bad;
    s->bad = bad & (uint8_t)~old;
    s->base = base;
    for (int i = 0; i < ST_INDEX_SECTORS; i++) if (old >> i / 2 & 1) s->relic &= (uint16_t)~(1u << i);
    if (old) s->fill = true;
    return old;
}

// The same for the newest valid record of all, in sector `best`: the list that counts. And what has to be put right in the ring
static st_err_t ring_in_order(store_t *s, int best)
{
    const index_rec_t *r = &s_rec.v4;
    const uint32_t g = s->index_seq;
    const bool filled = r->flags & F_FILL;
    int p = best / 2;
    uint8_t reached = 0xFF;                      // pairs that a filling has got to before it was cut off
    if (!proves_itself(s, best)) return ST_ERR_LOST;
    const int oldest = filled ? r->from : next_pair(s, p);
    if (filled) {
        reached = (uint8_t)(1u << oldest);
        for (p = oldest; next_pair(s, p) != oldest && holds(s, next_pair(s, p), g, g);) { p = next_pair(s, p); reached |= (uint8_t)(1u << p); }
    }
    s->asked = next_pair(s, p) == oldest;
    s->index_sector = 2 * p + (s->sick >> 2 * p & 1);
    s->good = best;
    // Every sector has to prove what it holds: the newest record itself in its own pair, and after a filling in all of them; elsewhere that it is an older one. One that
    // does not may be cut off, damaged, or unable to take records: the next one meant for it will show that. Until then it could be the record of a change that has failed,
    // and count as soon as it can be read again; or be missed as a proof when the ring has come round to it. So all of them are written anew, before anything else.
    for (int i = 0; i < ST_INDEX_SECTORS; i++) {
        const bool newest = !(s->sick >> i & 1) && s->gen[i] == g;
        if (!newest) s_failed |= r->failed & (uint16_t)(1u << i);      // otherwise the record has got there after that was written. What memory says is younger, and holds
        if (s->bad >> i / 2 & 1) continue;
        if (filled || i / 2 == p ? newest : older(s, i, g - 1)) continue;
        if (!filled && i / 2 == oldest) s->renew = true; else s->fill = true;              // the next record goes there anyway
        if (!(reached >> i / 2 & 1)) continue;
        s_failed |= (uint16_t)(1u << i);
        s->wrong |= (uint16_t)(1u << i);
        if ((s_cured >> i & 1) && good_pairs(s) > PAIRS / 2) leave_out(s, i / 2);          // the others may be needed for sectors that take no records at all
    }
    if (!s->fill) s->base = 0;
    return ST_OK;
}

// The same question for version 1.2, and for sector `best` with its newest valid record. It wrote each one only once, one sector after the other, and never left one out, beginning with
// number 1 in the first sector. So nothing in the flash can show that this is the newest one: if the one after it reads as blank it is gone without a trace. Somebody else
// has to know how new it must be. And if the change to the present format has been completed since, a sector that takes no records may still show this one: then more than one pair is silent.
// If the next sector holds another one after all, it shows by its last word that it was complete, and by its number that it is not the one from the round before.
// ST_ERR_UNSURE: it is valid, and has been noted
static st_err_t old_ring_in_order(store_t *s, int best)
{
    int next = (best + 1) % ST_INDEX_SECTORS;
    uint32_t n = s->base = R.number[best];
    if (!s->f.at_least || n < s->f.at_least || silent_pairs(s, 0, 0) > 1) return ST_ERR_LOST;
    if (R.format[next] >= 0) return ST_OK;
    for (int t = 0; t < 8; t++) {                // one that hangs may show only now and then what it is
        int v = read_index(s, next);
        if (v >= 0) { R.format[next] = (int8_t)v; R.number[next] = s_rec.head[1]; return ST_ERR_UNSURE; }
        if (v == ERROR || disturbed()) return ST_ERR_FLASH;
        if (was_complete() != V3) return ST_OK;
        uint32_t number = s_rec.head[1];
        s_rec.head[1] = n + 1 - ST_INDEX_SECTORS;
        if (record_fits(V3) == FITS) return ST_OK;                 // the old one, only its number is damaged
        s_rec.head[1] = n + 1;
        if (number != n + 1 && record_fits(V3) != FITS) return ST_OK;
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

static void mix(store_t *s, uint16_t *r, int n)
{
    for (int i = n - 1; i > 0; i--) { int k = (int)rnd(s, (uint32_t)i + 1); uint16_t t = r[i]; r[i] = r[k]; r[k] = t; }
}

// A new round is only a proposal until its first photo has been shown. If that drawing does not succeed, or photos are added meanwhile, the old round goes on. The photo shown last
// does not come first, unless there is no other one
static void round_new(store_t *s)
{
    int last = s->count - 1;
    memcpy(s->was, s->round, s->count * sizeof s->round[0]);
    s->was_seen = s->seen;
    s->anew = SHOWN_ANY;
    memcpy(s->round, s->order, s->count * sizeof s->order[0]);
    s->seen = 0;
    if (s->shuffle) mix(s, s->round, s->count);
    if (last < 1 || s->id[s->round[0]] != s->glass.photo) return;
    if (s->shuffle) {
        int k = 1 + (int)rnd(s, (uint32_t)last);
        uint16_t first = s->round[0];
        s->round[0] = s->round[k];
        s->round[k] = first;
    } else round_move(s, 0, last);               // in order: the round starts one photo later and ends with this one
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
    if (s->shuffle) round_move(s, s->count - 1, s->seen + (int)rnd(s, (uint32_t)(s->count - s->seen)));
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
}

// May this one be drawn next, if its turn has come? Not while it is on the screen, and a new round does not begin with the photo shown last if there is another one, not even if none of
// the others can be read
static bool may_come(const store_t *s, uint32_t id, bool begins)
{
    return !visible(s, id) && !(begins && s->count > 1 && id == s->glass.photo);
}

// The place in the round of the n-th photo that may come next, -1 = none. all: also those that have been missed in this search
static int in_line(const store_t *s, int n, bool all)
{
    int k = 0;
    for (int i = s->seen; i < s->count; i++)
        if ((all || !missed(s, s->round[i])) && may_come(s, s->id[s->round[i]], s->anew)) s_tmp[k++] = (uint16_t)i;
    return k ? s_tmp[(n - 1) % k] : -1;
}

void st_search(store_t *s)
{
    round_old(s);
    for (int i = 0; i < s->slots; i++) s->mark[i] &= (uint8_t)~M_MISSED;
}

bool st_waits(const store_t *s)
{
    for (int i = s->seen; i < s->count; i++) if (missed(s, s->round[i])) return true;
    return false;
}

bool st_open(const store_t *s) { return (s->anew ? s->was_seen : s->seen) < s->count; }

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

bool st_count_misses(store_t *s, bool again)
{
    bool any = false;
    for (int i = 0; i < s->slots; i++) {
        if (!missed(s, i) || (s->miss[i] && !again) || s->miss[i] >= ST_MISSES) continue;
        s->miss[i]++;
        any = s->stale = true;
    }
    return any;
}

int st_occasions(const store_t *s, uint32_t id) { int slot = find_slot(s, id); return slot < 0 ? 0 : s->miss[slot]; }

int st_unreadable(const store_t *s)
{
    int n = 0;
    for (int i = 0; i < s->slots; i++) n += s->state[i] == SL_LIVE && s->miss[i];
    return n;
}

uint32_t st_blocked(const store_t *s)
{
    bool begins = !st_open(s);                   // then it is the next round that cannot begin
    const uint16_t *r = begins ? s->order : s->anew ? s->was : s->round;
    uint32_t first = 0;
    for (int i = begins ? 0 : s->anew ? s->was_seen : s->seen; i < s->count; i++) {
        uint32_t id = s->id[r[i]];
        if (!may_come(s, id, begins)) continue;
        if (!s->miss[r[i]] && !missed(s, r[i])) return 0;          // this one can come
        if (!first) first = id;
    }
    return first;
}

uint32_t st_back(const store_t *s)
{
    if (!s->ready || !s->count) return 0;
    int here = find_slot(s, s->glass.photo), i = s->hist_len - 1;
    if (here >= 0 && s->glass.shown == SHOWN_NOTICE) return s->glass.photo;              // it was there just before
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
    if (id == SHOWN_NOTICE) s->due = true;       // the photo that this page is about
    if (g->draw != DRAW_RUNNING && g->stuck < 255) g->stuck++;     // until it has ended: see st_glass_t. RUNNING: this record was written before, but with an error, so nothing was drawn
    g->draw = DRAW_RUNNING;
    g->no++;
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
        if (g->how != HOW_BACK && !(s->hist_len && s->hist[s->hist_len - 1] == slot)) {
            if (s->hist_len == ST_HISTORY) hist_drop(s, 0);
            s->hist[s->hist_len++] = (uint16_t)slot;
        }
    }
    if (st_is_photo(g->flight)) g->photo = g->flight;
    if (g->flight != SHOWN_NOTICE) s->due = false;
    g->flight = 0;
    g->draw = DRAW_IDLE;
    g->cut_off = g->stuck = 0;                   // only a complete drawing proves that battery and panel can do it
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
    return true;
}

// Do the slots hold what the list says? Whatever they hold, the list stays as it is
static st_err_t check_slots(store_t *s)
{
    for (int i = 0; i < s->slots; i++) {
        slot_hdr_t h;
        if (s->state[i] != SL_LIVE && s->state[i] != SL_BLANK) continue;
        bool can = read_hdr(s, i, &h) == ST_OK;
        if (!can && !flash_works(s)) return ST_ERR_FLASH;
        if (s->state[i] == SL_LIVE) { if (!can || !hdr_valid(&h) || h.id != s->id[i]) set_bad(s, i); }        // stays in the list and keeps its slot
        else if (!can || !hdr_blank(&h)) { set_state(s, i, SL_DIRTY); s->stale = true; }                       // it was not erased for good
    }
    return ST_OK;
}

static st_err_t begin(store_t *s, const st_flash_t *f)             // nothing known yet
{
    st_flash_t copy = *f;                        // f may lie inside *s when mounting again
    memset(s, 0, sizeof *s);
    s->f = copy;
    s->next_id = s->next_seq = 1;
    s->orders = s_orders;
    s->index_sector = s->last_slot = s->good = -1;
    if (s->f.size < ST_INDEX_BYTES + ST_SLOT_BYTES) return ST_ERR_ARG;
    uint32_t n = (s->f.size - ST_INDEX_BYTES) / ST_SLOT_BYTES;
    s->slots = (uint16_t)(n > ST_MAX_SLOTS ? ST_MAX_SLOTS : n);
    return ST_OK;
}

static st_err_t finish(store_t *s, st_err_t e)   // nothing half known may be used
{
    if (e) { memset(s, 0, sizeof *s); s->index_sector = s->last_slot = s->good = -1; }
    s->ready = !e;
    return e;
}

// The list that proves to be the newest one. ST_ERR_LOST: there is none
static st_err_t find_list(store_t *s)
{
    int best = fetch_newest(s, V4), old;
    if (best >= 0) {
        const index_rec_t *r = &s_rec.v4;
        s->index_seq = R.number[best];
        s->bad = R.bad = r->bad;
        old = newest(s, V3);
        for (int i = 0; i < ST_INDEX_SECTORS; i++) if ((s->bad >> i / 2 & 1) && R.format[i] >= 0 && !(s_dropped >> i & 1)) s->relic |= (uint16_t)(1u << i);
        // Records of version 1.2 beside it: the filling has not got there yet. Or else that version has been at work since, and only its record can count.
        if (old < 0 || ((r->flags & F_FILL) && R.number[old] <= r->base)) {
            st_err_t e = s->index_seq < s->f.at_least ? ST_ERR_LOST : ring_in_order(s, best);
            return e ? e : load(s) ? check_slots(s) : ST_ERR_LOST;
        }
    }
    s->fill = s->stale = true;
    st_err_t e;
    int tries = 0;
    do {
        if ((old = fetch_newest(s, V3)) < 0) return ST_ERR_LOST;
        e = old_ring_in_order(s, old);
    } while (e == ST_ERR_UNSURE && ++tries < 4);
    if (e || !fetch(s, old)) return e == ST_ERR_LOST ? e : ST_ERR_FLASH;
    // The pair of the next sector is the last one to be written over: as long as there is no new record, that sector has to be able to say what it was
    s->index_sector = (old + 1) % ST_INDEX_SECTORS;
    s->good = old;
    if (s->base > s->index_seq) s->index_seq = s->base;
    return load_v3(s) ? check_slots(s) : ST_ERR_LOST;
}

// What it means that no list proves itself is decided here and nowhere else. It never means that there is none: that has to be known already
static st_err_t mount(store_t *s)
{
    look_at_ring(s);
    st_err_t e = find_list(s);
    if (!e) left_behind(s, R.bad);
    // After a power failure nobody knows how many records have been tried since the newest one. If any of them could still be there, the next number is far above
    if (!e && s_number < s->index_seq) s_number = s->index_seq + (st_settled(s) ? 0 : 1000);
    if (e != ST_ERR_LOST) return e;
    if (R.error || disturbed()) return ST_ERR_FLASH;
    return s->f.none_yet && !R.trace ? ST_ERR_NEW : ST_ERR_LOST;
}

st_err_t st_mount(store_t *s, const st_flash_t *f)
{
    st_err_t e = begin(s, f);
    return finish(s, e ? e : mount(s));
}

// Where the ids of a new list begin: at a random place, and away from every id that is still known, below it and above it, by more than a frame can use. s->id: those in the slots,
// next: those in the records
static uint32_t first_id(store_t *s, const uint32_t *next)
{
    uint32_t id = 1 + rnd(s, ID_MOST);
    for (int i = 0; i < ST_INDEX_SECTORS + s->slots;) {
        uint32_t known = i < ST_INDEX_SECTORS ? next[i] : s->id[i - ST_INDEX_SECTORS];
        if (!known || (id > known ? id - known : known - id) >= JUMP) { i++; continue; }
        id = known + JUMP > ID_MOST ? 1 : known + JUMP;
        i = 0;                                   // and now all of them are asked again
    }
    return id;
}

// An empty list in all pairs, and then the store is mounted with it. What cannot be read just now may be seen again one day: so its number is far above all others as well. All pairs in use have nearly
// the same one. But if no more than two show one, these may be out of use and hold what is left of a list before that. Then nobody knows how high the old one's is: the first list of a frame begins at
// JUMP, and each after it so much higher, so this one begins above a dozen of them. In the upper half of the numbers the steps are small: behind the last one no list would ever count again
static st_err_t new_list(store_t *s, const st_flash_t *f, slot_state_t slots)
{
    uint32_t next[ST_INDEX_SECTORS] = { 0 }, seq;
    int speak = 0;
    st_flash_t copy = *f;
    st_err_t e = begin(s, f);
    if (e) return finish(s, e);
    look_at_ring(s);
    int last = newest(s, V4);
    if (last < 0) last = newest(s, V3);
    s->index_sector = last;
    s->index_seq = s->f.at_least;
    for (int i = 0; i < ST_INDEX_SECTORS; i++) {
        speak += !(i & 1) && (R.number[i] | R.number[i + 1] | s->gen[i] | s->gen[i + 1]);
        if (R.number[i] > s->index_seq) s->index_seq = R.number[i];
        if (s->gen[i] > s->index_seq) s->index_seq = s->gen[i];
        if (R.format[i] >= 0) { int v = read_index(s, i); next[i] = v == V4 ? s_rec.v4.next_id : v == V3 ? s_rec.v3.next_id : 0; }
        s->gen[i] = 0;
        // Cells between 0 and 1, from a beginning that was cut off. Away with them first: with some more of them the flash would seem not to work, at every start, and nothing could begin any more
        if (R.hangs >> i & 1) s->f.erase(s->f.ctx, (uint32_t)i * ST_SECTOR, ST_SECTOR);
    }
    s->sick = (uint16_t)~0u;
    for (int i = 0; i < s->slots; i++) {
        slot_hdr_t h;
        s->id[i] = read_hdr(s, i, &h) == ST_OK && hdr_whole(&h) ? h.id : 0;
    }
    s->next_id = first_id(s, next);
    memset(s->id, 0, sizeof s->id);
    for (int i = 0; i < s->slots; i++) set_state(s, i, slots);
    s->index_seq += slots == SL_DIRTY && speak <= 2 && s->index_seq < UINT32_MAX / 2 ? (16 + rnd(s, 16)) * JUMP : JUMP;
    s->base = UINT32_MAX;                        // while filling, no older record counts, whatever its number
    s->fill = true;
    if (slots == SL_DIRTY) { s->glass.replace = 1; s->glass.n_maybe = ST_MAYBE + 1; }       // whatever is on the screen, it does not belong there any more
    s->ready = true;
    if ((e = write_index(s))) { s->suspect = false; e = write_index(s); }          // a sector that fails twice is left out
    seq = s->index_seq;
    if (!e) e = st_mount(s, &copy);
    return finish(s, !e && s->index_seq != seq ? ST_ERR_FLASH : e);
}

st_err_t st_begin(store_t *s, const st_flash_t *f)
{
    st_flash_t copy = *f;
    st_err_t e = st_mount(s, &copy);             // what has been seen before need not be true any more
    return e == ST_ERR_NEW ? new_list(s, &copy, SL_FOREIGN) : e;
}

st_err_t st_start_over(store_t *s, const st_flash_t *f) { return new_list(s, f, SL_DIRTY); }

// ---- changes ----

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

static bool takes_erase(store_t *s, uint32_t at) { return !s->f.erase(s->f.ctx, at, ST_SECTOR) && blank_at(s, at, ST_SECTOR); }

// Only ever called for DIRTY slots, and when the list is settled. The address cannot leave the slot. BLANK afterwards means: erased just now, all of it, and read back as blank. That
// it looked blank before says nothing: the reading may be false, or the erasing was cut off and the cells may lose that again. A sector that cannot be erased does not save the
// others, and what it holds is written over: programming may still work. At once, for it may look blank all the same.
// Whose fault is it then? The slot's own (M_TRIED) if one or two of its sectors refuse, and do so every time, while the one beside them never does. Otherwise it is the flash or the supply
// that does not work just now, and that says nothing about this slot
static st_err_t erase_slot(store_t *s, int slot)
{
    static const uint32_t zero;
    uint32_t from = slot_off(slot), refused = 0, failed = 0;
    bool blank;
    if (s->state[slot] != SL_DIRTY || s->id[slot]) return ST_ERR_ARG;
    s->f.write(s->f.ctx, from + ST_HDR_OFF + offsetof(slot_hdr_t, live), &zero, sizeof zero);
    for (uint32_t i = 0; i < ST_SLOT_BYTES / ST_SECTOR; i++) if (s->f.erase(s->f.ctx, from + i * ST_SECTOR, ST_SECTOR)) refused |= 1u << i;
    st_err_t e = ask_blank(s, slot, &blank);
    if (e) return e;
    if (blank && !refused) { set_state(s, slot, SL_BLANK); s->stale = true; s->refused = 0; return ST_OK; }
    for (uint32_t i = 0; i < ST_SLOT_BYTES / ST_SECTOR; i++) if ((refused >> i & 1) || !blank_at(s, from + i * ST_SECTOR, ST_SECTOR)) failed |= 1u << i;
    bool own = failed && bits(failed) <= 2;
    uint32_t bad = 0, good = 0;
    while (own && !(failed >> bad & 1)) bad++;
    while (own && failed >> good & 1) good++;
    for (int t = 0; t < 3 && own; t++) own = !takes_erase(s, from + bad * ST_SECTOR) && takes_erase(s, from + good * ST_SECTOR);
    for (uint32_t i = 0; i < ST_SLOT_BYTES / ST_SECTOR; i++) if (failed >> i & 1) overwrite(s, from + i * ST_SECTOR, ST_SECTOR);
    if (own) { s->mark[slot] |= M_TRIED; s->refused = 0; } else s->refused++;
    return refused ? ST_ERR_FLASH : ST_ERR_VERIFY;
}

static bool to_erase(const store_t *s, int slot) { return s->state[slot] == SL_DIRTY && !(s->mark[slot] & M_TRIED); }
static bool unused(const store_t *s, int slot) { return s->state[slot] == SL_BLANK || s->state[slot] == SL_FOREIGN; }

int st_free(const store_t *s)
{
    int n = 0;
    for (int i = 0; i < s->slots; i++) n += unused(s, i) || to_erase(s, i);
    return n;
}

int st_foreign(const store_t *s)
{
    int n = 0;
    for (int i = 0; i < s->slots; i++) n += s->state[i] == SL_FOREIGN || s->state[i] == SL_QUARANTINE;
    return n;
}

bool st_has_work(const store_t *s)
{
    if (!s->ready || s->suspect) return false;
    for (int i = 0; i < s->slots && s->refused < REFUSED_MOST; i++) if (to_erase(s, i)) return true;
    return s->stale || !st_settled(s) || s->wipe || s->relic;
}

bool st_settled(const store_t *s) { return !s->renew && !s->fill; }
bool st_begun_since(const store_t *s, uint32_t from) { return st_settled(s) && s->index_seq > from && (!from || s->index_seq - from >= JUMP); }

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
    for (int i = 0; i < s->slots && s->refused < REFUSED_MOST; i++) {
        if (!to_erase(s, i) || s->miss[i]) continue;
        if (erase_slot(s, i)) s->miss[i] = 1;    // after the next start, too, all others go first
        if (s->suspect) return ST_ERR_FLASH;
        s->stale = true;                         // written down at once: how far it got cannot be seen from the flash
        break;
    }
    if (s->stale || s->wipe) return write_index(s);
    for (int k = 0; k < s->slots && s->refused < REFUSED_MOST; k++) {        // nothing else is left but those that could not be erased before: a few more tries, one with each start
        int i = (int)((s->index_seq + (uint32_t)k) % s->slots);              // not always the same one first: perhaps there is only time for one
        if (!to_erase(s, i)) continue;
        e = erase_slot(s, i);
        if (s->suspect) return e;
        if ((s->mark[i] & M_TRIED) && ++s->miss[i] >= ST_MISSES) set_state(s, i, SL_QUARANTINE);
        return write_index(s);                   // at once, or a frame that has time for only one step would go on for ever
    }
    return ST_OK;
}

st_err_t st_checkpoint(store_t *s)
{
    st_err_t e = change(s);
    return e || (!s->stale && st_settled(s)) ? e : write_index(s);
}

// The next slot to write to, going round. What a free one holds does not matter, it gets erased before: that it is free is for the list to say. Each place that cannot be erased takes
// seconds: after three of them no others are tried, and if there is nothing else, that is a flash error. Whether the frame is full is not known then, and not if one was not to blame either
static st_err_t find_room(store_t *s, int *slot)
{
    int refused = 0;
    bool full = true;
    for (int k = 1; k <= s->slots; k++) {
        int i = (s->last_slot + k + s->slots) % s->slots;
        if (to_erase(s, i) && refused < 3 && erase_slot(s, i)) { refused++; full &= !!(s->mark[i] & M_TRIED); }
        if (s->suspect) return ST_ERR_FLASH;
        if (unused(s, i)) { *slot = i; return ST_OK; }
    }
    return full && refused < 3 ? ST_ERR_FULL : ST_ERR_FLASH;
}

static st_err_t write_slot(store_t *s, int slot, const slot_hdr_t *h, const uint8_t *frame)
{
    uint32_t base = slot_off(slot);
    slot_hdr_t back;
    bool blank;
    st_err_t e = ask_blank(s, slot, &blank);
    if (!e && !blank && !(e = erase_slot(s, slot))) set_state(s, slot, SL_DIRTY);        // as recorded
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
    for (int tries = 0; tries < 3 && !s->suspect; tries++) {       // on a bad slot, try the next free one
        int slot;
        if ((e = find_room(s, &slot))) { if (!tries) last = e; break; }
        h.id = s->next_id++;
        h.seq = s->next_seq++;
        h.hdr_crc = crc32_update(0, &h, offsetof(slot_hdr_t, hdr_crc));
        set_state(s, slot, SL_DIRTY);
        s->last_slot = slot;
        if ((e = write_index(s))) return e;      // from here on the slot is known to need erasing, and the id is used up
        if ((last = write_slot(s, slot, &h, frame))) {
            // Its remains go away before the next attempt. If that fails too, the record keeps the slot for later.
            if (s->state[slot] == SL_BLANK) set_state(s, slot, SL_DIRTY);
            if (!s->suspect) erase_slot(s, slot);
            s->stale = true;
            continue;
        }
        set_state(s, slot, SL_LIVE);
        s->id[slot] = h.id;
        memmove(&s->done[1], &s->done[0], sizeof s->done - sizeof s->done[0]);
        s->done[0] = (st_upload_t){ .id = h.id, .crc = h.data_crc, .added = h.added, .tx = h.tx };
        append(s, slot);
        if ((e = write_index(s))) return e;      // whether it is stored is for the next start to say: st_find_upload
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
    return erase_slot(s, slot) ? ST_ERR_FLASH : ST_OK;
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
    memcpy(s->round, s->order, k * sizeof s->order[0]);
    s->orders = ++s_orders;
    s->seen = k && s->glass.shown == s->id[s->order[0]];           // also while another one is being drawn over it
    if (s->glass.draw != DRAW_IDLE) s->glass.how = HOW_ONCE;       // a photo of the round before. If it is completed that was its turn, but it does not come before the new order again
    return write_index(s);
}

st_err_t st_clear(store_t *s)
{
    st_err_t e = change(s);
    if (e) return e;
    if (s->glass.n_maybe) s->glass.replace = 1;
    for (int i = 0; i < s->slots; i++) {
        if (s->state[i] != SL_BLANK) set_state(s, i, SL_DIRTY);
        s->id[i] = 0;
    }
    s->count = s->seen = s->hist_len = 0;
    s->due = false;
    memset(s->done, 0, sizeof s->done);
    s->wipe = (uint8_t)good_pairs(s);            // this record included
    if (s->index_seq < UINT32_MAX / 2) s_number = (s_number > s->index_seq ? s_number : s->index_seq) + JUMP;      // like a new list, see st_begun_since
    e = write_index(s);                          // all or nothing: this one record empties the frame
    // Only two pairs are left, and one of them takes no record: no change is possible any more. This one is: a new list asks all pairs again, also those that were left out
    return e && good_pairs(s) <= 2 ? st_start_over(s, &s->f) : e;
}
