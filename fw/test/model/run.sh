#!/bin/bash
# The rules of the settings log alone, on a flash memory that is only a drawing of one (model.c). About two minutes, with eight processors.
#   run.sh             some hundred thousand random lives; one place dead or only badly readable, with a power cut at every step; all states of a small version (walk.c); and each rule left out once, which has to be noticed
#   run.sh long        ten times as many lives, all cases, and all states of a larger one
cd "$(dirname "$0")" || exit 1
. ../limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; bad=0; MANY=1; [ "$1" = long ] && MANY=10
build() { limited gcc -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-variable "${@:2}" -o "$O/$1" model.c || exit 1; }
# pages, pages_long: the pages alone have to say which entry is in force, as after a failure of the supply. power, long: and nobody remembers that something later was told. bare: and nobody looks when a place was
# begun anew. Each of these hides that another rule is missing
FULL=(); SHORT=(-DSHORT); PAGES_LONG=(-DWITHOUT_LAST -DWITHOUT_TRIED); PAGES=(-DSHORT "${PAGES_LONG[@]}"); POWER=("${PAGES[@]}" -DWITHOUT_LEAST); BARE=("${POWER[@]}" -DWITHOUT_BEGUN); LONG=("${PAGES_LONG[@]}" -DWITHOUT_LEAST)
job build full; job build short "${SHORT[@]}"; job build pages "${PAGES[@]}"; job build pages_long "${PAGES_LONG[@]}"; job build power "${POWER[@]}"; job build bare "${BARE[@]}"; job build long "${LONG[@]}"; jobs_done || exit 1

# walk PG LOW LOW_TWO KEEP: with 4 pages to a place there is no reserve at all, with 7 there is one page
walk() {
  limited gcc -std=gnu11 -O2 -Wall -Wextra -Werror "-DPG=$1" "-DLOW=$2" "-DLOW_TWO=$3" "-DKEEP=$4" -o "$O/walk-$1" walk.c || return 1
  limited "$O/walk-$1" > "$O/walk-$1.txt" || { echo "NOT AS PROMISED: walk, $1 pages"; cat "$O/walk-$1.txt"; return 1; }
}
job walk 4 0 0 0
[ $MANY = 1 ] || job walk 7 1 1 1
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
  job to full  "lives-odd-$i"   odd $((1 + i * 12000 * MANY)) $((1 + (i + 1) * 12000 * MANY))
  job to short "lives-odd-short-$i" odd $((1 + i * 15000 * MANY)) $((1 + (i + 1) * 15000 * MANY))
  job to short "lives-odd-soft-$i" soft odd $((100001 + i * 10000 * MANY)) $((100001 + (i + 1) * 10000 * MANY))
  job to full  "lives-twin-$i"  twin $((1 + i * 4000 * MANY)) $((1 + (i + 1) * 4000 * MANY))
  job to short "lives-twin-short-$i" twin $((1 + i * 6000 * MANY)) $((1 + (i + 1) * 6000 * MANY))
  job to full  "pair-$i"        pair $((1 + i * 20000 * MANY)) $((1 + (i + 1) * 20000 * MANY))
  job to short "pair-short-$i"  pair $((1 + i * 20000 * MANY)) $((1 + (i + 1) * 20000 * MANY))
done
if [ $MANY = 1 ]; then saved=(0 5 8 9 10 11 12 17); else saved=($(seq 0 26)); fi
for B in "${saved[@]}"; do job to full "blind-$B" blind $B; for D in 0 1 2; do job to full "dead-$B-$D" dead $B $D 2 $((MANY == 1 ? 2 : 1)); done; done
for B in 7 10; do for D in 0 1 2; do job to full "dead-soft-$B-$D" soft dead $B $D 2 $((MANY == 1 ? 3 : 1)); done; done
for B in 0 1 2 3 4; do for D in 0 1 2; do job to short "dead-short-$B-$D" dead $B $D 2 $((MANY == 1 && B > 1 ? 3 : 1)); done; done
jobs_done || bad=1
awk '/ lives, / { l += $1; s += $3; for (i = 1; i <= NF; i++) if ($i == "trouble" && $(i + 1) ~ /;$/ && $(i - 1) == "in") u += $(i + 1) } END { printf "%d random lives, %d savings: none wrong. Nobody knew the settings, though only one place was in trouble: %d times\n", l, s, u }' "$O"/lives-*.txt
awk '/ lives, / { for (i = 1; i <= NF; i++) if ($i == "most") { k = FILENAME ~ /twin/; n = $(i + 1) + 0; if (n > m[k]) m[k] = n } } END { printf "failed erases of a place in a row at most %d; with two places in trouble at once %d\n", m[0], m[1] }' "$O"/lives-*.txt
awk '/ times two places/ { n += $1; for (i = 1; i <= NF; i++) if ($i == "knows") g += $(i + 1); else if ($i == "saved") v += $(i + 1) } END { printf "%d times two places in trouble at once: nothing wrong told; with all well again nobody knew the settings any more %d times, and %d times nothing could be saved\n", n, g, v }' "$O"/pair-*.txt
awk '/ cases, wrong/ { for (i = 2; i <= NF; i++) if ($i == "cases,") n += $(i - 1); if ($NF > m) m = $NF } END { printf "%d cases with one dead place and two power cuts: none wrong, all can save again; erases of the dead place at most %d\n", n, m }' "$O"/dead-*.txt
grep -h -e "troubles at most 1" -e "^if " "$O"/walk-*.txt

# Each rule left out once, in a life or a case that needs it. WITHOUT_... in rules.h and model.c. (ALONE needs more trouble than these lives have: there it is `test_settings dead`, with the real program, that fails without it.
# TRIED: no life has been found that needs it. It is there because two entries of the same generation could never be told apart again)
needs() {      # needs RULE full|short|pages|pages_long|power|bare|long ARGUMENTS: what is told is wrong then, or nothing can be saved, or a place is erased for ever, or although it could only not be read
  local -n how=${2^^}; build "without-$1" "${how[@]}" "-DWITHOUT_$1"
  "$O/$2" "${@:3}" > "$O/with-$1.txt" || { echo "$1: model $2 ${*:3} fails with this rule as well"; return 1; }
  if "$O/without-$1" "${@:3}" > "$O/without-$1.txt"; then echo "NOT NOTICED: model without $1, ${*:3}"; return 1; fi
  echo "without $1 it fails, as it should: $(head -1 "$O/without-$1.txt" | cut -c1-200)"
}
job needs STALE     power lives 41113583 41113584
job needs PROOF     power lives 3064887 3064888
job needs GIVEN_UP  bare  lives 41043183 41043184
job needs MAY_ALONE bare  older 1320003343 1320003344
job needs ZEROS     short lives 57006969 57006970
job needs LEAST     short soft older 1340003075 1340003076
job needs ALL_THREE short older 930048011 930048012
job needs BEGUN     long  older 1779 1780
job needs SPECKS    full  specks 1 2001
job needs CLOSING   full  blind 12
job needs COUNT     short older 58060908 58060909
job needs GOING_ON  pages soft older 9002618 9002619
job needs LATER     pages soft lives 9004223 9004224
job needs AS_IT_IS  full  soft dead 8 0 2 3
job needs A_NEW_ONE short lives 137186 137187
job needs LONE      pages twin 2410000044 2410000045
job needs SOONER    pages soft lives 2500002755 2500002756
job needs ROOM      pages older 62117603 62117604
job needs GAP       pages_long odd 1 12001
job needs PASSED    pages_long odd 1 12001
job needs SAME_CONTENT pages odd 2420007952 2420007953
job needs LAST_WAY  full  lives 1502 1503
job needs BARRED    pages twin 3400300481 3400300482
job needs LAST      full  pair 658 659
jobs_done || bad=1
[ $bad = 0 ] && echo "PASS model of the settings log, and it fails without each of $(ls "$O"/without-*.txt | wc -l) rules" || { echo "FAILED: model of the settings log"; exit 1; }
