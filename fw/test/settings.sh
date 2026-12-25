#!/bin/bash
# SPDX-License-Identifier: MIT
# All tests of the settings, of the installer's note and of confirming a new version, several at a time; the last part of run.sh.
#   settings.sh        the short parts with the sanitizers, the long ones without; of the search through all states, of "floor" and of the random lives as much as fits into some minutes
#   settings.sh all    these as a whole. That takes hours; the search shares its work between $PLACES processes
# test_settings.c has the parts and says what each of them is about. test_review4.c: the findings of the fourth review. test_back.c: updates from the real code of 1.2.0 and 1.3.0, which is
# taken from git, on ESP-IDF's own storage library. Without either of these that part is not run.
cd "$(dirname "$0")" || exit 1
. ./limits.sh
. ./parts.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
CF="-std=gnu11 -g -Wall -Wextra -Werror -Istubs"
# With a faster checksum, which is compared with the one of the firmware whenever a program starts
sum() { limited gcc $CF "${@:2}" -Dcrc32_update=crc32_shipped -c ../main/proto_core.c -o "$1.p.o" && limited gcc $CF "${@:2}" -c fast_crc.c -o "$1.f.o"; }
build() {   # directory, gcc options: test_settings and test_review4 with the present firmware
  mkdir -p "$1" && parts "$1/fw.o" ../main "" "${@:2}" && sum "$1/sum" "${@:2}" || return 1
  for t in test_settings test_review4; do limited gcc $CF "${@:2}" $t.c "$1/fw.o" "$1"/sum.*.o -o "$1/$t" || return 1; done
}
older() {   # test_back: three versions in one program
  version v1.2.0 "$O/v12" && version cb4f887 "$O/v13" && parts "$O/v12.o" "$O/v12/fw/main" v12_ -O2 && parts "$O/v13.o" "$O/v13/fw/main" v13_ -O2 && parts "$O/v14.o" ../main "" -O2 &&
    sum "$O/back" -O2 && limited gcc $CF -O2 -c test_back.c -o "$O/back.o" && limited g++ -g "$O"/v1[234].o "$O"/back*.o "$1" -o "$O/test_back"
}
part() { "$O/$1" "${@:2}" || { echo "FAILED: ${OLD:+OLD=$OLD }${FROM:+FROM=$FROM }${MOST:+MOST=$MOST }${SEED:+SEED=$SEED }${LIVES:+LIVES=$LIVES }${1#*/} ${*:2} (${1%/*})"; return 1; }; }
job build "$O/careful" -O1 -fsanitize=address,undefined -fno-sanitize-recover=all; job build "$O/fast" -O2; jobs_done || exit 1

if [ "$1" = all ]; then
  for o in 0 1 2; do SHOW=1 OLD=$o CORES=$PLACES part fast/test_settings search || exit 1; done
  for f in {0..22}; do FROM=$f job part fast/test_settings floor; done
  for ((s = 1; s <= 40000; s += 2500)); do SEED=$s LIVES=2500 job part fast/test_settings life; done
  for ((s = 1; s <= 200000; s += 10000)); do SEED=$s LIVES=10000 job part fast/test_settings silent_lives; done
  jobs_done && echo "THE WHOLE SEARCH, ALL FRAMES, 40000 LIVES AND 200000 WITH A SILENT SECTOR: PASSED"; exit
fi
for p in blank bits streak late proof refused; do job part careful/test_review4 $p; done
for p in formats years notes values wear without loader crashes again later owner; do job part careful/test_settings $p; done
for p in silent begun table bits dead overlap trial moment; do job part fast/test_settings $p; done
for o in 0 1 2; do OLD=$o MOST=60 job part fast/test_settings search; done
for f in 1 7 12 17; do FROM=$f MOST=40 job part fast/test_settings floor; done
for s in 1 501 1001 1501; do SEED=$s LIVES=500 job part fast/test_settings life; done
for s in 1 5001 10001 15001; do SEED=$s LIVES=5000 job part fast/test_settings silent_lives; done
for s in 50283 267686; do SEED=$s LIVES=1 job part fast/test_settings silent_lives; done                 # two places with a cell between 0 and 1; a count that went on with the next trouble
SEED=119779 LIVES=1 job part fast/test_settings life                                                  # the loader's record of a trial is torn, and then it cannot be read for a while
jobs_done || exit 1
if LIB=$(bash nvs_lib.sh 2> "$O/no") && git cat-file -e cb4f887^{commit} 2>> "$O/no"; then
  older "$LIB" || exit 1
  for p in back minute; do job part test_back $p; done
  jobs_done && part test_back areas | cmp - old_settings.txt || { echo "FAILED: updates from 1.2.0 and 1.3.0"; exit 1; }
else cat "$O/no"; echo "THE UPDATES FROM 1.2.0 AND 1.3.0 WERE NOT TESTED WITH THE CODE OF THESE VERSIONS"; fi
echo "ALL TESTS OF THE SETTINGS PASSED"
