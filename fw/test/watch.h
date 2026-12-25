// SPDX-License-Identifier: MIT
// No place may be given up as long as the pages alone need it: at the first zeros that the present version writes over it, and at each erase, the supply could fail, and the memory would be gone. If all trouble were over just then, a
// start would still have to find the settings, the ones from before that or newer ones. (docs/DESIGN.md, section 3.) So the bytes are taken as they really are, whatever the firmware can see of them just now, and three_core.c is asked, with no memory.
// To be included after simcfg.h, by tests of the present version. It looks at every one in every story, and says how many there were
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
static uint32_t gen_before[3]; static bool zeros_begun[3], no_room[3];
static bool starts_over;
static void look_before(int s)                     // what do the pages say as long as nothing has happened to this place?
{
    memcpy(bare_, chip, sizeof bare_);
    gen_before[s] = pages_alone();
    no_room[s] = true;                             // nobody has a page, and all three seem to be needed: then one of them makes room, and that is the one step that costs them for a moment (see settle)
    for (int p = 0; p < 3; p++) no_room[s] = no_room[s] && bare.v[p].good && (!bare.v[p].free || bare.v[p].gap);
}
static void watched(int what, int s, uint32_t at)  // at: where a page of zeros begins
{
    static const char *const WHEN[] = { "now", "when its first page is zeros", "when all of it is", "in the middle of the erase", "right after the erase" };
    if (s >= 3) return;
    const bool zeros = what == WRITES;
    if (zeros && (at % 256 || (zeros_begun[s] && (at || !(chip[s][0] | chip[s][1] | chip[s][2]))))) return;       // (one that goes on with them has been looked at)
    if (zeros || !zeros_begun[s]) look_before(s);
    zeros_begun[s] = zeros;
    given_up++;
    // Not looked at: the owner starts over, and gives them up. And an update from 1.2 or 1.3 on its first start: the version before has them, in the two others, and `trial` asks it
    if (starts_over || no_room[s] || (record == ESP_OTA_IMG_PENDING_VERIFY && chip[NOTE][45] < 3)) { not_asked++; return; }
    nothing += !gen_before[s];
    for (int k = 0; k < 5; k++) {
        memcpy(bare_, chip, sizeof bare_);
        if (k == 1 || k == 2) memset(bare_[s], 0, k == 1 ? 256 : 15 * 256);
        for (int i = 0; k > 2 && i < 4096; i++) bare_[s][i] |= k == 3 ? (uint8_t)(0x5A >> i % 3) : 0xFF;
        const uint32_t gen = pages_alone();
        if (gen >= gen_before[s]) continue;        // (if they gave nothing before, nothing is lost: then only the memory knows, or nobody)
        printf("FAILED: place %d is about to be %s. If the supply failed %s, the pages alone would give %u; before that they gave %u\n", s, zeros ? "written over with zeros" : "erased", WHEN[k], gen, gen_before[s]);
        for (int p = 0; p < 3; p++) { printf("  place %d:", p); for (int i = 0; i < THREE_PAGES; i++) { uint32_t g, w; memcpy(&w, chip[p] + 256 * i, 4); memcpy(&g, chip[p] + 256 * i + 8, 4); if (w == 0xFFFFFFFF) printf(" ."); else if (!w) printf(" 0"); else printf(" %u", g); } puts(""); }
        exit(1);
    }
}
static bool resets(void) { starts_over = !settings_loaded(); const bool ok = settings_reset(); starts_over = false; return ok; }
#define settings_reset() resets()
static void looked_at(void) { printf("%ld times a place was given up, by zeros or by an erase; %ld of these for somebody who starts over, or the like, and %ld times the pages alone did not know the settings anyway. Each other time they would have given them if the supply had failed\n", given_up, not_asked, nothing); }
