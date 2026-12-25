#!/bin/bash
# SPDX-License-Identifier: MIT
# All tests of the photo store and of the rounds, several at a time; a part of run.sh. The programs themselves say which parts they have (simflash.h, sim_parts).
#   run_store.sh [PROGRAM ...]     test_store test_store3 test_store_review3 test_store_review4 test_round test_faults test_invariants
#   run_store.sh lives FROM TO     so many more of the random lives of test_invariants, PICPAK_JOBS at a time. All that fail are named, and at the end there is what happened in all of them
cd "$(dirname "$0")" || exit 1
. ./limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
CF="-std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all"
part() { (set -o pipefail; "$O/$1" "${@:2}" | tee -a "$O/said") || { echo "FAILED: $*"; return 1; }; }
# With a faster checksum, which is compared with the one of the firmware whenever a program starts
into() { limited gcc $CF '-DRTC_DATA_ATTR=__attribute__((section("rtc")))' "${@:3}" -c "$2" -o "$O/$1.o"; }       # (test_invariants takes away what the store keeps there)
into shipped ../main/proto_core.c -Dcrc32_update=crc32_shipped && into fast fast_crc.c && into store ../main/store_core.c && into show ../main/show_core.c || exit 1
build() { limited gcc $CF "${@:2}" "$1.c" "$O"/{shipped,fast,store,show}.o -o "$O/$1${2:+_404}"; }
every() { "$O/$1" list > "$O/$1.list" && [ -s "$O/$1.list" ] || { echo "FAILED: $1 list"; return 1; }; while read -r call; do job part $1 $call; done < "$O/$1.list"; }
lives() { local p=$1 n=$2; shift 2; for seed; do job part $p life $seed $n; done; }
these() {                                        # FROM TO: if one of them fails, the ones after it have their turn as well
  local i=$1 bad=0 out=$O/lives.$1
  while [ $i -lt $2 ]; do
    "$O/test_invariants" lives $i $2 > "$out" 2>&1 && break
    bad=1; grep -a -m1 '^BROKEN' "$out" || { tail -n 5 "$out"; echo "FAILED: test_invariants lives $i $2"; return 1; }
    i=$(($(sed -n 's/^BROKEN seed \([0-9]*\).*/\1/p' "$out") + 1))
  done
  return $bad
}
if [ "$1" = lives ]; then
  build test_invariants || exit 1
  for ((i = $2; i < $3; i += 50)); do job these $i $((i + 50 < $3 ? i + 50 : $3)); done
  jobs_done; rc=$?; echo "  lives $2 to $(($3 - 1)):"
  cat "$O"/lives.* | awk '/^  /{ k = !/^  lives/; f[k] = NF; for (i = 1; i <= NF; i++) if ($i ~ /^[0-9]+$/) n[k, i] += $i; else w[k, i] = $i }
    END { for (k = 0; k < 2; k++) { printf " "; for (i = k ? 1 : 5; i <= f[k]; i++) printf " %s", (k, i) in n ? n[k, i] : w[k, i]; print "" } }'
  [ $rc = 0 ] && echo "ALL RANDOM LIVES PASSED"; exit $rc
fi
ok=true
for p in ${@:-test_store test_store3 test_store_review3 test_store_review4 test_round test_faults test_invariants}; do
  build $p || exit 1; every $p || ok=false
  case $p in                                     # and what needs as many places as the frame has, and the random lives
  test_store3) lives $p 8000 1 2 3 4 ;;
  test_store_review3) build $p -DSLOTS=404 && job part ${p}_404 progress || ok=false ;;
  test_round) build $p -DSLOTS=404 && job part ${p}_404 many || ok=false; lives $p 4000 1 2 3 4 5 6 7 8 108 192 ;;
  esac
done
jobs_done || ok=false; grep -oE '[0-9]+ power cuts' "$O/said" | awk '{ n += $1 } END { printf "%d power cuts in all these tests together\n", n }'
$ok && echo "ALL TESTS OF THE PHOTO STORE PASSED"
