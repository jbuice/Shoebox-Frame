// SPDX-License-Identifier: MIT
#include "three_core.h"
#include "proto_core.h"
#include <string.h>

// "PAST": versions 1.2 and 1.3 take a sector that begins with it for one that no longer counts. "PPS1"
enum { PAST = 0x54534150, MAGIC = 0x31535050, HEAD = 16, RECORD = HEAD + THREE_LEN + 4 };
#define LOOKS 5                       // readings at most, until one proves itself or two in a row say the same
#define FAR   1000000u                // starting over: above every generation that may come to light again
#define OLD   3                       // stands for the record in the note, where 0 to 2 are the copies
static const three_copy_t NONE;

static bool equal(const three_copy_t *a, const three_copy_t *b) { return a->gen == b->gen && !memcmp(a->content, b->content, THREE_LEN); }

// ---- reading ----

// One reading of a sector: 1 = a good copy, 0 = none, -1 = the flash does not answer. *sum stands for what it has delivered; without a good copy c->gen is what t->claims is about
static int look(const three_t *t, int s, three_copy_t *c, uint32_t *sum)
{
    uint8_t b[RECORD];
    c->gen = THREE_MAYBE;
    if (t->f.read(s, 0, b, sizeof b)) return -1;
    const uint32_t end = HEAD + rd16(b + 12);                // the checksum comes there
    *sum = crc32_update(0, b, sizeof b);
    if (rd32(b) != PAST || rd32(b + 4) != MAGIC) {
        // A cell says 0 where a copy has a 1. (And the first word shows that the flash does say something)
        if ((rd32(b) & PAST) == PAST && (rd32(b + 4) & MAGIC) != MAGIC) c->gen = THREE_NEVER;
        return 0;
    }
    c->gen = rd32(b + 8);
    if (!c->gen || end < HEAD + THREE_LEN || end > THREE_SECTOR - 4) return 0;
    memcpy(c->content, b + HEAD, THREE_LEN);
    uint32_t crc = crc32_update(0, b, HEAD + THREE_LEN);
    for (uint32_t at = HEAD + THREE_LEN, n; at < end; at += n) {                 // what a later version has appended
        n = end - at < sizeof b ? end - at : sizeof b;
        if (t->f.read(s, at, b, n)) return -1;
        crc = crc32_update(crc, b, n);
    }
    if (t->f.read(s, end, b, 4)) return -1;
    *sum = crc32_update(crc, b, 4);
    return rd32(b) == crc;
}

static void read_sector(three_t *t, int s)
{
    three_copy_t c;
    uint32_t sum = 0, last = 0, top = THREE_NEVER;
    bool known = false, maybe = false;
    for (int i = 0; i < LOOKS; i++) {
        const int r = look(t, s, &c, &sum);
        if (r > 0) { t->copy[s] = c; return; }
        if (c.gen == THREE_MAYBE) maybe = true; else if (c.gen > top) top = c.gen;
        if (!r && known && sum == last) break;
        known = !r;
        last = sum;
    }
    t->copy[s] = NONE;
    t->claims[s] = top == THREE_NEVER && maybe ? THREE_MAYBE : top;
}

// Never if it is blank, if it holds a record of ours, or if it says itself that it does not count any more: then these are not that version's own values
static bool witness_there(const three_t *t)
{
    const three_old_t *o = t->old;
    uint32_t last = 0;
    bool known = false;
    if (!o || o->witness > 2 || o->spare > 2 || o->witness == o->spare || t->copy[o->witness].gen) return false;
    for (int i = 0; i < LOOKS; i++) {
        uint32_t crc = 0, first = PAST;
        uint8_t all = 0xFF;
        bool ok = true;
        for (uint32_t at = 0; ok && at < THREE_SECTOR; at += 256) {
            uint8_t b[256];
            ok = !t->f.read(o->witness, at, b, sizeof b);
            if (!at) first = rd32(b);
            for (uint32_t k = 0; k < sizeof b; k++) all &= b[k];
            crc = crc32_update(crc, b, sizeof b);
        }
        if (ok && crc == o->crc) return all != 0xFF && first != PAST;
        if (ok && known && crc == last) return false;
        known = ok;
        last = crc;
    }
    return false;
}

// ---- what counts ----

// Which one is in force if there were nothing in the sector `without` (-1: as it is)? A copy, OLD, or -1 = nobody knows
static int in_force(const three_t *t, int without)
{
    int good = 0, top = -1;
    if (t->witness && without != t->old->witness) return OLD;                    // whatever else there is: an earlier trial has left it
    for (int s = 0; s < 3; s++) if (s != without && t->copy[s].gen) { good++; if (top < 0 || t->copy[s].gen > t->copy[top].gen) top = s; }
    if (good < 2) return -1;
    for (int s = 0; s < 3; s++) if (s != without && t->copy[s].gen == t->copy[top].gen && !equal(&t->copy[s], &t->copy[top])) return -1;
    return top;
}
static bool same(const three_t *t, int a, int b) { return a >= 0 && b >= 0 && equal(a == OLD ? &t->now : &t->copy[a], b == OLD ? &t->now : &t->copy[b]); }
static bool needed(const three_t *t, int s) { return !same(t, in_force(t, -1), in_force(t, s)); }

// Two copies of it, or one and the witness, or one and a sector that can never bring anything else to light: then every two good copies that there may ever be tell of this record. And
// there must be nothing that may be a newer one and only cannot be read just now
bool three_safe(const three_t *t, bool tried)
{
    int holding = 0;
    bool never = false;
    for (int s = 0; s < 3; s++) {
        holding += equal(&t->copy[s], &t->now);
        if (t->copy[s].gen) continue;
        if (t->claims[s] > t->now.gen && t->claims[s] != THREE_MAYBE) return false;
        never |= t->claims[s] == THREE_NEVER || (tried && t->claims[s] == THREE_MAYBE);
    }
    return t->now.gen && holding + (t->witness || never) > 1;
}

bool three_right(const three_t *t)
{
    int holding = 0, good = 0;
    for (int s = 0; s < 3; s++) { good += t->copy[s].gen != 0; holding += equal(&t->copy[s], &t->now); }
    return t->now.gen && holding > 1 && good == 3;
}

bool three_read(three_t *t)
{
    for (int s = 0; s < 3; s++) read_sector(t, s);
    t->witness = witness_there(t);
    const int k = in_force(t, -1);
    t->now = k < 0 || k == OLD ? NONE : t->copy[k];
    if (k == OLD) {
        // The generation that its first copies have, or will get: above everything that an earlier trial has left
        memcpy(t->now.content, t->old->content, THREE_LEN);
        for (int s = 0; s < 3; s++) if (t->copy[s].gen > t->now.gen) t->now.gen = t->copy[s].gen;
        bool ours = t->now.gen;
        for (int s = 0; s < 3; s++) if (t->copy[s].gen == t->now.gen && !equal(&t->copy[s], &t->now)) ours = false;
        if (!ours) t->now.gen++;
    }
    return t->now.gen;
}

// ---- writing ----

static bool blank(const three_t *t, int s)
{
    uint8_t b[256];
    for (uint32_t at = 0; at < THREE_SECTOR; at += sizeof b) {
        if (t->f.read(s, at, b, sizeof b)) return false;
        for (uint32_t k = 0; k < sizeof b; k++) if (b[k] != 0xFF) return false;
    }
    return true;
}
static bool reads_back(const three_t *t, int s, const three_copy_t *r) { three_copy_t c; uint32_t sum; return look(t, s, &c, &sum) > 0 && equal(&c, r); }

// Makes a sector hold this copy. If that does not work, what is there is made worthless for good: half a copy, or one that cannot be read now, must not count one day.
// The first word goes first and alone: from then on an older version sees a sector that no longer counts, wherever the power fails.
// A sector that does not even answer is left alone: nobody could say afterwards what has become of it.
static bool put(three_t *t, int s, const three_copy_t *r, int tries)
{
    uint8_t b[RECORD];
    bool ok = false;
    if (t->f.read(s, 0, b, sizeof b) && t->f.read(s, 0, b, sizeof b)) return false;
    memset(b, 0, sizeof b);
    wr32(b, PAST);
    wr32(b + 4, MAGIC);
    wr32(b + 8, r->gen);
    wr16(b + 12, THREE_LEN);
    memcpy(b + HEAD, r->content, THREE_LEN);
    wr32(b + HEAD + THREE_LEN, crc32_update(0, b, HEAD + THREE_LEN));
    while (!ok && tries--)
        ok = !t->f.erase(s) && blank(t, s) && !t->f.write(s, 0, b, 4) && !t->f.write(s, 4, b + 4, sizeof b - 4) && reads_back(t, s, r) && reads_back(t, s, r);
    if (!ok) {
        memset(b + 4, 0, sizeof b - 4);
        t->f.write(s, 0, b, 4);
        t->f.write(s, 4, b + 4, sizeof b - 4);
        read_sector(t, s);                                   // if it takes nothing at all, the old copy is still there, and still counts
    } else t->copy[s] = *r;
    if (t->witness && s == t->old->witness) t->witness = !ok && witness_there(t);
    return ok;
}

// Which sector is needed least? One without a good copy first, then the oldest. -1 = none can be spared. Not one of `but` (a bit for each), nor one that holds r (NULL = any)
static int spare(const three_t *t, unsigned but, const three_copy_t *r, bool regardless)
{
    int best = -1;
    for (int s = 0; s < 3; s++)
        if (!(but >> s & 1) && !(r && equal(&t->copy[s], r)) && (regardless || !needed(t, s)) && (best < 0 || t->copy[s].gen < t->copy[best].gen)) best = s;
    return best;
}

// Writes the record into one sector after the other, until two hold it and the third one is good, too. true: at least two hold it
static bool spread(three_t *t, const three_copy_t *r, bool regardless)
{
    for (unsigned tried = 0;;) {
        int holding = 0;
        for (int s = 0; s < 3; s++) holding += equal(&t->copy[s], r);
        const int s = spare(t, tried, r, regardless);
        if (s < 0 || (holding > 1 && t->copy[s].gen)) return holding > 1;
        tried |= 1u << s;
        put(t, s, r, 2);
    }
}

bool three_put_right(three_t *t)
{
    const three_copy_t r = t->now;
    if (r.gen) spread(t, &r, false);
    three_read(t);
    return three_right(t);
}

bool three_save(three_t *t, const uint8_t content[THREE_LEN])
{
    if (t->witness) three_put_right(t);                      // that goes over the witness. If it is still there afterwards, it would speak against what is saved now
    three_copy_t r = t->now;
    if (memcmp(r.content, content, THREE_LEN)) { memcpy(r.content, content, THREE_LEN); r.gen++; }
    const bool ok = t->now.gen && r.gen && !t->witness && spread(t, &r, false);
    three_read(t);
    return ok && equal(&t->now, &r);
}

bool three_prove(three_t *t)
{
    const three_copy_t r = t->now;
    const int s = !r.gen ? -1 : t->witness ? t->old->spare : spare(t, 0, NULL, false);
    const bool ok = s >= 0 && put(t, s, &r, 1) && put(t, s, &r, 1);              // each time the sector has to be blank in between, so the second time shows that also this copy goes
    three_read(t);
    return ok && equal(&t->now, &r);
}

bool three_start_over(three_t *t, const uint8_t content[THREE_LEN], uint32_t above)
{
    three_copy_t r = { .gen = above };
    uint8_t b[4], c[4];
    for (int s = 0; s < 3; s++) if (t->copy[s].gen > r.gen) r.gen = t->copy[s].gen;
    r.gen += r.gen < UINT32_MAX - FAR ? FAR : 1;
    memcpy(r.content, content, THREE_LEN);
    // The place of the witness goes first, as with every saving. If that takes nothing at all, the values of the note might come back one day
    const int w = t->old ? t->old->witness : 0;
    const bool gone = !t->old || put(t, w, &r, 2) || (!t->f.read(w, 0, b, 4) && !t->f.read(w, 0, c, 4) && rd32(b) == PAST && rd32(c) == PAST);
    const bool ok = r.gen && gone && spread(t, &r, true);
    three_read(t);
    return ok && equal(&t->now, &r);
}
