#!/bin/bash
# Host tests: the hardware-independent parts of the firmware, with address and undefined-behaviour checks; the scripts for the real frame; and, if ESP-IDF is here, the
# whole firmware on the simulated board (board/). tests/all.sh runs this and everything else that needs no frame.
cd "$(dirname "$0")" || exit 1
. ./limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
run() { local out=$1; shift; limited gcc $CF "$@" -o "$out" && "$out"; }     # compile, then run. The programs themselves have the sanitizer's limits
CF="-std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all"
# For the long tests: a faster checksum, which is compared with the one of the firmware whenever a program starts
gcc $CF -Dcrc32_update=crc32_shipped -c ../main/proto_core.c -o $O/shipped.o && gcc $CF -c fast_crc.c -o $O/fast_crc.o || exit 1
P="$O/shipped.o $O/fast_crc.o"
job run $O/store test_store.c ../main/store_core.c ../main/proto_core.c
gcc $CF test_store.c ../main/store_core.c $P -o $O/cuts || exit 1
for op in 0 1 2 3; do job $O/cuts $op; done
gcc $CF test_round.c ../main/show_core.c ../main/store_core.c $P -o $O/round || exit 1
job $O/round
for seed in 1 2 3 4 5 6 7 8 108 192; do job $O/round $seed 4000; done
gcc $CF -DSLOTS=404 test_round.c ../main/show_core.c ../main/store_core.c $P -o $O/round404 || exit 1
job $O/round404 many
gcc $CF test_store3.c ../main/store_core.c $P -o $O/store3 || exit 1
for part in cuts weak; do for from in 0 7 14 21 28 35 42; do job $O/store3 $part $from $((from < 42 ? from + 7 : 999)); done; done       # (steps of its plan)
for i in 1 2 3; do job $O/store3 old $i; done
for part in damage none missing over worn short doubt begun firm moment refuse asked visible dead drift aged late proof left; do job $O/store3 $part; done
for seed in 1 2 3 4; do job $O/store3 life $seed 8000; done
job run $O/faults test_faults.c ../main/store_core.c $P
job run $O/proto test_proto.c ../main/proto_core.c
job run $O/rules test_rules.c
job run $O/awake test_awake.c ../main/show_core.c ../main/store_core.c $P
job run $O/sched test_schedule.c
job run $O/clock test_clock.c
job python3 -I test_radio_check.py
job python3 ../../tests/test_device.py          # the scripts for the real frame, with a frame in memory
job python3 ../../tests/test_port.py            # its port: one program at a time, and only the right device
# All stories, and the first random lives (board-chance.txt has ten times as many)
board() { bash board/build.sh $O/board && $O/board; }
lives() { pids=(); STORY=test_chance.c bash board/build.sh $O/chance && for i in 0 1 2 3; do job $O/chance $((i * 6 + 1)) $((i * 6 + 6)); done && jobs_done; }
if bash nvs_lib.sh > $O/nvs 2>&1; then job board; job lives; else cat $O/nvs; echo "THE WHOLE FIRMWARE WAS NOT TESTED"; fi
jobs_done && bash settings.sh && echo "ALL HOST TESTS PASSED"
