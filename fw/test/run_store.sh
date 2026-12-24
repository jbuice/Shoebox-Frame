#!/bin/bash
# SPDX-License-Identifier: MIT
# All tests of the photo store and of the rounds, several at a time; a part of run.sh. The programs themselves say which parts they have (simflash.h, sim_parts).
#   run_store.sh [PROGRAM ...]     test_store test_store3 test_store_review3 test_store_review4 test_round test_faults
cd "$(dirname "$0")" || exit 1
. ./limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
CF="-std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all"
part() { "$O/$1" "${@:2}" || { echo "FAILED: $*"; return 1; }; }
# With a faster checksum, which is compared with the one of the firmware whenever a program starts
into() { limited gcc $CF "${@:3}" -c "$2" -o "$O/$1.o"; }
into shipped ../main/proto_core.c -Dcrc32_update=crc32_shipped && into fast fast_crc.c && into store ../main/store_core.c && into show ../main/show_core.c || exit 1
build() { limited gcc $CF "${@:2}" "$1.c" "$O"/{shipped,fast,store,show}.o -o "$O/$1${2:+_404}"; }
every() { "$O/$1" list > "$O/$1.list" && [ -s "$O/$1.list" ] || { echo "FAILED: $1 list"; return 1; }; while read -r call; do job part $1 $call; done < "$O/$1.list"; }
lives() { local p=$1 n=$2; shift 2; for seed; do job part $p life $seed $n; done; }
ok=true
for p in ${@:-test_store test_store3 test_store_review3 test_store_review4 test_round test_faults}; do
  build $p || exit 1; every $p || ok=false
  case $p in                                     # and what needs as many places as the frame has, and the random lives
  test_store3) lives $p 8000 1 2 3 4 ;;
  test_store_review3) build $p -DSLOTS=404 && job part ${p}_404 progress || ok=false ;;
  test_round) build $p -DSLOTS=404 && job part ${p}_404 many || ok=false; lives $p 4000 1 2 3 4 5 6 7 8 108 192 ;;
  esac
done
jobs_done && $ok && echo "ALL TESTS OF THE PHOTO STORE PASSED"
