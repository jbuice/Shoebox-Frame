#!/bin/bash
# Do the pages read the settings of a frame as its program does? src/note.js beside fw/main/three_core.c, and beside the model of its rules (fw/test/model), for the three places as they are at moments by
# chance: in all kinds of lives of the model, in lives of the real program on a flash that goes wrong (fw/test/test_lives.c, test/helpers/places.c), also of owners who start over, after damage, and with
# any pages (test/note.test.mjs); with places of 15 pages, and of 8.
#   test/settings.sh [TIMES]       some 150000 areas, three minutes with two jobs (PICPAK_JOBS). TIMES: so many times as many. FROM=n: other lives. READER=file.js: another reader, to see that it is noticed
cd "$(dirname "$0")/../../fw/test" || exit 1
. ./limits.sh
. ./parts.sh
P=../../web/test/helpers TIMES=${1:-1} FROM=${FROM:-1}; [[ $TIMES =~ ^[1-9][0-9]*$ && $FROM =~ ^[1-9][0-9]*$ ]] || { echo "FAILED: $TIMES times, from $FROM on? These are numbers from 1 on"; exit 1; }
[ -n "$READER" ] && READER=$(cd "$OLDPWD" && realpath "$READER") && export READER
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT; CF="-std=gnu11 -O2 -Wall -Wextra -Werror"; n=0
model() { limited gcc $CF -Wno-unused-variable -Wno-unused-function -I. "${@:2}" $P/areas.c ../main/three_core.c ../main/proto_core.c -o "$O/$1"; }
real() { mkdir "$O/$1.o" && parts "$O/$1.o/fw.o" ../main "" -O2 "${@:2}" && limited gcc $CF -I. -Istubs -DREAL "${@:2}" $P/areas.c "$O/$1.o/fw.o" ../main/proto_core.c -o "$O/$1"; }
job model model; job model model-small -DSHORT -DTHREE_PAGES=8; job real frame; job real frame-small -DTHREE_PAGES=8; jobs_done || { echo "FAILED: it cannot be built"; exit 1; }
look() { "${@:2}" > "$O/$1.txt" 2>&1; }
beside() { n=$((n + 1)); job look $n env EVERY="$1" DICE=$n node $P/areas.mjs "$O/$2" "${@:3}"; }          # beside EVERY PROGRAM ARGUMENTS: see areas.c
for ((t = 0; t < TIMES; t++)); do
  lives() { local size=$1 many=$2; shift 2; beside 500 "$size" "$@" $((FROM + t * many)) $((FROM + (t + 1) * many)); }
  for size in model model-small; do for soft in "" soft; do
    for kind in lives older odd; do lives $size 3000 $soft $kind; done; for kind in specks twin pair; do lives $size 2000 $soft $kind; done
  done; done
  for size in frame frame-small; do SEED=$((FROM + t * 300)) LIVES=300 beside 2500 $size random; done
  n=$((n + 1)); FROM=$((FROM + t * 60)) LIVES=60 job look $n node --test-reporter=spec --test-name-pattern='^the page says the same' ../../web/test/note.test.mjs
done
jobs_done; rc=$?; grep -hE -A4 '^(DIFFERENT|FAILED)|^✖|AssertionError' "$O"/*.txt | head -60
# One line for each kind
awk '/ areas compared/ { at = index($0, ":"); kind = substr($0, 1, at - 1); if (kind ~ /^ℹ/) kind = "frame, starting over, damage, any pages"; sub(/( [0-9]+)+$/, "", kind); t = substr($0, at + 1); if ($0 ~ /^ℹ/) { t = $0; sub(/^ℹ /, "", t) }
       match(t, /[0-9]+ areas/); a = substr(t, RSTART) + 0; match(t, /[0-9]+ settled/); s = substr(t, RSTART) + 0; match(t, /[0-9]+ DIFFERENT/); d = RLENGTH > 0 ? substr(t, RSTART) + 0 : 0
       if (!(kind in A)) K[++k] = kind; A[kind] += a; S[kind] += s; D[kind] += d; all += a; bad += d }
     END { for (i = 1; i <= k; i++) printf "%-42s %8d areas, %8d of them settled, %s\n", K[i], A[K[i]], S[K[i]], D[K[i]] ? D[K[i]] " DIFFERENT" : "no difference"; printf "%d areas in all, %s\n", all, bad ? bad " DIFFERENT" : "no difference" }' $(ls -v "$O"/*.txt)
[ $rc = 0 ] && echo "THE PAGES READ THE SETTINGS AS THE FRAME DOES" || echo "FAILED: the pages read the settings in another way than the frame"; exit $rc
