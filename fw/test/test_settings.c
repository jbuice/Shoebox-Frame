// SPDX-License-Identifier: MIT
// The owner's settings: saving with a power cut in every step, one worn or damaged place, the first start after an installation, and the update from the versions before.
// Each start of the frame is a process of its own, so nothing but the flash outlives it. The bytes that an installer has written come from formats.txt.
#include "idf.h"
#include "../main/note.h"
#include "../main/proto_core.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

enum { NOTE = 3, CUT = 9 };
typedef struct {
    uint8_t flash[4][4096];                    // three places for the settings, and the sector with the note
    int cut, how;                              // the power fails in this write or erase, counted from 1, 0 = never: nothing of it has happened, about half, or all
    int sick, way;                             // this place, counted from 1, takes nothing any more (1), cannot be read either (2), or looks blank (3)
    int erases;
    // what the last start has said
    bool known, said; settings_t s; photos_t photos; int places, crashes; uint32_t list_from;
} world_t;
static world_t *W;
static int changes;
long sim_errors;

static const esp_partition_t CFG = { .size = 3 * 4096 }, APP = { .size = 0x180000 };
esp_err_t esp_partition_register_external(void *c, size_t o, size_t n, const char *l, int t, int u, const esp_partition_t **p) { (void)c; (void)l; (void)t; (void)u; assert(o == 0x4C000 && n == CFG.size); *p = &CFG; return 0; }
const esp_partition_t *esp_ota_get_running_partition(void) { return &APP; }
esp_err_t esp_efuse_mac_get_default(uint8_t *mac) { memcpy(mac, W->flash[NOTE] + 8, 6); return 0; }
int esp_app_get_elf_sha256(char *to, size_t n) { snprintf(to, n, "%.16s", (char *)W->flash[NOTE] + 16); return 0; }        // the note is always for this frame and this program
uint32_t esp_random(void) { return (uint32_t)rand(); }
esp_err_t esp_partition_read(const esp_partition_t *p, size_t at, void *to, size_t n)
{
    const int s = p == &APP ? NOTE : (int)(at / 4096);
    if (p == &APP) { assert(at >= 0x17F000); at -= 0x17F000; }
    assert(at % 4096 + n <= 4096 && s < 4);
    memcpy(to, W->flash[s] + at % 4096, n);
    if (s != W->sick - 1 || W->way == 1) return 0;
    memset(to, 0xFF, n);
    return W->way == 2 ? -1 : 0;
}
esp_err_t esp_partition_write(const esp_partition_t *p, size_t at, const void *from, size_t n)
{
    assert(p == &CFG && at % 4096 + n <= 4096);
    if ((int)(at / 4096) == W->sick - 1) return -1;
    changes++;
    for (size_t i = 0; i < n; i++) if (changes != W->cut || W->how == 2 || (W->how == 1 && i < n / 2)) W->flash[at / 4096][at % 4096 + i] &= ((const uint8_t *)from)[i];
    if (changes == W->cut) _exit(CUT);
    return 0;
}
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t at, size_t n)
{
    assert(p == &CFG && n == 4096 && at % 4096 == 0);
    if ((int)(at / 4096) == W->sick - 1) return -1;
    changes++; W->erases++;
    for (size_t i = 0; i < n; i++) if (changes != W->cut || W->how == 2 || (W->how == 1 && rand() % 2)) W->flash[at / 4096][i] = 0xFF;
    if (changes == W->cut) _exit(CUT);
    return 0;
}

// One start of the frame: it reads the settings, does this, and says what is in force. false: the power has failed meanwhile
static bool start(bool trial, void (*and)(void))
{
    fflush(stdout);
    const pid_t p = fork();
    if (!p) {
        W->said = false;
        settings_init();
        settings_allow(!trial);
        settings_allow(!trial);                // main.c comes by here all the time: now what is out of order is put right
        if (and) and();
        W->known = settings_loaded(); W->s = g_settings; W->photos = settings_photos(); W->places = settings_places(); W->list_from = settings_list_from(); W->crashes = settings_crashes("this program");
        _exit(0);
    }
    int st;
    assert(waitpid(p, &st, 0) == p && WIFEXITED(st) && (WEXITSTATUS(st) == 0 || WEXITSTATUS(st) == CUT));
    return !WEXITSTATUS(st);
}
static int choice;                             // the owner's, no two are alike
static settings_t number(int n)
{
    settings_t s = { .interval_s = 3600, .shuffle = n & 1, .battery_mark = n >> 1 & 1, .daily_min = (uint16_t)(n % 1440), .local.offset_min = 60 };
    snprintf(s.name, sizeof s.name, "number %d", n);
    return s;
}
static bool is(int n) { const settings_t s = number(n); return W->known && !memcmp(&W->s, &s, sizeof s); }
static void chooses(void) { g_settings = number(choice); W->said = settings_save(); }
static void anew(void) { W->said = settings_reset(); }

// A paragraph of formats.txt that begins like this: its sectors, one after the other, to the places from `to` on
static void example(const char *title, int to)
{
    FILE *f = fopen("formats.txt", "r");
    char line[300];
    bool in = false;
    int at = 0, s = to - 1;
    assert(f);
    while (fgets(line, sizeof line, f)) {
        if (!in) { in = !strncmp(line, title, strlen(title)); if (in && strncmp(title, "area", 4)) { memset(W->flash[++s], 0xFF, 4096); at = 0; } continue; }
        if (*line == '\n') break;
        if (!strncmp(line, "sector", 6)) { memset(W->flash[++s], 0xFF, 4096); at = 0; }
        if (!strncmp(line, "end ", 4)) memcpy(W->flash[s] + 4080, line + 4, 16);
        unsigned b;
        if (!strncmp(line, "bytes ", 6)) for (char *c = line + 6; sscanf(c, "%2x", &b) == 1; c += 2) W->flash[s][at++] = (uint8_t)b;
    }
    fclose(f);
    assert(at);
}
static void calm(void) { W->cut = W->sick = 0; }
static void installed(void) { calm(); W->erases = 0; example("area after a first installation", 0); example("note a first installation", NOTE); }

static void first_start(void)
{
    installed();
    assert(start(true, NULL) && W->known && W->photos == PHOTOS_NONE_YET && W->s.interval_s == 86400 && W->s.daily_min == 480 && W->s.battery_mark && !*W->s.name && W->places == 3);
    memset(W->flash, 0xFF, 3 * 4096);          // nothing there: nobody knows the settings, and nobody guesses. The owner can begin anew
    assert(start(false, NULL) && !W->known && W->photos == PHOTOS_UNKNOWN);
    assert(start(false, anew) && W->said && start(false, NULL) && W->known && W->s.interval_s == 86400 && W->photos == PHOTOS_IN_USE);
}
static void refused(void)                      // what is no setting is not taken
{
    assert(!settings_set("interval", "60") && !settings_set("interval", "x") && !settings_set("daily_at", "1440") && !settings_set("shuffle", "2") && !settings_set("colour", "1"));
    assert(settings_set("interval", "0") && settings_set("daily_at", "1439") && settings_set("name", "K\xC3\xBC" "che \"1\"\n") && !strcmp(g_settings.name, "K\xC3\xBC" "che 1"));
    W->said = true;
}

// The owner chooses something 20 times, so every place gets full and is erased meanwhile. Each time the power fails in every step of it, in three ways: then the old settings are in force or
// the new ones, whole, and the next choice is saved
static void power_cuts(void)
{
    static world_t was;
    int cuts = 0;
    installed();
    for (choice = 1; choice <= 20; choice++) {
        was = *W;
        for (int cut = 1; ; cut++) {
            bool over = false;
            for (int how = 0; how < 3 && !over; how++, cuts++) {
                *W = was; W->cut = cut; W->how = how;
                over = start(false, chooses);
                const bool said = W->said;
                assert(!over || said);
                calm();
                assert(start(false, NULL) && (is(choice) || (!said && (choice > 1 ? is(choice - 1) : W->known && !*W->s.name))));
                if (how != 1) continue;
                choice += 1000;
                assert(start(false, chooses) && W->said && start(false, NULL) && is(choice) && W->places == 3);
                choice -= 1000;
            }
            if (over) break;
        }
        *W = was;
        assert(start(false, chooses) && W->said);
    }
    printf("  %d power cuts while settings were saved: always the old ones or the new ones; 20 changes cost %d erases\n", cuts, W->erases);
    assert(W->erases <= 12);
}
static void one_place(void)                    // one of the three takes nothing any more, cannot be read, or is damaged, from any moment on: the settings stay, and all that is chosen is saved
{
    for (int place = 1; place <= 3; place++) for (int way = 1; way <= 4; way++) for (int from = 1; from < 12; from += 5) {
        installed();
        for (choice = 1; choice <= 45; choice++) {
            if (choice == from && way == 4) memset(W->flash[place - 1] + 100, 0, 700);
            if (choice == from && way < 4) { W->sick = place; W->way = way; }
            assert(start(false, choice % 3 ? chooses : NULL));
            if (choice % 3) assert(W->said);
            assert(start(false, NULL) && is(choice % 3 ? choice : choice - 1));
        }
        if (way == 4) assert(W->places == 3);  // and what was only damaged is in order again
    }
}
static void proves(void) { W->said = settings_prove(); }
static void updates(void)                      // the version before had other settings than the usual ones. On trial nothing of them is lost, whatever happens, and then they are the present version's
{
    static world_t was;
    for (int from12 = 0; from12 < 2; from12++) {
        installed();
        if (from12) {                          // 1.2 and 1.3 had another format: the settings are in the note, one sector is free, and one is the witness that nothing was changed since
            for (int i = 0; i < 4096 * 3; i++) W->flash[i / 4096][i % 4096] = (uint8_t)(i % 97 + 1);
            example("note an update from version 1.2", NOTE);
            const uint32_t sum = crc32_update(0, W->flash[0], 4096);
            memcpy(W->flash[NOTE] + 48, &sum, 4);
            const uint32_t all = crc32_update(0, W->flash[NOTE], 160);
            memcpy(W->flash[NOTE] + 160, &all, 4);
        } else {                               // three records of 1.4
            for (int s = 0; s < 3; s++) example("settings a copy that a frame in use", s);
            example("note an update from version 1.4", NOTE);
        }
        was = *W;
        const char *name = from12 ? "Gro\xC3\x9Fmutters Bilder im Wohnraum" : "K\xC3\xBC" "che & Flur";
        #define KEPT (W->known && !strcmp(W->s.name, name) && W->s.shuffle && W->photos == PHOTOS_IN_USE && W->s.local.offset_min == (from12 ? 60 : -300))
        for (int cut = 1, over = 0; !over; cut++) for (int how = 0; how < 3; how++) {
            *W = was; W->cut = cut; W->how = how;
            over = start(true, proves);        // the power fails while it is on trial
            assert(!over || W->said);
            calm();
            assert(!memcmp(W->flash[0], was.flash[0], 4096) || !from12);                 // the version before still finds what it needs
            assert(start(true, proves) && W->said && KEPT);
            W->cut = cut;                      // ... or at the first start after that
            start(false, NULL);
            calm();
            assert(start(false, NULL) && KEPT);
            choice = 7;
            assert(start(false, chooses) && W->said && start(false, NULL) && is(7) && W->places == 3);
        }
    }
}
static void notes_it(void) { W->said = settings_photos_begun() && settings_note_crashes("this program", 3) && settings_list_begins(77, true) && settings_list_begins(12, true); }
static void beside_the_settings(void)
{
    installed();
    assert(start(false, notes_it) && W->said && start(false, NULL) && W->photos == PHOTOS_IN_USE && W->crashes == 3 && W->list_from == 77 && W->s.interval_s == 86400);
    choice = 5;
    assert(start(false, chooses) && start(false, NULL) && is(5) && W->crashes == 3 && W->list_from == 77);
    assert(start(false, anew) && start(false, NULL) && W->s.interval_s == 86400 && W->list_from == 77);
    assert(start(false, refused) && W->said && start(false, NULL) && W->s.interval_s == 86400);
}

int main(void)
{
    W = mmap(NULL, sizeof *W, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    assert(W != MAP_FAILED);
    first_start(); beside_the_settings(); updates(); one_place(); power_cuts();
    puts("settings ok");
}
