// SPDX-License-Identifier: MIT
// The world of settings.c, note.c and guard.c, simulated: the three sectors of the settings and the installer's note, on a flash chip where every single access can go wrong; the
// loader's record; and who the frame and the program are. The firmware is linked, not included: the tests know it only by its headers. Everything that it keeps in memory is in one
// section (settings.sh sees to that), so that a restart can make it forget all of it.
#pragma once
#include "idf.h"
#include "../main/sleep.h"
#include <assert.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
uint32_t crc32_update(uint32_t crc, const void *data, size_t len);

enum { NOTE = 3 };                                 // the sector of the note; 0 to 2 are the settings
static uint8_t chip[4][4096];
static long wear[4];                               // so many times somebody has tried to erase it

long sim_errors;                                   // see stubs/idf.h

// ---- what goes wrong ----
enum { READS = 1, WRITES = 2, ERASES = 4, LOADER = 8 };          // LOADER: the loader's record
static long calls;                                 // accesses so far
static struct { long from, to; int what, how, where; } wrong, wrong2;       // these accesses, of these kinds, in these sectors (a bit for each), go wrong in this way. to = 0: none
static int fails_one_in;                           // what writes or erases goes wrong at random, one time in so many, in any way that leaves nothing in between
static long cut; static int cut_how;               // the power fails in the middle of this access, counted from 1; 0 = never
static long changes, cut_change;                   // the same, but only what writes or erases is counted
static struct { int s, bit; } weak[64]; static int weaks;          // cells between 0 and 1, until their sector is erased, or they are written once more. All of them say the same in one access:
static int mood; static long turn;                 // 0: 0. 1: 1. 2, 3: now this, now that. 4: 0 before the access number `turn`, 1 from then on. 5: the other way round. 6: each one what it likes
static bool soft;                                  // writing a weak cell once more does not help, only a complete erase does
static uint8_t fog[4][4096]; static bool foggy[4]; // what an erase that was cut off can leave: cells, a bit for each, that say now this, now that, whatever is written, until the next complete erase. So several of them add up
static bool fogs;                                  // it does so, one time in four
static struct { int s, bit; } stuck1[64]; static int stucks;       // cells that stay 1 for good, whatever is written
// A place that is ill for some time. shows: 1 it does not answer; 2 it looks blank; 3 all zeros; 4 one wrong bit in every page, always the same one; 5 some wrong bits, others each time; 6 nothing arrives; 7 noise;
// 8 so many of 100000 bits are wrong, others each time (much); 9 one bit of each byte sticks (much: which one, + 8: it is always 1).
// takes: 1 nothing, and it says so; 2 nothing, and it says yes; 3 some of the cells, no; 4 some of the cells, yes; 5 everything, no. erases: the same, 3 and 4 page by page.
// pages: a bit for each page to which `shows` applies. Whoever uses it decides that in `tick`, which is asked before every access
static struct { uint8_t shows, takes, erases; uint16_t pages, much; } ill[4];
static void (*tick)(int what, int s);
static void (*observer)(int what, int s, uint32_t at);             // is told of each page of zeros and of each erase, before anything happens, and touches nothing (see watch.h)
static uint32_t dice_ = 1;
static uint32_t dice(uint32_t n) { dice_ ^= dice_ << 13; dice_ ^= dice_ >> 17; dice_ ^= dice_ << 5; return (dice_ >> 7) % n; }       // the same ones for the same start
static struct { int place, yes, shows; long turn; } dead;          // one sector that is broken for good, counted from 1: it takes nothing any more, and says no, or yes. It shows what it holds; or 1: it does
                                                   // not answer; 2: it looks blank; 3: now this, now that; 4: what it holds before the access `turn`, then blank; 5: the other way round
static bool is_dead(int s) { return dead.place && s == dead.place - 1; }
static struct { uint8_t what, where; uint16_t at; } did[8192];     // what each access was
static struct { int what, s; uint32_t at, n; } last;               // and the last one
#define WAYS 8
#define CUTS 5
static jmp_buf out;
static enum { RUNS, RESTARTED, WENT_BACK, POWER_CUT } end;         // why a start is over
static void calm(void) { calls = changes = 0; memset(&wrong, 0, sizeof wrong); memset(&wrong2, 0, sizeof wrong2); cut = cut_change = 0; mood = 0; }

static int fate(int what, int s, uint32_t at)      // -1: nothing special. CUTS or more are ways to go wrong, less than that is a power cut in this access
{
    if (tick) tick(what, s);
    if (calls < (long)(sizeof did / sizeof *did)) { did[calls].what = (uint8_t)what; did[calls].where = (uint8_t)s; did[calls].at = (uint16_t)at; }
    calls++;
    if (what & (WRITES | ERASES)) changes++;
    if (calls == cut || (cut_change && changes == cut_change)) return cut_how;
    if (fails_one_in && what & (WRITES | ERASES) && !(rand() % fails_one_in)) return CUTS + rand() % 3;
    if (calls >= wrong2.from && calls <= wrong2.to && wrong2.what & what && wrong2.where >> s & 1) return CUTS + wrong2.how;
    return calls >= wrong.from && calls <= wrong.to && wrong.what & what && wrong.where >> s & 1 ? CUTS + wrong.how : -1;
}
static __attribute__((noreturn)) void power_off(void) { end = POWER_CUT; longjmp(out, 1); }
static void set_bit(int s, int bit, int to) { if (to) chip[s][bit / 8] |= (uint8_t)(1 << bit % 8); else chip[s][bit / 8] &= (uint8_t)~(1 << bit % 8); }
enum { MOST_WEAK = sizeof weak / sizeof *weak };
static void weaken(int s, int bit) { if (weaks == MOST_WEAK) memmove(weak, weak + 1, sizeof weak - sizeof *weak), weaks--; weak[weaks].s = s; weak[weaks++].bit = bit; }
static void firm(int s, uint32_t at, const uint8_t *b, uint32_t n)       // these cells are written, those with a 0 in b (NULL: all of them): they are not weak any more
{
    int k = 0;
    if (b && soft) return;
    for (int i = 0; i < weaks; i++) { const uint32_t o = (uint32_t)weak[i].bit / 8; if (weak[i].s != s || o < at || o >= at + n || (b && b[o - at] >> weak[i].bit % 8 & 1)) weak[k++] = weak[i]; }
    weaks = k;
}
static void undecide(int s, uint32_t at, uint32_t n)     // half of the cells there, in a pattern of 64 bytes
{
    uint8_t bits[64];
    for (int i = 0; i < 64; i++) bits[i] = (uint8_t)dice(256);
    for (uint32_t i = at; i < at + n; i++) fog[s][i] |= bits[i % 64];
    foggy[s] = true;
}
static int zero_in(int s, uint32_t at, uint32_t n)       // a cell there that is 0 now, -1 = none
{
    const uint32_t from = dice(8 * n);
    for (uint32_t i = 0; i < 8 * n; i++) { const uint32_t o = 8 * at + (from + i) % (8 * n); if (!(chip[s][o / 8] >> o % 8 & 1)) return (int)o; }
    return -1;
}
// Some of the cells that this write changes, and some of these stay between 0 and 1. (A seal has only 32 of them: any number may be there, and any number may be weak)
static void half_write(int s, uint32_t at, const uint8_t *b, uint32_t n)
{
    static const uint8_t PART[] = { 0, 1, 4, 6, 7, 8 };
    const uint32_t part = n == 4 ? 0 : PART[dice(6)], share = n == 4 ? 0 : dice(3) ? 0 : 60;
    const uint32_t done = dice(3) ? 16 + dice(17) : dice(33), between = dice(2) ? dice(9) : 0;
    uint32_t k = 0;
    for (uint32_t i = 0; i < 8 * n; i++) if (chip[s][at + i / 8] >> i % 8 & 1 && !(b[i / 8] >> i % 8 & 1)) {
        const bool w = n == 4 ? k >= done && k < done + between : share && !dice(share * 8), yes = n == 4 ? k < done : dice(8) < part;
        k++;
        if (w || yes) set_bit(s, (int)(8 * at + i), 0);
        if (w) weaken(s, (int)(8 * at + i));
    }
}
// An erase that has not come to its end, page by page: as it was; blank; damaged; blank but for one weak cell; as it was but for one weak cell
static void half_erase(int s)
{
    for (uint32_t i = 0; i < 16; i++) {
        const uint32_t way = dice(5), at = 256 * i;
        const int cell = zero_in(s, at, 256);
        if (cell < 0) continue;
        if (way == 1 || way == 3) { memset(chip[s] + at, 0xFF, 256); firm(s, at, NULL, 256); }
        if (way == 2) { const uint32_t some = 1 + dice(3); for (uint32_t o = 0; o < 256; o++) if (!dice(some)) chip[s][at + o] |= (uint8_t)dice(256); }
        if (way == 3) set_bit(s, cell, 0);
        if (way > 2) weaken(s, cell);
    }
    if (!fogs || dice(4)) return;
    const uint32_t n = dice(3) ? 1 + dice(4096) : 1;
    undecide(s, dice(4096 - n + 1), n);
}
// The same as the simulated board does it (board/board.c): some of the cells of each byte are done. Or none, but the chip has begun with programming all of them to 0, and has come so far with that. And some are undecided
static __attribute__((unused)) void half_erase_too(int s)
{
    const uint32_t far = dice(8), first = dice(4) ? 0 : 1 + dice(1020), n = dice(3) ? 1 + dice(4096) : 1;
    for (uint32_t i = 0; i < 4096; i++) {
        const uint8_t a = (uint8_t)dice(256), b = (uint8_t)dice(256), c = (uint8_t)dice(256), part[] = { 0, a & b & c, a & b, a, a, a | b, a | b | c, 255 };
        if (!first) chip[s][i] |= part[far]; else if (i / 4 < first) chip[s][i] = 0;
    }
    undecide(s, dice(4096 - n + 1), n);
}

// Reading. 0: it says no. 1: all ones, as if it were blank, and says yes, as all of these: 2: all zeros. 3 to 5: one wrong bit, at the beginning, in the middle, at the end. 6: nothing arrives.
// 7: some wrong bits, anywhere
static int sim_read(int s, uint32_t at, uint8_t *to, uint32_t n)
{
    last.what = READS; last.s = s; last.at = at; last.n = n;
    const int f = fate(READS, s, at);
    assert(at + n <= 4096);
    memset(to, 0xA5, n);                           // whoever uses it without having got anything will be found out
    if (f >= 0 && f < CUTS) power_off();
    const int sick = ill[s].pages >> at / 256 & 1 ? ill[s].shows : 0;
    if (f == CUTS || f == CUTS + 6 || (is_dead(s) && dead.shows == 1) || sick == 1 || sick == 6) return f == CUTS + 6 || sick == 6 ? 0 : -1;
    memcpy(to, chip[s] + at, n);
    const bool one = mood == 0 ? false : mood == 1 ? true : mood == 2 ? calls & 1 : mood == 3 ? calls >> 1 & 1 : (calls >= turn) == (mood == 4);
    for (int i = 0; i < weaks; i++) {
        const uint32_t o = (uint32_t)weak[i].bit / 8;
        const uint8_t b = (uint8_t)(1 << weak[i].bit % 8);
        if (weak[i].s == s && o >= at && o < at + n) to[o - at] = (mood == 6 ? dice(2) : one) ? to[o - at] | b : to[o - at] & (uint8_t)~b;
    }
    for (uint32_t i = 0; foggy[s] && i < n; i++) if (fog[s][at + i]) to[i] ^= fog[s][at + i] & (uint8_t)dice(256);
    if (sick == 2 || sick == 3) memset(to, sick == 2 ? 0xFF : 0, n);
    for (uint32_t i = at / 256; sick == 4 && i <= (at + n - 1) / 256; i++) { const uint32_t o = 256 * i + (7 * i + 30) % 200; if (o >= at && o < at + n) to[o - at] ^= 4; }
    if (sick == 5 || f == CUTS + 7) for (uint32_t k = 1 + dice(4); k--;) to[dice(n)] ^= (uint8_t)(1 << dice(8));
    for (uint32_t i = 0; sick > 6 && i < n; i++) {
        const uint8_t bit = (uint8_t)(1 << (ill[s].much & 7));
        if (sick == 7) to[i] = (uint8_t)dice(256);
        if (sick == 8) for (int k = 0; k < 8; k++) to[i] ^= (uint8_t)((dice(100000) < ill[s].much) << k);
        if (sick == 9) to[i] = ill[s].much > 7 ? to[i] | bit : to[i] & (uint8_t)~bit;
    }
    if (is_dead(s) && (dead.shows == 2 || (dead.shows == 3 && calls & 1) || (dead.shows > 3 && (calls >= dead.turn) == (dead.shows == 4)))) memset(to, 0xFF, n);
    if (f == CUTS + 1 || f == CUTS + 2) memset(to, f == CUTS + 1 ? 0xFF : 0, n);
    if (f == CUTS + 3) to[0] ^= 1;
    if (f == CUTS + 4) to[n / 2] ^= 0x10;
    if (f == CUTS + 5) to[n - 1] ^= 0x80;
    return 0;
}
// Writing. 0: it says no. 1: nothing is written, and it says yes. 2: everything is written, and it says no. 3: half of it, no. 4: one cell does not take, yes. 5: the end is missing, yes.
// 6: everything, yes, but the last cell stays weak. 7: some of the cells, no. A power cut: nothing; half; everything, but the last cell is weak; everything; some of the cells
static int sim_write(int s, uint32_t at, const uint8_t *b, uint32_t n)
{
    last.what = WRITES; last.s = s; last.at = at; last.n = n;
    if (observer && n == 256 && !b[0] && !memcmp(b, b + 1, 255)) observer(WRITES, s, at);
    const int f = fate(WRITES, s, at), how = f - CUTS;
    assert(s != NOTE && at + n <= 4096);
    if (is_dead(s)) { if (f >= 0 && f < CUTS) power_off(); return dead.yes ? 0 : -1; }
    const int sick = f >= 0 ? 0 : ill[s].takes;
    if (sick == 1 || sick == 2) return sick == 2 ? 0 : -1;
    if (f == 4 || how == 7 || sick == 3 || sick == 4) { half_write(s, at, b, n); if (f == 4) power_off(); return sick == 4 ? 0 : -1; }
    int first = -1, last = -1;                     // of the cells that this changes
    for (uint32_t i = 0; (f == 2 || how == 4 || how == 6) && i < 8 * n; i++) if (chip[s][at + i / 8] >> i % 8 & 1 && !(b[i / 8] >> i % 8 & 1)) { last = (int)(8 * at + i); if (first < 0) first = last; }
    const uint32_t m = f == 0 || how == 0 || how == 1 ? 0 : f == 1 || how == 3 ? n / 2 : how == 5 ? n - (n + 3) / 4 : n;
    for (uint32_t i = 0; i < m; i++) chip[s][at + i] &= b[i];
    if (weaks) firm(s, at, b, m);
    for (int i = 0; i < stucks; i++) if (stuck1[i].s == s) set_bit(s, stuck1[i].bit, 1);
    if (how == 4 && first >= 0) set_bit(s, first, 1);
    if ((f == 2 || how == 6) && last >= 0) weaken(s, last);
    if (f >= 0 && f < CUTS) power_off();
    return how == 0 || how == 2 || how == 3 || sick == 5 ? -1 : 0;
}
// Erasing. 0: it says no. 1: nothing happens, yes. 2: done, no. 3: half of the cells, no. 4: one cell stays 0, yes. 5: the end of the sector stays, yes. 6: done, yes, but one cell is weak.
// 7: page by page, no. A power cut: nothing; one cell of what was there is weak; half of the cells; done; page by page, see half_erase
static int sim_erase(int s)
{
    last.what = ERASES; last.s = s; last.at = 0; last.n = 4096;
    if (observer) observer(ERASES, s, 0);
    const int f = fate(ERASES, s, 0), how = f - CUTS;
    assert(s != NOTE);
    if (is_dead(s)) { wear[s]++; if (f >= 0 && f < CUTS) power_off(); return dead.yes ? 0 : -1; }
    const int sick = f >= 0 ? 0 : ill[s].erases;
    if (sick && sick < 5) { wear[s]++; if (sick > 2) half_erase(s); return sick % 2 ? -1 : 0; }
    if (f == 4 || how == 7) { wear[s]++; half_erase(s); if (f == 4) power_off(); return -1; }
    int cell = -1;                                 // one that is 0 now: near the end of a record, or anywhere
    for (int i = 0; (f == 1 || how == 4 || how == 6) && i < 4096 * 8 && cell < 0; i++) { const int o = (i + 162 * 8) % (4096 * 8); if (!(chip[s][o / 8] >> o % 8 & 1)) cell = o; }
    wear[s]++;
    if (f == -1 || f == 3 || how == 2 || how == 4 || how == 6) {
        memset(chip[s], 0xFF, 4096);
        firm(s, 0, NULL, 4096);
        memset(fog[s], 0, sizeof fog[s]); foggy[s] = false;
    }
    if (f == 2 || how == 3) for (int i = 0; i < 4096; i++) chip[s][i] |= (uint8_t)(0x5A >> i % 3);
    if (how == 5) memset(chip[s], 0xFF, 3000);
    if (how == 4 && cell >= 0) set_bit(s, cell, 0);
    if ((f == 1 || how == 6) && cell >= 0) weaken(s, cell);
    if (f >= 0 && f < CUTS) power_off();
    return how == 0 || how == 2 || how == 3 || sick == 5 ? -1 : 0;
}

// ---- partitions ----
static esp_partition_t P = { .type = ESP_PARTITION_TYPE_DATA, .subtype = ESP_PARTITION_SUBTYPE_DATA_NVS, .address = 0x4C000, .size = 0x3000, .erase_size = 4096, .label = "cfg" };
static const esp_partition_t APP = { .address = 0x50000, .size = 0x180000, .label = "ota_0" }, OTHER = { .address = 0x1D0000, .size = 0x180000, .label = "ota_1" };
static bool registered;                            // since this start
esp_err_t esp_partition_read(const esp_partition_t *p, size_t o, void *b, size_t n)
{
    if (p == &APP && !o) { fate(0, 0, 0); memset(b, 0xE9, n); return 0; }          // version 1.3 looks there whether the flash answers at all
    if (p == &APP) { assert(o >= 0x17F000); return sim_read(NOTE, (uint32_t)o - 0x17F000, b, (uint32_t)n); }
    assert(p == &P && registered && o + n <= P.size);
    return sim_read((int)(o / 4096), (uint32_t)o % 4096, b, (uint32_t)n);
}
esp_err_t esp_partition_write(const esp_partition_t *p, size_t o, const void *b, size_t n) { assert(p == &P && registered && o + n <= P.size); return sim_write((int)(o / 4096), (uint32_t)o % 4096, b, (uint32_t)n); }
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t o, size_t n)
{
    int e = 0;
    assert(p == &P && registered && o % 4096 == 0 && n % 4096 == 0 && o + n <= P.size);
    for (; n && !e; o += 4096, n -= 4096) e = sim_erase((int)(o / 4096));
    return e;
}
esp_err_t esp_partition_register_external(void *c, size_t o, size_t s, const char *l, int t, int u, const esp_partition_t **p)
{
    (void)c; (void)t; (void)u;
    assert(o == P.address && s == P.size && !strcmp(l, "cfg") && !registered);
    registered = true;
    if (p) *p = &P;
    return 0;
}
const esp_partition_t *esp_partition_find_first(int type, int sub, const char *l) { (void)type; (void)sub; return registered && !strcmp(l, "cfg") ? &P : NULL; }
const esp_partition_t *esp_ota_get_running_partition(void) { return &APP; }
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *from) { (void)from; return &OTHER; }

// ---- the loader's record, the frame, the program, the time ----
static esp_ota_img_states_t record;                // about the running version
static bool other_counts;                          // the loader's newest record is not ours
static uint8_t mac[6] = { 2, 0, 0, 0x12, 0x34, 0x56 };
static char build[17] = "0a1b2c3d4";               // of the running program
static esp_reset_reason_t why = ESP_RST_SW; static wake_t woken = WAKE_RESET;
static int64_t now_us;                             // since the start
static uint64_t started_us;                        // and when that was: each start comes a day and an hour after the one before it, so nothing of what guard_note puts off for a day is put off here
const esp_partition_t *esp_ota_get_boot_partition(void) { return other_counts ? &OTHER : &APP; }
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *st)
{
    const int f = fate(LOADER, 0, 0);
    assert(p == &APP);
    if (f >= 0 && f < CUTS) power_off();
    *st = f == -1 ? record : (esp_ota_img_states_t)((int)record ^ 1 << (f - CUTS) % 3);
    return f == CUTS ? -1 : 0;
}
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void)
{
    const int f = fate(LOADER, 0, 1);
    if (f == -1 || f == 3 || f == CUTS + 2) record = ESP_OTA_IMG_VALID;
    if (f == 1 || f == 2) record = (esp_ota_img_states_t)0x0F0F;                    // half written: a state that nobody ever writes
    if (f >= 0 && f < CUTS) power_off();
    return f == CUTS || f == CUTS + 2 ? -1 : 0;
}
static bool nothing_before;                        // there is no version to go back to
esp_err_t esp_ota_mark_app_invalid_rollback_and_reboot(void) { if (nothing_before) return -1; end = WENT_BACK; longjmp(out, 1); }
void sim_abort(void) __attribute__((noreturn));
void sim_abort(void) { end = RESTARTED; longjmp(out, 1); }                          // abort() of the firmware
static esp_app_desc_t about = { "1.4.0", "picpak_family" }, about_other = { "1.3.0", "picpak_family" };
const esp_app_desc_t *esp_app_get_description(void) { return &about; }
esp_err_t esp_ota_get_partition_description(const esp_partition_t *p, esp_app_desc_t *d) { assert(p == &OTHER); *d = about_other; return 0; }
int esp_app_get_elf_sha256(char *d, size_t n) { const size_t l = strlen(build) < n ? strlen(build) : n - 1; memcpy(d, build, l); d[l] = 0; return (int)l + 1; }
esp_err_t esp_efuse_mac_get_default(uint8_t *m) { memcpy(m, mac, 6); return 0; }
esp_reset_reason_t esp_reset_reason(void) { return why; }
wake_t sleep_wake_reason(void) { return woken; }
bool sleep_proven(void) { return false; }                                           // (the end of a row of crashes is in board/test_wake.c)
void sleep_proof_taken(void) { }
wake_t sleep_ended_by(void) { return woken; }
void sleep_blind(uint64_t us, bool button, bool again) { (void)us; (void)button; (void)again; abort(); }     // (starts that crash before they are counted are in board/test_wake.c, too)
int64_t esp_timer_get_time(void) { return now_us; }
uint64_t sleep_now_us(void) { return started_us + (uint64_t)now_us; }
static int stuck; static uint32_t stuck_at;        // the source of random numbers gives the same one each time
uint32_t esp_random(void) { return stuck ? stuck_at : (uint32_t)rand() * 2654435761u; }

// ---- what the firmware keeps in memory ----
extern char __start_fw_ram[], __stop_fw_ram[], __start_rtc_data[], __stop_rtc_data[], __start_rtc_noinit[], __stop_rtc_noinit[];
typedef enum { WAKES, RESTARTS, POWER_ON } start_t;          // from deep sleep: the memory for it survives; everything else: only RTC_NOINIT_ATTR; after a power cut: nothing
__attribute__((no_sanitize("address"))) static void forget(start_t how)
{
    static char first[1 << 19];                    // (2.6 KB are the firmware's; the sanitizers keep a lot there, too)
    static bool known;
    const size_t n = (size_t)(__stop_fw_ram - __start_fw_ram);
    assert(n <= sizeof first);
    if (!known) for (size_t i = 0; i < n; i++) first[i] = __start_fw_ram[i];
    known = true;
    for (size_t i = 0; i < n; i++) __start_fw_ram[i] = first[i];
    for (char *p = __start_rtc_data; how != WAKES && p < __stop_rtc_data; p++) *p = 0;
    for (char *p = __start_rtc_noinit; how == POWER_ON && p < __stop_rtc_noinit; p++) *p = (char)(0x5A + (p - __start_rtc_noinit) * 7);
    registered = false; started_us += 25 * 3600 * 1000000ull;
    end = RUNS;
}
