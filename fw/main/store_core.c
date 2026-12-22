// SPDX-License-Identifier: MIT
#include "store_core.h"
#include "proto_core.h"   // crc32_update
#include <stddef.h>
#include <string.h>

#define SLOT_MAGIC  0x31485050u   // "PPH1"
#define INDEX_MAGIC 0x31495050u   // "PPI1"
#define LIVE        0xFFFFFFFFu

typedef struct {
    uint32_t magic, id, seq, len, data_crc, taken, added;
    uint8_t orientation, flags, pad[2];
    char title[ST_TITLE_MAX];
    uint32_t hdr_crc;     // over everything above
    uint32_t live;        // erased state = live, 0 = deleted
} slot_hdr_t;

typedef struct {
    uint32_t magic, seq, next_id, count;
    uint32_t ids[ST_MAX_SLOTS];
    uint32_t crc;         // over everything above
} index_rec_t;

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

static bool hdr_valid(const slot_hdr_t *h)
{
    return h->magic == SLOT_MAGIC && h->live == LIVE && h->id && h->len == ST_FRAME_BYTES
        && h->hdr_crc == crc32_update(0, h, offsetof(slot_hdr_t, hdr_crc));
}

static index_rec_t s_rec;   // too big for a task stack; the store is used from one task at a time

static st_err_t write_index(store_t *s)
{
    int sector = (s->index_sector + 1) % ST_INDEX_SECTORS;
    memset(&s_rec, 0, sizeof s_rec);
    s_rec.magic = INDEX_MAGIC;
    s_rec.seq = s->index_seq + 1;
    s_rec.next_id = s->next_id;
    s_rec.count = s->count;
    for (int i = 0; i < s->count; i++) s_rec.ids[i] = s->id[s->order[i]];
    s_rec.crc = crc32_update(0, &s_rec, offsetof(index_rec_t, crc));
    uint32_t want = s_rec.crc;
    if (s->f.erase(s->f.ctx, (uint32_t)sector * ST_SECTOR, ST_SECTOR)
        || s->f.write(s->f.ctx, (uint32_t)sector * ST_SECTOR, &s_rec, sizeof s_rec)
        || s->f.read(s->f.ctx, (uint32_t)sector * ST_SECTOR, &s_rec, sizeof s_rec)) return ST_ERR_FLASH;
    if (s_rec.crc != want || crc32_update(0, &s_rec, offsetof(index_rec_t, crc)) != want) return ST_ERR_VERIFY;
    s->index_sector = sector;
    s->index_seq++;
    return ST_OK;
}

st_err_t st_mount(store_t *s, const st_flash_t *f)
{
    memset(s, 0, sizeof *s);
    s->f = *f;
    s->next_id = s->next_seq = 1;
    s->index_sector = s->last_slot = -1;
    if (f->size < ST_INDEX_BYTES + ST_SLOT_BYTES) return ST_ERR_ARG;
    uint32_t n = (f->size - ST_INDEX_BYTES) / ST_SLOT_BYTES;
    s->slots = (uint16_t)(n > ST_MAX_SLOTS ? ST_MAX_SLOTS : n);

    for (int i = 0; i < s->slots; i++) {
        slot_hdr_t h;
        if (f->read(f->ctx, slot_off(i) + ST_HDR_OFF, &h, sizeof h)) return ST_ERR_FLASH;
        if (!hdr_valid(&h)) continue;
        s->id[i] = h.id;
        s->seq[i] = h.seq;
        if (h.seq >= s->next_seq) { s->next_seq = h.seq + 1; s->last_slot = i; }
        if (h.id >= s->next_id) s->next_id = h.id + 1;
    }

    int best = -1;
    uint32_t best_seq = 0;
    for (int i = 0; i < ST_INDEX_SECTORS; i++) {
        uint32_t head[2];
        if (f->read(f->ctx, (uint32_t)i * ST_SECTOR, head, sizeof head)) return ST_ERR_FLASH;
        if (head[0] != INDEX_MAGIC || (best >= 0 && head[1] <= best_seq)) continue;
        if (f->read(f->ctx, (uint32_t)i * ST_SECTOR, &s_rec, sizeof s_rec)) return ST_ERR_FLASH;
        if (s_rec.count > ST_MAX_SLOTS || s_rec.crc != crc32_update(0, &s_rec, offsetof(index_rec_t, crc))) continue;
        best = i;
        best_seq = s_rec.seq;
    }
    bool placed[ST_MAX_SLOTS] = { false };
    if (best >= 0) {
        if (f->read(f->ctx, (uint32_t)best * ST_SECTOR, &s_rec, sizeof s_rec)) return ST_ERR_FLASH;
        s->index_sector = best;
        s->index_seq = best_seq;
        if (s_rec.next_id > s->next_id) s->next_id = s_rec.next_id;
        for (uint32_t k = 0; k < s_rec.count; k++) {
            int slot = find_slot(s, s_rec.ids[k]);
            if (slot >= 0 && !placed[slot]) { placed[slot] = true; s->order[s->count++] = (uint16_t)slot; }
        }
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
    if (s->f.erase(s->f.ctx, base, ST_SLOT_BYTES) || s->f.write(s->f.ctx, base, frame, ST_FRAME_BYTES)) return ST_ERR_FLASH;
    st_err_t e = flash_crc(s, base, ST_FRAME_BYTES, &crc);
    if (e) return e;
    if (crc != h->data_crc) return ST_ERR_VERIFY;
    slot_hdr_t back;
    if (s->f.write(s->f.ctx, base + ST_HDR_OFF, h, offsetof(slot_hdr_t, live))
        || s->f.read(s->f.ctx, base + ST_HDR_OFF, &back, sizeof back)) return ST_ERR_FLASH;
    return hdr_valid(&back) && back.id == h->id ? ST_OK : ST_ERR_VERIFY;
}

st_err_t st_add(store_t *s, const st_meta_t *meta, const uint8_t *frame, uint32_t *id_out)
{
    slot_hdr_t h = { .magic = SLOT_MAGIC, .id = s->next_id, .seq = s->next_seq, .len = ST_FRAME_BYTES,
                     .data_crc = crc32_update(0, frame, ST_FRAME_BYTES), .taken = meta->taken, .added = meta->added,
                     .orientation = meta->orientation & 3, .flags = meta->flags };
    for (int i = 0; i < ST_TITLE_MAX - 1 && meta->title[i]; i++) h.title[i] = meta->title[i];
    h.hdr_crc = crc32_update(0, &h, offsetof(slot_hdr_t, hdr_crc));

    st_err_t e = ST_ERR_FULL;
    int tries = 0;
    for (int k = 1; k <= s->slots && tries < 3; k++) {   // on a bad slot, try the next free one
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

st_err_t st_meta(store_t *s, uint32_t id, st_meta_t *out)
{
    int slot = find_slot(s, id);
    if (slot < 0) return ST_ERR_NOT_FOUND;
    slot_hdr_t h;
    if (s->f.read(s->f.ctx, slot_off(slot) + ST_HDR_OFF, &h, sizeof h)) return ST_ERR_FLASH;
    if (!hdr_valid(&h) || h.id != id) return ST_ERR_VERIFY;
    *out = (st_meta_t){ .id = h.id, .crc = h.data_crc, .taken = h.taken, .added = h.added,
                        .orientation = h.orientation, .flags = h.flags };
    memcpy(out->title, h.title, ST_TITLE_MAX);
    out->title[ST_TITLE_MAX - 1] = 0;
    return ST_OK;
}

st_err_t st_read(store_t *s, uint32_t id, uint32_t off, void *buf, uint32_t len)
{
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

static st_err_t kill_slot(store_t *s, int slot)
{
    uint32_t zero = 0;
    return s->f.write(s->f.ctx, slot_off(slot) + ST_HDR_OFF + offsetof(slot_hdr_t, live), &zero, 4) ? ST_ERR_FLASH : ST_OK;
}

st_err_t st_delete(store_t *s, uint32_t id)
{
    int pos = st_index_of(s, id);
    if (pos < 0) return ST_ERR_NOT_FOUND;
    int slot = s->order[pos];
    st_err_t e = kill_slot(s, slot);
    if (e) return e;
    s->id[slot] = 0;
    memmove(&s->order[pos], &s->order[pos + 1], (size_t)(s->count - pos - 1) * sizeof s->order[0]);
    s->count--;
    return write_index(s);   // keeps next_id, so that ids are never used twice
}

st_err_t st_reorder(store_t *s, const uint32_t *ids, uint32_t n)
{
    static uint16_t neu[ST_MAX_SLOTS];
    bool placed[ST_MAX_SLOTS] = { false };
    uint16_t k = 0;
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
    for (int i = 0; i < s->slots; i++) {
        if (!s->id[i]) continue;
        st_err_t e = kill_slot(s, i);
        if (e) return e;
        s->id[i] = 0;
    }
    s->count = 0;
    return write_index(s);
}
