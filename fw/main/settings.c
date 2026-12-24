// SPDX-License-Identifier: MIT
#include "settings.h"
#include "bench.h"
#include "board.h"
#include "note.h"
#include "three_core.h"
#include <stdlib.h>
#include <string.h>
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_partition.h"

#define USUAL { .interval_s = DAILY_S, .shuffle = 0, .battery_mark = 1, .name = "", .daily_min = 8 * 60 }
typedef struct {                                        // the record. The installer writes the same bytes: DESIGN.md, section 3
    settings_t settings;
    uint8_t photos;                                     // photos_t, never PHOTOS_UNKNOWN
    uint8_t crashes, zero[2];
    char app[20];                                       // the program that has counted them, up to 16 characters of its SHA-256
    uint8_t later[16];
} record_t;
_Static_assert(sizeof(record_t) == THREE_LEN && offsetof(record_t, photos) == 104 && offsetof(record_t, app) == 108, "DESIGN.md, section 3");
_Static_assert(CFG_SIZE == 3 * THREE_SECTOR, "one sector for each copy");

settings_t g_settings;
static record_t R;                                      // what is in force, all zeros while !s_loaded
static bool s_loaded, s_allowed, s_proving;
static bool s_noted;                                    // the installer's note is there, and these are the settings that it speaks of
static uint32_t s_least;                                // the version before had this generation already, 0 = not known
static RTC_DATA_ATTR bool s_tried;                      // since the last restart, or the last saving that failed, putting the copies right did not work, and it goes without: see settle
static RTC_DATA_ATTR unsigned s_failed;                 // so many savings in a row have failed
static unsigned s_tries;                                // so often in this waking period the copies could not be put right

// ---- the flash: nothing here can leave the three sectors, and a version on trial writes only to prove the storage ----
static const esp_partition_t *s_part;
static bool may_write(void) { return s_part && (s_allowed || s_proving) && !bench_nvs_fails(true); }
static int rd(int s, uint32_t at, void *to, uint32_t n) { return s_part && !bench_nvs_fails(false) ? esp_partition_read(s_part, (uint32_t)s * THREE_SECTOR + at, to, n) : -1; }
static int wr(int s, uint32_t at, const void *from, uint32_t n) { return may_write() ? esp_partition_write(s_part, (uint32_t)s * THREE_SECTOR + at, from, n) : -1; }
static int er(int s) { return may_write() ? esp_partition_erase_range(s_part, (uint32_t)s * THREE_SECTOR, THREE_SECTOR) : -1; }
static three_t s_three = { .f = { .read = rd, .write = wr, .erase = er } };

// ---- reading ----

bool settings_usable(const settings_t *s)
{
    char name[NAME_MAX_LEN];
    if (s->name[NAME_MAX_LEN - 1]) return false;
    sanitize_text(name, s->name, sizeof name);
    return interval_ok(s->interval_s) && s->shuffle <= 1 && s->battery_mark <= 1 && s->daily_min < 24 * 60 && local_time_ok(&s->local) && !memcmp(name, s->name, sizeof name);
}

// Can the record that was read be the one in force? Not if it makes no sense, or if the version before had a newer one. And until this version is confirmed only together with the
// note: what an earlier trial has left behind may be two good copies as well, but they are older than what the version before has saved since.
static bool sensible(void)
{
    record_t r;
    memcpy(&r, s_three.now.content, sizeof r);
    return s_three.now.gen && s_three.now.gen >= s_least && settings_usable(&r.settings) && (r.photos == PHOTOS_NONE_YET || r.photos == PHOTOS_IN_USE) && (s_allowed || s_noted);
}

// What has been read last is in force from now on, whatever was meant to be. If something else could be found after the next start, then nobody can say what is in force. A version on
// trial cannot do anything about that, so then it goes back. But as long as it lives by the note alone, the note and the witness are enough.
static void adopt(void)
{
    s_loaded = sensible() && (three_safe(&s_three, s_tried) || (s_three.witness && !s_allowed));
    if (s_loaded) memcpy(&R, s_three.now.content, sizeof R); else memset(&R, 0, sizeof R);
    g_settings = R.settings;
}

// Once after a restart, and not at every wake-up from deep sleep: a sector that takes nothing any more would be tried each time. But as long as nothing can be said without it, it is
// tried three times in every waking period.
static void settle(void)
{
    if (!s_allowed || !sensible() || three_right(&s_three) || (s_tried && three_safe(&s_three, true)) || s_tries > 2) return;
    const bool ok = three_put_right(&s_three);
    if (!ok) s_tries++;
    s_tried = !ok && three_safe(&s_three, s_tries > 2);
    ESP_LOGW("cfg", "copies of the settings %s", ok ? "put right" : "could not be put right");
}

static void load(void)
{
    static three_old_t old;
    if (!s_part) return;                                // nothing is read before settings_init, or without it
    const note_t *n = note_get();
    s_least = n ? n->settings_gen : 0;
    s_three.old = NULL;
    if (n && n->witness != NOTE_NOWHERE) {
        // A version with another format has written these. Until something is saved here they are only in the note. It had a list of photos; its crashes are not ours
        record_t r = { .settings = n->settings, .photos = PHOTOS_IN_USE };
        old = (three_old_t){ .spare = n->spare, .witness = n->witness, .crc = n->witness_crc };
        memcpy(old.content, &r, sizeof r);
        s_three.old = &old;
    }
    three_read(&s_three);
    s_noted = n && (!s_three.old || s_three.witness);
    settle();
    adopt();
}

static void find(void) { s_loaded = false; for (int i = 0; i < 3 && !s_loaded; i++) load(); }
void settings_retry(void) { if (!s_loaded) load(); }
void settings_init(void)
{
    // The original partition table has no entry for our settings: they live in a gap that the original software leaves empty
    esp_err_t e = s_part ? ESP_OK : esp_partition_register_external(NULL, CFG_OFFSET, CFG_SIZE, "cfg", ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, &s_part);
    if (e) { s_part = NULL; ESP_LOGE("cfg", "partition: %s", esp_err_to_name(e)); }
}
void settings_allow(bool on)
{
    static bool begun;
    if (begun && on == s_allowed) return;
    begun = true;
    s_allowed = on;
    find();                                             // what counts for a version on trial need not count for a confirmed one, and the other way round
    if (!s_loaded) ESP_LOGE("cfg", "nobody knows the settings");
}

bool settings_loaded(void) { return s_loaded; }
uint32_t settings_generation(void) { return s_loaded ? s_three.now.gen : 0; }
photos_t settings_photos(void) { return s_loaded ? (photos_t)R.photos : PHOTOS_UNKNOWN; }
uint8_t settings_crashes(const char *app) { return strncmp(R.app, app, sizeof R.app) ? 0 : R.crashes; }

// ---- writing ----

static bool unchanged(const three_copy_t *before) { return before->gen == s_three.now.gen && !memcmp(before->content, s_three.now.content, THREE_LEN); }

// After a saving. If it has failed, everything is read again and put right, so that the frame can say at once what is in force now
static bool saved(bool ok)
{
    if (ok) adopt();
    ok = ok && s_loaded;
    s_failed = ok ? 0 : s_failed + 1;
    if (!ok) { s_tried = false; s_tries = 0; find(); ESP_LOGE("cfg", "not saved"); }
    return ok;
}

// `own`: something of the frame itself, not of the owner. It would try that again and again, and each time costs erasures. So after three failures in a row it is refused, until a saving
// for the owner has worked, or the chip restarts.
static bool save(const record_t *r, bool own)
{
    const three_copy_t before = s_three.now;
    if (!s_loaded || !s_allowed || !settings_usable(&r->settings) || (own && s_failed > 2)) { adopt(); return false; }
    three_read(&s_three);                               // nothing is written next to something that is not what it was taken for
    return saved(unchanged(&before) && three_save(&s_three, (const uint8_t *)r));
}

bool settings_save(void)
{
    record_t r = R;
    r.settings = g_settings;
    return save(&r, false);
}

bool settings_photos_begun(void)
{
    record_t r = R;
    if (settings_photos() != PHOTOS_NONE_YET) return settings_photos() == PHOTOS_IN_USE;
    r.photos = PHOTOS_IN_USE;
    return save(&r, true);
}

bool settings_note_crashes(const char *app, uint8_t n)
{
    record_t r = R;
    if (s_loaded && settings_crashes(app) == n) return true;
    r.crashes = n;
    memset(r.app, 0, sizeof r.app);
    memcpy(r.app, app, strnlen(app, 16));
    return save(&r, true);
}

bool settings_reset(void)
{
    record_t r = R;
    r.settings = (settings_t)USUAL;
    if (s_loaded) return save(&r, false);
    if (!s_allowed) return false;
    r.photos = PHOTOS_IN_USE;                           // nobody knows any more, so there may have been a list
    three_read(&s_three);
    return saved(three_start_over(&s_three, (const uint8_t *)&r, s_least));
}

bool settings_prove(void)
{
    const three_copy_t before = s_three.now;
    if (!s_loaded) return false;
    load();                                             // everything anew, the note as well
    s_proving = true;
    const bool ok = s_loaded && unchanged(&before) && three_prove(&s_three);
    s_proving = false;
    adopt();
    return ok && s_loaded;
}

// ---- what the owner may choose ----

void sanitize_text(char *dst, const char *src, size_t cap)
{
    size_t n = 0;
    for (; *src && n + 1 < cap; src++) {
        unsigned char c = (unsigned char)*src;
        if (c >= 0x20 && c != 0x7F && c != '"' && c != '\\') dst[n++] = (char)c;
    }
    if (*src) {   // cut: do not leave half a character
        while (n && ((unsigned char)dst[n - 1] & 0xC0) == 0x80) n--;
        if (n && (unsigned char)dst[n - 1] >= 0xC0) n--;
    }
    memset(dst + n, 0, cap - n);
}

bool settings_set(const char *key, const char *value)
{
    if (!strcmp(key, "name")) { sanitize_text(g_settings.name, value, NAME_MAX_LEN); return true; }
    char *end;
    unsigned long v = strtoul(value, &end, 10);
    if (end == value || *end) return false;
    if (!strcmp(key, "interval")) {
        if (!interval_ok(v)) return false;
        g_settings.interval_s = v;
    } else if (!strcmp(key, "daily_at") && v < 24 * 60) {
        g_settings.daily_min = (uint16_t)v;
    } else if (!strcmp(key, "shuffle") && v < 2) {
        g_settings.shuffle = (uint8_t)v;
    } else if (!strcmp(key, "battery_mark") && v < 2) {
        g_settings.battery_mark = (uint8_t)v;
    } else {
        return false;
    }
    return true;
}
