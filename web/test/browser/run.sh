#!/bin/bash
# All browser tests that need no frame, several at a time: test/browser/run.sh [file...]     (PICPAK_JOBS: how many; without a file name: all; PART=2/9: every ninth of them, beginning with the second one)
# Nothing is tried twice. If something fails, what every test has said and what the page looked like stays in a folder, and its name is printed. A browser that died
# and a test that ran out of time are told apart from a page that did something wrong; the run has not passed with any of them.
cd "$(dirname "$0")/../.." || exit 1
. ../fw/test/limits.sh
known=" fake many offline "; for f in test/browser/install*.mjs test/browser/{luck,update,trouble,clicks,doubt,sides,chance}.mjs; do [ ! -e "$f" ] || known+="$(basename "$f" .mjs) "; done
for n; do [[ $known == *" $n "* ]] || { echo "FAILED: there are no tests with the name $n. There are:$known"; exit 1; }; done
K=${PART:-1/1}; OF=${K#*/} K=${K%/*} seen=0; [ $K -ge 1 ] && [ $K -le $OF ] || { echo "FAILED: there is no part $PART"; exit 1; }
alone browser 2        # a third run on this computer waits until one of the others has ended
T=$(mktemp -d "${TMPDIR:-/tmp}/picpak-browser.XXXXXX"); names=()
LIMIT=600              # seconds for one test. The longest ones wait four minutes for time that passes on the frame, and more than that when the computer has other things to do
into() { local f="$T/$1"; shift; KEEP="$f.page" timeout $LIMIT node "$@" > "$f" 2>&1; echo $? > "$f.rc"; }
go() { local n; [ $((seen++ % OF)) = $((K - 1)) ] || return 0; n=$(printf '%03d' ${#names[@]}); names+=("$n"); echo "$*" > "$T/$n.what"; job into "$n" "$@"; }
want() { [ ${#only[@]} = 0 ] || [[ " ${only[*]} " == *" $1 "* ]]; }; only=("$@")
# the long ones first, so that nothing is left to wait for at the end; every test of the other files on its own, by the names that they give themselves
want fake && go test/browser/fake.mjs; want many && for n in usual largest worker; do go test/browser/many.mjs $n; done
for f in test/browser/install*.mjs test/browser/{luck,update,trouble,clicks,doubt,sides,chance}.mjs; do
  [ -e "$f" ] && want "$(basename "$f" .mjs)" || continue
  list=$(node "$f" --list) && [ -n "$list" ] || { echo "FAILED: $f has no tests"; exit 1; }
  while read -r n; do go "$f" "$n"; done <<< "$list"
done
want offline && go test/browser/offline.mjs; jobs_done
failed=0; broken=0
for n in "${names[@]}"; do
  rc=$(cat "$T/$n.rc" 2> /dev/null); cat "$T/$n"
  case $rc in
    0) ;;
    2) broken=$((broken + 1)); echo "^^^ NOT TESTED: the browser has failed, not the page" ;;
    124) failed=$((failed + 1)); echo "^^^ OUT OF TIME ($LIMIT s): $(cat "$T/$n.what")" ;;
    '' | 13[0-9] | 14[0-9]) broken=$((broken + 1)); echo "^^^ NOT TESTED: the test itself was ended from outside (${rc:-no result}): $(cat "$T/$n.what")" ;;
    *) failed=$((failed + 1)); echo "^^^ FAILED: $(cat "$T/$n.what")" ;;
  esac
done
if [ $failed = 0 ] && [ $broken = 0 ] && [ ${#names[@]} -gt 0 ]; then rm -rf "$T"; echo "ALL BROWSER TESTS WITHOUT A FRAME PASSED (${#names[@]}${PART:+: part $PART of $seen})"; exit 0; fi
echo "$failed FAILED, $broken NOT TESTED, of ${#names[@]}. Everything they have said is kept in $T"; exit 1
