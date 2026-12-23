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
