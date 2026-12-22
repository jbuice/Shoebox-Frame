#!/bin/bash
# Wait for the test unit to appear on USB, then park it in the ROM bootloader (read-only command).
cd "$(dirname "$0")/.."
ET=${ESPTOOL:-$HOME/.local/share/espenv/bin/esptool}
END=$((SECONDS + ${1:-7000}))
while [ $SECONDS -lt $END ]; do
  if P=$(python3 tools/ttycheck.py 2>/dev/null); then
    echo "$(date +%T) seen on $P"
    if $ET --chip esp32c3 -p "$P" --no-stub --after no-reset read-mac; then echo "PARKED $(date +%T)"; exit 0; fi
  fi
  sleep 0.15
done
echo "TIMEOUT: unit did not appear"; exit 1
