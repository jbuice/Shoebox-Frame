#!/bin/bash
# SPDX-License-Identifier: MIT
# An update from an older version to the present one, on the simulated board: in the middle of a round, and while many deleted photos are still to be erased. The first
# half is run by the old program, built from the history of the project, the second half by the new one on what the old one has left in flash and RTC memory.
# And the present page in a browser, while the frame still has the old program (web/test/browser/board.mjs).
# usage: tests/migration.sh [COMMIT, default 4a006b4 = version 1.2.0]        The story is `update` in fw/test/board/test_board.c
cd "$(dirname "$0")/.." || exit 1
. fw/test/limits.sh
OLD=${1:-4a006b4}; git cat-file -e "$OLD^{commit}" 2> /dev/null || { echo "This copy of the project has no history, so the old version is not here. NOT RUN"; exit 2; }
bash fw/test/nvs_lib.sh > /dev/null || exit
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
git archive "$OLD" fw/main fw/version.txt | tar -x -C "$T" || exit 1
bash fw/test/board/build.sh "$T/old" "$T/fw/main" > "$T/cc.log" 2>&1 && bash fw/test/board/build.sh "$T/new" >> "$T/cc.log" 2>&1 || { cat "$T/cc.log"; exit 1; }
# Before the update the new page has to get along with the old program: nothing complains without a reason, nothing is stored twice when the cable comes out
for part in calm cable; do job sh -c "MAIN='$T/fw/main' node web/test/browser/board.mjs $part > '$T/$part.log' 2>&1"; done
export WORLD="$T/frame"; echo "== version $(cat "$T/fw/version.txt")"; "$T/old" update || exit 1
echo "== version $(cat fw/version.txt)"; "$T/new" update; rc=$?
echo "== this page ($(sha256sum web/picpak.html | cut -c1-12)) with version $(cat "$T/fw/version.txt")"; jobs_done || rc=1; cat "$T"/calm.log "$T"/cable.log; exit $rc
