// SPDX-License-Identifier: MIT
// What an installer puts on a frame besides the program: its note, and the settings in three places (docs/DESIGN.md, sections 3 and 4). And what version 1.4 had there. Built here byte by byte
// from the tables there and with nothing of the firmware, so that a test which compares the two can find a mistake in either. formats.txt has examples.
#pragma once
#include <stdint.h>
#include <string.h>

typedef struct {                       // the settings as INFO tells them
    uint32_t interval;
    int shuffle, battery_mark, daily_at, zone;                             // minutes after midnight; minutes east of UTC
    const char *name;
    struct { uint32_t at; int zone; } change[8];                           // the next clock changes, UTC seconds
} fmt_settings_t;
#define FMT_USUAL { .interval = 86400, .battery_mark = 1, .daily_at = 480, .name = "" }

typedef struct {                       // one record. photos: 1 = no list of photos has ever been begun on this frame, 2 = in use. list_from: from which number on such a list counts, 0 = not known, as always up to
                                       // version 1.4. The installer writes neither that nor crashes nor app
    uint32_t generation, list_from;
    int photos, crashes;
    const char *app;
    fmt_settings_t settings;
} fmt_record_t;

typedef struct {                       // what an entry of the present format says about the places, besides the record. sole: 0, or 1 to 3
    int sole, tries[3], sealed;
    uint32_t given[3];
} fmt_places_t;

typedef struct {                       // kind: 1 = first installation, 2 = update. records, photos, erasing: from the last INFO of the version before
    int kind;
    uint8_t mac[6];
    const char *build;
    uint32_t records, photos, erasing, witness_crc, settings_gen;
    int spare, witness;                // both 255, or two sectors of the settings: 0 to 2
    fmt_settings_t settings;
} fmt_note_t;

static inline void fmt_put(uint8_t *to, uint32_t v, int bytes) { for (; bytes--; v >>= 8) *to++ = (uint8_t)v; }
static inline void fmt_text(uint8_t *to, const char *s, size_t most) { for (size_t i = 0; s && s[i] && i < most; i++) to[i] = (uint8_t)s[i]; }
static inline uint32_t fmt_crc(const uint8_t *b, size_t n)
{
    uint32_t c = 0xFFFFFFFF;
    while (n--) { c ^= *b++; for (int i = 0; i < 8; i++) c = c >> 1 ^ (c & 1 ? 0xEDB88320 : 0); }
    return ~c;
}
static inline void fmt_settings(uint8_t *to, const fmt_settings_t *s)      // 104 bytes of zeros
{
    fmt_put(to, s->interval, 4);
    to[4] = (uint8_t)s->shuffle;
    to[5] = (uint8_t)s->battery_mark;
    fmt_text(to + 6, s->name, 31);
    fmt_put(to + 38, (uint32_t)s->daily_at, 2);
    fmt_put(to + 40, (uint32_t)s->zone, 2);
    fmt_put(to + 42, (uint32_t)s->change[0].zone, 2);
    fmt_put(to + 44, s->change[0].at, 4);
    for (int i = 1; i < 8; i++) { fmt_put(to + 40 + 8 * i, s->change[i].at, 4); fmt_put(to + 44 + 8 * i, (uint32_t)s->change[i].zone, 2); }
}

static inline void fmt_content(uint8_t *to, const fmt_record_t *r)          // 144 bytes. The mark, bytes 128 to 135, is 0 as after a first installation
{
    memset(to, 0, 144);
    fmt_settings(to, &r->settings);
    to[104] = (uint8_t)r->photos;
    to[105] = (uint8_t)r->crashes;
    fmt_text(to + 108, r->app, 16);
    fmt_put(to + 136, r->list_from, 4);
}
// An entry fills a page of 256 bytes. Never sealed (places->sealed = 0): the last four are blank
static inline void format_entry(uint8_t *page, uint32_t generation, const fmt_places_t *places, const uint8_t content[144])
{
    memset(page, 0xFF, 256);
    memset(page, 0, 32);
    fmt_put(page, 0x54534150, 4);
    fmt_put(page + 4, 0x32535050, 4);
    fmt_put(page + 8, generation, 4);
    fmt_put(page + 12, 144, 2);
    page[14] = (uint8_t)places->sole;
    for (int i = 0; i < 3; i++) { fmt_put(page + 16 + 4 * i, places->given[i], 4); page[28 + i] = (uint8_t)places->tries[i]; }
    memcpy(page + 32, content, 144);
    fmt_put(page + 176, fmt_crc(page, 176), 4);
    if (places->sealed) fmt_put(page + 252, 0, 4);
}
// These fill a whole sector: 4096 bytes. As the installer leaves a place, 0 to 2, at 0x4C000, 0x4D000 or 0x4E000: one entry, and in the last page the text by which the place shows that it can be read
static inline void format_place(uint8_t *sector, int place, const fmt_record_t *r)
{
    uint8_t c[144];
    fmt_content(c, r);
    memset(sector, 0xFF, 4096);
    format_entry(sector, r->generation, &(fmt_places_t){ .sealed = 1 }, c);
    memcpy(sector + 4080, "This is place 1.", 16);
    sector[4094] = (uint8_t)('1' + place);
}
// As 1.4 has left it, three times the same
static inline void format_settings(uint8_t *sector, const fmt_record_t *r)
{
    memset(sector, 0xFF, 4096);
    memset(sector, 0, 164);
    fmt_put(sector, 0x54534150, 4);
    fmt_put(sector + 4, 0x31535050, 4);
    fmt_put(sector + 8, r->generation, 4);
    fmt_put(sector + 12, 144, 2);
    fmt_content(sector + 16, r);
    fmt_put(sector + 160, fmt_crc(sector, 160), 4);
}
// The note, at 0x17F000 behind the beginning of its half
static inline void format_note(uint8_t *sector, const fmt_note_t *n)
{
    memset(sector, 0xFF, 4096);
    memset(sector, 0, 164);
    fmt_put(sector, 0x31555050, 4);
    fmt_put(sector + 4, 160, 2);
    fmt_put(sector + 6, (uint32_t)n->kind, 2);
    memcpy(sector + 8, n->mac, 6);
    fmt_text(sector + 16, n->build, 16);
    fmt_put(sector + 32, n->records, 4);
    fmt_put(sector + 36, n->photos, 4);
    fmt_put(sector + 40, n->erasing, 4);
    sector[44] = (uint8_t)n->spare;
    sector[45] = (uint8_t)n->witness;
    fmt_put(sector + 48, n->witness_crc, 4);
    fmt_put(sector + 52, n->settings_gen, 4);
    fmt_settings(sector + 56, &n->settings);
    fmt_put(sector + 160, fmt_crc(sector, 160), 4);
}
