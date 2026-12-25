#!/bin/bash
# SPDX-License-Identifier: MIT
# The programs that the reviewer has written for the fifth review, and the random lives that are named in it, once more: on version 1.4.0, which was looked at, and on this one, with both results side by side.
#   tests/reviewer_probes5.sh [NAME...]      --list: all names, and which of the reviewer's files belong to each
#   PROBES4=FOLDER                           where they are, if not in review_fix4/out
# They are no part of the project and not in git. Nothing is written into the reviewer's folder: they are copied. On 1.4.0 they run as they were left, and have to show again what the review found, with the words that
# belong to it. Here they have to come to their end without showing it. Where an interface has changed, change() does so in the copy; every one of its lines says why (tests/old/probes.sh).
# Everything else is a failure: another exit code than expected, and a file of the reviewer's that nobody has put into this table.
# A life is made of chance and of what the frame answers. So the same number is the same life only as long as both versions do the same. What a life has shown is therefore in a small program or a test of its own, too.
# Each life runs three times: on 1.4.0 with the judge of that time; on 1.4.0 with the judge of today, who has to say the same, so nobody has made him kinder; and on this version.
TABLE='
saving    | saving.c                                                 | one sector stops answering in the middle of a saving: "not saved", and after the next start the new settings are there (F1)
quorum    | quorum.c                                                 | on trial with one sector missing, and not one can be erased: the version keeps itself, and then takes no settings (F4)
readgap   | readgap.c                                                | a sector that could only not be read is erased again and again, and its good copy is gone when another one needs it (F5)
lasting   | lasting.c                                                | one sector takes nothing: with cold starts every saving is refused, and each start erases once more (F8)
wake      | wake.c                                                   | a crash after a long sleep makes time awake of it, and after a row of crashes no picture comes any more (F7)
held      | held.c                                                   | when the 30 s are over that a frame holds still, it draws (F3, seen from the frame)
savecheck | savecheck.mjs                                            | the owner'"'"'s copy is deleted when it cannot be opened, read or compared at once (F6)
timing    | timing.mjs                                               | in its loader without a watchdog: refused, or switched off before the reset (F2); taken there after its 30 s are over (F3)
life-600  | (life 600 of fw/test/board/test_chance.c)                | crashes at every start for some seconds, and nobody at the button: no picture comes any more (F7)
life-666  | (life 666)                                               | one sector could not be read for hours, then one wrong bit in another one: nobody knows the settings (F5)
life-1038 | (life 1038)                                              | trouble in all three sectors, partly at the same time, and one wrong bit: nobody knows the settings. Here a frame may say that, but nothing else
life-1311 | (life 1311)                                              | the settings are other ones than those that were confirmed (F1)
life-1334 | (life 1334)                                              | one sector takes nothing: no settings can be saved, days later (F8)
life-20229 | (life 20229)                                            | 9051 s awake on battery in a day, most of them light sleep (P1)
'
OTHERS=' checkresults.py env.sh reproduce.sh '       # how the reviewer has run our tests, and these programs
cd "$(dirname "$0")/.." || exit 1
. fw/test/limits.sh; . tests/old/probes.sh; HERE=$PWD; R4=0b73c45; WAS=1.4.0; bad=0

root() { if [ "$1" = now ]; then echo "$HERE"; else echo "$T/then/work"; fi; }
# settings.c, guard.c and what belongs to them on a simulated flash, with a program of the reviewer's around the test of that version
core() {
  local t=$T/$1
  (cd "$(root "$1")/fw/test" && . ./limits.sh && . ./parts.sh && { [ -f "$t/fw.o" ] || parts "$t/fw.o" ../main '' -O1 -fsanitize=undefined -fno-sanitize-recover=all; } &&
    limited gcc -std=gnu11 -O1 -g -Istubs -fsanitize=undefined -fno-sanitize-recover=all "$t/$2" "$t/fw.o" ../main/proto_core.c -o "$t/$name") && limited timeout 300 "$t/$name"
}
# The whole firmware on the simulated board. One is built after the other: each of them starts as many compilers as this computer may
built() { local t; for t in then now; do STORY="$T/$t/$1" bash "$(root $t)/fw/test/board/build.sh" "$T/$t/$name" || { echo "FAILED: $1 cannot be built for \"$t\""; bad=1; return 1; }; done; }
on_board() { (cd "$T/$1" && limited timeout 300 "./$name"); }
script() { (cd "$T/$1" && timeout 400 node "$2"); }

saving() { pair core saving.c; shows 'sector0 offline from call 2[6-9]; .* save=0 known=1 says=7200 gen=4; clean restart known=1 says=0 gen=5' '.'; }
quorum() {
  pair core quorum.c; shows '^absent=0 all_erases_fail=1 .* kept=1 .* saves=0/5
^absent=1 all_erases_fail=1 .* kept=1 .* saves=0/5
^absent=2 all_erases_fail=1 .* kept=1 .* saves=0/5' '^absent=2 all_erases_fail=1'
  demand '^absent=.* all_erases_fail=1 attempts=[1-9][0-9]* kept=0 ' 4 "a version that can erase nothing does not stay, whichever sector is missing"
  demand '^absent=.* all_erases_fail=0 .* kept=1 .* saves=5/5 loaded=1' 4 "a version that can erase stays, whichever sector is missing, and then takes settings"
}
readgap() {
  pair core readgap.c; shows '^read_mode=0 between=0 flip=1 first_ok=1 second_sector_erases=6 content_changed=1 final_ok=0 gen=0
^read_mode=1 between=0 flip=1 first_ok=1 second_sector_erases=6 content_changed=1 final_ok=0 gen=0
^read_mode=2 between=0 flip=1 first_ok=1 second_sector_erases=6 content_changed=1 final_ok=0 gen=0
^read_mode=3 between=0 flip=1 first_ok=1 second_sector_erases=6 content_changed=1 final_ok=0 gen=0
^read_mode=4 between=0 flip=1 first_ok=1 second_sector_erases=6 content_changed=1 final_ok=0 gen=0' '^read_mode=4 between=1 flip=1'
  demand '^read_mode=[0-4] .* second_sector_erases=0 content_changed=0 ' 15 "a sector that could only not be read is as it was"
  demand '^read_mode=.* final_ok=1 ' 18 "the settings are known in each of these cases"
}
lasting() {
  pair core lasting.c; shows '^cold=0 later_starts=3 saved=0 loaded=1 interval=7200 sector0_erases=36
^cold=1 later_starts=7 saved=0 loaded=1 interval=7200 sector0_erases=106' '^cold=1 '
  demand '^cold=[01] later_starts=0 saved=1 loaded=1 interval=3600 ' 2 "with two sectors that work everything is saved at once, whether the starts are cold or not"
}
wake() {
  built wake.c && pair on_board; shows '^crash_mode=2 extras=0 draws=0 from 3400s through 46600s
^crash_mode=2 extras=1 draws=0 from 3400s through 46600s
 0\.34:0:7232\.1 60\.03:0:3465\.1 65\.09:0:7232\.1' '^ 0\.03:'
}
held() {
  built held.c && pair on_board; SAME="a frame that is asked to hold still does so for 30 s, and then goes on with its own work. That the page takes it into its loader only within that time is what \"timing\" shows" \
    shows '^elapsed=31\.[0-9]+ held=0 drawing=1 powered=1 starts_since_hold=1' '^elapsed=51'
}
savecheck() {
  told() { (set -o pipefail; script "$@" 2>&1 | tr -d '\n' | sed 's/  */ /g; s/}/}\n/g'); }      # each case in one line
  pair told savecheck.mjs; shows "cause: 'cannot-reopen', closed: true, removed: true, identicalAtRemove: true, accepted: 0
cause: 'cannot-read', closed: true, removed: true, identicalAtRemove: true, accepted: 0
cause: 'write-refused', closed: false, removed: true" "cause: 'write-refused'"
}
timing() {
  pair script timing.mjs; shows '^refused The watchdog of the chip could not be set\. It is off\. Going on\.
^refused after 2160 simulated s, loader true timer seconds 0 bites 0
^finish-gap after 2160 simulated s, loader true timer seconds 0 bites 0
^late-open .*"leaseRemaining":-[0-9]+,"heldRemaining":-[0-9]+,"drawing":true\},"loader":true' '.'
}

# The lives. What they say in the end is enough here
lives() {
  [ ! -x "$T/now/chance" ] || return 0
  STORY=test_chance.c bash "$T/then/work/fw/test/board/build.sh" "$T/then/chance" && STORY=test_chance.c bash fw/test/board/build.sh "$T/now/chance" && STORY=test_chance.c bash fw/test/board/build.sh "$T/now/chance-then" "$T/then/work/fw/main" ||
    { echo "FAILED: the lives cannot be built"; exit 1; }
}
lived() {
  local n=${name#life-} said='REASON|FAILED:|^CHANCE|^chance|^ *[0-9]+: [0-9]+ photos of|worst day'; lives
  one() { (set -o pipefail; limited timeout 600 "$T/$1" $n $n 2>&1 | grep -aE "$said"); }
  job into "$T/then/$name" one then/chance; job into "$T/now/$name" one now/chance; job into "$T/now/judge" one now/chance-then; jobs_done
}
judge() { grep -aqE -- "$1" "$T/now/judge.log" && [ "$(cat "$T/now/judge.rc")" = 1 ] && echo "   the judge of today says the same about 1.4.0" || { echo "-> FAILED: the judge of today does not find that in 1.4.0 any more:"; sed 's/^/   /' "$T/now/judge.log" | cut -c1-250; bad=1; }; }
life() { lived; shows "$1" "^chance: 0 failures in 1 lives of a frame$" 1; judge "$1"; }      # what it says on 1.4.0
life-600() { life 'REASON every 7200 s another picture, but in 21600 s in which nobody was there and nothing went wrong only 0 came'; }
life-666() { life 'REASON nothing goes wrong any more, but not all is well: .*"settings_ok":false,"settings_gen":0'; }
life-1038() {
  local unknown='REASON nothing goes wrong any more, but not all is well: .*"settings_ok":false,"settings_gen":0'; lived
  # That nobody knows them any more is an honest answer here, and allowed: but only that one, and nothing else may go wrong
  if [ "$(cat "$T/now/$name.rc")" = 1 ] && [ "$(grep -a REASON "$T/now/$name.log" | grep -avcE "$unknown|REASON the program itself died: status 256,")" = 0 ]; then
    SAME="the faults of its three sectors overlap in this life. The frame says that nobody knows its settings, and names no others" shows "$unknown" '^CHANCE: 1 of 1 lives FAILED$' 1 1
  else shows "$unknown" "^chance: 0 failures in 1 lives of a frame$" 1; fi; judge "$unknown"
}
life-1311() { life 'REASON the frame names other settings than the ones that were confirmed: interval 0 shuffle 1 mark 0'; }
life-1334() { life 'REASON it takes no settings, although nothing goes wrong any more: 6'; }
life-20229() { life 'REASON awake on battery for 9051 s in a day'; }

asked_for "$@"
PROBES4=$(cd "${PROBES4:-review_fix4/out}" 2> /dev/null && pwd) && [ -f "$PROBES4/saving.c" ] || { echo "The reviewer's programs are not here (PROBES4=FOLDER says where they are). NOT RUN"; exit 2; }
git cat-file -e "$R4^{commit}" 2> /dev/null || { echo "This copy of the project has no history, so version $WAS is not here. NOT RUN"; exit 2; }
bash fw/test/nvs_lib.sh > /dev/null || exit                # most of them run on the simulated board
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
for t in then now; do mkdir "$T/$t" && cp "$PROBES4"/*.{c,mjs} "$T/$t/" || exit 1; done
mkdir "$T/then/work" && git archive $R4 | tar -x -C "$T/then/work" && ln -s "$HERE/web/node_modules" "$T/then/work/web/node_modules" && ln -s "$HERE" "$T/now/work" || exit 1
mkdir -p fw/build-host && ln -s "$HERE/fw/build-host" "$T/then/work/fw/build-host" || exit 1
for f in "$PROBES4"/*.{c,mjs,sh,py}; do grep -qF " $(basename "$f") " <<< "$OTHERS $TABLE" || { echo "FAILED: the reviewer's program $f belongs to no name in the table"; bad=1; }; done
set -- ${*:-$(names)}; for name; do "$name"; done; the_end "$@"
