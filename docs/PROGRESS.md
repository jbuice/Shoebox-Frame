# Progress

State of 2026-12-24, after fix round 3 (`FIX3_BRIEF.md`). What became of each finding of the third review: `FIX3_REPORT.md`. Details and evidence: `REPORT.md`.

**Version 1.3.0 is finished, and all its tests have run on the real frame** (90:64:9B:xx:xx:xx, back since 19:44 UTC; `REPORT.md`, "What was tested on the real frame"). The owner's photos and settings were saved before that and put
back afterwards. The whole run can be repeated with `bash tests/frame_back.sh`; it takes a good two hours.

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

## Waiting for J.T. (NEEDS_JT.md)
A look at the frame: are the photos and settings back? Then: the real button, also with the cable unplugged; real photos on the screen; which side is up for upright photos; current measurements against the original
software. (The page in Chrome on Windows: passed, 2026-12-23.)

## Next
Fourth independent review. No other frame before it. After a GO: the page made prettier, and the new name, as a round of its own.

## Later, not started
Optional home WiFi picture server (`DEVELOPER.md`, "Adding the home WiFi picture server later").

## Blockers
None in the code that are known. The open points above need a person.
