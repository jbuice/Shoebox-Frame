// SPDX-License-Identifier: MIT
// What the program of the frame makes of its settings: fw/main/three_core.c as it is, on a simulated flash. note.test.mjs compares the pages, and the simulated frames, with it. An area is the three places, 12288 bytes.
//   places read < AREAS       for each area, right after a start: what is known (0 = nobody knows the settings, 1 = they have to be settled first, 2 = they are settled), and then their generation, their photos and the CRC-32 of the content
//   places lives FROM N       N lives from number FROM on: the power fails, one place or two take nothing, or lie about it, or do not answer, or not with one of their pages, settings are saved, the owner starts over. After each step the same
//                             4 numbers, then the area
//   places over FROM N        the same for lives in which the owner starts over once or twice, while one place takes nothing, or cannot be erased, or reads as blank, all of it or one page, and later is as it was
//   places keep STEPS [SPARE WITNESS] < AREA CONTENT ...    what a new version does with them, a letter for each step: t = it starts on trial and proves itself, c or n = it starts and is confirmed, s = it saves the next
//                             content, 144 bytes. After each step the area. SPARE and WITNESS: it comes after version 1.2 or 1.3, and its note brings the settings, as the first content. T, N: the version after that
#include "three_core.h"
#include "proto_core.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t chip[3][THREE_SECTOR];
static uint32_t x = 1;
static uint32_t rnd(uint32_t n) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return (x >> 7) % n; }
static long left = -1;                                   // the power fails with this access, -1 = it does not
static jmp_buf cut;
static uint32_t how[3], odd[3];                          // what is wrong with each place: 1 it takes no writes, 2 no erase, 4 says yes all the same, 8 does not answer, 16 its page `odd` reads as blank, 32 as nonsense, 64 it does everything, and says no, 128 all of it reads as blank

static int rd(int s, uint32_t at, void *to, uint32_t n)
{
    if (how[s] & 8) return -1;
    if (how[s] & 128) memset(to, 0xFF, n); else memcpy(to, chip[s] + at, n);
    if (how[s] & 48 && at / 256 == odd[s]) for (uint32_t i = 0; i < n; i++) ((uint8_t *)to)[i] = how[s] & 16 ? 0xFF : (uint8_t)rnd(256);
    return 0;
}
static int wr(int s, uint32_t at, const void *from, uint32_t n)
{
    const uint8_t *b = from;
    if (how[s] & 1) return how[s] & 4 ? 0 : -1;
    const bool fails = left > 0 && !--left;
    const uint32_t kind = fails ? rnd(4) : 1, part = fails ? rnd(n + 1) : n;           // a cut leaves a part of it, all of it, some of its bits, or nothing
    for (uint32_t i = 0; i < n && kind < 3; i++) if (kind || i < part) chip[s][at + i] &= kind == 2 ? b[i] | (uint8_t)rnd(256) : b[i];
    if (fails) longjmp(cut, 1);
    return how[s] & 64 ? -1 : 0;
}
static int er(int s)
{
    if (how[s] & 2) return how[s] & 4 ? 0 : -1;
    if (left > 0 && !--left) {                           // a cut: some pages are blank, some have lost a part of their zeros, or one, and some are as they were
        for (int i = 0; i < 16; i++) switch (rnd(4)) {
            case 0: memset(chip[s] + 256 * i, 0xFF, 256); break;
            case 1: for (int k = 0; k < 256; k++) chip[s][256 * i + k] |= (uint8_t)rnd(256); break;
            case 2: chip[s][256 * i + rnd(256)] |= (uint8_t)(1 << rnd(8)); break;
        }
        longjmp(cut, 1);
    }
    memset(chip[s], 0xFF, sizeof chip[s]);
    return how[s] & 64 ? -1 : 0;
}

static three_kept_t kept;
static three_t t;
static void start(const three_old_t *old) { t = (three_t){ .f = { rd, wr, er }, .kept = &kept, .old = old }; }
static void area(void) { fwrite(chip, 1, sizeof chip, stdout); }
static int well(int s, uint32_t at, void *to, uint32_t n) { memcpy(to, chip[s] + at, n); return 0; }
static void tell(void)                                   // what somebody finds who knows nothing from before, and reads well
{
    three_kept_t none = { 0 };
    three_t now = { .f = { well, wr, er }, .kept = &none };
    three_read(&now);
    const uint32_t a[4] = { now.known, now.now.gen, now.now.content[104], now.known ? crc32_update(0, now.now.content, THREE_LEN) : 0 };
    fwrite(a, sizeof a[0], 4, stdout);
}

static void w32(uint8_t *b, uint32_t v) { for (int i = 0; i < 4; i++) b[i] = (uint8_t)(v >> 8 * i); }
static void first(int s, bool old, uint32_t gen, uint8_t photos)     // old: a record of 1.4
{
    const uint32_t head = old ? 16 : 32;
    uint8_t *b = chip[s];
    memset(b, 0xFF, sizeof chip[s]);
    memset(b, 0, head + THREE_LEN);
    w32(b, 0x54534150); w32(b + 4, old ? 0x31535050 : 0x32535050); w32(b + 8, gen); b[12] = THREE_LEN; b[head] = 7; b[head + 104] = photos;
    w32(b + head + THREE_LEN, crc32_update(0, b, head + THREE_LEN));
    if (!old) { w32(b + 252, 0); memcpy(b + 4080, "This is place 1.", 16); b[4094] = (uint8_t)('1' + s); }
}
static void only(int s, uint32_t gen)                    // right after version 1.2 or 1.3: place s has the first entry of all, that one counts alone, and the two others have what those versions had there
{
    for (int p = 0; p < 3; p++) if (p != s) for (int i = 0; i < 256 * (1 + (int)rnd(15)); i++) chip[p][i] = (uint8_t)rnd(256);
    first(s, false, gen, 2);
    uint8_t *b = chip[s];
    b[14] = (uint8_t)(s + 1);
    for (int p = 0; p < 3; p++) if (p != s) { w32(b + 16 + 4 * p, gen - (p == (s + 1) % 3)); b[28 + p] = 1; }
    w32(b + 176, crc32_update(0, b, 176));
}
static void change(uint8_t c[THREE_LEN]) { c[104] = 2; c[rnd(100)] = (uint8_t)rnd(256); }
static void life(uint32_t seed)
{
    static volatile int step, steps;
    x = seed * 2654435769u | 1;
    for (int i = 0; i < 8; i++) rnd(2);
    const uint32_t kind = rnd(5), gen = 1 + rnd(3);
    memset(chip, 0xFF, sizeof chip);
    if (!kind) only((int)rnd(3), 700 + gen); else for (int s = 0; s < 3; s++) first(s, kind & 1, gen, 1 + (gen & 1));
    memset(how, 0, sizeof how); left = -1;
    memset(&kept, 0, sizeof kept);
    tell(); area();
    steps = 5 + (int)rnd(40);
    for (step = 0; step < steps; step++) {
        if (!rnd(5)) for (uint32_t s = 0, a = rnd(4), b = rnd(6); s < 3; s++) { how[s] = s != a && s != b ? 0 : rnd(3) ? 1 + rnd(15) : 16u << rnd(3) | rnd(4); odd[s] = rnd(16); }      // one place, two or none
        left = rnd(2) ? 1 + (long)rnd(rnd(3) ? 12 : 60) : -1;
        if (!setjmp(cut)) {
            uint8_t c[THREE_LEN] = { 9 };
            start(NULL);
            if (three_put_right(&t, true)) {
                for (int k = (int)rnd(4); k--;) { tell(); area(); memcpy(c, t.now.content, sizeof c); change(c); three_save(&t, c, rnd(3)); }
                three_put_right(&t, false);
            } else if (!rnd(4)) { change(c); c[THREE_MARK] = (uint8_t)rnd(2); c[THREE_MARK + 4] = (uint8_t)rnd(256); three_start_over(&t, c); }
        } else if (rnd(2)) memset(&kept, 0, sizeof kept);
        left = -1;
        tell(); area();
    }
}
// The owner starts over while place `a` is in trouble, so it keeps what it had, and shows it again later. The power fails now and then, also while it gets its copy of what counts now
static void over(uint32_t seed)
{
    static const uint32_t TROUBLE[] = { 1, 2, 3, 5, 6, 7, 8, 16, 128, 128 | 1, 128 | 3, 128 | 7 };
    static volatile int k, i, a;
    x = seed * 2654435769u | 1;
    for (int j = 0; j < 8; j++) rnd(2);
    const uint32_t gen = rnd(2) ? 1 + rnd(5) : 700 + rnd(5000);
    memset(how, 0, sizeof how); memset(&kept, 0, sizeof kept); left = -1;
    for (int s = 0; s < 3; s++) first(s, seed & 1, gen, 2);
    for (k = 1 + (int)rnd(3), a = (int)rnd(3); k--; a = rnd(3) ? a : (int)rnd(3)) for (i = 0; i < 7; i++) {        // 0, 1: a life as usual. 2: the trouble begins. 3: starting over, 4: and something is saved. 5, 6: that place is as it was
        if (i == 2) { how[a] = TROUBLE[rnd(12)]; odd[a] = rnd(3); if (!rnd(3)) memset(&kept, 0, sizeof kept); }
        if (i == 3 && rnd(4)) for (int s = 0; s < 3; s++) if (s != a) memset(chip[s], rnd(2) ? 0xFF : 0x33, 4080);      // the two others have lost everything: that is why somebody starts over, and then the numbers can begin anew below those of place a
        if (i == 5) how[a] = 0;
        left = i < 2 || rnd(i < 5 ? 3 : 2) ? -1 : 1 + (long)rnd(i < 5 ? 50 : 8);
        if (!setjmp(cut)) {
            uint8_t c[THREE_LEN] = { 9 };
            start(NULL);
            const bool known = three_put_right(&t, true);
            if (i == 3) { memcpy(c, t.now.content, sizeof c); change(c); if (rnd(2)) { c[THREE_MARK] = (uint8_t)rnd(2); c[THREE_MARK + 4] = (uint8_t)rnd(3); } three_start_over(&t, c); }
            else if (known) for (int n = (int)rnd(i < 2 ? 9 : 3); n--;) { memcpy(c, t.now.content, sizeof c); change(c); three_save(&t, c, THREE_USUAL); tell(); area(); }
        } else if (rnd(2)) memset(&kept, 0, sizeof kept);
        left = -1;
        tell(); area();
    }
}

int main(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "";
    if (argc == 2 && !strcmp(what, "read")) { while (fread(chip, 1, sizeof chip, stdin) == sizeof chip) tell(); return 0; }
    if (argc == 4 && !strcmp(what, "lives")) { const uint32_t from = (uint32_t)strtoul(argv[2], NULL, 10), n = (uint32_t)strtoul(argv[3], NULL, 10); for (uint32_t s = from; s < from + n; s++) life(s); return 0; }
    if (argc == 4 && !strcmp(what, "over")) { const uint32_t from = (uint32_t)strtoul(argv[2], NULL, 10), n = (uint32_t)strtoul(argv[3], NULL, 10); for (uint32_t s = from; s < from + n; s++) over(s); return 0; }
    if ((argc == 3 || argc == 5) && !strcmp(what, "keep") && fread(chip, 1, sizeof chip, stdin) == sizeof chip) {
        uint8_t c[THREE_LEN];
        three_old_t old = { 0 };
        const three_old_t *const from = argc == 5 ? &old : NULL;
        if (from) {
            if (fread(old.content, 1, THREE_LEN, stdin) != THREE_LEN) return 1;
            old.spare = (uint8_t)atoi(argv[3]); old.witness = (uint8_t)atoi(argv[4]); old.crc = crc32_update(0, chip[old.witness % 3], THREE_SECTOR);
        }
        for (const char *s = argv[2]; *s; s++) {
            if (*s != 's') start(*s == 'T' || *s == 'N' ? NULL : from);
            t.trial = *s == 't' || *s == 'T';
            if (t.trial) memset(&kept, 0, sizeof kept);  // (settings_allow)
            if (!(t.trial ? three_read(&t) && three_prove(&t) : *s != 's' ? three_put_right(&t, true) : fread(c, 1, sizeof c, stdin) == sizeof c && three_save(&t, c, THREE_USUAL) && three_put_right(&t, false))) return 2;
            area();
        }
        return 0;
    }
    return 1;
}
