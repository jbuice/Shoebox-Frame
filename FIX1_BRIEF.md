# Fix round 1: close every finding of the independent review (J.T. approved, 2026-12-23)

An independent reviewer (OpenAI gpt-6.3-astra) reviewed your build and said NO-GO:
review/out/ASTRA_REVIEW.md (4 BLOCKER, 9 MAJOR, 4 MINOR, plus "Corrections to the hardware report").
J.T. says: implement the fixes. BRIEF.md (with amendments 1 and 2) and all hardware-safety rules still apply in full:
only MAC AA:BB:CC:DD:EE:FF, never a full-chip erase, backups in backups/ are read-only.

## Do
1. Read the whole review. For EVERY finding (B1-B4, M1-M9, N1-N4, and each hardware-report correction): verify it
   against the code first. If it is real, fix it properly (the reviewer's "Fix" is a suggestion, not an order; a
   better fix is fine). If you are sure it is wrong, say why with evidence. Nothing may be silently skipped.
2. Blockers get tests that FAIL on the old code and pass on the new (fault injection where needed):
   - B1 backup receipt: a failed/blocked/cancelled save can never count as a backup; restore needs a verified copy
     of THIS frame.
   - B2 write target: identity bound to the connection and rechecked right before every write; disconnect during a
     dialog cancels. Keep the bench MAC allowlist in the dev tools; for the family release, the page must show the
     frame's name/MAC and get confirmation for destructive actions.
   - B3 install/update atomicity: never overwrite the confirmed-good app; updates app-only; interrupted first install
     and interrupted update both recover. Exercise interruptions on the real unit (cut the write midway, reboot,
     prove it boots and USB is reachable).
   - B4 store mount: a read error must never make photos look free; no update confirmation on a failed mount.
3. Majors: M3 battery - remove awake waits on battery without host evidence, bound stuck-button behaviour, verify
   peripherals off in sleep; report measured awake time per wake for button, timer and reset paths. M6 delete must
   really erase the photo's flash (slot-confined, never a chip erase) and replace it on screen. M7 hard pixel/memory
   limits before decode, worker timeouts. M8 fail-closed no-radio check (test empty/missing/one/many matches).
   M9 licence: make the MPL source for modified files obtainable from the page itself. M4 no fault-injection
   commands in release builds. Others as written.
4. Re-run the full test suite: unit tests, page tests, and the hardware tests on the unit. Fix REPORT.md so every
   claim matches the evidence (the reviewer listed corrections).
5. Write docs/FIX1_REPORT.md FIRST section: one line per finding - status (FIXED / WRONG + why), what changed, test
   name + evidence file. Update PROGRESS.md, REPORT.md, NEEDS_JT.md. Small git commits as you go.
Reply with a 6-line summary when everything is done.

## AMENDMENT 3 (J.T., 2026-12-23 01:50Z) - binding: no repeats until every photo has been shown
"I want to make sure this version of the firmware only shows a picture once until it goes through all the pictures
that have been loaded on the frame." Applies to the auto-rotation timer AND the button, in BOTH orders:
- In order: already cycles; confirm it survives sleep/reboot/power loss and resumes where it left off.
- Shuffle: the current code (fw/main/main.c ~95, esp_random() pick each time) CAN repeat - replace it with a
  shuffle-bag: a random permutation of all photos, shown one by one; a new permutation only after every photo has
  been shown once; the first photo of a new round must not be the last photo of the previous round.
- The cycle position/permutation persists across deep sleep, reboots, firmware updates and power loss (store it,
  with wear in mind). Newly uploaded photos join the current round (shown before the round ends); deleted photos are
  dropped from it; reorder from the page restarts the round in the new order. "Show now" from the page and the
  previous-photo button do not break the guarantee for the rest of the round (document exactly how they count).
- Test: host unit test over many rounds and random upload/delete/reboot sequences proving no photo repeats within a
  round and every photo appears once per round; plus a short hardware test. Report it in FIX1_REPORT.md as "A3".
