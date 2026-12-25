#!/bin/bash
# All browser tests that need no frame, each story in a browser of its own, a few at a time: web/test/browser/run.sh [fake offline install update clicks]
# When one fails, what it has said is printed, and what the page looked like stays in a folder that is named at the end.
cd "$(dirname "$0")/../.." || exit 1
. ../fw/test/limits.sh
PLACES=$((PLACES < 4 ? PLACES : 4)); T=$(mktemp -d); bad=
one() { local f="$T/$1"; shift; KEEP="$f.page" timeout 600 node "$@" > "$f" 2>&1 && rm "$f" || { echo "FAILED: ${*:1}"; tail -30 "$f"; return 1; }; }
n=0; for t in ${@:-fake offline install update clicks}; do
  f=test/browser/$t.mjs was=$n
  case $t in fake | offline) job one $((n++)) "$f" ;; *) while read -r story; do job one $((n++)) "$f" "$story"; done < <(node "$f" --list) ;; esac
  [ $n -gt $was ] || { echo "FAILED: $f has no stories"; bad=1; }
done
jobs_done || bad=1
[ $bad ] && { echo "BROWSER TESTS FAILED: $T"; exit 1; }
rm -rf "$T"; echo "BROWSER TESTS PASSED ($n)"
