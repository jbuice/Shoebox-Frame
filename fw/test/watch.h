// SPDX-License-Identifier: MIT
// Three things are looked at in every story, whatever it is about. For the first two the bytes are taken as they really are, whatever the firmware can see of them just now, and three_core.c is asked what they say, with no memory:
// as if the supply had failed at that moment and all trouble were over. (docs/DESIGN.md, section 3)
// 1. No place is given up as long as the pages alone need it: at the first zeros that go over it, and at each erase, a start would still have to find the settings, the ones from before that or newer ones.
// 2. No entry goes into a page that only looks blank, if the pages alone would know less after it.
// 3. Hands off a place that holds something good and only cannot be read just now, as long as no entry says that it is given up.
// With one place in trouble there is no exception. With two or more at once it is counted, see looked_at: nobody can promise it then (section 10).
// To be included after simcfg.h, by tests of the present version
#pragma once
#include "../main/three_core.h"
static uint8_t bare_[3][4096];
static int bare_read(int s, uint32_t at, void *to, uint32_t n) { memcpy(to, bare_[s] + at, n); return 0; }
static int bare_write(int s, uint32_t at, const void *b, uint32_t n) { (void)s; (void)at; (void)b; (void)n; assert(!"reading writes nothing"); return -1; }
static int bare_erase(int s) { (void)s; assert(!"reading erases nothing"); return -1; }
static three_t bare;
static uint32_t pages_alone(void)                  // the generation that they give, 0 = nobody would know it
{
    three_kept_t none = { 0 };
    bare = (three_t){ .f = { bare_read, bare_write, bare_erase }, .kept = &none };
    three_read(&bare);
    return bare.known ? bare.now.gen : 0;
}
static long given_up, not_asked, nothing;          // so many times a place was given up, by its first zeros and by each erase; so many of these not looked at, see below; and so many times the pages alone gave nothing before
static long older_, two_, two_lost, hands_on;      // so many times they would not have known the settings because of an older mark, see older_mark. With two places in trouble or more: looked at; not known after it; and only not readable
static long written_over, costly;                  // so many times an entry went into a page that only looked blank; and with two places in trouble so many of these would have cost the settings
static uint32_t gen_before[3]; static bool no_room[3], given_up_by_word[3];
static int hurt[3];                                // so many places were in trouble right before it
static uint64_t zeros_since[3];                    // the start in which its zeros have begun. After the next start, or in another frame, it is looked at anew
static bool starts_over;
static bool only_reads_badly[3];                   // what it holds is good, it only cannot be read just now, and no entry says that it is given up: hands off
static bool takes_nothing(int p) { return is_dead(p) || ill[p].takes == 1 || ill[p].takes == 2 || (wrong.what & WRITES && wrong.how < 2 && wrong.to == 1 << 30 && wrong.where >> p & 1); }
static bool older_mark[3];                         // a place that takes nothing any more still shows an entry from before the owner started over. While one of the two others is renewed only one is left with the present mark
// So many places do not work as they should, or do not have what is in force: with their true bytes, right after pages_alone(). s: about to be given up. If the entry in force says so that is not one of them, as long as it works
static int in_trouble(int s)
{
    int n = 0;
    for (int p = 0; p < 3; p++) {
        bool is = ill[p].shows || ill[p].takes || ill[p].erases || is_dead(p) || foggy[p] || (calls < wrong.to && wrong.where >> p & 1) || (calls < wrong2.to && wrong2.where >> p & 1);
        for (int i = 0; i < weaks; i++) is |= weak[i].s == p;
        for (int i = 0; i < stucks; i++) is |= stuck1[i].s == p;
        const three_view_t *const v = &bare.v[p];
        is |= !(bare.known && v->clean && !v->alien && v->w.gen == bare.now.gen) && !(p == s && given_up_by_word[p]);
        n += is;
    }
    return n;
}
static void look_before(int s)                     // what do the pages say as long as nothing has happened to this place?
{
    memcpy(bare_, chip, sizeof bare_);
    gen_before[s] = pages_alone();
    no_room[s] = true;                             // nobody has a page, and all three seem to be needed: then one of them makes room, and that is the one step that costs them for a moment (see settle)
    for (int p = 0; p < 3; p++) no_room[s] = no_room[s] && bare.v[p].good && (!bare.v[p].free || bare.v[p].gap);
    older_mark[s] = false;
    for (int p = 0; p < 3; p++) older_mark[s] |= p != s && bare.v[p].alien && takes_nothing(p);
    given_up_by_word[s] = bare.known && bare.now.tries[s] && (!bare.v[s].first || bare.v[s].first < bare.now.given[s]);
    only_reads_badly[s] = ill[s].shows && ill[s].pages && !ill[s].takes && !ill[s].erases && !is_dead(s) && bare.v[s].good && !given_up_by_word[s];
    hurt[s] = in_trouble(s);
}
static void drawn_pages(void)
{
    for (int p = 0; p < 3; p++) { printf("  place %d:", p); for (int i = 0; i < THREE_PAGES; i++) { uint32_t g, w; memcpy(&w, chip[p] + 256 * i, 4); memcpy(&g, chip[p] + 256 * i + 8, 4); if (w == 0xFFFFFFFF) printf(" ."); else if (!w) printf(" 0"); else printf(" %u", g); } puts(""); }
}
// An entry goes into a page that looks blank, but is not. Would the pages alone still know the settings after it, if everything could be read again?
static void written(int s, uint32_t at, const uint8_t *b, uint32_t n)
{
    bool blank = true;
    for (uint32_t i = 0; blank && i < n; i++) blank = chip[s][at + i] == 0xFF;
    if (n <= 16 || at / 256 >= THREE_PAGES || blank) return;                    // (a seal; the text; some zeros in a page that is as good as blank)
    memcpy(bare_, chip, sizeof bare_);
    const uint32_t before = pages_alone();
    const int bad = in_trouble(-1);
    for (uint32_t i = 0; i < n; i++) bare_[s][at + i] &= b[i];
    const uint32_t after = pages_alone();
    written_over++;
    if (after >= before) return;
    if (bad > 1) { costly++; return; }
    printf("FAILED: an entry goes into page %u of place %d, which only looks blank. The pages alone would give %u after that; before it they gave %u\n", at / 256, s, after, before);
    drawn_pages();
    exit(1);
}
static void watched(int what, int s, uint32_t at, const uint8_t *b, uint32_t n)
{
    static const char *const WHEN[] = { "now", "when its first page is zeros", "when all of it is", "in the middle of the erase", "right after the erase" };
    if (s >= 3) return;
    const bool zeros = what == WRITES;
    if (zeros && !(n == 256 && !b[0] && !memcmp(b, b + 1, 255))) { if (!starts_over) written(s, at, b, n); return; }
    const bool begun = zeros_since[s] == started_us;
    if (zeros && begun && (at || !(chip[s][0] | chip[s][1] | chip[s][2]))) return;                              // (one that goes on with the zeros has been looked at)
    if (zeros || !begun) look_before(s);
    zeros_since[s] = zeros ? started_us : 0;
    given_up++;
    // Not looked at: the owner starts over, and gives them up. And an update from 1.2 or 1.3 that has not been kept yet: the version before has them, in the two others, and `trial` asks it
    if (starts_over || no_room[s] || (record != ESP_OTA_IMG_VALID && chip[NOTE][45] < 3)) { not_asked++; return; }
    two_ += hurt[s] > 1;
    if (only_reads_badly[s] && hurt[s] > 1) hands_on++;
    else if (only_reads_badly[s]) {
        printf("FAILED: place %d is about to be %s. What it holds is good, it only cannot be read just now (%d), and nobody has given it up\n", s, zeros ? "written over with zeros" : "erased", ill[s].shows);
        drawn_pages();
        exit(1);
    }
    nothing += !gen_before[s];
    for (int k = 0; k < 5; k++) {
        memcpy(bare_, chip, sizeof bare_);
        if (k == 1 || k == 2) memset(bare_[s], 0, k == 1 ? 256 : 15 * 256);
        for (int i = 0; k > 2 && i < 4096; i++) bare_[s][i] |= k == 3 ? (uint8_t)(0x5A >> i % 3) : 0xFF;
        const uint32_t gen = pages_alone();
        if (gen >= gen_before[s]) continue;        // (if they gave nothing before, nothing is lost: then only the memory knows, or nobody)
        if (older_mark[s]) { older_++; break; }    // (nobody can tell which of the two marks is the later one: docs/DESIGN.md, section 10)
        if (hurt[s] > 1) { two_lost++; break; }
        printf("FAILED: place %d is about to be %s. If the supply failed %s, the pages alone would give %u; before that they gave %u\n", s, zeros ? "written over with zeros" : "erased", WHEN[k], gen, gen_before[s]);
        drawn_pages();
        exit(1);
    }
}
static bool resets(void) { starts_over = !settings_loaded(); const bool ok = settings_reset(); starts_over = false; return ok; }
#define settings_reset() resets()
static void looked_at(void)
{
    printf("%ld times a place was given up, by zeros or by an erase; %ld of these for somebody who starts over, or the like, and %ld times the pages alone did not know the settings anyway. Each other time they would have given them if the supply had failed\n", given_up, not_asked, nothing);
    if (older_) printf("%ld times nobody would have known them for a moment: a place that takes nothing any more still shows an entry from before the owner started over\n", older_);
    if (two_) printf("%ld of them with two places in trouble or more: %ld times the settings would have been lost if the supply had failed right then, and %ld times it was a place that only could not be read\n", two_, two_lost, hands_on);
    if (written_over) printf("%ld times an entry went into a page that only looked blank; %ld of these the pages alone would not have known the settings after that, all of them with two places in trouble\n", written_over, costly);
}
