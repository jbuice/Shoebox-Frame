#!/bin/bash
# SPDX-License-Identifier: MIT
# Do the tests of the photo store and of the rounds notice mistakes? Each one here is made in a copy of the program. Then one of the first random lives of test_invariants.c has to fail and say why.
# Some mistakes do harm only together with several faults in a certain order, and hardly any random life comes to that: for these the part of another test is named that has to fail.
#   mutants.sh [WORD]     only those with this word in their name.   LIVES=200: so many lives at most
cd "$(dirname "$0")" || exit 1
. ./limits.sh
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
CF="-std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-unused -fsanitize=address,undefined -fno-sanitize-recover=all -I../main"
into() { limited gcc $CF '-DRTC_DATA_ATTR=__attribute__((section("rtc")))' "${@:3}" -c "$2" -o "$T/$1.o"; }
into shipped ../main/proto_core.c -Dcrc32_update=crc32_shipped && into fast fast_crc.c && into store_core ../main/store_core.c && into show_core ../main/show_core.c || exit 1
for p in test_invariants test_store3 test_round; do into $p $p.c || exit 1; done
n=0
caught() {                                       # NUMBER FILE NAME [PROGRAM PART]
  local d=$T/$1 a=$T/store_core.o b=$T/show_core.o p=${4:-test_invariants} why
  into "$1/$2" "$d/$2.c" || { echo "DOES NOT COMPILE: $3"; return 1; }
  [ "$2" = store_core ] && a=$d/$2.o || b=$d/$2.o
  limited gcc $CF "$T"/{$p,shipped,fast}.o "$a" "$b" -o "$d/test" || return 1
  if [ $# = 3 ]; then timeout 1200 "$d/test" lives 0 "${LIVES:-200}" > "$d/out" 2>&1; why=$(grep -a -m1 '^BROKEN' "$d/out")
  else { timeout 1200 "$d/test" "$5" > "$d/out" 2>&1; } 2> /dev/null; why=$(grep -a -m1 '^REASON\|Assertion' "$d/out" | sed "s/^.*Assertion/$p $5:/"); fi
  if [ "$why" ]; then echo "  $3: ${why:0:170}"; else echo "NOT NOTICED: $3 $(tail -n 1 "$d/out")"; return 1; fi
}
mutant() {                                       # FILE NAME OLD NEW [PROGRAM PART]: what stands there, once, and what is put in its place
  local s a b
  [[ "$2" == *"$WORD"* ]] || return
  s=$(< "../main/$1.c"); a=${s%%"$3"*}; b=${s#*"$3"}; n=$((n + 1)); mkdir "$T/$n"
  [ "$a" != "$s" ] && [[ "$b" != *"$3"* ]] || { echo "NOT THERE EXACTLY ONCE: $2"; job false; return; }
  printf '%s%s%s\n' "$a" "$4" "$b" > "$T/$n/$1.c"
  job caught $n "$1" "$2" "${@:5}"
}
WORD=$1
# ---- the list ----
mutant store_core "a list that cannot be seen has never been there" 's->f.none_yet && !R.trace ? ST_ERR_NEW' '!R.trace ? ST_ERR_NEW'
mutant store_core "an old list of version 1.2 counts" '!s->f.at_least || n < s->f.at_least || silent_pairs' 'silent_pairs'
mutant store_core "silent pairs prove nothing" ' && silent_pairs(s, g, 0) <= (good_pairs(s) > 2);' ';'
mutant store_core "one of two pairs is enough" '<= (good_pairs(s) > 2);' '<= 1;' test_store3 behind
mutant store_core "the next pair is not asked" '(filled ? holds(s, r->from, g, g) : holds(s, next_pair(s, i / 2), 1, g - 1)) && ' ''
mutant store_core "an old list beside the new one is not noticed" 'i < ST_INDEX_SECTORS && !old' 'i < 0 && !old'
mutant store_core "only one copy of the list" 'if (!e) e = put_record(s, x ^= 1, seq, from);' ''
mutant store_core "the better sector is written over first" 'x = 2 * p + (b < a)' 'x = 2 * p + (b >= a)'
mutant store_core "a silent pair is written over without asking the others" 'bits(R.bad) < PAIRS - 2 && others_speak(s, p)' 'true' test_store3 unwritten
mutant store_core "with two pairs left, a silent one is written over" 'bits(R.bad) < PAIRS - 2 && others_speak(s, p)' 'others_speak(s, p)' test_store3 last_two
mutant store_core "a pair that shows only damaged older records is written over first" 'if (a < 2 && b < 2 && s->base' 'if (!a && !b && s->base' test_store3 half
mutant store_core "places never written prove something without the pair that is written over" ' && silent_pairs(s, s->index_seq, 0) <= 1;' ';' test_store3 unwritten
mutant store_core "a new list begins near the first one, although nobody has seen the old one" 'slots == SL_DIRTY && speak <= 2 && s->index_seq < UINT32_MAX / 2 ? (16 + rnd(s, 16)) * JUMP : JUMP' 'JUMP' test_store3 unseen
mutant store_core "a new list begins below the one that the settings know" 's->index_seq = s->f.at_least;' 's->index_seq = 0;' test_store3 unseen
mutant store_core "a list from before everything was deleted counts again" 's->index_seq < s->f.at_least ? ST_ERR_LOST : ring_in_order(s, best)' 'ring_in_order(s, best)' test_store3 hidden
mutant store_core "a list that counts for nobody any more is in the way of the new one" 'R.number[i] >= s->f.at_least && fetch(s, i)' 'fetch(s, i)' test_store3 hidden
mutant store_core "nobody can tell an emptied list from the one before" ' : s->index_seq) + JUMP;      // like a new list' ' : s->index_seq);      // like a new list' test_store3 noted
mutant store_core "a list is remembered before it is complete" 'return st_settled(s) && s->index_seq > from' 'return s->index_seq > from' test_store3 noted
mutant store_core "the numbers of the lists come to an end" 'speak <= 2 && s->index_seq < UINT32_MAX / 2' 'speak <= 2' test_store3 numbers
mutant store_core "a sector is condemned while reading does not work" 'if (!reading_works(s)) return ST_ERR_UNSURE;' '' test_store3 moment
mutant store_core "a record is not read back" ' && holds_record(s, sector)) {' ') {'
mutant store_core "sectors that prove nothing are left as they are" 'if (!filled && i / 2 == oldest) s->renew = true; else s->fill = true;' ''
mutant store_core "numbers of lists are used twice" '(s_number > s->index_seq ? s_number : s->index_seq) + 1' 's->index_seq + 1'
mutant store_core "a pair is left out without a new record for the others" 's->relic |= (uint16_t)(3u << 2 * pair);
    s->fill = true;' ''
# ---- the places ----
mutant store_core "ids begin with 1 again" 'uint32_t id = 1 + rnd(s, ID_MOST);' 'return 1; uint32_t id = 1;'
mutant store_core "a photo is erased before the list says so" 'if ((e = write_index(s))) return e;          // decided.' 'erase_slot(s, slot); if ((e = write_index(s))) return e;  //'
mutant store_core "erased without looking" 'if (blank && !refused)' 'if (!refused)'
mutant store_core "places are given up for a fault of the whole memory" 'if (own) { s->mark[slot]' 'if (true) { s->mark[slot]' test_store3 blame
mutant store_core "nobody is told that a header cannot be read" '} else if (!s->begun || s->id[slot] >= s->begun) *err = ST_ERR_UNSURE;' '}'
mutant store_core "a wrong picture is shown" 'if (!e && crc32_update(0, frame, ST_FRAME_BYTES) != m.crc) e = ST_ERR_VERIFY;' ''
mutant store_core "deleting everything forgets nothing" 'if (s->state[i] != SL_BLANK) set_state(s, i, SL_DIRTY);' ''
# ---- the rounds ----
mutant store_core "a photo that cannot be read is skipped after some misses" 'if (missed(s, s->round[i])) return true;' 'if (missed(s, s->round[i]) && s->miss[s->round[i]] < ST_MISSES) return true;'
mutant store_core "a photo that cannot be read has had its turn" 'round_move(s, i, s->count - 1);
}' 'round_move(s, i, s->seen++);
}'
mutant store_core "a new order is not used while mixed" 'memcpy(s->round, s->order, k * sizeof s->order[0]);' 'if (!s->shuffle) memcpy(s->round, s->order, k * sizeof s->order[0]);'
mutant store_core "a new order does not begin the round anew" 's->seen = k && s->glass.shown == s->id[s->order[0]];' ''
mutant store_core "after a new order the photo on the screen comes again" 's->seen = k && s->glass.shown == s->id[s->order[0]];' 's->seen = 0;'
mutant store_core "a round begins with the photo of before" 'if (last < 1 || s->id[s->round[0]] != s->glass.photo) return;' 'return;' test_round probes
mutant store_core "a new photo takes a turn away" 's->seen + (int)rnd(s, (uint32_t)(s->count - s->seen))' '(int)rnd(s, s->count)'
mutant store_core "a deleted photo stays in the history" 'if (s->hist[k] == slot) hist_drop(s, k);' '{ }'
mutant store_core "a deleted photo takes a turn away" 'if (i < s->seen) s->seen--;' ''
mutant store_core "mixing goes on after it was switched off" 'if (at >= s->seen + k) round_move(s, at, s->seen + k++);' '(void)at, (void)r;'
mutant store_core "a drawing that did not succeed counts" 'if (!ok) {                                   // nobody' 'if (!ok && !g->photo) {  //'
mutant show_core "a drawing of before is taken for this one" 'g->flight == w->flight && g->no == w->no' 'g->flight == w->flight' test_round kept
mutant show_core "the end of a drawing is forgotten before it is safe" '} else if (st_settle(w->st)) return false;' '}' test_round kept
mutant show_core "one photo that cannot be read stops the search" 'st_missed(s, *id);
    }' 'st_missed(s, *id); break;
    }'
mutant show_core "the first photo of a new round is repeated though others came first" ' || (how == HOW_FIRST && st_open(w->st))' ''
mutant show_core "a photo from before a new order is repeated" 'how == HOW_ONCE || ' ''
mutant show_core "steps from before a new order count" 'if (w->orders != s->orders) w->steps = 1;' ''
[ $n != 0 ] || { echo "none of them has \"$WORD\" in its name"; exit 1; }
jobs_done && echo "ALL $n MISTAKES NOTICED"
