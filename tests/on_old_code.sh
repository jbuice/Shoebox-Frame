#!/bin/bash
# SPDX-License-Identifier: MIT
# The tests for the reviews' findings must FAIL on the code that was reviewed, for the reason of the finding, and pass on the code that answers it.
#   tests/on_old_code.sh [PART ...]     --list: the names of all parts
#
# Fifth review (version 1.4.0, 0b73c45): the tests of today, on 1.4.0 and on the code of today. The parts are the functions in tests/old/round5_*.sh; `every5` looks whether each finding has a test in them.
# The reviews before (first 3c04248; second 1aba9fd, version 1.1.0; third 4a006b4, version 1.2.0; fourth cb4f887, version 1.3.0): some of the code that their tests need is not in the project any more, or keeps its data
# in another format. So they run as the version has them that answered them, on the code of that time and on that version: those of the fourth review as 1.4.0 has them (its tests/old/round4_*.sh), the earlier ones as
# 1.3.0 has them. What each of these has to say on the old code is in tests/old/earlier.txt. The script of 1.3.0 also took a crash or a time limit for "fails"; tests/old/judge.sh does not, and it judges all of them.
# Today's code has to pass today's form of all these tests in fw/test, web/test and tests.
cd "$(dirname "$0")/.." || exit 1
R3=cb4f887; R4=0b73c45; EARLIER=$(sed -n 's/^== //p' tests/old/earlier.txt); ROUND4="board4 installer4 page4 settings4 store4 tools4"; ROUND5="$(sed -n 's/^\([a-z0-9]*5\)() {.*/\1/p' tests/old/round5_*.sh) every5"
[ "$1" = --list ] && { printf '%s\n' $EARLIER $ROUND4 $ROUND5; exit; }
for r in $R3 $R4; do git cat-file -e "$r^{commit}" 2> /dev/null || { echo "This copy of the project has no history, so the old versions are not here. NOT RUN"; exit 2; }; done
. fw/test/limits.sh
HERE=$PWD; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0; missing=; export GIT_DIR=$(git rev-parse --absolute-git-dir)
. tests/old/judge.sh
into() { local f=$1; shift; ("$@") > "$f.log" 2>&1; echo $? > "$f.rc"; }     # output and result of a command in files
old() { [ -d "$T/$1" ] || { mkdir "$T/$1" && git archive "$2" | tar -x -C "$T/$1" && mkdir -p fw/build-host && ln -s "$HERE/web/node_modules" "$T/$1/web/node_modules" && ln -s "$HERE/fw/build-host" "$T/$1/fw/build-host"; } || exit 1; }
r3() { old r3 $R3; }; r4() { old r4 $R4; }
w4() { [ -d "$T/w4" ] || { old w4 $R4 && rm -r "$T/w4/web/test" && cp -r web/test "$T/w4/web/test" && cp docs/DESIGN.md "$T/w4/docs/"; } || exit 1; }     # 1.4.0 with the tests that web/test has today, for those that cannot be told where another library or page is; and with the document in which they read what is allowed

earlier() {   # part: the script of 1.3.0 as it was, but with the judge from here, and three times as long for each test: on a busy computer 100 seconds were not always enough. And one of its tests looked for the
              # clock of the frame only once, right after the click, and once 0.3 s after the plug: it may take up to 10 seconds
  r3; [ -e "$T/r3/tests/judged" ] || { grep -q '^expect() {' "$T/r3/tests/on_old_code.sh" && sed -i -e '/^expect() {/,/^}/c\. "$JUDGE"' -e 's/ timeout 100 / timeout 300 /g; s/ timeout 110 / timeout 330 /g' "$T/r3/tests/on_old_code.sh" &&
    sed -i -e "s/check(a\.app\.changes > 0, 'after a click/for (let i = 0; i < 100 \&\& !a.app.changes; i++) await t.page.waitForTimeout(100); &/" -e "s/await t\.page\.waitForTimeout(300); \(check(a\.app\.changes > n, \)/for (let i = 0; i < 100 \&\& a.app.changes <= n; i++) await t.page.waitForTimeout(100); \1/" "$T/r3/web/test/browser/installer.mjs" &&
    [ "$(grep -c 'i < 100 && !\?a.app.changes' "$T/r3/web/test/browser/installer.mjs")" = 1 ] && touch "$T/r3/tests/judged"; } || exit 1
  sed -n "/^== $1\$/,/^== /{/^==/!p}" tests/old/earlier.txt > "$T/words"; : > "$T/judged"
  (cd "$T/r3" && WORDS="$T/words" JUDGE="$HERE/tests/old/judge.sh" JUDGED="$T/judged" NEW_IS="1.3.0   " bash tests/on_old_code.sh "$1") || bad=1
  # each finding of the table has to have been judged, and none that is not in it
  diff <(sed 's/ | .*//' "$T/words" | sort) <(sed 's/^[a-z]* //' "$T/judged" | sort) || { echo "these findings of the table were not judged, or are not in it"; bad=1; }
  ! grep -q '^missing ' "$T/judged" || missing=1
  echo "$1: $(grep -c '^ok ' "$T/judged") of $(grep -c . "$T/words") findings shown, $(grep -c '^skipped ' "$T/judged") not counted, $(grep -c '^missing ' "$T/judged") not run"
}
fourth() {    # part: the script of 1.4.0 as it was, with the judge from here. Its "today" is 1.4.0. One of its tests asks git what belongs to the project, so that copy is a repository of its own, without our two links
  r4; [ -d "$T/r4/.git" ] || { cp tests/old/judge.sh "$T/r4/tests/old/" && sed -i 's/"today   "/"1.4.0   "/g; s/^  echo "-- this version"/  echo "-- 1.4.0"/' "$T"/r4/tests/old/round4_*.sh && env -u GIT_DIR git init -q "$T/r4" &&
    printf '/web/node_modules\n/fw/build-host\n' >> "$T/r4/.git/info/exclude" && env -u GIT_DIR git -C "$T/r4" add -A; } || exit 1
  (cd "$T/r4" && bash tests/on_old_code.sh "$1") > "$T/said" 2>&1 || bad=1; cat "$T/said"; ! grep -q '^   NOT RUN: ' "$T/said" || missing=1
}
# For tests/old/round5_*.sh. judged5 HOW: reads a table, in each line FINDING|TEST|WORDS, runs every test on 1.4.0 and on today's code, and judges it. HOW then|now TEST: runs one of them, on 1.4.0 or on this version
judged5() {
  local how=$1 q n words i=0 k list=()
  twice() { into "$T/$how$1.a" "$how" then "$2"; into "$T/$how$1.b" "$how" now "$2"; }
  while IFS='|' read -r q n words; do i=$((i + 1)); list+=("$q $n|$words"); job twice $i "$n"; done; jobs_done
  [ $i -gt 0 ] || { echo "there is no test in this table"; bad=1; }
  for ((k = 1; k <= i; k++)); do verdict "${list[k - 1]%%|*}" "${list[k - 1]#*|}" "$(cat "$T/$how$k.a.rc")" "$T/$how$k.a.log" "$(cat "$T/$how$k.b.rc")" "$T/$how$k.b.log" "1.4.0   " "today   "; done
}
ready() { local p; for p; do [ "$(cat "$T/$p.rc")" = 0 ] || { cat "$T/$p.log"; bad=1; return 1; }; done; }          # what was built with into()
every5() { local f; for f in 1 2 3 4 5 6 7 8; do if grep -qE "^F$f\|" tests/old/round5_*.sh; then echo "F$f: $(grep -hE "^F$f\|" tests/old/round5_*.sh | wc -l) tests that fail on 1.4.0"; else echo "F$f: no test in tests/old/round5_*.sh"; bad=1; fi; done; }

for f in tests/old/round5_*.sh; do . "$f"; done
board_here() { local rc; bash fw/test/nvs_lib.sh > /dev/null; rc=$?; [ $rc = 0 ] && return; echo "   $1 needs them"; [ $rc = 2 ] && missing=1 || bad=1; return 1; }     # the sources of ESP-IDF, for the simulated board and the settings of 1.3.0
for part in "${@:-$EARLIER $ROUND4 $ROUND5}"; do for p in $part; do
  case $p in settings3 | board3 | settings4 | board4 | board5) board_here "$p" || continue ;; esac
  if grep -qx "== $p" tests/old/earlier.txt; then earlier "$p"; elif [[ " $ROUND4 " == *" $p "* ]]; then fourth "$p"; elif [[ " $(echo $ROUND5) " == *" $p "* ]]; then echo "== $p"; r4; $p; else echo "no such part: $p"; bad=1; fi; done; done
[ $bad = 0 ] || { echo "NOT AS EXPECTED"; exit 1; }
[ -z "$missing" ] || { echo "Some of them were NOT RUN, see above. All others are as expected"; exit 2; }
echo "AS EXPECTED: the tests catch the old code, each for its reason"
