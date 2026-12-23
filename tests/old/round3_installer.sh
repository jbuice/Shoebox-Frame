# SPDX-License-Identifier: MIT
# Third review, S1 and S6: installing, updating, going back. Read by tests/on_old_code.sh: `on_old_code.sh installer3`. $T/r2 is version 1.2.0.
installer3() {
  local R="$T/r2/web" i=0 n; cp -r web/test/helpers web/test/installer.test.mjs "$R/test/"; ln -sfn "$PWD/web/node_modules" "$R/node_modules"
  local names=(
    # the reviewer's own cases: restore with state 1, 5, 0xffffffff and without records; update with the same half twice, a tie, the last number
    "S1 the review's cases, the trial has not ended" "S1 the review's cases, state 5" "S1 the review's cases, state all ones" "S1 the review's cases, both records missing"
    "S1 the review's cases, the same half named twice" "S1 the review's cases, equal numbers" "S1 the review's cases, numbers used up"
    # the same in general: all pairs of records, with whole programs and with some that were cut off; every kind of cut in every job
    "S1 update, first record VALID and any" "S1 update, programs cut off, first record VALID and any" "S1 going back after an update, first record 5 and any"
    "S1 going back after an installation, first record PENDING and any" "S1 going back, begun before, first record blank and any" "S1 first installation, begun before, first record VALID and any"
    "S1 the power fails at any moment of a first installation" "S1 the power fails at any moment of an update" "S1 S6 lives 10 to 19"
    # the rest of a note, and the original software has changed its own data since
    "S6 the rest of a note, cut before, while and after" "S6 the rest of a note, cut while going back")
  for n in "${names[@]}"; do
    job into "$T/s$i.old" env SRC="$R/src" FW="$T/r2/fw/prebuilt" timeout 100 node --test-reporter=tap --test-name-pattern="$n" "$R/test/installer.test.mjs"
    job into "$T/s$i.new" timeout 100 node --test-reporter=tap --test-name-pattern="$n" web/test/installer.test.mjs; i=$((i + 1))
  done; jobs_done
  for ((i = 0; i < ${#names[@]}; i++)); do
    expect "${names[$i]}" "python3 -I tests/reason.py $T/s$i.old.log; grep -qE '^# tests [1-9]' $T/s$i.old.log || exit 0; exit \$(cat $T/s$i.old.rc)" "cat $T/s$i.new.log; grep -qE '^# tests [1-9]' $T/s$i.new.log && exit \$(cat $T/s$i.new.rc)"
  done
}
