#!/bin/bash
# SPDX-License-Identifier: MIT
# Everything that can be tested without a frame, in a few minutes: tests/all.sh
# It needs ESP-IDF, Node.js with the packages of web/, and Playwright (docs/OWNER_GUIDE.md, "Building it"). The pages have to be built: node web/build.mjs
cd "$(dirname "$0")/.." || exit 1
# Where the owner's saved frame copies lie beside the repository, the installer tests also run against the real images; everywhere else they skip (web/test/installer.test.mjs).
[ -d backups ] && export PICPAK_STOCK_IMAGES="$(ls "$PWD"/backups/*/stock_backup_1.bin 2>/dev/null | paste -sd: -)"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; pids=() names=() rc=0
go() { local n=$1; shift; "$@" > "$T/$n" 2>&1 & pids+=($!); names+=("$n"); }
go firmware  bash fw/test/run.sh
go pages     env PICPAK_JOBS=4 bash web/test/run.sh
go browser   env PICPAK_JOBS=${PICPAK_JOBS:-8} bash web/test/browser/run.sh
go build     env PICPAK_JOBS=6 bash fw/build.sh compare                  # the program in fw/prebuilt is what the sources give
go licences  python3 tools/make_notices.py check
for t in port privacy docs; do go "$t" python3 "tests/test_$t.py"; done
go nothing-private python3 tools/privacy_check.py
for i in "${!pids[@]}"; do
  if wait "${pids[i]}"; then echo "passed  ${names[i]}: $(tail -n 1 "$T/${names[i]}")"; else rc=1; echo "FAILED  ${names[i]}"; tail -n 60 "$T/${names[i]}"; fi
done
[ $rc = 0 ] && echo "ALL TESTS PASSED"; exit $rc
