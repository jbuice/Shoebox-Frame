# SPDX-License-Identifier: MIT
# Fourth review, what surrounds the program; to be sourced by tests/on_old_code.sh: nothing of a real frame in the project, the one frame that may be opened, and tests that do not take
# any end of a program for the one that was meant.
tools4() {
  local p=$T/public; r() { env -u GIT_DIR "$@"; }
  mkdir "$p" && git archive $R3 | tar -x -C "$p" && r git init -q "$p" && r git -C "$p" add -A -f || { bad=1; return; }
  into "$T/new" r python3 tools/privacy_check.py
  into "$T/old" r python3 tools/privacy_check.py "$p"
  for w in "docs/evidence/.*: the address of a (device|frame)" "docs/jt_photo_.*: a picture that nobody has put on the list"; do
    verdict "nothing of a real frame in the project: $w" "$w" "$(cat "$T/old.rc")" "$T/old.log" "$(cat "$T/new.rc")" "$T/new.log" "1.3.0   " "today   "; done
  into "$T/old" env TOOLS="$T/r3/tools" python3 tests/test_port.py named; into "$T/new" python3 tests/test_port.py named
  verdict "which frame may be opened stands in one file that is never in git" "AssertionError: another frame than the one in test-frame.local" "$(cat "$T/old.rc")" "$T/old.log" "$(cat "$T/new.rc")" "$T/new.log" "1.3.0   " "today   "
  sed -n '/^expect() {/,/^}/p' "$T/r3/tests/on_old_code.sh" > "$T/expect"; into "$T/old" bash tests/test_judge.sh "$T/expect"; into "$T/new" bash tests/test_judge.sh
  verdict "a test that crashes or takes too long shows nothing" "REASON a crash was taken for the finding" "$(cat "$T/old.rc")" "$T/old.log" "$(cat "$T/new.rc")" "$T/new.log" "1.3.0   " "today   "
}
