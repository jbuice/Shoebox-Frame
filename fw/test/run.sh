#!/bin/bash
# Host tests: the hardware-independent parts of the firmware, with address and undefined-behaviour checks; the scripts for the real frame; and, if ESP-IDF is here, the
# whole firmware on the simulated board (board/). tests/all.sh runs this and everything else that needs no frame.
#   run.sh [PART...]     parts (everything that is short, all stories on the board, the first random lives), store (run_store.sh), settings (settings.sh), trouble (trouble.sh), versions (board/versions.sh); all of them if nothing is
#   said. --list: their names
cd "$(dirname "$0")" || exit 1
KNOWN="parts store settings trouble versions"; [ "$1" != --list ] || { printf '%s\n' $KNOWN; exit; }
for p; do [[ " $KNOWN " == *" $p "* ]] || { echo "there is no part $p. There are: $KNOWN"; exit 1; }; done; todo=" ${*:-$KNOWN} "
. ./limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
run() { local out=$1; shift; limited gcc $CF "$@" -o "$out" && "$out"; }     # compile, then run. The programs themselves have the sanitizer's limits
CF="-std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all"
if [[ $todo == *" parts "* ]]; then
job run $O/proto test_proto.c ../main/proto_core.c
job run $O/rules test_rules.c
job run $O/ones test_ones.c ../main/proto_core.c
job run $O/awake test_awake.c ../main/show_core.c ../main/store_core.c ../main/proto_core.c
job run $O/sched test_schedule.c
job run $O/clock test_clock.c
job python3 -I test_radio_check.py
job python3 ../../tests/test_device.py          # the scripts for the real frame, with a frame in memory
# The whole firmware on the simulated board: all stories (what goes wrong; what docs/DESIGN.md promises; waking up and crashes; the known limits with a number in them), the first random lives (tests/lives.sh has ten times as many), and those that have
# gone wrong once
stories() { STORY=$1.c bash board/build.sh $O/$1 && $O/$1; }
lives() {
  pids=(); STORY=test_chance.c bash board/build.sh $O/chance || return 1
  for i in 0 1 2 3; do job $O/chance $((i * 6 + 1)) $((i * 6 + 6)); done
  job $O/chance famous
  jobs_done
}
bash nvs_lib.sh > $O/nvs 2>&1; nvs=$?
case $nvs in 0) job stories test_board; job stories test_promises; job stories test_wake; job stories test_limits; job lives ;; 2) ;; *) cat $O/nvs; exit 1 ;; esac
jobs_done || exit 1
fi
[[ $todo != *" store "* ]] || bash run_store.sh || exit 1
[[ $todo != *" settings "* ]] || bash settings.sh || exit 1
[[ $todo != *" trouble "* ]] || bash trouble.sh || exit 1
[[ $todo != *" versions "* ]] || bash board/versions.sh || { [ $? = 2 ] && missing=1 || exit 1; }          # 2: something that it needs is not here, and it has said what
[ "$todo" = " $KNOWN " ] && all="ALL HOST TESTS" || all="THESE HOST TESTS (${todo// /})"
[ ${nvs:-0} = 0 ] && [ -z "$missing" ] && echo "$all PASSED" && exit
[ ${nvs:-0} = 0 ] || { cat $O/nvs; echo "THE WHOLE FIRMWARE WAS NOT TESTED"; }
[ -z "$missing" ] || echo "THE CHANGE FROM VERSION 1.4.0 TO THIS ONE AND BACK WAS NOT TESTED"
echo "All other host tests passed"; exit 2
