# SPDX-License-Identifier: MIT
# Fifth review, the whole firmware on the simulated board (F7, and what F1, F5 and F8 mean for somebody who has the frame); to be sourced by tests/on_old_code.sh. The stories in fw/test/board/test_FILE.c with the firmware
# of 1.4.0 and with today's. In each line of the table: the finding, FILE: the story, and what it has to say on 1.4.0.
board5() {
  local f table; table=$(sed -n '/<<.E.$/,/^E$/p' tests/old/round5_board.sh)
  for f in $(sed -n 's/^F[0-9]|\([a-z]*\): .*/\1/p' <<< "$table" | sort -u); do
    into "$T/cc14" env STORY="test_$f.c" bash fw/test/board/build.sh "$T/${f}_then" "$T/r4/fw/main"; into "$T/cc15" env STORY="test_$f.c" bash fw/test/board/build.sh "$T/${f}_now"; ready cc14 cc15 || return
  done
  board_test() { limited timeout 600 "$T/${2%%: *}_$1" ${2#*: }; }
  judged5 board_test <<'E'
E
}
