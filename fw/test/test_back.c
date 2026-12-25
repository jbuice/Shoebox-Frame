// SPDX-License-Identifier: MIT
// Updates from the versions before 1.4, with their real code: settings.c and guard.c of 1.2.0, on ESP-IDF's own storage library, and of 1.3.0, both from git (settings.sh). Until a new
// version is confirmed the one before can come back at any moment. Then it must find its settings as it has left them, whatever the new one has done and wherever the power has failed.
// And the other way round: an older version, 1.4.0 as well, is put on a frame that has the present one.
//   test_back back             the present version on trial on the settings area of the old ones
//   test_back areas            writes old_settings.txt: the settings area of these old frames, and which sectors can be spared
//   test_back earlier          what do 1.2.0, 1.3.0 and 1.4.0 make of the settings of the present version? (docs/RESTORE.md, "An older version of our software")
//   test_back minute [1.3.0]   two wrong bits in the settings area of 1.2.0: does the new version come up with an earlier choice of the owner? (Q5; 1.3.0 did)
#include "simcfg.h"
#include "formats.h"
#include "../main/guard.h"
#include "../main/settings.h"
#include <stdarg.h>

// ---- the library wants to know these, too ----
esp_err_t esp_partition_read_raw(const esp_partition_t *p, size_t o, void *b, size_t n) { return esp_partition_read(p, o, b, n); }
esp_err_t esp_partition_write_raw(const esp_partition_t *p, size_t o, const void *b, size_t n) { return esp_partition_write(p, o, b, n); }
uint32_t esp_partition_get_main_flash_sector_size(void) { return 4096; }
uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t *b, uint32_t n) { return crc32_update(crc, b, n); }

// ---- the old versions. Their settings_t is the same ----
#define OLD(v) extern settings_t v##_g_settings; void v##_settings_init(void); bool v##_settings_loaded(void), v##_settings_save(void), v##_guard_boot(void), v##_settings_store_used(void); void v##_settings_mark_store_used(void);
OLD(v12) OLD(v13) OLD(v14)
bool v12_settings_ok(void), v12_guard_confirm_update(health_t h, uint32_t up_ms, bool going_to_sleep);
void v13_settings_expect(bool something), v13_guard_early(void), v14_guard_early(void), v12_settings_retry(void), v13_settings_retry(void), v14_settings_retry(void);
bool v13_guard_settings(void), v13_guard_confirm_update(health_t h, uint32_t up_ms), v14_guard_settings(void), v14_guard_confirm_update(health_t h, uint32_t up_ms);

static char at_what[200];
static __attribute__((noreturn, format(printf, 1, 2))) void broken(const char *f, ...)
{
    va_list a;
    printf("FAILED: "); va_start(a, f); vprintf(f, a); va_end(a); printf("\n  %s\n", at_what);
    exit(1);
}
static bool same(const settings_t *a, const settings_t *b) { return !memcmp(a, b, sizeof *a); }
static settings_t number(int n)
{
    static const uint32_t EVERY[] = { 0, 3600, 7200, 14400, 21600 };
    settings_t s = { .interval_s = EVERY[n % 5], .shuffle = (uint8_t)(n & 1), .battery_mark = (uint8_t)(n >> 1 & 1), .daily_min = (uint16_t)(n % 1440), .local = { .offset_min = 60 } };
    snprintf(s.name, sizeof s.name, "number %d", n);
    return s;
}

static char program[4][17] = { "00000000000000a1", "00000000000000b2", "0a1b2c3d4", "00000000000000c3" };        // of 1.2.0, of 1.3.0, the present one, of 1.4.0
static int old;                                    // 12 or 13: the version on the frame. (14 only in `earlier`)
static bool used;                                  // there is a list of photos already
static settings_t told;                            // what it has said last
static void old_start(int version)                 // confirmed, after a reset
{
    nvs_flash_deinit_partition("cfg");             // the library keeps what it knows in a place of its own
    forget(POWER_ON);
    strcpy(build, program[version - 12]);
    record = ESP_OTA_IMG_VALID; why = ESP_RST_POWERON;
    old = version;
    if (version == 12) { v12_settings_init(); v12_guard_boot(); return; }
    v13_guard_early(); v13_settings_expect(used);
    if (v13_guard_settings()) v13_settings_init();
    v13_guard_boot();
}
static settings_t *old_settings(void) { return old == 12 ? &v12_g_settings : &v13_g_settings; }
static bool old_knows(void) { return old == 12 ? v12_settings_ok() : v13_settings_loaded(); }
static bool old_save(int n) { *old_settings() = number(n); if (!(old == 12 ? v12_settings_save() : v13_settings_save())) return false; told = number(n); return true; }

// ---- frames in use ----
#define PASTS 10
static const char *PAST[PASTS] = { "1.2.0, first settings", "1.2.0, three times other settings", "1.2.0, its first sector is full", "1.2.0, after years", "1.3.0, first settings", "1.3.0, other settings",
                                   "1.3.0, other settings twice", "1.3.0 after 1.2.0, nothing chosen since", "1.3.0 after 1.2.0, other settings",
                                   "1.3.0, other settings, and no restart since" };
static void past(int h)
{
    static const struct { int from, saves, then; } P[PASTS] = { { 12, 1, 0 }, { 12, 4, 0 }, { 12, 25, 0 }, { 12, 333, 0 }, { 13, 1, 0 }, { 13, 2, 0 }, { 13, 3, 0 }, { 12, 3, 1 }, { 12, 25, 2 }, { 13, 2, 0 } };
    calm(); weaks = 0; memset(chip, 0xFF, sizeof chip);
    used = false;
    old_start(P[h].from);
    used = true;
    if (P[h].from == 12) v12_settings_mark_store_used(); else v13_settings_mark_store_used();
    for (int i = 0; i < P[h].saves; i++) if (!old_save(500 + i)) broken("the past cannot begin: %s", PAST[h]);
    if (P[h].then) old_start(13);
    if (P[h].then > 1 && !old_save(900)) broken("the past cannot go on: %s", PAST[h]);
    old_start(old);
    if (!old_knows() || !same(old_settings(), &told)) broken("the old version does not know its own settings: %s", PAST[h]);
    if (h == PASTS - 1 && !old_save(901)) broken("the past cannot go on: %s", PAST[h]);
}

// ---- the installer: which sector does the version before not need? The one without which it still knows everything, whatever is in it: its own code says so ----
static uint8_t is[4][4096];                        // the frame when the update begins
static bool spared(int s)
{
    fmt_record_t r = { .generation = 1, .photos = 2, .settings = FMT_USUAL };
    for (int how = 0; how < 3; how++) {
        memcpy(chip, is, sizeof chip);
        if (how) memset(chip[s], 0xFF, 4096); else format_settings(chip[s], &r);
        if (how == 2) memcpy(chip[s], "PAST", 4);
        old_start(old);
        if (!old_knows() || !same(old_settings(), &told)) return false;
    }
    return true;
}
static void update(int spare, int witness)         // the new program and its note are on the frame, and it starts for the first time
{
    fmt_note_t n = { .kind = 2, .build = program[2], .records = 9, .spare = spare, .witness = witness, .witness_crc = fmt_crc(is[witness], 4096),
                     .settings = { .interval = told.interval_s, .shuffle = told.shuffle, .battery_mark = told.battery_mark, .daily_at = told.daily_min, .zone = told.local.offset_min, .name = told.name } };
    memcpy(n.mac, mac, 6);
    memcpy(chip, is, sizeof chip);
    format_note(chip[NOTE], &n);
    strcpy(build, program[2]);
    record = ESP_OTA_IMG_PENDING_VERIFY; why = ESP_RST_SW;
    calm(); weaks = 0;
}
static bool run(start_t how)                       // main.c in short. true: confirmed
{
    forget(how);
    if (setjmp(out)) return false;
    guard_early();
    if (guard_settings()) settings_init();
    guard_boot();
    for (volatile uint32_t ms = 300; ms < 20000; ms += 40) {
        now_us = ms * 1000LL;
        if (settings_loaded() && !same(&g_settings, &told)) broken("the new version says \"%s\", and the one before said \"%s\"", g_settings.name, told.name);
        if (guard_confirm_update((health_t){ .store = true, .settings = settings_loaded(), .tasks = true, .usb = true }, ms)) { guard_adopt(); return true; }
    }
    broken("still on trial after 20 seconds");
}
static void proves_and_no_more(void)               // the storage has proven itself, and then the new version ends
{
    forget(RESTARTS);
    guard_early(); guard_settings(); settings_init(); guard_boot();
    if (!settings_prove()) broken("the storage does not work");
}
static void old_is_back(int version)
{
    static uint8_t now[4][4096];
    const settings_t before = told;
    memcpy(now, chip, sizeof now);
    const int n = weaks;
    calm();
    for (int m = 0; m < (n ? 4 : 1); m++) {        // cells that the power cut has left between 0 and 1 may say anything
        memcpy(chip, now, sizeof chip);
        weaks = n; mood = m;
        old_start(version);
        if (!old_knows()) broken("the version before is back, and does not know its settings");
        if (!same(old_settings(), &told)) broken("the version before is back, and says \"%s\" instead of \"%s\"", old_settings()->name, told.name);
        if (!(version == 12 ? v12_settings_store_used() : v13_settings_store_used())) broken("the version before is back, and has forgotten that there are photos");
        if (!old_save(7)) broken("the version before is back, and cannot save anything");
        old_start(version);
        if (!old_knows() || !same(old_settings(), &told)) broken("the version before is back, and forgets what is saved");
        told = before;
    }
    weaks = 0; mood = 0;
}
static void back(void)
{
    static const struct { int what, how; } LASTING[] = { { 7, 0 }, { READS, 0 }, { READS, 1 }, { WRITES | ERASES, 0 }, { WRITES | ERASES, 1 }, { ERASES, 0 }, { ERASES, 1 }, { ERASES, 4 }, { WRITES, 0 }, { WRITES, 1 }, { WRITES, 4 } };
    static uint8_t seen[4096], first[4][4096];
    for (int h = 0; h < PASTS; h++) {
        past(h);
        const int version = old;
        long tried = 0, came_back = 0, places = 0, in_use = 0;
        memcpy(first, chip, sizeof first);
        const settings_t mine = told;
        for (int s = 0; s < 3; s++) for (int w = 0; w < 3; w++) {
            bool blank = true;
            memcpy(is, first, sizeof is);
            old = version; told = mine;
            for (int i = 0; i < 4096; i++) blank &= is[w][i] == 0xFF;
            in_use += !s && !blank;
            snprintf(at_what, sizeof at_what, "%s; spare %d, witness %d", PAST[h], s, w);
            if (w == s || blank || !spared(s)) continue;
            places++;
            update(s, w);
            if (!run(RESTARTS) || !settings_loaded()) broken("an update without any trouble is not kept");
            const long n = calls;
            assert(n < (long)sizeof seen);
            for (long c = 0; c < n; c++) seen[c] = did[c].what == READS && did[c].at > 256 && did[c].at < 3840 ? 0 : did[c].what;
            for (long c = 1; c <= n; c++) for (int how = 0; seen[c - 1] && how < CUTS + WAYS + (int)(sizeof LASTING / sizeof *LASTING); how++) {
                const int l = how - CUTS - WAYS;
                if ((how && how < CUTS && seen[c - 1] == READS) || (l >= 0 && !(LASTING[l].what & seen[c - 1]))) continue;
                snprintf(at_what, sizeof at_what, "%s; spare %d, witness %d: %s %ld (%d)", PAST[h], s, w, how < CUTS ? "power cut at" : l < 0 ? "wrong at" : "wrong from", c, how);
                update(s, w);
                if (how < CUTS) { cut = c; cut_how = how; }
                else if (l < 0) { wrong.from = wrong.to = c; wrong.what = 15; wrong.how = how - CUTS; wrong.where = 15; }
                else { wrong.from = c; wrong.to = 1 << 30; wrong.what = LASTING[l].what; wrong.how = LASTING[l].how; wrong.where = 15; }
                tried++;
                if (run(RESTARTS) || record != ESP_OTA_IMG_PENDING_VERIFY) continue;     // it stays (or this was being written down): then the version before does not come back by itself
                came_back++;
                old_is_back(version);
            }
            // It has come back after a trial that got far, and the owner chooses something else. The next update takes that, and not what the first one has left behind
            snprintf(at_what, sizeof at_what, "%s; spare %d, witness %d: a second update", PAST[h], s, w);
            update(s, w);
            proves_and_no_more();
            old_start(version);
            if (!old_knows() || !old_save(42)) broken("the version before cannot go on");
            memcpy(is, chip, sizeof is);
            int spare = -1, witness = -1;
            for (int i = 0; i < 3; i++) if (spared(i)) { spare = i; break; }
            for (int i = 0; i < 3; i++) { bool any = false; for (int k = 0; k < 4096; k++) any |= is[i][k] != 0xFF; if (i != spare && any && memcmp(is[i], "PAST", 4)) witness = i; }
            if (spare < 0 || witness < 0) broken("there is no place for a second update: %d, %d", spare, witness);
            update(spare, witness);
            if (!run(RESTARTS) || !settings_loaded() || !same(&g_settings, &told)) broken("the second update does not take over what was chosen last");
        }
        if (!places) broken("no sector can be spared: %s", PAST[h]);
        printf("  %-40s %ld sectors in use, %ld ways to choose spare and witness, %ld trials with a fault or a power cut, %ld times the version before came back and found everything\n", PAST[h], in_use,
               places, tried, came_back);
    }
}

// Two bits are wrong in the sector that 1.2.0 writes into, one of them where it says which entries count. Then the new version starts
static void minute(bool by_13)
{
    static uint8_t good[4][4096];
    static long tried, refused;
    past(1);
    memcpy(good, chip, sizeof good); memcpy(is, chip, sizeof is);
    int spare = 0, sector = 0;
    for (int s = 0; s < 3; s++) if (good[s][32] != 0xFF) sector = s;
    for (int s = 0; s < 3; s++) if (s != sector) spare = s;
    for (int e = 0; e < 126; e++) for (int a = 0; a < 2; a++) for (int b = 0; b < 256; b++) {
        const int state = 32 * 8 + 2 * e + a, bit = (64 + 32 * e) * 8 + b;
        if (good[sector][state / 8] >> state % 8 & 1) continue;
        update(spare, sector);
        chip[sector][state / 8] ^= (uint8_t)(1 << state % 8); chip[sector][bit / 8] ^= (uint8_t)(1 << bit % 8);
        tried++;
        snprintf(at_what, sizeof at_what, "bits %d and %d", state, bit);
        if (by_13) {
            nvs_flash_deinit_partition("cfg"); forget(RESTARTS); strcpy(build, program[1]);
            v13_settings_expect(true); v13_settings_init();
            if (v13_settings_loaded() && !same(&v13_g_settings, &told)) {
                printf("REASON Q5 history: bits %d and %d are wrong, and an earlier choice of the owner is back: minute %u instead of %u\n", state, bit, v13_g_settings.daily_min, told.daily_min);
                exit(1);
            }
        } else if (!run(RESTARTS)) refused++;      // (run looks at every value that it says)
        else if (!settings_loaded()) broken("it is kept without settings");
    }
    printf("%ld pairs of wrong bits after the settings had been told: never an earlier choice. %ld times the update went back\n", tried, refused);
}

static void areas(void)
{
    puts("# The settings area (0x4C000, three sectors) of frames with version 1.2.0 or 1.3.0, written by the real code of these versions. All settings are made up. fw/test/test_back.c makes this\n"
         "# file (test_back areas > old_settings.txt) and settings.sh compares the two; the tests of web/src/note.js read it. spare: the sectors without which the old version still knows everything,\n"
         "# as its own code says. witness: in use, and the one that it writes into next. bytes: up to the last one that is not FF; sectors that are not mentioned are blank.");
    for (int h = 0; h < PASTS; h++) {
        int witness = -1;
        uint32_t most = 0;
        past(h);
        memcpy(is, chip, sizeof is);
        printf("\narea %s\nversion %s\nspare", PAST[h], old == 12 ? "1.2.0" : "1.3.0");
        for (int s = 0; s < 3; s++) if (spared(s)) printf(" %d", s);
        for (int s = 0; s < 3; s++) {
            uint32_t w[2];
            memcpy(w, is[s], 8);
            if (w[0] == 0xFFFFFFFF || w[0] == 0x54534150 || (witness >= 0 && w[1] < most)) continue;
            witness = s; most = w[1];
        }
        printf("\nwitness %d\n", witness);
        for (int s = 0; s < 3; s++) {
            int n = 4096;
            while (n && is[s][n - 1] == 0xFF) n--;
            if (n) printf("sector %d", s);
            for (int i = 0; i < n; i++) printf("%s%02x", i % 32 ? "" : "\nbytes ", is[s][i]);
            if (n) puts("");
        }
    }
}

// ---- the other way round: an older version is put on a frame that has the present one, by the page of that version. Its trial, as its own main.c makes it ----
static volatile uint32_t took;                     // ms
static __attribute__((noinline)) bool older_looks(int version, uint32_t ms)
{
    now_us = ms * 1000LL;
    const health_t h = { .store = true, .tasks = true, .usb = true, .settings = version == 12 ? v12_settings_ok() : version == 13 ? v13_settings_loaded() : v14_settings_loaded() };
    if (!h.settings && ms % 5000 < 40) { if (version == 12) v12_settings_retry(); else if (version == 13) v13_settings_retry(); else v14_settings_retry(); }         // (main.c of all three looks every five seconds)
    return version == 12 ? v12_guard_confirm_update(h, ms, false) : version == 13 ? v13_guard_confirm_update(h, ms) : v14_guard_confirm_update(h, ms);
}
static bool older_stays(int version)
{
    nvs_flash_deinit_partition("cfg"); forget(RESTARTS); strcpy(build, program[version == 14 ? 3 : version - 12]); old = version; record = ESP_OTA_IMG_PENDING_VERIFY; why = ESP_RST_SW;
    if (setjmp(out)) { if (end != WENT_BACK) broken("its trial ends in another way"); return false; }
    if (version == 12) { v12_settings_init(); v12_guard_boot(); }
    else if (version == 13) { v13_guard_early(); v13_settings_expect(true); if (v13_guard_settings()) v13_settings_init(); v13_guard_boot(); }
    else { v14_guard_early(); if (v14_guard_settings()) v14_settings_init(); v14_guard_boot(); }
    for (took = 300; took < 20000; took += 40) if (older_looks(version, took)) return true;
    broken("still on trial after 20 seconds");
}
static void ours(start_t how)                      // the present version, confirmed, and it has to know what was told
{
    strcpy(build, program[2]); record = ESP_OTA_IMG_VALID; why = how == POWER_ON ? ESP_RST_POWERON : ESP_RST_SW;
    if (!run(how) || !settings_loaded() || !same(&g_settings, &told)) broken("the present version does not know its settings");
}
static fmt_settings_t as_told(void) { fmt_settings_t s = { .interval = told.interval_s, .shuffle = told.shuffle, .battery_mark = told.battery_mark, .daily_at = told.daily_min, .zone = told.local.offset_min, .name = told.name }; return s; }
static void its_note(uint32_t generation)          // the page of 1.4 puts a note there with what INFO has said (only 1.4 reads it): that the settings have its own format, for it knows no other one with a generation
{
    fmt_note_t n = { .kind = 2, .build = program[3], .records = 9, .spare = 255, .witness = 255, .settings_gen = generation, .settings = as_told() };
    memcpy(n.mac, mac, 6); format_note(chip[NOTE], &n);
}
static void earlier(void)
{
    static const char *const NAME[] = { "1.2.0", "1.3.0", "1.4.0" };
    static const settings_t USUAL_12 = { .interval_s = 86400, .battery_mark = 1, .daily_min = 480 };
    static uint8_t left[4][4096];
    // Before that: nothing else is in their way. On a frame with settings of their own they stay, and know them
    strcpy(at_what, "1.3.0 on a frame of its own"); past(5); if (!older_stays(13) || !same(&v13_g_settings, &told)) broken("it does not stay");
    strcpy(at_what, "1.4.0 on a frame of its own"); memset(chip, 0xFF, sizeof chip); told = number(500);
    for (int i = 0; i < 3; i++) format_settings(chip[i], &(fmt_record_t){ .generation = 4, .photos = 2, .settings = as_told() });
    its_note(4); if (!older_stays(14) || !same(&v14_g_settings, &told)) broken("it does not stay");
    for (int v = 12; v < 15; v++) {
        uint32_t longest = 0; int frames = 0, more = 0, both = 0;
        for (int k = 0; k < 40; k++) for (int slept = 0; slept < 2; slept++) {      // so many changes before: the three places are filled and renewed in turn, so the older version finds something else each time
            snprintf(at_what, sizeof at_what, "%s on a frame with the present version, after %d changes%s", NAME[v - 12], k, slept ? " and a restart" : "");
            calm(); weaks = 0; memset(chip, 0xFF, sizeof chip); told = number(500); frames++;
            for (int i = 0; i < 3; i++) format_place(chip[i], i, &(fmt_record_t){ .generation = 4, .photos = 2, .settings = as_told() });
            ours(POWER_ON);
            for (int i = 1; i <= k; i++) { told = g_settings = number(500 + i); if (!settings_save()) broken("change %d is not saved", i); }
            if (slept) ours(RESTARTS);
            its_note(settings_generation()); memcpy(left, chip, sizeof left);
            if (older_stays(v)) {
                if (v > 12) broken("it stays, and says that the pictures change every %u s, instead of %u", (unsigned)(v == 13 ? v13_g_settings : v14_g_settings).interval_s, (unsigned)told.interval_s);
                if (!same(&v12_g_settings, &USUAL_12)) broken("it stays, and has other settings than the usual ones: every %u s", (unsigned)v12_g_settings.interval_s);
                // It goes on by itself, perhaps with other settings that somebody chooses. Then the present version comes once more
                old = 12; told = USUAL_12; if (slept && !old_save(42)) broken("it stays, and cannot save anything");
                old_start(12); if (!old_knows() || !same(old_settings(), &told)) broken("it stays, and forgets what is saved");
                memcpy(is, chip, sizeof is); int spare = -1, witness = -1; uint32_t w[3][2];         // (chosen like the page does it: oldSettings in web/src/note.js)
                for (int i = 0; i < 3; i++) {
                    memcpy(w[i], is[i], 8);
                    if (w[i][0] == 0xFFFFFFFF || w[i][0] == 0x54534150) { if (spare < 0) spare = i; } else if (witness < 0 || w[i][1] > w[witness][1]) witness = i;
                }
                if (spare < 0 || witness < 0) broken("there is no place for the way back to the present version: %d, %d", spare, witness);
                for (int i = 0; i < 3; i++) both += i != witness && w[i][0] == 0x54534150;
                update(spare, witness); if (!run(RESTARTS) || !settings_loaded() || !same(&g_settings, &told)) broken("the present version does not take over what it says"); more++;
            } else {
                if (v == 12) broken("it goes back");
                if (took > longest) longest = took;
                if (memcmp(left, chip, 3 * 4096)) broken("it goes back, and has changed something in the settings");
                ours(RESTARTS);
            }
        }
        if (v == 12) printf("  1.2.0 on %d frames with the present version: it stays, with the usual settings; and the present one, put back %d times, goes on with what 1.2.0 says, though its own older settings were still in %d places\n", frames, more, both);
        else printf("  %s on %d frames with the present version: it does not know the settings, changes nothing in them, and goes back after %.1f s at most. Then they are as they were\n", NAME[v - 12], frames, longest / 1000.0);
    }
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "areas")) { areas(); return 0; }
    if (argc == 2 && !strcmp(argv[1], "earlier")) { earlier(); return 0; }
    if (argc == 2 && !strcmp(argv[1], "back")) { back(); puts("back ok"); return 0; }
    if (argc > 1 && !strcmp(argv[1], "minute")) { minute(argc > 2); return 0; }
    puts("no such part");
    return 2;
}
