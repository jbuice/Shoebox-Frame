// SPDX-License-Identifier: MIT
#include "guard.h"
#include "bench.h"
#include "kept_core.h"
#include "note.h"
#include "settings.h"
#include "show_core.h"
#include "sleep.h"
#include <stdlib.h>
#include <string.h>
#include "esp_app_desc.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"

#define MAGIC 0x47554133u
enum { AT_SETTINGS = 1, AT_DRAWING = 2, AT_REST = 4, AT_REST_AGAIN = 8 };      // what the program is doing. AT_REST_AGAIN: on its way to rest, and the start before has crashed there
// A count belongs to the program that counted: a new version begins at 0, and the crash of a version on trial is not held against the one that comes back.
// Every version since 1.3 has this block, with this layout and this magic number. So it also says which of them has run last, if it lies at the same place in all of them. That depends on what else is in this
// memory: if another version has kept it elsewhere, there is here what this one has left itself, maybe long ago. Whoever reads something out of this memory has to get along with that as well
static RTC_NOINIT_ATTR struct { uint32_t magic, app, count, at, check; } R;
// That count is written by guard_early, and the watchdog, the account of the time, the plan and the panel's pin come before it. A start that crashes in one of them would be counted by nobody, and so would one on its way
// from there to the rest. If every start did that, there would be no end to it. So the first thing of all is to write down that a start has begun; when it is past these places that is taken back (guard_through)
#define BEGUN_MAGIC 0x42454732u
#define BEGUN_LOOKS 4          // so many of them in a row may ask the loader's record whether this copy is a new one: that reads the flash, and may be what they crash from
#define BEGUN_PRESSES 100      // so often the button brings a start in the time of one rest, then only the timer does: a bad contact would keep the frame awake
// tries: rests that the timer has ended, since the last start that came to its proper end; presses: since it did that last; first: see guard_ended; resting: sleep_blind has been called, and nothing has come out of that rest yet
static RTC_NOINIT_ATTR struct { uint32_t magic, app; uint8_t begun, tries, presses, first; uint32_t resting, check; } B;
#define SAVED_MAGIC 0x53415631u
static RTC_NOINIT_ATTR struct { uint32_t magic, lost; uint64_t us; uint32_t check; } S;      // when the settings have got the count last, or since when this memory is there. lost: it had just begun anew then. See guard_calm
static uint8_t s_count;
static version_t s_version;
static bool s_pending;                         // the loader's record says PENDING_VERIFY: "on trial, and started"
static bool s_blind;                           // this start has ended a rest of guard_begin
static int s_ended = -1;                       // see guard_ended
static int s_ram;                              // this program's count in R before this start, -1 = nothing is known there
static guard_reason_t s_why;
static trial_t s_trial;
static bool s_early, s_leave, s_stored, s_noted;        // guard_early has counted this start; see guard_settings; the storage has the count too, and gets every change; it has taken the last one
static bool s_try, s_rested;                   // see guard_try; the last start has crashed on its way to rest

uint32_t guard_app(void)
{
    static uint32_t id;
    if (!id) { char sha[17] = ""; esp_app_get_elf_sha256(sha, sizeof sha); id = kept_sum(sha, sizeof sha); }
    return id;
}
uint32_t guard_ran_last(void) { return KEPT_OK(R, MAGIC) ? R.app : guard_app(); }
static void keep(uint32_t at) { R.app = guard_app(); R.count = s_count; R.at = at; KEPT_SEAL(R, MAGIC); }

static guard_reason_t reset_by(int reset, bool drawing)
{
    switch (reset) {
    case 0:                                    // ESP_RST_UNKNOWN: a glitch of the clock or the supply
    case ESP_RST_PANIC: case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: case ESP_RST_CPU_LOCKUP: return drawing ? BOOT_DRAWING : BOOT_CRASH;
    case ESP_RST_BROWNOUT: return BOOT_CRASH;
    case ESP_RST_POWERON: return BOOT_POWER_ON;
    default: return BOOT_NORMAL;               // somebody has asked for it
    }
}
static guard_reason_t reason(bool drawing)
{
    // Woken up: from deep sleep, or by the watchdog that was the alarm clock (sleep.c, last resort). If it was the button, the owner tries again
    if (sleep_wake_reason() != WAKE_RESET) return sleep_wake_reason() == WAKE_BUTTON ? BOOT_POWER_ON : BOOT_NORMAL;
    return reset_by(esp_reset_reason(), drawing);
}
int guard_ended(void) { return s_ended < 0 ? (int)esp_reset_reason() : s_ended; }

// Has the loader started this copy for the first time? If its record says PENDING_VERIFY that is so: the loader (ESP-IDF v5.5.7, bootloader_utility.c) turns NEW into that right before the first start, and takes a copy
// that it finds like that for one that has failed. Only a start out of deep sleep does not go by the record (CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP), so that is never the first one. NEW proves nothing: maybe it
// could not be changed. Nor does a torn record
static bool first_start(void) { return esp_reset_reason() != ESP_RST_DEEPSLEEP && guard_version() == VERSION_TRIAL && s_pending; }

static void begun_anew(uint8_t n) { memset(&B, 0, sizeof B); B.app = guard_app(); B.begun = n; B.first = (uint8_t)esp_reset_reason(); KEPT_SEAL(B, BEGUN_MAGIC); }
static void begun_is(uint8_t n) { B.begun = n; KEPT_SEAL(B, BEGUN_MAGIC); }
wake_t guard_begin(void)
{
    if (!KEPT_OK(B, BEGUN_MAGIC)) memset(&B, 0, sizeof B);
    if (B.begun < UINT8_MAX) B.begun++;
    if (B.begun == 1) B.first = (uint8_t)esp_reset_reason();
    KEPT_SEAL(B, BEGUN_MAGIC);                                   // nothing comes before this
    if (B.app != guard_app()) begun_anew(1);                     // what has become of another program is not this one's doing
    s_ended = B.first;
    const wake_t by = sleep_ended_by();
    const bool crash = by == WAKE_RESET && reset_by(esp_reset_reason(), false) == BOOT_CRASH;
    // Or the crashes have been counted, but the way to the rest after them is where it crashes now, two times in a row (guard_rest). A third time would be no better
    if (crash && B.begun <= GUARD_DEAD && KEPT_OK(R, MAGIC) && R.app == guard_app() && R.at & AT_REST_AGAIN) begun_is(GUARD_DEAD + 1);
    if (B.begun <= GUARD_DEAD) return WAKE_RESET;
    if (crash) {
        if (B.begun <= GUARD_DEAD + BEGUN_LOOKS) {
            if (first_start()) return by;                        // of a new copy: that may well look like a crash, see guard_early
            if (guard_version() == VERSION_TRIAL) esp_ota_mark_app_invalid_rollback_and_reboot();      // the same as there: the loader would start it again and again. Returns if there is nothing else
        }
        const bool again = B.resting;                            // this rest has been begun already, and that is where the last start has crashed
        B.resting = true;
        begun_is(GUARD_DEAD);
        sleep_blind(show_retry_s(B.tries) * 1000000ull, B.presses < BEGUN_PRESSES, again);
    }
    B.resting = false;
    B.begun = GUARD_DEAD + 1;                                    // the button, the timer, or somebody who has asked for it: this one goes on, and if it crashes the next one rests again
    if (by == WAKE_BUTTON) B.presses++;
    else if (by == WAKE_TIMER) { B.presses = 0; if (B.tries < 3) B.tries++; }
    KEPT_SEAL(B, BEGUN_MAGIC);
    s_blind = by != WAKE_RESET;
    return by;
}
// Not as long as the copy is on trial. If the loader could neither write down that it has failed nor start anything else, it would bring it again and again, and guard_early would take it for a new one each time
void guard_through(void) { if (!s_pending && B.begun) begun_is(0); }
// A row is over: the next one begins with the shortest pause again
static void begun_over(void) { if (B.tries || B.presses) { B.tries = B.presses = 0; KEPT_SEAL(B, BEGUN_MAGIC); } }

void guard_early(void)
{
    // The proof that a start has come to its proper end is the end of that sleep, and it stays until it has been taken down here: whatever has become of the starts in between
    const bool valid = KEPT_OK(R, MAGIC), mine = valid && R.app == guard_app(), proven = guard_proven(sleep_proven(), false, 0, false), press = sleep_wake_reason() == WAKE_BUTTON;
    s_why = reason(mine && R.at & AT_DRAWING);
    if (valid && !mine && s_why != BOOT_POWER_ON) s_why = BOOT_NORMAL;
    s_ram = proven ? 0 : mine ? (int)R.count : -1;
    s_count = guard_decide(s_ram > 0 ? (uint8_t)s_ram : 0, press ? BOOT_NORMAL : s_why).count;       // a press lowers it as well, but not before main.c knows that it may do something (guard_try)
    // The crash before the rest of guard_begin was one of a start that had come past guard_through: the first of that row. Nobody has counted it, and the wake-up says nothing of it
    const guard_reason_t before = s_blind ? reset_by(s_ended, mine && R.at & AT_DRAWING) : BOOT_NORMAL;
    if (before == BOOT_CRASH || before == BOOT_DRAWING) s_count = guard_decide(s_count, before).count;
    s_leave = s_count >= GUARD_LIMIT && mine && R.at & AT_SETTINGS;
    s_rested = !mine || (s_why == BOOT_CRASH && R.at & AT_REST);
    s_early = true;
    s_stored = false;
    keep(0);
    if (proven) begun_over();
    sleep_proof_taken();
    // A new copy has not crashed yet. What this memory or the settings know was the one before, also if that was the same program: a repair comes after a row of crashes. Nor is the way in which it has been started a crash:
    // the installer ends its visit in the chip's loader with the watchdog if the lines of the cable do not do it
    if (first_start()) {
        s_ram = s_count = 0;
        s_leave = s_rested = false;
        if (s_why == BOOT_NORMAL || s_why == BOOT_POWER_ON) begun_over();        // (if the loader can neither write down that this copy has failed nor start another one it brings it like that each time, and the pauses have to go on)
        if (s_why != BOOT_POWER_ON) s_why = BOOT_NORMAL;
        keep(0);
    }
    // It has one try: after a crash the loader starts the one before. It does not if the record of the trial is torn, see below. Then it is done here
    else if (mine && (s_why == BOOT_CRASH || s_why == BOOT_DRAWING) && guard_version() == VERSION_TRIAL) esp_ota_mark_app_invalid_rollback_and_reboot();      // returns if there is none
}

void guard_try(bool button)
{
    if (button) s_count = guard_decide(s_count, BOOT_POWER_ON).count; else s_try = true;
    s_leave = false;
    keep(R.at);
}
static bool rest_failed(void) { return s_count > GUARD_DEAD && s_rested; }
void guard_rest(void) { keep(rest_failed() ? AT_REST | AT_REST_AGAIN : AT_REST); }
bool guard_rest_fails(void) { return rest_failed() || !guard_remembers(); }

bool guard_settings(void)
{
    if (!s_leave) keep(AT_SETTINGS);
    return !s_leave;
}

static void saved_at(uint64_t us, bool lost) { memset(&S, 0, sizeof S); S.us = us; S.lost = lost; KEPT_SEAL(S, SAVED_MAGIC); }
static void store_count(void)
{
    char sha[17] = "";
    esp_app_get_elf_sha256(sha, sizeof sha);
    const uint64_t now = sleep_now_us();
    if (!KEPT_OK(S, SAVED_MAGIC)) saved_at(now, true); else if (S.us > now) saved_at(now, S.lost);          // (the clock has begun anew)
    const uint8_t noted = settings_crashes(sha), n = guard_note(s_count, noted, s_ram < 0, guard_calm(now - S.us, S.lost));
    s_noted = n == noted || settings_note_crashes(sha, n);
    if (s_noted && n != noted) saved_at(now, s_ram < 0);
}
void guard_adopt(void)
{
    settings_allow(true);
    if (s_stored || !settings_loaded()) return;         // not known yet: the crashes counted so far stay, and what the storage says comes later
    char sha[17] = "";
    esp_app_get_elf_sha256(sha, sizeof sha);
    if (s_ram < 0) { s_count = guard_decide(settings_crashes(sha), s_why).count; keep(R.at); }
    s_stored = true;
    store_count();
}

bool guard_boot(void)
{
    if (!s_early) guard_early();
    s_early = false;
    // In here the settings are read for the first time. So up to the end of it a crash is their doing: see guard_settings
    if (guard_version() == VERSION_CONFIRMED) guard_adopt(); else settings_allow(false);
    keep(0);
    guard_through();
    bool safe = s_count >= GUARD_LIMIT && !s_try;
    if (s_count) ESP_LOGW("guard", "%u crash(es) in a row%s", s_count, safe ? ": SAFE MODE" : s_try ? ": one more try" : "");
    return safe;
}

static void set_count(uint8_t n)
{
    s_ram = n;                                 // also for a guard_adopt still to come
    s_why = BOOT_NORMAL;
    if (s_count == n) return;
    s_count = n;
    keep(R.at);
    if (s_stored) store_count();
}
void guard_clear(void) { set_count(0); begun_over(); }

void guard_drawing(bool on) { keep(on ? AT_DRAWING : 0); }

// The loader notes "on trial" in the record of a new version when it starts it for the first time, and this version notes "valid" when it has proved itself. If the
// power fails in the middle of either, the record may have a state that nobody ever writes, and a checksum that is right, because it covers only the number. The loader
// would start this version for ever and never go back by itself. So it is still on trial: proving itself gives it an orderly record, and a crash ends the trial. Only if
// it is the record that counts: that is the one which would be written.
static bool torn(const esp_partition_t *me, esp_ota_img_states_t st)
{
    switch (st) {
    case ESP_OTA_IMG_NEW: case ESP_OTA_IMG_PENDING_VERIFY: case ESP_OTA_IMG_VALID: case ESP_OTA_IMG_INVALID: case ESP_OTA_IMG_ABORTED: return false;
    default: return esp_ota_get_boot_partition() == me;        // also ESP_OTA_IMG_UNDEFINED, which is what an erased state looks like
    }
}

version_t guard_version(void)
{
    if (s_version == VERSION_CONFIRMED) return s_version;
    // To go back is final, and the record has no checksum over the state. So it is believed when it says the same twice in a row; it is read from the flash each time
    esp_ota_img_states_t st = 0, again = 0;
    const esp_partition_t *me = esp_ota_get_running_partition();
    bool ok = false;
    for (int i = 0; i < 5 && me && !ok && !bench_ota_fails(); i++)
        ok = esp_ota_get_state_partition(me, &st) == ESP_OK && esp_ota_get_state_partition(me, &again) == ESP_OK && st == again;
    s_pending = ok && st == ESP_OTA_IMG_PENDING_VERIFY;
    if (!ok) return s_version = VERSION_UNKNOWN;
    return s_version = st == ESP_OTA_IMG_VALID ? VERSION_CONFIRMED : st == ESP_OTA_IMG_PENDING_VERIFY || st == ESP_OTA_IMG_NEW || torn(me, st) ? VERSION_TRIAL : VERSION_UNKNOWN;
}

void guard_give_up(health_t h)
{
    if (guard_version() != VERSION_TRIAL) { ESP_LOGE("guard", "cannot find out whether this version is on trial, or it cannot work: restarting"); abort(); }
    ESP_LOGE("guard", "store %d settings %d tasks %d usb %d: going back to the previous version", h.store, h.settings, h.tasks, h.usb);
    esp_ota_mark_app_invalid_rollback_and_reboot();            // returns only if there is no previous version, or on an error:
    abort();                                                   // then the loader decides, and the crash count leads to safe mode
}

bool guard_confirm_update(health_t h, uint32_t up_ms)
{
    // Each look takes everything anew from the flash: the loader's record, the note
    const version_t v = guard_version();
    if (v == VERSION_CONFIRMED) { settings_allow(true); return true; }
    bool ok = false;
    switch (update_decide(&s_trial, v == VERSION_TRIAL && note_get() && h.store && h.settings && h.tasks && h.usb, up_ms)) {
    case UPDATE_WAIT: return false;
    case UPDATE_GO_BACK: guard_give_up(h);
    case UPDATE_PROVE: {                                       // the storage must take something and give it back
        const int64_t from = esp_timer_get_time();
        ok = settings_prove();
        if (ok) update_proven(&s_trial, up_ms + (uint32_t)((esp_timer_get_time() - from) / 1000));
        break;
    }
    case UPDATE_KEEP:
        ok = esp_ota_mark_app_valid_cancel_rollback() == ESP_OK && guard_version() == VERSION_CONFIRMED;
        if (!ok) break;
        ESP_LOGI("guard", "update confirmed");
        settings_allow(true);
        guard_through();
        return true;
    }
    if (!ok) {
        ESP_LOGE("guard", "the settings storage or the loader's record did not keep what was written");
        s_trial = (trial_t){ 0 };                              // everything once more, until the time is up
    }
    return false;
}

void guard_healthy(void) { guard_clear(); }
uint8_t guard_count(void) { return s_count; }
bool guard_remembers(void) { return s_ram >= 0 || s_noted; }
