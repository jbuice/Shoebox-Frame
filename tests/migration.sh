#!/bin/bash
# SPDX-License-Identifier: MIT
# An update from an older version to the present one, on the simulated board: in the middle of a round, and while many deleted photos are still to be erased. The first
# half is run by the old program, built from the history of the project, the second half by the new one on what the old one has left in flash and RTC memory.
# usage: tests/migration.sh [COMMIT, default 4a006b4 = version 1.2.0]        The story is `update` in fw/test/board/test_board.c
cd "$(dirname "$0")/.." || exit 1
. fw/test/limits.sh
OLD=${1:-4a006b4}; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
git archive "$OLD" fw/main fw/version.txt | tar -x -C "$T" || exit 1
bash fw/test/board/build.sh "$T/old" "$T/fw/main" > "$T/cc.log" 2>&1 && bash fw/test/board/build.sh "$T/new" >> "$T/cc.log" 2>&1 || { cat "$T/cc.log"; exit 1; }
export WORLD="$T/frame"; echo "== version $(cat "$T/fw/version.txt")"; "$T/old" update || exit 1
echo "== version $(cat fw/version.txt)"; "$T/new" update
