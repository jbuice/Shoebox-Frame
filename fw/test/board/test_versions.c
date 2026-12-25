// SPDX-License-Identifier: MIT
// The memory that outlives a restart outlives an update as well, and the way back. This version, the one before it, and this one again, one after the other on the same frame: what does each of them make of what
// the other one has left there? What it does not know it must not take for "never", nor for something else (docs/DESIGN.md, S-C): no photo comes twice, none is left out, the changes go on, and a press works.
// (Once this version has stayed the settings have a format that the one before does not know. So if somebody puts that one back it cannot stay: it has its ten seconds, and must leave everything as it is.)
// Each step is a program of its own, made of the sources of that version; versions.sh calls them one after the other: test_versions [-v] FRAME STEP WHAT HOW PLACE. FRAME: the file in which the frame waits meanwhile
//
// Where in this memory a program keeps something depends on its size and on the order in which it was linked. So PLACE is what the next version finds at the places where it looks:
#include "story.h"

enum { SAME, MOVED, APART, PLACES };                              // what the other one has left there; the same, but some bytes further on; or what it has left there itself, the last time that it has run, however long ago
#define NEVER UINT64_MAX
#define MS 1000ull
enum { ASLEEP, SPENT, NOT_RECORDED, CRASHED, ROW, WHATS };         // WHAT: how the version before was left
static const char *const WHAT[] = { "it sleeps as usual", "somebody has used up the allowance", "a picture has just been complete, and that is not written down", "it has crashed three times in a row", "a row of crashes, and it rests" };
_Static_assert(sizeof(((world_t *)0)->rtc_noinit) == 4096, "mine");
enum { STAYS, GOES_BACK, CRASHES, HANGS, HOWS };                   // HOW: what becomes of the new version, the first time
static const char *const HOW[] = { "the new one stays, and then somebody puts the old one there", "the new one cannot read the settings, and goes back", "the new one crashes at once", "the new one hangs, until the last watchdog comes" };
typedef struct { uint8_t settings[104]; long photos; uint64_t from[4]; int what, how; bool told, seen, has[2]; uint8_t mine[2][4096]; } own_t;       // from: when the steps began
#define O ((own_t *)(void *)W->own)
static void visit(void)
{
    if (W->now < ALONE) { load(); EXPECT(shows("\"settings_ok\":true"), "no information"); settings_told(O->settings); O->photos = number("photos"); O->told = true; return; }
    for (int i = 0; i < 60 && connected() && !shows("\"update\":\"confirmed\""); i++) pause_us(250 * MS);
    if (!connected()) return;
    EXPECT(shows("\"update\":\"confirmed\"") && shows("\"store\":\"ok\"") && shows("\"settings_ok\":true"), "not in order: %.900s", answer); O->seen = true;
}
static uint64_t next_after(uint64_t t) { for (int i = 0; i < W->pics; i++) if (PHOTO(i) && W->pic[i].at >= t) return W->pic[i].at; return NEVER; }
static void goes_on(uint64_t from, uint64_t to, const char *who)      // nobody is there, and there is a picture every hour
{
    const int hours = (int)((to - from) / HOUR), n = pictures(from, to); EXPECT(n >= hours - 1 && n <= hours + 1, "%s: %d pictures in %d hours", who, n, hours);
    EXPECT(next_after(from) < from + HOUR + 60 * SEC, "%s: the first change comes after %.0f s", who, (double)(next_after(from) - from) / 1e6); const sum_t s = sum(from, to); EXPECT(s.longest < 60 && !s.crashes, "%s: awake for %.0f s, %d crashes", who, s.longest, s.crashes);
}
static void begins(esp_ota_img_states_t record, esp_reset_reason_t why)       // another program starts now
{
    W->stub = NULL; W->ota = record; W->sleeping = false; W->reason = why; W->causes = 0; W->last.on = false; W->strikes = W->presses = W->cables = W->lies = 0; W->stuck_to = 0;
}
static void installed(void)                                       // from now on the present program is on trial, and a computer looks
{
    EXPECT(install_update(newest_list(), (uint32_t)O->photos, 0, O->settings), "the installer would refuse this frame"); begins(ESP_OTA_IMG_PENDING_VERIFY, ESP_RST_USB); O->seen = false;
}
static uint64_t alone(uint64_t t)                                 // it stays: the computer goes, somebody presses the button, and a picture has to come. Then a day passes
{
    plug(t, t + 60 * SEC, COMPUTER); press(t + 120 * SEC, 200000); run(t + 200 * SEC); sound(); EXPECT(W->ota == ESP_OTA_IMG_VALID && O->seen, "the new version was not confirmed"); EXPECT(pictures(t + 120 * SEC, t + 150 * SEC) == 1, "a press after the update brings no picture");
    run(t + DAY + 200 * SEC); sound(); goes_on(t + 200 * SEC, W->now, "the new version"); return W->now;
}

static void the_old_one(int what)
{
    begin(5, "interval=3600"); computer = visit; run_until_asleep(DAY, 2 * DAY); sound(); EXPECT(W->sleeping && O->told, "it should sleep now"); const uint64_t next = W->wake_timer; O->what = what;
    switch (what) {
    case ASLEEP: run_until_asleep(next + 1000 * SEC, 2 * DAY); break;
    case SPENT: for (int i = 0; i < 700; i++) press(W->now + (uint64_t)i * 4 * SEC, 200000); run_until_asleep(W->now + 2800 * SEC, 2 * DAY); break;
    case NOT_RECORDED: world_keep(8); run(next + 30 * SEC); { const uint64_t at = next_after(next); EXPECT(at != NEVER, "no picture"); world_back(); run(at + 20 * MS); EXPECT(pictures(next, W->now) == 1, "the picture is not complete"); } break;      // (it has heard that from the panel, and is switching it off. What a running program knows is lost now)
    case CRASHED: case ROW: W->crash_after = 5000; W->crash_from = next; W->crash_to = NEVER; if (what == CRASHED) { run(next + 900 * MS); EXPECT(sum(next, W->now).crashes == 3, "%d crashes", sum(next, W->now).crashes); } else run(next + 200 * SEC); W->crash_after = W->crash_to = 0; break;
    }
    if (what != NOT_RECORDED) sound(); else *W->error = 0;
    SAID("  1.4.0: %s\n", WHAT[what]);
}
// The old program comes back: after a failed trial by itself, or because somebody has put it there. It does what it always does, and nobody can change that any more. This has to be enough
static void the_old_one_again(int place)
{
    const uint64_t t = W->now;
    if (O->how == STAYS) {
        static uint8_t cfg[CFG_SIZE]; memcpy(cfg, W->flash + CFG_OFFSET, CFG_SIZE); const int pics = W->pics; begins(ESP_OTA_IMG_PENDING_VERIFY, ESP_RST_USB); plug(t, t + 60 * SEC, COMPUTER); computer = NULL; run(t + 60 * SEC); sound(); computer = visit;
        // If it finds its own memory of a row of crashes again it rests at once, before it has looked at anything, and does not decide. The next start is one too many for a version on trial, so the loader takes the new one then
        const bool rests = O->what == ROW && place == APART; const start_t *s = &W->start[W->starts - 1];
        EXPECT(rests ? s->end == END_SLEEP && s->awake < SEC : s->end == END_GO_BACK && s->awake < 11 * SEC, "the old version stays, although it does not know the settings"); EXPECT(W->ota == (rests ? ESP_OTA_IMG_ABORTED : ESP_OTA_IMG_INVALID), "the record of the old version says %d", W->ota);
        EXPECT(W->pics == pics, "the old version draws, although it is on trial"); EXPECT(!memcmp(cfg, W->flash + CFG_OFFSET, CFG_SIZE), "the old version has changed the settings that it does not know");
        SAID(rests ? "    the old version is put there: it rests as before, so the loader gives it up at the next start\n" : "    the old version is put there: it does not know the settings, and goes back after %.1f s\n", s->awake / 1e6); return;
    }
    begins(ESP_OTA_IMG_VALID, O->how == GOES_BACK ? ESP_RST_SW : ESP_RST_PANIC); press(t + 100 * SEC, 200000); run(t + DAY + 200 * SEC); sound(); const sum_t s = sum(t + 200 * SEC, W->now);
    // If it finds its own memory again, it goes on resting, and it takes all the time since for time awake: then not even a press helps for some hours. That is what is wrong with it, and it cannot be put right any more
    if (O->what == ROW && place == APART) { SAID("    the old version again: it rests as before, %d pictures in a day\n", pictures(t, W->now)); return; }
    if (O->what == ROW) EXPECT(pictures(t + 100 * SEC, t + 130 * SEC) == 1, "the old version rested before, and now a press does not bring a picture");
    goes_on(t + 200 * SEC, W->now, "the old version"); SAID("    the old version again: %d pictures in a day, awake for %.0f s\n", pictures(t + 200 * SEC, W->now), s.awake);
}
static void the_new_one(int how, bool again)
{
    const uint64_t t = W->now; if (!again) O->how = how;
    if (again && O->how == STAYS) { begins(ESP_OTA_IMG_VALID, ESP_RST_SW); O->seen = false; } else installed();       // it is still there, in the other half, and has been confirmed long ago
    if (again || how == STAYS) {
        const int before = W->pics; alone(t); SAID("    %s: a press brings a picture, then %d in a day\n", again ? "the new version once more" : "the new version stays", pictures(t + 200 * SEC, W->now)); EXPECT(W->pics > before, "no picture");
        if (!again) for (int i = 0; i < 700; i++) press(W->now + (uint64_t)i * 4 * SEC, 200000);       // ... and somebody plays with it, so that there is a debt in the memory
        run_until_asleep(W->now + 2800 * SEC, W->now + 2 * HOUR); sound(); return;
    }
    if (how == GOES_BACK) world_lie(t, t + 60 * SEC, CFG_OFFSET, CFG_SIZE, LIE_ERROR); else if (how == CRASHES) { W->strike[0].at = t + 300 * MS + 200; W->strike[0].end = END_CRASH; W->strikes = 1; } else { W->stuck_from = t; W->stuck_to = t + SEC; W->stuck_dog = true; }
    plug(t, t + 60 * SEC, COMPUTER); computer = NULL; run(t + 740 * SEC); sound(); EXPECT(W->ota == ESP_OTA_IMG_ABORTED || W->start[W->starts - 1].end == END_GO_BACK, "it stays"); computer = visit;
    SAID("    %s\n", HOW[how]);
}

int main(int n, char **v)
{
    int k = 1; if (k < n && !strcmp(v[k], "-v")) { verbose = true; k++; }
    if (n - k != 5) { printf("usage: test_versions [-v] FRAME old|new|back|again WHAT HOW PLACE\n"); return 2; }
    const char *file = v[k], *step = v[k + 1]; const int what = atoi(v[k + 2]), how = atoi(v[k + 3]), place = atoi(v[k + 4]), me = strcmp(step, "old") && strcmp(step, "back"); world_new(); photos = 5;
    if (strcmp(step, "old")) {
        FILE *f = fopen(file, "rb"); EXPECT(f && fread(W, sizeof *W, 1, f) == 1, "%s is not a frame", file); fclose(f); W->verbose = verbose; computer = visit;
        if (place == MOVED) memmove(W->rtc_noinit + 40, W->rtc_noinit, sizeof W->rtc_noinit - 40);
        if (place == APART) { if (O->has[me]) memcpy(W->rtc_noinit, O->mine[me], sizeof W->rtc_noinit); else for (size_t i = 0; i < sizeof W->rtc_noinit; i++) W->rtc_noinit[i] = (uint8_t)rand(); }
    }
    if (!strcmp(step, "old")) the_old_one(what); else if (!strcmp(step, "back")) the_old_one_again(place); else the_new_one(how, !strcmp(step, "again"));
    // Nothing comes twice before all others have been there. Only if this memory does not come along nobody can know that the last picture of the old version was complete
    if (O->what != NOT_RECORDED || place == SAME) strict(0, NEVER, ALL(5));
    memcpy(O->mine[me], W->rtc_noinit, sizeof W->rtc_noinit); O->has[me] = true;
    FILE *f = fopen(file, "wb"); EXPECT(f && fwrite(W, sizeof *W, 1, f) == 1 && !fclose(f), "cannot write %s", file); return 0;
}
