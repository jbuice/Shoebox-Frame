// SPDX-License-Identifier: MIT
#include "store_core.h"
#include "proto_core.h"   // crc32_update
#include <stddef.h>
#include <string.h>

#define SLOT_MAGIC  0x31485050u   // "PPH1"
#define INDEX1_MAGIC 0x31495050u  // "PPI1", written by version 1.0
#define INDEX_MAGIC 0x32495050u   // "PPI2"
#define NO_SLOT     0xFFFFu
#define F_SCRUB_ALL 1u            // everything that is not a photo has to be erased
#define LIVE        0xFFFFFFFFu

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
} index_rec_t;
typedef union { index_rec_t v2; index1_rec_t v1; uint32_t head[2]; } any_index_t;

_Static_assert(sizeof(slot_hdr_t) == 104, "on-flash format");
_Static_assert(sizeof(index_rec_t) <= ST_SECTOR, "index must fit one sector");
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
static bool hdr_valid(const slot_hdr_t *h) { return h->live == LIVE && hdr_whole(h); }

// Read a header. A valid one proves itself by its CRC. Anything else has to look the same twice, otherwise a reading
// disturbance would turn an existing photo into free space.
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

static bool is_dirty(const store_t *s, int slot) { return s->dirty[slot / 8] >> (slot % 8) & 1; }
static void set_dirty(store_t *s, int slot, bool on)
{
    if (is_dirty(s, slot) == on) return;
    s->dirty[slot / 8] ^= (uint8_t)(1 << (slot % 8));
    s->to_scrub = (uint16_t)(s->to_scrub + (on ? 1 : -1));
}
static st_err_t broken(store_t *s, st_err_t e) { s->suspect = true; return e; }   // flash and memory may differ now
static st_err_t usable(const store_t *s) { return s->ready && !s->suspect ? ST_OK : ST_ERR_CLOSED; }

static any_index_t s_rec;   // too big for a task stack; the store is used from one task at a time

static st_err_t write_index(store_t *s)
{
    int sector = (s->index_sector + 1) % ST_INDEX_SECTORS;
    index_rec_t *r = &s_rec.v2;
    memset(&s_rec, 0, sizeof s_rec);
    r->magic = INDEX_MAGIC;
    r->seq = s->index_seq + 1;
    r->next_id = s->next_id;
    r->next_seq = s->next_seq;
    r->floor_id = s->floor_id;
    r->cursor = s->last_slot < 0 ? NO_SLOT : (uint16_t)s->last_slot;
    r->flags = s->scrub_all ? F_SCRUB_ALL : 0;
    r->count = s->count;
    for (int i = 0; i < s->count; i++) r->ids[i] = s->id[s->order[i]];
    r->crc = crc32_update(0, r, offsetof(index_rec_t, crc));
    uint32_t want = r->crc;
    if (s->f.erase(s->f.ctx, (uint32_t)sector * ST_SECTOR, ST_SECTOR)
        || s->f.write(s->f.ctx, (uint32_t)sector * ST_SECTOR, r, sizeof *r)
        || s->f.read(s->f.ctx, (uint32_t)sector * ST_SECTOR, r, sizeof *r)) return broken(s, ST_ERR_FLASH);
    if (r->crc != want || crc32_update(0, r, offsetof(index_rec_t, crc)) != want) return broken(s, ST_ERR_VERIFY);
    s->index_sector = sector;
    s->index_seq++;
    return ST_OK;
}

// Reads index sector i into s_rec, always in the current form. *ok = a valid record.
static st_err_t read_index(store_t *s, int i, bool *ok)
{
    uint32_t off = (uint32_t)i * ST_SECTOR, before = 0;
    *ok = false;
    for (int t = 0; t < 5; t++) {        // like read_hdr: valid, or twice the same
        if (s->f.read(s->f.ctx, off, &s_rec, sizeof s_rec)) return ST_ERR_FLASH;
        if (s_rec.head[0] == INDEX_MAGIC && s_rec.v2.count <= ST_MAX_SLOTS && s_rec.v2.crc == crc32_update(0, &s_rec.v2, offsetof(index_rec_t, crc))) { *ok = true; return ST_OK; }
        if (s_rec.head[0] == INDEX1_MAGIC && s_rec.v1.count <= ST_MAX_SLOTS && s_rec.v1.crc == crc32_update(0, &s_rec.v1, offsetof(index1_rec_t, crc))) {
            memmove(s_rec.v2.ids, s_rec.v1.ids, sizeof s_rec.v1.ids);
            s_rec.v2.next_seq = s_rec.v2.floor_id = 0;
            s_rec.v2.cursor = NO_SLOT;
            s_rec.v2.flags = 0;
            *ok = true;
            return ST_OK;
        }
        uint32_t c = crc32_update(0, &s_rec, sizeof s_rec);
        if (t && c == before) return ST_OK;
        before = c;
    }
    return ST_ERR_FLASH;
}

static st_err_t mount(store_t *s, const st_flash_t *f)
{
    s->f = *f;
    s->next_id = s->next_seq = 1;
    s->index_sector = s->last_slot = -1;
    if (f->size < ST_INDEX_BYTES + ST_SLOT_BYTES) return ST_ERR_ARG;
    uint32_t n = (f->size - ST_INDEX_BYTES) / ST_SLOT_BYTES;
    s->slots = (uint16_t)(n > ST_MAX_SLOTS ? ST_MAX_SLOTS : n);

    int best = -1;
    bool ok;
    st_err_t e;
    for (int i = 0; i < ST_INDEX_SECTORS; i++) {
        if ((e = read_index(s, i, &ok))) return e;
        if (!ok || (best >= 0 && s_rec.v2.seq <= s->index_seq)) continue;
        best = i;
        s->index_seq = s_rec.v2.seq;
    }
    if (best >= 0) {
        if ((e = read_index(s, best, &ok))) return e;
        if (!ok || s_rec.v2.seq != s->index_seq) return ST_ERR_FLASH;
        s->index_sector = best;
        s->floor_id = s_rec.v2.floor_id;
        s->scrub_all = s_rec.v2.flags & F_SCRUB_ALL;
        if (s_rec.v2.next_id > s->next_id) s->next_id = s_rec.v2.next_id;
        if (s_rec.v2.next_seq > s->next_seq) s->next_seq = s_rec.v2.next_seq;
        if (s_rec.v2.cursor < s->slots) s->last_slot = s_rec.v2.cursor;
    }

    for (int i = 0; i < s->slots; i++) {
        slot_hdr_t h;
        if ((e = read_hdr(s, i, &h))) return e;
        if (!hdr_valid(&h) || h.id < s->floor_id) {
            if (s->scrub_all || hdr_whole(&h)) set_dirty(s, i, true);      // deleted, but the erasing did not finish
            continue;
        }
        s->id[i] = h.id;
        s->seq[i] = h.seq;
        if (h.seq >= s->next_seq) { s->next_seq = h.seq + 1; s->last_slot = i; }
        if (h.id >= s->next_id) s->next_id = h.id + 1;
    }

    bool placed[ST_MAX_SLOTS] = { false };
    if (best >= 0)
        for (uint32_t k = 0; k < s_rec.v2.count; k++) {
            int slot = find_slot(s, s_rec.v2.ids[k]);
            if (slot >= 0 && !placed[slot]) { placed[slot] = true; s->order[s->count++] = (uint16_t)slot; }
        }
    for (;;) {   // the rest, oldest upload first
        int pick = -1;
        for (int i = 0; i < s->slots; i++)
            if (s->id[i] && !placed[i] && (pick < 0 || s->seq[i] < s->seq[pick])) pick = i;
        if (pick < 0) break;
        placed[pick] = true;
        s->order[s->count++] = (uint16_t)pick;
    }
    return ST_OK;
}

st_err_t st_mount(store_t *s, const st_flash_t *f)
{
    st_flash_t copy = *f;                // f may lie inside *s when mounting again
    memset(s, 0, sizeof *s);
    st_err_t e = mount(s, &copy);
    if (e) {                             // nothing half known may be used
        memset(s, 0, sizeof *s);
        s->index_sector = s->last_slot = -1;
        return e;
    }
    s->ready = true;
    return ST_OK;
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

static st_err_t write_slot(store_t *s, int slot, const slot_hdr_t *h, const uint8_t *frame)
{
    uint32_t base = slot_off(slot), crc;
    slot_hdr_t back;
    st_err_t e = read_hdr(s, slot, &back);       // the last look before erasing: is it really free?
    if (e) return broken(s, e);
    if (hdr_valid(&back) && back.id >= s->floor_id) return broken(s, ST_ERR_VERIFY);
    if (s->f.erase(s->f.ctx, base, ST_SLOT_BYTES)) return ST_ERR_FLASH;
    set_dirty(s, slot, false);
    if (s->f.write(s->f.ctx, base, frame, ST_FRAME_BYTES)) return ST_ERR_FLASH;
    if ((e = flash_crc(s, base, ST_FRAME_BYTES, &crc))) return e;
    if (crc != h->data_crc) return ST_ERR_VERIFY;
    if (s->f.write(s->f.ctx, base + ST_HDR_OFF, h, offsetof(slot_hdr_t, live))
        || s->f.read(s->f.ctx, base + ST_HDR_OFF, &back, sizeof back)) return broken(s, ST_ERR_FLASH);   // it may be there or not
    return hdr_valid(&back) && back.id == h->id ? ST_OK : broken(s, ST_ERR_VERIFY);
}

st_err_t st_add(store_t *s, const st_meta_t *meta, const uint8_t *frame, uint32_t *id_out)
{
    st_err_t e = usable(s);
    if (e) return e;
    slot_hdr_t h = { .magic = SLOT_MAGIC, .id = s->next_id, .seq = s->next_seq, .len = ST_FRAME_BYTES,
                     .data_crc = crc32_update(0, frame, ST_FRAME_BYTES), .taken = meta->taken, .added = meta->added,
                     .orientation = meta->orientation & 3, .flags = meta->flags, .tx = meta->tx };
    for (int i = 0; i < ST_TITLE_MAX - 1 && meta->title[i]; i++) h.title[i] = meta->title[i];
    h.hdr_crc = crc32_update(0, &h, offsetof(slot_hdr_t, hdr_crc));

    e = ST_ERR_FULL;
    int tries = 0;
    for (int k = 1; k <= s->slots && tries < 3 && !s->suspect; k++) {   // on a bad slot, try the next free one
        int slot = (s->last_slot + k + s->slots) % s->slots;
        if (s->id[slot]) continue;
        tries++;
        e = write_slot(s, slot, &h, frame);
        if (e) continue;
        s->id[slot] = h.id;
        s->seq[slot] = h.seq;
        s->order[s->count++] = (uint16_t)slot;
        s->last_slot = slot;
        s->next_id++;
        s->next_seq++;
        if (id_out) *id_out = h.id;
        return ST_OK;
    }
    return e;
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

// Only ever called for slots without a photo. The address cannot leave the slot.
static st_err_t erase_slot(store_t *s, int slot)
{
    uint32_t base = slot_off(slot);
    if (s->id[slot]) return ST_ERR_ARG;
    for (uint32_t o = 0; o < ST_SLOT_BYTES; o += ST_SECTOR) {          // the header, with its mark, is in the last sector
        uint32_t buf[64];
        bool blank = true;
        for (uint32_t k = 0; k < ST_SECTOR && blank; k += sizeof buf) {
            if (s->f.read(s->f.ctx, base + o + k, buf, sizeof buf)) return ST_ERR_FLASH;
            for (unsigned i = 0; i < 64; i++) if (buf[i] != 0xFFFFFFFFu) { blank = false; break; }
        }
        if (!blank && s->f.erase(s->f.ctx, base + o, ST_SECTOR)) return ST_ERR_FLASH;
    }
    set_dirty(s, slot, false);
    return ST_OK;
}

st_err_t st_scrub_step(store_t *s)
{
    st_err_t e = usable(s);
    if (e) return e;
    for (int i = 0; i < s->slots; i++) {
        if (!is_dirty(s, i)) continue;
        if ((e = erase_slot(s, i))) return broken(s, e);
        break;
    }
    if (!s->to_scrub && s->scrub_all) {
        s->scrub_all = false;
        return write_index(s);
    }
    return ST_OK;
}

st_err_t st_delete(store_t *s, uint32_t id)
{
    st_err_t e = usable(s);
    if (e) return e;
    int pos = st_index_of(s, id);
    if (pos < 0) return ST_ERR_NOT_FOUND;
    int slot = s->order[pos];
    uint32_t zero = 0;
    if (s->f.write(s->f.ctx, slot_off(slot) + ST_HDR_OFF + offsetof(slot_hdr_t, live), &zero, 4)) return broken(s, ST_ERR_FLASH);
    s->id[slot] = 0;
    set_dirty(s, slot, true);
    memmove(&s->order[pos], &s->order[pos + 1], (size_t)(s->count - pos - 1) * sizeof s->order[0]);
    s->count--;
    e = write_index(s);   // keeps next_id and the cursor, so that ids are never used twice and the wear moves on
    if (!e && (e = erase_slot(s, slot))) broken(s, e);
    return e;
}

st_err_t st_reorder(store_t *s, const uint32_t *ids, uint32_t n)
{
    static uint16_t neu[ST_MAX_SLOTS];
    bool placed[ST_MAX_SLOTS] = { false };
    uint16_t k = 0;
    st_err_t e = usable(s);
    if (e) return e;
    for (uint32_t i = 0; i < n; i++) {
        int slot = find_slot(s, ids[i]);
        if (slot < 0) return ST_ERR_NOT_FOUND;
        if (placed[slot]) return ST_ERR_ARG;
        placed[slot] = true;
        neu[k++] = (uint16_t)slot;
    }
    for (int i = 0; i < s->count; i++) if (!placed[s->order[i]]) neu[k++] = s->order[i];
    memcpy(s->order, neu, k * sizeof neu[0]);
    return write_index(s);
}

st_err_t st_clear(store_t *s)
{
    st_err_t e = usable(s);
    if (e) return e;
    s->floor_id = s->next_id;
    s->scrub_all = true;
    s->count = 0;
    if ((e = write_index(s))) return e;      // all or nothing: this one record empties the frame
    memset(s->id, 0, sizeof s->id);
    for (int i = 0; i < s->slots; i++) set_dirty(s, i, true);
    return ST_OK;
}
