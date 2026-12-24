#!/bin/bash
# SPDX-License-Identifier: MIT
# Waits until the test frame shows up on USB, then holds it in its loader, for example when the original software would switch USB off again after a few
# seconds: catch.sh [SECONDS to wait]. Nothing is written. ppflash.mjs opens the port, with the lock and the checks that all programs here share.
# A frame that says nothing is restarted all the same (--still). So whoever presses its button for this looks first whether its picture stands still.
cd "$(dirname "$0")/.." || exit 1
END=$((SECONDS + ${1:-7000}))
while [ $SECONDS -lt $END ]; do
  python3 tools/ttycheck.py > /dev/null 2>&1
  case $? in
    0) echo "$(date +%T) seen"; if node tools/ppflash.mjs info --stay --still; then echo "HELD IN ITS LOADER $(date +%T)"; exit 0; fi ;;
    2) python3 tools/ttycheck.py; exit 2 ;;
  esac
  sleep 0.15
done
echo "TIMEOUT: the test frame did not appear"; exit 1
