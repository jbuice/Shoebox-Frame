# SPDX-License-Identifier: MIT
# Fifth review, the settings and the proof that a new version works (F1, F4, F5, F8); to be sourced by tests/on_old_code.sh. The stories in fw/test/test_trouble.c, with settings.c, guard.c and what belongs to them
# of 1.4.0 and of today, on the same simulated flash. In each line of the table: the finding, the part of that program, and what it has to say on 1.4.0.
settings5() {
  linked() ( cd fw/test && . ./parts.sh && cc=(limited gcc -std=gnu11 -O2 -g -Wall -Wextra -Werror -Istubs) && parts "$T/$1.o" "$2" "" -O2 && "${cc[@]}" -Dcrc32_update=crc32_shipped -c "$2/proto_core.c" -o "$T/$1.p.o" &&
    "${cc[@]}" -c fast_crc.c -o "$T/$1.f.o" && "${cc[@]}" "${@:3}" test_trouble.c "$T/$1.o" "$T/$1.p.o" "$T/$1.f.o" -o "$T/$1" )
  job into "$T/cc14" linked settings_then "$T/r4/fw/main" -DV14; job into "$T/cc15" linked settings_now ../main; jobs_done; ready cc14 cc15 || return
  settings_test() { PLACES=124 timeout 600 "$T/settings_$1" "$2"; }           # with two or three places in trouble at the same time: fw/test/settings.sh
  judged5 settings_test <<'E'
F1|saving|The answer is "not saved", and the frame says: every 7200 s\. After a restart, and nobody has changed anything, it says: every 0 s
F4|trial|no place can be erased, and the new version stays\. Of 5 changes that somebody makes then 0 are saved
F5|outage|It has been erased 6 times, and does not hold any more what it held\. .*nobody knows the settings any more
F8|worn|Of 300 changes, with a restart after each, 0 are saved\. That place has been erased [0-9]+ times
E
}
