#!/bin/bash
# Host tests of the hardware-independent firmware parts, with address and undefined-behaviour checks.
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
for seed in 1 2 3 4 5 6 7 8; do job $O/round $seed 4000; done
gcc $CF test_store3.c ../main/store_core.c $P -o $O/store3 || exit 1
for part in cuts weak; do for from in 0 7 14 21 28 35 42; do job $O/store3 $part $from $((from < 42 ? from + 7 : 999)); done; done       # (steps of its plan)
job $O/store3 damage
job run $O/faults test_faults.c ../main/store_core.c $P
job run $O/proto test_proto.c ../main/proto_core.c
job run $O/rules test_rules.c
job run $O/awake test_awake.c ../main/show_core.c ../main/store_core.c $P
job run $O/health -Wno-unused-parameter -Istubs test_health.c
job run $O/sched test_schedule.c
job run $O/clock test_clock.c
job python3 -I test_radio_check.py
job python3 ../../tests/test_device.py          # the scripts for the real frame, with a frame in memory
job python3 ../../tests/test_port.py            # its port: one program at a time, and only the right device
jobs_done && echo "ALL HOST TESTS PASSED"
