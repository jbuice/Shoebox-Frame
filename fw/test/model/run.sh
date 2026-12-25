#!/bin/bash
# The rules of the settings log alone, on a flash memory that is only a drawing of one (model.c). Four to five minutes with two processes.
#   run.sh             some hundred thousand random lives; one place dead or only badly readable, with a power cut at every step; all states of a small version (walk.c); and rules left out one by one, which has to be noticed
#   run.sh long        ten times as many lives, all cases, and all states of a larger one: some hours
cd "$(dirname "$0")" || exit 1
. ../limits.sh
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; bad=0; MANY=1; [ "$1" = long ] && MANY=10
build() { limited gcc -std=gnu11 -O2 -Wall -Wextra -Werror -Wno-unused-variable -Wno-unused-function "${@:2}" -o "$O/$1" model.c || exit 1; }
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
lives() { for i in 0 1 2 3; do job to "$1" "lives-$1-${*:3}-$i" "${@:3}" $((1 + i * $2 * MANY)) $((1 + (i + 1) * $2 * MANY)); done; }       # lives full|short HOW_MANY KIND: four times as many
lives full 5000 lives;      lives short 7500 lives
lives full 5000 older;      lives short 5000 older
lives full 2500 specks;     lives short 4000 specks
lives full 3000 odd;        lives short 4000 odd
lives full 5000 dips;       lives short 5000 dips
lives full 5000 long dips;  lives short 5000 long dips
lives full 1000 twin;       lives short 1500 twin
lives full 4000 soft lives; lives short 5000 soft lives
lives full 2500 soft older; lives short 2500 soft odd
for i in 0 1 2 3; do for k in full short; do job to $k "pair-$k-$i" pair $((1 + i * 5000 * MANY)) $((1 + (i + 1) * 5000 * MANY)); done; done
if [ $MANY = 1 ]; then saved=(0 5 8 10 12); else saved=($(seq 0 26)); fi
for B in "${saved[@]}"; do job to full "blind-$B" blind $B; for D in 0 1 2; do job to full "dead-$B-$D" dead $B $D 2 $((MANY == 1 ? 2 : 1)); done; done
for B in 7 10; do for D in 0 1 2; do job to full "dead-soft-$B-$D" soft dead $B $D 2 $((MANY == 1 ? 3 : 1)); done; done
for B in 0 1 2 3 4; do for D in 0 1 2; do job to short "dead-short-$B-$D" dead $B $D 2 $((MANY == 1 ? 3 : 1)); done; done
jobs_done || bad=1
sum() { grep -hoE "$1" "${@:2}" | grep -oE '[0-9]+' | awk '{ n += $1 } END { printf "%d", n }'; }                          # sum PATTERN LOGS: of the only number that is in it
most() { grep -hoE "$1" "${@:2}" | grep -oE '[0-9]+' | sort -n | tail -1; }
L=("$O"/lives-*.txt); P=("$O"/pair-*.txt); D=("$O"/dead-*.txt)
echo "$(sum '^[0-9]+ lives' "${L[@]}") random lives, $(sum '[0-9]+ savings' "${L[@]}") savings: nothing wrong told, nothing that can never be saved again. For a while nobody knew the settings, though only one place was in trouble: $(sum 'one place was in trouble [0-9]+;' "${L[@]}") times"
echo "failed erases of a place in a row at most $(most 'in a row at most [0-9]+' "${L[@]}")"
echo "$(sum 'of [0-9]+ erases' "${L[@]}" "${P[@]}") erases: $(sum 'erases [0-9]+ could' "${L[@]}" "${P[@]}") could have cost the settings if the supply had failed right then, $(sum '\([0-9]+ of all these with one' "${L[@]}" "${P[@]}") of them with only one place in trouble. No healthy place was given up because it could not be read"
echo "$(sum '^[0-9]+ times two' "${P[@]}") times two places in trouble at once: nothing wrong told; with all well again nobody knew the settings any more $(sum 'nobody knows [0-9]+' "${P[@]}") times, and $(sum 'nothing can be saved [0-9]+' "${P[@]}") times nothing could be saved"
echo "$(sum '[0-9]+ cases, wrong' "${D[@]}") cases with one dead place and two power cuts: none wrong, all can save again; erases of the dead place at most $(most 'at most [0-9]+$' "${D[@]}")"
# Known, and named in docs/DESIGN.md, section 10. Too much at the same time: two places in trouble and then a failure of the supply; or several long moments in which nothing can be read, one after the other
echo "known limits: an older setting was told $(sum 'supply, with two places in trouble [0-9]+' "${L[@]}") times after two places in trouble and a failure of the supply, and $(sum 'without any reading [0-9]+' "${L[@]}") times after several long moments without any reading; with all well again nobody knew the settings any more $(sum 'nobody knows [0-9]+ \(' "${L[@]}") times"
grep -h -e "troubles at most 1" -e "^if " "$O"/walk-*.txt

# Each of these rules left out once, in a life or a case that needs it. WITHOUT_... in rules.h and model.c. (Not here, because no short example is known: LEAST, COUNT, TOLD_CONTENT, NOT_LOWERED, ABOVE_LEAST, TRIED. ALONE needs more
# trouble than these lives have: there it is `test_settings dead`, with the real program, that fails without it)
noticed() { echo "without $1 it fails, as it should: $2" | cut -c1-200; echo "$1" >> "$O/noticed"; }
needs() {      # needs RULE full|short|pages|pages_long|power|bare|long ARGUMENTS: what is told is wrong then, or nothing can be saved, or a place is erased for ever, or although it could only not be read
  local -n how=${2^^}; build "without-$1" "${how[@]}" "-DWITHOUT_$1"
  "$O/$2" "${@:3}" > "$O/with-$1.txt" || { echo "$1: model $2 ${*:3} fails with this rule as well"; return 1; }
  if "$O/without-$1" "${@:3}" > "$O/without-$1.txt"; then echo "NOT NOTICED: model without $1, ${*:3}"; return 1; fi
  noticed "$1" "$(head -1 "$O/without-$1.txt")"
}
walk_needs() { # walk_needs RULE ILLNESS: the same with all states, but only one illness
  limited gcc -std=gnu11 -O2 -Wall -Wextra -Werror -DPG=4 -DLOW=0 -DLOW_TWO=0 -DKEEP=0 "-DWITHOUT_$1" -o "$O/walk-without-$1" walk.c || return 1
  if limited "$O/walk-without-$1" 1 1000000 "$2" > "$O/walk-without-$1.log"; then echo "NOT NOTICED: walk without $1, illness $2"; return 1; fi
  noticed "$1" "$(tail -2 "$O/walk-without-$1.log" | head -1)"
}
job needs STALE     power lives 41113583 41113584
job needs PROOF     power lives 3064887 3064888
job needs GIVEN_UP  bare  lives 41043183 41043184
job needs MAY_ALONE bare  older 1320003343 1320003344
job needs ZEROS     power lives 3708 3709
job needs ALL_THREE short older 930048011 930048012
job needs BEGUN     long  older 1779 1780
job needs SPECKS    full  specks 1 2001
job needs CLOSING   full  blind 12
job needs GOING_ON  pages soft older 9002618 9002619
job needs LATER     pages soft lives 9034527 9034528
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
job needs WRITTEN_DOWN full pair 658 659
job needs PAGES_ALONE  short pair 374 375
job needs NOTHING_THERE short twin 419 420
job needs PROVEN    full  pair 2907 2908
job needs SAME_WORD short twin 5227 5228
job needs HANDS_OFF full  lives 1255 1256
job needs TOGETHER  full  dips 15 16
job needs SEALING   full  dips 34368 34369
job walk_needs SURE 5
jobs_done || bad=1
<<<<<<< HEAD
[ $bad = 0 ] && echo "PASS model of the settings log, and it fails without each of $(ls "$O"/without-*.txt | wc -l) rules" || { echo "FAILED: model of the settings log"; exit 1; }
=======
echo "$(sort -u "$O/noticed" 2> /dev/null | wc -l) rules left out one by one: noticed each time"
[ $bad = 0 ] && echo "PASS model of the settings log" || { echo "FAILED: model of the settings log"; exit 1; }
>>>>>>> d29d692
