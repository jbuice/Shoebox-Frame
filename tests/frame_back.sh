#!/bin/bash
# SPDX-License-Identifier: MIT
# Everything that has to be tested on the real test frame, in the right order. It has version 1.3.0 on it, with the owner's photos:
#
#   tests/frame_back.sh [NUMBER of the step to begin with]
#   tests/frame_back.sh give-back      the release program and the owner's photos and settings, whatever a step that failed has left on the frame
#   tests/frame_back.sh --list         the names of all logs, for tools/evidence.py; no port is opened
#
# It begins with saving the owner's photos and settings. Then comes the update that the owner of any frame will do: from 1.3.0, in the installer page, with photos on the frame,
# and all of them are compared with what was saved. At the end everything is put back, and the clock is set. When something fails it stops at once and says how to go on; the photos stay
# saved. Only the frame named in test-frame.local (tools/ttycheck.py) is ever opened, and nothing here erases the whole chip. To be run in the main checkout, where that file and backups/
# are, after everything is committed, and: fw/build.sh; fw/build.sh bench; node web/build.mjs. Logs: docs/evidence/fix4/device-*.txt, written by tools/evidence.py
# Other places: OWNER= folder for the owner's photos (if it is there already the frame has to be as it says, and nothing in it is changed), STOCK= the copy of the original software
# (test-frame.local names it), OUT= the logs
cd "$(dirname "$0")/.." || exit 1
PY=~/.local/share/espenv/bin/python; OUT=${OUT:-docs/evidence/fix4}; OWNER=${OWNER:-owner-photos}; FIRST=${1:-1}; N=0
PAGE=web/test/browser/install_device.mjs ERASE=--erase-everything-on-the-frame

# step LOG COMMAND: one log, one step
step() {
  local log="device-$1.txt"; shift; N=$((N + 1)); [ "$FIRST" != --list ] || { echo "$log"; return; }; [ $N -ge "$FIRST" ] || return 0
  echo; echo "== step $N: $*"; SHOW=1 $PY tools/evidence.py run real "$OUT/$log" "$@" && return 0
  echo; echo "STEP $N FAILED ($OUT/$log). Go on with: tests/frame_back.sh $N"
  [ $N -lt 2 ] && echo "Nothing on the frame has been changed." ||
    echo "The owner's photos are in $OWNER/. If the frame is needed before the tests are finished: tests/frame_back.sh give-back"
  exit 1
}
device() { local log=$1; shift; step "$log" $PY tests/device.py "$@"; }
flash()  { step "$1" node tools/ppflash.mjs update "$STOCK" "${@:2}"; }       # the copy is needed only if the original software is still in the other half

steps() {
  # What belongs to the owner. Saving changes nothing on the frame
  step owner-save            $PY tests/owner.py save "$OWNER"

  # The real update, with everything of the owner's on the frame, through web/install.html. Then the folder is there already, and with that "save" changes nothing in it: it compares the
  # frame with it, every byte of every photo, their order, titles and orientation, the settings and the time zone. From here on nothing but this version is tested: device.py refuses others
  step migration-130-140     node $PAGE update "$STOCK"
  step owner-kept            $PY tests/owner.py save "$OWNER"
  step owner-empty           $PY tests/owner.py empty "$OWNER"

  device release             release storage schedule panel offscreen loader
  device page                page
  device rounds-release      rounds
  device erased              erased
  step left-alone            $PY tests/left_alone.py        # in its loader, after a page has gone away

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

  # Writes that are cut off; the original software back, and our first installation again. Needs the empty frame
  step interrupted-updates   $PY tests/interrupted.py updates "$STOCK"
  step interrupted-original  $PY tests/interrupted.py original "$STOCK" $ERASE
  # The same through the installer page: the same version once more, the original software back from its copy, and then from the very beginning
  step page-again            node $PAGE again "$STOCK"
  step page-back             node $PAGE back "$STOCK" $ERASE
  step page-first            node $PAGE first "$STOCK" $ERASE
  device release-again       release storage

  step owner-restore         $PY tests/owner.py restore "$OWNER"          # and the clock is set
}
[ "$FIRST" != --list ] || { steps; exit; }

STOCK=${STOCK:-$($PY tools/ttycheck.py copy)}
for f in "$STOCK" fw/build-bench/picpak_family.bin fw/build-bad/picpak_family.bin fw/prebuilt/picpak_family.bin web/picpak.html web/install.html; do [ -f "$f" ] || { echo "missing: $f"; exit 1; }; done
$PY tools/ttycheck.py || { echo "Plug it in and press its button once."; exit 1; }
if [ "$FIRST" = give-back ]; then
  $PY tests/interrupted.py ours "$STOCK" && $PY tests/owner.py usable "$OWNER" && node tools/ppflash.mjs update "$STOCK" && $PY tests/owner.py restore "$OWNER" || exit 1
  echo "The frame can be used. To test again later: another folder for the photos (OWNER=...), and from step 1."; exit 0
fi
# After a step that failed: our software has to run, and the photos of that test must not be in the way of the next one
[ "$FIRST" -lt 5 ] || { $PY tests/interrupted.py ours "$STOCK" && $PY tests/owner.py tidy "$OWNER"; } || exit 1
mkdir -p "$OUT"; steps
echo; echo "ALL STEPS PASSED. When the photos have been seen on the frame: $PY tests/owner.py forget $OWNER"
