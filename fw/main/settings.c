// SPDX-License-Identifier: MIT
#include "settings.h"
#include "bench.h"
#include "board.h"
#include "kept_core.h"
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
    uint32_t list_from;                                 // see settings_list_from. Up to version 1.4, and from an installer, it is always 0
    uint8_t later[4];
} record_t;
_Static_assert(sizeof(record_t) == THREE_LEN && offsetof(record_t, photos) == 104 && offsetof(record_t, app) == 108 && offsetof(record_t, begins) == THREE_MARK && offsetof(record_t, list_from) == 136,
               "DESIGN.md, section 3");
_Static_assert(CFG_SIZE == 3 * THREE_SECTOR, "one sector for each place");

settings_t g_settings;
static record_t R;                                      // what is in force, all zeros while !s_loaded
static bool s_loaded, s_allowed, s_proving;
static bool s_noted;                                    // the installer's note is there
static uint32_t s_least;                                // the version before had this generation already, 0 = not known
static bool s_begun;                                    // since the start they have been put right once
static bool s_untidy;                                   // since the last look something may have to be put right
static RTC_DATA_ATTR uint32_t s_from;                   // see settings_list_from. The store keeps the number of its last record in the same kind of memory: so an older list that went on while nobody
                                                        // knows the settings would get higher numbers than the one that counts, and be the newest one for good

// What was told last, how often a place has looked damaged, and when one that did not work is tried again, see three_kept_t. No crash and no restart begins that anew, only a power failure.
// It is written down before anything in the flash is changed, and before anything is said
#define KEPT 0x36545033
static three_kept_t s_kept;
static RTC_NOINIT_ATTR struct { uint32_t magic; three_kept_t three; uint32_t check; } K;
static void keep(void) { K.three = s_kept; KEPT_SEAL(K, KEPT); }

// The crashes that cannot be noted now are noted later, however long the frame only sleeps and wakes up. But not every time, for each try costs the battery something: up to three times in the
// waking period in which it begins, then once at the next wake-up, and after 2, 4, 8, 16, 32 and then every 32 waking periods. A restart begins anew.
static RTC_DATA_ATTR uint8_t s_note;                    // 0 = it works. Else 1 + the waking periods since it does not
static RTC_DATA_ATTR uint8_t s_late;                    // the same for the number of a list of photos (settings_list_begins), which is tried only once in the first waking period, too
static uint8_t s_notes;                                 // so often it has not worked in this waking period
static bool due(uint8_t since, uint8_t tries) { const int n = since - 1; return n < 1 ? tries < 3 : !tries && (n % 32 == 0 || !(n & (n - 1))); }

// ---- the flash: nothing here can leave the three sectors, and a version on trial writes only to prove the storage ----
static const esp_partition_t *s_part;
static bool may_write(void) { return s_part && (s_allowed || s_proving) && !bench_nvs_fails(true); }
static int rd(int s, uint32_t at, void *to, uint32_t n) { return s_part && !bench_nvs_fails(false) ? esp_partition_read(s_part, (uint32_t)s * THREE_SECTOR + at, to, n) : -1; }
static int wr(int s, uint32_t at, const void *from, uint32_t n) { keep(); return may_write() ? esp_partition_write(s_part, (uint32_t)s * THREE_SECTOR + at, from, n) : -1; }
static int er(int s) { keep(); return may_write() ? esp_partition_erase_range(s_part, (uint32_t)s * THREE_SECTOR, THREE_SECTOR) : -1; }
static three_t s_three = { .f = { .read = rd, .write = wr, .erase = er }, .kept = &s_kept };

// ---- reading ----

bool settings_usable(const settings_t *s)
{
    char name[NAME_MAX_LEN];
    if (s->name[NAME_MAX_LEN - 1]) return false;
    sanitize_text(name, s->name, sizeof name);
    return interval_ok(s->interval_s) && s->shuffle <= 1 && s->battery_mark <= 1 && s->daily_min < 24 * 60 && local_time_ok(&s->local) && !memcmp(name, s->name, sizeof name);
}

// Can the record that was read be the one in force? Not if it makes no sense. And until this version is confirmed only together with the note, and if it is as new as that says. (Later the
// three places speak for themselves.)
static bool sensible(void)
{
    record_t r;
    memcpy(&r, s_three.now.content, sizeof r);
    return s_three.now.gen && settings_usable(&r.settings) && (r.photos == PHOTOS_NONE_YET || r.photos == PHOTOS_IN_USE) && (s_allowed || (s_noted && s_three.now.gen >= s_least));
}

// What has been read last is in force from now on, whatever was meant to be. If something else could be found after the next start, then nobody knows it
static void adopt(void)
{
    keep();
    s_loaded = s_three.known == THREE_SETTLED && sensible();
    if (s_loaded) memcpy(&R, s_three.now.content, sizeof R); else memset(&R, 0, sizeof R);
    if (s_loaded) s_from = R.list_from;
    g_settings = R.settings;
}

static void put_right(void) { const bool first = !s_begun; s_begun = true; three_put_right(&s_three, first); }
static void load(void)
{
    static three_old_t old;
    if (!s_part) return;                                // nothing is read before settings_init, or without it
    const note_t *n = note_get();
    s_least = n ? n->settings_gen : 0;
    s_three.old = NULL;
    if (n && n->witness != NOTE_NOWHERE) {
        // A version with another format has written these. Until they are saved here they are only in the note. It had a list of photos; its crashes are not ours. The mark is that of the
        // note: what earlier trials have left has another one, for they had other notes. If the very same note comes twice it does no harm: a trial leaves nothing but a first entry, and that
        // says what the note says
        record_t r = { .settings = n->settings, .photos = PHOTOS_IN_USE, .begins = n->sum };
        old = (three_old_t){ .spare = n->spare, .witness = n->witness, .crc = n->witness_crc };
        memcpy(old.content, &r, sizeof r);
        s_three.old = &old;
    }
    s_three.trial = !s_allowed;
    s_noted = n;
    three_read(&s_three);
    if (s_allowed && sensible() && s_three.known == THREE_OPEN) put_right();          // before anything is said about it
    adopt();
    s_untidy = true;
}

static void find(void) { s_loaded = false; for (int i = 0; i < 3 && !s_loaded; i++) load(); }
void settings_retry(void) { if (!s_loaded) load(); }
void settings_init(void)
{
    if (s_part) return;
    if (KEPT_OK(K, KEPT)) s_kept = K.three;
    if (s_note && ++s_note > 65) s_note = 34;
    if (s_late && ++s_late > 65) s_late = 34;
    // The original partition table has no entry for our settings: they live in a gap that the original software leaves empty
    const esp_err_t e = esp_partition_register_external(NULL, CFG_OFFSET, CFG_SIZE, "cfg", ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, &s_part);
    if (e) { s_part = NULL; ESP_LOGE("cfg", "partition: %s", esp_err_to_name(e)); }
}
void settings_allow(bool on)
{
    static bool begun;
    if (begun && on == s_allowed) {
        // A place is renewed before it is needed, and one that is not as it should be is put right. That can wait until the frame has started, or has given its answer; main.c comes by here
        // all the time
        if (on && s_loaded && s_untidy) {
            s_untidy = false;
            put_right();
            adopt();
        }
        return;
    }
    if (!begun && !on) memset(&s_kept, 0, sizeof s_kept);       // on trial: another version has had the settings since that was written down
    begun = true;
    s_allowed = on;
    find();                                             // what counts for a version on trial need not count for a confirmed one, and the other way round
    if (!s_loaded) ESP_LOGE("cfg", "nobody knows the settings");
}

bool settings_loaded(void) { return s_loaded; }
uint32_t settings_generation(void) { return s_loaded ? s_three.now.gen : 0; }
static bool s_unproven;                                 // on trial: one place has not taken what it should, whatever it still shows. INFO says that until this version goes back, for that is the reason
int settings_places(void) { const int n = s_loaded ? three_places(&s_three) : 0; return n == 3 && s_unproven ? 2 : n; }
photos_t settings_photos(void) { return s_loaded ? (photos_t)R.photos : PHOTOS_UNKNOWN; }
uint8_t settings_crashes(const char *app) { return strncmp(R.app, app, sizeof R.app) ? 0 : R.crashes; }

// ---- writing ----

// Everything has been read again, so the frame can say at once what is in force now. If nobody knows it just then, it may have been a bad moment
static bool saved(bool ok)
{
    const three_entry_t new = s_three.now;
    adopt();
    if (!s_loaded) find();
    s_untidy = true;
    ok = ok && s_loaded && s_three.now.gen >= new.gen && !memcmp(new.content, s_three.now.content, THREE_LEN);
    if (ok) s_note = s_late = 0; else ESP_LOGE("cfg", "not saved");
    return ok;
}
static bool save(const record_t *r, bool owner)            // owner: somebody has asked for it, and gets the best that is possible
{
    if (!s_loaded || !s_allowed || !settings_usable(&r->settings)) { adopt(); return false; }
    for (three_how_t how = THREE_USUAL; s_loaded && how <= (owner ? THREE_LAST_WAY : THREE_USUAL); how++) if (saved(three_save(&s_three, (const uint8_t *)r, how))) return true;
    return false;
}

static uint32_t s_list;                                 // the number of a list of photos that still has to be saved, see settings_list_begins. The next thing that somebody asks for takes it along
static void along(record_t *r) { if (r->list_from < s_list) r->list_from = s_list; }

bool settings_save(void)
{
    record_t r = R;
    r.settings = g_settings;
    along(&r);
    return save(&r, true);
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
    return save(&r, false);
}

uint32_t settings_list_from(void) { return s_from; }
bool settings_list_begins(uint32_t number, bool asked)
{
    static bool tried;                                  // main.c asks every few seconds
    record_t r = R;
    if (!s_loaded || !s_allowed) return false;
    if (number <= R.list_from) return true;
    s_list = number;
    // Nobody waits for it, and the photos are shown without it as well. So nothing is risked for it: while two places are in trouble a saving can turn settings that are still known into settings that nobody knows
    if (!asked && (tried || !due(s_late, 0) || settings_places() < 3)) return false;
    tried = !asked;
    r.list_from = number;
    if (save(&r, asked)) return true;
    if (!s_late) s_late = 1;
    return false;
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
    if (!s_allowed || !s_part) return false;
    const bool open = !s_loaded && s_three.known == THREE_OPEN && sensible();          // right, only not settled: then all places get one more try before they are given up
    if (open) memcpy(&r, s_three.now.content, sizeof r);
    r.settings = (settings_t)USUAL;
    along(&r);
    if (open && saved(three_save(&s_three, (const uint8_t *)&r, THREE_INSIST))) return true;
    if (s_loaded) return save(&r, true);
    const note_t *n = note_get();
    r.photos = PHOTOS_IN_USE;                           // nobody knows any more, so there may have been a list
    if (r.list_from < s_from) r.list_from = s_from;     // that is not given up with the settings. 0: nobody knows it any more, and main.c has it noted again
    r.begins = !n ? THREE_ANY : n->witness != NOTE_NOWHERE ? n->sum : 0;
    r.times = esp_random();
    return saved(three_start_over(&s_three, (const uint8_t *)&r));
}

bool settings_prove(void)
{
    const three_entry_t before = s_three.now;
    if (!s_loaded) return false;
    load();                                             // everything anew, the note as well
    s_proving = true;
    const bool ok = s_loaded && !memcmp(&before, &s_three.now, sizeof before) && three_prove(&s_three);
    s_proving = false;
    adopt();
    s_unproven = !ok || !s_loaded;
    return !s_unproven;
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
