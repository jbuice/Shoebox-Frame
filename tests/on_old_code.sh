#!/bin/bash
# The tests for the reviews' findings must FAIL on the code that was reviewed and pass on the present one.
# First review: commit 3c04248; second review: commit 1aba9fd, the result of fix round 1.
# usage: tests/on_old_code.sh [firmware|installer|page|firmware2|tests2|page2 ...]
cd "$(dirname "$0")/.." || exit 1
OLD=3c04248; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0
git archive $OLD fw web | tar -x -C "$T"
FIX1=1aba9fd; mkdir "$T/r1"; git archive $FIX1 fw web | tar -x -C "$T/r1"
CF="-std=gnu11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
expect() {   # what, "old" command, "new" command
  if (eval "$2") > "$T/old.log" 2>&1; then o="PASSES (should fail)"; bad=1; else o="fails: $( (grep -a '^REASON' "$T/old.log" || grep -aE 'Assertion|FAIL |Error:' "$T/old.log") | head -1 | sed 's/^REASON //; s/^.*Assertion/Assertion/' | cut -c1-170)"; fi
  if (eval "$3") > "$T/new.log" 2>&1; then n=passes; else n="FAILS: $(tail -3 "$T/new.log" | tr '\n' ' ')"; bad=1; fi
  printf '%s\n   old code %s\n   new code %s\n' "$1" "$o" "$n"
}
firmware() {
  cp fw/test/simflash.h fw/test/test_faults.c "$T/fw/test/"
  # version 1.0 had no erasing step by step: nothing to call there
  gcc $CF "-Dst_scrub_step(x)=0" "$T/fw/test/test_faults.c" "$T/fw/main/store_core.c" "$T/fw/main/proto_core.c" -o "$T/f_old" 2> /dev/null || exit 1
  gcc $CF fw/test/test_faults.c fw/main/store_core.c fw/main/proto_core.c -o "$T/f_new" || exit 1
  expect "B4 a failed read while mounting must not make photos look free" "$T/f_old mount" "$T/f_new mount"
  expect "B4 a disturbed read (wrong data, no error) while mounting" "$T/f_old disturbed" "$T/f_new disturbed"
  expect "B4 a flash error during normal work" "$T/f_old live" "$T/f_new live"
  expect "M6 deleting erases the picture" "$T/f_old erased" "$T/f_new erased"
}
installer() {
  cp -r web/test/helpers web/test/installer.test.mjs "$T/web/test/"; ln -sfn "$PWD/web/node_modules" "$T/web/node_modules"
  local names=() pids=() i=0
  while read -r name; do names+=("$name"); done < <(sed -n 's/^SHOULD_FAIL: //p' web/test/installer.test.mjs | sed 's/^ *//')
  for name in "${names[@]}"; do
    ( SRC="$T/web/src" FW="$T/fw/prebuilt" node --test-reporter=tap --test-name-pattern="$name" "$T/web/test/installer.test.mjs" > "$T/i$i.old" 2>&1; echo $? > "$T/i$i.orc" ) & pids+=($!)
    ( node --test-reporter=tap --test-name-pattern="$name" web/test/installer.test.mjs > "$T/i$i.new" 2>&1; echo $? > "$T/i$i.nrc" ) & pids+=($!); i=$((i + 1))
  done; wait "${pids[@]}"
  for ((i = 0; i < ${#names[@]}; i++)); do
    # both must really have run the test: a pattern that matches nothing would pass
    expect "${names[$i]}" "python3 -I tests/reason.py $T/i$i.old; grep -qE '^# tests [1-9]' $T/i$i.old && exit \$(cat $T/i$i.orc)" "cat $T/i$i.new; grep -qE '^# tests [1-9]' $T/i$i.new && exit \$(cat $T/i$i.nrc)"
  done
}
page() {
  local names=("B1 the save dialog fails" "B1 the browser blocks the download" "B1 a file that only looks like a copy" "B2 unplugged while the question is open" "B2 delete all, while" "B2 not an ESP32-C3" "B2 what is remembered" "B2 an unknown frame") i=0 pids=()
  git show $OLD:web/picpak.html > "$T/old.html"
  for name in "${names[@]}"; do
    while [ "$(jobs -rp | wc -l)" -ge 6 ]; do wait -n; done
    ( PAGE="$T/old.html" timeout 100 node web/test/browser/installer.mjs "$name" > "$T/p$i.old" 2>&1; echo $? > "$T/p$i.orc"; timeout 100 node web/test/browser/installer.mjs "$name" > "$T/p$i.new" 2>&1; echo $? > "$T/p$i.nrc" ) & i=$((i + 1))
  done; wait
  for ((i = 0; i < ${#names[@]}; i++)); do
    expect "${names[$i]}" "sed -n 's/^ *[0-9.]* FAIL /REASON /p; s/^FAILED [^:]*: /REASON /p' $T/p$i.old; exit \$(cat $T/p$i.orc)" "cat $T/p$i.new; exit \$(cat $T/p$i.nrc)"
  done
}
firmware2() {
  local R="$T/r1/fw" i
  cp fw/test/simflash.h fw/test/test_faults.c fw/test/test_health.c tests/old/rotation.c "$R/test/"; cp -r fw/test/stubs "$R/test/"
  { grep '^void app_show(' "$R/main/main.c"; sed -n '/^void app_step(int n)/,/^}/p; /^void app_photos_changed(void)/,/^}/p' "$R/main/main.c"; } > "$R/test/old_step.inc"
  gcc $CF "$R/test/rotation.c" "$R/main/store_core.c" "$R/main/proto_core.c" -o "$T/r_old" 2> "$T/cc.log" && gcc $CF "$R/test/test_faults.c" "$R/main/store_core.c" "$R/main/proto_core.c" -o "$T/f1" 2>> "$T/cc.log" \
    && gcc $CF -DFIX1 -I"$R/test/stubs" "$R/test/test_health.c" -o "$T/h1" 2>> "$T/cc.log" || { cat "$T/cc.log"; exit 1; }
  gcc $CF fw/test/test_round.c fw/main/show_core.c fw/main/store_core.c fw/main/proto_core.c -o "$T/r_new" && gcc $CF fw/test/test_faults.c fw/main/store_core.c fw/main/proto_core.c -o "$T/f_new" \
    && gcc $CF -Ifw/test/stubs fw/test/test_health.c -o "$T/h_new" || exit 1
  expect "R0 A3 shuffled: every photo before any again" "$T/r_old a" "$T/r_new probes"
  expect "R0 A3 two quick presses, then next" "$T/r_old b" "$T/r_new probes"
  expect "R0 A3 a photo chosen by hand, then next" "$T/r_old c" "$T/r_new probes"
  expect "R0 A3 a new order starts from its beginning" "$T/r_old d" "$T/r_new probes"
  expect "R3 what cannot be read is never taken for free, also when it cannot be read for long" "$T/f1 lasting" "$T/f_new lasting"
  expect "R4 a deleted photo's second copy" "$T/f1 copies" "$T/f_new copies"
  expect "R4 power cut while the last sector of a deleted photo is erased" "$T/f1 half" "$T/f_new half"
  expect "R4 the number of a deleted photo is not given to another one" "$T/f1 ids" "$T/f_new ids"
  expect "R5 no confirmation with unread settings or an unknown state" "$T/h1 review" "$T/h_new review"
}
tests2() {
  local R="$T/r1/web" i=0 n file pids=(); cp -r web/test/helpers web/test/*.test.mjs web/test/fixtures "$R/test/"; ln -sfn "$PWD/web/node_modules" "$R/node_modules"
  local names=("installer|R2 records that leave a doubt" "installer|B3 R2 no update while" "installer|R1 the saved copy must be the same" "installer|R1 the pristine original is accepted" "installer|R1 going back never writes the loader"
    "protocol|R6 all answers lost" "protocol|R6 the position in an upload" "protocol|R6 information with a senseless field" "pictures|R7 WebP")
  for n in "${names[@]}"; do
    while [ "$(jobs -rp | wc -l)" -ge 8 ]; do wait -n; done; file=${n%%|*}.test.mjs
    ( SRC="$R/src" FW="$T/r1/fw/prebuilt" timeout 100 node --test-reporter=tap --test-name-pattern="${n#*|}" "$R/test/$file" > "$T/t$i.old" 2>&1; echo $? > "$T/t$i.orc" ) &
    ( timeout 100 node --test-reporter=tap --test-name-pattern="${n#*|}" "web/test/$file" > "$T/t$i.new" 2>&1; echo $? > "$T/t$i.nrc" ) & i=$((i + 1))
  done; wait
  for ((i = 0; i < ${#names[@]}; i++)); do
    expect "${names[$i]#*|}" "python3 -I tests/reason.py $T/t$i.old; grep -qE '^# tests [1-9]' $T/t$i.old || exit 0; exit \$(cat $T/t$i.orc)" "cat $T/t$i.new; grep -qE '^# tests [1-9]' $T/t$i.new && exit \$(cat $T/t$i.nrc)"
  done
}
page2() {
  local names=("R6 the last free place" "R7 photos dropped" "R8 after an update, another" "R8 after an update the frame runs from" "R8 after an update the frame is" "R8 after an update the check") i=0
  for n in "${names[@]}"; do
    while [ "$(jobs -rp | wc -l)" -ge 7 ]; do wait -n; done
    ( PAGE="$T/r1/web/picpak.html" timeout 110 node web/test/browser/installer.mjs "$n" > "$T/q$i.old" 2>&1; echo $? > "$T/q$i.orc" ) &
    ( timeout 110 node web/test/browser/installer.mjs "$n" > "$T/q$i.new" 2>&1; echo $? > "$T/q$i.nrc" ) & i=$((i + 1))
  done; wait
  for ((i = 0; i < ${#names[@]}; i++)); do
    expect "${names[$i]}" "sed -n 's/^ *[0-9.]* FAIL /REASON /p; s/^FAILED [^:]*: /REASON /p; s/^ *[0-9.]* notice: \(.\)/REASON it said: \1/p' $T/q$i.old | sort; exit \$(cat $T/q$i.orc)" "cat $T/q$i.new; exit \$(cat $T/q$i.nrc)"
  done
}
for part in "${@:-firmware installer page firmware2 tests2 page2}"; do for p in $part; do echo "== $p"; $p; done; done
[ $bad = 0 ] && echo "AS EXPECTED: the tests catch the old code" || echo "NOT AS EXPECTED"
exit $bad
