#!/bin/bash
# SPDX-License-Identifier: MIT
# The programs that the reviewer has written, once more: on version 1.3.0, which was looked at in the fourth review, and on this one, with both results side by side.
#   tests/reviewer_probes4.sh [NAME...]      --list: all names, and which of the reviewer's files belong to each
#   PROBES=FOLDER, PROBES3=FOLDER            where those of the fourth review and of the third one are, if not in review_fix3/out and review_r3/out
# They are no part of the project and not in git. Nothing is written into the reviewer's folders: they are copied. On 1.3.0 they run as they were left, with the reviewer's own changes to the simulated chip, and have
# to show again what the review found. Here they have to come to their end without showing it. Where an interface has changed, change() does so in the copy; every one of its lines says why. Where
# nothing is left that one of them could talk to, in_place() names the tests of this version that take its place, and runs them.
# Everything else is a failure: another exit code than expected, also of a single program among many, and a file of the reviewer's that nobody has put into this table.
TABLE='
hold       | hold.c                                                                            | the computer goes while a photo cannot be read (Q8)
unplug     | unplug.c                                                                          | the computer goes earlier, or while the panel hangs: the review had nothing to say against that
idle       | idle.c                                                                            | how long it is awake after the computer has gone (Q8)
rapid      | rapid.c                                                                           | a photo comes again before all others, after three quick presses (Q2)
extended   | extended.c                                                                        | 404 photos deleted, and quick presses in one wake: the review had nothing to say against that
low        | verify/low.c                                                                      | 3.3 V, a day with 0, 24 and 48 presses: the documents promised less than that (15 s a day)
readback   | verify/readback.c verify/chip.c verify/build-model.sh                             | deleted photos are back when the list reads as blank (Q1); a frame that cannot arm its wake-ups is awake for good (Q8)
bits       | verify/cfg-info.c verify/cfgchip.c verify/build-cfg.sh                            | two wrong bits: other settings than the ones of the owner, and the frame says that they are in order (Q5)
migration  | verify/mig-read.c verify/migchip.c verify/build-mig.sh                            | everything was deleted under 1.2.0. After the update, with a list that reads as blank, the photos are back (Q1)
combined   | verify/combined.c                                                                 | the first form of readback: it does not read the photos that are back (Q1, Q8)
board-settings | verify/board-settings.c                                                       | the first form of bits: it does not ask the frame before it reads the answer, so it has no time in it (-999) and shows nothing
migrate-clear | verify/migrate-clear.c                                                         | the first form of migration: it ends at a check of its own that was wrong, after the photos have come back (Q1)
proof      | proof.mjs                                                                         | a start record is taken for the proof that a program works, and the only good one is erased (Q3)
settings   | cfgx.c cfgx-extra.c cfgx-clock.c cfgx-run.sh                                      | other settings than the ones of the owner, the proof of a new version, a saving that fails (Q5, Q6, Q7)
store      | storex.c                                                                          | a list that is inferred, an older one that takes the place of the newest, a number given twice (Q1, Q11)
orders     | verify/orders.c                                                                   | a new order while the photos are mixed does not begin with its first one (Q10)
turns      | turns.mjs                                                                         | the same picture sent upright is called sent, and is not on the frame (Q9)
drawcheck  | drawcheck.mjs                                                                     | the page resets a frame that draws (Q4)
battery    | (none: our tools/battery_estimate.py, which was run)                              | what the limits of the program come to was called the most that can happen
rotation   | probe.c                                                                           | third review: rounds, unreadable photos, damaged lists
more       | more.c                                                                            | third review: the same, continued
batch      | batch.c batch.h                                                                   | third review: a full frame, "previous" six times
installer  | installer-probe.mjs                                                               | third review: damaged copies, start records that say nothing
receipt    | receipt-probe.mjs                                                                 | third review: the note about the copy is torn
upload     | upload-probe.mjs                                                                  | third review: answers that get lost or make no sense
media      | media-probe.mjs                                                                   | third review: many pictures at once
queue-race | queue-race.mjs                                                                    | third review: the list is cleared while a photo is on its way
postcheck  | postcheck.mjs                                                                     | third review: "Updated." although photos and settings cannot be read
zone       | zone-probe.py                                                                     | third review: time zones with and without clock changes
health     | health-probe.c                                                                    | third review: crashes while drawing, a silent read fault, a command to a version on trial
audit      | audit-probe.py audit.json                                                         | third review: what the check for radio code lets pass
'
cd "$(dirname "$0")/.." || exit 1
. fw/test/limits.sh; HERE=$PWD; R3=cb4f887; NAMES=$(sed -n 's/^\([a-z-]*\) *|.*/\1/p' <<< "$TABLE"); bad=0

change() {   # FILE of the copy that runs on this version, SED command, why
  local f="$T/now/$1"; cp "$f" "$f.was"; sed -i -E "$2" "$f"; cmp -s "$f" "$f.was" && { echo "FAULT IN THIS SCRIPT: nothing to change in $1 ($3)"; exit 1; }; printf '%s\n' "$3" >> "$T/now/$name.why"
}
into() { local f=$1; shift; "$@" > "$f.log" 2>&1; echo $? > "$f.rc"; }
pair() { local how=$1; shift; job into "$T/then/$name" "$how" then "$@"; job into "$T/now/$name" "$how" now "$@"; jobs_done; }      # the same in both folders
# A program for the simulated board. On 1.3.0 with the reviewer's chip, if it needs one: the reviewer's script that builds it
built() { if [ "$1" = now ]; then STORY="$T/now/$2" bash fw/test/board/build.sh "$T/now/$name"; elif [ "$3" ]; then TMPDIR="$T/then/tmp" STORY="$T/then/$2" bash "$T/then/verify/$3" "$T/then/$name"; else STORY="$T/then/$2" bash "$T/then/work/fw/test/board/build.sh" "$T/then/$name"; fi; }
on_board() { built "$@" && (cd "$T/$1" && timeout 900 "./$name" $ARGS); }
story() { pair on_board "$@"; }              # FILE [the reviewer's script]
# One that works on the photo store and the rounds alone
core() { (cd "$T/$1" && limited gcc -std=gnu11 -O1 -g -w -fsanitize=undefined -fno-sanitize-recover=all -I. "$2" work/fw/main/{store_core,show_core,proto_core}.c -o "$name.bin" && timeout 300 "./$name.bin"); }
script() { (cd "$T/$1" && timeout 400 node "$2"); }
# The third review. On 1.3.0 its programs run as its own script ran them, all twelve at once; what it says about each of them is judged here one by one
third() {    # now: the command
  [ -f "$T/then/replay" ] || bash "$T/then/work/tests/reviewer_probes.sh" "$PROBES3" > "$T/then/replay" 2>&1
  sed -n "/^=== $name\$/,/^=== /{/^=== /d;/^exit code /!p}" "$T/then/replay" > "$T/then/$name.log"; sed -n "/^=== $name\$/,/^=== /s/^exit code //p" "$T/then/replay" > "$T/then/$name.rc"
  into "$T/now/$name" "$@"
}
in_place() { echo "NOT THE REVIEWER'S PROGRAM: $1. In its place:"; shift; local c; for c; do echo "\$ $c"; (eval "$c") || return 1; done; }
board() { [ -x "$T/now/board" ] || bash fw/test/board/build.sh "$T/now/board" || return 1; "$T/now/board" "$@"; }
review4() {  # parts of fw/test/test_review4.c, with the settings and the guard of this version
  [ -x "$T/now/review4" ] || (cd fw/test && . ./parts.sh && parts "$T/now/review4.o" ../main "" -O1 && limited gcc -std=gnu11 -O1 -g -Wall -Istubs test_review4.c "$T/now/review4.o" ../main/proto_core.c -o "$T/now/review4") || return 1
  local p; for p; do timeout 300 "$T/now/review4" "$p" || return 1; done
}

# What the review found: words that show it on 1.3.0, each in a line of its own. Then words of one of the last lines on this version; the exit code on 1.3.0 if not 0
shows() {
  local a="$T/then/$name" b="$T/now/$name" w l
  echo; echo "== $name: $(sed -n "s/^$name *|[^|]*| *//p" <<< "$TABLE")"
  if [ "$(wc -l < "$a.log")" = "$(wc -l < "$b.log")" ]; then paste -d '\n' <(sed 's/^/1.3.0 | /' "$a.log") <(sed 's/^/now   | /' "$b.log"); else sed 's/^/1.3.0 | /' "$a.log"; sed 's/^/now   | /' "$b.log"; fi | cut -c1-250
  [ -f "$b.why" ] && sed 's/^/changed for the run on this version: /' "$b.why"
  if [ "$(cat "$a.rc")" != "${3:-0}" ]; then echo "-> FAILED: on 1.3.0 it ended with exit code $(cat "$a.rc") and not ${3:-0}"; bad=1; fi
  if [ "$(cat "$b.rc")" != 0 ]; then echo "-> FAILED: on this version it ended with exit code $(cat "$b.rc")"; bad=1
  elif ! tail -n 3 "$b.log" | grep -aqE -- "$2"; then echo "-> FAILED: on this version it did not come to its end (/$2/)"; bad=1; else echo "-> on this version it has come to its end"; fi
  [ -z "$1" ] || while IFS= read -r w; do
    if ! l=$(grep -aEm1 -- "$w" "$a.log"); then echo "-> FAILED: on 1.3.0 it does not show what the review found (/$w/)"; bad=1; continue; fi; echo "-> 1.3.0 shows it: $(cut -c1-200 <<< "$l")"
    if l=$(grep -aEm1 -- "$w" "$b.log"); then echo "-> FAILED: this version shows it, too: $(cut -c1-200 <<< "$l")"; bad=1; else echo "   this version does not"; fi
  done <<< "$1"
}

# ---- the simulated board: the reviewer's programs as they are ----
hold() { story hold.c; shows 'alone=(5[0-9]|[1-9][0-9]{2,})\.[0-9]+ light=0\.000' '^start '; }
unplug() { story unplug.c; shows "" '^start '; }
idle() { story idle.c; shows 'after unplug: ([3-9][0-9]|[1-9][0-9]{2,})\.' '^completed photos'; }
rapid() { story rapid.c; shows ' 1@735\.[0-9]+ 2@774' '^presses 3 s apart, read outage of 10 s'; }
extended() { story extended.c; shows "" '^three quick separate wakes, read outage of 4 s'; }
low() { story verify/low.c; shows "" '48 button presses'; }

# ---- the simulated board: with the reviewer's own chip on 1.3.0 ----
lists() {     # what both forms of it need
  change "$1" 's/W->step=101;hard_reset_now\(\);/W->step=101;hide();hard_reset_now();/; s/^static void load_then_reset/static void hide(void){for(int k=0;k<2;k++)if(W->own[0]>>k\&1){world_lie(W->now,UINT64_MAX,k?CFG_OFFSET:PHOTOS_OFFSET,k?CFG_SIZE:0x10000,LIE_BLANK);W->lie[W->lies-1].until_photos=true;}}\n&/' \
    "what looks blank until the first photo is read (the list, the settings, both) was a change to the chip of 1.3.0. The board can do that itself now"
  change "$1" 's/ hidden cfg\/index reads %d\/%d;//; s/W->own\[1\],W->own\[2\],//' "the reviewer's chip counted those readings; the board does not"
  change "$1" 's/W->own\[0\]=k;W->arm_from/if(k)W->refuse_from=500*SEC,W->refuse_to=2*DAY;W->arm_from/' "the refused light sleep was a change to the chip, too"
}
readback() {
  lists verify/readback.c; story verify/readback.c build-model.sh; shows '^mode 3 .* listed=2;
READ: all 30000 bytes match uploaded photo
light_sleep_failure=1: .* awake=[0-9]{4}\.[0-9]+ light=0\.000' '^both deep wakes out, light_sleep_failure=1'
}
combined() {
  lists verify/combined.c; story verify/combined.c build-model.sh; shows '^mode 3 .* listed=2;
light_sleep_failure=1: .* awake=[0-9]{4}\.[0-9]+ light=0\.000' '^both deep wakes out, light_sleep_failure=1'
}
trials() {    # what both forms of it need
  change "$1" 's/W->step=101;hard_reset_now\(\);/W->step=101;return;/; s/ run\(125\*SEC\);/run(100*SEC);on_trial();for(int c=0;c<2;c++)if(k>>c\&1)W->flash[CFG_OFFSET+4096*c+8*c]^=1;run(225*SEC);/' \
    "the reviewer's chip began the trial at this reset, and changed two bits of the entry in ESP-IDF's format, which is gone. Now the installer leaves its note, as in every update, and the bits are in two of the three copies"
  change "$1" 's/EXPECT\(W->step==103,"end"\);/printf("mode %d: trial state %d\\n",k,W->ota);/' "a version on trial that does not know the settings is not kept: then there is no second start of it"
}
bits() {
  trials verify/cfg-info.c
  change verify/cfg-info.c 's/EXPECT\(interval>0,"missing interval"\);//' "a frame that does not know its settings leaves them out, and says settings_ok false (printed: -999)"
  story verify/cfg-info.c build-cfg.sh; shows 'interval=86400, settings_ok=1' '^mode 3: trial state|^mode 3 startup 2'
}
board-settings() { trials verify/board-settings.c; story verify/board-settings.c build-cfg.sh; shows "" '^mode 3: trial state|^mode 3 startup 2'; }
moved() {     # FILE, what it shows on 1.3.0, its exit code there
  change "$1" 's/^static void load_then_reset/static owners_t told;static void keep(const char*how){char n[300];snprintf(n,sizeof n,"%s.told",getenv("WORLD"));FILE*f=fopen(n,how);EXPECT(f\&\&(*how==119?fwrite(\&told,sizeof told,1,f):fread(\&told,sizeof told,1,f))==1\&\&!fclose(f),"note");}\n&/; s/W->step=101; FILE/about(\&told);keep("wb");&/; s/ run\(120\*SEC\);/keep("rb");EXPECT(install_update(g,(uint32_t)told.photos,told.erasing,told.settings),"the installer refuses");&/' \
    "the installer asks the version before (here 1.2.0) for its settings and photos and leaves the answer in its note; without one no version is kept"
  change "$1" 's/if\(k==2\)/if(k==1){world_lie(0,UINT64_MAX,PHOTOS_OFFSET+(uint32_t)best*4096,4096,LIE_BLANK);W->lie[W->lies-1].until_photos=true;}&/' "the newest list that reads as blank was a change to the reviewer's chip"
  change "$1" 's/ hidden cfg\/index reads %d\/%d;//; s/W->own\[1\],W->own\[2\],//' "the reviewer's chip counted those readings; the board does not"
  # First the frame with 1.2.0 on which everything is deleted, then the update. Both by the same program, as in the review, made of the sources of the two versions
  first() { local d="$T/$2"; if [ "$2" = then ]; then TMPDIR="$d/tmp" STORY="$d/$1" bash "$d/verify/build-mig.sh" "$d/first" "$d/verify/prev/fw/main"; else STORY="$d/$1" bash fw/test/board/build.sh "$d/first" "$d/verify/prev/fw/main"; fi && WORLD="$d/old.flash" timeout 300 "$d/first"; }
  job into "$T/then/first" first "$1" then; job into "$T/now/first" first "$1" now; jobs_done
  ARGS=1 WORLD=old.flash story "$1" build-mig.sh; for d in "$T"/{then,now}; do cat "$d/first.log" "$d/$name.log" > "$d/both" && mv "$d/both" "$d/$name.log"; done; shows "$2" '^trial state' $3
}
migration() { moved verify/mig-read.c 'mode 1 .* listed=3;
READ: '; }
migrate-clear() { moved verify/migrate-clear.c 'mode 1 .* listed=3;' 1; }
proof() {
  change proof.mjs "s/^import \* as mod from .*/import { Installer as mod } from '.\/work\/web\/src\/installer.js';/" "going back is not in the photo page's part of the library any more"
  change proof.mjs "s/otaSectors,confirmedSlot/otaSectors/" "it is imported, not used, and does not exist any more"
  change proof.mjs "s/version:v\}/version:{A:'1.4.0','dead-B':'1.4.1-dead',C:'1.4.2'}[v]}/; s/program\('picpak_family',v,/program('picpak_family',{A:'1.4.0','dead-B':'1.4.1-dead',C:'1.4.2'}[v],/" "what a version leaves on the frame, and what it has to find there, depends on its number"
  change proof.mjs "s/\.install\(f\);start\(sim\)\.confirm\(\)/.install(f,undefined,{loader:true});run(sim)/; s/^import \{outcome\}/import {outcome,run}/" "the start program of the simulated frame is a made-up one, and a person has to agree to that; a new version makes its first list before the next one is accepted"
  change proof.mjs "s/pkg\('dead-B'\)\)\)\.update\(undefined,known\)/pkg('dead-B'),{running:known})).update(undefined,image,{loader:true})/" "what the frame has said is given to open(); replacing the original needs the owner's copy"
  change proof.mjs "s/flasherOn\(mod,f,pkg\('C'\)\)/flasherOn(mod,f,pkg('C'),{running:says(f)})/" "the same: what the frame says, if anything on it can say something"
  pair script proof.mjs; shows 'A valid\? no boot \[$' "true \]"
}

settings() {
  bash fw/test/nvs_lib.sh > /dev/null || { bad=1; return; }
  run() { if [ "$1" = then ]; then (cd "$T" && bash out/cfgx-run.sh); else in_place "the settings are not in the format of ESP-IDF's storage any more, and nothing reads them from there" "review4 bits streak late proof refused" "board refused"; fi; }
  pair run
  shows "saved by version 1\.2 mode=3 .* interval=86400 name=''
820 ms healthy again: confirmed=1
first healthy check at 10001 ms confirmed=1
all cfg erases fail: confirmed=1 settings_ok=1 saved=0/5
settings_save=false, .* after restart loaded=1 interval=3600" '^[0-9]+ stories, all as they should be|nothing was changed'
}
store() {
  change storex.c 's/used\.used=true;//' "nobody can tell the store any more that there was a list: it never infers that there was none"
  change storex.c 's/count=%u first=%d; ",t\.count,t\.first\)/count=%u; ",t.count)/' "a field of the store that is gone"
  change storex.c 's/assert\(!st_mount\(&t,&FL\)\);sim_gone=-1;/int e=st_mount(\&t,\&FL);sim_gone=-1;if(e){printf("all index reads FF: error %d both times, listed: %u\\n",e,t.count);return;}/; s/(assert\(!st_mount\(&t,&used\)\);)(printf\("newest sector blank)/int e=st_mount(\&t,\&used);used.at_least=0;if(e){printf("newest sector blank: error %d, listed: %u\\n",e,t.count);return;}\2/; s/assert\(!st_mount\(&t,&used\)\);check\(&t,5,5\);/int e=st_mount(\&t,\&used);if(e){printf("list of version 1.1: error %d, listed: %u, slot5_blank=%d\\n",e,t.count,slot_blank(4));return;}&/' \
    "it demands that a list is found. Where there is none now, the program says so and goes on"
  change storex.c 's/(static void oldclear\(void\)\{)/\1used.at_least=20;/' "the installer tells which number the newest list of the version before has; without that no list of 1.2.0 counts"
  pair core storex.c
  shows 'used=0 count=2 .* remounted count=2 both byte-exact
newest sector blank: count=6; .* all byte-exact
slot5_blank=1
recovery 2 issued id=1000001 to seed 2
wake5 draw=1 miss3=3' '^A3 wake5'
}
orders() {
  cat > "$T/now/verify/round.h" <<'E'
#include "../work/fw/test/simflash.h"
#include "../work/fw/main/show_core.h"
static store_t s; static show_t w; static uint8_t buf[ST_FRAME_BYTES]; static uint32_t panel, rolls[8], n_rolls;
static uint32_t rolled(void) { return rolls[n_rolls++ % 8]; }
static void fresh(int n, bool shuffle)
{
    st_flash_t f = FL; f.random = shuffle ? rolled : NULL; heal(); memset(mem, 0xFF, SIZE); assert(!sim_first_on(&s, f)); show_init(&w, &s); if (shuffle) assert(!st_set_shuffle(&s, true));
    for (int i = 1; i <= n; i++) { st_meta_t m = meta((uint32_t)i); assert(!st_add(&s, &m, frame((uint32_t)i), NULL)); }
}
static void work(int none)
{
    uint32_t id; st_how_t how; (void)none;
    while (show_settle(&w), show_time(&w, 1, 1000) && show_pick(&w, buf, &id, &how) == PICK_DRAW) { assert(show_begin(&w, id, how, 1, false)); show_ended(&w, true); assert(show_record(&w, 1, false)); panel = id; }
}
E
  change verify/orders.c 's/^#include .*test_round\.c"/#include "round.h"/' "it took fresh() and work() from the test of the rounds, which is another one now. These two do the same: photos 1 to n on a new frame; draw what is due"
  pair core verify/orders.c; shows 'remount: list first=4 seen=2 next=3' '^remount: list first=4 seen=0 next=4$'
}
turns() { pair script turns.mjs; shows '"lost":true,"stored":\[\[1,0,[0-9]+\]\],"cards":\[\{"name":"bottom","ok":true' '^Observed same physical pixels'; }
drawcheck() {
  change drawcheck.mjs "s/t\.software\(\)/t.tab('software')/" "another name in the helpers of the tests"
  change drawcheck.mjs "s/#sw-check/#sw-update/; s/await on\(\[f\]\)/await on([f],{brings:'1.9.0'})/" "the button \"Check the frame\" is gone. The only thing left on the photo page that takes a frame into its loader is an update, and it is offered only if the page has a newer version"
  change drawcheck.mjs "s/ourImage\(A\)/ourImage(A,{both:true})/" "and only if the original software is not on the frame any more: where it still is, the page sends people to the installer page"
  pair script drawcheck.mjs; shows '^lost status \[\{"drawing":true
^continuous drawing \[\{"drawing":true' '^Observations complete'
}
battery() {
  run() {   # with the times of the real frame: 1.3.0 with those of 1.3.0, the first ones here that have such a log; this version with its own as soon as it has been there
    local tool=tools/battery_estimate.py which='$p' f; [ "$1" = now ] || { tool=$T/then/work/$tool; which=1p; }
    f=$(ls docs/evidence/fix*/device-battery.txt | sort | sed -n "$which")
    (set -o pipefail; python3 "$tool" "$f" "${f/battery/release}" | sed -E 's#[^ (]*docs/evidence/fix[1-3]/#of 1.3.0: #')          # a public copy has no logs of 1.3.0, so its own logs must not name a folder with them
  }
  pair run; shows '^What the limits allow at most when something goes wrong' '^. neither timer nor button can wake it: deep sleep'
}

# ---- the third review ----
frame_like_now() {   # FILE: probe.c or batch.c
  change "$1" 's/assert\(show_pick\(&w,buf,&x,&how\)==PICK_DRAW\);assert\(show_begin/if(show_pick(\&w,buf,\&x,\&how)!=PICK_DRAW)return 0;assert(show_begin/' "since 1.3.0 a photo that cannot be read keeps its turn, and nothing else is drawn: draw() says 0"
  change "$1" 's/fl\.used=true;//; s/fl\.used,e,s\.count,s\.to_scrub,s\.first/1,e,s.count,s.to_scrub,0/' "nobody can tell the store any more that there was a list: it never infers that there was none"
  change "$1" 's/^static void boot\(void\)/static uint32_t zero(void){return 0;}\n&/; s/memset\(erases,0,sizeof erases\);boot\(\);/memset(erases,0,sizeof erases);{st_flash_t f=fl;f.none_yet=true;f.random=zero;assert(!st_begin(\&s,\&f));}boot();/' \
    "the first list is made only when it is certain that there has never been one, and the numbers of the photos do not begin with 1 unless somebody says so"
}
rotation() { frame_like_now probe.c; third core now probe.c; shows "" '^uncertain upload with header read wrong twice: find=1 '; }
more() {
  [ -f "$T/now/probe.c.was" ] || frame_like_now probe.c           # it includes that one
  change more.c 's/check\(&s,2,2\);check\(&s,3,3\);printf\("IDs 2 and 3 both pass/if(!s.count)printf("Not one of them is listed.\\n");else{check(\&s,2,2);check(\&s,3,3);printf("IDs 2 and 3 both pass/; s/titles and byte comparison\.\\n"\);/&}/' "the deleted photos 2 and 3 were there again, whole. Now only if they are listed"
  change more.c 's/for\(int k=0;k<6;k\+\+\)\{show_next\(&w,false\);/&if(show_pick(\&w,buf,\&x,\&h)!=PICK_DRAW){printf("after %d crashes: nothing is drawn by itself any more, stuck=%u\\n",k,s.glass.stuck);break;}/' "since 1.3.0 nothing is drawn by itself after three crashes"
  third core now more.c; shows "" '^after 3 crashes: nothing is drawn by itself any more'
}
batch() { frame_like_now batch.c; change batch.c 's/assert\(s\.index_seq==j\);//' "the progress of erasing is written down since 1.3.0, so the number of the list changes"; third core now batch.c; shows "" '^back 6: photo 1$'; }
installer() {
  change installer-probe.mjs "s/^import \* as mod from .*/import { Installer as mod } from '.\/work\/web\/src\/installer.js';/; s/otaSectors,confirmedSlot/otaSectors/" "installing and going back are not in the photo page's part of the library any more"
  change installer-probe.mjs "s/version:v\}/version:{A:'1.4.0',B:'1.4.1',C:'1.4.2'}[v]}/; s/program\('picpak_family',v,/program('picpak_family',{A:'1.4.0',B:'1.4.1',C:'1.4.2'}[v],/; s/trial\.version,'B'/trial.version,'1.4.1'/" "what a version leaves on the frame depends on its number"
  change installer-probe.mjs "s/\.install\(f\);start\(sim\)\.confirm\(\)/.install(f,undefined,{loader:true});run(sim)/; s/^import \{S,/import {run,S,/" "the start program of the simulated frame is a made-up one, and a person has to agree to that"
  change installer-probe.mjs "s/flasherOn\(mod,base,pkg\('B'\)\)/flasherOn(mod,base,pkg('B'),{running:known})/; s/flasherOn\(mod,f,pkg\('C'\)\)/flasherOn(mod,f,pkg('C'),{running:known})/g; s/update\(undefined,known\)/update(undefined,image,{loader:true})/g" "what the frame has said is given to open(); replacing the original needs the owner's copy"
  change installer-probe.mjs "s/const u=(await flasherOn[^;]*);await assert\.rejects\(([^;]*)\);console\.log\('update',state,'refused steps',f\.steps\.length\);/const g=new SimFlash(f.b),u=\1;let how='accepted';try{await \2}catch(e){how='refused'}console.log('update',state,how+', A still valid?',validProgram(g.b.subarray(good,good+SLOT_SIZE))?.version||'no','steps',g.steps.length);/; s/(const g=[^;]*)flasherOn\(mod,f,/\1flasherOn(mod,g,/" \
    "it demands that every update is refused. One that has begun, and of which the frame says that the version before runs, may be begun again: that one has to stay whole"
  third script now installer-probe.mjs; shows "" '^sequence limit rejected'; grep -q "update .* A still valid? no" "$T/now/installer.log" && { echo "-> FAILED: the only good version was touched"; bad=1; }
}
receipt() {
  change receipt-probe.mjs "s/^import \* as mod from .*/import { Installer as mod } from '.\/work\/web\/src\/installer.js';/; s/otaSectors,confirmedSlot/otaSectors/" "installing and going back are not in the photo page's part of the library any more"
  change receipt-probe.mjs "s/version:v\}/version:'1.4.0'}/; s/program\('picpak_family',v,/program('picpak_family','1.4.0',/; s/\.install\(image\)/.install(image,undefined,{loader:true})/" "the version has to be a number, and a person has to agree to a start program that nobody knows"
  change receipt-probe.mjs "s/r\.kind,'damaged\?'/(await r.situation()).state,'damaged?'/" "what is on the frame is a question of its own now"
  third script now receipt-probe.mjs; shows "" '^restore original accepted$'
}
upload() {
  change upload-probe.mjs "s/^const INFO = \{/& width: 400, height: 300, frame_bytes: 30000, slots: 404, damaged: 0,/; s/, partition: 'ota_0' \};/, partition: 'ota_0', records: 1, crashes: 0, round: [0, 0], zone: [0], deferred: 0 };/" "its stand-in for the frame leaves out some things that a real one with 1.2.0 says, and the page does not trust a frame that does"
  change upload-probe.mjs "s/^    else if \(q\.type === 0x51\) /    else if (q.type === 0x13) { up.open = null; ok(); }\n&/" "... and it does not know the command that drops an upload"
  third script now upload-probe.mjs; shows "" "^rejected \{ fw: '1.2.0', store: undefined"
}
media() { third script now media-probe.mjs; shows "" '^retained 1 rejected'; }
queue-race() {
  change queue-race.mjs "s/await p\.click\('#clear-queue',\{timeout:120\}\)/await p.evaluate(()=>document.querySelector('#clear-queue').click())/" "the button is switched off while a photo is on its way. This program waited in vain until it can be clicked, and ended there; now it clicks all the same and goes on to look at the list"
  third script now queue-race.mjs; shows "" '^cards after 1 stored 1 1 photo sent' 1
  grep -q '^clear button enabled while waiting? false' "$T/now/queue-race.log" || { echo "-> FAILED: the button can be clicked"; bad=1; }
}
postcheck() { third in_place "the button \"Check the frame\" and the installation are gone from the photo page" "node web/test/browser/update.mjs 'S9 after an update something is not as it was'"; shows "" 'passed|PASSED'; }
zone() { third env TZ=America/Chicago bash -c "cd '$T/now' && python3 zone-probe.py"; shows "" '1800000000, 390'; }
health() { third in_place "it includes the test of the settings of 1.3.0, whose format is gone" "board hang crash bit trial refused"; shows "" 'all stories passed'; }
audit() {   # it needs the release build in fw/build. On 1.3.0 there is none, and one more build for that is not worth it: the reviewer's log has it (complete PASS)
  if [ -f fw/build/picpak_family.map ]; then change audit-probe.py "s/assert json\.loads\(Path\('audit\.json'\)\.read_text\(\)\)\['libraries'\]==ref\['libraries'\]/print('libraries that 1.2.0 did not have:',sorted(set(ref['libraries'])-set(json.loads(Path('audit.json').read_text())['libraries'])) or 'none')/" "it demanded the list of libraries of 1.2.0"
    third bash -c "cd '$T/now' && python3 audit-probe.py"; shows "" '^bench command handler in ELF\? False' 1
  else third in_place "there is no release build in fw/build (fw/build.sh makes one)" "python3 -I fw/test/test_radio_check.py"; shows "" '.' 1; fi
}

# ---- telling ----
for name in $NAMES; do declare -F "$name" > /dev/null || { echo "FAULT IN THIS SCRIPT: nothing runs $name"; exit 1; }; done
[ "$1" = --list ] && { sed -n 's/^\([a-z-]* *|[^|]*[^| ]\) *|.*/\1/p' <<< "$TABLE"; exit; }
for name; do grep -qx -- "$name" <<< "$NAMES" || { echo "no such program: $name"; exit 1; }; done
PROBES=$(cd "${PROBES:-review_fix3/out}" 2> /dev/null && pwd) && PROBES3=$(cd "${PROBES3:-review_r3/out}" 2> /dev/null && pwd) && [ -f "$PROBES/verify/chip.c" ] && [ -f "$PROBES3/probe.c" ] ||
  { echo "The reviewer's programs are not here (PROBES=FOLDER and PROBES3=FOLDER say where they are). NOT RUN"; exit 2; }
git cat-file -e "$R3^{commit}" 2> /dev/null || { echo "This copy of the project has no history, so version 1.3.0 is not here. NOT RUN"; exit 2; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
# Two folders like the reviewer's: the programs, and beside them "work", the project. The scripts and programs find everything from there
for t in then now; do mkdir -p "$T/$t/verify" "$T/$t/tmp" && cp "$PROBES"/*.c "$PROBES"/*.mjs "$PROBES"/*.sh "$T/$t/" && cp "$PROBES"/verify/*.c "$PROBES"/verify/*.sh "$T/$t/verify/" && cp -r "$PROBES/verify/prev" "$T/$t/verify/" || exit 1; done
cp "$PROBES3"/*.{c,h,mjs,py} "$PROBES3/audit.json" "$T/now/" || exit 1
mkdir "$T/then/work" && git archive $R3 | tar -x -C "$T/then/work" && ln -s "$HERE/web/node_modules" "$T/then/work/web/node_modules" && ln -s then/work "$T/code" && ln -s then "$T/out" && ln -s "$HERE" "$T/now/work" || exit 1
mkdir -p fw/build-host && ln -s "$HERE/fw/build-host" "$T/then/work/fw/build-host" || exit 1
for f in "$PROBES"/*.{c,mjs,sh} "$PROBES"/verify/*.{c,sh} "$PROBES3"/*.{c,h,mjs,py}; do grep -qF " $(basename "$f") " <<< "${TABLE//verify\//}" || { echo "FAILED: the reviewer's program $f belongs to no name in the table"; bad=1; }; done

for name in ${*:-$NAMES}; do "$name"; done
echo; [ $bad = 0 ] && echo "AS EXPECTED: 1.3.0 shows each of the findings, this version none of them" || echo "NOT AS EXPECTED"
exit $bad
