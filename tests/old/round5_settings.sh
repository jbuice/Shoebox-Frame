# SPDX-License-Identifier: MIT
# Fifth review, the settings and the proof that a new version works (F1, F4, F5, F8); to be sourced by tests/on_old_code.sh. The stories in fw/test/test_review5.c, with settings.c, guard.c and what belongs to them
# of 1.4.0 and of today, on the same simulated flash. In each line of the table: the finding, the part of that program, and what it has to say on 1.4.0.
settings5() {
  linked() ( cd fw/test && . ./parts.sh && parts "$T/$1.o" "$2" "" -O1 && limited gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-unused-parameter -Istubs "${@:3}" test_review5.c "$T/$1.o" ../main/proto_core.c -o "$T/$1" )
  job into "$T/cc14" linked settings_then "$T/r4/fw/main" -DV14; job into "$T/cc15" linked settings_now ../main; jobs_done; ready cc14 cc15 || return
  settings_test() { timeout 300 "$T/settings_$1" "$2"; }
  judged5 settings_test <<'E'
E
}
