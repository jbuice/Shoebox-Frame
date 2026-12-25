#!/bin/bash
# The rules of the settings log alone, on a flash memory that is only a drawing of one (model.c). About a minute, with eight processors.
#   run.sh             some hundred thousand random lives; one place dead or only badly readable, with a power cut at every step; and each rule left out once, which has to be noticed
#   run.sh long        ten times as many lives, and all cases
cd "$(dirname "$0")" || exit 1
. ../limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; bad=0; MANY=1; [ "$1" = long ] && MANY=10
build() { limited gcc -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-variable "${@:2}" -o "$O/$1" model.c || exit 1; }
FULL=(); SHORT=(-DSHORT); POWER=(-DSHORT -DWITHOUT_LEAST)       # power: the memory that outlives sleep and crashes is always empty, as after a failure of the supply
build full & build short "${SHORT[@]}" & build power "${POWER[@]}" & wait -n && wait -n && wait || exit 1

to() { "$O/$1" "${@:3}" > "$O/$2.txt" || { echo "NOT AS PROMISED: model $1 ${*:3}"; cat "$O/$2.txt"; return 1; }; }       # to PROGRAM LOG ARGUMENTS
for i in 0 1 2 3; do
  job to full  "lives-full-$i"  lives $((1 + i * 30000 * MANY)) $((1 + (i + 1) * 30000 * MANY))
  job to short "lives-short-$i" lives $((9000001 + i * 50000 * MANY)) $((9000001 + (i + 1) * 50000 * MANY))
done
if [ $MANY = 1 ]; then saved=(0 5 8 9 10 11 12 17); else saved=($(seq 0 26)); fi
for B in "${saved[@]}"; do job to full "blind-$B" blind $B; for D in 0 1 2; do job to full "dead-$B-$D" dead $B $D 2 $((MANY == 1 ? 2 : 1)); done; done
jobs_done || bad=1
awk '{ l += $1; s += $3; for (i = 1; i <= NF; i++) if ($i == "trouble") u += $(i + 1) } END { printf "%d random lives, %d savings: none wrong. Nobody knew the settings, though only one place was in trouble: %d times\n", l, s, u }' "$O"/lives-*.txt
awk '/ cases, wrong/ { for (i = 2; i <= NF; i++) if ($i == "cases,") n += $(i - 1); if ($NF > m) m = $NF } END { printf "%d cases with one dead place and two power cuts: none wrong, all can save again; erases of the dead place at most %d\n", n, m }' "$O"/dead-*.txt

# Each rule left out once, in a life or a case that needs it. WITHOUT_... in rules.h and model.c
needs() {      # needs RULE full|short|power ARGUMENTS: what is told is wrong then, or nothing can be saved, or a place is erased for ever, or although it could only not be read
  local -n how=${2^^}; build "without-$1" "${how[@]}" "-DWITHOUT_$1"
  "$O/$2" "${@:3}" > "$O/with-$1.txt" || { echo "$1: model $2 ${*:3} fails with this rule as well"; return 1; }
  if "$O/without-$1" "${@:3}" > "$O/without-$1.txt"; then echo "NOT NOTICED: model without $1, ${*:3}"; return 1; fi
  echo "without $1 it fails, as it should: $(head -1 "$O/without-$1.txt" | cut -c1-200)"
}
job needs STALE     power lives 41113583 41113584
job needs PROOF     power lives 3064887 3064888
job needs GIVEN_UP  power lives 41043183 41043184
job needs MAY_ALONE power lives 41159239 41159240
job needs ZEROS     short lives 56146476 56146477
job needs LEAST     short lives 901878507 901878508
job needs CLOSING   full  blind 12
job needs COUNT     full  dead 7 1 5 2
jobs_done || bad=1
[ $bad = 0 ] && echo "PASS model of the settings log" || { echo "FAILED: model of the settings log"; exit 1; }
