#!/bin/bash
# SPDX-License-Identifier: MIT
# Everything that has to be tested on the real test frame, in the right order, for the day it is plugged in again:
#
#   tests/frame_back.sh [NUMBER of the step to begin with]
#   tests/frame_back.sh give-back      the release program and the owner's photos and settings, whatever a step that failed has left on the frame
#
# It begins with saving the owner's photos and settings, and ends with putting them back. When something fails it stops at once and says how to go on; the
# photos stay saved. Only the frame named in test-frame.local (tools/ttycheck.py) is ever opened, and nothing here erases the whole chip. To be run in the main
# checkout, where that file and backups/ are, after: fw/build.sh; fw/build.sh bench; node web/build.mjs. Logs: docs/evidence/fix4/device-*.txt
# Other places: OWNER= folder for the owner's photos, STOCK= the copy of the original software (test-frame.local names it), OUT= the logs
cd "$(dirname "$0")/.." || exit 1
PY=~/.local/share/espenv/bin/python; OUT=${OUT:-docs/evidence/fix4}; OWNER=${OWNER:-owner-photos}; STOCK=${STOCK:-$($PY tools/ttycheck.py copy)}; FIRST=${1:-1}; N=0
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
for f in "$STOCK" fw/build-bench/picpak_family.bin fw/build-bad/picpak_family.bin fw/prebuilt/picpak_family.bin web/picpak.html; do [ -f "$f" ] || { echo "missing: $f"; exit 1; }; done
$PY tools/ttycheck.py || { echo "Plug it in and press its button once."; exit 1; }
if [ "$FIRST" = give-back ]; then
  $PY tests/interrupted.py ours "$STOCK" && node tools/ppflash.mjs update && $PY tests/owner.py restore "$OWNER" || exit 1
  echo "The frame can be used. To test again later: another folder for the photos (OWNER=...), and from step 1."; exit 0
fi
# After a step that failed: our software has to run, and the photos of that test must not be in the way of the next one
[ "$FIRST" -lt 3 ] || { $PY tests/interrupted.py ours "$STOCK" && $PY tests/owner.py tidy "$OWNER"; } || exit 1
git show 4a006b4:fw/prebuilt/picpak_family.bin > "$T/1.2.0.bin" || exit 1        # what is on it when it comes back
mkdir -p "$OUT"

step() {   # log, command
  N=$((N + 1)); [ $N -ge "$FIRST" ] || return 0
  local log=$1; shift; echo; echo "== step $N: $*"
  "$@" 2>&1 | tee "$OUT/device-$log.txt"; [ "${PIPESTATUS[0]}" = 0 ] && return 0
  echo; echo "STEP $N FAILED ($OUT/device-$log.txt). Go on with: tests/frame_back.sh $N"
  [ $N -lt 2 ] && echo "Nothing on the frame has been changed." ||
    echo "The owner's photos are in $OWNER/. If the frame is needed before the tests are finished: tests/frame_back.sh give-back"
  exit 1
}
device() { local log=$1; shift; step "$log" $PY tests/device.py "$@"; }
flash()  { step "$1" node tools/ppflash.mjs update "${@:2}"; }

# What belongs to the owner. Saving changes nothing on the frame.
step owner-save       $PY tests/owner.py save "$OWNER"
step owner-empty      $PY tests/owner.py empty "$OWNER"

# From 1.2.0, through the page, with photos and settings on it: this is what will happen to a frame of the family
PICPAK_ALSO="$T/1.2.0.bin" device migration-120-130 keep
device release        release storage schedule panel offscreen
device page           page
device rounds-release rounds
device erased         erased

# The bench program: faults, and waking periods as on battery
flash  to-bench       --app fw/build-bench/picpak_family.bin
device faults         failures doubts gate miss arming
device battery        wake cable lowbatt stuck crash sleep
device rounds         rounds
device hangs          hangs
device damaged        damaged
device shortwakes     shortwakes
device endless        endless
device full           full
device drift          drift
flash  to-release

# Writes that are cut off; the original software back, and our first installation again. Needs the empty frame.
step interrupted-updates  $PY tests/interrupted.py updates
step interrupted-original $PY tests/interrupted.py original "$STOCK" --erase-everything-on-the-frame
step page-cycle           node web/test/browser/device.mjs cycle "$STOCK" --erase-everything-on-the-frame
device release-again      release storage

step owner-restore    $PY tests/owner.py restore "$OWNER"
echo; echo "ALL STEPS PASSED. When the photos have been seen on the frame: $PY tests/owner.py forget $OWNER"
