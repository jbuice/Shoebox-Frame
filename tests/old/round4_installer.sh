# SPDX-License-Identifier: MIT
# Fourth review, the way onto a frame and back: web/test/review4.test.mjs, with the library of 1.3.0 in the place of today's (SRC); to be sourced by tests/on_old_code.sh.
# In each line: how the name of the test begins, and what it has to say on 1.3.0.
installer4() {
  local n words i=0 list=()
  one() { into "$T/$1.a" env SRC="$T/r3/web/src" timeout 600 node --test-name-pattern="^$2" web/test/review4.test.mjs; into "$T/$1.b" timeout 600 node --test-name-pattern="^$2" web/test/review4.test.mjs; }
  while IFS='|' read -r n words; do i=$((i + 1)); list+=("$n|$words"); job one i$i "$n"; done <<'E'
Q3 S1 R2 B3 M1 going back when a version that does not work|one bit wrong: VALID, power lost: erase at 0x1d0000: no program that works is left on the frame
Q4 M3 a frame that has not said that it holds still|restarted into its loader while it draws
Q9 R6 M5 the answer that a photo has arrived gets lost|photo 1 is reported as sent upright, and that one lies on its side
Q1 the installer says that a frame is new|its settings look exactly like settings that cannot be read
Q1 Q5 an update hands over|the new version is told nothing about them
E
  jobs_done
  for ((n = 1; n <= i; n++)); do
    # a pattern that fits no test would pass
    grep -q '^# pass 1$\|^ℹ pass 1$' "$T/i$n.b.log" || echo 1 > "$T/i$n.b.rc"
    verdict "${list[n - 1]%%|*}" "${list[n - 1]#*|}" "$(cat "$T/i$n.a.rc")" "$T/i$n.a.log" "$(cat "$T/i$n.b.rc")" "$T/i$n.b.log" "1.3.0   " "today   "
  done
}
