// SPDX-License-Identifier: MIT
#include "store_core.h"
#include "proto_core.h"   // crc32_update
#include <stddef.h>
#include <string.h>

#define SLOT_MAGIC   0x31485050u  // "PPH1"
#define INDEX1_MAGIC 0x31495050u  // "PPI1", written by version 1.0
#define INDEX2_MAGIC 0x32495050u  // "PPI2", written by version 1.1
#define INDEX_MAGIC  0x33495050u  // "PPI3"
#define NO_SLOT      0xFFFFu
#define LIVE_WORD    0xFFFFFFFFu
#define F_SHUFFLE    1u

#define M_BAD   1u                // LIVE, but the header cannot be read
#define M_TRIED 2u                // erasing failed since the last mount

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
typedef struct { uint32_t shown, photo, flight; uint8_t draw, how, replace, cut_off; } old_glass_t;      // as in version 1.2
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
} index_rec_t;
typedef union { index_rec_t v3; index2_rec_t v2; index1_rec_t v1; uint32_t head[2]; } any_index_t;

_Static_assert(sizeof(slot_hdr_t) == 104, "on-flash format");
_Static_assert(sizeof(old_glass_t) == 16, "on-flash format");
_Static_assert(sizeof(index_rec_t) <= ST_SECTOR && sizeof(index_rec_t) == offsetof(index_rec_t, crc) + 4, "index must fit one sector");
_Static_assert(ST_FRAME_BYTES <= ST_HDR_OFF, "frame must end before the header");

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

static bool hdr_whole(const slot_hdr_t *h)
{
    return h->magic == SLOT_MAGIC && h->id && h->len == ST_FRAME_BYTES && h->hdr_crc == crc32_update(0, h, offsetof(slot_hdr_t, hdr_crc));
}
static bool hdr_valid(const slot_hdr_t *h) { return h->live == LIVE_WORD && hdr_whole(h); }
static bool hdr_blank(const slot_hdr_t *h)
{
    const uint8_t *p = (const uint8_t *)h;
    for (unsigned i = 0; i < sizeof *h; i++) if (p[i] != 0xFF) return false;
    return true;
}

// A valid header proves itself by its CRC. Anything else is read again until it looks the same twice, which sorts out passing
// disturbances. Lasting ones remain: that is why an invalid header never means that a slot is free.
static st_err_t read_hdr(store_t *s, int slot, slot_hdr_t *h)
{
    uint32_t off = slot_off(slot) + ST_HDR_OFF;
    slot_hdr_t again;
    if (s->f.read(s->f.ctx, off, h, sizeof *h)) return ST_ERR_FLASH;
    for (int i = 0; i < 4; i++) {
        if (hdr_valid(h)) return ST_OK;
        if (s->f.read(s->f.ctx, off, &again, sizeof again)) return ST_ERR_FLASH;
        if (!memcmp(h, &again, sizeof again)) return ST_OK;
        *h = again;
    }
    return ST_ERR_FLASH;
}

static st_err_t flash_crc(store_t *s, uint32_t off, uint32_t len, uint32_t *crc)
{
    uint8_t buf[512];
    *crc = 0;
    while (len) {
        uint32_t n = len < sizeof buf ? len : sizeof buf;
        if (s->f.read(s->f.ctx, off, buf, n)) return ST_ERR_FLASH;
        *crc = crc32_update(*crc, buf, n);
        off += n;
        len -= n;
    }
    return ST_OK;
}

static st_err_t blank_check(store_t *s, int slot, bool *blank)
{
    uint32_t buf[128];
    *blank = false;
    for (uint32_t o = 0; o < ST_SLOT_BYTES; o += sizeof buf) {
        if (s->f.read(s->f.ctx, slot_off(slot) + o, buf, sizeof buf)) return ST_ERR_FLASH;
        for (unsigned i = 0; i < sizeof buf / 4; i++) if (buf[i] != 0xFFFFFFFFu) return ST_OK;
    }
    *blank = true;
    return ST_OK;
}

static void set_state(store_t *s, int slot, slot_state_t to)
{
    s->to_scrub = (uint16_t)(s->to_scrub + (to == SL_DIRTY) - (s->state[slot] == SL_DIRTY));
    s->damaged = (uint16_t)(s->damaged + (to == SL_QUARANTINE) - (s->state[slot] == SL_QUARANTINE) - (to != SL_LIVE && (s->mark[slot] & M_BAD)));
    s->mark[slot] = 0;
    s->state[slot] = (uint8_t)to;
}
static st_err_t broken(store_t *s, st_err_t e) { s->suspect = true; return e; }   // flash and memory may differ now
static st_err_t usable(const store_t *s) { return s->ready && !s->suspect ? ST_OK : ST_ERR_CLOSED; }

static any_index_t s_rec;   // too big for a task stack; the store is used from one task at a time

static st_err_t write_index(store_t *s)
{
    int sector = (s->index_sector + 1) % ST_INDEX_SECTORS;
    index_rec_t *r = &s_rec.v3;
    memset(&s_rec, 0, sizeof s_rec);
    r->magic = INDEX_MAGIC;
    r->seq = s->index_seq + 1;
    r->next_id = s->next_id;
    r->next_seq = s->next_seq;
    r->count = s->count;
    r->seen = s->seen;
    r->cursor = s->last_slot < 0 ? NO_SLOT : (uint16_t)s->last_slot;
    r->flags = s->shuffle ? F_SHUFFLE : 0;
    r->alloc_id = s->alloc_id;
    r->alloc_slot = s->alloc_slot < 0 ? NO_SLOT : (uint16_t)s->alloc_slot;
    r->hist_len = s->hist_len;
    memcpy(&r->glass, &s->glass, sizeof r->glass);
    memcpy(r->hist, s->hist, sizeof r->hist);
    memcpy(r->id, s->id, sizeof r->id);
    for (int i = 0; i < s->slots; i++) r->state[i / 2] |= (uint8_t)(s->state[i] << (i % 2 * 4));
    memcpy(r->order, s->order, s->count * sizeof s->order[0]);
    memcpy(r->round, s->round, s->count * sizeof s->round[0]);
    r->crc = crc32_update(0, r, offsetof(index_rec_t, crc));
    uint32_t want = r->crc;
    if (s->f.erase(s->f.ctx, (uint32_t)sector * ST_SECTOR, ST_SECTOR)
        || s->f.write(s->f.ctx, (uint32_t)sector * ST_SECTOR, r, sizeof *r)
        || s->f.read(s->f.ctx, (uint32_t)sector * ST_SECTOR, r, sizeof *r)) return broken(s, ST_ERR_FLASH);
    if (r->crc != want || crc32_update(0, r, offsetof(index_rec_t, crc)) != want) return broken(s, ST_ERR_VERIFY);
    s->index_sector = sector;
    s->index_seq++;
    s->stale = s->first = false;
    return ST_OK;
}

// Reads index sector i into s_rec. *version = 1, 2, 3 or 0 = not a valid record.
static st_err_t read_index(store_t *s, int i, int *version)
{
    uint32_t off = (uint32_t)i * ST_SECTOR, before = 0;
    *version = 0;
    for (int t = 0; t < 5; t++) {        // like read_hdr: valid, or twice the same
        if (s->f.read(s->f.ctx, off, &s_rec, sizeof s_rec)) return ST_ERR_FLASH;
        uint32_t m = s_rec.head[0];
        if (m == INDEX_MAGIC && s_rec.v3.crc == crc32_update(0, &s_rec, offsetof(index_rec_t, crc))) *version = 3;
        if (m == INDEX2_MAGIC && s_rec.v2.count <= ST_MAX_SLOTS && s_rec.v2.crc == crc32_update(0, &s_rec, offsetof(index2_rec_t, crc))) *version = 2;
        if (m == INDEX1_MAGIC && s_rec.v1.count <= ST_MAX_SLOTS && s_rec.v1.crc == crc32_update(0, &s_rec, offsetof(index1_rec_t, crc))) *version = 1;
        if (*version) return ST_OK;
        uint32_t c = crc32_update(0, &s_rec, sizeof s_rec);
        if (t && c == before) return ST_OK;
        before = c;
    }
    return ST_ERR_FLASH;
}

// ---- rounds ----

static uint32_t rnd(store_t *s, uint32_t n)      // 0 .. n-1
{
    static uint32_t x = 2463534242u;
    if (s->f.random) return s->f.random() % n;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return x % n;
}

// The photo shown last must not come next, unless there is no other one.
static void round_front(store_t *s)
{
    uint16_t *r = s->round + s->seen;
    int n = s->count - s->seen;
    if (n < 2 || !s->glass.photo || s->id[r[0]] != s->glass.photo) return;
    uint16_t first = r[0];
    if (s->shuffle) {
        uint32_t k = 1 + rnd(s, (uint32_t)n - 1);
        r[0] = r[k];
        r[k] = first;
    } else {                                     // in order: the round starts one photo later and ends with this one
        memmove(r, r + 1, (size_t)(n - 1) * sizeof *r);
        r[n - 1] = first;
    }
}

static void mix(store_t *s, uint16_t *r, int n)
{
    for (int i = n - 1; i > 0; i--) { int k = (int)rnd(s, (uint32_t)i + 1); uint16_t t = r[i]; r[i] = r[k]; r[k] = t; }
}

static void round_new(store_t *s)
{
    memcpy(s->round, s->order, s->count * sizeof s->order[0]);
    s->seen = 0;
    if (s->shuffle) mix(s, s->round, s->count);
    round_front(s);
}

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

static void leave(store_t *s, int slot)          // out of order, round and history
{
    int at = st_index_of(s, s->id[slot]), i = round_place(s, slot);
    memmove(&s->order[at], &s->order[at + 1], (size_t)(s->count - at - 1) * sizeof s->order[0]);
    memmove(&s->round[i], &s->round[i + 1], (size_t)(s->count - i - 1) * sizeof s->round[0]);
    s->count--;
    if (i < s->seen) s->seen--;
    for (int k = s->hist_len - 1; k >= 0; k--) if (s->hist[k] == slot) hist_drop(s, k);
    if (s->glass.shown == s->id[slot] || (s->glass.draw != DRAW_IDLE && s->glass.flight == s->id[slot])) s->glass.replace = 1;
    s->id[slot] = 0;
    round_front(s);
}

uint32_t st_next(store_t *s, int n)
{
    if (!s->ready || !s->count || n < 1) return 0;
    if (s->seen >= s->count) {
        if (s->count == 1 && s->id[s->round[0]] == s->glass.photo) return s->glass.photo;       // the only one, and it has been shown
        round_new(s);
        s->stale = true;
    }
    return s->id[s->round[s->seen + (n - 1) % (s->count - s->seen)]];
}

uint32_t st_peek(const store_t *s, int n)
{
    if (!s->ready || !s->count) return 0;
    return s->seen < s->count ? s->id[s->round[s->seen + (n - 1) % (s->count - s->seen)]] : SHOWN_ANY;
}

void st_defer(store_t *s, uint32_t id)
{
    int i = round_place(s, find_slot(s, id));
    if (i >= s->seen) round_move(s, i, s->count - 1);
}
void st_pass(store_t *s, uint32_t id) { int slot = find_slot(s, id); if (slot >= 0) round_saw(s, slot); }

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
    st_err_t e = usable(s);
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
    s->glass.flight = id;
    s->glass.how = (uint8_t)how;
    s->glass.draw = DRAW_RUNNING;
    return write_index(s);
}

st_err_t st_draw_end(store_t *s, bool ok)
{
    st_err_t e = usable(s);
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
    if (st_is_photo(g->flight)) g->photo = g->flight;
    if (slot >= 0) {
        round_saw(s, slot);
        if (g->how != HOW_BACK && !(s->hist_len && s->hist[s->hist_len - 1] == slot)) {
            if (s->hist_len == ST_HISTORY) hist_drop(s, 0);
            s->hist[s->hist_len++] = (uint16_t)slot;
        }
    }
    g->flight = 0;
    g->draw = DRAW_IDLE;
    g->cut_off = g->stuck = 0;                   // only a complete drawing proves that battery and panel can do it
    round_front(s);
    return write_index(s);
}

st_err_t st_draw_cut(store_t *s, st_cut_t why)
{
    st_err_t e = usable(s);
    if (e || s->glass.draw != DRAW_RUNNING) return e;
    s->glass.draw = DRAW_FAILED;
    s->glass.shown = 0;
    if (why == CUT_POWER && s->glass.cut_off < 255) s->glass.cut_off++;
    if (why == CUT_CRASH && s->glass.stuck < 255) s->glass.stuck++;
    return write_index(s);
}

// ---- mounting ----

static bool load_v3(store_t *s, const index_rec_t *r)
{
    static uint8_t in_order[ST_MAX_SLOTS], in_round[ST_MAX_SLOTS];
    memset(in_order, 0, sizeof in_order);
    memset(in_round, 0, sizeof in_round);
    if (r->count > s->slots || r->seen > r->count || r->hist_len > ST_HISTORY) return false;
    int live = 0;
    for (int i = 0; i < s->slots; i++) {
        uint8_t st = r->state[i / 2] >> (i % 2 * 4) & 15;
        if (st > SL_QUARANTINE || (st == SL_LIVE) != (r->id[i] != 0) || r->id[i] >= r->next_id) return false;
        set_state(s, i, st);
        s->id[i] = r->id[i];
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
    memcpy(&s->glass, &r->glass, sizeof r->glass);
    s->shuffle = r->flags & F_SHUFFLE;
    s->next_id = r->next_id;
    s->next_seq = r->next_seq;
    s->alloc_id = r->alloc_id;
    s->alloc_slot = r->alloc_slot < s->slots ? r->alloc_slot : -1;
    s->last_slot = r->cursor < s->slots ? r->cursor : -1;
    return true;
}

static int bits(uint32_t x) { int n = 0; for (; x; x &= x - 1) n++; return n; }
// Damaged, but it looks as if it had been one of our headers
static bool hdr_resembles(const slot_hdr_t *h)
{
    slot_hdr_t fixed = *h;
    fixed.magic = SLOT_MAGIC;
    fixed.len = ST_FRAME_BYTES;
    return (bits(h->magic ^ SLOT_MAGIC) <= 3) + (bits(h->len ^ ST_FRAME_BYTES) <= 3) + (h->live == LIVE_WORD || !h->live)
         + 2 * (h->hdr_crc == crc32_update(0, &fixed, offsetof(slot_hdr_t, hdr_crc))) >= 2 && !hdr_blank(h);
}

static st_err_t adopt(store_t *s, int slot, const slot_hdr_t *h, bool *done)       // a complete photo that the index does not know
{
    uint32_t crc;
    *done = false;
    for (int t = 0; t < 3; t++) {
        st_err_t e = flash_crc(s, slot_off(slot), ST_FRAME_BYTES, &crc);
        if (e) return e;
        if (crc == h->data_crc) break;
        if (t == 2) return ST_OK;
    }
    if (find_slot(s, h->id) >= 0) return ST_OK;
    set_state(s, slot, SL_LIVE);
    s->id[slot] = h->id;
    s->seq[slot] = h->seq;
    append(s, slot);
    if (h->id >= s->next_id) s->next_id = h->id + 1;
    if (h->seq >= s->next_seq) s->next_seq = h->seq + 1;
    s->stale = *done = true;
    return ST_OK;
}

static st_err_t check_v3(store_t *s)             // does every slot hold what the index says?
{
    for (int i = 0; i < s->slots; i++) {
        slot_hdr_t h;
        bool done;
        st_err_t e = read_hdr(s, i, &h);
        if (e) return e;
        bool ok = hdr_valid(&h);
        switch (s->state[i]) {
        case SL_LIVE:
            if (ok && h.id == s->id[i]) { s->seq[i] = h.seq; break; }
            if (hdr_whole(&h) && !h.live && h.id == s->id[i]) {    // marked as deleted: only the record about it is missing
                leave(s, i);
                set_state(s, i, SL_DIRTY);
                s->stale = true;
                break;
            }
            s->mark[i] |= M_BAD;                                   // stays in the list and keeps its slot
            s->damaged++;
            break;
        case SL_DIRTY:
            if (ok && i == s->alloc_slot && h.id == s->alloc_id && (e = adopt(s, i, &h, &done))) return e;
            break;
        case SL_BLANK: case SL_FOREIGN: case SL_QUARANTINE:
            if (ok) {
                if ((e = adopt(s, i, &h, &done))) return e;
                if (done) break;
            }
            if (s->state[i] == SL_QUARANTINE) break;
            if (s->state[i] == SL_BLANK ? !hdr_blank(&h) : hdr_resembles(&h)) { set_state(s, i, SL_QUARANTINE); s->stale = true; }
            break;
        }
    }
    return ST_OK;
}

// A frame with an index of version 1.x, or with none. s_rec holds the old index (version 0 = none).
static st_err_t first_use(store_t *s, int version)
{
    uint32_t n = version ? (version == 2 ? s_rec.v2.count : s_rec.v1.count) : 0, floor_id = version == 2 ? s_rec.v2.floor_id : 0;
    const uint32_t *ids = version == 2 ? s_rec.v2.ids : s_rec.v1.ids;
    static uint8_t found[ST_MAX_SLOTS], garbage[ST_MAX_SLOTS];
    memset(found, 0, sizeof found);
    memset(garbage, 0, sizeof garbage);
    if (version) {
        s->next_id = s_rec.v2.next_id;           // at the same place in both
        if (version == 2) { s->next_seq = s_rec.v2.next_seq; if (s_rec.v2.cursor < s->slots) s->last_slot = s_rec.v2.cursor; }
    }
    if (!s->next_id) s->next_id = 1;
    if (!s->next_seq) s->next_seq = 1;
    bool scrub_all = version == 2 && (s_rec.v2.flags & 1);
    int photos = 0;
    for (int i = 0; i < s->slots; i++) {
        slot_hdr_t h;
        st_err_t e = read_hdr(s, i, &h);
        if (e) return e;
        if (hdr_whole(&h)) for (uint32_t k = 0; k < n; k++) if (ids[k] == h.id) found[k] = 1;
        if (hdr_whole(&h) && h.id >= s->next_id) s->next_id = h.id + 1;
        if (hdr_valid(&h) && h.id >= floor_id) {
            if (find_slot(s, h.id) >= 0) return ST_ERR_VERIFY;     // the same id twice: impossible
            set_state(s, i, SL_LIVE);
            s->id[i] = h.id;
            s->seq[i] = h.seq;
            if (h.seq >= s->next_seq) { s->next_seq = h.seq + 1; s->last_slot = i; }
            photos++;
        } else if (hdr_whole(&h) || scrub_all) set_state(s, i, SL_DIRTY);
        else if (hdr_resembles(&h)) set_state(s, i, SL_QUARANTINE);
        else { set_state(s, i, SL_FOREIGN); garbage[i] = !hdr_blank(&h); }
    }
    if (!version && !photos && s->f.used) return ST_ERR_LOST;
    for (uint32_t k = 0; k < n; k++) if (ids[k] && ids[k] >= floor_id && !found[k]) {      // listed, but nowhere to be found
        for (int i = 0; i < s->slots; i++) if (garbage[i] && s->state[i] == SL_FOREIGN) set_state(s, i, SL_QUARANTINE);
        break;
    }
    static uint8_t placed[ST_MAX_SLOTS];
    memset(placed, 0, sizeof placed);
    for (uint32_t k = 0; k < n; k++) {
        int slot = find_slot(s, ids[k]);
        if (slot >= 0 && !placed[slot]) { placed[slot] = 1; s->order[s->count++] = (uint16_t)slot; }
    }
    for (;;) {   // the rest, oldest upload first
        int pick = -1;
        for (int i = 0; i < s->slots; i++) if (s->id[i] && !placed[i] && (pick < 0 || s->seq[i] < s->seq[pick])) pick = i;
        if (pick < 0) break;
        placed[pick] = 1;
        s->order[s->count++] = (uint16_t)pick;
    }
    memcpy(s->round, s->order, s->count * sizeof s->order[0]);
    s->first = s->stale = true;
    return ST_OK;
}

void st_import(store_t *s, uint32_t shown, uint32_t photo)
{
    if (!s->ready || !s->first) return;
    int pos = st_index_of(s, photo);
    s->glass.shown = shown;
    s->glass.photo = photo;
    s->glass.replace = st_is_photo(shown) && st_index_of(s, shown) < 0;
    s->seen = (uint16_t)(pos + 1);               // it goes on where it was
}

static st_err_t mount(store_t *s, const st_flash_t *f)
{
    s->f = *f;
    s->next_id = s->next_seq = 1;
    s->index_sector = s->last_slot = s->alloc_slot = -1;
    if (f->size < ST_INDEX_BYTES + ST_SLOT_BYTES) return ST_ERR_ARG;
    uint32_t n = (f->size - ST_INDEX_BYTES) / ST_SLOT_BYTES;
    s->slots = (uint16_t)(n > ST_MAX_SLOTS ? ST_MAX_SLOTS : n);

    int best = -1, version;
    st_err_t e;
    for (int i = 0; i < ST_INDEX_SECTORS; i++) {
        if ((e = read_index(s, i, &version))) return e;
        if (!version || (best >= 0 && s_rec.head[1] <= s->index_seq)) continue;
        best = i;
        s->index_seq = s_rec.head[1];
    }
    if (best < 0) return first_use(s, 0);
    if ((e = read_index(s, best, &version))) return e;
    if (!version || s_rec.head[1] != s->index_seq) return ST_ERR_FLASH;
    s->index_sector = best;
    if (version < 3) return first_use(s, version);
    return load_v3(s, &s_rec.v3) ? check_v3(s) : ST_ERR_VERIFY;
}

st_err_t st_mount(store_t *s, const st_flash_t *f)
{
    st_flash_t copy = *f;                // f may lie inside *s when mounting again
    memset(s, 0, sizeof *s);
    st_err_t e = mount(s, &copy);
    if (e) {                             // nothing half known may be used
        memset(s, 0, sizeof *s);
        s->index_sector = s->last_slot = s->alloc_slot = -1;
        return e;
    }
    s->ready = true;
    return ST_OK;
}

// ---- changes ----

// Only ever called for DIRTY slots. The address cannot leave the slot. BLANK afterwards means: read back as blank.
static st_err_t erase_slot(store_t *s, int slot)
{
    if (s->state[slot] != SL_DIRTY || s->id[slot]) return ST_ERR_ARG;
    bool blank = false;
    st_err_t e = ST_OK;
    for (uint32_t o = 0; o < ST_SLOT_BYTES && !e; o += ST_SECTOR)          // the header, with its mark, is in the last sector
        if (s->f.erase(s->f.ctx, slot_off(slot) + o, ST_SECTOR)) e = ST_ERR_FLASH;
    if (!e && !(e = blank_check(s, slot, &blank)) && !blank) e = ST_ERR_VERIFY;
    if (e) { s->mark[slot] |= M_TRIED; return e; }
    set_state(s, slot, SL_BLANK);
    s->stale = true;
    return ST_OK;
}

int st_free(const store_t *s)
{
    int n = 0;
    for (int i = 0; i < s->slots; i++) n += s->state[i] == SL_BLANK || s->state[i] == SL_FOREIGN || (s->state[i] == SL_DIRTY && !(s->mark[i] & M_TRIED));
    return n;
}

bool st_has_work(const store_t *s)
{
    if (!s->ready || s->suspect) return false;
    for (int i = 0; i < s->slots; i++) if (s->state[i] == SL_DIRTY && !(s->mark[i] & M_TRIED)) return true;
    return s->stale;
}

st_err_t st_scrub_step(store_t *s)
{
    st_err_t e = usable(s);
    if (e) return e;
    for (int i = 0; i < s->slots; i++) if (s->state[i] == SL_DIRTY && !(s->mark[i] & M_TRIED)) return erase_slot(s, i);
    return s->stale ? write_index(s) : ST_OK;
}

// The next slot to write to, going round: it must be free by the index AND look free. *slot = -1: none
static st_err_t find_room(store_t *s, int *slot)
{
    for (int k = 1; k <= s->slots; k++) {
        int i = (s->last_slot + k + s->slots) % s->slots;
        if (s->state[i] == SL_DIRTY && !(s->mark[i] & M_TRIED)) erase_slot(s, i);
        if (s->state[i] != SL_BLANK && s->state[i] != SL_FOREIGN) continue;
        slot_hdr_t h;
        st_err_t e = read_hdr(s, i, &h);
        if (e) return broken(s, e);
        if (hdr_valid(&h)) return broken(s, ST_ERR_VERIFY);                                 // a photo: mount again and look
        if (s->state[i] == SL_BLANK ? !hdr_blank(&h) : hdr_resembles(&h)) { set_state(s, i, SL_QUARANTINE); s->stale = true; continue; }
        *slot = i;
        return ST_OK;
    }
    *slot = -1;
    return ST_OK;
}

static st_err_t write_slot(store_t *s, int slot, const slot_hdr_t *h, const uint8_t *frame)
{
    uint32_t base = slot_off(slot), crc = 0;
    slot_hdr_t back;
    bool blank;
    st_err_t e = blank_check(s, slot, &blank);
    if (e) return e;
    if (!blank) {
        if ((e = erase_slot(s, slot))) return e;
        set_state(s, slot, SL_DIRTY);            // as recorded
    }
    if (s->f.write(s->f.ctx, base, frame, ST_FRAME_BYTES)) return ST_ERR_FLASH;
    for (int t = 0; t < 3; t++) {                // a disturbed reading is no reason to give up the slot
        if (!(e = flash_crc(s, base, ST_FRAME_BYTES, &crc)) && crc == h->data_crc) break;
        if (t == 2) return e ? e : ST_ERR_VERIFY;
    }
    if (s->f.write(s->f.ctx, base + ST_HDR_OFF, h, offsetof(slot_hdr_t, live))) return ST_ERR_FLASH;
    if ((e = read_hdr(s, slot, &back))) return e;
    return hdr_valid(&back) && back.id == h->id && back.hdr_crc == h->hdr_crc ? ST_OK : ST_ERR_VERIFY;
}

st_err_t st_add(store_t *s, const st_meta_t *meta, const uint8_t *frame, uint32_t *id_out)
{
    st_err_t e = usable(s), last = ST_ERR_FULL;
    if (e) return e;
    slot_hdr_t h = { .magic = SLOT_MAGIC, .len = ST_FRAME_BYTES,
                     .data_crc = crc32_update(0, frame, ST_FRAME_BYTES), .taken = meta->taken, .added = meta->added,
                     .orientation = meta->orientation & 3, .flags = meta->flags, .tx = meta->tx };
    for (int i = 0; i < ST_TITLE_MAX - 1 && meta->title[i]; i++) h.title[i] = meta->title[i];

    for (int tries = 0; tries < 3; tries++) {    // on a bad slot, try the next free one
        int slot;
        if ((e = find_room(s, &slot))) return e;
        if (slot < 0) break;
        h.id = s->next_id++;
        h.seq = s->next_seq++;
        h.hdr_crc = crc32_update(0, &h, offsetof(slot_hdr_t, hdr_crc));
        set_state(s, slot, SL_DIRTY);
        s->alloc_slot = s->last_slot = slot;
        s->alloc_id = h.id;
        if ((e = write_index(s))) return e;      // from here on the slot is known to need erasing, and the id is used up
        last = write_slot(s, slot, &h, frame);
        s->alloc_slot = -1;                      // decided: an attempt that failed is never taken for a photo later
        s->alloc_id = 0;
        if (last) {
            // Its remains go away before the next attempt. If that fails too, the record keeps the slot for later.
            if (s->state[slot] == SL_BLANK) set_state(s, slot, SL_DIRTY);
            erase_slot(s, slot);
            s->stale = true;
            continue;
        }
        set_state(s, slot, SL_LIVE);
        s->id[slot] = h.id;
        s->seq[slot] = h.seq;
        append(s, slot);
        if ((e = write_index(s))) return e;      // the photo is complete: mounting again finds it by the record before
        if (id_out) *id_out = h.id;
        return ST_OK;
    }
    if (s->stale && last != ST_ERR_FULL && (e = write_index(s))) return e;
    return last;
}

uint32_t st_find_upload(store_t *s, uint16_t tx, uint32_t crc, uint32_t added, st_err_t *err)
{
    *err = s->ready ? ST_OK : ST_ERR_CLOSED;
    if (!tx || *err) return 0;
    for (int i = s->count - 1; i >= 0; i--) {
        slot_hdr_t h;
        st_err_t e = read_hdr(s, s->order[i], &h);
        if (e) { *err = e; return 0; }
        if (hdr_valid(&h) && h.tx == tx && h.data_crc == crc && h.added == added) return h.id;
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
    st_err_t e = usable(s);
    if (e) return e;
    int slot = find_slot(s, id);
    if (slot < 0) return ST_ERR_NOT_FOUND;
    leave(s, slot);
    set_state(s, slot, SL_DIRTY);
    if ((e = write_index(s))) return e;          // decided. From here on the photo is gone, whatever happens to the rest
    uint32_t zero = 0;
    s->f.write(s->f.ctx, slot_off(slot) + ST_HDR_OFF + offsetof(slot_hdr_t, live), &zero, 4);     // a second, independent sign of it
    return erase_slot(s, slot);
}

st_err_t st_reorder(store_t *s, const uint32_t *ids, uint32_t n)
{
    static uint16_t neu[ST_MAX_SLOTS];
    static uint8_t placed[ST_MAX_SLOTS];
    memset(placed, 0, sizeof placed);
    uint16_t k = 0;
    st_err_t e = usable(s);
    if (e) return e;
    for (uint32_t i = 0; i < n; i++) {
        int slot = find_slot(s, ids[i]);
        if (slot < 0) return ST_ERR_NOT_FOUND;
        if (placed[slot]) return ST_ERR_ARG;
        placed[slot] = 1;
        neu[k++] = (uint16_t)slot;
    }
    for (int i = 0; i < s->count; i++) if (!placed[s->order[i]]) neu[k++] = s->order[i];
    memcpy(s->order, neu, k * sizeof neu[0]);
    round_new(s);
    return write_index(s);
}

st_err_t st_clear(store_t *s)
{
    st_err_t e = usable(s);
    if (e) return e;
    if (st_index_of(s, s->glass.shown) >= 0 || (s->glass.draw != DRAW_IDLE && st_is_photo(s->glass.flight))) s->glass.replace = 1;
    for (int i = 0; i < s->slots; i++) {
        if (s->state[i] != SL_BLANK) set_state(s, i, SL_DIRTY);
        s->id[i] = 0;
    }
    s->count = s->seen = s->hist_len = 0;
    s->alloc_slot = -1;
    s->alloc_id = 0;
    return write_index(s);                       // all or nothing: this one record empties the frame
}

// ---- interfaces of version 1.3, not finished ----
st_err_t st_start_over(store_t *s, const st_flash_t *f) { (void)s; (void)f; return ST_ERR_LOST; }
st_err_t st_checkpoint(store_t *s) { st_err_t e = usable(s); return e ? e : s->stale ? write_index(s) : ST_OK; }
int st_foreign(const store_t *s)
{
    int n = 0;
    for (int i = 0; i < s->slots; i++) n += s->state[i] == SL_FOREIGN || s->state[i] == SL_QUARANTINE;
    return n;
}
int st_unreadable(const store_t *s) { (void)s; return 0; }
