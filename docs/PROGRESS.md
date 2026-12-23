# Progress

State of 2026-12-23, fix round 3 under way (`FIX3_BRIEF.md`). What became of each finding of the second review: `FIX2_REPORT.md`. Details and evidence: `REPORT.md`.

## Fix round 3: where the work is
The work is split into five branches, each in its own folder `.claude/worktrees/agent-…`. When a part is finished it is merged into the first one, and that one into `master`.

| Findings | Branch `worktree-agent-…` | State |
|---|---|---|
| S3, S10, S11, amendment 2, simulated board, integration, reports | `a5500374030db912b` | the first branch: everything finished is here, not all of it in `master` yet |
| S2, S4, S7, S8: photo memory and rounds | `a20f04197cf65ac8c` | merged; a last correction is being written there (a photo found after a power cut gets its record before anybody is told) |
| S1, S6: installer, `RESTORE.md` | `acf77b75cc0440dcf` | finished and merged |
| S5: settings | `a51c48ccd772817db` | being finished: own reader and writer of the settings sectors. Until it is merged `test_health.c`, the story `bit` and `board.mjs settings` fail |
| S9, and the page's side of S6 to S8 | `a0c531228ebaf7896` | merged; random lives of the page are being written there |

After the merges, in this order:
1. all stories and some random lives of the simulated board into `fw/test/run.sh`; check `fw/libraries.txt` (the settings library is not linked any more)
2. `fw/build.sh`, `fw/build.sh bench`, `fw/build.sh compare`, `tools/make_notices.py`, `node web/build.mjs`: release 1.3.0
3. `tests/all.sh docs/evidence/fix3`, and `tests/reviewer_probes.sh` with the reviewer's folder → `reviewer-probes.txt`
4. fill in the places marked with `@@` in `REPORT.md` and `FIX3_DRAFT.md`, rename the draft to `FIX3_REPORT.md` with `FIX3_REPORT_DONE` as its last line, merge into `master`. Not before everything is
   finished: the script that runs the sessions takes that line as the end of the round.

The test frame is away: `tests/frame_back.sh` has all hardware tests in their order. All of them have been tried without the frame, on the simulated board or the simulated chip.

## Done
1. **Version 1.0** (2026-12-22/23): firmware, page, installer, tests, guides. First review: NO-GO, 4 blockers.
2. **Fix round 1**, version 1.1.0: original loader and table stay, updates never touch the confirmed version, deleting erases, no waiting without evidence of a
   computer. Second review: NO-GO, 6 blockers.
3. **Fix round 2**, version 1.2.0:
   - amendment 3: every photo once before any photo again, for button, timer and page, over sleep, restarts, updates and power cuts
   - photo index as the only authority: nothing is free because it cannot be read; "to be erased" is recorded first
   - the screen has its own record; a failed refresh is repeated; a watch ends a panel that hangs
   - a version confirms itself only when settings and storage have proven to work
   - a copy counts only if it equals the whole frame; loader and table are never written; doubtful start records stop everything
   - uploads without an answer are cleared up first; one photo is opened at a time; "Updated" only when the frame itself has said so
   - the reviewer's counterexamples are tests that fail on the code of fix round 1 and pass now
4. **On the test frame**: rounds, faults, interrupted updates, going back and first installations, a real update from 1.1.0. They found two serious mistakes of
   this round (the panel driver never drew; a button press on battery could be lost), both fixed.

## Waiting for J.T. (NEEDS_JT.md)
Chrome on Windows, the button with the cable unplugged, real photos on the screen, which side is up for upright photos, current
measurements against the original software.

## Next
Third independent review. No other frame before that.

## Later, not started
Optional home WiFi picture server (`DEVELOPER.md`, "Adding the home WiFi picture server later").

## Blockers
None in the code that are known. The open points above need a person.
