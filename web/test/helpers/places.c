// SPDX-License-Identifier: MIT
// What the program of the frame makes of its settings: fw/main/three_core.c as it is, on a simulated flash. note.test.mjs compares the pages, and the simulated frames, with it. An area is the three places, 12288 bytes.
//   places read < AREAS       for each area, right after a start: what is known (0 = nobody knows the settings, 1 = they have to be settled first, 2 = they are settled), and then their generation, their photos and the CRC-32 of the content
//   places lives FROM N       N lives from number FROM on: the power fails, a place takes nothing, or lies about it, or does not answer, settings are saved, the owner starts over. After each step the same 4 numbers, then the area
//   places keep STEPS [SPARE WITNESS] < AREA CONTENT ...    what a new version does with them, a letter for each step: t = it starts on trial and proves itself, c = it starts and is confirmed, s = it saves the next content, 144 bytes.
//                             After each step the area. SPARE and WITNESS: it comes after version 1.2 or 1.3, and its note brings the settings, as the first content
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
static int sick = -1, how;                               // this place: 1 takes no writes, 2 no erase, 4 says yes all the same, 8 does not answer

static int rd(int s, uint32_t at, void *to, uint32_t n) { if (s == sick && how & 8) return -1; memcpy(to, chip[s] + at, n); return 0; }
static int wr(int s, uint32_t at, const void *from, uint32_t n)
{
    const uint8_t *b = from;
    if (s == sick && how & 1) return how & 4 ? 0 : -1;
    const bool fails = left > 0 && !--left;
    const uint32_t kind = fails ? rnd(4) : 1, part = fails ? rnd(n + 1) : n;           // a cut leaves a part of it, all of it, some of its bits, or nothing
    for (uint32_t i = 0; i < n && kind < 3; i++) if (kind || i < part) chip[s][at + i] &= kind == 2 ? b[i] | (uint8_t)rnd(256) : b[i];
    if (fails) longjmp(cut, 1);
    return 0;
}
static int er(int s)
{
    if (s == sick && how & 2) return how & 4 ? 0 : -1;
    if (left > 0 && !--left) {                           // a cut: some pages are blank, some have lost a part of their zeros, or one, and some are as they were
        for (int i = 0; i < 16; i++) switch (rnd(4)) {
            case 0: memset(chip[s] + 256 * i, 0xFF, 256); break;
            case 1: for (int k = 0; k < 256; k++) chip[s][256 * i + k] |= (uint8_t)rnd(256); break;
            case 2: chip[s][256 * i + rnd(256)] |= (uint8_t)(1 << rnd(8)); break;
        }
        longjmp(cut, 1);
    }
    memset(chip[s], 0xFF, sizeof chip[s]);
    return 0;
}

static three_kept_t kept;
static three_t t;
static void start(const three_old_t *old) { t = (three_t){ .f = { rd, wr, er }, .kept = &kept, .old = old }; }
static void area(void) { fwrite(chip, 1, sizeof chip, stdout); }
static void tell(void)                                   // what somebody finds who knows nothing from before
{
    three_kept_t none = { 0 };
    three_t now = { .f = { rd, wr, er }, .kept = &none };
    const int was = sick;
    sick = -1;
    three_read(&now);
    sick = was;
    const uint32_t a[4] = { now.known, now.now.gen, now.now.content[104], now.known ? crc32_update(0, now.now.content, THREE_LEN) : 0 };
    fwrite(a, sizeof a[0], 4, stdout);
}

static void w32(uint8_t *b, uint32_t v) { for (int i = 0; i < 4; i++) b[i] = (uint8_t)(v >> 8 * i); }
static void first(int s, bool old, uint32_t gen, uint8_t photos)
{
    const uint32_t head = old ? 16 : 32;
    uint8_t *b = chip[s];
    memset(b, 0xFF, sizeof chip[s]);
    memset(b, 0, head + THREE_LEN);
    w32(b, 0x54534150); w32(b + 4, old ? 0x31535050 : 0x32535050); w32(b + 8, gen); b[12] = THREE_LEN; b[head] = 7; b[head + 104] = photos;
    w32(b + head + THREE_LEN, crc32_update(0, b, head + THREE_LEN));
    if (!old) { w32(b + 252, 0); memcpy(b + 4080, "This is place 1.", 16); b[4094] = (uint8_t)('1' + s); }
}
static void change(uint8_t c[THREE_LEN]) { c[104] = 2; c[rnd(100)] = (uint8_t)rnd(256); }
static void life(uint32_t seed)
{
    static volatile int step, steps;
    x = seed * 2654435769u | 1;
    for (int i = 0; i < 8; i++) rnd(2);
    const bool old = rnd(2);
    const uint32_t gen = 1 + rnd(3);
    for (int s = 0; s < 3; s++) first(s, old, gen, 1 + (gen & 1));
    sick = -1; how = 0; left = -1;
    memset(&kept, 0, sizeof kept);
    tell(); area();
    steps = 5 + (int)rnd(40);
    for (step = 0; step < steps; step++) {
        if (!rnd(6)) { sick = (int)rnd(4) - 1; how = 1 + (int)rnd(15); }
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

int main(int argc, char **argv)
{
    const char *what = argc > 1 ? argv[1] : "";
    if (argc == 2 && !strcmp(what, "read")) { while (fread(chip, 1, sizeof chip, stdin) == sizeof chip) tell(); return 0; }
    if (argc == 4 && !strcmp(what, "lives")) { const uint32_t from = (uint32_t)strtoul(argv[2], NULL, 10), n = (uint32_t)strtoul(argv[3], NULL, 10); for (uint32_t s = from; s < from + n; s++) life(s); return 0; }
    if ((argc == 3 || argc == 5) && !strcmp(what, "keep") && fread(chip, 1, sizeof chip, stdin) == sizeof chip) {
        uint8_t c[THREE_LEN];
        three_old_t old = { 0 };
        const three_old_t *const from = argc == 5 ? &old : NULL;
        if (from) {
            if (fread(old.content, 1, THREE_LEN, stdin) != THREE_LEN) return 1;
            old.spare = (uint8_t)atoi(argv[3]); old.witness = (uint8_t)atoi(argv[4]); old.crc = crc32_update(0, chip[old.witness % 3], THREE_SECTOR);
        }
        for (const char *s = argv[2]; *s; s++) {
            if (*s != 's') start(from);
            t.trial = *s == 't';
            if (t.trial) memset(&kept, 0, sizeof kept);  // (settings_allow)
            if (!(t.trial ? three_read(&t) && three_prove(&t) : *s == 'c' ? three_put_right(&t, true) : fread(c, 1, sizeof c, stdin) == sizeof c && three_save(&t, c, false) && three_put_right(&t, false))) return 2;
            area();
        }
        return 0;
    }
    return 1;
}
