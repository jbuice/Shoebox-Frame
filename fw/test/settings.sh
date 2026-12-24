#!/bin/bash
# SPDX-License-Identifier: MIT
# All tests of the settings and of confirming a new version (test_health.c), several at a time; the last part of run.sh.
# First the short parts with the sanitizers, and the long ones for some of the frames with a past. Then the long ones for all of them, with ESP-IDF's original
# storage library in the place of the versions before, but without the sanitizers. If its sources are not here: with the short library in stubs/simnvs.h.
cd "$(dirname "$0")" || exit 1
. ./limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
F="-std=gnu11 -g -Wall -Wextra -Werror -Wno-unused-parameter -Istubs test_health.c"
limited gcc -O1 -fsanitize=address,undefined -fno-sanitize-recover=all $F -o "$O/health" || exit 1
bash nvs.sh "$O/long" -O2; case $? in 0) ;; 2) limited gcc -O2 $F -o "$O/long" || exit 1 ;; *) exit 1 ;; esac
part() { "$O/$1" "$2" || { echo "FAILED: ${PAST:+PAST=$PAST }${SEED:+SEED=$SEED }test_health $2 ($1)"; return 1; }; }
for p in review silent trial lookup schemas values absent gate without wear worn identity; do job part health $p; done
export PAST SEED SEEDS=350
for PAST in 7 11 1; do for p in cuts bits saves library stuck; do job part health $p; done; done
PAST=13; job part health reads
PAST=0 STEP=61 job part health mends
for PAST in {0..13}; do for p in reads cuts bits mends saves library stuck; do job part long $p; done; done
unset PAST
for SEED in 0 350 700; do job part long mixed; done
jobs_done && echo "ALL TESTS OF THE SETTINGS PASSED"
