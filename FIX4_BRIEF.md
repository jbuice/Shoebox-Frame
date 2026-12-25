# Fix round 4: close every finding of the fourth review (J.T.: "Fix them")

The reviewer (gpt-6.3-astra) reviewed firmware 1.3.0: NO-GO. Read ALL of review_fix3/out/ASTRA_REVIEW.md and every
probe/simulation log and script in review_fix3/out/ (runs/, simulations/, V/ logs, replay, hold.c, unplug.c, etc.).
Earlier rounds: docs/FIX1_REPORT.md, FIX2_REPORT.md, FIX3_REPORT.md. BRIEF.md (amendments 1-3) and all hardware-safety
rules apply in full: only MAC AA:BB:CC:DD:EE:FF, never a full-chip erase, backups/ read-only and never replaced.
The owner's photos and settings on the test frame: save them first, put them back at the end (as in round 3).

## Speed: use subagents, as in round 3
One subagent per independent area with clear file ownership; only you touch the serial port / test frame, one test
at a time. Cap memory for host tests (ulimit -v, ASAN_OPTIONS) - a runaway test was OOM-killed twice in round 3.

## The findings (reviewer's numbering) - all of them
- Q1 BLOCKER: a false blank at mount can turn deletion into a fresh import (deleted photos come back).
- Q2 BLOCKER under amendment 3: three rapid wakes with a read problem exhaust an unseen picture (1,2,1,2 before 3).
- Q3 High: VALID is not independent proof of successful execution (recovery gate).
- Q4 High: "Check frame" can reset into the installer while the panel is refreshing.
- Q5 High: two damaged metadata bits silently substitute default settings.
- Q6 High: incomplete health streak and settings proof.
- Q7 Medium: a failed settings acknowledgment is not a rollback.
- Q8 High under amendment 2: unplug inherits a USB delay (4 min awake after unplugging); final fallback can poll
  indefinitely. Every awake path on battery needs a hard bound.
- Q9 Medium: a lost receipt can mark a different orientation sent.
- Q10 Medium, amendment 3 even without faults: shuffle ignores a reorder for the current round.
- Q11: the lower-confidence legacy edge and ID scope.
- Every prior finding the review marks PARTLY or OPEN (S1, S2, S4, S5, S9, R0, R2, R4, R5, R6, R9): close it.

## Owner decision (J.T., 2026-12-24): move factory restore OUT of the family page
"Yes, move it." The family page (web/picpak.html) keeps only what family members need: add/crop/send photos, the
gallery, settings, and safe firmware UPDATES of our own software. **Going back to the original (factory) software
moves to a separate owner-only page** (e.g. web/owner.html, built from the same sources), and so does the FIRST
install onto a stock frame with its backup step: J.T. installs all six frames himself before giving them away. The
family page must have no path at all that writes the factory image or erases the stock copy; it should say "ask J.T."
if a frame is not running our software. Keep all the safety gates in the owner page. Update docs (USER_GUIDE for
family, an OWNER_GUIDE for J.T.), tests and the README screenshots list. This should remove whole classes of
findings (S1, R1, R2, Q3) from the family page; say which in the report.

## Close the CLASS, not the instance
Four rounds have each found new storage and recovery cases. Before patching, step back: write down the invariants
the store must hold (a deleted photo can never return; an unseen photo can never be skipped or repeated; a damaged
read is never taken as "empty" or "default"), and check whether the current design can guarantee them. If a simpler
design guarantees them by construction (for example: refuse to act on any metadata that is not positively
verified, treat "unknown" as its own state everywhere, never infer emptiness from a failed read), you may
restructure, with migration from 1.2/1.3 kept and tested. Say in the report which you chose and why.

## Do
1. Every finding above: verify against the code, fix it or reject it with evidence. Nothing silently skipped.
2. Re-run the reviewer's own simulations and probes from review_fix3/out/ against the new code and add each one as a
   regression test that fails on 1.3.0 and passes now. Then write NEW simulations for the invariants above, with
   randomised fault timing (thousands of runs), not just the reviewer's cases.
3. Hardware tests on the unit as before, including unplugged awake time after each wake type. If the frame needs a
   button press, write it in docs/NEEDS_JT.md (a watcher relays it) and keep working on everything else.
4. docs/FIX4_REPORT.md first section: one line per finding - FIXED / REJECTED (why) - change - regression test -
   evidence. Update REPORT.md (claims = evidence only), PROGRESS.md, NEEDS_JT.md. Small git commits. Bump firmware
   to 1.4.0. Do not restyle the page (a design round comes later). Reply with a 6-line summary when done.

## AMENDMENT (J.T., 2026-12-24 ~14:30 UTC) - supersedes "owner-only page" above
"This firmware needs to be easily installable for anyone. I am making the project public on GitHub."
So the split stays, but the second page is NOT owner-only: it is a public **installer page** (web/install.html) that
any PICPAK owner, non-technical, on Windows + Chrome or Edge, can use to: 1) save and verify a full copy of their
frame's original software (required, explained in plain words, with where to keep it), 2) install Shoebox, 3) update
it, 4) go back to the original from their own saved copy. Design it as a step-by-step wizard with one action per
screen, plain words, big buttons, clear "do not unplug" moments, and a recovery path for every failure (button
press, cable, wrong frame, closed tab). All the safety gates stay. The photo page (web/picpak.html) has no install,
restore or factory-image path; it links to the installer when a frame is not running Shoebox.
Also: docs/INSTALL.md for strangers (what you need, step by step, how to undo, known limits), README install section
pointing at a GitHub Release with both HTML files attached and at GitHub Pages if enabled, and a release checklist.
Never put anyone's backup or frame-specific data in the repository. Astra's review judges this page as the main
safety surface: a stranger with one frame and no help must not be able to brick it or lose the original.

## AMENDMENT 2 (J.T., 2026-12-24 ~22:45 UTC): spare the test frame - it is a gift
"Let's not torture test the frame currently plugged in, please. It's still a gift and I don't want to reduce its life."
From now on, and in every later round, the real frame gets only a SHORT functional check per release: install or
update once, send a few photos, one rotation, one sleep/wake, confirm settings and photos survive, restore the
owner's photos. NO deliberate flash corruption, fault injection, endurance or repeated-write loops, power-cycle or
reset loops, brown-out or cable-pull series, or long refresh runs on the hardware. All stress, fault and wear testing
runs in the simulator (simflash / random lives) only. Keep a running count of flash erases per region done on the
device and report it in the FIX report. If a finding truly cannot be closed without hardware stress, write it in
docs/NEEDS_JT.md and ask; do not do it.

## AMENDMENT 3 (J.T., 2026-12-25 ~14:30 UTC): be reasonable - realistic failures only. OVERRIDES "be thorough".
J.T.: "We don't need any research project. Let's be more reasonable. Failures like that are probably not going to
happen." This governs the builder AND the reviewer from now on, and overrides any "be thorough / every failure
case" wording elsewhere.
**Must be handled (blocker if not):** ONE realistic event at any moment: power or battery dying, USB cable pulled,
browser tab or computer closed/asleep/crashed, a full frame, an odd/huge/unsupported photo, a double click or a
second press, the wrong frame or a non-frame on the port, a saved-copy file that can't be written or read (USB stick
pulled), and normal wear over 5 years of ordinary use. Anything that can delete, overwrite or lose the owner's only
copy of the original software from one such event stays a blocker.
**Not a blocker (list under "Known limits" in README/INSTALL, rate MINOR):** two or more independent faults at once,
spontaneous flash misreads or bit flips stacked on another fault, sub-second timing windows that need repeated tries,
damaged hardware, and deliberately hostile users.
**GO / GO WITH FIXES** = no blocker under the "must be handled" list. Reviewer: judge by likelihood in a real home,
state the realistic trigger for every blocker or high, and downgrade anything that needs a stacked fault.
**Builder:** stop formal models, mutation testing and million-life campaigns beyond what you already have; keep the
existing suites green and add ordinary regression tests for realistic cases. Finish the round in hours, not a day.

## AMENDMENT 4 (J.T., 2026-12-25 ~14:30 UTC): "This needs to get done today." Time boxes.
- Builder: hand off round 5 (report written, suites green) by **17:00 UTC**. Anything not done by then that is not a
  realistic blocker goes to Known limits or a follow-up list. Later rounds, if any: 2 hours, blockers only.
- Reviewer: finish and SAVE out/ASTRA_REVIEW.md within **90 minutes**. Save a first full version within 45 minutes,
  then improve it. Check the prior findings and look for realistic blockers (AMENDMENT 3); do not run long
  campaigns. GO WITH FIXES is the right verdict when only small, clear fixes remain.

## AMENDMENT 5 (J.T., 2026-12-25 ~14:40 UTC): smaller code base
"Let's reduce the lines of code back to 1.2 or 1.3 levels. We don't need all these test harnesses in the code base."
For the rest of this round: add NO new test harness, simulator, model or campaign; any new test is a short ordinary
regression test. A separate cleanup round after the GO will slim the repository (CLEANUP_BRIEF, written by Avery).
