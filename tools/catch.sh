#!/bin/bash
# SPDX-License-Identifier: MIT
# Waits until the test unit shows up on USB, then holds it in its loader, for example when the original software would switch USB off again after a few
# seconds: catch.sh [SECONDS to wait]. Nothing is written. ppflash.mjs opens the port, with the lock and the checks that all programs here share.
cd "$(dirname "$0")/.." || exit 1
END=$((SECONDS + ${1:-7000}))
while [ $SECONDS -lt $END ]; do
  if python3 tools/ttycheck.py > /dev/null 2>&1; then
    echo "$(date +%T) seen"
    if node tools/ppflash.mjs info --stay; then echo "HELD IN ITS LOADER $(date +%T)"; exit 0; fi
  fi
  sleep 0.15
done
echo "TIMEOUT: the test unit did not appear"; exit 1
