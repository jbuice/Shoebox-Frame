# SPDX-License-Identifier: MIT
# Fifth review, the whole firmware on the simulated board (F7, and what F1, F5 and F8 mean for somebody who has the frame); to be sourced by tests/on_old_code.sh. The stories in fw/test/board/test_FILE.c with the firmware
# of 1.4.0 and with today's. In each line of the table: the finding, FILE: the story, and what it has to say on 1.4.0.
# own: in no review, found by ourselves in this round. "Delete all" takes longer than the watchdog allows, on the slowest flash and with one sector of the list worn out.
board5() {
  local f table; table=$(sed -n '/<<.E.$/,/^E$/p' tests/old/round5_board.sh)
  for f in $(sed -n 's/^[^|]*|\([a-z]*\): .*/\1/p' <<< "$table" | sort -u); do
    into "$T/cc14" env STORY="test_$f.c" bash fw/test/board/build.sh "$T/${f}_then" "$T/r4/fw/main"; into "$T/cc15" env STORY="test_$f.c" bash fw/test/board/build.sh "$T/${f}_now"; ready cc14 cc15 || return
  done
  board_test() { limited timeout 600 "$T/${2%%: *}_$1" ${2#*: }; }
  judged5 board_test <<'E'
F7|wake: one_failure|a press does not bring a picture
F7|wake: one_failure_due|the picture that was due does not come
F7|wake: allowance|s of the allowance
F7|wake: review|one minute later brings no picture
F7|wake: later|the frame gives up
F7|wake: recovers|gone after
F7|wake: at_once|the light flashes
F7|wake: forgets|the frame does not come back
F7|wake: one_bit|of the memory is wrong
F7|wake: finger|when that is over the first picture comes
F7|wake: visitor|at a computer: again_s
own|promises: slow_list|a new list, and the watchdog has ended the start in the middle of it
E
}
