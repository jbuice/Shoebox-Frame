// SPDX-License-Identifier: MIT
// Random lives of a frame. For two weeks somebody sends, deletes and sorts photos, changes the settings, wants to see this photo or the one before, and presses the button. Meanwhile everything goes wrong
// that the simulated board has to offer, mostly at the worst moments: just after a start, around the end of a picture change, while the frame answers a request. Then comes a quiet time.
//
// The judge does not know how the firmware decides anything. He knows what the owner was promised (docs/DESIGN.md, section 1), and he sees what the owner sees: the panel, the answers over USB, the time.
//   - No photo comes again by itself before all others have been on the panel. That one of them cannot be read is no excuse.
//   - A photo on the panel is the one that was sent, bit by bit, and nobody had deleted it. A page has a reason. After a new order the photos come in that order.
//   - What was answered is true and stays true: which photos there are, their order, the settings. "Not confirmed" means one of two, and from the next answer on it is that one.
//   - On battery every waking period ends: 240 seconds after the last press or the last computer, 600 after the start, and then only the picture that is being drawn is finished. After 725 whatever happens.
//     Much sooner if nobody has pressed the button. And in any 24 hours there is a limit for the time in which the processor runs, and one of its own for light sleep (a_day).
//   - In the quiet time everything works again, first of all the changes that come by themselves, without anybody's help. Nothing is left of a deleted photo, neither on the screen nor in the flash.
// Where he cannot know what the frame knows (the power fails in the moment in which a picture is complete) he follows both ways, until one of them is impossible. The same where the frame cannot know what the
// panel shows: a panel that was dead for a moment, has not heard the picture or the command to draw it, and then is ready like one that was only slow (docs/DESIGN.md, section 10).
// usage: chance [-v] [-early] [-only KINDS] FROM TO|NAME|famous       the lives with these numbers, or one that has a name, or all of those (see FAMOUS). KINDS: the letters of what may go wrong (see trouble),
//   "-" = nothing
//   -early: moreover one start in two to six comes to grief before a tenth of a second of the program is over, all these two weeks: a crash, a reset, a brown-out, or the loader hangs
//
// Some lives are known to fail as long as the settings are stored like in version 1.4.0, in three places of which two have to agree, and no photo is lost in them: 666, 3105, 3139, and with -early 311 and 666.
//   One of the three places is in trouble for hours. Before that is over and the frame can put it right, a second place is damaged as well. Now nobody knows the settings, and the frame says so
//   (docs/DESIGN.md, section 10: two of three are damaged at the same time). at_risk allows that only while something is being saved.
#include "story.h"
#include <stdarg.h>

#define NEVER UINT64_MAX
#define TROUBLE (14 * DAY)
#define MOST 64                                                  // photos are numbers from 1 to 63, and none is sent again under the same number
#define ONE(n) (1ull << (n))
#define DRAWS 18500000ull                                        // from the decision for a photo until it is complete, at most: 17.88 s for the refresh, and what comes before ...
#define REFRESH 17880000ull                                      // ... which nobody can see
enum { PRESS = 1, BACK = 2, PAGE = 4, NAMED = 8, NEXT = 16, FINGER = 32, MIXED = 64 };      // what somebody has asked for. FINGER: with the button, and if the frame starts in the middle of it, it sees something shorter. MIXED: whether the order is mixed
enum { NO_LIST = 1, NO_PICTURE = 2, NO_SETTINGS = 4, NO_PANEL = 8, STUCK = 16, OTHER = 32, NO_WAY = 64 };           // what did not work. NO_WAY: the timer or the button cannot be set for a deep sleep
typedef struct { int v[6]; } set_t;                              // interval, shuffle, battery_mark, daily_at, time zone, name
static const char *const KEY[] = { "interval", "shuffle", "battery_mark", "daily_at" };
typedef struct {
    uint32_t rnd, seed; char kinds[40]; bool told, quiet;
    uint64_t saving; bool risked;                                // the settings are being saved since then, 0 = not. risked: see at_risk
    struct { uint32_t id; uint64_t sent, sure, doubt, last, gone; } p[MOST]; int sent;     // perhaps there from `sent` on, certainly from `sure` to `doubt`, certainly not from `gone` on. last: when it was last to be deleted
    struct { uint64_t from, to; uint8_t what, photo; } wish[1000]; int wishes;
    struct { uint64_t from, to; uint8_t n, in[MOST]; bool maybe, turn; } order[60]; int orders;       // turn: the first one was on the screen
    uint8_t line[6][MOST]; int line_n[6], lines;                 // the list has one of these orders
    set_t may[16]; int mays;                                     // the settings are one of these; 0: nobody has asked yet
    struct { uint64_t from, to; int what; } dark[300]; int darks;
    struct { uint64_t from, to; } held[40]; int helds;           // for the loader
    uint64_t flat; int visits, blows;                            // flat: until then the battery cannot be measured
    double nobody; int came;                                     // seconds of the quiet time in which nobody was there, and the pictures that came in them
    struct { uint64_t at; char text[28]; } tale[480]; int tales;
} own_t;
_Static_assert(sizeof(own_t) <= sizeof((world_t *)0)->own, "own");
#define O ((own_t *)(void *)W->own)
static uint32_t pick(uint32_t n) { uint32_t x = O->rnd; x ^= x << 13; x ^= x >> 17; x ^= x << 5; O->rnd = x; return x % n; }
static uint64_t before_(uint64_t t, uint64_t us) { return t > us ? t - us : 0; }
static uint64_t span(uint64_t from, uint64_t to) { return from + (uint64_t)((double)pick(1u << 30) / (1u << 30) * (double)(to - from)); }

// ---- for a person who looks for the reason ----
static void mark(uint64_t at, const char *fmt, ...) { va_list a; va_start(a, fmt); O->tale[O->tales % 480].at = at; vsnprintf(O->tale[O->tales++ % 480].text, 28, fmt, a); va_end(a); }
static int by_time(const void *a, const void *b) { uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b; return x < y ? -1 : x > y; }
static void life(void)
{
    if (O->told) return;
    O->told = true; int n = O->tales < 480 ? O->tales : 480, k = 0; qsort(O->tale, (size_t)n, sizeof O->tale[0], by_time);
    if (W->worn) printf("  from %.0f s on sector %x takes nothing%s\n", W->worn_from / 1e6, (unsigned)W->worn, W->worn_erases ? ", but it can be erased" : "");
    printf("  life %u:", (unsigned)O->seed); for (int i = 0; i < n; i++) if (O->tale[i].at + 3 * DAY > W->now && O->tale[i].at < W->now + 60 * SEC && i > n - 160) printf("%s%.1f %s", k++ % 8 ? " | " : "\n    ", O->tale[i].at / 1e6, O->tale[i].text);
    printf("\n");
}
#define RULE(ok, ...) do { if (!(ok)) { life(); EXPECT(ok, __VA_ARGS__); } } while (0)

// ---- what goes wrong ----
static void dark(uint64_t from, uint64_t to, int what) { RULE(O->darks < 300, "too much goes wrong"); O->dark[O->darks].from = from; O->dark[O->darks].to = to; O->dark[O->darks++].what = what; }
static bool was_dark(uint64_t from, uint64_t to, int what) { for (int i = 0; i < O->darks; i++) if (O->dark[i].what & what && O->dark[i].from < to && O->dark[i].to > from) return true; return false; }
static void blow(char kind, uint64_t at)
{
    if (W->strikes == 64) return;
    W->strike[W->strikes].at = at; W->strike[W->strikes++].end = kind == 'c' ? END_CUT : kind == 'r' ? END_RESET : kind == 'x' ? END_CRASH : END_LIMIT; O->blows++; mark(at, "!%c", kind);
}
static void flash_lies(char kind, uint64_t from, uint64_t to)     // i: the list of photos, s: the settings, p: the pictures. All of it or a part
{
    const uint32_t part = pick(4), any = pick(1u << 20); uint32_t at = PHOTOS_OFFSET, n = 0x10000; const int what = 1 + (int)pick(4), after = pick(4) ? 0 : (int)pick(60), times = pick(4) ? 0 : 1 + (int)pick(30);
    if (kind == 'i') { if (part > 1) n = part * 0x1000 - 0x1000, at += any % (0x10000 / n) * n; }
    else if (kind == 's') { at = CFG_OFFSET; n = CFG_SIZE; if (part > 1) n = 0x1000, at += any % 3 * n; }
    else { at += n; n = 404 * 0x8000; }
    if (W->lies == 8) return;
    world_lie(from, to, at, n, what); W->lie[W->lies - 1].after = after; W->lie[W->lies - 1].times = times; dark(from, to, kind == 'i' ? NO_LIST : kind == 's' ? NO_SETTINGS : NO_PICTURE);
    mark(from, "%c %s %x+%x %.0fs %d/%d", kind, (const char *[]){ "blank", "noise", "error", "dead" }[what - 1], (unsigned)at, (unsigned)n, (to - from) / 1e6, after, times);
}

// The settings are in three places, and two have to agree. The only way to lose them (docs/DESIGN.md, section 10): one place is in trouble, somebody saves some settings, and just then there is a second one in
// trouble, or the saving is cut off. That counts until the frame names its settings again
static void at_risk(uint64_t to, bool cut)
{
    int before = 0, during = cut;
    for (uint32_t at = CFG_OFFSET; at < CFG_OFFSET + CFG_SIZE; at += 4096) {
        uint64_t since = at / 4096 == W->worn ? W->worn_from : NEVER;
        for (int i = 0; i < W->lies; i++) if (W->lie[i].from < since && W->lie[i].to > O->saving && W->lie[i].at < at + 4096 && W->lie[i].at + W->lie[i].n > at) since = W->lie[i].from;
        before += since < O->saving; during += since < to;
    }
    if (before && during > 1) { O->risked = true; mark(O->saving, "settings at risk"); }
    O->saving = 0;
}

// The frame takes something for the picture on the screen that is not there, and it cannot know better: see deemed (world.h)
static bool mistaken(void) { return W->deems && W->deemed[W->deems - 1].at <= W->now && (!W->pics || W->pic[W->pics - 1].missed || W->pic[W->pics - 1].at < W->deemed[W->deems - 1].at); }
static bool on_screen(int n) { return W->panel.screen == PHOTO_MARK + (uint32_t)n || (mistaken() && W->deemed[W->deems - 1].photo == PHOTO_MARK + (uint32_t)n); }

// ---- the computer: what the page does, at random ----
static bool said(const char *text) { return memmem(answer, (size_t)answer_len, text, strlen(text)); }
static bool there(int n, uint64_t from, uint64_t to) { return O->p[n].sure <= from && O->p[n].doubt > to; }
static bool perhaps(int n, uint64_t at) { return O->p[n].sent <= at && O->p[n].gone > at; }
typedef enum { NO, PERHAPS, YES } sure_t;
static sure_t done(int s, bool right, const char *what)           // what a status says about a change. right: nothing is wrong with the request
{
    RULE(s < 1 || s > 5 || !right, "%s is answered with %d, and nothing is wrong with it", what, s);
    return !s ? YES : s < 0 || s == 6 || s == 10 ? PERHAPS : NO;
}
static void ask_for(uint64_t from, uint64_t to, int what, int photo) { RULE(O->wishes < 1000, "too many wishes"); O->wish[O->wishes].from = from; O->wish[O->wishes].to = to; O->wish[O->wishes].what = (uint8_t)what; O->wish[O->wishes++].photo = (uint8_t)photo; }
static int look_at_list(uint32_t id[], int no[])                  // how many; less than 0: there is no answer that says it
{
    const int n = list_if(id, no); const uint64_t t = W->now; uint64_t in = 0; if (n < 0) return n;
    for (int i = 0; i < n; i++) if (!no[i]) {                     // what belongs to this photo cannot be read just now, it has only its number
        for (int k = 1; k <= O->sent; k++) if (O->p[k].id == id[i]) no[i] = k;
        RULE(was_dark(before_(t, SEC), t, NO_PICTURE), "nothing is wrong with the pictures, but the list knows nothing about one of them"); if (!no[i]) return -1;
    }
    for (int i = 0; i < n; i++) {
        const int k = no[i]; RULE(k > 0 && k <= O->sent && O->p[k].sent != NEVER, "the list has a photo that %s: %d", k > 0 && k <= O->sent ? "was refused" : "nobody has sent", k);
        RULE(O->p[k].gone > t, "photo %d is in the list again, but it was not there any more", k); RULE(!(in & ONE(k)), "photo %d is in the list twice", k);
        RULE(!O->p[k].id || O->p[k].id == id[i], "photo %d has another number now", k); in |= ONE(k); O->p[k].id = id[i];
    }
    for (int k = 1; k <= O->sent; k++)
        if (in & ONE(k)) { if (!there(k, t, t)) { O->p[k].sure = t; O->p[k].doubt = O->p[k].last = NEVER; } }
        else { RULE(!there(k, t, t), "photo %d is no longer in the list, and nobody has deleted it", k); if (perhaps(k, t)) O->p[k].gone = t; }
    bool fits = !O->lines;
    for (int l = 0; l < O->lines; l++) {
        const uint8_t *a = O->line[l]; const int m = O->line_n[l]; int i = 0, j = 0;
        for (;; i++, j++) {
            while (i < m && !(in & ONE(a[i]))) i++;               // deleted since
            while (j < n && !memchr(a, no[j], (size_t)m)) j++;    // sent since
            if (i == m || j == n || a[i] != no[j]) break;
        }
        fits |= i == m && j == n;
    }
    if (!fits) for (int l = 0; l <= O->lines; l++) { printf("  %s:", l < O->lines ? "it should be" : "there is"); for (int i = 0; i < (l < O->lines ? O->line_n[l] : n); i++) printf(" %d", l < O->lines ? O->line[l][i] : no[i]); printf("\n"); }
    RULE(fits, "the photos have another order than the one that was confirmed");
    O->lines = 1; O->line_n[0] = n; for (int i = 0; i < n; i++) O->line[0][i] = (uint8_t)no[i];
    return n;
}
static void look_at_info(void)
{
    if (ask(1, NULL, 0)) return;
    const uint64_t t = W->now; int least = 0, most = 0; for (int k = 1; k <= O->sent; k++) { least += there(k, t, t); most += perhaps(k, t); }
    if (said("\"settings_ok\":true")) {
        const char *z = memmem(answer, (size_t)answer_len, "\"zone\":[", 8), *n = memmem(answer, (size_t)answer_len, "\"name\":\"N", 9);
        const set_t is = { { (int)number(KEY[0]), (int)number(KEY[1]), (int)number(KEY[2]), (int)number(KEY[3]), z ? atoi(z + 8) : -999, n ? atoi(n + 9) : -1 } };
        int k = 0; while (k < O->mays && memcmp(&O->may[k], &is, sizeof is)) k++;
        if (k == O->mays && k) for (int i = 0; i < k; i++) { const int *v = O->may[i].v; printf("  may be: interval %d shuffle %d mark %d daily %d zone %d name N%d\n", v[0], v[1], v[2], v[3], v[4], v[5]); }
        RULE(k < O->mays || !O->mays, "the frame names other settings than the ones that were confirmed: interval %d shuffle %d mark %d daily %d zone %d name N%d", is.v[0], is.v[1], is.v[2], is.v[3], is.v[4], is.v[5]);
        O->may[0] = is; O->mays = 1; O->risked = false;
    } else RULE(!said("\"interval\":"), "the frame does not know its settings, but it names an interval");
    if (said("\"store\":\"ok\"")) RULE(number("photos") >= least && number("photos") <= most, "INFO says that there are %ld photos, it must be %d to %d", number("photos"), least, most);
    const uint32_t shown = (uint32_t)number("shown");
    if (said("\"busy\":false")) for (int k = 1; k <= O->sent; k++) if (O->p[k].id && O->p[k].id == shown) RULE(on_screen(k), "the frame says that photo %d is on the screen, but there is %x", k, (unsigned)W->panel.screen);
}
static void settings_become(sure_t s, int which, const set_t *to)
{
    if (s == NO) return;
    set_t old[16]; const int n = O->mays; memcpy(old, O->may, sizeof old); if (s == YES) O->mays = 0;
    for (int i = 0; i < n; i++) {
        for (int k = 0; k < 6; k++) if (which >> k & 1) old[i].v[k] = to->v[k];
        int k = 0; while (k < O->mays && memcmp(&O->may[k], &old[i], sizeof old[i])) k++;
        if (k == O->mays) { RULE(k < 16, "too many settings to follow"); O->may[O->mays++] = old[i]; }
    }
}
static void risk(uint64_t within)                                 // something happens while the next request is being answered
{
    static const char KIND[] = "crxlis"; const char k = KIND[pick(6)]; const uint64_t at = W->now + span(0, within), to = at + (pick(2) ? span(1000, SEC) : span(SEC, 60 * SEC));
    if (pick(8) || !strchr(O->kinds, k) || O->quiet) return;
    if (k == 'i' || k == 's') flash_lies(k, at, to); else blow(k, at);
}
static void send_one(void)
{
    const int n = O->sent + 1; if (n == MOST) return;
    O->sent = n; int s = upload_begin((uint32_t)n); if (!s) s = upload_data((uint32_t)n);
    if (s) { done(s, true, "a photo"); return; }
    risk(600000); if (!connected()) return;
    const uint64_t t = W->now; O->p[n].sent = t; s = upload_end((uint32_t)n); const uint32_t id = s ? 0 : rd32(answer); const sure_t is = done(s, s != 5 || !was_dark(t, W->now, NO_PICTURE), "a photo");      // 5: it is not in the flash as it was sent
    mark(t, "+%d%s", n, is == YES ? "" : is == NO ? " refused" : " ?");
    if (is == YES) { O->p[n].sure = W->now; O->p[n].id = id; } else if (is == NO) O->p[n].sent = NEVER;
}
static void delete_all(void)
{
    const uint64_t t = W->now; for (int c = 1; c <= O->sent; c++) if (perhaps(c, t)) { if (O->p[c].doubt > t) O->p[c].doubt = t; O->p[c].last = t; }
    const int s = ask(0x32, "ERASE-ALL-PHOTOS", 16); const sure_t is = done(s, true, "delete all"); mark(t, "delete all %d", s);
    for (int c = 1; c <= O->sent && is != PERHAPS; c++) if (O->p[c].last == t) { if (is == YES) O->p[c].gone = W->now; else O->p[c].doubt = O->p[c].last = NEVER; }
}
static void leave_a_while(void)                                   // often until about the end of the picture change that is going on
{
    const uint64_t t = W->panel.done;
    if (t > W->now + 60000 && pick(2)) pause_us(t - W->now - 50000 + span(0, 400000)); else if (pick(3)) pause_us(span(0, pick(6) ? 3 * SEC : 40 * SEC));
}
static void act(void)
{
    uint8_t b[4 * MOST] = { 0 }; uint32_t id[404]; int no[404], n, s, many = 0; uint64_t t = W->now; for (int k = 1; k <= O->sent; k++) many += perhaps(k, t);
    uint32_t what = pick(40); if (what < 12 && many > 9) what = 12;
    if (what < 12) { for (n = 1 + (int)pick(3); n-- && connected();) send_one(); return; }
    if (what < 32 || what == 38) {
        if ((n = look_at_list(id, no)) <= 0) return;
        const int i = (int)pick((uint32_t)n), k = no[i]; risk(150000); if (!connected()) return;
        t = W->now; wr32(b, id[i]);
        if (what < 20) {                                          // delete it
            if (O->p[k].doubt > t) O->p[k].doubt = t;
            O->p[k].last = t; s = ask(0x30, b, 4); const sure_t is = done(s, true, "DELETE"); mark(t, "-%d%s", k, is == YES ? "" : is == NO ? " refused" : " ?");
            if (is == YES) O->p[k].gone = W->now; else if (is == NO) O->p[k].doubt = O->p[k].last = NEVER;
        } else if (what < 24) {                                   // another order; often the one on the screen comes first, and it stays there
            for (int a = n - 1; a > 0; a--) { const int c = (int)pick((uint32_t)a + 1), y = no[a]; const uint32_t x = id[a]; id[a] = id[c]; id[c] = x; no[a] = no[c]; no[c] = y; }
            for (int a = 1; pick(2) && a < n; a++) if (W->panel.screen == PHOTO_MARK + (uint32_t)no[a]) { const int y = no[a]; const uint32_t x = id[a]; id[a] = id[0]; id[0] = x; no[a] = no[0]; no[0] = y; }
            RULE(O->orders < 58 && O->lines < 6, "too many orders"); const bool turn = on_screen(no[0]) && !(W->panel.done && W->panel.done < W->now);
            for (int a = 0; a < n; a++) wr32(b + 4 * a, id[a]);
            const int o = O->orders; O->order[o].from = t; O->order[o].to = t + 50000; O->order[o].n = (uint8_t)n; O->order[o].maybe = true; O->order[o].turn = turn;
            for (int a = 0; a < n; a++) O->order[o].in[a] = O->line[O->lines][a] = (uint8_t)no[a];
            O->orders++; O->line_n[O->lines++] = n; s = ask(0x31, b, 4 * n); const sure_t is = done(s, true, "REORDER"); mark(t, "sorted %d %d %d..%s", no[0], n > 1 ? no[1] : 0, n > 2 ? no[2] : 0, is == YES ? "" : is == NO ? " refused" : " ?");
            if (is == NO) { O->orders--; O->lines--; }
            else if (is == YES) { O->order[o].maybe = false; O->order[o].to = W->now; memmove(O->line[0], O->line[O->lines - 1], MOST); O->line_n[0] = n; O->lines = 1; }
            else { O->order[o + 1] = O->order[o]; O->order[o + 1].from = O->order[o + 1].to = W->now; O->orders++; }       // or only now
        } else if (what < 31) {                                   // show this one, the next one, the one before, the page about the frame
            const uint8_t which = what < 27 ? 0 : what == 27 ? 1 : what < 30 ? 2 : 3; memmove(b + 1, b, 4); b[0] = which;
            const int w = O->wishes; ask_for(t, t + 12 * SEC, (const int[]){ NAMED, NEXT, BACK, PAGE }[which], k); s = ask(0x40, b, 5); mark(t, "%s %d", (const char *[]){ "show", "next", "back", "info" }[which], which ? s : k);
            if (done(s, true, "SHOW") == NO) O->wishes--; else if (!s) O->wish[w].to = W->now;
        } else if (!pick(3)) delete_all();
    } else if (what < 37) {                                       // settings: some of them. Or the time, with another time zone
        static const int EVERY[] = { 0, 3600, 3600, 3600, 7200, 14400, 86400 }, ZONE[] = { 0, 60, -300, 345 };
        const set_t to = { { EVERY[pick(7)], (int)pick(2), (int)pick(2), (int)pick(1440), ZONE[pick(4)], (int)pick(1000) } }; const int which = what < 36 ? 1 + (int)pick(15) + (pick(2) ? 32 : 0) : 16; char text[120]; int l = 0;
        for (int k = 0; k < 4; k++) if (which >> k & 1) l += snprintf(text + l, sizeof text - (size_t)l, "%s=%d\n", KEY[k], to.v[k]);
        if (which & 32) l += snprintf(text + l, sizeof text - (size_t)l, "name=N%d", to.v[5]);
        risk(400000); if (!connected()) return;
        t = W->now; wr32(b, (uint32_t)(MIDNIGHT + t / SEC)); wr16(b + 4, (uint16_t)to.v[4]);
        set_t old[16]; const int olds = O->mays; memcpy(old, O->may, sizeof old); if (which & 2) ask_for(t, t + 12 * SEC, MIXED, 0);
        settings_become(PERHAPS, which, &to); O->saving = t; s = which == 16 ? ask(0x51, b, 12) : ask(0x50, text, l); at_risk(W->now, false); mark(t, "%s %d", which == 16 ? "time" : "settings", s);
        const sure_t is = done(s, true, "SETTINGS"); if (is != PERHAPS) { memcpy(O->may, old, sizeof old); O->mays = olds; settings_become(is, which, &to); }
    } else if (what == 37) {                                      // the installer wants to go into the loader. Nothing changes in this time
        b[0] = (uint8_t)(1 + pick(20)); if (ask(0x61, b, 1)) return;
        t = W->now; const uint64_t to = t + b[0] * SEC; const bool lets_go = pick(3) == 0; mark(t, "held %d s", b[0]);
        for (int k = 0; connected() && W->now + 500000 < to && !(lets_go && k == 2); k++) {
            const bool next = pick(2); memset(b, 0, 5); b[0] = 1; if (!next) O->saving = W->now;
            s = next ? ask(0x40, b, 5) : ask(0x50, "interval=0", 10); if (!next) at_risk(W->now, false); if (!s && next) ask_for(t, W->now, NEXT, 0); else if (!s) settings_become(YES, 1, &(set_t){ { 0 } });
            RULE(s >= 7 || s < 0 || was_dark(t, W->now, STUCK), "the frame is held for the loader, and it answers a change with %d", s);       // 8: safe mode. STUCK: its clock may jump
             pause_us(span(100000, 2 * SEC));
        }
        uint64_t until = W->now < to ? W->now : to; for (int i = 0; i < W->cables; i++) if (W->cable[i].from <= t && W->cable[i].to > t && W->cable[i].to < until) until = W->cable[i].to;       // whoever leaves ends it, also in the pause just now
        if (O->helds < 40 && !was_dark(t, W->now, STUCK)) { O->held[O->helds].from = t; O->held[O->helds++].to = until; }
        b[0] = 0; if (lets_go) ask(0x61, b, 1);
    } else if (pick(2)) { b[0] = 0; mark(t, "restart"); ask(0x60, b, 1); }
}
static void ask_again(void)                                       // the page does so when it does not know whether a photo has arrived
{
    for (int k = 1; k <= O->sent && connected(); k++) if (perhaps(k, W->now) && O->p[k].sure > W->now) {
        const int s = upload_end((uint32_t)k); RULE(s <= 0 || (s >= 6 && s <= 8) || s == 10, "somebody asks whether a photo has arrived, and the answer is %d", s);
        if (!s) O->p[k].sure = W->now; else if (s == 7 && said("no upload running")) O->p[k].gone = W->now;      // only this means that it is surely not stored (docs/PROTOCOL.md)
    }
}
static void visit(void)
{
    uint32_t id[404]; int no[404]; O->visits++; look_at_info();
    ask_again(); look_at_list(id, no);
    for (int k = (int)pick(12); k-- && connected();) { leave_a_while(); if (connected()) act(); if (!pick(3)) look_at_info(); }
    look_at_info(); look_at_list(id, no);
}

// ---- the judge ----
typedef struct { uint64_t seen, prev; uint8_t last; bool page, sorted; int rounds; } state_t;     // the photos that had their turn in this round, when the last drawing was decided, the last photo, whether the info page came after it, whether a new order has begun this round
typedef struct { state_t is, was; } way_t;                        // was: before the last picture. It is that again if the frame does not get to know that this one was complete
#define WAYS 8000                                                // each drawing of which nobody can know whether the frame knows it doubles them. The most so far is 1043, in early life 1174
static way_t now_[WAYS], then_[WAYS]; static int n_now, n_then;
static struct { int pic, deemed, start, order, line; bool inside, written; uint64_t at, before, blow, ordered; double longest, active, light; } J;        // at, before: when the last picture was complete, and the one before it

static bool same(const state_t *a, const state_t *b) { return a->seen == b->seen && a->prev == b->prev && a->last == b->last && a->page == b->page && a->sorted == b->sorted; }
static void add(state_t is, state_t was)
{
    for (int i = 0; i < n_then; i++) if (same(&then_[i].is, &is) && same(&then_[i].was, &was)) { if (is.rounds < then_[i].is.rounds) then_[i].is.rounds = is.rounds; return; }
    RULE(n_then < WAYS, "the judge cannot follow so many ways"); then_[n_then++] = (way_t){ is, was };
}
static void go(void) { memcpy(now_, then_, sizeof now_[0] * (size_t)n_then); n_now = n_then; n_then = 0; }
static void known(bool lost) { for (int k = 0; k < n_now; k++) { add(now_[k].is, now_[k].is); if (lost) add(now_[k].was, now_[k].was); } go(); }      // from now on the last picture has been, or perhaps not (lost)

static int meant(uint64_t us) { return us < 1500000 || us > 10 * SEC ? PRESS : us < 5 * SEC ? BACK : PAGE; }      // by holding the button so long
// Did somebody ask for this since the drawing before was decided? told: the panel was told to draw it
static bool asked(const state_t *s, int what, int photo, uint64_t told)
{
    for (int i = O->wishes - 1; i >= 0 && O->wish[i].from + 2 * DAY > s->prev; i--) {
        const uint64_t from = O->wish[i].from, to = O->wish[i].to; int w = O->wish[i].what; if (to < s->prev || from > told) continue;
        if (w & FINGER && was_dark(from, to, STUCK)) w |= PRESS | BACK | PAGE;       // its clock stood still: it has measured something shorter
        if (w & FINGER) for (int k = W->starts - 1; k >= 0 && W->start[k].at > from + 330000; k--) if (W->start[k].at < to) w |= meant(to - W->start[k].at) | meant(to - W->start[k].at + 400000);     // it has seen only the rest
        if (w & what && (!(what & NAMED) || O->wish[i].photo == photo)) return true;
    }
    return false;
}
static bool readable(int n, uint64_t from, uint64_t to) { return !was_dark(from, to, NO_PICTURE) && !(W->bad_photo == PHOTO_MARK + (uint32_t)n && W->bad_from < to && W->bad_to > from); }
// After a new order from the page the photos come in that order, for one round: -> the one whose turn it is, 0 = the judge cannot tell. p came; but: not counting this one
static int in_line(const state_t *s, uint64_t t, int p, int but)
{
    if (J.line < 0 || !s->sorted) return 0;
    const uint64_t from = O->order[J.line].from; bool clear = !was_dark(from, t, NO_PICTURE | NO_PANEL | NO_LIST) && !(W->bad_to > from && W->bad_from < t); uint64_t before = 0;
    for (int k = 1; k <= O->sent; k++) clear &= O->p[k].sent == NEVER || O->p[k].sent < from || O->p[k].sent > t;
    for (int i = 0; i < O->wishes; i++) if (O->wish[i].to > from && O->wish[i].from < t) { clear &= (O->wish[i].what & ~FINGER) == PRESS && O->wish[i].from > before + 40 * SEC; before = O->wish[i].from; }      // several presses skip photos
    if (!clear || J.blow > from) { J.line = -1; return 0; }
    for (int i = 0; i < O->order[J.line].n; i++) { const int k = O->order[J.line].in[i]; if (k != but && !(s->seen & ONE(k)) && (k == p || there(k, from, t))) return k; }
    return 0;
}
static void a_picture(const picture_t *c)
{
    const uint64_t t = c->at, told = c->missed ? c->from : t - REFRESH, begun = before_(told, DRAWS - REFRESH); const int p = (c->photo & 0xFF000000u) == PHOTO_MARK ? (int)(c->photo & 0xFFFFFF) : 0; uint64_t all = 0, may = 0; int late = 0;
    for (int k = 1; k <= O->sent; k++) { if (there(k, before_(begun, 4 * SEC), t)) all |= ONE(k); if (perhaps(k, begun)) may |= ONE(k); }
    if (c->missed) mark(t, "[%d not seen]", p); else if (p) mark(t, "[%d]", p); else mark(t, "[%s]", (const char *[]){ "info", "?", "notice", "welcome" }[c->page]);
    // what holds whatever has happened before
    for (int i = 0; i < O->helds; i++) RULE(told <= O->held[i].from || told >= O->held[i].to, "a picture change has begun at %.1f s, while the frame was held for the loader", told / 1e6);
    if (c->missed) ;                                              // nobody sees it
    else if (p) {
        RULE(p <= O->sent && O->p[p].sent < told, "photo %d is on the screen, and nobody has sent it", p); RULE(O->p[p].gone > begun, "photo %d is on the screen at %.1f s, and it was not there any more since %.1f s", p, t / 1e6, O->p[p].gone / 1e6);
        RULE(!c->wrong || (c->wrong < 1500 && was_dark(before_(begun, 90 * SEC), t, OTHER)), "photo %d is on the screen, but %d of its bytes are wrong", p, c->wrong);       // (the mark for a low battery. It was measured up to 90 s before)
        if (O->p[p].sure > t) O->p[p].sure = t;                   // there it is
        if (O->p[p].last < before_(begun, 15 * SEC)) { RULE(O->p[p].gone == NEVER, "photo %d was still there at %.1f s, 15 seconds after somebody wanted to delete it, and then it is gone", p, t / 1e6); O->p[p].doubt = O->p[p].last = NEVER; }
    } else if (c->page == PAGE_WELCOME) RULE(!all, "the page for a frame without photos, at %.1f s, but there are some", t / 1e6);
    else RULE(c->page == PAGE_INFO || c->page == PAGE_NOTICE, "nobody knows this page");
    // The frame may not know that this one is complete: a blow before that, or the panel does not say so, or the program does not look any more
    const bool lost = c->missed || J.blow > begun || was_dark(begun, t + 500000, NO_PANEL | STUCK), before = J.ordered > begun;       // before: a new order has come since it was decided
    for (int k = 0; k < n_now; k++) {
        const state_t s = now_[k].is; state_t g = s; g.prev = begun; const uint64_t me = ONE(p), left = all & ~s.seen;
        if (!p) {
            bool right = c->page == PAGE_WELCOME || (c->page == PAGE_INFO && asked(&s, PAGE, 0, told)); g.page = c->page == PAGE_INFO;
            for (int v = 0; c->page == PAGE_NOTICE && v < 2; v++) {    // the photo that it is about may have been deleted meanwhile, or only perhaps
                const uint64_t in = v ? may : all, due = in & ~s.seen ? in & ~s.seen : in & ~ONE(s.last) ? in & ~ONE(s.last) : in; bool one = false, other = false;
                for (int n = 1; n <= O->sent; n++) if (due & ONE(n)) { if (!readable(n, before_(begun, 6 * SEC), told)) one = true; else if (all & ONE(n)) other = true; }
                right |= one && !other;
            }
            if (right) add(g, s);
        } else {
            const bool back = asked(&s, BACK, 0, told), home = s.page && p == s.last && asked(&s, PRESS | NEXT | BACK, 0, told), wanted = asked(&s, NAMED, p, told) || back || home;
            g.last = (uint8_t)p; g.page = false;
            if (!(s.seen & me)) {
                const int turn = wanted || before ? 0 : in_line(&s, t, p, 0); const bool stays = turn && turn == s.last && !s.page && in_line(&s, t, p, turn) == p;      // its turn came while it was on the screen
                g.seen |= me;
                if (!turn || turn == p || stays) add(g, s); else late = turn;
                if (stays) { g.seen |= ONE(turn); add(g, s); }
                if (!left && p != s.last) { g.seen = me; g.sorted = false; g.rounds++; add(g, s); }      // it came when all others had been shown. Nobody can tell whether it is the last one of that round or the first one of the next
            } else if (wanted) add(g, s);
            if (s.seen & me && !left && (p != s.last || !(all & ~me))) { g.seen = me; g.sorted = false; g.rounds++; add(g, s); }        // a new round
        }
        if (lost) add(s, s);
        if (before) { g = s; g.prev = begun; if (p) g.last = (uint8_t)p; g.page = !p && c->page == PAGE_INFO; add(g, s); }
    }
    if (!n_then) {
        int q = 0; for (int k = 1; k <= O->sent; k++) if (all & ~now_[0].is.seen & ONE(k)) q = k;
        RULE(p || c->page != PAGE_INFO, "the info page at %.1f s, and nobody has asked for it", t / 1e6); RULE(p, "the frame says at %.1f s that the next photo cannot be read, but %s", t / 1e6, q ? "it can" : "there is none");
        RULE(!late, "photo %d at %.1f s, but by the order that was confirmed it is the turn of photo %d", p, t / 1e6, late);
        RULE(!q, "photo %d came again at %.1f s before all others had been shown: photo %d is there since %.1f s", p, t / 1e6, q, O->p[q].sure / 1e6);
        RULE(false, "photo %d was the last one of a round, and at %.1f s it is the first one of the next", p, t / 1e6);
    }
    go(); J.before = J.at; J.at = t; J.written = false;
}
// The last picture before a new order, if it may be that its change was still under way when the order came: then that photo counts as shown in the new round (docs/DESIGN.md, section 6). Under way means until the panel
// has been switched off again. That takes a tenth of a second, and the frame looks a little later; the judge cannot know which of the two came first. Only a panel that is in trouble just then keeps the frame busy for
// longer, until the watch of the display ends that start, 76 seconds after the photo was decided. Without such trouble, or if a start has ended since, the change is over, and the photo has to come again
static const picture_t *under_way(uint64_t from, uint64_t to)
{
    const picture_t *c = NULL;
    for (int i = 0; i < J.pic; i++) if (!W->pic[i].missed && W->pic[i].at <= to) c = &W->pic[i];
    for (int i = 0; i < J.deemed; i++) if (W->deemed[i].at <= to && (!c || W->deemed[i].at > c->at)) c = &W->deemed[i];
    if (!c || c->at + 300000 > from) return c;
    return J.inside && W->start[J.start].at < c->at && was_dark(c->at, c->at + 300000, NO_PANEL) && from < (c->missed ? c->from : c->at - REFRESH) + 76 * SEC ? c : NULL;
}
static void an_order(int o)
{
    const uint64_t from = O->order[o].from, to = O->order[o].to; const int first = O->order[o].in[0]; const picture_t *c = under_way(from, to);
    // A drawing may have failed since the last picture, or before it. Then the frame does not know what is on the screen, or what was there until then, and nothing has its turn by that
    const bool failed = J.blow > J.at || was_dark(J.at, to, NO_PANEL | STUCK), failed_before = J.blow > J.before || was_dark(J.before, J.at, NO_PANEL | STUCK);
    for (int k = 0; k < n_now; k++) {
        const state_t s = now_[k].is; state_t r = s, w = now_[k].was; r.sorted = w.sorted = true; r.seen = O->order[o].turn && s.last == first ? ONE(first) : 0; add(r, r); if (failed) { r.seen = 0; add(r, r); }
        // Either the order came first: then the one that was on the screen until now is still there, also when a second order comes right after it (early life 1366), and the one that is being drawn has its turn. Or a page
        // of the frame has already taken the place of the photo
        for (int v = 0; c && v < (failed_before ? 2 : 1); v++) {
            r.seen = w.seen = !v && w.last == first && !w.page ? ONE(first) : 0; add(r, w); if ((c->photo & 0xFF000000u) == PHOTO_MARK) { r.seen |= ONE(s.last); add(r, w); } else { r.seen = 0; add(r, r); }
        }
        if (O->order[o].maybe) add(s, now_[k].was);
    }
    go(); J.ordered = to; J.line = O->order[o].maybe ? -1 : o;
}
// The 24 hours up to the end of this start: the time in which the processor runs (25 mA) and light sleep (0.4 mA), each for itself. In one sum an hour of light sleep would count like an hour of work, and nobody
// would see which of the two it was. The numbers come from docs/DESIGN.md, section 8:
//   Whoever or whatever keeps it awake, all of it is taken from the allowance: half an hour, and one minute in twelve of the time asleep. 1800 + 86400 / 12 = 9000 s, for both together.
//   Active, with nobody at the button, and no program that stands still: only the timer starts the frame then. If nothing goes wrong, 2 s for each start, 4 s more if a computer may be there, and the time in which the
//   flash chip itself is at work, for erasing deleted photos. That is measured by the board, and at most what all 404 places cost: eight sectors of 35 ms each, and the list written up to twice for it, a sector of 35 ms
//   and 10 ms for its pages each time. 370 ms, so 404 * 0.37 = 150 s, and 10 for all else that is written. If something does go wrong: 24 planned changes an hour apart, 6 s for each, three drawings that the panel does
//   not end, 76 s and 12 s for writing that down (then it draws nothing any more by itself), and what is to be erased. 144 + 264 + 160 = 568, so 600 s.
//   Light sleep is for the panel: 17.9 s for a drawing, 76 s if something is wrong with it, or with the clock of the program: then its watch ends it. And one minute, the first time that neither the timer nor the
//   button can be switched on for deep sleep; from then on the watchdog is the alarm clock, and that is deep sleep. So one minute for each time in which one of the two cannot be set, and one more for each failure
//   of the supply, after which the frame begins anew. What else happens in between, crashes or the loss of the memory that counts this, makes no difference.
//   What -early has ended is not in these sums: a loader that hangs takes 9 s each time, however good the program is. The starts that follow from it are.
static void a_day(const start_t *s, uint64_t e)
{
    double all = 0, light = 0, calm = 1, flash = 0; int draws = 0, no_way = 0, anew = 0; const uint64_t from = before_(e, DAY); bool anybody = was_dark(from, e, STUCK);
    for (int i = 0; i < O->darks; i++) no_way += O->dark[i].what & NO_WAY && O->dark[i].from < e && O->dark[i].to > from;
    for (const start_t *q = s; q >= W->start && q->at + DAY > e; q--) if (!q->early) {
        all += q->alone / 1e6; light += (double)(q->light < q->alone ? q->light : q->alone) / 1e6; draws += q->draws; anew += q->reason == ESP_RST_POWERON; calm += q->lines ? 6 : 2; flash += (double)q->flash / 1e6;
    }
    for (int i = O->wishes - 1; i >= 0; i--) anybody |= O->wish[i].what & FINGER && O->wish[i].from < e && O->wish[i].to + 2 * SEC > from;
    const double active = all - light; if (active > J.active) J.active = active; if (light > J.light) J.light = light;
    RULE(light < (was_dark(from, e, NO_PANEL | STUCK) ? 76.5 : 18) * draws + (no_way ? 61 * (no_way + anew) : 0) + 1, "in light sleep for %.0f s in a day, and the panel has drawn %d times", light, draws);
    RULE(anybody || active < (was_dark(from, e, -1) ? 600 : calm + fmin(flash, 160)), "nobody was there, and the processor runs for %.0f s in a day, %.0f s of that for the flash", active, flash);
    RULE(all < 9000, "awake on battery for %.0f s in a day, %.0f s of that in light sleep", all, light);
}
static void end_of(const start_t *s)
{
    const uint64_t e = s->at + s->awake, from = e - s->alone; uint64_t last = from; const double alone = s->alone / 1e6; bool pressed = false, cable = s->host;       // from: the start, or the last computer
    if (O->saving && O->saving < e) at_risk(e, true);
    if (s->end != END_SLEEP) { J.blow = e; mark(e, "(%s)", (const char *[])END_NAMES[s->end]); }
    // The last picture has only just been complete. If the power fails now, nobody can know that any more. If the chip only restarts its memory does, a moment later
    const bool gone = s->end == END_CUT || (s->end == END_DIP && W->dip == 2) || (s->end == END_LIMIT && W->limit_takes == 1);
    if (s->end != END_SLEEP && J.at && e < J.at + SEC) { if (!J.written && (gone || e < J.at + SEC / 10)) { known(true); J.written = true; } }
    // It had the time to write it down. If the start that has drawn it could not do that, only one that has written something into the list can have done it: many of them end in their first tenth of a second, and a
    // program in safe mode leaves the list alone
    else if (J.at && !J.written && (J.at > s->at ? e > J.at + SEC / 10 : s->listed && e > s->listed + SEC / 10) && !was_dark(J.at > s->at ? J.at : s->at, e, NO_LIST | STUCK)) { known(false); J.written = true; }
    // how long was it awake?
    for (int i = O->wishes - 1; i >= 0 && O->wish[i].from + DAY > s->at; i--)
        if (O->wish[i].what & FINGER && O->wish[i].from < e && O->wish[i].to + 2 * SEC > s->at) { pressed = true; if (O->wish[i].to > last) last = O->wish[i].to < e ? O->wish[i].to : e; }
    for (int i = 0; i < W->cables; i++) cable |= W->cable[i].kind != CHARGER && W->cable[i].from < e && W->cable[i].to > s->at;
    // 88: the panel's watch, and 12 s to write down how it ended. 115: two tries with a panel that stays busy, 45.6 s each, and 20 s of erasing. 125: the same after some seconds of waiting for a computer
    const double limit = was_dark(s->at, e, STUCK) ? 725 : pressed ? fmin(600, (last - from) / 1e6 + 240) + 88 : cable ? 125 : was_dark(before_(s->at, SEC), e, -1) ? 115 : 45;
    RULE(alone < limit, "awake on battery for %.1f s, from %.1f s on (at most %.0f s for this one)", alone, s->at / 1e6, limit); if (alone > J.longest) J.longest = alone;
    a_day(s, e);
}
static void judge(void)                                           // whatever has happened up to now, in the order of time
{
    if (*W->error) life();
    sound();
    for (;;) {
        const start_t *s = J.start < W->starts ? &W->start[J.start] : NULL; const uint64_t a = J.pic < W->pics ? W->pic[J.pic].at : NEVER, b = J.order < O->orders ? O->order[J.order].to : NEVER, c = !s ? NEVER : J.inside ? s->at + s->awake : s->at;
        const uint64_t d = J.deemed < W->deems && W->deemed[J.deemed].at <= W->now ? W->deemed[J.deemed].at : NEVER;
        if (a == NEVER && b == NEVER && c == NEVER && d == NEVER) return;
        if (a <= b && a <= c && a <= d) { const picture_t *p = &W->pic[J.pic++]; if (p->missed) mark(p->at, "[an old one]"); else a_picture(p); }
        else if (d <= b && d <= c) a_picture(&W->deemed[J.deemed++]);
        else if (b <= c) an_order(J.order++);
        else if (J.inside) { end_of(s); J.start++; J.inside = false; }
        else {
            J.inside = true;                                      // did it forget what only its memory knew?
            if (J.at && !J.written && (s->reason == ESP_RST_POWERON || (s->reason == ESP_RST_BROWNOUT && W->dip == 2) || (s->reason == ESP_RST_WDT && W->limit_takes == 1))) { known(true); J.written = true; }
        }
    }
}

// ---- the plan ----
static uint64_t aim(uint64_t at, uint64_t done_)                  // a moment that hurts: just after the start, around the end of the picture change, or any
{
    const uint32_t k = pick(10);
    return k < 3 ? at + span(20000, 1500000) : k < 7 ? done_ + span(0, 700000) - 200000 : k < 8 ? at + span(0, 40 * SEC) : at + span(0, done_ - at);
}
static void trouble(uint64_t at, uint64_t done_)
{
    static const char KIND[] = "ccrrxxlliiiiisssspppqqbbhdttffnnvvzkaaue"; const char k = KIND[pick(sizeof KIND - 1)];
    const uint64_t from = aim(at, done_), l = pick(2) ? span(1000, 60 * SEC) : pick(3) ? span(60 * SEC, 3 * HOUR) : span(3 * HOUR, 30 * HOUR), to = from + l; const uint32_t a = pick(1000), b = pick(1u << 30); int n = 0;
    if (!strchr(O->kinds, k)) return;
    #define WINDOW(name, what, text) do { if (W->name##_to > from) return; W->name##_from = from; W->name##_to = to; dark(from, to, what); mark(from, "%s for %.0f s", text, l / 1e6); } while (0)
    const bool no_way = W->arm_to > from || W->pin_to > from || W->refuse_to > from || W->numb_to > from;
    switch (k) {
    case 'c': case 'r': case 'x': case 'l': n = a % 5 ? 1 : 2 + (int)(b % 9); for (uint64_t t = from; n--; t += span(10000, 20 * SEC)) blow(k, t); break;
    case 'i': case 's': case 'p': flash_lies(k, from, to); break;
    case 'q': if (W->bad_to > from || !O->sent) break; W->bad_photo = PHOTO_MARK + 1 + b % (uint32_t)O->sent; W->bad_from = from; W->bad_to = to; mark(from, "photo %u unreadable %.0f s", (unsigned)(W->bad_photo - PHOTO_MARK), l / 1e6); break;
    case 'b': WINDOW(busy, NO_PANEL, "panel busy"); break;
    case 'h': WINDOW(hang, NO_PANEL, "panel hangs"); break;
    case 'd': WINDOW(dead, NO_PANEL, "panel dead"); break;
    // When every start crashes and nothing can wake the chip, there is no way to rest at all. So these do not come together
    case 't': if (W->crash_to <= from) { W->arm_times = 0; WINDOW(arm, NO_WAY, "no timer"); } break;
    case 'f': if (W->crash_to <= from) WINDOW(pin, NO_WAY, "no button"); break;
    case 'n': if (W->crash_to > from) break; if (a % 2) WINDOW(refuse, OTHER, "no light sleep"); else WINDOW(numb, OTHER, "no pin in light sleep"); break;
    case 'a': if (no_way) break; W->crash_after = a % 2 ? 20000 + b % 1000000 : 20000 + b % (100 * SEC); WINDOW(crash, OTHER, "crashes at every start"); break;
    case 'v': if (a % 3) WINDOW(low, OTHER, "battery low"); else { W->mv = 0; O->flat = to; dark(at, to, OTHER); mark(at, "battery unknown %.0f s", l / 1e6); } break;
    case 'z': if (l < 2 * HOUR) WINDOW(frozen, STUCK, "clock stands still"); break;
    case 'k': if (l < 2 * HOUR) { W->stuck_dog = a % 2; WINDOW(stuck, STUCK, "program stands still"); } break;
    case 'u': W->dip = 1 + a % 3; WINDOW(dip, OTHER, "brown-outs"); break;
    case 'e': if (!W->chance_in) { W->chance_in = 1 + a % 2; W->chance = b; W->chance_at = from; mark(from, "a wrong bit once (%d)", W->chance_in); } break;
    }
}
static void finger(uint64_t at, uint64_t for_us)
{
    if (W->presses && at < W->press[W->presses - 1].to + 60000) at = W->press[W->presses - 1].to + 60000;
    press(at, for_us); ask_for(at, at + for_us, FINGER | meant(for_us), 0); mark(at, for_us < 1500000 ? "press" : "press %.1f s", for_us / 1e6);
}
static void scene(void)                                           // the frame sleeps. What happens next?
{
    const uint64_t t = W->now, alarm = W->last.on && !W->last.stands ? W->last.at : NEVER; uint64_t w = W->wake_timer ? W->wake_timer : NEVER, at = t + span(SEC, pick(3) ? 2 * HOUR : 20 * HOUR), end, done_; if (alarm < w) w = alarm;
    const uint32_t what = pick(20);
    if (what < 3) end = at = t + span(HOUR, 30 * HOUR), done_ = at + 18480000;                      // time passes
    else if (what < 10 && w != NEVER) { at = w; end = at + SEC; done_ = at + 18480000; }            // the timer
    else {
        const uint64_t first = what < 15 ? at : at + span(SEC / 2, 15 * SEC); const uint32_t how = pick(20); int n = 1; uint64_t l = span(30000, 400000);
        if (what >= 15) {
            const uint64_t to = at + (pick(3) ? span(20 * SEC, 300 * SEC) : span(3 * SEC, 40 * SEC)); const int kind = pick(8) ? COMPUTER : pick(2) ? HUB : CHARGER;
            plug(at, kind == COMPUTER ? to : at + span(60 * SEC, DAY), kind); mark(at, "%s", kind == COMPUTER ? "computer" : kind == HUB ? "hub" : "charger"); mark(W->cable[W->cables - 1].to, "unplugged"); end = kind == COMPUTER ? to : at + SEC;
        } else if (how < 4) n = 2 + (int)pick(5); else if (how < 7) l = span(1600000, 4800000); else if (how < 9) l = span(5200000, 9 * SEC); else if (how < 10) l = span(62 * SEC, 74 * SEC);
        for (uint64_t s = first; n--; s = W->press[W->presses - 1].to + span(60000, pick(3) ? 2 * SEC : 25 * SEC)) finger(s, l);
        done_ = W->press[W->presses - 1].to + 18900000; if (what < 15 || W->press[W->presses - 1].to > end) end = W->press[W->presses - 1].to;
    }
    for (int n = pick(5) < 2 ? 0 : 1 + (int)pick(3); n--;) trouble(at, done_);
    for (int i = 0; i < W->strikes; i++) if (W->strike[i].at > end) end = W->strike[i].at;
    run_until_asleep(end + SEC, end + 5 * HOUR); judge(); RULE(W->sleeping, "it does not sleep: %.0f s after the last thing that happened", (W->now - end) / 1e6);
    // what is over makes room
    int n = 0; for (int i = 0; i < W->strikes; i++) if (W->strike[i].at > W->now) W->strike[n++] = W->strike[i];
    W->strikes = n; n = 0; for (int i = 0; i < W->lies; i++) if (W->lie[i].to > W->now) W->lie[n++] = W->lie[i];
    W->lies = n; n = 0; for (int i = 0; i < W->cables; i++) if (W->cable[i].to > W->now) W->cable[n++] = W->cable[i];
    W->cables = n; if (W->mv == 0 && O->flat < W->now) W->mv = 4000;
}

// ---- the quiet time ----
static void nothing_deleted_to_see(void) { for (int k = 1; k <= O->sent; k++) RULE(W->panel.screen != PHOTO_MARK + (uint32_t)k || perhaps(k, W->now) || mistaken(), "photo %d is not on the frame any more, but still on its screen", k); }
static void all_is_well(void)
{
    uint32_t id[404]; int no[404]; if (W->step >= 2) return;
    wait_idle(); look_at_info(); const long every = said("\"settings_ok\":true") ? number("interval") : 0;
    if (said("\"settings_ok\":false") && O->risked) {             // somebody has to choose them again
        const int s = ask(0x52, "RESET-SETTINGS", 14); RULE(!s, "the settings are gone, and they cannot be chosen again: %d", s); O->mays = 0; mark(W->now, "settings anew"); look_at_info();
    }
    RULE(said("\"store\":\"ok\"") && said("\"settings_ok\":true") && said("\"safe_mode\":false") && said("\"lost\":false"), "nothing goes wrong any more, but not all is well: %.*s", answer_len, answer);
    // The panel did not end three drawings in a row, for instance because the last watchdog came each time. From then on the frame draws once a day at most, or when it is asked to, and the page says that, and that a deleted
    // photo may still be on the screen (web/src/health.js). Mostly one of the presses in the quiet time has done it already, but none of them counts if the frame has been awake for too long before. So as soon
    // as there are photos somebody clicks what the page tells him to, and from then on everything has to be as always
    const bool asks = !W->step && number("stuck") >= 3;
    int n = look_at_list(id, no); RULE(n >= 0, "no list, although nothing goes wrong any more");
    if (!asks) nothing_deleted_to_see();
    if (!W->step) {
        RULE(n < 2 || !every || asks || O->came >= (int)(O->nobody / every) - 1, "every %ld s another picture, but in %.0f s in which nobody was there and nothing went wrong only %d came", every, O->nobody, O->came);
        const bool worn = W->worn >= PHOTOS_OFFSET / 4096;       // a sector of the list that is broken for good is left out when it has failed two times in a row. So until then one answer may be "not confirmed"
        for (int i = 0, k; i < n; i++) if (W->panel.screen == PHOTO_MARK + (uint32_t)(k = no[i]) && !mistaken()) {       // somebody deletes the one that is on the screen
            uint8_t b[4]; wr32(b, id[i]); int s = ask(0x30, b, 4); if (s == 6 && worn && (s = ask(0x30, b, 4)) == 3) s = 0;
            RULE(!s, "photo %d cannot be deleted, although nothing goes wrong any more: %d", k, s); O->p[k].doubt = O->p[k].gone = W->now; n--;
            for (int j = 0; j < 120 && !asks && W->panel.screen == PHOTO_MARK + (uint32_t)k; j++) pause_us(SEC / 2);
            RULE(asks || W->panel.screen != PHOTO_MARK + (uint32_t)k, "photo %d was deleted a minute ago, and it is still on the screen", k); break;
        }
        for (int failed = 0; n < 3;) {
            if (O->sent == MOST - 1) return;
            send_one(); ask_again(); if (there(O->sent, W->now, W->now)) { n++; continue; }
            RULE(worn && !failed++, "it takes no photo, although nothing goes wrong any more");
        }
        const set_t hourly = { { 3600 } }; const int s = ask(0x50, "interval=3600", 13); RULE(!s, "it takes no settings, although nothing goes wrong any more: %d", s); settings_become(YES, 1, &hourly); look_at_info();
        if (asks) {
            const int was = W->pics; uint8_t b[5] = { 1 }; ask_for(W->now, W->now + SEC, NEXT, 0); const int a = ask(0x40, b, 5); mark(W->now, "next %d", a); RULE(!a, "the frame draws only when it is asked to, and then the answer is %d", a);
            for (int i = 0; i < 100 && W->pics == was; i++) pause_us(SEC / 2);
            RULE(W->pics > was && PHOTO(W->pics - 1), "the frame draws only when it is asked to, and 50 seconds after that there is no photo"); nothing_deleted_to_see(); wait_idle(); look_at_info();
            RULE(!number("stuck"), "a photo has come, and the frame still draws only when it is asked to: %ld", number("stuck"));
        }
        W->step = 1; return;
    }
    for (int i = 0; i < n; i++) { const int s = upload_end((uint32_t)no[i]); RULE(!s, "photo %d is not on the frame as it was sent: %d", no[i], s); }
    int k = 0; while (k < n - 1 && W->panel.screen == PHOTO_MARK + (uint32_t)no[k]) k++;
    uint8_t b[5] = { 0 }; wr32(b + 1, id[k]); ask_for(W->now, W->now + SEC, NAMED, no[k]); const int s = ask(0x40, b, 5); RULE(!s, "SHOW is answered with %d", s);
    for (int i = 0; i < 100 && W->panel.screen != PHOTO_MARK + (uint32_t)no[k]; i++) pause_us(SEC / 2);
    RULE(W->panel.screen == PHOTO_MARK + (uint32_t)no[k], "somebody wants to see photo %d, and 50 seconds later there is %x", no[k], (unsigned)W->panel.screen);
    int left = 0, which = 0;
    for (int q = 1; q <= O->sent; q++) if (!there(q, W->now, W->now)) for (uint32_t slot = PHOTOS_OFFSET + 0x10000; slot < PHOTOS_OFFSET + 0x10000 + 404 * 0x8000; slot += 0x8000) {
        char title[20]; snprintf(title, sizeof title, "photo %d", q);
        if (rd32(W->flash + slot) == PHOTO_MARK + (uint32_t)q || memmem(W->flash + slot + 0x7800, 128, title, strlen(title) + 1)) { left++; which = q; }
    }
    RULE(!left, "photo %d is not on the frame any more, but still in its flash", which);
    W->step = 2;
}
static bool early;
static void one(uint32_t seed, const char *kinds)
{
    world_new(); W->verbose = verbose; W->most = 5900; memset(O, 0, sizeof *O); O->rnd = seed * 2654435761u + 1; O->seed = seed; snprintf(O->kinds, sizeof O->kinds, "%s", kinds); pick(2); pick(2);
    for (int k = 0; k < MOST; k++) O->p[k].sent = O->p[k].sure = O->p[k].doubt = O->p[k].last = O->p[k].gone = NEVER;
    memset(&J, 0, sizeof J); J.line = -1; memset(now_, 0, sizeof now_[0]); n_now = 1; n_then = 0; J.written = true;
    // what stays for this whole life: how exactly the clocks run, what a cell between 0 and 1 is like, what the last watchdog takes with it. And one place that is broken for good
    W->ppm = (int)pick(6001) - 3000; W->noise = seed * 668265263u | 1; W->firm = pick(2); W->limit_takes = pick(8) ? 0 : (int)pick(3);
    const uint32_t broken = pick(8), sector = pick(19), bit = pick(1u << 30); const uint64_t when = span(ALONE, TROUBLE);
    if (broken < 4 && strchr(kinds, 'w')) {
        if (broken < 2) { W->worn = sector < 16 ? PHOTOS_OFFSET / 4096 + sector : CFG_OFFSET / 4096 + sector - 16; W->worn_from = when; W->worn_erases = broken; mark(when, "sector %x takes nothing%s", (unsigned)W->worn, broken ? ", can be erased" : ""); }
        else { W->chance_in = 1 + (int)broken; W->chance = bit; W->chance_at = when; mark(when, "a bit changes (%s)", broken == 2 ? "list" : "settings"); }
    }
    // the beginning: a computer, photos, settings
    computer = visit; plug(20 * SEC, 400 * SEC, COMPUTER); finger(30 * SEC, 200000); run_until_asleep(ALONE, HOUR); judge();
    if (early) { W->early = 2 + (int)(seed % 5); W->early_rnd = seed * 2246822519u | 1; }
    while (W->now < TROUBLE) scene();
    // from now on nothing goes wrong any more. Somebody presses the button; and once more later, if the button could not be switched on for the last sleep
    W->strikes = W->lies = W->cables = W->early = 0; W->busy_to = W->hang_to = W->dead_to = W->arm_to = W->pin_to = W->refuse_to = W->numb_to = W->frozen_to = W->stuck_to = W->crash_to = W->low_to = W->dip_to = W->bad_to = 0; W->mv = 4000; if (W->chance_in < 3) W->chance_in = 0;
    for (int i = 0; i < O->darks; i++) if (O->dark[i].to > W->now) O->dark[i].to = W->now;
    uint64_t t = W->now; O->quiet = true; mark(t, "QUIET"); finger(t + 60 * SEC, 200000); finger(t + 2 * HOUR, 200000); run_until_asleep(t + 3 * HOUR, t + 4 * HOUR); judge(); RULE(W->sleeping, "nothing goes wrong any more, and it does not sleep");
    int slow = 0; for (int i = 0; i < O->mays; i++) if (O->may[i].v[0] > slow) slow = O->may[i].v[0];
    t = W->now; run_until_asleep(t + 3 * (uint64_t)slow * SEC, t + 3 * (uint64_t)slow * SEC + HOUR); judge(); RULE(W->sleeping, "nothing goes wrong any more, and it does not sleep"); O->nobody = (double)(W->now - t) / 1e6; O->came = pictures(t, W->now);
    W->step = 0; computer = all_is_well; t = W->now; plug(t + SEC, t + 200 * SEC, COMPUTER); finger(t + 5 * SEC, 200000); run_until_asleep(t + 280 * SEC, t + HOUR); judge(); RULE(W->step == 1 || O->sent == MOST - 1, "nothing goes wrong any more, and it does not answer");
    int n = 0, before = 1 << 30; t = W->now; for (int k = 1; k <= O->sent; k++) n += there(k, t, t);
    if (W->step == 1) {
        for (int k = 0; k < n_now; k++) if (now_[k].is.rounds < before) before = now_[k].is.rounds;
        const int hours = 2 * n + 2; run_until_asleep(t + (uint64_t)hours * HOUR, t + (uint64_t)hours * HOUR + HOUR); judge(); int after = 1 << 30; for (int k = 0; k < n_now; k++) if (now_[k].is.rounds < after) after = now_[k].is.rounds;
        const int got = pictures(t, W->now); RULE(got >= hours - 1 && got <= hours + 1, "%d pictures in %d quiet hours", got, hours); RULE(after - before >= 2, "%d photos, and in %d quiet hours only %d new rounds have begun", n, hours, after - before);
        t = W->now; plug(t + SEC, t + 200 * SEC, COMPUTER); finger(t + 5 * SEC, 200000); run_until_asleep(t + 260 * SEC, t + HOUR); judge(); RULE(W->step == 2, "it does not answer at the end");
    }
    char text[100]; snprintf(text, sizeof text, "%u: %d photos of %d, %d visits, %d blows, %d faults", (unsigned)seed, n, O->sent, O->visits, O->blows, O->darks); report(text, sum(ALONE, W->now)); SAID("    the worst days: active for %.0f s, in light sleep for %.0f s\n", J.active, J.light);
}
// Lives that have gone wrong once, because of the firmware, or because of the simulated panel and this judge. They keep their names, so that nobody has to know what the numbers stand for
static const struct { const char *name; uint32_t life; bool early; } FAMOUS[] = {
    { "crash_after_waking", 600, false },     // 1.4.0: it crashes in the first moment after a long sleep, before its main loop has begun. The whole sleep counted as time awake then, and for hours the button only flashed
    { "no_way_to_wake", 20229, false },       // 1.4.0: neither timer nor button can be set for hours, and the last watchdog takes the memory with it each time. In each start, once a minute, it tried light sleep again: for 8798 s in a day
    { "no_way_to_wake_and_crashes", 14, true },      // while 1.5.0 was being made: the same, if each time a crash comes between the watchdog and the next try
    { "power_on_not_heard", 3127, false },    // the panel is dead for one second, and does not hear that it should switch its power on. When it is told to draw then it does nothing: that is no mistake of the driver, and it notices it
    { "drawing_not_heard", 3065, false },     // it is dead from the command to draw on, and ready after 32 seconds, like a slow one. The frame counts a photo that nobody has seen
    { "sorted_while_it_hangs", 3985, false }, // a new order comes while switching the panel off hangs. So the photo that has just come counts in the new round, and the judge did not know that
    { "sorted_twice_while_it_hangs", 1366, true },   // two of them, one right after the other: for the frame the photo from before is still on the screen, also when the second one comes
    { "sorted_while_a_page_comes", 1268, true },     // a new order just as a page of the frame takes the place of the photo that is the first one in it. So that photo comes once more
    { "sorted_after_a_cut", 2592, true },            // the drawing before the last one was cut off, so the frame did not know what was on the screen when the new order came, and the judge took it for the first one in it
    { "asked_at_once", 1947, true },                 // a computer asks what is on the screen before the frame has looked how its last drawing ended: until 1.4.0 it named the photo from before, but nobody could know
    { "never_written_down", 185, true },             // the list cannot be read when a photo is complete, and then the memory is gone. No start in between has come as far as writing it down, so that photo comes once more
    { "erased_twice", 3291, false },          // all places are erased, and many of them need a second try: 153 s in a day in which nobody was there
};
static int try_(uint32_t s, const char *kinds)                    // -> 1 if something is wrong in it
{
    fflush(stdout); const pid_t p = fork(); int st;
    if (!p) { one(s, kinds); fflush(stdout); _exit(0); }
    waitpid(p, &st, 0); if (st) printf("  FAILED: life %u%s\n", (unsigned)s, early ? " (-early)" : ""); return st != 0;
}
int main(int n, char **v)
{
    int bad = 0, lives = 0, k = 1; const char *kinds = "crxlispqbhdtfnvzkauew";
    if (k < n && !strcmp(v[k], "-v")) { verbose = true; k++; }
    if (k < n && !strcmp(v[k], "-early")) { early = true; k++; }
    if (k + 1 < n && !strcmp(v[k], "-only")) { kinds = v[k + 1]; k += 2; }
    for (size_t i = 0; k < n && i < sizeof FAMOUS / sizeof *FAMOUS; i++) if (!strcmp(v[k], FAMOUS[i].name) || !strcmp(v[k], "famous")) { early = FAMOUS[i].early; bad += try_(FAMOUS[i].life, kinds); lives++; }
    if (!lives) {
        const uint32_t from = k < n ? (uint32_t)atoi(v[k]) : 1, to = k + 1 < n ? (uint32_t)atoi(v[k + 1]) : from;
        if (!from) { printf("no such life: %s\n", v[k]); return 2; }
        for (uint32_t s = from; s <= to; s++, lives++) bad += try_(s, kinds);
    }
    printf(bad ? "CHANCE: %d of %d lives FAILED\n" : "chance: %d failures in %d lives of a frame\n", bad, lives);
    return bad != 0;
}
