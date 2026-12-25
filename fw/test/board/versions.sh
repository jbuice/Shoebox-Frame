#!/bin/bash
# SPDX-License-Identifier: MIT
# From version 1.4.0 to this one, back again, and once more: what does each of them make of the memory that the other one has left? (test_versions.c). The old program is made from the history of the project.
# usage: versions.sh [COMMIT, default 0b73c45 = the last state of version 1.4.0]
cd "$(dirname "$0")" || exit 1
. ../limits.sh
bash ../nvs_lib.sh > /dev/null || exit         # the board needs the sources of ESP-IDF. If they are not here it says so, and this is NOT RUN
OLD=${1:-0b73c45}; git cat-file -e "$OLD^{commit}" 2> /dev/null || { echo "This copy of the project has no history, so the old version is not here. NOT RUN"; exit 2; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
git -C ../../.. archive "$OLD" fw/main fw/version.txt | tar -x -C "$T" || exit 1
STORY=test_versions.c bash build.sh "$T/old" "$T/fw/main" > "$T/cc.log" 2>&1 && STORY=test_versions.c bash build.sh "$T/new" ../../main -DBUILD='"fedcba9876543210"' >> "$T/cc.log" 2>&1 || { cat "$T/cc.log"; exit 1; }
chain() {   # how the old one was left, what becomes of the new one, what each of them finds in that memory
  local f=$T/frame.$1.$2.$3 s
  for s in old new back again; do
    case $s in old | back) p=$T/old ;; *) p=$T/new ;; esac
    limited "$p" "$f" $s "$1" "$2" "$3" || { echo "  FAILED: $s, $1 $2 $3"; rm -f "$f"; return 1; }
  done
  rm "$f"
}
for what in 0 1 2 3 4; do for how in 0 1 2 3; do for place in 0 1 2; do job chain $what $how $place; done; done; done
jobs_done && echo "versions: from $(cat "$T/fw/version.txt") to $(cat ../../version.txt), back, and once more: 60 ways, nothing is misread" || { echo "VERSIONS: FAILED"; exit 1; }
