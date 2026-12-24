#!/bin/bash
# SPDX-License-Identifier: MIT
# The tests for the reviews' findings must FAIL on the code that was reviewed, for the reason of the finding, and pass on the code that answers it.
#   tests/on_old_code.sh [PART ...]     --list: the names of all parts
#
# Fourth review (version 1.3.0, cb4f887): the tests of today, on 1.3.0 and on the code of today. The parts are the functions in tests/old/round4_*.sh.
# The first three reviews (3c04248; 1aba9fd, version 1.1.0; 4a006b4, version 1.2.0): some of the code that their tests need is not in the project any more. So they run as version 1.3.0
# has them, on the code of that time and on 1.3.0, which answered them; today's code has to pass today's form of these tests in fw/test, web/test and tests. What each of them has to say on
# the old code is in tests/old/earlier.txt. The script of 1.3.0 also took a crash or a time limit for "fails"; tests/old/judge.sh does not.
cd "$(dirname "$0")/.." || exit 1
R3=cb4f887; EARLIER=$(sed -n 's/^== //p' tests/old/earlier.txt); ROUND4=$(sed -n 's/^\([a-z0-9]*4\)() {.*/\1/p' tests/old/round4_*.sh 2> /dev/null)
[ "$1" = --list ] && { printf '%s\n' $EARLIER $ROUND4; exit; }
git cat-file -e "$R3^{commit}" 2> /dev/null || { echo "This copy of the project has no history, so the old versions are not here. NOT RUN"; exit 2; }
. fw/test/limits.sh
HERE=$PWD; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0; export GIT_DIR=$(git rev-parse --absolute-git-dir)
. tests/old/judge.sh
into() { local f=$1; shift; "$@" > "$f.log" 2>&1; echo $? > "$f.rc"; }     # output and result of a command in files
r3() { [ -d "$T/r3" ] || { mkdir "$T/r3" && git archive $R3 | tar -x -C "$T/r3" && ln -s "$HERE/web/node_modules" "$T/r3/web/node_modules" && ln -s "$HERE/fw/build-host" "$T/r3/fw/build-host"; } || exit 1; }

earlier() {   # part: the script of 1.3.0 as it was, but with the judge from here, and three times as long for each test: on a busy computer 100 seconds were not always enough
  r3; mkdir -p fw/build-host; [ -e "$T/r3/tests/judged" ] || { grep -q '^expect() {' "$T/r3/tests/on_old_code.sh" && sed -i -e '/^expect() {/,/^}/c\. "$JUDGE"' -e 's/ timeout 100 / timeout 300 /g; s/ timeout 110 / timeout 330 /g' "$T/r3/tests/on_old_code.sh" && touch "$T/r3/tests/judged"; } || exit 1
  sed -n "/^== $1\$/,/^== /{/^==/!p}" tests/old/earlier.txt > "$T/words"; : > "$T/judged"
  (cd "$T/r3" && WORDS="$T/words" JUDGE="$HERE/tests/old/judge.sh" JUDGED="$T/judged" NEW_IS="1.3.0   " bash tests/on_old_code.sh "$1") || bad=1
  # each finding of the table has to have been judged, and none that is not in it
  diff <(sed 's/ | .*//' "$T/words" | sort) <(sed 's/^[a-z]* //' "$T/judged" | sort) || { echo "these findings of the table were not judged, or are not in it"; bad=1; }
  echo "$1: $(grep -c '^ok ' "$T/judged") of $(grep -c . "$T/words") findings shown, $(grep -c '^skipped ' "$T/judged") not counted"
}
for f in tests/old/round4_*.sh; do [ -f "$f" ] && . "$f"; done
for part in "${@:-$EARLIER $ROUND4}"; do for p in $part; do
  if grep -qx "== $p" tests/old/earlier.txt; then earlier "$p"; elif grep -qx "$p" <<< "$ROUND4"; then echo "== $p"; r3; $p; else echo "no such part: $p"; bad=1; fi; done; done
[ $bad = 0 ] && echo "AS EXPECTED: the tests catch the old code, each for its reason" || echo "NOT AS EXPECTED"
exit $bad
