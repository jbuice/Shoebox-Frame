// SPDX-License-Identifier: MIT
#include "three_core.h"
#include "proto_core.h"
#include <string.h>

// "PAST": versions 1.2 and 1.3 take a sector that begins with it for one that no longer counts. "PPS1" is a record of 1.4, "PPS2" an entry
enum { PAST = 0x54534150, OLD = 0x31535050, NEW = 0x32535050, OLD_HEAD = 16, HEAD = 32, ENTRY = HEAD + THREE_LEN + 4, SEAL = THREE_PAGE - 4, END = 236 };
enum { TEST = THREE_SECTOR / THREE_PAGE - 1, TEXT = THREE_PAGE - 16 };                        // the last page, and a text in it: see reads
// LOW: so few free pages or fewer, and a place is renewed. LOW_TWO: the same with only two places in order. KEEP: a saving leaves so many on two places. STARTS_BAD: for so many starts in a row
// nothing is done to a place that shows nothing good
#ifdef THREE_LOW                                  // (the smallest version that still does everything, see THREE_PAGES)
enum { LOW = THREE_LOW, LOW_TWO = THREE_LOW_TWO, KEEP = THREE_KEEP, STARTS_BAD = 1 };
#elif THREE_PAGES > 11
enum { LOW = 5, LOW_TWO = 4, KEEP = 3, STARTS_BAD = 3 };
#else
enum { LOW = 4, LOW_TWO = 3, KEEP = 1, STARTS_BAD = 3 };
#endif
enum { STARTS_SOME = 8, STARTS_LONG = 64 };       // ... and after so many of them less is enough for a proof, see answers
#define LOOKS 7                                   // readings of a page at most, until two in a row say the same
#define FEW   64                                  // a page of zeros may have so many ones, and one that is as good as blank so many zeros: a cell that sticks, or some, must not cost the place
#define FOR_ALL(p) for (int p = 0; p < 3; p++)

static int ones(const uint8_t *b, uint32_t n) { int k = 0; for (; n > 3; n -= 4, b += 4) k += __builtin_popcount(rd32(b)); while (n--) k += __builtin_popcount(*b++); return k; }
static bool blank(const uint8_t *b, uint32_t n) { while (n--) if (*b++ != 0xFF) return false; return true; }
static bool same(const three_entry_t *a, const three_entry_t *b) { return a->gen == b->gen && !memcmp(a, b, sizeof *a); }
static uint32_t origin(const three_entry_t *e) { return crc32_update(0, e->content + THREE_MARK, 8); }
static uint32_t sum_of(const three_entry_t *e) { return crc32_update(0, e->content, THREE_LEN); }
static bool same_content(const three_entry_t *a, const three_entry_t *b) { return !memcmp(a->content, b->content, THREE_LEN); }
_Static_assert(sizeof(three_entry_t) == 20 + THREE_LEN, "no padding, for same()");
// Whatever an entry says, its first 32 bytes alone have more zeros than FEW: in what is always the same, and in numbers up to 4. And a record of 1.4 as well
#define ZERO_BITS(v, n) ((n) - __builtin_popcount(v))
_Static_assert(ZERO_BITS(PAST, 32) + ZERO_BITS(NEW, 32) + ZERO_BITS(THREE_LEN, 16) + ZERO_BITS(3, 8) + 4 * 6 + 8 > FEW && ZERO_BITS(PAST, 32) + ZERO_BITS(OLD, 32) + ZERO_BITS(THREE_LEN, 32) > FEW, "an entry never looks blank");

// ---- reading ----

// One reading of a page: as a whole, or in two pieces, the first one so long. So something that is wrong at the beginning, in the middle or at the end of every reading is never at the same place both times
static bool fetch_in(const three_t *t, int p, int i, uint32_t piece, uint8_t b[THREE_PAGE])
{
    const uint32_t at = (uint32_t)i * THREE_PAGE, n = piece ? piece : THREE_PAGE;
    memset(b, piece ? 0x5A : 0xA5, THREE_PAGE);                      // whoever says yes and brings nothing must not find in here what is expected
    return !t->f.read(p, at, b, n) && (!piece || !t->f.read(p, at + n, b + n, THREE_PAGE - n));
}
static bool fetch(const three_t *t, int p, int i, bool pieces, uint8_t b[THREE_PAGE]) { return fetch_in(t, p, i, pieces ? 100 : 0, b); }
static bool twice(const three_t *t, int p, int i, uint8_t b[THREE_PAGE]) { uint8_t c[THREE_PAGE]; return fetch(t, p, i, false, b) && fetch(t, p, i, true, c) && !memcmp(b, c, sizeof c); }

typedef struct { enum { NONSENSE, BLANK, FAINT, ZEROS, GOOD } is; bool sealed, firm, old; uint8_t sole; uint32_t gen, given[3], from, sum; } page_t;        // sealed: of nonsense, whether a seal was even begun

// What the bytes of a page say. seal: its last word, with a zero where both readings had one
static page_t understand(const uint8_t b[THREE_PAGE], uint32_t seal, bool first, three_entry_t *e)
{
    uint8_t s[4];
    wr32(s, seal);
    const int left = ones(s, 4);
    page_t g = { .is = NONSENSE, .sealed = left < 32, .firm = !left, .old = first && rd32(b + 4) == OLD };
    const uint32_t head = g.old ? OLD_HEAD : HEAD, end = head + rd16(b + 12);
    if (left == 32 && blank(b, SEAL)) g.is = BLANK;
    else if (left + ones(b, SEAL) <= FEW) g.is = ZEROS;
    if (rd32(b) != PAST || (!g.old && rd32(b + 4) != NEW) || end < head + THREE_LEN || end > END || rd32(b + end) != crc32_update(0, b, end) || !rd32(b + 8) || (!g.old && b[14] > 3)) return g;
    *e = (three_entry_t){ .gen = rd32(b + 8), .sole = g.old ? 0 : b[14] };
    FOR_ALL(p) if (!g.old) { e->given[p] = rd32(b + 16 + 4 * p); e->tries[p] = b[28 + p]; }
    memcpy(e->content, b + head, THREE_LEN);
    g.is = GOOD;
    g.sealed = left <= 8;
    if (g.old) g.sealed = g.firm = true;           // it was one piece: all of it, or nothing
    g.gen = e->gen; g.sole = e->sole; g.from = origin(e); g.sum = sum_of(e);
    memcpy(g.given, e->given, sizeof g.given);
    return g;
}

static void text_of(int p, uint8_t b[16]) { memcpy(b, "This is place 1.", 16); b[14] = (uint8_t)('1' + p); }
// Is the last page as this program leaves it: blank, and the text at its end? There may be zeros from its beginning on, see gives_way; and some chips begin an erase like that. 2: yes. 1: only the text is not there yet, and could be
static int as_left(int p, const uint8_t b[THREE_PAGE])
{
    uint8_t text[16];
    int n = 0, is = 2;
    text_of(p, text);
    while (n < TEXT && !b[n]) n++;
    if (!blank(b + n, (uint32_t)(TEXT - n))) return 0;
    for (n = 0; n < 16; n++) { if (text[n] & ~b[TEXT + n]) return 0; if (b[TEXT + n] != text[n]) is = 1; }
    return is;
}
// It begins like an entry and is blank where every entry is, but for some wrong bits. Whatever else a page may have in it is far away from that: of the first 64 bits zeros have 22 wrong ones, and nonsense about half of them
static bool like_one(const uint8_t b[THREE_PAGE])
{
    const uint32_t kind = rd32(b + 4);
    const int new = __builtin_popcount(kind ^ NEW), old = __builtin_popcount(kind ^ OLD);
    return __builtin_popcount(rd32(b) ^ PAST) + (new < old ? new : old) <= 16 && ones(b + ENTRY, SEAL - ENTRY) >= 6 * (SEAL - ENTRY);
}
// Is it only the reading that fails, now and then? Each cell is asked 16 times. One that an erase or a write that was cut off has left undecided says about as often this as that, and such a write leaves some in one page.
// But where cells in many pages say something else only a few times, nothing is wrong with them
static bool wavers(const three_t *t, int p)
{
    static uint32_t n[4][THREE_PAGE / 4];         // of each cell: how often it was 1, modulo 16. A row for each bit of this number
    int pages = 0;
    for (int i = 0; i <= TEST && pages < 4; i++) {
        int often = 0, seldom = 0;
        if (i >= THREE_PAGES && i != TEST) continue;
        memset(n, 0, sizeof n);
        for (uint32_t k = 0; k < 16; k++) {
            uint8_t b[THREE_PAGE];
            if (!fetch_in(t, p, i, k & 1 ? 4 + 16 * k : 0, b)) return true;
            for (int o = 0; o < THREE_PAGE / 4; o++) for (uint32_t j = 0, c = rd32(b + 4 * o); j < 4; j++) { const uint32_t both = n[j][o] & c; n[j][o] ^= c; c = both; }
        }
        for (int o = 0; o < THREE_PAGE / 4; o++) {
            const uint32_t half = n[3][o] ^ n[2][o];                 // 4 to 11 times
            often += __builtin_popcount(half);
            seldom += __builtin_popcount((n[0][o] | n[1][o] | n[2][o] | n[3][o]) & ~half);
        }
        pages += 8 * seldom > often;
    }
    return pages == 4;
}

static void look(three_t *t, int p)
{
    three_view_t *const v = &t->v[p];
    page_t g[THREE_PAGES];
    uint32_t sum[TEST + 1], seal[TEST + 1], sure[TEST + 1];
    // A bit for each page. open: not known yet; had: read the last time; no: the flash did not answer once; known: its seal was the same two times in a row, `sure`. And once, in whatever reading,
    // it was some: not blank; much: more than a few cells away from that; full: more than a few cells away from zeros; entry: whole; good: an entry with its seal
    uint32_t open = (1u << TEST) | ((1u << THREE_PAGES) - 1), had = 0, no = 0, known = 0, some = 0, much = 0, full = 0, entry = 0, good = 0;
    int word = -1, last = -1;
    bool differs = false;                                            // it has said something else than the time before
    memset(v, 0, sizeof *v);
    memset(g, 0, sizeof g);
    t->text[p] = t->holds[p] = false;
    // All of it in one way, then all of it in the other one, and so on, until two readings in a row say the same of a page
    for (int k = 0; k < LOOKS && open; k++) for (int i = 0; i <= TEST; i++) {
        const uint32_t bit = 1u << i;
        uint8_t b[THREE_PAGE];
        if (!(open & bit)) continue;
        if (!fetch(t, p, i, k & 1, b)) { had &= ~bit; no |= bit; continue; }
        const uint32_t s = crc32_update(0, b, SEAL), x = rd32(b + SEAL);
        const bool before = had & bit, agree = before && s == sum[i];
        if (ones(b, sizeof b) > FEW) full |= bit;
        if (before && x == seal[i]) { known |= bit; sure[i] = x; }
        differs |= before && (!agree || x != seal[i]);
        if (i == TEST && agree && x == seal[i]) t->text[p] = k == 1 && as_left(p, b) == 2;        // (at once: else the other pages may have been read while nothing arrived, and only this one after that)
        else if (i != TEST && !blank(b, sizeof b)) {
            three_entry_t e;
            const page_t q = understand(b, agree ? x | seal[i] : x, !i, &e);
            const bool ours = q.is == GOOD && (!t->old || rd32(e.content + THREE_MARK) == rd32(t->old->content + THREE_MARK) || rd32(e.content + THREE_MARK) == THREE_ANY);
            some |= bit;
            t->holds[p] |= q.is == GOOD || like_one(b);
            if (ones(b, sizeof b) < 8 * THREE_PAGE - FEW) much |= bit;
            if (q.is == GOOD) entry |= bit;
            if (ours && q.sealed) good |= bit;
            if (agree) g[i] = q.is != GOOD || ours ? q : (page_t){ .is = NONSENSE };       // from another note than that of an older format: it does not count, see three_old_t
            if (agree && q.is == GOOD && e.gen > v->top) v->top = e.gen;
            if (agree && ours && q.sealed && i > word) { word = i; v->w = e; }
            if (agree && ours && i > last) { last = i; v->end = e; }
        } else if (agree && i != TEST) g[i].is = BLANK;
        if (agree && (i != TEST || x == seal[i])) open &= ~bit;
        sum[i] = s; seal[i] = x; had |= bit;
    }
    // Hands off a place that only reads badly: nothing is written there now, and nothing is erased. (Never one without anything like an entry: that is what an erase of ours has left, there were zeros before)
    t->flaky[p] = differs && t->holds[p] && !(open & no) && wavers(t, p);
    if (t->flaky[p]) t->dull[p] = true;
    if (open & no) {                                                 // it does not answer: so nothing that it may have shown counts
        *v = (three_view_t){ .silent = true, .top = v->top };
        return;
    }
    int end = 0;                                                     // the page behind the last one that counts
    bool firm = false, hole = false, torn = false;                   // torn: a gap, and nothing sealed behind it
    for (int i = 0; i < THREE_PAGES; i++) {
        page_t *const q = &g[i];
        uint8_t s[4];
        // Something was there a moment ago: then it is not blank now, but its reading has begun to fail, or a power cut has left cells between 0 and 1. A checksum does not come out right by chance:
        // so if there was an entry, it is lost, whatever the last two readings say
        const uint16_t bit = (uint16_t)(1u << i);
        if (q->is == BLANK && some & bit) q->is = NONSENSE;
        // Some wrong bits, or what a write that was cut off right at its beginning has left: no entry is as empty as that. It is as good as blank, only nothing can be written there
        if (some & ~much & bit) q->is = FAINT;
        // Nothing but zeros each time, and only not the same few cells beside them: an erase had begun there. That must not come to light one day when the place is in use again
        if (~full & bit) q->is = ZEROS;
        if (!(entry & bit)) v->passed |= bit;
        if (q->is == FAINT) continue;
        if (q->is == BLANK) { v->blank |= bit; hole = true; continue; }
        if (hole) v->gap = torn = true;
        hole = false;
        end = i + 1;
        v->at = (uint8_t)i;
        v->ends = q->is == GOOD;
        if (q->is == ZEROS) v->spoilt = true;
        // An entry gets its seal only after it was read back whole. So nonsense with a blank seal never was one, and nonsense with anything else there may have been. (Cells that a power cut has
        // left between 0 and 1 may read differently each time, for good. So a page like that is damaged, and the place answers all the same)
        else if (q->is == NONSENSE) {
            wr32(s, sure[i]);
            v->bad++;
            v->lost |= good & bit || (open & bit ? !(known & bit) || ones(s, 4) < 32 : q->sealed);
        }
        else {
            // The owner has started over between these two, and the numbers began anew. So none of what was said before that can be laid beside those of now: when what, and who, was given up
            if (q->sealed && v->good && q->from != v->from) { v->given = v->proof = 0; memset(v->since, 0, sizeof v->since); }
            v->good = true;
            if (q->sealed || !v->word) v->from = q->from;                    // the mark of its word: a copy that never got its seal does not make what is from before the owner started over ours again
            if (!i) { v->first = q->gen; v->old = q->old; }
            if ((q->sealed || !i || q->given[p] != q->gen) && q->given[p] > v->given) v->given = q->given[p];
            FOR_ALL(o) if ((q->sealed || q->given[o] != q->gen) && q->given[o] > v->since[o]) v->since[o] = q->given[o];             // (what an entry that was never sealed announces itself did not happen)
            if (q->sealed && q->gen > v->proof) { v->proof = q->gen; v->proven = q->from; }
            if (q->sealed) { firm = q->firm; v->word = true; v->lost = torn = false; v->laters = 0; }           // whatever is missing or damaged before it was older
            else { v->later[v->laters].gen = q->gen; v->later[v->laters].sum = q->sum; v->later[v->laters++].sole = q->sole; }
        }
    }
    v->blank &= (uint16_t)~((1u << end) - 1);
    v->free = (uint8_t)__builtin_popcount(v->blank);
    v->clean = v->word && word == end - 1 && firm;
    if (torn) { v->lost = true; v->ends = false; }                   // pages are filled in order: something is missing here, and nobody knows what it was
    if (v->spoilt) {                                                 // it was about to be erased: nothing in it counts
        const three_view_t was = *v;
        *v = (three_view_t){ .spoilt = true, .lost = true, .bad = THREE_PAGES, .top = was.top, .proof = was.proof, .proven = was.proven };
    }
}

// From here to three_save these are the rules of fw/test/model/rules.h, function by function and with the same names, so that one can be laid beside the other. What is new here: real bytes,
// marks, records of version 1.4, the trial.

// ---- which entry is in force? ----

static bool is_clean(const three_t *t, int p) { return t->v[p].clean && !t->v[p].alien && same(&t->v[p].w, &t->now); }
static bool shows(const three_t *t, int p) { return t->v[p].word && !t->v[p].alien && same(&t->v[p].w, &t->now); }

// The memory knows that nothing later than this has ever been told: it has that number or a higher one, or the very same settings under a lower one. (Only with the same mark: what is from before the owner started
// over can have the higher number, if its place did not answer then.) And that nothing else is in force without having been told: as long as nobody has seen how the sealing of other settings ended, only those will do
static bool remembered(const three_t *t, const three_entry_t *e)
{
    const three_kept_t *const k = t->kept;
    return k->least && origin(e) == k->from && (e->gen >= k->least || sum_of(e) == k->sum) && (k->sealing <= k->least || e->gen >= k->sealing);
}
// What the pages alone say about w, the word of one place: nobody knows whether it is in force; it is, but it is not settled; it is settled. two: a place with the mark that counts, or -1
static int state_of(const three_t *t, const three_entry_t *w, const bool live[3], const uint32_t since[3], int two)
{
    const three_view_t *const v = t->v;
    const uint32_t sum = sum_of(w);
    bool may[3], alone[3] = { false }, sole_clean = false, sole_shows = false, gone = false;         // gone: something newer than w was sealed, and it is not there any more
    int clean = 0, newer = 0;
    FOR_ALL(p) {
        const bool it = live[p] && same(&v[p].w, w);
        gone |= v[p].proof > w->gen && (two < 0 || v[p].proven == v[two].from);            // something newer was sealed here, though the place does not count any more
        gone |= v[p].first && v[p].given > w->gen && v[p].given != v[p].first && !v[p].alien;             // given up by an entry later than w, and begun anew since: not before that was settled
        clean += it && v[p].clean;
        if (w->sole == p + 1) { sole_shows = it; sole_clean = it && v[p].clean; }
        // It may know something newer: it does not answer, has lost something, was given up after w, or has no word and does not show by itself since when it has been begun anew
        const bool dated = v[p].good && v[p].first && (v[p].first <= w->gen || (v[p].given && v[p].given == w->given[p]));
        newer += may[p] = v[p].silent || v[p].lost || (v[p].word && !live[p] && since[p] > w->gen) || (!v[p].word && !dated);
        // ... and that alone may have been enough. (With the same content it makes no difference whether it was)
        for (int i = 0; i < v[p].laters && !v[p].alien; i++) if (v[p].later[i].gen > w->gen && v[p].later[i].sole && v[p].later[i].sum != sum) alone[v[p].later[i].sole - 1] = true;
    }
    const int O = w->sole - 1;
    if (gone) return THREE_NOBODY;
    if (clean >= 2 || sole_clean) return THREE_SETTLED;
    if (O >= 0 && sole_shows && !v[O].lost && v[O].free) return THREE_OPEN;                // nothing can have been settled since without this place
    return (O < 0 || sole_shows) && newer <= 1 && !(may[0] && alone[0]) && !(may[1] && alone[1]) && !(may[2] && alone[2]) ? THREE_OPEN : THREE_NOBODY;
}
static void weigh(three_t *t)
{
    three_view_t *const v = t->v;
    uint32_t since[3] = { 0 };
    bool live[3], mixed = false;
    int two = -1, hi = -1, clean = 0, best = -1;
    t->known = THREE_NOBODY;
    t->recalled = false;
    memset(&t->now, 0, sizeof t->now);
    // Words with different marks: two places that agree win over one with another mark. Without two that agree nobody knows
    FOR_ALL(p) for (int q = p + 1; q < 3; q++) if (v[p].word && v[q].word) {
        if (v[p].from != v[q].from) mixed = true;
        else if (v[p].clean && v[q].clean && same(&v[p].w, &v[q].w)) two = p;
    }
    if (mixed && two < 0) return;
    FOR_ALL(p) v[p].alien = mixed && v[p].word && v[p].from != v[two].from;
    // What has been given up stays given up: a word from before that does not count, whatever it says of itself. It is what a failed erase can leave behind
    FOR_ALL(p) FOR_ALL(q) if (!v[p].alien && v[p].since[q] > since[q]) since[q] = v[p].since[q];
    FOR_ALL(p) {
        live[p] = v[p].word && !v[p].alien && v[p].w.gen >= since[p];
        if (live[p] && (hi < 0 || v[p].w.gen > v[hi].w.gen)) hi = p;
    }
    if (hi < 0) return;
    // Two of the highest generation that say something different: nobody knows. But the same number can have been given twice, after a failure of the supply. If the content is the same that is no riddle: the one that is
    // settled counts, else one that is in force, else the first one
    const three_entry_t *w = &v[hi].w;
    FOR_ALL(p) if (live[p] && v[p].w.gen == v[hi].w.gen && !same_content(&v[p].w, &v[hi].w)) return;
    FOR_ALL(p) if (live[p] && v[p].w.gen == v[hi].w.gen) {
        const int k = state_of(t, &v[p].w, live, since, two);
        if (k > best) { best = k; w = &v[p].w; }
    }
    t->known = best;
    // The pages alone do not say whether something newer has been told. But the frame remembers what it has told last. So this may go on, and may be written down, see may_alone; but no place that may hold
    // anything is erased for it, see needed and can_go: a failure of the supply clears the memory, and the two others may be out of order for a while only
    if (!t->known && remembered(t, w)) { t->known = THREE_OPEN; t->recalled = true; }
    // This is older than what has been told already: the later one is only not to be seen just now. If that said the same it makes no difference. All three together are believed: then somebody has put back an
    // older copy of all of them
    FOR_ALL(p) clean += live[p] && v[p].clean && same(&v[p].w, w);
    if (clean < 3 && w->gen < t->kept->least && !remembered(t, w)) t->known = THREE_NOBODY;
    if (t->known) t->now = *w;
}

// The witness of an older format is what the note says. Never if it is blank, or if it says itself that it does not count any more: then these are not that version's own values
static bool witness_there(const three_t *t)
{
    const three_old_t *o = t->old;
    uint32_t last = 0;
    bool known = false;
    if (!o || o->witness > 2 || o->spare > 2 || o->witness == o->spare) return false;
    for (int i = 0; i < LOOKS; i++) {
        uint32_t crc = 0, first = PAST;
        bool ok = true, all = true;
        for (int k = 0; ok && k <= TEST; k++) {
            uint8_t b[THREE_PAGE];
            ok = fetch(t, o->witness, k, i & 1, b);
            if (ok && !k) first = rd32(b);
            all &= ok && blank(b, sizeof b);
            crc = crc32_update(crc, b, sizeof b);
        }
        if (ok && crc == o->crc) return !all && first != PAST;
        if (ok && known && crc == last) return false;
        known = ok;
        last = crc;
    }
    return false;
}

// Above everything that is there, and by so much more that nothing can reach it that comes to light later: from a damaged page, or a place that does not answer. And above everything that was tried since the
// frame has got its power, and above what was told last: that may be out of sight
static uint32_t next_gen(const three_t *t)
{
    uint32_t top = 0, more = 0;
    FOR_ALL(p) { if (t->v[p].top > top) top = t->v[p].top; more += t->v[p].silent || !t->v[p].good ? THREE_PAGES + 1 : t->v[p].bad; }
    top += 16 * more;
    if (top < t->kept->least) top = t->kept->least;
    return 1 + (top > t->kept->tried ? top : t->kept->tried);
}

bool three_read(three_t *t)
{
    FOR_ALL(p) look(t, p);
    weigh(t);
    // A trial leaves nothing but a first entry. Is there more of ours, then this version was confirmed before, and it only cannot be seen just now that it is no trial: the places speak for themselves
    t->by_note = t->old && t->trial;
    FOR_ALL(p) {
        const three_view_t *const v = &t->v[p];
        if (t->by_note && v->word && (p != t->old->spare || v->lost || !(v->old || v->w.sole == p + 1) || memcmp(v->w.content, t->old->content, THREE_LEN))) t->by_note = false;
    }
    if (t->by_note) {
        // Only the note counts, and its generation is that of the first entry, or that which it will get
        const three_view_t *const s = &t->v[t->old->spare % 3];
        const uint32_t gen = s->clean && !memcmp(s->w.content, t->old->content, THREE_LEN) ? s->w.gen : next_gen(t);
        memset(&t->now, 0, sizeof t->now);
        t->known = witness_there(t) ? THREE_SETTLED : THREE_NOBODY;
        if (t->known) { t->now.gen = gen; memcpy(t->now.content, t->old->content, THREE_LEN); }
    } else if (t->known == THREE_SETTLED && !(t->now.gen < t->kept->least && remembered(t, &t->now))) {       // (else the number stays: a change that was refused in between may come to light, and its number is a lower one)
        t->kept->least = t->now.gen; t->kept->from = origin(&t->now); t->kept->sum = sum_of(&t->now);
    }
    return t->known == THREE_SETTLED;
}

// Would the answer be another one if this place showed nothing? It is, too, if only the memory knew it then: a failure of the supply clears that
static bool needed(three_t *t, int V)
{
    const three_view_t was = t->v[V];
    const three_entry_t now = t->now;
    t->v[V] = (three_view_t){ .bad = 1, .lost = true };
    weigh(t);
    const bool other = !t->known || t->recalled || !same(&t->now, &now);
    t->v[V] = was;
    weigh(t);
    return other;
}

// ---- what a place may be used for ----

// After four tries in a row that failed a place rests, for more and more starts. `spent`: the tries were announced in entries; `worn_out`: nobody could write them down there, see unsaid
static void longer(const three_t *t, int p)
{
    uint16_t *const pause = &t->kept->pause[p];
    *pause = !*pause ? THREE_PAUSE : *pause < THREE_LONGEST ? (uint16_t)(2 * *pause) : THREE_LONGEST;
    t->kept->rest[p] = *pause;
}
static bool spent(const three_t *t, int p) { return t->now.tries[p] >= THREE_TRIES && t->kept->rest[p]; }
static bool worn_out(const three_t *t, int p) { return t->kept->tired[p] >= THREE_TRIES && t->kept->rest[p]; }
static void count(const three_t *t, int p) { if (t->kept->tired[p] < THREE_TRIES) t->kept->tired[p]++; if (t->kept->tired[p] >= THREE_TRIES) longer(t, p); }

static bool anew(const three_t *t, int p) { return t->v[p].first && t->v[p].first >= t->now.given[p]; }     // it shows that it was begun anew after it had been given up
static bool open_(const three_t *t, int p) { return t->now.tries[p] && !anew(t, p); }                     // its renewal has been announced, and has not come to its end
static bool announced(const three_t *t, int p) { return open_(t, p) && t->now.given[p] == t->now.gen && (t->told[p] || (t->v[p].good && !t->v[p].gap)); }       // ... by the entry in force, and visibly not begun
static bool whole(const three_t *t, int p) { const three_view_t *v = &t->v[p]; return !v->silent && v->good && (!v->gap || v->top >= t->now.given[p]); }     // no erase has touched it: that would
                                                                                                                                                           // have left zeros
static bool is_blank(three_t *t, int p) { look(t, p); return !t->v[p].silent && t->v[p].free == THREE_PAGES; }
static int next(const three_t *t, int p, int i) { while (i < THREE_PAGES && !(t->v[p].blank >> i & 1)) i++; return i; }           // the next blank page, from i on

// ---- writing: nothing else in here does it ----

static bool put(const three_t *t, int p, uint32_t at, const void *b, uint32_t n) { return !t->f.write(p, at, b, n); }
static const uint8_t NOTHING[THREE_PAGE];

// Does the place answer? Its last page has to come back as it was left, with the text, in both ways of reading. If only the text is missing it is written, once after each start or for each try of the proof.
// This is to prove what is seen of the other pages, so it has to come back while they are looked at. If it does so only now, that may have been a moment in which nothing could be read: they are looked at once more,
// and if there is something good now, or no answer, hands off this time
static bool reads(three_t *t, int p)
{
    static three_view_t was;
    uint8_t b[THREE_PAGE], text[16];
    if (t->text[p]) return true;
    if (!twice(t, p, TEST, b)) return false;
    int is = as_left(p, b);
    if (is == 1 && !(t->asked >> p & 1)) {
        t->asked |= (uint8_t)(1u << p);
        text_of(p, text);
        is = put(t, p, TEST * THREE_PAGE + TEXT, text, sizeof text) && twice(t, p, TEST, b) ? as_left(p, b) : 0;
    }
    if (is != 2) return false;
    was = t->v[p];
    look(t, p);
    const bool more = t->v[p].silent || (t->v[p].good && !was.good);
    t->v[p] = was;                                // what has been worked out from it stands; the next start sees it as it is
    t->dull[p] |= more;
    return t->text[p] = t->text[p] && !more;
}

// What so many readings of a page have in common. one: the cells that were 1 each time; some: those that were 1 at least once. false: it does not answer, or it has shown an entry
static bool steady(const three_t *t, int p, int i, int looks, uint8_t one[THREE_PAGE], uint8_t some[THREE_PAGE])
{
    uint8_t b[THREE_PAGE];
    three_entry_t e;
    memset(one, 0xFF, THREE_PAGE);
    memset(some, 0, THREE_PAGE);
    for (int k = 0; k < looks; k++) {
        if (!fetch(t, p, i, k & 1, b) || understand(b, 0, !i, &e).is == GOOD) return false;
        for (int n = 0; n < THREE_PAGE; n++) { one[n] &= b[n]; some[n] |= b[n]; }
    }
    return true;
}
// An erase that was cut off can leave cells in the last page that say now this, now that, whatever is written, and then no text ever comes back. But the others there are still certain, one of 32 after five such erases
// on top of each other: so zeros in the first half and none in the second one are enough then. If each cell there says the same each time that is no excuse, and it is the reading that fails, or nothing can be written:
// but for a page that is neither as it was left nor the same byte over and over, in a place that has nothing like an entry. That is what several such erases can leave as well. And where no cell is certain there is only noise
enum { CERTAIN = 24 };                            // so many cells of 1024
static bool halves(const uint8_t one[THREE_PAGE], const uint8_t some[THREE_PAGE])
{
    const uint32_t n = THREE_PAGE / 2;
    return 8 * (int)n - ones(some, n) >= CERTAIN && ones(one, n) <= CERTAIN && ones(one + n, n) >= CERTAIN;
}
static bool gives_way(three_t *t, int p)
{
    uint8_t one[THREE_PAGE], some[THREE_PAGE];
    const uint32_t n = THREE_PAGE / 2;
    if (!steady(t, p, TEST, 16, one, some)) return false;
    if (halves(one, some)) return true;
    if (t->asked >> p & 16 || (!memcmp(one, some, sizeof one) && (t->holds[p] || as_left(p, one) || !memcmp(one, one + 1, sizeof one - 1))) || ones(one + n, n) < CERTAIN) return false;
    t->asked |= (uint8_t)(16u << p);
    put(t, p, TEST * THREE_PAGE, NOTHING, n);
    return steady(t, p, TEST, 16, one, some) && halves(one, some);
}
// Does a place answer that shows nothing good, and that nobody has given up? The text has to come back, for its copy may still be good, and only cannot be read. But an erase that was cut off may have left the
// last page undecided as well, and then no text ever comes back. So after many starts in a row like that it is enough if this page takes zeros
static bool answers(three_t *t, int p, bool start, int many)
{
    uint8_t *const n = &t->kept->seen_bad[p];
    if (reads(t, p)) return true;
    if (t->dull[p]) return false;
    if (*n >= many) return gives_way(t, p);
    *n = (uint8_t)(*n + start);
    return false;
}
// Can it be erased while the entry in force is not settled? It takes no entry, nobody needs it, and it is no riddle. If only the memory knows the entry (and it could not be written down: the place that shows it is full)
// then only one that is proven to hold nothing: it can be read, and nothing good is there
static bool can_go(three_t *t, int p, bool start)
{
    const three_view_t *const v = &t->v[p];
    if (v->silent || t->dull[p] || (v->free && whole(t, p))) return false;
    if (t->recalled) return !v->good && reads(t, p);
    return !needed(t, p) && (v->good || v->spoilt || open_(t, p) || answers(t, p, start, STARTS_SOME));
}

// Every page of the place that is not blank is written over with zeros, the first one first. After that nothing in it counts any more, whatever an erase that fails or is cut off leaves behind:
// never an older entry that looks right, whole and last. (If it is not certain that the place answers, what looks blank may only look like that: then all of them, and that comes to light.) proof: all of
// them in any case, and each has to take the zeros
static bool zeros(three_t *t, int p, bool proof)
{
    uint8_t one[THREE_PAGE], some[THREE_PAGE];
    const bool dull = t->dull[p], sure = !proof && reads(t, p);
    t->dull[p] = dull;                            // (that it goes has been decided)
    for (int i = 0; i < TEST; i++) {
        bool empty = sure, took = false;
        for (int k = 0; empty && k < 2; k++) { if (!fetch(t, p, i, k, one)) return false; empty = blank(one, sizeof one); }
        if (empty) continue;
        if (!put(t, p, (uint32_t)i * THREE_PAGE, NOTHING, sizeof NOTHING)) return false;
        // What an erase that was cut off has left can read differently each time, zeros or not, until the next one has come to its end, and several of them add up. That must not keep the place from ever being erased
        // again: a cell that is 0 now says so sooner or later, and one that has not taken it never does. But noise must not pass for that: so there have to be cells that say it each time
        for (int k = 2; !took && k <= (proof ? 2 : 16); k *= 2) {
            if (!steady(t, p, i, k, one, some)) return false;
            took = ones(one, sizeof one) <= FEW && 8 * THREE_PAGE - ones(some, sizeof some) >= 16 + (16 * THREE_PAGE >> k);
        }
        if (!took) return false;
    }
    return true;
}
static bool clear(three_t *t, int p)              // the only way to erase, after zeros
{
    uint8_t text[16];
    t->asked &= (uint8_t)~(17u << p);             // whatever comes of it: nothing of what was there is there now
    if (t->f.erase(p)) return false;
    text_of(p, text);
    put(t, p, TEST * THREE_PAGE + TEXT, text, sizeof text);
    return is_blank(t, p);
}

static void to_page(uint8_t b[THREE_PAGE], const three_entry_t *e)
{
    memset(b, 0, HEAD);
    memset(b + ENTRY, 0xFF, THREE_PAGE - ENTRY);
    wr32(b, PAST); wr32(b + 4, NEW); wr32(b + 8, e->gen); wr16(b + 12, THREE_LEN);
    b[14] = e->sole;
    FOR_ALL(p) { wr32(b + 16 + 4 * p, e->given[p]); b[28 + p] = e->tries[p]; }
    memcpy(b + HEAD, e->content, THREE_LEN);
    wr32(b + HEAD + THREE_LEN, crc32_update(0, b, HEAD + THREE_LEN));
}

static bool faint(const three_t *t, int p, int i)               // only a few cells of this page are not blank, if any
{
    uint8_t b[THREE_PAGE];
    for (int k = 0; k < 2; k++) if (!fetch(t, p, i, k, b) || ones(b, sizeof b) < 8 * THREE_PAGE - FEW) return false;
    return true;
}
// The two steps. Into a page that is blank, looked at right before: what was read as blank a moment ago may have been a fault of reading, and there may be an entry
static bool prepare(const three_t *t, int p, int i, const uint8_t e[THREE_PAGE], bool *still)
{
    uint8_t b[THREE_PAGE];
    *still = twice(t, p, i, b) && blank(b, sizeof b);
    if (!*still) return false;
    // Pages right before it that have shown nothing good, and are blank now or as good as that: one day they would be a gap, and a gap stands for something lost. So they get some zeros. (Only these: when
    // the reading of a place begins to fail, an entry in it may look blank as well)
    for (int j = i - 1; j >= 0 && t->v[p].passed >> j & 1; j--) if (faint(t, p, j)) put(t, p, (uint32_t)j * THREE_PAGE, NOTHING, 16);
    const bool ok = put(t, p, (uint32_t)i * THREE_PAGE, e, ENTRY), back = twice(t, p, i, b);
    *still = back && blank(b, sizeof b);
    return ok && back && !memcmp(b, e, sizeof b);
}
static bool seal(const three_t *t, int p, int i)
{
    uint8_t b[THREE_PAGE];
    return put(t, p, (uint32_t)i * THREE_PAGE + SEAL, NOTHING, 4) && twice(t, p, i, b) && !rd32(b + SEAL);
}
// The same bytes once more over themselves: that changes nothing but cells that have only half taken it. Such ones read now this way, now that way; one reading with the right checksum is enough
static bool again(const three_t *t, int p, int i, const three_entry_t *e)
{
    uint8_t b[THREE_PAGE], c[THREE_PAGE];
    three_entry_t is;
    bool ok = false;
    for (int k = 0; k < LOOKS && !ok; k++) ok = fetch(t, p, i, k & 1, b) && understand(b, 0, false, &is).is == GOOD && same(&is, e);
    ok = ok && put(t, p, (uint32_t)i * THREE_PAGE, b, HEAD + rd16(b + 12) + 4);
    for (int k = 0; k < 2; k++) ok = ok && fetch(t, p, i, k, c) && !memcmp(b, c, SEAL);
    return ok;
}

// ---- the only way to change anything ----

static three_entry_t next_of(const three_t *t)    // the content in force once more
{
    three_entry_t e = t->now;
    e.sole = 0;
    FOR_ALL(p) {
        if (is_clean(t, p) && anew(t, p)) e.tries[p] = 0;
        if (!t->v[p].alien && t->v[p].given > e.given[p]) e.given[p] = t->v[p].given;      // begun anew by an entry that did not come to anything: that must not be forgotten
    }
    return e;
}

// Writes e in two steps: prepared on two places at least, then sealed. alone: only on the place that e names as `sole`, see may_alone. need: so many free pages. fresh: this place has just been
// found blank. give: this one is given up with it
static void commit(three_t *t, three_entry_t e, int need, int fresh, int give, bool alone)
{
    if (!t->known) return;
    const int want = alone ? 1 : 2, S = t->now.sole, must = alone ? e.sole : S;
    int at[3] = { -1, -1, -1 }, n = 0, can = 0;
    uint8_t b[THREE_PAGE];
    bool may[3];
    e.gen = next_gen(t);
    if (give >= 0) e.given[give] = e.gen;
    FOR_ALL(p) {
        may[p] = !t->v[p].silent && !t->dull[p] && t->v[p].free >= need && (p == fresh || whole(t, p)) && (!alone || e.sole == p + 1);
        if (t->known == THREE_SETTLED && S && !e.sole && p != fresh && p + 1 != S && open_(t, p)) may[p] = false;      // about to be erased: this one cannot be the second one
        can += may[p];
    }
    if (can < want || (must && !may[must - 1]) || (e.sole && !may[e.sole - 1])) return;             // nothing is begun that cannot be finished
    t->kept->tried = e.gen;
    to_page(b, &e);
    // The one that is needed least comes first, and as soon as two cannot be had any more no page is used up for it
    for (int turn = 0; turn < 4; turn++) FOR_ALL(p) {
        bool still;
        if (!may[p] || turn != (must == p + 1 ? 3 : is_clean(t, p) ? 2 : shows(t, p) ? 1 : 0)) continue;
        if (n + can < want) { three_read(t); return; }
        for (int k = 0, i = next(t, p, 0); k < 2 && at[p] < 0 && i < THREE_PAGES; k++) { if (prepare(t, p, i, b, &still)) at[p] = i; else i = next(t, p, i + !still); }
        n += at[p] >= 0; can--;
        t->dull[p] = at[p] < 0;
    }
    if (n >= want && (!must || at[must - 1] >= 0) && (!e.sole || at[e.sole - 1] >= 0)) {
        const int first = must ? must - 1 : e.sole - 1;
        if (!same_content(&e, &t->now)) t->kept->sealing = e.gen;
        const bool go = first < 0 || seal(t, first, at[first]);
        FOR_ALL(p) if (go && p != first && at[p] >= 0) seal(t, p, at[p]);
    }
    three_read(t);
}
static void copy_to(three_t *t, int p)            // the entry in force once more, as it is
{
    uint8_t b[THREE_PAGE];
    bool still;
    const int i = next(t, p, 0);
    to_page(b, &t->now);
    if (i < THREE_PAGES && prepare(t, p, i, b, &still)) seal(t, p, i); else t->dull[p] = true;
    three_read(t);
}

static bool barred(const three_t *t)              // something later with another content has been prepared somewhere
{
    const uint32_t sum = sum_of(&t->now);
    FOR_ALL(p) for (int i = 0; i < t->v[p].laters && !t->v[p].alien; i++) if (t->v[p].later[i].gen > t->now.gen && t->v[p].later[i].sum != sum) return true;
    return false;
}
// May the same content be sealed on U alone? Only if nobody can ever tell anything else, whatever happens to U. unneeded: the answer is the same without U, and U has just been erased
static bool may_alone(three_t *t, int U, bool unneeded)
{
    const int O = t->now.sole - 1;
    if (O == U) return true;                      // it does so already: whatever came later would have been sealed there first
    // Nothing later has ever been told, and whatever comes to light of it is older than the new entry. But only on a place that shows this one, or that gives back its text, so that what is seen there is all there is: a page that
    // only looks blank may still have it
    if (remembered(t, &t->now) && (shows(t, U) || reads(t, U))) return true;
    if (barred(t)) return false;
    if (t->known == THREE_SETTLED) return true;
    // The only one that counts is full. Whatever came later would have been sealed there first, and it was not
    if (O >= 0) return shows(t, O) && !t->v[O].lost && !t->v[O].free;
    if (unneeded) return true;
    // What was sealed anywhere had been prepared on two places before. So it has left a trace on one of the two that show this one
    FOR_ALL(p) if (p != U && shows(t, p) && shows(t, U)) return true;
    return false;
}
static void alone_on(three_t *t, int U, int fresh, int give, bool unneeded)
{
    if (!may_alone(t, U, unneeded)) return;
    three_entry_t e = next_of(t);
    e.sole = (uint8_t)(U + 1);
    if (fresh >= 0) e.tries[fresh] = 0;
    if (give >= 0 && e.tries[give] < THREE_TRIES) e.tries[give]++;
    commit(t, e, 1, fresh, give, true);
}
static void once_more(three_t *t, int p, int at, const three_entry_t *e) { if (again(t, p, at, e)) seal(t, p, at); three_read(t); }       // (if that does not help another page has to do)

// ---- the only way to erase ----

// as_it_is: there is no erase for it just now. But if it is blank already it needs none
static bool emptied(three_t *t, int V, bool as_it_is)
{
    if (as_it_is ? is_blank(t, V) : zeros(t, V, false) && clear(t, V)) return true;
    t->dull[V] = true;
    three_read(t);
    return false;
}
// V has been given up by the entry in force. Erase it, and take it in again; the entry that does that closes the renewal: no tries are open
static void begin_anew(three_t *t, int V, bool as_it_is)
{
    t->told[V] = false;
    if (!emptied(t, V, as_it_is)) return;
    const int a = (V + 1) % 3, b = (V + 2) % 3, O = t->now.sole - 1;
    if (O >= 0 ? t->v[O].free > 0 : t->v[a].free || t->v[b].free) {
        three_entry_t e = next_of(t);
        e.tries[V] = 0;
        commit(t, e, 1, V, -1, false);
    } else if (O >= 0) alone_on(t, V, V, O, false);                  // the only one that counts has no page left: from now on it is this one, and the other one is next
    else copy_to(t, V);
}
static void told(three_t *t, int V) { t->told[V] = true; if (t->now.tries[V] >= THREE_TRIES) longer(t, V); }         // the entry in force says that V is given up
// The entry in force once more on U alone: nobody else has a page, and it must not be told by U alone, see may_alone. So it does not say that it is enough, and settles nothing. But with U as the latest
// one of the others is not needed any more, and can be erased. Only if that is so, or it would use up pages for nothing. fresh: U is blank
// And only if the entry in force is shown by a place that has not failed just now: one that seems to have blank pages, and takes nothing there, may show an older state of itself
static void lone(three_t *t, int U, bool fresh)
{
    const three_view_t was = t->v[U];
    const int i = next(t, U, 0);
    three_entry_t e = next_of(t);
    uint8_t b[THREE_PAGE];
    bool helps = false, sure = false, still;
    e.gen = next_gen(t);
    if (fresh) e.given[U] = e.gen;
    FOR_ALL(p) sure |= shows(t, p) && !t->dull[p];
    t->v[U] = (three_view_t){ .word = true, .good = true, .clean = true, .gap = was.gap, .free = 1, .first = e.gen, .from = origin(&e), .w = e };
    weigh(t);
    for (int p = 0; p < 3 && t->known; p++) helps |= p != U && can_go(t, p, false);
    t->v[U] = was;
    weigh(t);
    if (!helps || !sure) return;
    t->kept->tried = e.gen;
    to_page(b, &e);
    if (i >= THREE_PAGES || !prepare(t, U, i, b, &still) || !seal(t, U, i)) t->dull[U] = true;
    three_read(t);
}
// Nobody has a page to say it. G >= 0: the new one counts alone, and G is next. Else it does so only if no second one takes the entry. unneeded: the answer is the same without V
static void unsaid(three_t *t, int V, int G, bool unneeded)
{
    const bool as_it_is = worn_out(t, V);
    if (as_it_is && t->v[V].free < THREE_PAGES) return;
    if (!as_it_is) count(t, V);
    if (!emptied(t, V, as_it_is)) return;
    if (G < 0) commit(t, next_of(t), 1, V, V, false);
    if (G >= 0 || (t->known == THREE_OPEN && !t->dull[V] && is_blank(t, V))) alone_on(t, V, V, G, unneeded);
    if (t->known == THREE_OPEN && !t->dull[V] && is_blank(t, V)) lone(t, V, true);
}
// Says that V is given up, then erases it. two: only V and O are in order, so from now on O counts alone
static void renew(three_t *t, int V, bool two)
{
    if (t->flaky[V]) return;
    const uint32_t before = t->now.gen;
    const int a = (V + 1) % 3, b = (V + 2) % 3, O = is_clean(t, a) ? a : b;
    three_entry_t e = next_of(t);
    if (!two && announced(t, V) && is_clean(t, a) && is_clean(t, b)) { begin_anew(t, V, false); return; }       // it was cut off after that: this counts for the erase that it has announced
    if (e.tries[V] < THREE_TRIES) e.tries[V]++;
    if (two) {
        e.sole = (uint8_t)(O + 1);
        if (t->v[V].free && t->v[O].free) commit(t, e, 1, -1, V, false);
        if (t->known == THREE_SETTLED && t->now.gen == before) alone_on(t, O, -1, V, false);
        if (t->now.sole != O + 1) return;
    } else if (t->v[a].free && t->v[b].free) {
        commit(t, e, 1, -1, V, false);
        // One of them shows the entry in force, but takes nothing any more. As long as nobody wants anything it stays like that, for the settings are on two places. But if the owner wants to change them, and
        // there is no other way, the other one says it alone. Else nothing could ever be saved again
        if (t->no_other_way && t->known == THREE_SETTLED && t->now.gen == before && !t->dull[V] && t->dull[a] != t->dull[b]) alone_on(t, t->dull[a] ? b : a, -1, V, false);
        else if (!is_clean(t, a) || !is_clean(t, b)) return;
    } else if (t->v[a].free || t->v[b].free) alone_on(t, t->v[a].free ? a : b, -1, V, false);        // only one of the others has a page left: it says so alone
    else {                                        // none has one, but both are clean, whatever happens
        if (is_clean(t, a) && is_clean(t, b)) unsaid(t, V, a, true);
        return;
    }
    if (t->known != THREE_SETTLED || t->now.gen <= before || t->now.given[V] != t->now.gen) return;
    told(t, V);
    begin_anew(t, V, false);
}

// ---- one step to put things in order ----

// It was cut off between preparing and sealing: the same entry, with the content in force, is the very last thing on two places (or on the only one that counts), and nothing anywhere is later.
// Finishing it costs no page. (If anything had come after it, that would have been prepared on two places, and so on one of these)
static bool cut_off(three_t *t)
{
    const int O = t->now.sole - 1;
    if (O >= 0) {
        const three_view_t *const v = &t->v[O];
        const three_entry_t e = v->end;
        if (v->ends && !v->alien && !v->clean && e.sole == O + 1 && same_content(&e, &t->now) && e.gen >= t->now.gen) { once_more(t, O, v->at, &e); return true; }
    }
    FOR_ALL(U) FOR_ALL(X) {
        const three_view_t *const u = &t->v[U], *const x = &t->v[X];
        const int two[2] = { U, X };
        if (U == X || !u->ends || !x->ends || u->alien || x->alien || !same(&u->end, &x->end)) continue;
        const three_entry_t e = u->end;
        if (!same_content(&e, &t->now) || e.gen < t->now.gen || t->v[3 - U - X].top > e.gen) continue;
        if (e.sole ? e.sole != U + 1 : O >= 0 && O != U) continue;                         // U first: the one that counts
        if (O >= 0 && O != U && O != X) continue;
        bool go = true;
        for (int k = 0; k < 2; k++) go = go && (is_clean(t, two[k]) || again(t, two[k], t->v[two[k]].at, &e));
        for (int k = 0; k < 2; k++) go = go && (is_clean(t, two[k]) || seal(t, two[k], t->v[two[k]].at));
        three_read(t);
        return true;
    }
    return false;
}
static void settle(three_t *t, bool start)
{
    const uint32_t before = next_gen(t);
    if (cut_off(t) && t->known != THREE_OPEN) return;
    // Only two show it, and one of them (a) is at its last pages: then the entry that settles it announces the renewal of that one as well
    int a = -1, b = -1, n = 0, V = -1;
    FOR_ALL(p) if (!t->dull[p] && whole(t, p) && t->v[p].free && shows(t, p)) { n++; if (a < 0 || t->v[p].free < t->v[a].free) { b = a; a = p; } else b = p; }
    if (n == 2 && t->v[a].free <= 2 && !t->now.sole && !spent(t, a)) {
        three_entry_t e = next_of(t);
        e.sole = (uint8_t)(b + 1);
        if (e.tries[a] < THREE_TRIES) e.tries[a]++;
        commit(t, e, 1, -1, a, false);
        if (t->known == THREE_SETTLED && t->now.sole == b + 1 && t->now.given[a] == t->now.gen) { told(t, a); begin_anew(t, a, false); return; }
        if (t->known != THREE_OPEN) return;
    }
    // It announces that a place is given up, and its seal has stayed between 0 and 1: the same once more. Settled first and announced again it would cost two pages, and here there are only few left
    for (int p = 0; p < 3 && t->known == THREE_OPEN; p++) if (t->now.sole != p + 1 && t->now.tries[p] && t->now.given[p] == t->now.gen) {
        three_entry_t e = next_of(t);
        e.sole = t->now.sole;
        commit(t, e, 1, -1, p, false);
        if (t->known != THREE_OPEN) return;
    }
    commit(t, next_of(t), 1, -1, -1, false);
    if (t->known == THREE_OPEN && t->now.sole && !t->dull[t->now.sole - 1] && t->v[t->now.sole - 1].free) alone_on(t, t->now.sole - 1, -1, -1, false);
    for (int U = 0; U < 3 && t->known == THREE_OPEN; U++) if (!t->v[U].silent && !t->dull[U] && t->v[U].free && (whole(t, U) || t->v[U].free == THREE_PAGES)) {     // no second one takes it
        int G = -1;
        FOR_ALL(p) if (p != U && shows(t, p)) G = p;
        if (G >= 0 || remembered(t, &t->now)) alone_on(t, U, t->v[U].free == THREE_PAGES ? U : -1, G, false);
    }
    if (t->known != THREE_OPEN || next_gen(t) != before) return;
    // No room, or no second place: one that is not needed is erased
    FOR_ALL(p) if (can_go(t, p, start)) V = p;
    const bool unneeded = V >= 0;
    const int O = t->now.sole - 1;
    if (!unneeded) {
        for (int U = 0; U < 3 && next_gen(t) == before; U++) if (!t->v[U].silent && !t->dull[U] && t->v[U].free && whole(t, U)) lone(t, U, false);
        if (t->known != THREE_OPEN || next_gen(t) != before) return;
        // Nobody has a page, and each of them seems to be needed, though all three show something good: only one shows it, and that one has lost something. So the one that shows the oldest entry makes room.
        // (If the power fails right then nobody knows the settings any more)
        int shown = 0;
        FOR_ALL(p) {
            if (t->v[p].silent || t->dull[p] || !t->v[p].good || (t->v[p].free && whole(t, p))) return;
            if (shows(t, p)) shown++; else if (t->v[p].word && (V < 0 || t->v[p].w.gen < t->v[V].w.gen)) V = p;
        }
        if (!shown || V < 0) return;
    }
    if (t->kept->rest[V] > THREE_PAUSE) t->kept->rest[V] = THREE_PAUSE;        // as long as nobody is told the settings it is worth more tries than otherwise
    unsaid(t, V, unneeded && O >= 0 && O != V && !t->v[O].free ? O : -1, unneeded);
}
// Only O counts. Nothing else can be saved as long as that is so, and it is worth more tries than otherwise
static void find_second(three_t *t, int O, bool start)
{
    const uint32_t before = next_gen(t), was = t->now.gen;
    const int a = (O + 1) % 3, b = (O + 2) % 3;
    for (int k = 0; k < 2; k++) {
        const int p = k ? b : a;
        if (!whole(t, p) || open_(t, p) || t->dull[p] || !t->v[p].free) continue;
        if (t->v[O].free) commit(t, next_of(t), 1, -1, -1, false); else alone_on(t, p, -1, O, false);
        if (next_gen(t) != before) return;
    }
    // It has just taken nothing, though it seems to have a blank page: so it may show an older state of itself, and without it nothing can be taken in anyway. Then nothing is erased, not even what was announced
    if (t->dull[O]) return;
    int V = t->now.given[a] > t->now.given[b] ? a : b;               // the one that was given up last comes first: with it this began
    for (int k = 0; k < 2; k++, V = a + b - V) {
        if (t->v[V].silent || t->dull[V]) continue;
        // Hands off one that nobody has given up, that shows nothing good and does not give back its text: perhaps it only reads badly just now. An erase would be for nothing then, too, for no entry could be read back. After some
        // starts in a row it is enough if its last page shows what an erase leaves, see gives_way. And after many it has its turn whatever it shows: without a second one nothing can ever be saved again
        if (!open_(t, V) && !t->v[V].good && !reads(t, V)) {
            uint8_t *const n = &t->kept->seen_bad[V];
            const bool enough = *n >= STARTS_LONG || (*n >= STARTS_BAD && gives_way(t, V));
            if (*n < STARTS_LONG) *n = (uint8_t)(*n + start);
            if (!enough || t->dull[V]) continue;
        }
        if (!announced(t, V)) {
            if (t->v[O].free >= 2 && !spent(t, V)) {
                alone_on(t, O, -1, V, false);
                // If that could not be written down nothing is erased, or it would be done again at every start, and counted nowhere
                if (t->known != THREE_SETTLED || t->now.gen <= was || t->now.given[V] != t->now.gen) return;
                told(t, V);
            } else if (worn_out(t, V)) {
                if (t->v[V].free < THREE_PAGES) continue;
                begin_anew(t, V, true);
                return;
            } else count(t, V);
        }
        begin_anew(t, V, false);
        return;
    }
}
static void put_once(three_t *t, bool start)
{
    if (t->known == THREE_OPEN) { settle(t, start); return; }
    if (t->known != THREE_SETTLED) return;
    // "Only I count" proves itself. Where that is the last word of a place, and another entry is in force (a later one, or one with the same number), it is written over before anything else is saved
    FOR_ALL(p) if (t->v[p].word && t->v[p].w.sole == p + 1 && !shows(t, p) && !t->dull[p]) { if (!zeros(t, p, false)) t->dull[p] = true; three_read(t); return; }
    if (t->now.sole) { find_second(t, t->now.sole - 1, start); return; }
    three_kept_t *const kept = t->kept;
    int free[3], fullest = -1, odd = -1, begun = -1, n = 0;
    FOR_ALL(p) {
        free[p] = t->v[p].old ? 0 : t->v[p].free;                    // (one that begins with a record of 1.4 is always due)
        if (!is_clean(t, p)) { odd = p; continue; }
        n++;
        if (open_(t, p)) begun = p; else kept->seen_bad[p] = kept->tired[p] = 0, kept->rest[p] = kept->pause[p] = 0;
        if (fullest < 0 || free[p] < free[fullest]) fullest = p;
    }
    if (n < 2) return;
    FOR_ALL(p) if (is_clean(t, p) && t->now.tries[p] && anew(t, p) && t->v[fullest].free > (n == 3 ? 0 : LOW_TWO)) { commit(t, next_of(t), 1, -1, -1, false); return; }     // come to its end, and only
    if (n == 3) {                                 // this has not been said. All in order: the fullest one that may still be tried; one that has had its tries, or has just failed, must not hold up the others
        int V = -1;
        FOR_ALL(p) if (free[p] <= LOW && !spent(t, p) && !t->dull[p] && (V < 0 || free[p] < free[V])) V = p;
        if (V < 0 && begun >= 0 && !spent(t, begun) && !t->dull[begun]) V = begun;
        if (V >= 0) renew(t, V, false);
        return;
    }
    // One is not as it should be. First what takes nothing away; then the two others must not run out of pages; then it is renewed
    const three_view_t *const v = &t->v[odd];
    const int room = free[fullest], other = 3 - odd - fullest;
    const bool works = !v->silent && !t->dull[odd];
    if (works && v->ends && !v->alien && same(&v->end, &t->now)) { const three_entry_t now = t->now; once_more(t, odd, v->at, &now); if (is_clean(t, odd) || t->known != THREE_SETTLED) return; }
    if (works && !open_(t, odd) && v->good && v->free >= 2) { copy_to(t, odd); if (is_clean(t, odd) || t->known != THREE_SETTLED) return; }
    // One of the two others has no page left, and none may speak alone, because of something later that was prepared and never sealed. So the third one goes, without a word: both others have what is in force
    if (works && (!t->v[fullest].free || !t->v[other].free) && barred(t)) { unsaid(t, odd, t->v[fullest].free || t->v[other].free ? -1 : other, true); return; }
    if (room <= LOW_TWO && (t->v[other].free || v->silent || t->dull[odd])) { renew(t, fullest, true); return; }
    if (v->silent || t->dull[odd] || (!start && !t->no_other_way && room > LOW_TWO) || spent(t, odd)) return;
    // Hands off one that nobody has given up and that shows nothing good: perhaps it only reads badly. It has to look like that for some time, and then to prove that it can be read
    if (!open_(t, odd) && !v->good) {
        if (!v->spoilt && kept->seen_bad[odd] < STARTS_BAD) { kept->seen_bad[odd] += !t->no_other_way; return; }
        if (!answers(t, odd, start, STARTS_LONG)) return;
    }
    renew(t, odd, false);
}
bool three_put_right(three_t *t, bool start)
{
    memset(t->dull, 0, sizeof t->dull);
    memset(t->told, 0, sizeof t->told);
    FOR_ALL(p) if (start && t->kept->rest[p]) t->kept->rest[p]--;
    three_read(t);
    if (t->trial) return t->known == THREE_SETTLED;
    for (int k = 0; k < 8; k++) {
        const uint32_t before = next_gen(t), views = crc32_update(0, t->v, sizeof t->v);
        const int dull = t->dull[0] + t->dull[1] + t->dull[2];
        const bool alone = t->known == THREE_SETTLED && t->now.sole;
        put_once(t, start);
        start &= alone;                           // only one counted, and a second one was looked for: the third one has not had its turn yet. After an update from 1.3 it still shows the older settings
        if (next_gen(t) == before && crc32_update(0, t->v, sizeof t->v) == views && dull == t->dull[0] + t->dull[1] + t->dull[2]) break;       // (if only `dull` has changed, the next place gets its turn)
    }
    // A place that is in order and has no text to prove it by gets it now: later it may be too late
    FOR_ALL(p) if (t->known == THREE_SETTLED && is_clean(t, p) && !t->v[p].old && !t->flaky[p]) reads(t, p);
    return t->known == THREE_SETTLED;
}

// ---- what the owner asks for, and the trial ----

bool three_save(three_t *t, const uint8_t content[THREE_LEN], three_how_t how)
{
    const three_entry_t was = t->now;
    int old = 0;
    if (how) memset(t->kept->rest, 0, sizeof t->kept->rest);
    t->no_other_way = how == THREE_LAST_WAY;
    three_put_right(t, false);
    t->no_other_way = false;
    // Nothing is written next to something that is not what it was taken for
    if (t->known != THREE_SETTLED || !was.gen || !same_content(&t->now, &was)) return false;
    if (!memcmp(t->now.content, content, THREE_LEN)) return true;             // it is there already
    if (t->now.sole) return false;
    FOR_ALL(p) old += t->v[p].old || t->v[p].silent;
    if (old > 1) return false;                    // version 1.4 must never find two of its records with something older
    three_entry_t e = next_of(t);
    memcpy(e.content, content, THREE_LEN);
    commit(t, e, KEEP + 1, -1, -1, false);
    if (t->known == THREE_OPEN) three_put_right(t, false);
    return t->known == THREE_SETTLED && t->now.gen > was.gen && !memcmp(t->now.content, content, THREE_LEN);
}

int three_places(const three_t *t)
{
    int n = 0;
    if (t->known != THREE_SETTLED || t->by_note) return t->known == THREE_SETTLED ? 3 : 0;          // (it is the version before that has something there, and it said that it is in order)
    FOR_ALL(p) n += is_clean(t, p) && !t->flaky[p] && t->now.tries[p] < THREE_TRIES;
    return n;
}

bool three_prove(three_t *t)
{
    const three_entry_t was = t->now;
    uint8_t e[THREE_PAGE], b[THREE_PAGE];
    int V = -1, n = 0;
    t->asked = 0;                                 // one access that goes wrong is no reason to go back
    memset(t->dull, 0, sizeof t->dull);
    if (!three_read(t) || !same(&t->now, &was)) return false;
    if (t->by_note) {
        // Only the spare sector is free: the version before needs the two others. It gets the first entry, and that says that it alone counts, and that the two others are about to be renewed: so that is
        // done as soon as this version is confirmed, the witness last
        three_entry_t first = { .gen = was.gen, .sole = (uint8_t)(t->old->spare + 1) };
        V = t->old->spare;
        memcpy(first.content, was.content, THREE_LEN);
        FOR_ALL(p) if (p != V) { first.given[p] = first.gen - (p == t->old->witness); first.tries[p] = 1; }
        to_page(e, &first);
        memset(e + SEAL, 0, 4);
    } else {
        // The one that is not in order, else the fullest one, and never one that counts alone. The two others have to have what is in force
        FOR_ALL(p) { n += is_clean(t, p); if (p + 1 != t->now.sole && (V < 0 || (is_clean(t, V) && (!is_clean(t, p) || t->v[p].free < t->v[V].free)))) V = p; }
        // (There is only this one start. So a last page that is undecided is enough at once: nobody needs what is there, and what is written after the erase has to come back)
        if (n < 2 || t->v[V].silent || t->flaky[V] || (!t->v[V].good && !reads(t, V) && !gives_way(t, V))) return false;
        // From one of them come the bytes, as the version before knows them. Only as its checksum has found them right: there may be a cell that says now this, now that, and then a good copy would be lost for a damaged one
        three_entry_t is;
        bool have = false;
        for (int k = 0; k < 3 * LOOKS && !have; k++) {
            const int p = k % 3;
            if (p == V || !is_clean(t, p) || !fetch(t, p, t->v[p].at, k & 1, e)) continue;
            const page_t q = understand(e, 0, !t->v[p].at, &is);
            if (!(have = q.is == GOOD && same(&is, &t->now))) continue;
            const uint32_t end = (q.old ? OLD_HEAD : HEAD) + rd16(e + 12) + 4;
            memset(e + end, 0xFF, sizeof e - end);
            if (!q.old) memset(e + SEAL, 0, 4);
        }
        if (!have) return false;
    }
    // Every page has to take the zeros, and is blank after that. (What an erase that was cut off has left undecided gets one more erase before, or it would keep every update away)
    bool ok = true;
    for (int k = 0; ok && k < 2; k++) {
        ok = zeros(t, V, true) || (!k && zeros(t, V, false) && clear(t, V) && zeros(t, V, true));
        ok = ok && clear(t, V);
        // 1.2 and 1.3 do not count a place that begins with the first word, so for them it comes first, alone. For 1.4 the first two come last, when all the rest is right: behind them a piece of a record, or one
        // with a wrong cell, could show a generation that never was, and then 1.4 does not believe the two others any more
        if (t->old) ok = ok && put(t, V, 0, e, 4) && put(t, V, 4, e + 4, sizeof e - 4);
        else ok = ok && put(t, V, 8, e + 8, sizeof e - 8) && twice(t, V, 0, b) && blank(b, 8) && !memcmp(b + 8, e + 8, sizeof b - 8) && put(t, V, 0, e, 8);
        for (int r = 0; ok && r < 2 * LOOKS; r++) ok = fetch(t, V, 0, r & 1, b) && !memcmp(b, e, sizeof b);        // (each time: a cell that has only half taken it would pass twice by luck, and this place may count alone)
    }
    three_read(t);
    return ok && t->known == THREE_SETTLED && same(&t->now, &was) && (t->by_note || is_clean(t, V));
}

bool three_start_over(three_t *t, const uint8_t content[THREE_LEN])
{
    three_entry_t e = { 0 };
    uint8_t *const times = e.content + THREE_MARK + 4, b[THREE_PAGE];
    int n = 0;
    unsigned done = 0, dumb = 0;
    three_read(t);
    memcpy(e.content, content, THREE_LEN);
    FOR_ALL(p) dumb |= (unsigned)t->v[p].silent << p;
    if (dumb & (dumb - 1)) return false;          // two have to answer now, or all this would only destroy what may come back
    for (bool more = true; more;) {
        more = !rd32(times);
        FOR_ALL(p) more |= t->v[p].good && (t->v[p].from == origin(&e) || origin(&t->v[p].end) == origin(&e));
        if (more) wr32(times, rd32(times) + 1);
    }
    *t->kept = (three_kept_t){ .least = t->kept->least, .from = origin(&e), .sum = sum_of(&e), .tried = t->kept->tried > t->kept->least ? t->kept->tried : t->kept->least };      // (from now on only the new mark may go on)
    e.gen = t->kept->tried = next_gen(t);
    FOR_ALL(p) e.given[p] = e.gen;                // whatever is there, and whatever comes to light later
    to_page(b, &e);
    // The one that has least to lose comes first
    for (int k = 0; k < 3; k++) {
        int V = -1;
        bool still;
        FOR_ALL(p) if (!((done | dumb) >> p & 1) && (V < 0 || t->v[p].good < t->v[V].good || (t->v[p].good == t->v[V].good && t->v[p].top < t->v[V].top))) V = p;
        if (V < 0) break;
        done |= 1u << V;
        if (((zeros(t, V, false) && clear(t, V)) || is_blank(t, V)) && prepare(t, V, 0, b, &still)) n++; else dumb |= 1u << V;
    }
    FOR_ALL(p) if (n > 1 && !(dumb >> p & 1)) seal(t, p, 0);
    three_read(t);
    return t->known == THREE_SETTLED && same(&t->now, &e);
}
