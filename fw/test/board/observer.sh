#!/bin/bash
# SPDX-License-Identifier: MIT
# Random lives of a frame with faults, watched from outside. test_observer.c says what a life is, what has to hold, and what the judge allows.
#
#   observer.sh                                     a round of all of them: 460 lives, some minutes
#   observer.sh lives [FROM TO [LETTERS]]           this version
#   observer.sh moves 14|13|12 [FROM TO [LETTERS]]  lives that begin in 1.4.0, 1.3.0 or 1.2.0 and are updated to this version (which can go back again)
#   observer.sh old [FROM TO [LETTERS]]             1.3.0 with the same faults. Passes if the observer finds something in one life of three at least
#   observer.sh one SEED [LETTERS [14|13|12]]       one life with everything it says; with 14, 13 or 12: one that begins there
#
# The old versions come out of the history of this repository; without it the parts that need them are not run (exit code 2).
cd "$(dirname "$0")" || exit 1
. ../limits.sh
bash ../nvs_lib.sh > /dev/null || exit
T=$(mktemp -d); F=$(mktemp -d -p /dev/shm 2> /dev/null || mktemp -d); trap 'rm -rf "$T" "$F"' EXIT
cp test_observer.c "$T/"; export STORY=$T/test_observer.c          # not beside story.h: each version has its own one
LINK=; for f in esp_partition_read esp_partition_read_raw esp_flash_read esp_partition_write esp_partition_write_raw esp_flash_write esp_partition_erase_range \
  esp_ota_get_state_partition esp_ota_mark_app_valid_cancel_rollback; do LINK="$LINK -Wl,--wrap=$f"; done; export LINK

# program now|14|13|12: the observer with this version of the firmware or with an old one. 1.2.0 had no simulated board of its own, it gets the one of 1.3.0
program() {
  [ -x "$T/$1" ] && return; local d=$T/tree$1 top c=cb4f887
  [ "$1" = now ] && { bash build.sh "$T/now" ../../main -DOBSERVED=15; return; }
  [ "$1" = 14 ] && c=0b73c45
  top=$(git rev-parse --show-toplevel 2> /dev/null) && git -C "$top" cat-file -e $c:fw 2> /dev/null && git -C "$top" cat-file -e 4a006b4:fw 2> /dev/null ||
    { echo "NOT RUN: the old versions are in the history of the repository, and this copy has none"; exit 2; }
  mkdir "$d"; git -C "$top" archive $c fw | tar -x -C "$d" || return 1
  [ "$1" = 12 ] && { rm -r "$d/fw/main"; git -C "$top" archive 4a006b4 fw/main fw/version.txt | tar -x -C "$d" || return 1; }
  BOARD=$d/fw/test/board bash build.sh "$T/$1" ../../main "-DOBSERVED=$1"
}
into() { local f=$1; shift; "$@" > "$f" 2>&1; }
# shards LOG FROM TO COMMAND ...: COMMAND ... from to, for several ranges of seeds at the same time
shards() {
  local log=$1 f=$2 t=$3 n k s; shift 3; n=$((t - f + 1)); s=$((n < PLACES ? n : PLACES)); rm -f "$T/$log".*
  for ((k = 0; k < s; k++)); do job into "$T/$log.$(printf %02d $k)" "$@" $((f + n * k / s)) $((f + n * (k + 1) / s - 1)); done
  jobs_done; local rc=$?; cat "$T/$log".* > "$T/$log"; return $rc
}
# One life in several programs: the old version until it is updated, the new one from there on, on trial at first; the old one again if that goes back
# move OLD LETTERS [-v] FROM TO. A life in which the old version fails before the update says nothing about the new one, and is not counted
move() {
  local old=$T/$1 k=$2 v= s rc bad=0 i f; shift 2; [ "$1" = -v ] && { v=-v; shift; }; f=$(mktemp -p "$F")
  for ((s = $1; s <= $2; s++)); do
    "$old" $v -class "$k" -start "$f" "$s" > "$f.out" 2>&1; rc=$?; [ -n "$v" ] && cat "$f.out"
    [ $rc = 10 ] || { echo "  not counted: seed $s${k:$((s % ${#k})):1}, the old version before the update: $(grep -m1 REASON "$f.out" | cut -c8-150)"; continue; }
    for ((i = 0; i < 40; i++)); do
      case $rc in 10) "$T/now" $v -class "$k" -new "$f" "$s"; rc=$? ;; 11) "$old" $v -class "$k" -old "$f" "$s"; rc=$? ;; *) break ;; esac
    done
    [ $rc = 0 ] || { bad=$((bad + 1)); echo "  FAILED: seed $s${k:$((s % ${#k})):1}"; }
  done
  rm -f "$f" "$f.out"; [ $bad = 0 ]
}
# sum LOG LIVES [LETTERS]: what all these lives come to. Each of them has to say how it ended, one in three at least has to count, and there have to be photos, rounds and updates among them, unless somebody wants only some kinds of
# them. Otherwise nothing has been looked at, and that is no "passed"
sum() {
  awk -v want="$2" -v some="$3" -v tally="$T/tally" '/photos sent/ { n++; sent += $2; lists += $9; read += $12; miss += $17; pics += $20; rounds += $23; up += $25; kept += substr($27, 2); back += $29; starts += $32; force += $34
                       match($0, /longest [0-9]+/); a = substr($0, RSTART + 8, RLENGTH - 8) + 0; if (a > most) most = a; if (/something was lost/) lost++ }
       /not counted: seed/ { no++ }
       /FAILED: seed/ { bad++ }
       END { print FILENAME, n + bad >> tally; printf "%d lives, %d broke a promise", n + bad, bad; if (no) printf " (%d more not counted: the old version failed before the update)", no
             printf ".\n   %s: %d photos sent, %d lists and %d photos asked for and right, %d answers missing, ", bad ? "In the others" : "Together", sent, lists, read, miss
             printf "%d pictures in %d complete rounds, %d updates (%d kept, %d back),\n   ", pics, rounds, up, kept, back
             printf "%d starts, %d of them ended by force, awake %d s at most, something lost and said so in %d lives\n", starts, force, most, lost
             if (n + bad + no != want) e = "only " n + bad + no " have said how they ended"; else if (3 * (n + bad) < want) e = "too few of them count"; else if (want >= 8 && !some && !bad && (!sent || !rounds || !up)) e = "no photo, no round or no update among them"
             if (e) { printf "   FAILED: %d lives were asked for, and %s\n", want, e; exit 1 } }' "$1"
}
# One line for each life that broke a promise: the seed and the first complaint
why() {
  awk '/REASON/ && !/program itself died/ && !r { r = $0; sub(/^(REASON )+/, "", r) } /REASON the program itself died/ && !r { d = $0 }
       /FAILED: seed/ { print "   " $3 ": " substr(r ? r : d, 1, 260); r = ""; d = "" }' "$1"
}
lives() {
  program now || return; echo "this version ($(cat ../../version.txt)), seeds $1 to $2, ${3:-tttwwppd}:"
  shards lives "$1" "$2" "$T/now" ${3:+-class "$3"}; local rc=$?; sum "$T/lives" $(($2 - $1 + 1)) "$3" || rc=1; why "$T/lives"; return $rc
}
moves() {
  program "$1" && program now || return; echo "from 1.${1#1}.0 to this version, seeds $2 to $3, ${4:-twpd}:"
  shards moves "$2" "$3" move "$1" "${4:-twpd}"; local rc=$?; sum "$T/moves" $(($3 - $2 + 1)) "$4" || rc=1; why "$T/moves"; return $rc
}
old() {
  program 13 || return; echo "1.3.0 with the same faults, seeds $1 to $2, ${3:-tttwwppd}:"
  shards old "$1" "$2" "$T/13" ${3:+-class "$3"}; sum "$T/old" $(($2 - $1 + 1)) "$3" || return 1; why "$T/old" > "$T/old.why"
  awk '/came again at/ { a++; next } /does not know its photos or its settings/ { b++; next } /calls its settings right/ { c++; next } /the list is \[/ { d++; next }
       /has sent a new order/ { e++; next } /^ *[^ ]* awake for/ { f++; next } { o++; print }
       END { printf "   a photo came again too early: %d, photos or settings unknown at the end: %d, wrong settings called right: %d, a wrong list: %d,\n", a, b, c, d
             printf "   a new order ignored: %d, awake too long: %d, other things: %d\n", e, f, o }' "$T/old.why"
  [ $(($(wc -l < "$T/old.why") * 3)) -ge $(($2 - $1 + 1)) ] || { echo "The observer finds too little in 1.3.0"; return 1; }
}
case $1 in
lives) lives "${2:-1}" "${3:-240}" "$4" ;;
moves) moves "${2:-13}" "${3:-1}" "${4:-60}" "$5" ;;
old) old "${2:-1}" "${3:-60}" "$4" ;;
one) if [ -n "$4" ]; then program "$4" && program now && move "$4" "$3" -v "$2" "$2"; else program now && "$T/now" -v ${3:+-class "$3"} "$2"; fi ;;
"") rc=0; lives 1 240 || rc=1; for x in "moves 14 1 60" "moves 13 1 60" "moves 12 61 100" "old 1 60"; do ( $x ); r=$?; [ $r = 0 ] || [ $rc = 1 ] || rc=$r; done
    [ $rc != 0 ] || awk '$1 ~ /moves$/ { m += $2 } $1 !~ /old$/ { a += $2 } END { printf "%d lives, %d of them begun with an older version: no promise broken\n", a, m }' "$T/tally"
    [ $rc = 0 ] && echo "OBSERVER: ALL PASSED" || echo "OBSERVER: NOT ALL PASSED"; exit $rc ;;
*) sed -n '3,12s/^# \{0,1\}//p' observer.sh; exit 1 ;;
esac
