#!/bin/bash
# SPDX-License-Identifier: MIT
# The whole firmware in random lives of a frame, with every kind of trouble (fw/test/board/test_chance.c says which): tests/lives.sh [HOW MANY, 240 if nothing is said | FROM-TO | named] [early]
# early: moreover many of the starts come to grief in their first tenth of a second
# Always the same lives, so a failure can be looked at again: the program says how. fw/test/run.sh has the first 24 of them. After them, or alone with "named": the lives that a review has named.
cd "$(dirname "$0")/.." || exit 1
# How each of these has to end on this version. Every other end is a failure, a better one as well: then the table does not say any more what is so. In 1.4.0 all six of them failed, and that is what stands behind them.
#   well       nothing that was promised is broken
#   unknown    at the end nobody knows the settings any more, and the frame says so. Everything else is well
# A number is the same life only as long as the frame answers the same. So what a life has shown is in a test of its own, too, which does not depend on chance: tests/old/round5_*.sh names it
NAMED='
600    well      the program crashes at every start for a while, and nobody presses the button: no picture came any more
666    well      one place of the settings cannot be read for hours, then a bit of another one changes: nobody knew the settings
1038   well      the same with trouble in all three places, partly at the same time
1311   well      a saving was answered with "not saved", and it had taken place
1334   well      one place takes nothing any more: no settings could be saved, days later
20229  well      awake on battery for 9051 s in a day, most of them in light sleep
'
. fw/test/limits.sh; [[ ${1:-240}/$2 =~ ^([0-9]+(-[0-9]+)?/(early)?|named/)$ ]] || { echo "tests/lives.sh [HOW MANY | FROM-TO | named] [early]"; exit 1; }
TO=${1:-240}; FROM=1; [[ $TO == *-* ]] && FROM=${TO%-*} TO=${TO#*-}; [ "$TO" != named ] || TO=0; N=$((TO - FROM + 1)); EARLY=${2:+-early}; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; rc=0
STORY=test_chance.c bash fw/test/board/build.sh "$T/chance" || exit
into() { "$T/chance" $EARLY "$2" "$3" > "$T/$1" 2>&1; }
if [ $N != 0 ]; then
  for i in {10..21}; do a=$((FROM + (i - 10) * N / 12)) b=$((FROM + (i - 9) * N / 12 - 1)); [ $a -gt $b ] || job into "$i" $a $b; done
  jobs_done; rc=$?; cat "$T"/[12][0-9]
  awk -v want=$N '/ starts, .* refreshes, .* crashes; per day / { n++; for (i = 2; i <= NF; i++) { if ($i == "starts,") s += $(i - 1); if ($i == "refreshes,") p += $(i - 1); if ($i == "crashes;") c += $(i - 1)
                                                                               if ($i == "longest" && $(i + 1) + 0 > m) m = $(i + 1) + 0 } }
                   END { printf "%d lives together: %d starts, %d crashes, %d pictures; the longest time awake on battery, at one go: %.1f s\n", n, s, c, p, m; exit n != want }' "$T"/[12][0-9] || rc=1       # a life that does not say what it was like has not been seen
  [ $rc = 0 ] && echo "ALL $N LIVES ENDED WELL" || echo "NOT ALL OF THE $N LIVES ENDED WELL"
fi
[ -z "$EARLY" ] || exit $rc
while read -r n _; do [ -z "$n" ] || job into "n$n" "$n" "$n"; done <<< "$NAMED"; jobs_done; bad=0
while read -r n want what; do
  [ -n "$n" ] || continue
  if ! grep -qE '^CHANCE: |^chance: 0 failures in 1 lives' "$T/n$n"; then is="without a result"          # it has died, or does not say how it ended
  elif grep -q '^chance: 0 failures' "$T/n$n"; then is=well
  elif grep -a REASON "$T/n$n" | grep -avE 'REASON the program itself died: status 256,' | grep -avqE 'not all is well: .*"settings_ok":false'; then is=failed; else is=unknown; fi
  [ $is = "$want" ] && echo "life $n: $is, as it has to be ($what)" || { echo "life $n: $is, and it has to be: $want ($what)"; grep -aE 'REASON|CHANCE' "$T/n$n" | cut -c1-300; bad=1; }
done <<< "$NAMED"
[ $bad = 0 ] && echo "THE LIVES THAT A REVIEW HAS NAMED ENDED AS THEY HAVE TO" || { echo "NOT ALL OF THE NAMED LIVES ENDED AS THEY HAVE TO"; rc=1; }
exit $rc
