# Progress

State of 2026-12-23. Details and evidence: `REPORT.md`.

## Done
1. **Hardware facts and backup**: read the brief and the reference projects; checked the backup of the test unit.
2. **Recovery proven** before our first flash: original software written back, V1.1.21 started.
3. **Firmware**: photo store safe against power cuts, USB protocol, panel driver, button, low battery, safe mode, no radio code.
4. **Amendment 1**: Off, 1, 2, 4, 6 h, Daily with a time of day; clock from the computer; tested over restarts and updates.
5. **Amendment 2**: sleeps at once on battery, wakes only by button and timer. No USB power signal found on this board, so
   connecting is "plug in, press the button once".
6. **Page**: crop with face detection, exact preview, HEIC, sending with checks, gallery, settings, install, update, restore.
7. **Owner's photos of the screen** (upright, colours right) showed that the case covers about 10 pixels at each edge: texts and
   battery sign moved inwards, "Whole photo" and the preview take it into account.
8. **Clock**: drift in deep sleep cut from 8 minutes to well under 2 minutes a day.
9. **Tests** on the test unit, in the browser and on the PC; user guide, protocol, restore and developer notes, report.

## Waiting for J.T. (NEEDS_JT.md)
Chrome on Windows, the button with the cable unplugged, a real photo on the screen, which side is up for upright photos, sleep
current.

## Later, not started
Optional home WiFi picture server (`DEVELOPER.md`, "Adding the home WiFi picture server later").

## Blockers
None.
