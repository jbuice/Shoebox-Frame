# SPDX-License-Identifier: MIT
# Fifth review, the settings and the proof that a new version works (F1, F4, F5, F8); to be sourced by tests/on_old_code.sh. The stories in fw/test/test_review5.c (what the reviewer has seen) and test_trouble.c (all
# that lies around it), with settings.c, guard.c and what belongs to them of 1.4.0 and of today, on the same simulated flash. In each line of the tables: the finding, the part of that program, and what it has to
# say on 1.4.0.
settings5() {
  objects() ( cd fw/test && . ./parts.sh && cc=(limited gcc -std=gnu11 -O2 -g -Wall -Wextra -Werror -Istubs) && parts "$T/$1.o" "$2" "" -O2 && "${cc[@]}" -Dcrc32_update=crc32_shipped -c "$2/proto_core.c" -o "$T/$1.p.o" &&
    "${cc[@]}" -c fast_crc.c -o "$T/$1.f.o" && for t in review5 trouble; do "${cc[@]}" "${@:3}" test_$t.c "$T/$1.o" "$T/$1.p.o" "$T/$1.f.o" -o "$T/$t$1" || return 1; done )
  job into "$T/cc14" objects _then "$T/r4/fw/main" -DV14; job into "$T/cc15" objects _now ../main; jobs_done; ready cc14 cc15 || return
  review5_test() { timeout 600 "$T/review5_$1" "$2"; }
  judged5 review5_test <<'E'
F1|saving|place 0 stops answering at access 26 of a saving, that is said to be refused, and the interval is shown as 7200\. after a wake-up it is 3600
F4|quorum|no place can be erased, one is empty; the new version is kept, and of 40 changes of the owner 0 are saved
F5|readgap|place 0 can only not be read \(0\), and it is erased 6 times
F8|lasting|place 0 takes nothing \(0\), nothing else is wrong, and change 1 is refused at once
E
  trouble_test() { WHERE=124 timeout 600 "$T/trouble_$1" "$2"; }              # with two or three places in trouble at the same time: fw/test/trouble.sh
  judged5 trouble_test <<'E'
F1|saving|The answer is "not saved", and the frame says: every 7200 s\. After a restart, and nobody has changed anything, it says: every 0 s
F4|trial|no place can be erased, and the new version stays\. Of 5 changes that somebody makes then 0 are saved
F5|outage|It has been erased 6 times, and does not hold any more what it held\. .*nobody knows the settings any more
F8|worn|Of 300 changes, with a restart after each, 0 are saved\. That place has been erased [0-9]+ times
E
}
