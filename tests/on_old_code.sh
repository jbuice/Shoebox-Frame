#!/bin/bash
# The tests for the review's findings must FAIL on the code that was reviewed (commit 3c04248) and pass on the present one.
# usage: tests/on_old_code.sh [firmware|installer|page ...]
cd "$(dirname "$0")/.." || exit 1
OLD=3c04248; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0
git archive $OLD fw web | tar -x -C "$T"
CF="-std=gnu11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
expect() {   # what, "old" command, "new" command
  if (eval "$2") > "$T/old.log" 2>&1; then o="PASSES (should fail)"; bad=1; else o="fails: $( (grep -a '^REASON' "$T/old.log" || grep -aE 'Assertion|FAIL |Error:' "$T/old.log") | head -1 | sed 's/^REASON //; s/^.*Assertion/Assertion/' | cut -c1-170)"; fi
  if (eval "$3") > "$T/new.log" 2>&1; then n=passes; else n="FAILS: $(tail -3 "$T/new.log" | tr '\n' ' ')"; bad=1; fi
  printf '%s\n   old code %s\n   new code %s\n' "$1" "$o" "$n"
}
firmware() {
  cp fw/test/simflash.h fw/test/test_faults.c "$T/fw/test/"
  gcc $CF "$T/fw/test/test_faults.c" "$T/fw/main/store_core.c" "$T/fw/main/proto_core.c" -o "$T/f_old" 2> /dev/null || exit 1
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
for part in "${@:-firmware installer page}"; do for p in $part; do echo "== $p"; $p; done; done
[ $bad = 0 ] && echo "AS EXPECTED: the tests catch the old code" || echo "NOT AS EXPECTED"
exit $bad
