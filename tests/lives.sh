#!/bin/bash
# SPDX-License-Identifier: MIT
# The whole firmware in random lives of a frame, with every kind of trouble (fw/test/board/test_chance.c says which): tests/lives.sh [HOW MANY, 240 if nothing is said, or FROM-TO] [early]
# early: moreover many of the starts come to grief in their first tenth of a second
# Always the same lives, so a failure can be looked at again: the program says how. fw/test/run.sh has the first 24 of them.
cd "$(dirname "$0")/.." || exit 1
. fw/test/limits.sh; TO=${1:-240}; FROM=1; [[ $TO == *-* ]] && FROM=${TO%-*} TO=${TO#*-}; N=$((TO - FROM + 1)); EARLY=${2:+-$2}; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
STORY=test_chance.c bash fw/test/board/build.sh "$T/chance" || exit 1
into() { "$T/chance" $EARLY "$2" "$3" > "$T/$1" 2>&1; }
for i in {10..21}; do a=$((FROM + (i - 10) * N / 12)) b=$((FROM + (i - 9) * N / 12 - 1)); [ $a -gt $b ] || job into "$i" $a $b; done
jobs_done; rc=$?; cat "$T"/[12][0-9]; [ $rc = 0 ] && echo "ALL $N LIVES ENDED WELL" || echo "NOT ALL OF THE $N LIVES ENDED WELL"; exit $rc
