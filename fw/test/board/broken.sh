#!/bin/bash
# SPDX-License-Identifier: MIT
# Does the judge of the random lives (test_chance.c) notice it when a promise is broken? Each time one line of the firmware is spoilt, in a copy, and then it has to find something in one of
# these lives, and say it with these words. Where the lives come upon it only by luck, so that any change of the timing may hide it, a story has to notice it instead (test_board.c,
# test_promises.c, test_wake.c). A line that is not there any more is a failure, too: then this file is out of date.
#   broken.sh [NAME ...]
cd "$(dirname "$0")" || exit 1
. ../limits.sh
for n; do grep -q "^spoilt $n " broken.sh || { echo "FAILED: there is no line with the name $n here"; exit 1; }; done
bash ../nvs_lib.sh > /dev/null || exit
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; ONLY=" $* "; bad=0; names=()

# WHERE: "FROM TO", the lives, one after the other until it says so. Or "PROGRAM STORY"
try() {
  local d=$1 words=$2 program=test_chance l; shift 2; [[ $1 == [0-9]* ]] || { program=$1; shift; set -- "$1" ""; }
  STORY=$program.c bash build.sh "$d/judge" "$d/fw/main" -Wno-error -w > "$d/other" 2>&1 || return
  for l in $([ -n "$2" ] && seq "$1" "$2" || echo "$1"); do
    PICPAK_JOBS=1 "$d/judge" "$l" 2>&1 | grep "^REASON" > "$d/said"
    grep -E "$words" "$d/said" > "$d/found" && { echo "$l" > "$d/where"; return; }
    cat "$d/said" >> "$d/other"
  done
}
# NAME | FILE | WHERE | what it has to say | then the line as it is, and the spoilt one
spoilt() {
  local name=$1 file=$2 where=$3 words=$4 old=$5 new=$6
  [ "$ONLY" = "  " ] || [[ $ONLY == *" $name "* ]] || return
  mkdir -p "$T/$name/fw" && cp -r ../../main ../../version.txt "$T/$name/fw/" || exit 1
  python3 -I - "$T/$name/fw/main/$file" "$old" "$new" <<'P' || { echo "FAILED: $name: this line is not in $file, or not once: $old"; bad=1; return; }
import sys
name, old, new = sys.argv[1:]; text = open(name).read()
if text.count(old) != 1: sys.exit(1)
open(name, "w").write(text.replace(old, new))
P
  names+=("$name"); job try "$T/$name" "$words" $where
}

spoilt unreadable-counts store_core.c "1 24" "came again|the next photo cannot be read|twice|first one of the next" \
  's->mark[slot] |= M_MISSED;' 's->mark[slot] |= M_MISSED; round_saw(s, slot);'
spoilt older-list store_core.c "1 48" "is in the list again|must be|has another number|the frame says that photo" \
  'if (!proves_itself(s, best)) return ST_ERR_LOST;' ''
spoilt end-forgotten main.c "test_promises just_ended" "came again before all others" \
  'if (!s_show.running && s_confirmed && store_works() && g->draw == DRAW_RUNNING && display_complete(g->no))' 'if (0)'
spoilt no-watchdog sleep.c "1 48" "awake on battery" \
  '    if (ms) wdt_hal_init(&w, WDT_RWDT, 0, false);' '    ms = 0;'
spoilt order-ignored store_core.c "1 48" "by the order that was confirmed|came again|first one of the next" \
  'memcpy(s->round, s->order, k * sizeof s->order[0]);' ''
spoilt last-one-counts store_core.c "1 48" "came again|the turn of|first one of the next" \
  'if (s->glass.draw != DRAW_IDLE) s->glass.how = HOW_ONCE;' '{ const int on = find_slot(s, s->glass.shown); if (on >= 0) round_saw(s, on); }'
spoilt loader-not-held commands.c "1 48" "held for the loader" \
  'if (app_held() && !way_out && f->type != CMD_LIST && f->type != CMD_READ) { fail(RSP_STATE, "held for the loader"); return; }' ''
spoilt settings-not-saved commands.c "1 48" "other settings than the ones that were confirmed|it takes no settings" \
  'if (memcmp(&old, &g_settings, sizeof old) && !settings_save()) { not_confirmed("not confirmed: the settings could not be saved"); return; }' 'if (memcmp(&old, &g_settings, sizeof old)) settings_save();'
spoilt deletion-not-done commands.c "test_board late" "status 0, and 4 photos in the list" \
  'st_err_t e = st_delete(&g_store, rd32(s_f->payload));' 'st_err_t e = st_delete(&g_store, rd32(s_f->payload)); e = ST_OK;'
spoilt list-number-not-told commands.c "test_promises emptied" "the photos of before are back" \
  'if (!e) store_keep_number(true);' ''
spoilt list-number-not-made-good main.c "test_promises told_once" "do not know from which number on the list counts" \
  '            store_keep_number(false);' ''
spoilt number-beside-trouble settings.c "test_promises taken_along" "saved the number by itself, and one place is in trouble" \
  'if (!asked && (tried || !due(s_late, 0) || settings_places() < 3)) return false;' 'if (!asked && (tried || !due(s_late, 0))) return false;'
spoilt number-not-taken-along settings.c "test_promises taken_along" "still do not know from which number on the list counts" \
  'if (r->list_from < s_list) r->list_from = s_list;' '(void)r;'
spoilt erase-not-fed store.c "test_promises slow_list" "the watchdog has ended the start in the middle of it" \
  '    esp_task_wdt_reset();' ''
spoilt deleted-stays show_core.c "1 48" "still on (its|the) screen" \
  'else if (g->draw != DRAW_IDLE || g->replace || !g->shown || g->shown == SHOWN_NOTICE || (st_is_photo(g->shown) && !here(w, g->shown)))' 'else if (!g->shown)'
spoilt planned-by-computer main.c "1 48" "another picture, but in" \
  'else if (P.every == PLAN_OPEN ||' 'else if ((P.every == PLAN_OPEN && host_now()) ||'
spoilt gives-up-for-good main.c "test_wake without_end" "a press, the reason is gone, and" \
  '(s_wanted || by_itself)' 'by_itself'
spoilt panel-let-out epd.c "test_promises uncounted" "again and again" \
  'if (s_dip && !K.mute) note(PANEL_LATER);' 'if (0) {}'
spoilt restart-is-no-sleep epd.c "test_promises uncounted" "again and again" \
  ' || (epd_waits() && r != ESP_RST_DEEPSLEEP && !sleep_was_last_resort())' ''
spoilt hour-forgotten sleep.c "test_promises put_in" "the panel stands by for" \
  ' || !button || epd_waits())' ' || !button)'
# Asleep or awake is written down, and a row of crashes is no end (docs/DESIGN.md, section 8)
spoilt sleep-not-told sleep.c "test_wake one_failure" "does not bring a picture" \
  '    K.asleep_ticks = rtc_time_get();' '    K.asleep_ticks = 0;'
spoilt awake-not-told sleep.c "test_wake hang" "too early or too late" \
  '    s_settled = true;' ''
spoilt one-copy kept_core.h "test_wake one_bit" "of the memory is wrong" \
  'for (int i = 0, k = newest == 0; i < 2; i++, k = !k) {' 'for (int i = 0, k = newest == 0; i < 1; i++, k = !k) {'
spoilt rests-for-ever main.c "test_wake later" "the frame gives up" \
  'P.wake_us = bench_battery() ? 0 : P.again_us;' 'P.wake_us = 0;'
spoilt try-not-counted main.c "test_wake later" "try 2 comes|it starts again and again" \
  '        row_try(&P, now);                        // counted before it begins' ''
spoilt row-goes-on main.c "test_wake recovers" "after the next row of" \
  'if (!guard_count() && guard_remembers() && P.again_us) { row_over(&P); plan_write(); }' ''
spoilt row-end-forgotten main.c "test_wake new_row" "the frame tries again after" \
  '{ row_over(&P); plan_write(); }' 'row_over(&P);'
spoilt never-again main.c "test_wake without_end" "the frame gives up" \
  '    if (P.draw_us && (!P.wake_us || P.draw_us < P.wake_us)) P.wake_us = P.draw_us;' ''
spoilt drives-each-hour main.c "test_wake without_end" "drawings in 10 days" \
  's_show.once = P.draw_us && now + WAKE_EARLY_US >= P.draw_us;' 's_show.once = P.draw_us;'
spoilt first-is-long main.c "test_wake first_steps" "in the first steps, and the next changes come" \
  '    sleep_watch(LOADER_MS); ' '    sleep_watch(AWAKE_END_MS); '
spoilt each-dog-is-ours sleep.c "test_wake clock_goes_on" "no picture at 8:00" \
  'K.limit_ms && now < YOUNG_US && now' 'K.limit_ms && now'
spoilt day-forgotten sleep.c "test_wake clock_twice" "the time of day is lost" \
  ' || (K.day_us > (int64_t)YOUNG_US && day_us() - (int64_t)rest < (int64_t)YOUNG_US)' ''
spoilt one-flash main.c "test_wake at_once" "the light flashes 1 times" \
  'input_flash(5);' 'input_flash(1);'
spoilt release-is-a-press main.c "test_wake at_once" "crashes after a press" \
  'if (by == ON_PRESS && s_wake == WAKE_RESET && input_look()) by = ON_RELEASE;' ''
spoilt reset-is-nobody main.c "test_wake plugged_in" "does not see the frame" \
  'chance = (little || s_wake == WAKE_RELEASE)' 'chance = (spent || s_wake == WAKE_RELEASE)'
spoilt unknown-is-first sleep.c "test_wake each_minute" "in light sleep for" \
  'K.lost = r != ESP_RST_POWERON;' ''
spoilt awake-while-it-draws display.c "1 48" "the processor runs for" \
  'void display_low_power(bool on) { s_low_power = on; }' 'void display_low_power(bool on) { s_low_power = false; }'
# Crashes that come before the count, and the first start of a new copy (docs/DESIGN.md, sections 4 and 8)
spoilt nobody-counts guard.c "test_wake trapped_always" "it starts again and again" \
  'sleep_blind(show_retry_s(B.tries) * 1000000ull, B.presses < BEGUN_PRESSES, again);' ''
spoilt way-not-told main.c "test_wake any_moment" "and it rests only after" \
  '    guard_rest();                                                    // from here on a crash is one on the way to rest' ''
spoilt waits-each-time sleep.c "test_wake any_moment" "it starts again and again" \
  '    if (!again) esp_rom_delay_us(5000);' '    esp_rom_delay_us(5000);'
spoilt long-pause-for-ever guard.c "test_wake any_moment" "in the row after that the frame tries again after" \
  '    if (proven) begun_over();' ''
spoilt pause-twice main.c "test_wake any_moment" "in the row after that the frame tries again after" \
  '(rested == WAKE_TIMER || row_due(&P, now))' 'row_due(&P, now)'
spoilt each-count-saved guard_core.h "test_wake chatters" "the count of the crashes is saved" \
  '    if (n > noted && (lost || n > 1)) return n;' '    return count;'
spoilt no-calm-day guard.c "test_wake reserve" "is noted afterwards" \
  'guard_calm(now - S.us, S.lost)' 'true'
spoilt noted-for-ever guard.c "test_wake reserve" "is noted after 26 h" \
  'guard_calm(now - S.us, S.lost)' 'false'
spoilt adds-up guard_core.h "test_wake now_and_then" "if the memory is lost each time" \
  '(lost ? GUARD_CALM_NEW_US : GUARD_CALM_US)' 'GUARD_CALM_US'
spoilt rest-is-awake sleep.c "test_wake trapped_account" "taken for time awake" \
  '    K.slept_us += rest;' ''
spoilt hang-forgotten sleep.c "test_wake trapped_hang" "the time of day is wrong" \
  ' r = (esp_reset_reason_t)s_blind.ended;' ''
spoilt voltage-stays-on sleep.c "test_wake trapped_worse" "high voltage is on" \
  '    epd_blind_off();' ''
spoilt no-plan-no-picture main.c "test_wake trapped_worse" "the frame does not go on" \
  ' && rested == WAKE_RESET' ''
spoilt each-contact guard.c "test_wake trapped_worse" "starts, awake for|it starts again and again" \
  'B.presses < BEGUN_PRESSES' 'true'
spoilt blamed-for-it guard.c "test_wake new_copy" "is held responsible|does not confirm itself" \
  '    if (first_start()) {' '    if (0) {'
spoilt repaired-in-vain guard.c "test_wake new_copy" "does not confirm itself" \
  'if (first_start()) return by;' ''
spoilt new-each-time guard.c "test_wake bad_copy" "it starts again and again|starts in three days" \
  'if (!s_pending && B.begun)' 'if (B.begun)'
# Not in this list: guard_remembers() (guard.c), by which a frame whose starts nobody can count sleeps once before it draws by itself. A start after a failure of the supply leaves the panel alone
# (epd_start), and since then that is a second lock behind the first one. With "return true;" in it all stories of test_board.c and test_promises.c and the lives 1 to 240 pass as well: no test shows it on its own.
# The same with the two questions for ESP_RST_WDT in sleep.c (last_resort, sleep_enter): they are a second lock behind K.lost, which knows that this memory has been gone.
jobs_done
for name in "${names[@]}"; do
  if [ -s "$T/$name/where" ]; then printf '%-20s %s: %s\n' "$name" "$(sed 's/^[0-9]/life &/' "$T/$name/where")" "$(head -1 "$T/$name/found" | sed 's/^REASON //; s/   \[.*//' | cut -c1-170)"
  else echo "FAILED: the judge does not notice $name. It says: $(head -1 "$T/$name/other" | cut -c1-170)"; bad=1; fi
done
[ $bad = 0 ] && echo "the judge notices all ${#names[@]} of them"; exit $bad
