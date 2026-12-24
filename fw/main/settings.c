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
#include "esp_random.h"

#define USUAL { .interval_s = DAILY_S, .shuffle = 0, .battery_mark = 1, .name = "", .daily_min = 8 * 60 }
typedef struct {                                        // the record. The installer writes the same bytes: DESIGN.md, section 3
    settings_t settings;
    uint8_t photos;                                     // photos_t, never PHOTOS_UNKNOWN
    uint8_t crashes, zero[2];
    char app[20];                                       // the program that has counted them, up to 16 characters of its SHA-256
    uint32_t begins, times;                             // the mark, see THREE_MARK: the checksum of the note that it began with; and which time the owner has started over
    uint8_t later[8];
} record_t;
_Static_assert(sizeof(record_t) == THREE_LEN && offsetof(record_t, photos) == 104 && offsetof(record_t, app) == 108 && offsetof(record_t, begins) == THREE_MARK, "DESIGN.md, section 3");
_Static_assert(CFG_SIZE == 3 * THREE_SECTOR, "one sector for each copy");

settings_t g_settings;
static record_t R;                                      // what is in force, all zeros while !s_loaded
static bool s_loaded, s_allowed, s_proving;
static bool s_noted;                                    // the installer's note is there
static uint32_t s_least;                                // the version before had this generation already, 0 = not known
static RTC_DATA_ATTR bool s_tried;                      // three times in a row the copies could not be put right. From then on it goes without: see three_safe

// What cannot be written now is tried again, however long the frame only sleeps and wakes up: a sector that had a bad moment gets its copy back, or the next damage would be one too many.
// But not every time, for it may be a sector that takes nothing any more, and each try costs the battery something. So: up to three times in the waking period in which it begins, then
// once at the next wake-up, and after 2, 4, 8, 16, 32 and then every 32 waking periods. A restart begins anew.
static RTC_DATA_ATTR uint8_t s_repair, s_note;          // 0 = it works. Else 1 + the waking periods since it does not: to put the copies right; to note the crashes
static RTC_DATA_ATTR uint8_t s_which;                   // s_repair and s_tried are about this sector, counted from 1, 0 = none
static uint8_t s_repairs, s_notes;                      // so often it has not worked in this waking period
static bool due(uint8_t since, uint8_t tries) { const int n = since - 1; return n < 1 ? tries < 3 : !tries && (n % 32 == 0 || !(n & (n - 1))); }
static void begins(uint8_t *since) { if (*since && ++*since > 65) *since = 34; }          // a waking period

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

// Can the record that was read be the one in force? Not if it makes no sense. And until this version is confirmed only together with the note, and if it is as new as that says. (Later the
// three copies speak for themselves.)
static bool sensible(void)
{
    record_t r;
    memcpy(&r, s_three.now.content, sizeof r);
    return s_three.now.gen && settings_usable(&r.settings) && (r.photos == PHOTOS_NONE_YET || r.photos == PHOTOS_IN_USE) && (s_allowed || (s_noted && s_three.now.gen >= s_least));
}

// What has been read last is in force from now on, whatever was meant to be. If something else could be found after the next start, then nobody can say what is in force. A version on
// trial cannot do anything about that, so then it goes back. But the installer's note is enough for it: the witness is there, or the version before had this very generation in force. It has
// tried to put right what is not.
static void adopt(void)
{
    s_loaded = sensible() && (three_safe(&s_three, s_tried || (!s_allowed && s_three.now.gen == s_least)) || (s_three.witness && !s_allowed));
    if (s_loaded) memcpy(&R, s_three.now.content, sizeof R); else memset(&R, 0, sizeof R);
    g_settings = R.settings;
}

// A sector that does not answer, or takes nothing, may do so again a moment later, and until then the two others are all there is. So copies that are needed are only written over (regardless)
// when the trouble with this one sector has lasted for four waking periods after the one in which it began. Then it is taken for broken. Until then the frame comes back for it
#define WAKE_UPS 4
static bool lasting(void) { return s_repair > WAKE_UPS && s_which && three_odd(&s_three) == s_which; }
bool settings_waiting(void) { return s_repair && s_repair <= WAKE_UPS; }
// Once everything is in order that trouble is over, and the next one is a new one, also if it is the same sector
static bool right(void)
{
    if (!three_right(&s_three)) return false;
    s_repair = s_which = 0;
    s_tried = false;
    return true;
}

// As long as nothing can be said without it, it is tried in every waking period. Only what is no good copy, or an old one, is written over for that. Copies that are needed are written over if
// otherwise nobody would ever know the settings, or if the next version would find the witness and not two copies
static void settle(void)
{
    if (!s_allowed) return;
    while (sensible() && !right()) {
        // Another one than before? Asked in each round: the last one may have put that sector right, and shown a new trouble with another one. The old count must not go on then
        const int one = three_odd(&s_three);
        if (one && one != s_which) { s_which = (uint8_t)one; s_repair = 0; s_tried = false; }
        if (three_safe(&s_three, s_tried) ? !due(s_repair, s_repairs) : s_repairs > 2) return;
        const bool ok = three_put_right(&s_three, lasting());
        ESP_LOGW("cfg", "copies of the settings %s", ok ? "put right" : "could not be put right");
        if (ok) continue;
        if (++s_repairs > 2) s_tried = three_safe(&s_three, true);
        if (!s_repair) s_repair = 1;
    }
}

static void load(void)
{
    static three_old_t old;
    if (!s_part) return;                                // nothing is read before settings_init, or without it
    const note_t *n = note_get();
    s_least = n ? n->settings_gen : 0;
    s_three.old = NULL;
    if (n && n->witness != NOTE_NOWHERE) {
        // A version with another format has written these. Until they are saved here they are only in the note. It had a list of photos; its crashes are not ours. The mark is that of the
        // note: what earlier trials have left has another one, for they had other notes. If the very same note comes twice it does no harm: a trial leaves nothing but a first copy, and that
        // says what the note says
        record_t r = { .settings = n->settings, .photos = PHOTOS_IN_USE, .begins = n->sum };
        old = (three_old_t){ .spare = n->spare, .witness = n->witness, .crc = n->witness_crc };
        memcpy(old.content, &r, sizeof r);
        s_three.old = &old;
    }
    s_three.trial = !s_allowed;
    three_read(&s_three);
    s_noted = n;
    settle();
    adopt();
}

static void find(void) { s_loaded = false; for (int i = 0; i < 3 && !s_loaded; i++) load(); }
void settings_retry(void) { if (!s_loaded) load(); }
void settings_init(void)
{
    if (s_part) return;
    begins(&s_repair);
    begins(&s_note);
    // The original partition table has no entry for our settings: they live in a gap that the original software leaves empty
    const esp_err_t e = esp_partition_register_external(NULL, CFG_OFFSET, CFG_SIZE, "cfg", ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, &s_part);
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

// After a saving. If it has failed, or if a place has taken nothing that did before, everything is read again and put right, so that the frame can say at once what is in force now
static bool saved(bool ok)
{
    const three_copy_t new = s_three.now;
    if (ok) { right(); adopt(); }
    if (!ok || !s_loaded) {
        s_tried = false;
        s_repairs = 0;
        find();
    }
    ok = ok && s_loaded && unchanged(&new);
    if (ok) s_note = 0; else ESP_LOGE("cfg", "not saved");
    return ok;
}
static bool save(const record_t *r, bool regardless)
{
    if (!s_loaded || !s_allowed || !settings_usable(&r->settings)) { adopt(); return false; }
    return saved(three_save(&s_three, (const uint8_t *)r, regardless));
}

bool settings_save(void)
{
    record_t r = R;
    r.settings = g_settings;
    return save(&r, lasting());
}

static bool s_wanted;
void settings_photos_wanted(void) { s_wanted = true; }
bool settings_photos_begun(void)
{
    static uint8_t tries;                               // main.c asks every few seconds
    const bool wanted = s_wanted;
    record_t r = R;
    if (settings_photos() != PHOTOS_NONE_YET) return settings_photos() == PHOTOS_IN_USE;
    if (tries > 2 && !wanted) return false;
    if (tries < 3) tries++;
    s_wanted = false;
    r.photos = PHOTOS_IN_USE;
    return save(&r, wanted);
}

bool settings_note_crashes(const char *app, uint8_t n)
{
    record_t r = R;
    if (s_loaded && settings_crashes(app) == n) return true;
    if (!due(s_note, s_notes)) return false;
    r.crashes = n;
    memset(r.app, 0, sizeof r.app);
    memcpy(r.app, app, strnlen(app, 16));
    if (save(&r, false)) return true;
    s_notes++;
    if (!s_note) s_note = 1;
    return false;
}

bool settings_reset(void)
{
    record_t r = R;
    r.settings = (settings_t)USUAL;
    if (s_loaded) return save(&r, lasting());
    if (!s_allowed || !s_part) return false;
    const note_t *n = note_get();
    r.photos = PHOTOS_IN_USE;                           // nobody knows any more, so there may have been a list
    r.begins = !n ? THREE_ANY : n->witness != NOTE_NOWHERE ? n->sum : 0;
    r.times = esp_random();
    three_read(&s_three);
    return saved(three_start_over(&s_three, (const uint8_t *)&r));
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
