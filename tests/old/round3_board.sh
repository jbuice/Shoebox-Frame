# SPDX-License-Identifier: MIT
# Third review, everything that needs the whole firmware: its real main loop and settings storage on the simulated board (fw/test/board). One line per story.
# Part of on_old_code.sh. The same stories run on the program of version 1.2.0 and on the present one.
board3() {
  local STORIES=("hang|S3 the panel hangs at every drawing" "crash|S3 a crash at any time after every start" "timer|S3 the timer cannot be switched on" "nowake|S3 neither the timer nor the button can be switched on"
    "defaults|S5 the settings cannot be read for half a day" "blind|S5 the settings of a used frame look erased" "unreadable|S4 A3 a photo that cannot be read for hours is not used up" "refused|S5 commands to a version that is not confirmed" "trial|S5 half a second of health before a version stays"
    "torn|S1 S5 the power failed while the record of the trial was written"
    "bit|S5 one wrong bit in the settings storage" "erase|S7 deleted photos are erased in short waking periods" "lost|S2 the newest list of photos is damaged, all copies of it"
    "worn|S7 one sector of the photo index is worn out" "ticket|S2 S9 is this photo stored already? A header that cannot be read never counts as no"
    "late|S2 S8 a deletion that did not get into the list, and one while a photo is being sent: what the frame says holds" "doubt|S8 the power fails while a photo is being stored: what the frame says about it holds"
    "impatient|A2 presses while the frame sleeps lightly" "fidget|A2 the button is pressed all the time" "sensor|A2 the motion sensor does not take the order to stop"
    "months|two months at a computer without a break" "opening|A3 the first picture of a new round fails, then photos are added") s n
  bash fw/test/board/build.sh "$T/board_old" "$T/r2/fw/main" > "$T/cc.log" 2>&1 && bash fw/test/board/build.sh "$T/board_new" >> "$T/cc.log" 2>&1 || { cat "$T/cc.log"; exit 1; }
  export PICPAK_JOBS=2
  for s in "${STORIES[@]}"; do n=${s%%|*}; job into "$T/b_$n.old" "$T/board_old" "$n"; job into "$T/b_$n.new" "$T/board_new" "$n"; done; jobs_done
  for s in "${STORIES[@]}"; do n=${s%%|*}; expect "${s#*|}" "cat $T/b_$n.old.log; exit \$(cat $T/b_$n.old.rc)" "grep -a '^REASON' $T/b_$n.new.log; exit \$(cat $T/b_$n.new.rc)"; done
}
