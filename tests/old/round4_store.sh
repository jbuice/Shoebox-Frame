# SPDX-License-Identifier: MIT
# Fourth review, the photo store and the rounds; to be sourced by tests/on_old_code.sh. The parts of fw/test/test_store_review4.c, with the store and the rounds of 1.3.0 and with today's,
# on the same simulated flash. In each line: the finding, the part, and what it has to say on 1.3.0.
store4() {
  local q p words
  mkdir -p "$T/s13/test" && cp -r "$T/r3/fw/main" "$T/s13/main" && cp fw/test/simflash.h fw/test/test_store_review4.c "$T/s13/test/" || { bad=1; return; }
  stored() { limited gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all "${@:3}" "$2/test/test_store_review4.c" "$2"/main/{store_core,show_core,proto_core}.c -o "$T/$1"; }
  job into "$T/cc13" stored store13 "$T/s13" -DV13; job into "$T/cc14" stored store14 fw; jobs_done
  for p in cc13 cc14; do [ "$(cat "$T/$p.rc")" = 0 ] || { cat "$T/$p.log"; bad=1; return; }; done
  while IFS='|' read -r q p words; do
    into "$T/a" timeout 300 "$T/store13" "$p"; into "$T/b" timeout 300 "$T/store14" "$p"
    verdict "$q test_store_review4 $p" "^REASON $words" "$(cat "$T/a.rc")" "$T/a.log" "$(cat "$T/b.rc")" "$T/b.log" "1.3.0   " "today   "
  done <<'E'
Q1|cleared|three photos deleted, then one start at which the list read as blank: [1-3] of them are in the list again
Q1|cleared_12|version 1.2 had deleted six photos, and its newest list read as blank once: 6 of them are in the list again, 6 as they were
Q2|quick|while photo 3 cannot be read photo 1 comes a second time
Q10|order|rounds are mixed, and the owner has sent the order [0-9 ]+: photo number 1 of it is
Q11|number|the list was lost, everything deleted, and again: photo 2 and photo 3 have got the same number, 1000001
Q11|header|the header of a photo read as blank once, and the photo has been erased
E
  # every part of the program has to be in this table
  diff <("$T/store14" list | sort) <(sed -n '/<<.E.$/,/^E$/s/^Q[0-9]*|\([a-z_0-9]*\)|.*/\1/p' tests/old/round4_store.sh | sort) || { echo "these parts are not in both: the program, and the table here"; bad=1; }
}
