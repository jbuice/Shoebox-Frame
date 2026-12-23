#!/bin/bash
# All browser tests that need no frame, several at a time: test/browser/run.sh
cd "$(dirname "$0")/../.." || exit 1
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
go() { local n=$1; shift; while [ "$(jobs -rp | wc -l)" -ge 7 ]; do wait -n; done; ( timeout 200 node "$@" > "$T/$n" 2>&1; echo $? > "$T/$n.rc" ) & }
# the long ones first, so that nothing is left to wait for at the end
go 32-many test/browser/many.mjs; go 30-fake test/browser/fake.mjs
i=10; for n in "whole way" "R8 after an update the check" "B1 the save" "B1 the browser" "B1 a file" "B1 cancelled" "B2 unplugged" "B2 delete all" "B2 not an" "B2 what is" "B2 an unknown" "messages" "M9 the source" "R8 after an update, another" "R8 after an update the frame runs another" "R8 after an update the frame runs from" "R8 after an update the frame is" "R6 the last" "R7 photos"; do go "$i-installer" test/browser/installer.mjs "$n"; i=$((i + 1)); done
go 31-offline test/browser/offline.mjs; wait
rc=0; for f in "$T"/*.rc; do cat "${f%.rc}"; [ "$(cat "$f")" = 0 ] || { rc=1; echo "^^^ FAILED"; }; done
[ $rc = 0 ] && echo "ALL BROWSER TESTS WITHOUT A FRAME PASSED"; exit $rc
