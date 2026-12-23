# Fix round 2: close every finding of the independent re-review (J.T. approved the fix loop)

The reviewer (gpt-6.3-astra, a deeper pass this time: 55 calls, its own fault-injection probes) re-reviewed fix
round 1: NO-GO. Read ALL of review_r2/out/ASTRA_REVIEW.md and the probe logs in review_r2/out/ (probe.log,
rotation-probe.log, installer-probe.log, health-probe.log). Your fix-round-1 notes: docs/FIX1_REPORT.md.
BRIEF.md (amendments 1, 2 AND 3) and all hardware-safety rules apply in full: only MAC AA:BB:CC:DD:EE:FF, never a
full-chip erase, backups/ read-only and never replaced.

## Priority 1: AMENDMENT 3 (J.T.'s requirement) is still not implemented - R0
"Only show a picture once until it goes through all the pictures loaded on the frame." The reviewer got 1 -> 2 -> 1
with three photos. Implement exactly what BRIEF.md amendment 3 and R0 describe: one durable round of stable photo IDs
for timer, button and page; shuffle = permutation per round with a last/first guard; additions join the round,
deletions leave it, reorder restarts it; progress committed only after a confirmed draw; survives sleep, reboot,
update and power cut; wear measured. Host test over thousands of random rounds with upload/delete/reorder/reboot/
power-cut sequences proving no repeat within a round and full coverage; reproduce the reviewer's 1,2,1 and 1,3,1
probes as regression tests; short hardware test.

## Priority 2: blockers R1-R5, then majors R6-R10, minor R11, the report corrections, and the release gates
- Verify each against the code, fix it or reject it with evidence; nothing silently skipped.
- Turn every reviewer counterexample (the probe logs) into a regression test that fails on the fix-1 code and passes
  now; for storage faults check raw slot bytes after remount (deleted photo bytes really gone, live photos intact).
- R1: a backup is only authoritative if it matches a full verified read of the pristine unit; never replace an
  existing receipt; never write the loader/table in a routine path. R2: refuse any ambiguous/unknown OTA state
  before erasing. R3/R4: never infer free from corrupt; durable allocation/erase intent; display state separate
  until confirmed. R5: no confirmation without verified critical reads and saves.
- Battery (R9 + amendment 2): bounded awake paths only; list them with bounds.
- Hardware tests on the unit as before (interrupt real writes, prove it always starts and stays reachable). If the
  frame falls asleep in stock firmware and you need a button press, write it in docs/NEEDS_JT.md (a watcher relays
  it) and carry on with everything else; avoid states that need a press where you can.

## Report
docs/FIX2_REPORT.md, first section: one line per finding R0-R11 + each report correction - FIXED / REJECTED (why) -
change - regression test - evidence file. Mark "A3" explicitly. Update REPORT.md (claims = evidence only),
PROGRESS.md, NEEDS_JT.md. Small git commits. Reply with a 6-line summary when done.
