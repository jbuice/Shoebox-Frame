#!/bin/bash
# SPDX-License-Identifier: MIT
# The programs that the reviewer has written for his fourth review, once more: on version 1.3.0, which he looked at, and on this one, with both results side by side.
#   tests/reviewer_probes4.sh [NAME...]      --list: the names. PROBES=FOLDER: where he has left them, if not in review_fix3/out
# They are no part of the project and not in git. Nothing is written into his folder: they are copied. On 1.3.0 they run as he left them, with his own changes to the simulated chip, and
# have to show again what he found. Here they have to come to their end without showing it. Where an interface has changed, change() does so in the copy; every one of its lines says why.
cd "$(dirname "$0")/.." || exit 1
NAMES="hold unplug idle rapid extended low readback bits migration proof settings"
[ "$1" = --list ] && { printf '%s\n' $NAMES; exit; }
. fw/test/limits.sh; HERE=$PWD; R3=cb4f887; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0
PROBES=$(cd "${PROBES:-review_fix3/out}" 2> /dev/null && pwd) && [ -f "$PROBES/verify/chip.c" ] || { echo "The reviewer's programs are not here (PROBES=FOLDER says where they are). NOT RUN"; exit 2; }
git cat-file -e "$R3^{commit}" 2> /dev/null || { echo "This copy of the project has no history, so version 1.3.0 is not here. NOT RUN"; exit 2; }

# Two folders like his: his programs, and beside them "work", the project. His scripts and programs find everything from there
for t in then now; do mkdir -p "$T/$t/verify" "$T/$t/tmp" && cp "$PROBES"/*.c "$PROBES"/*.mjs "$T/$t/" && cp "$PROBES"/verify/*.c "$PROBES"/verify/*.sh "$T/$t/verify/" && cp -r "$PROBES/verify/prev" "$T/$t/verify/" || exit 1; done
mkdir "$T/then/work" && git archive $R3 | tar -x -C "$T/then/work" && ln -s "$HERE/web/node_modules" "$T/then/work/web/node_modules" && ln -s then/work "$T/code" && ln -s "$HERE" "$T/now/work" || exit 1
mkdir -p fw/build-host && ln -s "$HERE/fw/build-host" "$T/then/work/fw/build-host" || exit 1

change() {   # FILE of the copy that runs on this version, SED command, why
  local f="$T/now/$1"; cp "$f" "$f.was"; sed -i -E "$2" "$f"; cmp -s "$f" "$f.was" && { echo "FAULT IN THIS SCRIPT: nothing to change in $1 ($3)"; exit 1; }; printf '%s\n' "$3" >> "$T/now/$name.why"
}
into() { local f=$1; shift; "$@" > "$f.log" 2>&1; echo $? > "$f.rc"; }
# A program for the simulated board. On 1.3.0 with his chip, if it needs one: the script of his that builds it
story() {    # FILE [his script]
  build() { if [ "$1" = now ]; then STORY="$T/now/$2" bash fw/test/board/build.sh "$T/now/$name"; elif [ "$3" ]; then TMPDIR="$T/then/tmp" STORY="$T/then/$2" bash "$T/then/verify/$3" "$T/then/$name"; else STORY="$T/then/$2" bash "$T/then/work/fw/test/board/build.sh" "$T/then/$name"; fi; }
  both() { build "$@" && (cd "$T/$1" && timeout 900 "./$name" $ARGS); }
  job into "$T/then/$name" both then "$@"; job into "$T/now/$name" both now "$@"; jobs_done
}
shows() {    # what he found, words that show it, words of the last line that the program writes, [exit code on 1.3.0]
  local a="$T/then/$name" b="$T/now/$name" l n
  echo; echo "== $name: $1"
  if [ "$(wc -l < "$a.log")" = "$(wc -l < "$b.log")" ]; then paste -d '\n' <(sed 's/^/1.3.0 | /' "$a.log") <(sed 's/^/now   | /' "$b.log"); else sed 's/^/1.3.0 | /' "$a.log"; sed 's/^/now   | /' "$b.log"; fi | cut -c1-250
  [ -f "$b.why" ] && sed 's/^/changed for the run on this version: /' "$b.why"
  [ "$2" ] && { l=$(grep -aEm1 -- "$2" "$a.log"); n=$(grep -aEm1 -- "$2" "$b.log"); }
  if [ "$(cat "$a.rc")" != "${4:-0}" ]; then echo "-> FAILED: on 1.3.0 it ended with exit code $(cat "$a.rc")"; bad=1; elif [ -z "$2" ]; then :; elif [ -z "$l" ]; then echo "-> FAILED: on 1.3.0 it does not show what he found (/$2/)"; bad=1; else echo "-> 1.3.0 shows it: $(cut -c1-200 <<< "$l")"; fi
  if [ "$(cat "$b.rc")" != 0 ]; then echo "-> FAILED: on this version it ended with exit code $(cat "$b.rc")"; bad=1; elif [ "$n" ]; then echo "-> FAILED: this version shows it, too: $(cut -c1-200 <<< "$n")"; bad=1
  elif ! tail -n 3 "$b.log" | grep -aqE -- "$3"; then echo "-> FAILED: on this version it did not come to its end (/$3/)"; bad=1; else echo "-> ${2:+this version does not show it, and }the program has come to its end"; fi
}

# ---- the simulated board: his programs as they are ----
hold() { story hold.c; shows "the computer goes while a photo cannot be read (Q8)" 'alone=(5[0-9]|[1-9][0-9]{2,})\.[0-9]+ light=0\.000' '^start '; }
unplug() { story unplug.c; shows "the computer goes earlier, or while the panel hangs: he had nothing to say against that" "" '^start '; }
idle() { story idle.c; shows "how long it is awake after the computer has gone (Q8)" 'after unplug: ([3-9][0-9]|[1-9][0-9]{2,})\.' '^completed photos'; }
rapid() { story rapid.c; shows "a photo comes again before all others, after three quick presses (Q2)" ' 1@735\.[0-9]+ 2@774' '^presses 3 s apart, read outage of 10 s'; }
extended() { story extended.c; shows "404 photos deleted, and quick presses in one wake: he had nothing to say against that" "" '^three quick separate wakes, read outage of 4 s'; }
low() { story verify/low.c; shows "3.3 V, a day with 0, 24 and 48 presses: the documents promised less than that (15 s a day)" "" '48 button presses'; }

# ---- the simulated board: with his own chip on 1.3.0 ----
readback() {
  change verify/readback.c 's/W->step=101;hard_reset_now\(\);/W->step=101;hide();hard_reset_now();/; s/^static void load_then_reset/static void hide(void){for(int k=0;k<2;k++)if(W->own[0]>>k\&1){world_lie(W->now,UINT64_MAX,k?CFG_OFFSET:PHOTOS_OFFSET,k?CFG_SIZE:0x10000,LIE_BLANK);W->lie[W->lies-1].until_photos=true;}}\n&/' \
    "what looks blank until the first photo is read (the list, the settings, both) was a change to the chip of 1.3.0. The board can do that itself now"
  change verify/readback.c 's/ hidden cfg\/index reads %d\/%d;//; s/W->own\[1\],W->own\[2\],//' "his chip counted those readings; the board does not"
  change verify/readback.c 's/W->own\[0\]=k;W->arm_from/if(k)W->refuse_from=500*SEC,W->refuse_to=2*DAY;W->arm_from/' "the refused light sleep was a change to the chip, too"
  story verify/readback.c build-model.sh; shows "deleted photos are back when the list reads as blank (Q1); a frame that cannot arm its wake-ups is awake for good (Q8)" 'listed=[1-9]|READ: all|awake=([89]|[1-9][0-9])[0-9]{2}\.' '^both deep wakes out, light_sleep_failure=1'
}
bits() {
  change verify/cfg-info.c 's/W->step=101;hard_reset_now\(\);/W->step=101;return;/; s/ run\(125\*SEC\);/run(100*SEC);on_trial();for(int c=0;c<2;c++)if(k>>c\&1)W->flash[CFG_OFFSET+4096*c+8*c]^=1;run(225*SEC);/' \
    "his chip began the trial at this reset, and changed two bits of the entry in ESP-IDF's format, which is gone. Now the installer leaves its note, as in every update, and the bits are in two of the three copies"
  change verify/cfg-info.c 's/EXPECT\(interval>0,"missing interval"\);//' "a frame that does not know its settings leaves them out, and says settings_ok false (printed: -999)"
  change verify/cfg-info.c 's/EXPECT\(W->step==103,"end"\);/printf("mode %d: trial state %d\\n",k,W->ota);/' "a version on trial that does not know the settings is not kept: then there is no second start of it"
  story verify/cfg-info.c build-cfg.sh; shows "two wrong bits: other settings than the owner's, and the frame says that they are in order (Q5)" 'interval=86400, settings_ok=1' '^mode 3: trial state|^mode 3 startup 2'
}
migration() {
  change verify/mig-read.c 's/^static void load_then_reset/static owners_t told;static void keep(const char*how){char n[300];snprintf(n,sizeof n,"%s.told",getenv("WORLD"));FILE*f=fopen(n,how);EXPECT(f\&\&(*how==119?fwrite(\&told,sizeof told,1,f):fread(\&told,sizeof told,1,f))==1\&\&!fclose(f),"note");}\n&/; s/W->step=101; FILE/about(\&told);keep("wb");&/; s/ run\(120\*SEC\);/keep("rb");EXPECT(install_update(g,(uint32_t)told.photos,told.erasing,told.settings),"the installer refuses");&/' \
    "the installer asks the version before (here 1.2.0) for its settings and photos and leaves the answer in its note; without one no version is kept"
  change verify/mig-read.c 's/if\(k==2\)/if(k==1){world_lie(0,UINT64_MAX,PHOTOS_OFFSET+(uint32_t)best*4096,4096,LIE_BLANK);W->lie[W->lies-1].until_photos=true;}&/' "the newest list that reads as blank was a change to his chip"
  change verify/mig-read.c 's/ hidden cfg\/index reads %d\/%d;//; s/W->own\[1\],W->own\[2\],//' "his chip counted those readings; the board does not"
  # First the frame with 1.2.0 on which everything is deleted, then the update. Both by the same program, as he did it, made of the sources of the two versions
  first() { local d="$T/$1"; if [ "$1" = then ]; then TMPDIR="$d/tmp" STORY="$d/verify/mig-read.c" bash "$d/verify/build-mig.sh" "$d/first" "$d/verify/prev/fw/main"; else STORY="$d/verify/mig-read.c" bash fw/test/board/build.sh "$d/first" "$d/verify/prev/fw/main"; fi && WORLD="$d/old.flash" timeout 300 "$d/first"; }
  job into "$T/then/first" first then; job into "$T/now/first" first now; jobs_done
  ARGS=1 WORLD=old.flash story verify/mig-read.c build-mig.sh; for d in "$T"/{then,now}; do cat "$d/first.log" "$d/migration.log" > "$d/both" && mv "$d/both" "$d/migration.log"; done; shows "everything was deleted under 1.2.0. After the update, with a list that reads as blank, the photos are back (Q1)" 'listed=[1-9]|READ: all' '^trial state'
}
proof() {
  change proof.mjs "s/^import \* as mod from .*/import { Installer as mod } from '.\/work\/web\/src\/installer.js';/" "going back is not in the photo page's part of the library any more"
  change proof.mjs "s/otaSectors,confirmedSlot/otaSectors/" "it is imported, not used, and does not exist any more"
  change proof.mjs "s/version:v\}/version:{A:'1.4.0','dead-B':'1.4.1-dead',C:'1.4.2'}[v]}/; s/program\('picpak_family',v,/program('picpak_family',{A:'1.4.0','dead-B':'1.4.1-dead',C:'1.4.2'}[v],/" "what a version leaves on the frame, and what it has to find there, depends on its number"
  change proof.mjs "s/\.install\(f\);start\(sim\)\.confirm\(\)/.install(f,undefined,{loader:true});run(sim)/; s/^import \{outcome\}/import {outcome,run}/" "the start program of the simulated frame is a made-up one, and a person has to agree to that; a new version makes its first list before the next one is accepted"
  change proof.mjs "s/pkg\('dead-B'\)\)\)\.update\(undefined,known\)/pkg('dead-B'),{running:known})).update(undefined,image,{loader:true})/" "what the frame has said is given to open(); replacing the original needs the owner's copy"
  change proof.mjs "s/flasherOn\(mod,f,pkg\('C'\)\)/flasherOn(mod,f,pkg('C'),{running:says(f)})/" "the same: what the frame says, if anything on it can say something"
  job into "$T/then/proof" timeout 300 node "$T/then/proof.mjs"; job into "$T/now/proof" timeout 300 node "$T/now/proof.mjs"; jobs_done
  shows "a start record is taken for the proof that a program works, and the only good one is erased (Q3)" 'A valid\? no boot \[$' "true \]"
}

# ---- telling ----
for name in ${*:-$NAMES}; do case " $NAMES " in *" $name "*) $name ;; *) echo "no such program: $name"; bad=1 ;; esac; done
echo; [ $bad = 0 ] && echo "AS EXPECTED: 1.3.0 shows each of the findings, this version none of them" || echo "NOT AS EXPECTED"
exit $bad
