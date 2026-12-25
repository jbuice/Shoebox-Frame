#!/bin/bash
# SPDX-License-Identifier: MIT
# All tests of the settings, of the installer's note and of confirming a new version, several at a time; the last part of run.sh.
#   settings.sh        the short parts with the sanitizers, the long ones without; of the trial matrix, of "floor" and of the random lives as much as fits into some minutes
#   settings.sh all    these as a whole. That takes hours
# test_settings.c: the frame and its owner, part by part, and each part says what it is about. All of them run with a frame of 1.4 and with one that has the present format already. test_lives.c: what a flash
# can do to the log, by chance, with places of the real size and with small ones, where every place is renewed twice as often. test_model.c: the program beside the model of the rules (model/). test_review4.c
# and test_review5.c: the findings of these reviews. test_back.c: updates from the real code of 1.2.0 and 1.3.0, and what the code of
# 1.2.0, 1.3.0 and 1.4.0 makes of a frame that has the present version. test_from14.c: the same versions before a trial, after it, and there and back, with one place in trouble and a power cut at every access.
# They are taken from git, and run on ESP-IDF's own storage library. Without either of these the last two are not run.
cd "$(dirname "$0")" || exit 1
. ./limits.sh
. ./parts.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
CF="-std=gnu11 -g -Wall -Wextra -Werror -Istubs"
# With a faster checksum, which is compared with the one of the firmware whenever a program starts
sum() { limited gcc $CF "${@:2}" -Dcrc32_update=crc32_shipped -c ../main/proto_core.c -o "$1.p.o" && limited gcc $CF "${@:2}" -c fast_crc.c -o "$1.f.o"; }
build() {   # directory, tests, gcc options: these tests with the present firmware
  mkdir -p "$1" && parts "$1/fw.o" ../main "" "${@:3}" && sum "$1/sum" "${@:3}" || return 1
  for t in $2; do limited gcc $CF "${@:3}" "$t.c" "$1/fw.o" "$1"/sum.*.o -o "$1/$t" || return 1; done
}
beside() { limited gcc -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-variable -Wno-unused-function -I. "${@:2}" test_model.c ../main/three_core.c ../main/proto_core.c -o "$O/$1"; }          # test_model
older() {   # test_back, test_from14: four versions in one program
  version v1.2.0 "$O/v12" && version cb4f887 "$O/v13" && version 0b73c45 "$O/v14" && for v in 12 13 14; do parts "$O/v$v.o" "$O/v$v/fw/main" v${v}_ -O2 || return 1; done && parts "$O/now.o" ../main "" -O2 &&
    sum "$O/back" -O2 && limited gcc $CF -O2 -c test_back.c -o "$O/back.o" && limited g++ -g "$O"/v1[234].o "$O"/now.o "$O"/back*.o "$1" -o "$O/test_back" &&
    limited gcc $CF -O2 -DOLDER -c test_from14.c -o "$O/from14.o" && limited g++ -g "$O"/v1[234].o "$O"/now.o "$O"/back.[pf].o "$O/from14.o" "$1" -o "$O/test_from14"
}
part() { "$O/$1" "${@:2}" || { echo "FAILED: ${EVERY:+EVERY=$EVERY }${FROM:+FROM=$FROM }${PLACE:+PLACE=$PLACE }${STARTS:+STARTS=$STARTS }${FRAME:+FRAME=$FRAME }${MOST:+MOST=$MOST }${SEED:+SEED=$SEED }${LIVES:+LIVES=$LIVES }${TIMES:+TIMES=$TIMES }${1#*/} ${*:2} (${1%/*})"; return 1; }; }
both() { local p; for p in "${@:2}"; do job part "$1/test_settings" "$p"; job part "$1/test_settings" "$p" now; done; }                       # with a frame of 1.4, and with one that has the present format
SAN="-O1 -fsanitize=address,undefined -fno-sanitize-recover=all"
job build "$O/careful" "test_settings test_review4 test_review5 test_lives" $SAN; job build "$O/fast" "test_settings test_lives" -O2
job build "$O/small" test_lives -O2 -DTHREE_PAGES=8; job beside model; job beside model_small -DSHORT -DTHREE_PAGES=8; job beside model_careful $SAN; jobs_done || exit 1

if [ "$1" = all ]; then
  for f in {0..12}; do EVERY=13 FROM=$f both fast trial; done
  for f in {0..22}; do FRAME=$f MOST=60 job part fast/test_settings floor; done
  for p in 0 1 2; do PLACE=$p both fast blind; done; both fast undecided halted
  for ((s = 1; s <= 20000; s += 2500)); do SEED=$s LIVES=2500 both fast life; done
  for ((s = 1; s <= 100000; s += 5000)); do SEED=$s LIVES=5000 job part fast/test_lives random; SEED=$s LIVES=5000 job part small/test_lives random; done
  for ((s = 1; s <= 10000; s += 1000)); do job part model $s $((s + 1000)); job part model_small $((2400000000 + s)) $((2400000000 + s + 1000)); done
  if LIB=$(bash nvs_lib.sh); then older "$LIB" || exit 1; for s in {1..7}; do for p in trial cells kept back older; do SEED=$s TIMES=20 FRAMES=1 job part test_from14 $p; done; done; fi
  jobs_done && echo "THE WHOLE TRIAL MATRIX, ALL FRAMES, 40000 LIVES OF A FRAME AND 200000 OF THE LOG: PASSED"; exit
fi
for p in blank bits streak late proof refused; do job part careful/test_review4 $p; done
for p in saving quorum readgap lasting; do job part careful/test_review5 $p; done
both careful formats years notes values without loader crashes again listed ends
for f in 3 11; do EVERY=24 FROM=$f both careful undecided halted; done
both fast bits later owner wear table begun cost
for f in 0 5; do EVERY=8 FROM=$f both fast undecided halted; done
for p in 0 1 2; do PLACE=$p STARTS=300 both fast blind; done
for f in 0 1 2; do EVERY=3 FROM=$f both fast dead moment; done
for f in 7 31; do EVERY=61 FROM=$f both fast trial; done
for f in 1 4 7 10 12 15 17 20; do FRAME=$f MOST=6 job part fast/test_settings floor; done
for s in 1 401 801; do SEED=$s LIVES=400 both fast life; done
for s in 1 601 1201; do SEED=$s LIVES=600 job part fast/test_lives random; SEED=$s LIVES=600 job part small/test_lives random; done
for s in 1 101; do job part model $s $((s + 100)); job part model_small $((2400003200 + s)) $((2400003300 + s)); done
job part model_careful 401 440; SEED=3001 LIVES=60 job part careful/test_lives random
jobs_done || exit 1
"$O/careful/test_settings" examples | cmp - <(sed -n '/^# From here on/,$p' formats.txt) || { echo "FAILED: test_settings examples does not write the last part of formats.txt"; exit 1; }
if LIB=$(bash nvs_lib.sh 2> "$O/no") && git cat-file -e cb4f887^{commit} 2>> "$O/no"; then
  older "$LIB" || exit 1
  for p in back minute earlier; do job part test_back $p; done
  for s in 1 6; do for p in trial kept older; do SEED=$s job part test_from14 $p; done; done; job part test_from14 cells; job part test_from14 back
  jobs_done && part test_back areas | cmp - old_settings.txt || { echo "FAILED: updates from 1.2.0 and 1.3.0"; exit 1; }
else cat "$O/no"; echo "THE UPDATES FROM 1.2.0 AND 1.3.0 WERE NOT TESTED WITH THE CODE OF THESE VERSIONS"; fi
echo "ALL TESTS OF THE SETTINGS PASSED"
