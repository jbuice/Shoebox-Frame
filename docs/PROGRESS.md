# Progress

State of 2026-12-23, after fix round 1. What became of each finding: `FIX1_REPORT.md`. Details and evidence: `REPORT.md`.

## Done
1. **Version 1.0** (2026-12-22/23): firmware, page, installer, tests, guides; both amendments. Reviewed independently: NO-GO, 4 blockers.
2. **Fix round 1**, firmware and page 1.1.0:
   - the original loader and partition table stay; the original program, and later the confirmed version, is never overwritten by a trial
   - a copy counts only when it was read back; every write is bound to one frame
   - photo memory closes itself when it cannot be read; deleting erases
   - no waiting for a computer on battery without evidence of one; stuck button; voltage before every refresh
   - test commands only in bench programs; radio check that fails closed; MPL source and notices inside the page
   - the tests for the blockers fail on the reviewed code and pass now
3. **On the test frame**: installations, updates and going back were cut off by hard resets and broken on purpose; all device tests repeated with
   the final program. They found one more bug, now fixed: a press at the very moment of falling asleep restarted the frame.

## Waiting for J.T. (NEEDS_JT.md)
Chrome on Windows, the button with the cable unplugged, a real photo on the screen, which side is up for upright photos, current
measurements against the original software.

## Next
Second independent review. No other frame before that.

## Later, not started
Optional home WiFi picture server (`DEVELOPER.md`, "Adding the home WiFi picture server later").

## Blockers
None.
