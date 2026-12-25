#!/bin/bash
# SPDX-License-Identifier: MIT
# One flash image goes through everything, with the real parts: installation, trial, first list, photos, update, going back; and lives by chance, with cuts at random places (whole_life.mjs says how).
#   tests/whole_life.sh [WHICH ...]     plain, damage, old13, old14 (whole_life.mjs says what they are), and FROM-TO: lives by chance. If nothing is said the four of them, and 1-30
# Needs the sources of ESP-IDF, like fw/build.sh. The lives that begin with version 1.3.0 or 1.4.0 need the history of the project. No frame.
cd "$(dirname "$0")/.." || exit 1
. fw/test/limits.sh; bash fw/test/nvs_lib.sh > /dev/null || exit; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; lives=() bad=0
for a in ${*:-plain damage old13 old14 1-30}; do
  if [[ $a =~ ^([0-9]+)-([0-9]+)$ ]]; then for ((s = BASH_REMATCH[1], to = BASH_REMATCH[2]; s <= to; s += 5)); do lives+=("$s-$((s + 4 < to ? s + 4 : to))"); done
  elif [[ " plain damage old13 old14 " == *" $a "* ]]; then lives+=("$a"); else echo "FAILED: there is no life with the name $a"; exit 1; fi
done
board() { STORY=serve.c bash fw/test/board/build.sh "$@" "-DBOARD_LOADER=\"loader.h\"" > "$1.log" 2>&1 || { cat "$1.log"; exit 1; }; }
export VERSION=$(cat fw/version.txt) NEW_BOARD="$T/board" APP="$PWD/fw/prebuilt/picpak_family.bin"; board "$NEW_BOARD" ../../main
for v in 13:cb4f887 14:0b73c45; do
  c=${v#*:} v=${v%:*} d=$T/old$v; git cat-file -e "$c^{commit}" 2> /dev/null || { echo "This copy of the project has no history: the lives that begin with version 1.3.0 or 1.4.0 are NOT RUN"; lives=("${lives[@]/old1[34]/}"); break; }
  mkdir "$d" && git archive "$c" fw/main fw/version.txt fw/prebuilt web/src | tar -x -C "$d" && ln -s "$PWD/web/node_modules" "$d/web/node_modules" || exit 1
  [ "$(cat "$d/fw/version.txt")" != "$VERSION" ] || { echo "version $VERSION is this one: no life begins with it"; lives=("${lives[@]/old$v/}"); continue; }
  board "$T/board$v" "$d/fw/main"; export "OLD${v}_BOARD=$T/board$v" "OLD${v}_APP=$d/fw/prebuilt/picpak_family.bin" "OLD${v}_SRC=$d/web/src"
done
lives=(${lives[*]}); for l in "${lives[@]}"; do job limited timeout 1500 node tests/whole_life.mjs "$l" > "$T/$l.txt" 2>&1; done; jobs_done
for l in "${lives[@]}"; do echo "== $l"; grep -v '^TRACE' "$T/$l.txt"; [ "$(tail -n 1 "$T/$l.txt")" = OK ] || { bad=1; echo "FAILED: $l"; }; done
# what the lives by chance have reached, all together
echo "== together"; for l in "${lives[@]}"; do [[ $l == *-* ]] && grep -E '^  [^:]+(: [a-z]+)?: [0-9]+$' "$T/$l.txt"; done | awk -F': ' '{ n = $NF; sub(/: [0-9]+$/, ""); sum[$0] += n } END { for (k in sum) print k ": " sum[k] }' | sort
[ $bad = 0 ] && echo "OK" || { echo "NOT OK"; exit 1; }
