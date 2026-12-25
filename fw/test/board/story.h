// SPDX-License-Identifier: MIT
// What the stories on the simulated board (test_board.c, test_chance.c) have in common: the computer's part and the look back at what happened.
#pragma once
#define BOARD_ITSELF
#include "world.h"
#include "../../main/board.h"
#include "../../main/proto_core.h"
#include <math.h>
#include <sys/wait.h>
#include <unistd.h>

#define EXPECT(ok, ...) do { if (!(ok)) { printf("REASON "); printf(__VA_ARGS__); printf("   [%s:%d: %s]\n", __FILE__, __LINE__, #ok); fflush(stdout); _exit(1); } } while (0)
#define SAID(...) do { printf(__VA_ARGS__); } while (0)

// ---- the computer's part ----
static bool verbose;
static int photos; static char settings[200];
// Is that in INFO? A frame that is connected and does not answer is no "no": whoever says that it does not show something would be right then, and nobody would hear of it
MUST static inline bool shows(const char *text) { const int s = ask(1, NULL, 0); EXPECT(!s || !connected(), "INFO is answered with %d", s); return !s && memmem(answer, (size_t)answer_len, text, strlen(text)); }
static inline long number(const char *key)          // from the last INFO
{
    char k[40]; int n = snprintf(k, sizeof k, "\"%s\":", key);
    const char *p = memmem(answer, (size_t)answer_len, k, (size_t)n);
    return p ? strtol(p + n, NULL, 10) : -999;
}
static inline void settings_told(uint8_t to[104])    // ... the settings as it has them, in the form in which the installer puts them into its note
{
    static char name[40]; fmt_settings_t s = { .interval = (uint32_t)number("interval"), .shuffle = (int)number("shuffle"), .battery_mark = (int)number("battery_mark"), .daily_at = (int)number("daily_at"), .name = name };
    char *z = strstr((char *)answer, "\"zone\":["), *n = strstr((char *)answer, "\"name\":\""); EXPECT(z && n, "INFO has no settings"); sscanf(n + 8, "%39[^\"]", name);
    s.zone = (int)strtol(z + 8, &z, 10); for (int i = 0; i < 8 && *z == ','; i++) { s.change[i].at = (uint32_t)strtoul(z + 1, &z, 10); s.change[i].zone = (int)strtol(z + 1, &z, 10); }
    memset(to, 0, 104); fmt_settings(to, &s);
}
// The frame gives its photos numbers of its own, and nobody knows where they begin. So: LIST, whole. -> how many; if there is no list: the status, or -1 for no answer, as -2, -3 ... = -2 - status
MUST static inline int list_if(uint32_t id[], int number[])
{
    int k = 0;
    for (int all = 1; k < all;) {
        uint8_t from[2]; wr16(from, (uint16_t)k); const int s = ask(0x20, from, 2);
        if (s) return -2 - s;
        EXPECT(answer_len >= 5, "LIST is answered with %d bytes", answer_len); all = rd16(answer); EXPECT(!all || answer[4], "LIST ends after %d of %d photos", k, all);
        for (int i = 0, o = 5; i < answer[4]; i++, k++, o += 19 + answer[o + 18]) { id[k] = rd32(answer + o); number[k] = (int)rd32(answer + o + 12); }
    }
    return k;
}
MUST static inline int list(uint32_t id[], int number[])  // ... -1: the frame says that it cannot tell. No other answer will do
{
    const int n = list_if(id, number); EXPECT(n >= 0 || n == -12, "LIST is answered with %d", -2 - n);
    return n < 0 ? -1 : n;
}
static inline uint32_t id_of(int number) { static uint32_t id[404]; static int no[404]; for (int n = list(id, no), i = 0; i < n; i++) if (no[i] == number) return id[i]; return 0; }      // 0 = it is not in the list
MUST static inline int delete_photo(int number) { uint8_t id[4]; wr32(id, id_of(number)); return ask(0x30, id, 4); }
static inline void wait_idle(void) { while (connected() && !shows("\"busy\":false")) pause_us(300000); }
static inline void load(void)                        // photos 1..n and the settings; then the cable comes out at the time the story says
{
    for (; W->step < photos; W->step++) EXPECT(upload((uint32_t)W->step + 1) == 0, "photo %d was not taken", W->step + 1);
    if (W->step == photos) { EXPECT(!ask(0x50, settings, (int)strlen(settings)), "settings were not taken"); W->step++; }
}
enum { MIDNIGHT = 1798761600 };                      // 2027-01-01, UTC: the time 0 of the story, for those in which the frame knows the time
#define AT(d, h, m) ((d) * DAY + (h) * HOUR + (m) * 60 * SEC)
static inline void tells_the_time(void)              // the clock can be set in any case. The zone cannot be saved while nobody knows the settings: then the answer is 6
{
    uint8_t c[12] = { 0 }; wr32(c, (uint32_t)(MIDNIGHT + W->now / SEC)); const bool unread = W->now >= W->cfg_from && W->now < W->cfg_to; const int s = ask(0x51, c, 12);
    EXPECT(s == (unread ? 6 : 0) || (unread && !s && shows("\"settings_ok\":true")), "TIME is answered with %d", s); if (W->now < 600 * SEC) load();
}
static inline void begin(int n, const char *set)     // a frame with n photos; from minute 10 on it is on its own
{
    world_new(); W->verbose = verbose; photos = n; snprintf(settings, sizeof settings, "%s", set);
    press(30 * SEC, 200000); plug(20 * SEC, 600 * SEC, COMPUTER); computer = load;
}
#define ALONE (600 * SEC)
#define PHOTO(i) ((W->pic[i].photo & 0xFF000000u) == PHOTO_MARK ? (int)(W->pic[i].photo & 0xFFFFFF) : 0)
static inline uint32_t photo_number(uint32_t n) { return PHOTO_MARK + n; }

// ---- what happened ----
typedef struct { double awake, light, panel, mah, days, longest; int starts, draws, crashes; } sum_t;
static inline sum_t sum(uint64_t from, uint64_t to)
{
    sum_t s = { .days = (double)(to - from) / DAY };
    for (int i = 0; i < W->starts; i++) {
        const start_t *t = &W->start[i];
        if (t->at < from || t->at >= to) continue;
        s.awake += t->awake / 1e6; s.light += t->light / 1e6; s.panel += t->panel / 1e6; s.starts++; s.draws += t->draws;
        s.crashes += t->end == END_CRASH || t->end == END_WATCHDOG || t->end == END_DIP;
        if (t->alone / 1e6 > s.longest) s.longest = t->alone / 1e6;
    }
    // the assumptions of tools/battery_estimate.py: processor 25 mA, light sleep 0.4 mA, panel 10 mA, deep sleep 0.03918 mA
    s.mah = ((s.awake - s.light) * 25 + s.light * 0.4 + s.panel * 10 + s.days * 86400 * 0.03918) / 3600 / s.days;
    return s;
}
static inline void report(const char *what, sum_t s) { SAID("  %-66s %4d starts, %3d refreshes, %2d crashes; per day %6.0f s awake, %5.2f mAh; longest %5.1f s\n", what, s.starts, s.draws, s.crashes, s.awake / s.days, s.mah, s.longest); }
static inline void sound(void)
{
    EXPECT(!*W->error, "%s", W->error);
}
// Rules R-A and R-B (docs/DESIGN.md), by the panel alone: which photos are there, and which of them have been on it in this round? No photo comes again by itself before all of them have been. There is no
// exception for one that cannot be read. Photos are numbers below 64 here
typedef struct { unsigned long long there, seen; int before, complete; } round_t;
static inline void turn(round_t *r, int photo, bool asked)       // asked: somebody wanted this one ("previous", "show now"). That is always allowed
{
    const bool over = !(r->there & ~r->seen);
    if (asked) { if (!over) r->seen |= 1ull << photo; r->before = photo; return; }
    EXPECT(r->there >> photo & 1, "photo %d is on the screen, and it is not on the frame", photo);
    if (over) { r->complete++; r->seen = 0; EXPECT(photo != r->before || r->there == 1ull << photo, "photo %d twice in a row", photo); }
    EXPECT(!(r->seen >> photo & 1), "photo %d came again before all others had been shown (at %.0f s)", photo, W->pics ? W->pic[W->pics - 1].at / 1e6 : 0);
    r->seen |= 1ull << photo; r->before = photo;
}
#define ALL(n) (((1ull << (n)) - 1) << 1)                         // photos 1 to n
static inline int strict(uint64_t from, uint64_t to, unsigned long long there)       // -> how many rounds were complete
{
    round_t r = { .there = there };
    for (int i = 0; i < W->pics; i++) if (PHOTO(i) && W->pic[i].at >= from && W->pic[i].at < to) turn(&r, PHOTO(i), false);
    return r.complete;
}
static inline void rounds_complete(uint64_t from, int n) { EXPECT(strict(from, UINT64_MAX, ALL(n)) > 0, "not one complete round"); }
static inline int pictures(uint64_t from, uint64_t to) { int n = 0; for (int i = 0; i < W->pics; i++) n += W->pic[i].at >= from && W->pic[i].at < to && PHOTO(i); return n; }
static inline int pages(uint64_t from, uint64_t to, int page) { int n = 0; for (int i = 0; i < W->pics; i++) n += W->pic[i].at >= from && W->pic[i].at < to && !PHOTO(i) && W->pic[i].page == page; return n; }

// ---- an update ----
// The number of the newest list of photos that is whole. Its checksum is behind 4040 bytes, in version 1.2 behind 3652
static inline bool list_at(int i, uint32_t *number) { const uint8_t *p = W->flash + PHOTOS_OFFSET + i * 4096; *number = rd32(p + 4); return crc32_update(0, p, 4040) == rd32(p + 4040) || crc32_update(0, p, 3652) == rd32(p + 3652); }
static inline uint32_t newest_list(void) { uint32_t best = 0, n; for (int i = 0; i < 16; i++) if (list_at(i, &n) && n > best) best = n; return best; }
// The installer puts this version in the place of one that has settings of the same format, and starts it: from now on it is on trial. (From older ones: story "update")
static inline void on_trial(void)
{
    EXPECT(install_update(newest_list(), 0, 0, NULL), "the installer would refuse this frame");
    W->ota = ESP_OTA_IMG_PENDING_VERIFY; W->sleeping = false; W->reason = ESP_RST_USB; W->causes = 0; W->last.on = false;
}

// ---- telling them ----
// The parts of the stories run at the same time, as many as $PICPAK_JOBS says; what they print comes in the usual order. old: what version 1.3.0 does wrong in this story, some words of the
// REASON it gives. With -old only these stories are told, by a program made of its sources, and each of them has to fail there for this reason: otherwise it proves nothing
typedef struct { const char *name; void (*run)(int); int parts; const char *old; } story_t;
#define TOLD(name, parts) { #name, name, parts, NULL }
#define FAILS(name, parts, old) { #name, name, parts, old }
static inline int tell(int n, char **v, const story_t *s, int stories)
{
    enum { MOST = 600 };
    static struct { pid_t p; int story, status; FILE *out; } J[MOST];
    int bad = 0, first = 1, jobs = getenv("PICPAK_JOBS") ? atoi(getenv("PICPAK_JOBS")) : 4, running = 0, count = 0; bool old = false;
    for (; first < n && v[first][0] == '-'; first++) { verbose |= !strcmp(v[first], "-v"); old |= !strcmp(v[first], "-old"); }
    for (int k = first, i; k < n; k++) { for (i = 0; i < stories && strcmp(v[k], s[i].name); i++) { } if (i == stories) { printf("no such story: %s\n", v[k]); return 2; } }
    for (int i = 0; i < stories; i++) {
        bool on = first == n;
        for (int k = first; k < n; k++) on |= !strcmp(v[k], s[i].name);
        for (int part = 0; on && (!old || s[i].old) && part < s[i].parts; part++, count++) {
            if (getenv("PART") && atoi(getenv("PART")) != part) { count--; continue; }
            for (; running >= (jobs > 0 ? jobs : 1); running--) { int st; pid_t p = wait(&st); for (int k = 0; k < count; k++) if (J[k].p == p) J[k].status = st; }
            J[count].out = tmpfile(); J[count].story = i; J[count].status = 0; fflush(stdout);
            if (count == MOST || !J[count].out || (J[count].p = fork()) < 0) { perror("board"); return 2; }
            if (!J[count].p) { dup2(fileno(J[count].out), 1); s[i].run(part); fflush(stdout); _exit(0); }
            running++;
        }
    }
    for (int st; running; running--) { pid_t p = wait(&st); for (int k = 0; k < count; k++) if (J[k].p == p) J[k].status = st; }
    for (int k = 0, right = 0, other = 0; k < count; k++) {
        const char *name = s[J[k].story].name; char b[4096], *why; static char reason[400];
        if (!k || J[k].story != J[k - 1].story) { printf("%s\n", name); right = other = 0; }
        rewind(J[k].out);
        if (!old) { for (size_t l; (l = fread(b, 1, sizeof b, J[k].out));) fwrite(b, 1, l, stdout); }
        else if (J[k].status) {
            while ((why = fgets(b, sizeof b, J[k].out)) && strncmp(b, "REASON ", 7)) { }
            if (why && strstr(b, s[J[k].story].old)) { if (!right++) snprintf(reason, sizeof reason, "%.390s", b + 7); } else { other++; if (verbose) printf("  part %d fails for another reason: %s", k, why ? b : "it says none\n"); }
        }
        if (!old && J[k].status) { bad = 1; printf("  FAILED: %s\n", name); }
        if (old && (k + 1 == count || J[k + 1].story != J[k].story)) { if (right) printf("  fails as it should, %d parts of it (%d for other reasons): %s", right, other, reason); else { bad = 1; printf("  FAILED: that is not what this story is for\n"); } }
    }
    printf(bad ? "BOARD: FAILED\n" : old ? "board: the old version fails in all these stories, for the right reasons\n" : "board: all stories passed\n");
    return bad;
}
