# SPDX-License-Identifier: MIT
# Fourth review, the settings and the proof that a new version works; to be sourced by tests/on_old_code.sh. The stories in fw/test/test_review4.c, with settings.c and guard.c of 1.3.0
# (on ESP-IDF's own storage library, as on the frame) and with today's. In each line: the part, and what it has to say on 1.3.0.
settings4() {
  local lib p words
  lib=$(bash fw/test/nvs_lib.sh) || { bad=1; return; }
  linked() ( cd fw/test && . ./parts.sh && parts "$T/$1.o" "$2" "" -O1 && limited gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-unused-parameter -Istubs "${@:3}" -o "$T/$1" )
  job into "$T/cc13" linked settings13 "$T/r3/fw/main" -DV13 test_review4.c "$T/settings13.o" ../main/proto_core.c "$lib" -lstdc++
  job into "$T/cc14" linked settings14 ../main test_review4.c "$T/settings14.o" ../main/proto_core.c; jobs_done
  for p in cc13 cc14; do [ "$(cat "$T/$p.rc")" = 0 ] || { cat "$T/$p.log"; bad=1; return; }; done
  while IFS='|' read -r p words; do
    into "$T/a" timeout 300 "$T/settings13" "$p"; into "$T/b" timeout 300 "$T/settings14" "$p"
    verdict "test_review4 $p" "^REASON $words" "$(cat "$T/a.rc")" "$T/a.log" "$(cat "$T/b.rc")" "$T/b.log" "1.3.0   " "today   "
  done <<'E'
blank|Q1 settings: every sector looks blank, and the frame says that its settings are in order
bits|Q5: bits [0-9]+ and [0-9]+ of sector [0-9] are wrong, and the frame takes interval 86400, name ""
streak|Q6 streak: .* and the version is kept at [0-9]+ ms, after [0-9]+ ms without a fault instead of 500
late|Q6 deadline: kept at 100[0-9]+ ms, after 10 seconds
proof|Q6 proof: no sector can be erased, and the version is kept
refused|Q7: the flash fails from access [0-9]+ of a saving on. It is said not to be saved, .* after the next start it is 3600
E
}
