// SPDX-License-Identifier: MIT
// Two weeks in the life of a frame, at random: somebody uploads, deletes, sorts, changes settings and presses the button, while several things go wrong -
// the cable is pulled, the battery falls out, it crashes, the panel hangs, nothing can be armed for sleeping, a photo or the settings cannot be read or look erased,
// a bit is read wrong, a sector of the flash wears out. Then a quiet time. Whatever has happened:
//   - it never sleeps with the panel's high voltage on or without a way to wake up, it does not start again and again, and its time awake is limited;
//   - what was answered with "done" is done: photos, deletions, settings; nothing is there twice, nothing deleted comes back;
//   - no photo comes again before every photo has been shown, but the one whose refresh had no time to be recorded (amendment 3);
//   - in the quiet time the pictures change as set, and nothing of a deleted photo is left in the flash.
// usage: chance [-v] [-only KINDS] FROM TO     seeds. KINDS: letters of the things that may go wrong (see plan()), "-" = none
#include "story.h"

#define TROUBLE (14 * DAY)
#define MAX 400
#define PAGE UINT32_MAX
enum { NONE, ON, PERHAPS, GONE, PERHAPS_GONE };                 // PERHAPS: sent, but the last answer did not come. PERHAPS_GONE: the same for its deletion
typedef struct {
    uint32_t rnd, next, seed;
    struct { uint8_t state; uint64_t since, gone, over; } p[MAX];     // by number. since: certainly there from then on; gone: perhaps not there from then on; over: certainly not
    struct { uint64_t at; uint32_t number; } wish[600]; int wishes;                       // somebody asked for it by name; 0: for one that has been shown before; PAGE: for the info page
    uint64_t anew[300]; int anews; uint32_t first[300];         // from then on a new round may have begun although the old one was not over; the first photo of the new order
    char set[90], maybe[90];                                    // settings: answered; sent without an answer
    uint32_t interval; int visits; char kinds[32];
} own_t;
_Static_assert(sizeof(own_t) <= sizeof((world_t *)0)->own, "own");
#define O ((own_t *)(void *)W->own)
static uint32_t pick(uint32_t n) { uint32_t x = O->rnd; x ^= x << 13; x ^= x >> 17; x ^= x << 5; O->rnd = x; return x % n; }
static uint64_t span(uint64_t from, uint64_t to) { return from + (uint64_t)((double)pick(1000000) / 1e6 * (double)(to - from)); }

// ---- the computer: what the page does, at random ----
static uint32_t there[404], ids[404]; static int listed;
static int list(void)
{
    for (listed = 0;;) {
        uint8_t q[2]; wr16(q, (uint16_t)listed);
        int s = ask(0x20, q, 2);
        if (s) return s;
        int total = rd16(answer), n = answer[4]; const uint8_t *e = answer + 5;
        for (int i = 0; i < n; i++, e += 19 + e[18]) { ids[listed] = rd32(e); there[listed++] = rd32(e + 12); }
        if (listed >= total || !n) return 0;
    }
}
static void send(uint32_t n)
{
    O->p[n].state = PERHAPS;
    int s = upload(n);
    if (s == 0) { O->p[n].state = ON; O->p[n].since = W->now; } else if (s > 0 && s != 6 && s != 10) O->p[n].state = NONE;
}
static void visit(void)
{
    uint8_t b[4 * 404]; int s;
    O->visits++;
    uint8_t clock[14] = { 0 }; wr32(clock, (uint32_t)(1800000000 + W->now / SEC)); wr16(clock + 4, 60);
    ask(0x51, clock, 12);
    for (uint32_t n = 1; n < O->next && connected(); n++) {      // photos without the last answer come first
        if (O->p[n].state != PERHAPS) continue;
        s = upload_end(n);
        if (s == 0) { O->p[n].state = ON; O->p[n].since = W->now; }
        else if (s == 7 && shows("\"update\":\"confirmed\"")) { O->p[n].state = NONE; if (pick(3)) send(n); }
    }
    for (int k = 1 + (int)pick(9); k-- && connected();) {
        if (pick(3)) pause_us(span(0, pick(4) ? 3 * SEC : 40 * SEC));
        switch (pick(14)) {
        default: if (O->next < MAX) { O->next++; send(O->next - 1); } break;
        case 5: case 6: {
            if (list() || !listed) break;
            int i = (int)pick((uint32_t)listed);
            if (!pick(3) && !ask(1, NULL, 0)) { uint32_t now = (uint32_t)number("pending"); for (int j = 0; j < listed; j++) if (ids[j] == now) i = j; }      // the one that is being drawn
            uint32_t n = there[i]; uint8_t was = O->p[n].state;
            O->p[n].state = PERHAPS_GONE; O->p[n].gone = W->now; wr32(b, ids[i]);
            s = ask(0x30, b, 4);
            if (s == 0) { O->p[n].state = GONE; O->p[n].over = W->now; } else if (s > 0 && s != 6 && s != 10) O->p[n].state = was;
            break;
        }
        case 7: {
            if (list() || listed < 2) break;
            for (int i = listed - 1; i > 0; i--) { int j = (int)pick((uint32_t)i + 1); uint32_t x = ids[i]; ids[i] = ids[j]; ids[j] = x; x = there[i]; there[i] = there[j]; there[j] = x; }
            for (int i = 0; i < listed; i++) wr32(b + 4 * i, ids[i]);
            for (int k = 0; k < 2; k++) { O->first[O->anews] = there[0]; O->anew[O->anews++] = W->now; if (!k) ask(0x31, b, 4 * listed); }
            break;
        }
        case 8: if (!pick(4)) {
            uint8_t was[MAX]; for (int n = 0; n < MAX; n++) { was[n] = O->p[n].state; if (was[n] == ON || was[n] == PERHAPS) { O->p[n].state = PERHAPS_GONE; O->p[n].gone = W->now; } }
            O->anew[O->anews++] = W->now; s = ask(0x32, "ERASE-ALL-PHOTOS", 16); O->anew[O->anews++] = W->now;
            for (int n = 0; n < MAX; n++) if (was[n] == ON || was[n] == PERHAPS || was[n] == PERHAPS_GONE) { if (s == 0) { O->p[n].state = GONE; O->p[n].over = W->now; } else if (s > 0 && s != 6 && s != 10) O->p[n].state = was[n]; }
            } break;
        case 9: case 10: {
            static const uint32_t EVERY[] = { 0, 3600, 7200, 14400, 21600, 86400 }; uint32_t every = EVERY[pick(6)];
            snprintf(O->maybe, sizeof O->maybe, "interval=%u\nshuffle=%u\ndaily_at=%u\nname=N%u", (unsigned)every, (unsigned)pick(2), (unsigned)pick(1440), (unsigned)pick(1000));
            s = ask(0x50, O->maybe, (int)strlen(O->maybe));
            if (s == 0) { strcpy(O->set, O->maybe); O->interval = every; }
            if (s >= 0 && s != 6) *O->maybe = 0;
            break;
        }
        case 11: if (!list() && listed) { int i = (int)pick((uint32_t)listed); b[0] = 0; wr32(b + 1, ids[i]); O->wish[O->wishes].number = there[i]; O->wish[O->wishes++].at = W->now; ask(0x40, b, 5); } break;
        case 12: b[0] = 1; wr32(b + 1, 0); ask(0x40, b, 5); break;
        case 13: b[0] = 2; wr32(b + 1, 0); O->wish[O->wishes].number = 0; O->wish[O->wishes++].at = W->now; ask(0x40, b, 5); break;
        }
    }
    if (!pick(6)) { b[0] = 0; ask(0x60, b, 1); }
}
static bool found;
static void at_the_end(void)
{
    if (W->now < TROUBLE) { visit(); return; }
    if (W->step == 1000) return;
    wait_idle();
    EXPECT(shows("\"store\":\"ok\"") && shows("\"settings_ok\":true") && shows("\"safe_mode\":false"), "after the quiet time not all is well: %.*s", answer_len, answer);
    for (int k = 0; k < 2; k++) {
        const char *l = k ? O->maybe : O->set; bool all = *l;
        for (char t[90], *q = strtok(strcpy(t, l), "\n"); q; q = strtok(NULL, "\n")) {      // key=value as INFO writes it
            char *v = strchr(q, '='), j[60]; *v++ = 0;
            snprintf(j, sizeof j, !strcmp(q, "name") ? "\"%s\":\"%s\"" : "\"%s\":%s,", q, v);
            all &= memmem(answer, (size_t)answer_len, j, strlen(j)) != NULL;
        }
        found |= all;
    }
    EXPECT(found || !*O->set, "other settings than those answered with \"done\" (%s; perhaps %s): %.*s", O->set, O->maybe, answer_len, answer);
    EXPECT(!list(), "no list");
    int count[MAX] = { 0 };
    for (int i = 0; i < listed; i++) { EXPECT(there[i] < MAX, "a photo nobody has sent: %u", (unsigned)there[i]); count[there[i]]++; }
    for (uint32_t n = 1; n < O->next; n++) {
        int s = O->p[n].state;
        EXPECT(count[n] < 2, "photo %u is there twice", (unsigned)n);
        EXPECT(count[n] || s != ON, "photo %u is gone, but nobody has deleted it", (unsigned)n);
        EXPECT(!count[n] || (s != GONE && s != NONE), "photo %u is there, but it %s", (unsigned)n, s == GONE ? "was deleted" : "was refused");
        // nothing is left of the others, nowhere
        if (count[n]) continue;
        char title[20]; snprintf(title, sizeof title, "photo %u", (unsigned)n);
        for (uint32_t slot = PHOTOS_OFFSET + 0x10000; slot < PHOTOS_OFFSET + 0x10000 + 404 * 0x8000; slot += 0x8000)
            EXPECT(rd32(W->flash + slot) != PHOTO_MARK + n && !memmem(W->flash + slot + 0x7800, 128, title, strlen(title) + 1), "photo %u is deleted, but still in slot %u", (unsigned)n, (unsigned)(slot - PHOTOS_OFFSET - 0x10000) / 0x8000);
    }
    W->step = 1000;
}

// ---- the plan ----
static int by_time(const void *a, const void *b) { uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return x < y ? -1 : x > y; }
static bool may(char kind, uint32_t one_in) { bool yes = !pick(one_in); return yes && strchr(O->kinds, kind); }       // the choice does not depend on what is allowed
static void window(char kind, uint32_t one_in, uint64_t *from, uint64_t *to, uint64_t shortest, uint64_t longest)
{
    uint64_t a = span(ALONE, TROUBLE - HOUR), l = span(shortest, longest);
    if (!may(kind, one_in)) return;
    *from = a; *to = a + l < TROUBLE ? a + l : TROUBLE;
    if (W->verbose) printf("  %c from %.0f to %.0f s\n", kind, *from / 1e6, *to / 1e6);
}
static void plan(uint32_t seed, const char *kinds)
{
    world_new(); W->verbose = verbose; W->most = 2900;
    memset(O, 0, sizeof *O); O->rnd = seed * 2654435761u + 1; O->next = 1; O->seed = seed; O->interval = 86400; snprintf(O->kinds, sizeof O->kinds, "%s", kinds); pick(2); pick(2);
    uint64_t at[1000]; int n = 0; uint64_t look[80]; int looks = 0;
    // visits of the computer, the first one at the beginning. Usually somebody presses the button after plugging in
    for (uint64_t t = 20 * SEC; t < TROUBLE - HOUR && W->cables < 12; t += span(HOUR / 2, 4 * DAY)) {
        uint64_t end = t + span(20 * SEC, pick(3) ? 300 * SEC : 1800 * SEC);
        plug(t, end, pick(8) || !W->cables ? COMPUTER : pick(2) ? HUB : CHARGER); look[looks++] = t; look[looks++] = end;
        if (pick(8) || t < SEC * 60) at[n++] = t + span(SEC, 15 * SEC);
        t = end;
    }
    // the button: single presses, impatient ones, long ones
    for (uint64_t t = span(ALONE, DAY); t < TROUBLE && n < 900; t += span(60 * SEC, 2 * DAY)) {
        look[looks < 80 ? looks++ : 79] = t;
        for (int k = pick(3) ? 1 : 2 + (int)pick(12); k--; t += span(300000, 2 * SEC)) at[n++] = t;
    }
    at[n++] = TROUBLE + 60 * SEC;                              // in the quiet time somebody presses it once
    qsort(at, (size_t)n, sizeof at[0], by_time);
    for (int i = 0; i < n; i++) {
        if (W->presses && at[i] <= W->press[W->presses - 1].to + 60000) continue;
        uint32_t held = pick(30);                              // 0: held for the photo before, 1: for the info page
        press(at[i], !held ? span(1700000, 4500000) : held == 1 ? span(5300000, 9 * SEC) : span(50000, 350000));
        if (held < 2) { O->wish[O->wishes].number = held ? PAGE : 0; O->wish[O->wishes++].at = at[i]; }
    }
    // blows: most of them while something is going on
    uint64_t hit[24]; int hits = (int)pick(24);
    for (int i = 0; i < hits; i++) { hit[i] = pick(4) ? look[pick((uint32_t)looks)] + span(0, 100 * SEC) : span(0, TROUBLE); if (hit[i] >= TROUBLE) hit[i] = TROUBLE - SEC; }
    qsort(hit, (size_t)hits, sizeof hit[0], by_time);
    for (int i = 0; i < hits; i++) {
        static const struct { char kind; int end; } BLOW[] = { { 'c', END_CUT }, { 'r', END_RESET }, { 'x', END_CRASH } }; uint32_t k = pick(3);
        if (strchr(kinds, BLOW[k].kind)) { W->strike[W->strikes].at = hit[i]; W->strike[W->strikes++].end = BLOW[k].end; }
    }
    window('b', 3, &W->busy_from, &W->busy_to, 600 * SEC, 2 * DAY);                  // the panel stays busy
    window('h', 6, &W->hang_from, &W->hang_to, 600 * SEC, 2 * DAY);                  // its driver hangs
    window('t', 4, &W->arm_from, &W->arm_to, 600 * SEC, 2 * DAY);                    // no timer
    window('p', 4, &W->pin_from, &W->pin_to, 600 * SEC, 2 * DAY);                    // no button
    window('s', 5, &W->cfg_from, &W->cfg_to, 60 * SEC, DAY);                         // the settings cannot be read
    window('l', 3, &W->low_from, &W->low_to, HOUR, 3 * DAY);                         // battery low
    window('a', 6, &W->crash_from, &W->crash_to, HOUR, 2 * DAY);                     // each start crashes after a while
    W->crash_after = span(20000, pick(2) ? SEC : 100 * SEC); if (!W->crash_to) W->crash_after = 0;
    // The program crashes whatever it does, and nothing can wake the chip: then there is no way to rest at all, and this one goes on starting. So the crashes end before that
    uint64_t all = W->crash_from; if (W->arm_from > all) all = W->arm_from; if (W->pin_from > all) all = W->pin_from;
    if (all < W->crash_to && all < W->arm_to && all < W->pin_to) W->crash_to = all;
    window('u', 2, &W->bad_from, &W->bad_to, HOUR, 2 * DAY); W->bad_photo = W->bad_to ? PHOTO_MARK + 1 + pick(6) : 0;       // a photo cannot be read
    uint64_t when = span(ALONE, TROUBLE); uint32_t bit = pick(1u << 30), in = 1 + pick(3);
    if (may('f', 2)) { W->chance_in = (int)in; W->chance = bit; W->chance_at = when; }                       // one bit is read wrong once, or has changed for good in the photo index
    // two that came later, with random numbers of their own, so that the life of a seed is still the same without them
    uint32_t kept = O->rnd; O->rnd = seed * 2246822519u + 7; pick(2); pick(2);
    window('g', 8, &W->gone_from, &W->gone_to, 60 * SEC, DAY);                       // the settings look erased
    uint64_t old = span(0, TROUBLE); uint32_t sector = pick(16 + CFG_SIZE / 4096);
    if (may('w', 4)) {                                         // a sector of the photo index or of the settings takes nothing any more, for good
        W->worn = sector < 16 ? PHOTOS_OFFSET / 4096 + sector : CFG_OFFSET / 4096 + sector - 16; W->worn_from = old; W->worn_erases = old % 2;
        if (W->verbose) printf("  sector %u of the %s is worn out from %.0f s on%s\n", (unsigned)(sector < 16 ? sector : sector - 16), sector < 16 ? "index" : "settings", old / 1e6, W->worn_erases ? ", but can be erased" : "");
    }
    // the same once more, for those that came still later: a bit of the settings has changed for good; and how exactly the slow clock runs. (And what a blow leaves behind in the flash)
    O->rnd = seed * 3266489917u + 5; pick(2); pick(2);
    when = span(0, TROUBLE); bit = pick(1u << 30);
    if (may('k', 4) && !W->chance_in) { W->chance_in = 4; W->chance = bit; W->chance_at = when; }
    W->ppm = (int)pick(6001) - 3000;
    W->noise = seed * 668265263u | 1;
    O->rnd = kept;
    press(TROUBLE + HOUR + 300 * SEC, 200000);                 // and once more: if the button could not be switched on for the last sleep, the frame notices within an hour that it can again
}

// ---- looking back ----
static void tell(uint64_t until)                                // the life of the frame up to then, for a person who looks for the reason
{
    printf("  life of seed %u until %.0f s:", (unsigned)O->seed, until / 1e6);
    for (uint64_t t = 0; ; ) {
        uint64_t next = until; char what[80] = "";
        #define AT(when, ...) do { uint64_t a_ = (when); if (a_ > t && a_ < next) { next = a_; snprintf(what, sizeof what, __VA_ARGS__); } } while (0)
        for (int i = 0; i < W->pics; i++) if (PHOTO(i)) AT(W->pic[i].at, "[%d]", PHOTO(i)); else AT(W->pic[i].at, "[page]");
        for (uint32_t q = 1; q < O->next; q++) { AT(O->p[q].since, "+%u", (unsigned)q); AT(O->p[q].gone, "-%u", (unsigned)q); }
        for (int i = 0; i < O->wishes; i++) if (O->wish[i].number == PAGE) AT(O->wish[i].at, "info"); else if (O->wish[i].number) AT(O->wish[i].at, "show %u", (unsigned)O->wish[i].number); else AT(O->wish[i].at, "back");
        for (int i = 0; i < O->anews; i++) AT(O->anew[i], "sorted");
        for (int i = 0; i < W->starts; i++) if (W->start[i].end != END_SLEEP) AT(W->start[i].at + W->start[i].awake, "(%s)", (const char *[])END_NAMES[W->start[i].end]);
        if (next == until) break;
        printf(" %s", what); t = next;
    }
    printf("\n");
}
// A long press asks for the photo before. So does the rest of a very long one, if the frame has started in the middle of it and has seen no more
static bool asked_back(int w)
{
    if (O->wish[w].number != PAGE) return !O->wish[w].number;
    for (int k = 0; k < W->starts; k++) { uint64_t end = W->start[k].at + W->start[k].awake; if (W->start[k].end != END_SLEEP && end > O->wish[w].at && end < O->wish[w].at + 9 * SEC) return true; }
    return false;
}
static bool on_at(uint32_t n, uint64_t t) { return O->p[n].since && O->p[n].since < t && (O->p[n].state == ON || (O->p[n].gone && O->p[n].gone > t)); }
// From outside nobody sees why a photo comes again: because a new round has begun, because somebody asked for it, or because its last refresh could not be
// recorded. So all explanations that are possible so far are followed, and it is an error when none is left.
#define SET(name, n) uint64_t name[((n) + 63) / 64]
#define HAS(s, i) ((s)[(i) / 64] >> (i) % 64 & 1)
#define PUT(s, i) ((s)[(i) / 64] |= 1ull << (i) % 64)
typedef struct { SET(seen, MAX); SET(later, MAX); SET(used, 640); uint32_t again; bool loose; } why_t;     // later: shown since the photos were sorted (loose: that may have begun a round)
#define WHYS 20000
static why_t now_[WHYS], then_[WHYS]; static int n_now, n_then;
static bool within(const uint64_t *a, const uint64_t *b, int n) { while (n--) if (a[n] & ~b[n]) return false; return true; }
static void possible(why_t h)                                   // of two that differ only in the wishes they have used up, the one that needs fewer explains everything the other one does
{
    const int n = sizeof h.used / sizeof h.used[0];
    for (int i = 0; i < n_then; i++) {
        why_t *o = &then_[i];
        if (memcmp(o->seen, h.seen, sizeof h.seen) || memcmp(o->later, h.later, sizeof h.later) || o->again != h.again || o->loose != h.loose) continue;
        if (within(o->used, h.used, n)) return;
        if (within(h.used, o->used, n)) { *o = h; return; }
    }
    EXPECT(n_then < WHYS, "the observer cannot follow so many explanations");
    then_[n_then++] = h;
}
static uint32_t missing(const why_t *h, uint64_t before, uint64_t t)       // a photo that should have been shown before any other comes again
{
    for (uint32_t q = 1; q < O->next; q++)
        if (!HAS(h->seen, q) && on_at(q, before) && on_at(q, t) && !(W->bad_photo == PHOTO_MARK + q && t >= W->bad_from && t < W->bad_to + 20 * SEC)) return q;
    return 0;
}
static void rounds(void)
{
    int e = 0; uint64_t before = 0; uint32_t last = 0; bool page = false, page_again = false;   // the button leads from a page back to the photo that was there before it
    memset(now_, 0, sizeof now_[0]); n_now = 1;
    for (int i = 0; i < W->pics; i++) {
        uint32_t p = (uint32_t)PHOTO(i), q = 0; uint64_t t = W->pic[i].at;
        bool lost = false;                                      // no time to record it: it is drawn once more
        for (int k = 0; k < W->starts; k++) { const start_t *s = &W->start[k]; uint64_t end = s->at + s->awake; lost |= t >= s->at && t <= end + 20 * SEC && s->end != END_SLEEP && (t > end || end - t < 3 * SEC); }
        if (!p) {                                               // a page of the frame: when somebody has held the button, or when it has no photo it can show
            bool there_ = false; for (q = 1; q < O->next; q++) there_ |= on_at(q, t - 25 * SEC) && on_at(q, t) && W->bad_photo != PHOTO_MARK + q;
            if (there_ && !page_again) {
                int w = 0; while (w < O->wishes && !(O->wish[w].number == PAGE && O->wish[w].at < t)) w++;
                if (w == O->wishes) tell(t + 1);
                EXPECT(w < O->wishes, "a page at %.0f s that nobody has asked for", t / 1e6); O->wish[w].at = UINT64_MAX;
            }
            page = true; page_again = lost; continue;
        }
        EXPECT(p < O->next, "a photo nobody has sent: %u", (unsigned)p);
        bool deleted = O->p[p].over && O->p[p].over < t - 18300000;            // before its drawing began
        if (deleted) tell(t + 1);
        EXPECT(!deleted, "photo %u was deleted at %.0f s, but drawn at %.0f s", (unsigned)p, O->p[p].over / 1e6, t / 1e6);
        for (; e < O->anews && O->anew[e] <= t; e++) {
            n_then = 0;
            for (int k = 0; k < n_now; k++) for (int began = 0; began <= now_[k].loose; began++) {      // began: the time before this one has begun a round, and nothing has shown that yet
                why_t h = now_[k]; if (began) memcpy(h.seen, h.later, sizeof h.seen);
                h.loose = true; memset(h.later, 0, sizeof h.later); if (O->first[e] == last) PUT(h.later, last);      // on the screen, and the first of the new order: that was its turn
                possible(h);
            }
            memcpy(now_, then_, sizeof now_[0] * (size_t)n_then); n_now = n_then;
        }
        n_then = 0;
        for (int k = 0; k < n_now; k++) {
            why_t h = now_[k], g; PUT(h.later, p);
            if (!HAS(h.seen, p)) { PUT(h.seen, p); if (lost) h.again = p; possible(h); continue; }
            for (int any = 0; any < 2; any++)
                for (int w = 0; w < O->wishes; w++) if (!HAS(h.used, w) && O->wish[w].at < t && (any ? asked_back(w) : O->wish[w].number == p)) { g = h; PUT(g.used, w); if (lost) g.again = p; possible(g); break; }
            if (h.again == p || (page && p == last)) { g = h; g.again = lost ? p : 0; possible(g); }
            if (h.loose) { g = h; memcpy(g.seen, h.later, sizeof g.seen); g.loose = false; if (lost) g.again = p; possible(g); }
            uint32_t m = missing(&h, before, t);
            if (m) { q = m; continue; }
            g = h; memset(g.seen, 0, sizeof g.seen); PUT(g.seen, p); if (lost) g.again = p; possible(g);
        }
        if (!n_then) tell(t + 1);
        EXPECT(n_then, "photo %u came again at %.0f s, but photo %u had not been shown yet (there since %.0f s)", (unsigned)p, t / 1e6, (unsigned)q, O->p[q].since / 1e6);
        memcpy(now_, then_, sizeof now_[0] * (size_t)n_then); n_now = n_then; before = t; last = p; page = page_again = false;
    }
}
static void one(uint32_t seed, const char *kinds)
{
    plan(seed, kinds); computer = at_the_end;
    run_until_asleep(TROUBLE + 120 * SEC, TROUBLE + 1800 * SEC); sound();
    int n = 0, sure = 0; for (uint32_t k = 1; k < O->next; k++) { n += O->p[k].state == ON || O->p[k].state == PERHAPS || O->p[k].state == PERHAPS_GONE; sure += O->p[k].state == ON; }
    uint64_t from = TROUBLE + 2 * HOUR, quiet = (O->interval ? O->interval : 7200) * SEC * (uint64_t)(2 * n + 2); if (quiet < 2 * DAY) quiet = 2 * DAY; if (quiet > 40 * DAY) quiet = 40 * DAY;
    uint64_t end = from + quiet;
    if (O->interval) W->most = W->starts + (int)(quiet / SEC / O->interval) + 300;
    if (W->most > 2990) W->most = 2990;
    EXPECT(W->sleeping, "half an hour after the last trouble it does not sleep");
    plug(end, end + 300 * SEC, COMPUTER); press(end + 10 * SEC, 200000); press(end + 90 * SEC, 200000); run(end + 300 * SEC);
    sound();
    EXPECT(W->step == 1000, "it does not answer the computer after the quiet time");
    rounds();
    sum_t a = sum(ALONE, TROUBLE), b = sum(from, end);
    int got = pictures(from, end), want = O->interval ? (int)(quiet / SEC / O->interval) : 0;
    bool settings_sure = !*O->maybe;
    int more = 1 + want * 3 / 1000;                             // for a clock that is not exact
    if (sure > 1 && settings_sure) EXPECT(got >= want - more && got <= want + more, "%d pictures in the quiet time instead of %d", got, want);
    EXPECT(b.longest < 25, "awake for %.1f s in the quiet time", b.longest);
    double day[15] = { 0 }, worst = 0;
    for (int i = 0; i < W->starts; i++) if (W->start[i].at < TROUBLE) day[W->start[i].at / DAY] += W->start[i].alone / 1e6;
    for (int i = 0; i < 14; i++) if (day[i] > worst) worst = day[i];
    SAID("  worst day %5.0f s awake without a computer;", worst);
    char t[80]; snprintf(t, sizeof t, "%u: %d photos of %u, %d visits, %d blows", (unsigned)seed, n, (unsigned)O->next - 1, O->visits, W->strikes);
    report(t, a);
}
int main(int n, char **v)
{
    int bad = 0, k = 1; const char *kinds = "crxbhtpslaufgwk";
    if (k < n && !strcmp(v[k], "-v")) { verbose = true; k++; }
    if (k + 1 < n && !strcmp(v[k], "-only")) { kinds = v[k + 1]; k += 2; }
    uint32_t from = k < n ? (uint32_t)atoi(v[k]) : 1, to = k + 1 < n ? (uint32_t)atoi(v[k + 1]) : from;
    for (uint32_t s = from; s <= to; s++) {
        fflush(stdout);
        pid_t p = fork(); int st;
        if (!p) { one(s, kinds); fflush(stdout); _exit(0); }
        waitpid(p, &st, 0);
        if (st) { bad++; printf("  FAILED: seed %u\n", (unsigned)s); }
    }
    printf(bad ? "CHANCE: %d of %u FAILED\n" : "chance: %d failures in %u lives of a frame\n", bad, (unsigned)(to - from + 1));
    return bad != 0;
}
