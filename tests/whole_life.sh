#!/bin/bash
# SPDX-License-Identifier: MIT
# One flash image goes through everything, with the real parts: installation, trial, first list, photos, update, going back; and lives by chance, with cuts at random places (whole_life.mjs says how).
#   tests/whole_life.sh [FROM-TO]     which lives by chance, 1-30 if nothing is said
# Needs the sources of ESP-IDF, like fw/build.sh. The lives that begin with version 1.3.0 need the history of the project. No frame.
cd "$(dirname "$0")/.." || exit 1
. fw/test/limits.sh; bash fw/test/nvs_lib.sh > /dev/null || exit; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; from=${1:-1-30}; to=${from#*-}; from=${from%-*}; bad=0; R3=cb4f887
board() { STORY=serve.c bash fw/test/board/build.sh "$@" "-DBOARD_LOADER=\"loader.h\"" > "$1.log" 2>&1 || { cat "$1.log"; exit 1; }; }
export VERSION=$(cat fw/version.txt) NEW_BOARD="$T/board" APP="$PWD/fw/prebuilt/picpak_family.bin"; board "$NEW_BOARD" ../../main; lives=(plain damage)
if git cat-file -e "$R3^{commit}" 2> /dev/null; then
  mkdir "$T/r3" && git archive $R3 fw/main fw/version.txt fw/prebuilt web/src | tar -x -C "$T/r3" && ln -s "$PWD/web/node_modules" "$T/r3/web/node_modules" || exit 1
  export OLD_BOARD="$T/board13" OLD_APP="$T/r3/fw/prebuilt/picpak_family.bin" OLD_SRC="$T/r3/web/src"; board "$OLD_BOARD" "$T/r3/fw/main"; lives+=(old)
else echo "This copy of the project has no history: the lives that begin with version 1.3.0 are NOT RUN"; fi
for ((s = from; s <= to; s += 5)); do lives+=("$s-$((s + 4 < to ? s + 4 : to))"); done
for l in "${lives[@]}"; do job limited timeout 1500 node tests/whole_life.mjs "$l" > "$T/$l.txt" 2>&1; done; jobs_done
for l in "${lives[@]}"; do echo "== $l"; grep -v '^TRACE' "$T/$l.txt"; [ "$(tail -n 1 "$T/$l.txt")" = OK ] || { bad=1; echo "FAILED: $l"; }; done
# what the lives by chance have reached, all together
echo "== together"; for l in "${lives[@]}"; do [[ $l == *-* ]] && grep -E '^  [^:]+(: [a-z]+)?: [0-9]+$' "$T/$l.txt"; done | awk -F': ' '{ n = $NF; sub(/: [0-9]+$/, ""); sum[$0] += n } END { for (k in sum) print k ": " sum[k] }' | sort
[ $bad = 0 ] && echo "OK" || { echo "NOT OK"; exit 1; }
