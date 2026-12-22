# Progress

## Done
- Read the brief and the reference projects; collected the hardware facts.
- Checked the stock backup: two identical copies, stock V1.1.21, partition table decoded.
- `tools/ttycheck.py` finds the port by MAC; `tools/catch.sh` parks the unit in the bootloader (read-only).

## Blocked
- Hardware: the unit is in stock deep sleep with USB off, after a reset I did for a boot log. Needs one button press
  (NEEDS_JT.md item 1). No flash writes have been made.

## Next
- ESP-IDF v5.5.7 install (running), then firmware, host tests and the web page, which do not need the unit.
- When the unit is back: prove recovery (restore stock, boot it), then flash our firmware.
