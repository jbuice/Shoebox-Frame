#!/bin/bash
# SPDX-License-Identifier: MIT
# Do the tests of the settings notice mistakes? Each one here is made in a copy of three_core.c: a rule is left out, or is another one. Then the part of the test that is named has to fail, and its reason
# is shown. (The rules that the model has as well are left out there too, one after the other: model/run.sh)
#   settings_mutants.sh [WORD]     only those with this word in their name
cd "$(dirname "$0")" || exit 1
. ./limits.sh
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
CF="-std=gnu11 -g -O2 -Wall -Wextra -Werror -Wno-unused -Wno-misleading-indentation -Wno-empty-body -Istubs -I. -I../main"
MODEL="-std=gnu11 -O2 -Wall -Wextra -Wno-unused -I. -I../main"
ram() { local s o=(); for s in .bss .data .data.rel.local .data.rel; do o+=(--rename-section "$s=fw_ram,alloc,load,contents,data"); done; objcopy "${o[@]}" "$1"; }          # see parts.sh
one() { limited gcc $CF -Wno-unused-parameter -Dabort=sim_abort "${@:3}" -c "$2" -o "$1" && ram "$1"; }           # OUT FILE [options]: a part of the firmware
for p in 15 8; do
  for f in settings note guard; do job one "$T/$f.$p" ../main/$f.c -DTHREE_PAGES=$p; done
  job limited gcc $CF -DTHREE_PAGES=$p -c test_lives.c -o "$T/lives.$p"
done
job limited gcc $MODEL -c test_model.c -o "$T/model.15"; job limited gcc $MODEL -DSHORT -DTHREE_PAGES=8 -c test_model.c -o "$T/model.8"
job limited gcc $CF -c test_settings.c -o "$T/test_settings"
job limited gcc $CF -Dcrc32_update=crc32_shipped -c ../main/proto_core.c -o "$T/shipped"; job limited gcc $CF -c fast_crc.c -o "$T/fast"; job limited gcc $CF -c ../main/proto_core.c -o "$T/proto"
jobs_done || exit 1
n=0
caught() {                                       # DIR NAME PROGRAM ARGUMENTS
  local d=$1 p=15 o why; [[ $3 == *8 ]] && p=8
  local extra=(); [ "$3" = bounds ] && extra=(-fsanitize=bounds -fno-sanitize-recover=all -Wno-array-bounds -Wno-stringop-overflow -Wno-aggressive-loop-optimizations)
  case $3 in
  ones) mkdir "$d/test" && cp test_ones.c "$d/test/" && mkdir "$d/main" && cp ../main/*.h "$d/main/" && cp "$d/three_core.c" "$d/main/" && limited gcc $CF "$d/test/test_ones.c" "$T/proto" -o "$d/test/it" ;;
  model*) limited gcc $MODEL -DTHREE_PAGES=$p -c "$d/three_core.c" -o "$d/o" && limited gcc "$T/model.$p" "$d/o" "$T/proto" -o "$d/it" ;;
  *) o="$T/test_settings"; [[ $3 == lives* ]] && o="$T/lives.$p"
     one "$d/o" "$d/three_core.c" -DTHREE_PAGES=$p "${extra[@]}" && limited gcc "${extra[@]}" "$o" "$d/o" "$T"/{settings,note,guard}.$p "$T/shipped" "$T/fast" -o "$d/it" ;;
  esac || { echo "DOES NOT COMPILE: $2"; return 1; }
  [ "$3" = ones ] && set -- "$1" "$2" "test/it" || set -- "$1" "$2" it "${@:4}"
  if (ulimit -v 3000000; timeout 600 "$d/$3" "${@:4}") > "$d/out" 2>&1; then echo "NOT NOTICED: $2 $(tail -n 1 "$d/out" | cut -c1-200)"; return 1; fi
  why=$(grep -a -m1 'REASON\|FAILED\|NOT ALIKE\|WRONG\|Assertion\|runtime error\|and there are' "$d/out" | sed 's/^.*runtime error/runtime error/'); echo "  $2: ${why:-$(tail -n 1 "$d/out")}" | cut -c1-420
}
mutant() {                                       # NAME OLD NEW PROGRAM [ARGUMENTS]: what stands there, once, and what is put in its place. PROGRAM: settings, the same with its arrays checked: bounds, lives or lives8, model or model8, ones
  local s a b d
  [[ "$1" == *"$WORD"* ]] || return
  s=$(< ../main/three_core.c); a=${s%%"$2"*}; b=${s#*"$2"}; n=$((n + 1)); d=$T/$n; mkdir "$d"
  [ "$a" != "$s" ] && [[ "$b" != *"$2"* ]] || { echo "NOT THERE EXACTLY ONCE: $1"; job false; return; }
  printf '%s%s%s\n' "$a" "$3" "$b" > "$d/three_core.c"
  job caught "$d" "$1" "${@:4}"
}
WORD=$1
# ---- whose settings they are: the mark, another one whenever the owner starts over ----
mutant "a copy that never got its seal says whose settings a place has" 'if (q->sealed || !v->word) v->from = q->from;' 'v->from = q->from;' settings later now
mutant "what was said before the owner started over is laid beside the numbers of now" 'if (q->sealed && v->good && q->from != v->from) { v->given = v->proof = 0; memset(v->since, 0, sizeof v->since); }' '' settings later now
# ---- a reading that fails, and cells that are undecided ----
export PLACE=1 STARTS=300 EVERY=8 FROM=1
mutant "a reading that fails now and then is not told from undecided cells" 't->flaky[p] = differs && t->holds[p] && !(open & no) && wavers(t, p);' 't->flaky[p] = false;' settings blind
mutant "every cell that says two different things stands for a reading that fails" 'pages += 8 * seldom > often;' 'pages += 4 * !!(seldom + often);' settings halted
STARTS=4 mutant "a place whose reading fails is renewed" 'if (t->flaky[V]) return;' '' settings blind
STARTS=4 mutant "a place whose reading fails gets its text" ' && !t->v[p].old && !t->flaky[p]) reads(t, p);' ' && !t->v[p].old) reads(t, p);' settings blind
STARTS=4 mutant "a place whose reading fails counts as in order" 'is_clean(t, p) && !t->flaky[p] && t->now.tries[p] < THREE_TRIES' 'is_clean(t, p) && t->now.tries[p] < THREE_TRIES' settings blind
mutant "a place whose reading fails is good enough for the proof" 't->v[V].silent || t->flaky[V] || ' 't->v[V].silent || ' settings halted
mutant "what an erase has left of a page of zeros looks like an entry" ' <= 16 && ones(b + ENTRY, SEAL - ENTRY) >= 6 * (SEAL - ENTRY);' ' <= 16;' ones
mutant "an entry with one wrong bit does not look like one" '(new < old ? new : old) <= 16 &&' '(new < old ? new : old) <= 0 &&' settings blind
mutant "each of the sixteen readings is of the same kind" 'k & 1 ? 4 + 16 * k : 0' '0' settings blind
mutant "the text is enough, whatever else is in the last page" '    if (!blank(b + n, (uint32_t)(TEXT - n))) return 0;
' '' settings blind
mutant "zeros are read back only twice" 'k <= (proof ? 2 : 16)' 'k <= 2' settings undecided
mutant "zeros are read back in noise" ' && 8 * THREE_PAGE - ones(some, sizeof some) >= 16 + (16 * THREE_PAGE >> k);' ';' model 7000 7040
mutant "zeros of the proof need not be firm" 'k <= (proof ? 2 : 16)' 'k <= 16' settings halted
mutant "the last page is asked, whatever it looks like" '(!memcmp(one, some, sizeof one) && (t->holds[p] || as_left(p, one) || !memcmp(one, one + 1, sizeof one - 1))) || ones(one + n, n) < CERTAIN' 'false' settings blind
mutant "the last page is asked, though it is the same byte over and over" ' || !memcmp(one, one + 1, sizeof one - 1)))' '))' settings blind
mutant "the last page is asked, though the place has something like an entry" '(t->holds[p] || as_left(p, one) ||' '(as_left(p, one) ||' settings blind
mutant "the last page is asked in noise" ' || ones(one + n, n) < CERTAIN) return false;' ') return false;' settings blind
mutant "a last page that is damaged for good keeps a place out" '(!memcmp(one, some, sizeof one) && (t->holds[p] || as_left(p, one) || !memcmp(one, one + 1, sizeof one - 1)))' '!memcmp(one, some, sizeof one)' settings undecided
mutant "no last page is ever asked" 'if (*n >= many) return gives_way(t, p);' '' settings undecided
mutant "an undecided last page is reason enough to go back" '(!t->v[V].good && !reads(t, V) && !gives_way(t, V))' '(!t->v[V].good && !reads(t, V))' settings halted
mutant "the proof takes over what one reading has shown" 'if (!(have = q.is == GOOD && same(&is, &t->now))) continue;' 'have = true;' settings halted
mutant "the last page counts as one for entries" '} else if (agree && i != TEST) g[i].is = BLANK;' '} else if (agree) g[i].is = BLANK;' bounds undecided
mutant "of a piece that is no whole number of words the end is not counted" ' while (n--) k += __builtin_popcount(*b++); return k; }' ' return k; }' ones
# ---- what was told last, and the same number twice ----
mutant "what was told last is not found again" 'if (!t->known && remembered(t, w)) { t->known = THREE_OPEN; t->recalled = true; }' '' settings ends
mutant "what is from before the owner started over passes for what was told last" ' && origin(e) == k->from' '' settings later
mutant "what only the memory knows is not written down on one place alone" '    if (remembered(t, &t->now) && (shows(t, U) || reads(t, U))) return true;' '' settings ends
mutant "a place is erased on the word of the memory alone" 't->known = THREE_OPEN; t->recalled = true;' 't->known = THREE_OPEN;' settings ends
mutant "two entries of the same number with the same settings are a riddle" '!same_content(&v[p].w, &v[hi].w)' '!same(&v[p].w, &v[hi].w)' settings ends
mutant "of entries with the same number the first one counts, settled or not" 'if (k > best) {' 'if (best < 0) {' settings ends
mutant "the only one that counts takes nothing, and the other one is erased all the same" '    if (t->dull[O]) return;
' '' settings ends
mutant "the proof reads the new entry back only twice" 'r < 2 * LOOKS' 'r < 2' settings halted
mutant "the numbers that were tried are forgotten" 'return 1 + (top > t->kept->tried ? top : t->kept->tried);' 'return 1 + top;' model 7000 7040
jobs_done && echo "all $n mistakes are noticed"
