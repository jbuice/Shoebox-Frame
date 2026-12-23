# SPDX-License-Identifier: MIT
# Third review, the page: health, sending, uploads that nobody has heard of, memory, Delete all, the damaged note (S6 to S9). Part of on_old_code.sh.
# The same tests run on the page of version 1.2.0 and on the present one. The counterexamples of the reviewer's probes are among them: upload-probe.mjs (the first two
# groups), queue-race.mjs, media-probe.mjs and postcheck.mjs.
page3() {
  local R="$T/r2/web" i=0 n f; cp -r web/test/helpers web/test/*.test.mjs web/test/fixtures "$R/test/"; ln -sfn "$PWD/web/node_modules" "$R/node_modules"
  local unit=("S9 what a frame has to say follows from the version" "S9 numbers that cannot be true" "S9 within one connection" "S8 when the frame cannot say" "S8 .no such upload. proves nothing") names=() pass=("S9 the frame is changed while it is asked" "S8 the answer is heard" "S8 asking for a photo" "every version of our software")
  while read -r n; do f=; for p in "${pass[@]}"; do [[ $n == "$p"* ]] && f=1; done; [ $f ] || names+=("$n"); done < <(node web/test/browser/trouble.mjs --list)      # those are right on the old page as well
  [ ${#names[@]} -ge 18 ] || { echo "too few tests: ${#names[@]}"; bad=1; }
  for n in "${unit[@]}"; do
    job into "$T/u$i.old" env SRC="$R/src" FW="$T/r2/fw/prebuilt" timeout 100 node --test-reporter=tap --test-name-pattern="$n" "$R/test/protocol.test.mjs"
    job into "$T/u$i.new" timeout 100 node --test-reporter=tap --test-name-pattern="$n" web/test/protocol.test.mjs; i=$((i + 1))
  done; i=0
  for n in "${names[@]}"; do
    job into "$T/w$i.old" env PAGE="$R/picpak.html" timeout 110 node web/test/browser/trouble.mjs "$n"
    job into "$T/w$i.new" timeout 110 node web/test/browser/trouble.mjs "$n"; i=$((i + 1))
  done
  # Random clicks, in lives where no picture is ever added twice: a second copy on the frame is the page's own doing. By chance the old page survives one of them now and then, never all four.
  for i in 4 5 6 7; do job into "$T/c$i.old" env SEEDS=$i PAGE="$R/picpak.html" timeout 110 node web/test/browser/chance.mjs; job into "$T/c$i.new" env SEEDS=$i timeout 110 node web/test/browser/chance.mjs; done; jobs_done
  for ((i = 0; i < ${#unit[@]}; i++)); do
    expect "${unit[$i]}" "python3 -I tests/reason.py $T/u$i.old.log; grep -qE '^# tests [1-9]' $T/u$i.old.log || exit 0; exit \$(cat $T/u$i.old.rc)" "cat $T/u$i.new.log; grep -qE '^# tests [1-9]' $T/u$i.new.log && exit \$(cat $T/u$i.new.rc)"
  done
  # A test that fails on the old page has to have come to its question there: only a FAIL of its own counts, no timeout and no missing button
  for ((i = 0; i < ${#names[@]}; i++)); do
    expect "${names[$i]}" "sed -n 's/^ *[0-9.]* FAIL /REASON /p' $T/w$i.old.log; grep -qE '^ *[0-9.]+ FAIL ' $T/w$i.old.log || exit 0; exit \$(cat $T/w$i.old.rc)" "cat $T/w$i.new.log; exit \$(cat $T/w$i.new.rc)"
  done
  expect "S8 S9 random clicks, four lives" "sed -n 's/^ *[0-9.]* FAIL /REASON /p' $T/c?.old.log | grep REASON && exit 1" "cat $T/c?.new.log; [ \"\$(cat $T/c?.new.rc | tr -d '\n')\" = 0000 ]"
}
