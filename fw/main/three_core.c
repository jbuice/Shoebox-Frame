// SPDX-License-Identifier: MIT
#include "three_core.h"
#include "proto_core.h"
#include <string.h>

// "PAST": versions 1.2 and 1.3 take a sector that begins with it for one that no longer counts. "PPS1"
enum { PAST = 0x54534150, MAGIC = 0x31535050, HEAD = 16, RECORD = HEAD + THREE_LEN + 4 };
enum { TAIL = THREE_SECTOR - 256 };   // the last page of a sector never belongs to a record: see takes
#define LOOKS 5                       // readings at most, until one proves itself or two in a row say the same
#define MOST  (1u << 24)              // no flash takes so many savings. A damaged copy that says more says nothing, or generations might come to their end
#define OLD   3                       // stands for the record in the note, where 0 to 2 are the copies
static const three_copy_t NONE;

static bool equal(const three_copy_t *a, const three_copy_t *b) { return a->gen == b->gen && !memcmp(a->content, b->content, THREE_LEN); }
static bool related(const three_copy_t *a, const three_copy_t *b) { return a->gen && b->gen && !memcmp(a->content + THREE_MARK, b->content + THREE_MARK, 8); }

// ---- reading ----

// One reading of a sector: 1 = a good copy, 0 = none, -1 = the flash does not answer. *sum stands for what it has delivered. c->gen is what t->claims is about, whether it is good or not
static int look(const three_t *t, int s, three_copy_t *c, uint32_t *sum)
{
    uint8_t b[RECORD];
    c->gen = THREE_MAYBE;
    if (t->f.read(s, 0, b, sizeof b)) return -1;
    const uint32_t end = HEAD + rd16(b + 12);                // the checksum comes there
    *sum = crc32_update(0, b, sizeof b);
    if (rd32(b) != PAST) return 0;
    if (!(rd32(b + 4) & MAGIC)) c->gen = THREE_NEVER;        // all cells say 0 where the second word of a copy has a 1: it has been put aside, see devalue
    if (rd32(b + 4) != MAGIC || !rd32(b + 8)) return 0;
    c->gen = rd32(b + 8);
    if (end < HEAD + THREE_LEN || end > TAIL - 4) return 0;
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
        if (r > 0) { t->copy[s] = c; t->claims[s] = c.gen; return; }
        if (c.gen > MOST) maybe = true; else if (c.gen > top) top = c.gen;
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

// Good, and it did not begin with another note than that of an older version which the running program has
static bool counts(const three_t *t, int s)
{
    const uint32_t begins = rd32(t->copy[s].content + THREE_MARK);
    return t->copy[s].gen && (!t->old || begins == rd32(t->old->content + THREE_MARK) || begins == THREE_ANY);
}
static bool is_first(const three_t *t, int s) { return t->old && t->copy[s].gen && !memcmp(t->copy[s].content, t->old->content, THREE_LEN); }
// Which one is in force if there were nothing in the sector `without` (-1: as it is)? A copy, OLD, or -1 = nobody knows
static int in_force(const three_t *t, int without)
{
    int top = -1;
    bool first = false;
    for (int s = 0; s < 3; s++) {
        if (s == without || !counts(t, s)) continue;
        first |= is_first(t, s);
        for (int o = 0; o < 3; o++)
            if (o != s && o != without && counts(t, o) && related(&t->copy[s], &t->copy[o]) && (top < 0 || t->copy[s].gen > t->copy[top].gen)) top = s;
    }
    if (t->old && (top < 0 || t->trial)) return t->witness && without != t->old->witness && (first || t->trial) ? OLD : -1;
    for (int s = 0; top >= 0 && s < 3; s++)
        if (s != without && related(&t->copy[s], &t->copy[top]) && t->copy[s].gen == t->copy[top].gen && !equal(&t->copy[s], &t->copy[top])) return -1;
    return top;
}
static bool same(const three_t *t, int a, int b)
{
    if (a < 0 || b < 0) return false;
    if (a == OLD || b == OLD) return !memcmp(a == OLD ? t->old->content : t->copy[a].content, b == OLD ? t->old->content : t->copy[b].content, THREE_LEN);
    return equal(&t->copy[a], &t->copy[b]);
}
static bool needed(const three_t *t, int s) { return !same(t, in_force(t, -1), in_force(t, s)); }
static uint32_t highest(const three_t *t, uint32_t g) { for (int s = 0; s < 3; s++) if (t->claims[s] != THREE_MAYBE && t->claims[s] > g) g = t->claims[s]; return g; }
static bool is_witness(const three_t *t, int s) { return t->witness && s == t->old->witness; }
// The places that do not hold this record, or an older one of it, and could (a bit for each)
static unsigned odd(const three_t *t) { unsigned m = 0; for (int s = 0; s < 3; s++) m |= (unsigned)(!related(&t->copy[s], &t->now) && !(is_witness(t, s) && needed(t, s))) << s; return m; }
int three_odd(const three_t *t) { const unsigned m = odd(t); return m & (m - 1) ? 0 : m == 4 ? 3 : (int)m; }
static int holding(const three_t *t, const three_copy_t *r) { int n = 0; for (int s = 0; s < 3; s++) n += equal(&t->copy[s], r); return n; }

bool three_safe(const three_t *t, bool tried)
{
    const int k = in_force(t, -1);
    if (!t->now.gen) return false;
    for (int s = 0; s < 3; s++) {
        const int then = in_force(t, s);                     // if this one is lost
        const uint32_t c = t->claims[s];                     // and if that is a copy, and comes to light:
        if (then >= 0 && !same(t, k, then)) return false;
        if (t->copy[s].gen || is_witness(t, s) || c == THREE_NEVER || c == t->now.gen) continue;   // (that generation is this record: two different ones never have the same)
        if (c > t->now.gen && !(tried && c == THREE_MAYBE)) return false;                          // it is newer
        if (k != OLD && holding(t, &t->now) < 2) return false;                                     // or older, and there is a second older one
    }
    return true;
}

bool three_right(const three_t *t) { return t->now.gen && holding(t, &t->now) == 3; }

bool three_read(three_t *t)
{
    for (int s = 0; s < 3; s++) read_sector(t, s);
    t->witness = witness_there(t);
    const int k = in_force(t, -1);
    t->now = k < 0 || k == OLD ? NONE : t->copy[k];
    if (k == OLD) {
        // Its generation is that of the first copy, or that which it will get
        memcpy(t->now.content, t->old->content, THREE_LEN);
        for (int s = 0; s < 3; s++) if (is_first(t, s) && t->copy[s].gen > t->now.gen) t->now.gen = t->copy[s].gen;
        if (!t->now.gen) t->now.gen = highest(t, 0) + 1;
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

// Before a copy that is needed is erased, the places of all good copies (except `but`, a bit for each) show that they take something. If they do not it is not one broken sector, it is the supply
// or the whole flash, and the copy would be lost for nothing. What they take is one more bit at each end of a word in their last page, which never belongs to a record. The copy is in the first
// page. So whatever becomes of this word when the power fails, it does not touch the copy, and it means nothing to anybody. A word that is used up is followed by the next one, enough for a
// thousand times, and erasing makes them all blank again. (After a thousand times without that nothing can be asked any more, and it has to be tried)
static bool takes(const three_t *t, unsigned but)
{
    for (int s = 0; s < 3; s++) {
        uint8_t b[4] = { 0 }, c[4];
        uint32_t at = TAIL;
        if (!t->copy[s].gen || but >> s & 1) continue;
        for (; at < THREE_SECTOR; at += 4) { if (t->f.read(s, at, b, 4)) return false; if (rd32(b)) break; }
        const uint32_t next = rd32(b) & rd32(b) << 1 & rd32(b) >> 1;        // (never a 1 where there is a 0: after a wrong reading the ones may have a hole)
        wr32(b, next);
        if (at < THREE_SECTOR && (t->f.write(s, at, b, 4) || t->f.read(s, at, c, 4) || rd32(c) != next)) return false;
    }
    return true;
}

// What is there must never count again, whatever it is: a copy that is only half there, or cannot be read now, or the witness. The first word goes first and alone: from then on an older
// version sees a sector that no longer counts, wherever the power fails. And behind it there are zeros, where a copy has ones
static void devalue(three_t *t, int s)
{
    uint8_t b[RECORD] = { 0 };
    wr32(b, PAST);
    t->f.write(s, 0, b, 4);
    t->f.write(s, 4, b + 4, sizeof b - 4);
    read_sector(t, s);                                       // if it takes nothing at all, the old copy is still there, and still counts
}
// Makes a sector hold this copy. Also one that does not answer just now: it is not needed, and it may hold a newer copy that nobody has been told of
static bool put(three_t *t, int s, const three_copy_t *r, int tries)
{
    const three_copy_t was = t->copy[s];
    const bool was_needed = needed(t, s), was_witness = is_witness(t, s);
    uint8_t b[RECORD] = { 0 };
    bool ok = false;
    wr32(b, PAST);
    wr32(b + 4, MAGIC);
    wr32(b + 8, r->gen);
    wr16(b + 12, THREE_LEN);
    memcpy(b + HEAD, r->content, THREE_LEN);
    wr32(b + HEAD + THREE_LEN, crc32_update(0, b, HEAD + THREE_LEN));
    while (!ok && tries--)
        ok = !t->f.erase(s) && blank(t, s) && !t->f.write(s, 0, b, 4) && !t->f.write(s, 4, b + 4, sizeof b - 4) && reads_back(t, s, r) && reads_back(t, s, r);
    if (ok) { t->copy[s] = *r; t->claims[s] = r->gen; } else read_sector(t, s);
    if (was_witness) t->witness = !ok && witness_there(t);
    // A good copy that is still there as it was, for nothing at all has happened, stays: it counted before, and it can stand in for one of the others. So does the witness while it is needed
    if (!ok && !(was.gen ? equal(&t->copy[s], &was) : was_needed && is_witness(t, s))) { devalue(t, s); if (was_witness) t->witness = witness_there(t); }
    return ok;
}

// Which sector is needed least? One without a good copy first, then the oldest. -1 = none can be spared. Not one of `but` (a bit for each)
static int spare(const three_t *t, unsigned but, bool regardless)
{
    int best = -1;
    for (int s = 0; s < 3; s++) if (!(but >> s & 1) && (regardless || !needed(t, s)) && (best < 0 || t->copy[s].gen < t->copy[best].gen)) best = s;
    return best;
}

// Writes the record into one sector after the other, except `tried` (a bit for each), until all three hold it. true: at least two do. (Not only two of them: then the third one would have an
// older record, and if one of the two did not answer some day, nobody could say whether it has that older one as well)
// regardless: if there is no other way also over copies that are needed, the older one first, as long as two places are left for the new one. Once such a copy is erased, there is nothing to
// lose by trying again
static bool spread(three_t *t, const three_copy_t *r, unsigned tried, bool regardless)
{
    for (;;) {
        unsigned but = tried, places = 0;
        const int n = holding(t, r);
        for (int s = 0; s < 3; s++) { if (equal(&t->copy[s], r)) but |= 1u << s; places += equal(&t->copy[s], r) || !(tried >> s & 1); }
        int s = spare(t, but, false);
        if (s < 0 && regardless && n < 2 && places > 1 && (!t->now.gen || takes(t, tried))) s = spare(t, but, true);
        if (s < 0) return n > 1;
        tried |= 1u << s;
        put(t, s, r, needed(t, s) ? 8 : 2);
    }
}

bool three_put_right(three_t *t, bool regardless)
{
    three_copy_t r = t->now;
    if (r.gen) spread(t, &r, 0, false);
    // A saving was cut off, and the place that has the new copy, damaged, takes nothing: only a generation above that one ends the doubt. Or such a place has an older one, damaged, and there is
    // another older one. Or there is one first copy, and no place for the second one but the witness: the next version has another note, and would not find two
    if (regardless && r.gen && (in_force(t, -1) == OLD || !three_safe(t, true))) {
        const uint32_t top = highest(t, r.gen);
        if (top > r.gen) r.gen = top + 1;
        spread(t, &r, odd(t), true);
    }
    three_read(t);
    return three_right(t);
}

bool three_save(three_t *t, const uint8_t content[THREE_LEN], bool regardless)
{
    const three_copy_t was = t->now;
    const unsigned known = odd(t);                           // before this saving
    // Nothing is written next to something that is not what it was taken for. Then everything is put right. So what is new is never given to a place that does not even take what is in force,
    // and nothing newer can be hidden there
    if (!three_read(t) || !equal(&t->now, &was)) return false;
    if (!three_right(t)) three_put_right(t, false);
    three_copy_t r = t->now;
    const unsigned dead = odd(t);
    // Two different contents never have the same generation, also if one of them was asked for when the power failed, and is now where nobody can read it
    if (memcmp(r.content, content, THREE_LEN)) { memcpy(r.content, content, THREE_LEN); r.gen = highest(t, r.gen) + (dead ? 2 : 1); }
    // A place that turns out to be bad only now ends it: it may be the beginning of something that gets worse, or passes, and the two others are all there is. The next time it is known
    const bool ok = t->now.gen && r.gen >= t->now.gen && (!dead || (regardless && !(dead & ~known))) && spread(t, &r, dead, dead != 0);
    three_read(t);
    return ok && equal(&t->now, &r);
}

bool three_prove(three_t *t)
{
    const three_copy_t r = t->now;
    unsigned tried = 0;
    bool ok = false;
    // Each time the sector has to be blank in between, so the second time shows that also this copy goes. After an older format only the spare one is free: that version may need the two others
    for (int s; r.gen && !ok && (s = !t->old ? spare(t, tried, false) : tried ? -1 : t->old->spare) >= 0; tried |= 1u << s) {
        const bool had_one = related(&t->copy[s], &r);
        ok = put(t, s, &r, 1) && put(t, s, &r, 1);
        t->lost_one |= !ok && had_one;
    }
    // Or one place had no copy and takes none, and the two others are needed. Only a sector that is broken looks like that when an update comes, and the update may be what helps this frame.
    // Then these two have to take a little, and to be read well several times
    const int looks = ok ? 1 : r.gen && !t->old && !t->lost_one && takes(t, tried) ? 4 : 0;
    int well = 0;
    for (int i = 0; i < looks; i++) well += three_read(t) && equal(&t->now, &r);
    three_read(t);
    return looks && well == looks && equal(&t->now, &r);
}

bool three_start_over(three_t *t, const uint8_t content[THREE_LEN])
{
    three_copy_t r = { .gen = highest(t, 0) + 1 };
    uint8_t *const times = r.content + THREE_MARK + 4;
    unsigned dumb = 0;
    memcpy(r.content, content, THREE_LEN);
    for (int s = 0; s < 3; s++) {
        uint8_t b[RECORD];
        if (t->f.read(s, 0, b, sizeof b) && t->f.read(s, 0, b, sizeof b)) dumb |= 1u << s;
        else if (!rd32(times) || !memcmp(b + HEAD + THREE_MARK, r.content + THREE_MARK, 8)) { wr32(times, rd32(times) + 1); s = -1; dumb = 0; }      // and all of them once more
    }
    // Two have to answer now, or all this would only destroy what may come back
    const bool ok = !(dumb & (dumb - 1)) && spread(t, &r, dumb, true);
    three_read(t);
    return ok && equal(&t->now, &r);
}
