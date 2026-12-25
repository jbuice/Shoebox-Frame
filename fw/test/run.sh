#!/bin/bash
# SPDX-License-Identifier: MIT
# Host tests: the parts of the firmware that do not depend on the hardware, on a simulated flash, with address and undefined-behaviour checks: fw/test/run.sh
cd "$(dirname "$0")" || exit 1
. ./limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
run() { local t=$1; shift; limited gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -Istubs "test_$t.c" "${@/#/../main/}" -o "$O/$t" && "$O/$t" || { echo "FAILED: test_$t"; return 1; }; }
job run proto proto_core.c
job run rules
job run awake show_core.c store_core.c proto_core.c
job run schedule
job run clock
job run store store_core.c proto_core.c
job run round store_core.c show_core.c proto_core.c
job run settings settings.c note.c three_core.c proto_core.c
job python3 -I test_radio_check.py
jobs_done && echo "FIRMWARE HOST TESTS PASSED"
