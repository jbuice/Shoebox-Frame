#!/bin/bash
# SPDX-License-Identifier: MIT
# One place of the settings is in trouble, or two, or all three, and everything else works: test_trouble.c, several parts at a time. A part of run.sh.
#   trouble.sh        one place: at each access. Two or three: at every ninth one, and each kind of trouble begins with another one
#   trouble.sh all    two or three places at each access as well: ten minutes more with two processors
cd "$(dirname "$0")" || exit 1
. ./limits.sh
. ./parts.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
CF="-std=gnu11 -O2 -g -Wall -Wextra -Werror -Istubs"
parts "$O/fw.o" ../main "" -O2 && limited gcc $CF -Dcrc32_update=crc32_shipped -c ../main/proto_core.c -o "$O/p.o" && limited gcc $CF -c fast_crc.c -o "$O/f.o" && limited gcc $CF test_trouble.c "$O"/{fw,p,f}.o -o "$O/trouble" || exit 1
part() { "$O/trouble" "$1" || { echo "FAILED: ${WHERE:+WHERE=$WHERE }${EVERY:+EVERY=$EVERY }test_trouble $1"; return 1; }; }
for p in trial cut_off outage weeks; do job part $p; done
for w in 1 2 4; do WHERE=$w job part worn; WHERE=$w job part saving; done                                  # a bit for each place
for w in 3 5 6 7; do WHERE=$w EVERY=$([ "$1" = all ] && echo 1 || echo 9) job part saving; done
jobs_done && echo "ONE PLACE OF THE SETTINGS IN TROUBLE, TWO AND ALL THREE: PASSED"
