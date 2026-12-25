#!/bin/bash
# SPDX-License-Identifier: MIT
# The short check on the real test frame, once for each version. The frame is somebody's present, so this is all it gets: one update, a few photos, one change of the picture, one sleep
# and one waking up without the cable, and everything of the owner's is still there. Whatever wears it, breaks something on purpose, cuts writes off or repeats itself runs on the
# simulated board (board_only, below), and the programs themselves refuse it on a real frame (only_simulated in tools/ttycheck.py).
#
#   tests/frame_back.sh [NUMBER of the step to begin with]
#   tests/frame_back.sh unplugged      only the step that needs somebody at the frame, if nobody was there when the others ran
#   tests/frame_back.sh give-back      the release program and the owner's photos and settings, whatever a step that failed has left on the frame
#   tests/frame_back.sh --list         the names of all logs, for tools/evidence.py; no port is opened. A * behind it: that step needs somebody at the frame
#
# It begins with saving the owner's photos and settings, which changes nothing on the frame. Then comes the update that the owner of any frame will do: in the installer page, with the
# photos on the frame. They stay there all the time, and are compared with what was saved. When something fails it stops at once and says how to go on; the photos stay saved. Only the
# frame named in test-frame.local (tools/ttycheck.py) is ever opened, and nothing here erases the whole chip. To be run in the main checkout, where that file and backups/ are, after
# everything is committed, and: fw/build.sh; node web/build.mjs. Logs: docs/evidence/fix5/device-*.txt, written by tools/evidence.py
# Other places: OWNER= folder for the owner's photos (if it is there already the frame has to be as it says, and nothing in it is changed), STOCK= the copy of the original software
# (test-frame.local names it), OUT= the logs
cd "$(dirname "$0")/.." || exit 1
PY=~/.local/share/espenv/bin/python; OUT=${OUT:-docs/evidence/fix5}; OWNER=${OWNER:-owner-photos}; FIRST=${1:-1}; N=0
PAGE=web/test/browser/install_device.mjs; NOBODY=

# step LOG COMMAND: one log, one step
step() {
  local log="device-$1.txt" person= rc; [ "$1" != unplugged ] || person='*'; shift; N=$((N + 1)); [ "$FIRST" != --list ] || { echo "$log$person"; return; }; [ $N -ge "$FIRST" ] || return 0
  echo; echo "== step $N: $*"; SHOW=1 $PY tools/evidence.py run real "$OUT/$log" "$@"; rc=$?; [ $rc != 0 ] || return 0
  # Nobody came. The others go on, and this log does not stay: the list of the logs says that it is not there
  [ "$rc$person" != '2*' ] || { rm -f "$OUT/$log"; NOBODY=", BUT ONE WAS NOT RUN: the frame has not slept without the cable. When somebody is there: tests/frame_back.sh unplugged"; return 0; }
  echo; echo "STEP $N FAILED ($OUT/$log). Go on with: tests/frame_back.sh $N"
  [ $N -lt 2 ] && echo "Nothing on the frame has been changed." ||
    echo "The owner's photos are in $OWNER/. If the frame is needed before that: tests/frame_back.sh give-back"
  exit 1
}
device() { local log=$1; shift; step "$log" $PY tests/device.py "$@"; }

steps() {
  # What belongs to the owner. Saving changes nothing on the frame
  step owner-save            $PY tests/owner.py save "$OWNER"
  # The real update, with everything of the owner's on the frame, through web/install.html. Then the folder is there already, and with that "save" changes nothing in it: it compares the
  # frame with it, every byte of every photo, their order, titles and orientation, the settings and the time zone. From here on nothing but this version is tested: device.py refuses others
  step migration-140-150     node $PAGE update "$STOCK"
  step owner-kept            $PY tests/owner.py save "$OWNER"
  # Three photos through web/picpak.html, which are deleted again; one change of the picture; one sleep and one waking up, for which it says what somebody has to do; and once more
  # everything of the owner's is compared
  device page                page
  device rotation            rotation
  device unplugged           unplugged
  step owner-back            $PY tests/owner.py save "$OWNER"
}

# Never on a real frame, and never called: tests/all.sh reads these lines, together with those above, and runs them on the simulated board, in this order and with the same programs.
# (On 2026-12-24 most of them had run on the test frame with version 1.4.0 when its owner put an end to that. docs/evidence/device-erases.md counts what they cost)
board_only() {
  device release             release storage schedule panel offscreen loader
  device rounds-release      rounds
  device erased              erased
  # The bench program: faults, and waking periods as on battery
  flash  to-bench            --app fw/build-bench/picpak_family.bin
  device faults              failures doubts gate miss arming gone limit
  device battery             wake cable lowbatt stuck crash sleep
  device rounds              rounds
  device notice              notice
  device damaged             damaged
  device hangs               hangs
  device resort              resort
  device shortwakes          shortwakes
  device endless             endless
  device twelve              twelve
  device full                full
  device drift               drift
  # The release program again, by an update through the photo page (web/picpak.html), with photos and settings of its own on the frame
  device page-keep           keep
  device release-again       release storage
}
[ "$FIRST" != --list ] || { steps; exit; }

STOCK=${STOCK:-$($PY tools/ttycheck.py copy)}
for f in "$STOCK" fw/prebuilt/picpak_family.bin web/picpak.html web/install.html; do [ -f "$f" ] || { echo "missing: $f"; exit 1; }; done
$PY tools/ttycheck.py || { echo "Plug it in and press its button once."; exit 1; }
if [ "$FIRST" = give-back ]; then
  $PY tests/interrupted.py ours "$STOCK" && $PY tests/owner.py usable "$OWNER" && node tools/ppflash.mjs update "$STOCK" && $PY tests/owner.py restore "$OWNER" || exit 1
  echo "The frame can be used. To test again later: another folder for the photos (OWNER=...), and from step 1."; exit 0
fi
if [ "$FIRST" = unplugged ]; then FIRST=0; mkdir -p "$OUT"; device unplugged unplugged; [ ! "$NOBODY" ] || { echo; echo "NOT RUN: nobody was there"; exit 2; }; exit 0; fi
# After a step that failed: our software has to run, and what the owner had has to be there. Nothing is written that is right already
[ "$FIRST" -lt 4 ] || { $PY tests/interrupted.py ours "$STOCK" && $PY tests/owner.py restore "$OWNER"; } || exit 1
mkdir -p "$OUT"; steps
echo; echo "ALL STEPS PASSED$NOBODY. When the photos have been seen on the frame: $PY tests/owner.py forget $OWNER"
