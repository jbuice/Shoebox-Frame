#!/bin/bash
# SPDX-License-Identifier: MIT
# The short check on the real test frame, once for each version. The frame is somebody's present, so this is all it gets: one update, a few photos, one change of the picture, one sleep and
# one waking up without the cable, and everything of the owner's is still there. Nothing here wears it, breaks something on purpose, cuts writes off or repeats itself.
#
#   tests/frame_back.sh               all of it. It begins with saving the owner's photos and settings, which changes nothing on the frame, and ends with comparing them
#   tests/frame_back.sh unplugged     only the step that needs somebody at the frame, if nobody was there
#   tests/frame_back.sh give-back     the owner's photos and settings once more from what was saved, if a step has failed
#
# When something fails it stops at once; the photos stay saved. Only the frame named in test-frame.local (tools/ttycheck.py) is ever opened, and nothing here erases the whole chip.
# To be run when everything is committed and built (fw/build.sh; node web/build.mjs). OWNER: the folder for the owner's photos, a new one for each check
cd "$(dirname "$0")/.." || exit 1
PY=${PY3:-~/.local/share/espenv/bin/python}; OWNER=${OWNER:-owner-photos-$(cat fw/version.txt)}; N=0
$PY tools/ttycheck.py > /dev/null || { echo "The test frame is not there. Plug it in and press its button once."; exit 1; }
step() { N=$((N + 1)); echo; echo "== step $N: $*"; "$@"; local rc=$?; [ $rc = 0 ] || [ $rc = 2 ] || { echo "STEP $N FAILED. The owner's photos are in $OWNER/. Put them back: tests/frame_back.sh give-back"; exit 1; }; return $rc; }
case $1 in
unplugged) step $PY tests/device.py unplugged; exit ;;
give-back) step $PY tests/owner.py restore "$OWNER"; exit ;;
'') ;;
*) sed -n '7,9s/^# *//p' "$0"; exit 1 ;;
esac
step $PY tests/owner.py save "$OWNER"
new=$(sed -n 's/.*"build": "\(.*\)".*/\1/p' fw/prebuilt/manifest.json)
if $PY tools/picpak.py info | grep -q "\"build\": *\"$new\""; then echo "This version is on the frame already"; else step node web/test/browser/device.mjs update; fi
step $PY tests/owner.py save "$OWNER"                # the folder is there now, so this compares the frame with it
step $PY tests/device.py page
step $PY tests/device.py rotation
step $PY tests/device.py unplugged || nobody=", BUT ONE WAS NOT RUN: the frame has not slept without the cable. When somebody is there: tests/frame_back.sh unplugged"
step $PY tests/owner.py save "$OWNER"
echo; echo "ALL STEPS PASSED$nobody. When the photos have been seen on the frame: $PY tests/owner.py forget $OWNER"
