# Progress

State of 2026-12-25 (UTC), after fix round 5 (`FIX5_BRIEF.md`). What became of each finding of the fifth review: `FIX5_REPORT.md`. Details and evidence: `REPORT.md`. The rules that the software has to keep, and why it does: `DESIGN.md`.

**Version 1.5.0 is finished, and waits for the next review.** Everything without a frame has passed with it: `tests/all.sh docs/evidence/fix5`. On the real frame (the test unit, which belongs to somebody's home) ran the one short check that is allowed there for each version, `tests/frame_back.sh`; the owner's photos and settings were saved before it,
and put back and compared afterwards. What the tests have cost the frame is counted in `evidence/device-erases.md`, and that count goes on.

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
   that round (the panel driver never drew; a button press on battery could be lost), both fixed.
5. **Fix round 3**, version 1.3.0:
   - one decision for every job of the installer: which program is proven to work? In doubt nothing is erased (S1); the rest of a damaged note can be removed (S6)
   - every change of the photo list is written twice; an older list never takes the place of a damaged one; a photo that cannot be read keeps its turn (S2, S4, S8)
   - a drawing is counted before it begins, tries come later and later, and the timer and the button are read back before sleeping (S3, amendment 2)
   - our own reader and writer of the settings instead of the library that erased what it could not read; a version on trial cannot write anything (S5)
   - erasing always gets further, and what is left is said (S7); the page judges the health of a frame in one place, locks the list while it sends, and counts the memory a photo needs before it opens it (S9)
   - tools: time zone, lock of the port, radio check (S10, S11)
   - the **simulated board** (`fw/test/board`): the whole firmware on a simulated chip, for days, with random troubles. It found most of what stands in section 6 of the report
   - two extra checks of the finished fixes, each by three agents that had not written them and were asked to break them: photo store, starts and sleep with the settings, page and installer. The second one came after a first complete
     run on the real frame, which had found no fault of the new program. What they found is fixed, with a test each, or stands under "Known limits" (section 6 of the report); after that everything ran again, on the computer and on the frame
   - every test on the real frame (`tests/frame_back.sh`): update from 1.2.0, faults, battery, rounds, erasing, a full frame, the clock, interrupted updates and installations, going back to the original software and forth

6. **Fix round 4**, version 1.4.0 (fourth review: NO-GO, 2 blockers):
   - the rules first (`DESIGN.md`), then every place where 1.3 could break them; what could not follow from the design was rebuilt, not patched
   - a photo gets into the list only by an upload; an empty list needs positive evidence; everything else is "lost" or "cannot be read" (Q1, Q11)
   - a round stays open until each of its photos has been shown or deleted; a page on the screen says so once (Q2); a new order begins the round anew, mixed or not (Q10)
   - settings: three complete copies, two must agree; "unknown" is a state of its own up to the page (Q5, Q6, Q7)
   - what proves that a program works: its own word while it is held, or the original byte for byte. Nothing in the loader's record (Q3)
   - the command LOADER: the frame says itself that it holds still; in the loader its panel is held in reset (Q4)
   - every waking period on battery ends, enforced by the chip's own watchdog, also in the chip's loader (Q8)
   - two pages: the photo page for the family, and the installer page for everybody, with `INSTALL.md`; `RELEASE.md`, and a public copy without history
   - an independent observer over whole simulated lives, random lives of board and pages, a walk from one state of the settings to the next with every kind of failure (not to its end); and four agents that had written nothing of it and only tried to break it. What they found is in `FIX4_REPORT.md`, section 7
   - on the real frame: the update from 1.3.0 through the installer page with the owner's photos on it, faults, battery, rounds, erasing. Cut-off installations, the way back to the original software and forth, and the long limits: with earlier builds of the same day
   - amendment 2 of the brief: the frame is a gift. The long run was stopped, the scripts for the real frame are a short check now, and a count of its erases was begun

7. **Fix round 5**, version 1.5.0 (fifth review: NO-GO, 2 blockers):
   - the rules first again (`DESIGN.md`, sections 1, 3, 7 and 8), and those for the settings on a model of the rules alone (`fw/test/model`), before anything was built
   - settings: a log in three places instead of three records. Nothing is written over any more; what counts is decided by what stands there, never by a number of tries or restarts; "saved" and "not saved" are only said when a new reading has shown it (F1, F5, F8)
   - one proof for a version on trial: a whole place of the settings erased, written and read back, twice (F4)
   - the way into the loader and out of it: the chip's own watchdog runs from the first command to the start of the program, and the time that a permission lasts is looked at right before each reset (F2, F3)
   - the page never deletes, empties or replaces a file with the owner's copy; a repair says before what will be lost, and looks at everything anew (F6)
   - "asleep since" is written down before every sleep, so a crash cannot turn sleep into time awake; after a row of crashes the frame goes on trying by itself (F7)
   - each finding of the review has a test that fails on 1.4.0 and passes now, and the reviewer's own programs run in `tests/reviewer_probes5.sh`
   - six helpers who had written nothing of it tried to break one part each, and three others read everything. What they found is in `FIX5_REPORT.md`, section 5
   - the owner's measure came near the end (`FIX4_BRIEF.md`, amendments 3 to 5): one realistic event at any moment is handled, several at once are known limits; no more models and campaigns, and nothing new in the tests
   - on the real frame: the short check. Its step with three photos ran three times, because the test was wrong twice; the sleep without the cable waits for somebody who pulls it

## Waiting for J.T. (NEEDS_JT.md)
A look at the frame: are the photos and settings back? A decision before the project becomes public (its old history). May 128 bytes be read from the memory chip in a special way? Then: the frame without its cable, the real button, real photos on the screen, which side is up for upright photos, the installer page on Windows, current measurements against the
original software.

## Next
Sixth independent review. No other frame before it. After a GO: a round that makes the project smaller (amendment 5; what can go first stands in `FIX5_REPORT.md`, section 7), the page made prettier, as a round of its own, and the first release (`RELEASE.md`).

## Later, not started
Optional home WiFi picture server (`DEVELOPER.md`, "Adding the home WiFi picture server later").

## Blockers
None in the code that are known. The open points above need a person.
