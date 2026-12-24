#!/bin/bash
# All browser tests that need no frame, several at a time: test/browser/run.sh     (PICPAK_JOBS: how many)
cd "$(dirname "$0")/../.." || exit 1
. ../fw/test/limits.sh
alone browser          # a second run on this computer waits until the first one has ended
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; names=()
into() { local f="$T/$1"; shift; timeout 200 node "$@" > "$f" 2>&1; echo $? > "$f.rc"; }
go() { local n; n=$(printf '%02d' ${#names[@]}); names+=("$n"); job into "$n" "$@"; }
# the long ones first, so that nothing is left to wait for at the end; every test of the other files on its own, by the names that they give themselves
go test/browser/fake.mjs; go test/browser/many.mjs usual; go test/browser/many.mjs largest
for f in jobs installer trouble clicks chance; do
  list=$(node test/browser/$f.mjs --list) && [ -n "$list" ] || { echo "FAILED: $f.mjs has no tests"; exit 1; }
  while read -r n; do go test/browser/$f.mjs "$n"; done <<< "$list"
done
go test/browser/offline.mjs; jobs_done
rc=0; for n in "${names[@]}"; do cat "$T/$n"; [ "$(cat "$T/$n.rc" 2> /dev/null)" = 0 ] || { rc=1; echo "^^^ FAILED"; }; done
[ $rc = 0 ] && echo "ALL BROWSER TESTS WITHOUT A FRAME PASSED"; exit $rc
