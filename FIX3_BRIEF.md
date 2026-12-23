# Fix round 3: close every finding of the third review (J.T.: "Go round 3 and add sub agents if needed to work faster")

The reviewer (gpt-6.3-astra, 81 calls, own fault-injection probes) reviewed firmware 1.2.0: NO-GO. Read ALL of
review_r3/out/ASTRA_REVIEW.md and every probe log/script in review_r3/out/. Earlier rounds: docs/FIX1_REPORT.md,
docs/FIX2_REPORT.md. BRIEF.md (amendments 1-3) and all hardware-safety rules apply in full: only MAC
AA:BB:CC:DD:EE:FF, never a full-chip erase, backups/ read-only and never replaced.

## Speed: use subagents (J.T. asked for it)
Use Claude Code's Task/subagent tool to work in parallel on INDEPENDENT pieces, e.g. one subagent per area:
(a) store/deletion/allocation faults S2, S4, S7, S8; (b) installer/restore/receipt S1, S6, S10, S11 (web + tools);
(c) display/crash-limit/sleep ordering/battery S3 + amendment-2 audit; (d) settings/trial confirmation S5 and page
status S9. Give each a precise brief and file ownership so they don't edit the same files; you integrate, review
their diffs and own the result. ONLY YOU (the main agent) touch the serial port / test frame, one test at a time;
subagents work on host code, host tests and simulations only.

## Do
1. Every finding S1-S11, the amendment-2 awake-path audit ("not met"), and the claims section: verify against the
   code, fix it or reject it with evidence. Nothing silently skipped.
2. Re-run the reviewer's own probes from review_r3/out/ against the new code and add each counterexample as a
   regression test that fails on 1.2.0 and passes now. For storage: raw slot bytes after remount (deleted photo
   bytes truly gone, live photos intact, no stuck re-erase loop). Think one layer deeper than the probe: what is
   the general class of failure, and does the fix close the class, not just the instance?
3. Amendment 3 must keep holding under faults (no unseen photo consumed on a read miss).
4. Hardware tests on the unit as before. If the frame needs a button press, write it in docs/NEEDS_JT.md (a watcher
   relays it to J.T.) and keep working on everything else.
5. docs/FIX3_REPORT.md first section: one line per finding - FIXED / REJECTED (why) - change - regression test -
   evidence. Update REPORT.md (claims = evidence only), PROGRESS.md, NEEDS_JT.md. Small git commits. Bump firmware
   to 1.3.0. Reply with a 6-line summary when done.
