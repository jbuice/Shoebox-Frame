#!/bin/bash
# Host tests: the hardware-independent parts of the firmware, with address and undefined-behaviour checks; the scripts for the real frame; and, if ESP-IDF is here, the
# whole firmware on the simulated board (board/). tests/all.sh runs this and everything else that needs no frame.
cd "$(dirname "$0")" || exit 1
. ./limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
run() { local out=$1; shift; limited gcc $CF "$@" -o "$out" && "$out"; }     # compile, then run. The programs themselves have the sanitizer's limits
CF="-std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all"
job run $O/proto test_proto.c ../main/proto_core.c
job run $O/rules test_rules.c
job run $O/awake test_awake.c ../main/show_core.c ../main/store_core.c ../main/proto_core.c
job run $O/sched test_schedule.c
job run $O/clock test_clock.c
job python3 -I test_radio_check.py
job python3 ../../tests/test_device.py          # the scripts for the real frame, with a frame in memory
job python3 ../../tests/test_port.py            # its port: one program at a time, and only the right device
# All stories, and the first random lives (board-chance.txt has ten times as many)
board() { bash board/build.sh $O/board && $O/board; }
lives() { pids=(); STORY=test_chance.c bash board/build.sh $O/chance && for i in 0 1 2 3; do job $O/chance $((i * 6 + 1)) $((i * 6 + 6)); done && jobs_done; }
if bash nvs_lib.sh > $O/nvs 2>&1; then job board; job lives; else cat $O/nvs; echo "THE WHOLE FIRMWARE WAS NOT TESTED"; fi
jobs_done && bash run_store.sh && bash settings.sh && echo "ALL HOST TESTS PASSED"
