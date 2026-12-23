#!/bin/bash
# Host tests of the hardware-independent firmware parts, with address and undefined-behaviour checks.
cd "$(dirname "$0")" || exit 1
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
CF="-std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all"
pids=()
( gcc $CF test_store.c ../main/store_core.c ../main/proto_core.c -o $O/store && $O/store ) & pids+=($!)
gcc $CF test_store.c ../main/store_core.c ../main/proto_core.c -o $O/cuts || exit 1
for op in 0 1 2 3; do ( $O/cuts $op ) & pids+=($!); done
gcc $CF test_round.c ../main/show_core.c ../main/store_core.c ../main/proto_core.c -o $O/round || exit 1
( $O/round ) & pids+=($!)
for seed in 1 2 3 4 5 6 7 8; do ( $O/round $seed 4000 ) & pids+=($!); done
( gcc $CF test_faults.c ../main/store_core.c ../main/proto_core.c -o $O/faults && $O/faults ) & pids+=($!)
( gcc $CF test_proto.c ../main/proto_core.c -o $O/proto && $O/proto ) & pids+=($!)
( gcc $CF test_rules.c -o $O/rules && $O/rules ) & pids+=($!)
( gcc $CF -Wno-unused-parameter -Istubs test_health.c -o $O/health && $O/health ) & pids+=($!)
( gcc $CF test_schedule.c -o $O/sched && $O/sched ) & pids+=($!)
( gcc $CF test_clock.c -o $O/clock && $O/clock ) & pids+=($!)
( python3 -I test_radio_check.py ) & pids+=($!)
( python3 ../../tests/test_device.py ) & pids+=($!)          # the scripts for the real frame, with a frame in memory
rc=0; for p in "${pids[@]}"; do wait $p || rc=1; done
[ $rc = 0 ] && echo "ALL HOST TESTS PASSED"; exit $rc
