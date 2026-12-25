#!/bin/bash
# The rules of the settings log alone, on a flash memory that is only a drawing of one (model.c). About a minute, with eight processors.
#   run.sh             some hundred thousand random lives; one place dead or only badly readable, with a power cut at every step; and each rule left out once, which has to be noticed
#   run.sh long        ten times as many lives, and all cases
cd "$(dirname "$0")" || exit 1
. ../limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; bad=0; MANY=1; [ "$1" = long ] && MANY=10
build() { limited gcc -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-variable "${@:2}" -o "$O/$1" model.c || exit 1; }
# power: the memory that outlives sleep and crashes is always empty, as after a failure of the supply. bare: and nobody looks when a place was begun anew. Either of these hides that another rule is missing
FULL=(); SHORT=(-DSHORT); POWER=(-DSHORT -DWITHOUT_LEAST); BARE=("${POWER[@]}" -DWITHOUT_BEGUN); LONG=(-DWITHOUT_LEAST)
build full & build short "${SHORT[@]}" & build power "${POWER[@]}" & build bare "${BARE[@]}" & build long "${LONG[@]}" & for i in 1 2 3 4 5; do wait -n || exit 1; done

to() { "$O/$1" "${@:3}" > "$O/$2.txt" || { echo "NOT AS PROMISED: model $1 ${*:3}"; cat "$O/$2.txt"; return 1; }; }       # to PROGRAM LOG ARGUMENTS
for i in 0 1 2 3; do
  job to full  "lives-full-$i"  lives $((1 + i * 30000 * MANY)) $((1 + (i + 1) * 30000 * MANY))
  job to short "lives-short-$i" lives $((9000001 + i * 50000 * MANY)) $((9000001 + (i + 1) * 50000 * MANY))
  job to full  "lives-older-$i" older $((5000001 + i * 30000 * MANY)) $((5000001 + (i + 1) * 30000 * MANY))
  job to full  "lives-specks-$i" specks $((1 + i * 10000 * MANY)) $((1 + (i + 1) * 10000 * MANY))
  job to short "lives-specks-short-$i" specks $((1 + i * 15000 * MANY)) $((1 + (i + 1) * 15000 * MANY))
  job to full  "lives-soft-$i"  soft lives $((1 + i * 20000 * MANY)) $((1 + (i + 1) * 20000 * MANY))
  job to short "lives-soft-short-$i" soft lives $((9000001 + i * 30000 * MANY)) $((9000001 + (i + 1) * 30000 * MANY))
  job to full  "lives-soft-older-$i" soft older $((5000001 + i * 10000 * MANY)) $((5000001 + (i + 1) * 10000 * MANY))
done
if [ $MANY = 1 ]; then saved=(0 5 8 9 10 11 12 17); else saved=($(seq 0 26)); fi
for B in "${saved[@]}"; do job to full "blind-$B" blind $B; for D in 0 1 2; do job to full "dead-$B-$D" dead $B $D 2 $((MANY == 1 ? 2 : 1)); done; done
for B in 7 10; do for D in 0 1 2; do job to full "dead-soft-$B-$D" soft dead $B $D 2 $((MANY == 1 ? 3 : 1)); done; done
jobs_done || bad=1
awk '{ l += $1; s += $3; for (i = 1; i <= NF; i++) if ($i == "trouble") u += $(i + 1) } END { printf "%d random lives, %d savings: none wrong. Nobody knew the settings, though only one place was in trouble: %d times\n", l, s, u }' "$O"/lives-*.txt
awk '/ cases, wrong/ { for (i = 2; i <= NF; i++) if ($i == "cases,") n += $(i - 1); if ($NF > m) m = $NF } END { printf "%d cases with one dead place and two power cuts: none wrong, all can save again; erases of the dead place at most %d\n", n, m }' "$O"/dead-*.txt

# Each rule left out once, in a life or a case that needs it. WITHOUT_... in rules.h and model.c
needs() {      # needs RULE full|short|power|bare|long ARGUMENTS: what is told is wrong then, or nothing can be saved, or a place is erased for ever, or although it could only not be read
  local -n how=${2^^}; build "without-$1" "${how[@]}" "-DWITHOUT_$1"
  "$O/$2" "${@:3}" > "$O/with-$1.txt" || { echo "$1: model $2 ${*:3} fails with this rule as well"; return 1; }
  if "$O/without-$1" "${@:3}" > "$O/without-$1.txt"; then echo "NOT NOTICED: model without $1, ${*:3}"; return 1; fi
  echo "without $1 it fails, as it should: $(head -1 "$O/without-$1.txt" | cut -c1-200)"
}
job needs STALE     power lives 41113583 41113584
job needs PROOF     power lives 3064887 3064888
job needs GIVEN_UP  bare  lives 41043183 41043184
job needs MAY_ALONE bare  older 100000883 100000884
job needs ZEROS     short lives 57000010 57000011
job needs LEAST     short soft older 1200025351 1200025352
job needs ALL_THREE short older 930048011 930048012
job needs BEGUN     long  older 246487 246488
job needs SPECKS    full  specks 1 2001
job needs CLOSING   full  blind 12
job needs COUNT     short lives 133702 133703
job needs GOING_ON  short soft lives 9002123 9002124
job needs LATER     short soft lives 9032971 9032972
job needs AS_IT_IS  full  soft dead 8 0 2 3
job needs A_NEW_ONE short lives 137186 137187
job needs LONE      short lives 2400003291 2400003292
job needs SOONER    short soft lives 2500002755 2500002756
job needs ROOM      short soft older 3300117574 3300117575
jobs_done || bad=1
[ $bad = 0 ] && echo "PASS model of the settings log" || { echo "FAILED: model of the settings log"; exit 1; }
