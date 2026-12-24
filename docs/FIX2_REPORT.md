# Fix round 2: what became of every finding

> **Superseded.** The third review confirmed the program as built, the page and the normal operation, and found that most of these fixes hold only as long as faults come
> one at a time and go away again. Every row marked *(exception: S…)* claims too much without that exception. What counts now is `FIX3_REPORT.md`.

Final version: program 1.2.0, build `e48b8290e`, SHA-256 `1ab7abcf4a6f99e04625bfe7acb6ec9493eba78c4b974217e7902d0f2043c07c`; bench program with fault injection from the same
source, build `1c5675495`; page SHA-256 `594c7d44e52130a4002c5dac9309e77fc110f303d55a35de6eb53e544e917abe`. All tests on real
hardware ran on 90:64:9B:xx:xx:xx only. Reviewed code: `1aba9fd` (fix round 1). Evidence files are in `docs/evidence/fix2/`.

"Old code fails" means: the same test, run on the code of fix round 1 by `tests/on_old_code.sh`, fails there, with the reason printed
(`old-code-must-fail.txt`). For R0 the old program's own selection functions are cut out of its `main.c` and driven by `tests/old/rotation.c`.

## 1. One line per finding

| Finding | Status | What changed | Regression test → evidence |
|---|---|---|---|
| **R0 = A3** every photo once before any photo again | FIXED *(exception: S4)* | One round of photo ids for button, timer and page, kept in the photo index. Mixed: a new permutation per round, never beginning with the photo shown last. New photos join, deleted ones leave, a new order starts again at its first photo. A photo counts only when its refresh was completed and recorded. Skipped photos stay in line. | host: `test_round probes` with the reviewer's 1,2,1 and 1,3,1 (both ways) and reorder 3,1,2; `test_round SEED EVENTS`: 120 random sequences on the real round and storage code: 381,628 drawings in 68,881 rounds, 48,105 uploads, 41,566 deletions, 9,406 new orders, 82,231 starts, 53,994 power cuts (9,355 of them between the end of a drawing and its record), and the reviewer's sequences (`host-tests.txt`). Old code fails (4 cases). Real frame: `rounds` → `device-rounds.txt`; page update from 1.1.0 → `device-migration-110-120.txt` |
| **R1** a changed copy could become the original | FIXED *(exception: S6)* | Before the first installation all 16 MiB of the frame must equal the copy, also after the page was reopened. The receipt is written once and never replaced; afterwards only the copy with exactly its checksum is accepted. Copies that contain our software are refused. Loader and partition table are in no list of writable areas; if they differ, going back is refused. The page asks for a tick that a second copy exists. | unit: `R1 …` (3 tests: a changed byte in every region, reopened page, receipt cut off, other loader); old code fails (3). Real frame: `interrupted-original.txt`, `page-cycle.txt` |
| **R2** doubtful start records risk the confirmed version | FIXED *(exception: S1)* | One record must be complete, known and VALID. Missing, tied, contradictory, unknown and unfinished ones stop everything before the first erase. Update also wants the running program to say its half, build and "confirmed", and that must agree with the memory. The command line does the same. | unit: `R2 …`, `B3 R2 …` with the reviewer's states 5 and all ones, and both records missing; compared: not one byte changed; old code fails (2). Real frame: `interrupted-updates.txt` |
| **R3** wrong reads turn photos into free space | FIXED *(exception: S2)* | The index is the only authority on what a slot is for. An unreadable header makes a photo "damaged", never free; what nobody can explain is left alone. Not finding any index where one has been is a loss, not a first use. | host: `test_faults lasting`: full store, one bit wrong for good at mount and before the erase; no write, all bytes the same after remount; old code fails |
| **R4** deleted photo stays in the flash, or on the screen | FIXED *(exception: S2, S3, S7)* | "To be erased" is recorded before an upload programs its first byte and before a deletion begins, and stays until the slot was read back blank. Failed attempts are erased too. Ids are never used twice. The screen has its own record: last completed, being drawn, still to be replaced; only a completed refresh ends "a deleted photo may be visible". Failed refreshes are repeated, also with the rotation off. USER_GUIDE and REPORT corrected. | host: `test_faults copies`, `half`, `ids` (raw search in all slots after remount), `test_round retry`; old code fails (3). Real frame: `doubts` (refresh fails, panel hangs, restart while erasing), `offscreen`, `erased` → `device-doubts.txt`, `device-offscreen.txt`, `device-erased.txt` |
| **R5** "confirmed" although storage is broken | FIXED *(exception: S5)* | "Not there" and "cannot be read" are different answers. A version is confirmed only when the settings were really read and a value just written was read back. If the loader's records cannot be read it is "unknown": it changes nothing and restarts after 10 s, counted. Failed saves are reported and undone in memory too, also the time zone. No drawing before confirmation. | host: `test_health` with the real `settings.c` and `guard.c` and a fault at every single access; `review` = the reviewer's two cases; old code fails. Real frame: `doubts`, `failures` → `device-doubts.txt`, `device-failures.txt` |
| **R6** a second click stores a photo twice | FIXED *(exception: S8, S9)* | The numbers of an upload without an answer are kept per frame, photo and version, and asked for first of all next time, before the free space is looked at. The frame compares END with BEGIN. Exact positions, empty "done", every INFO field checked, LIST starts again at most 5 times. The numbers are lost when the page is closed: see 2. | unit: `R6 …` (3); page: `R6 the last free place` (last slot, all answers lost, "Send" again); old code fails (4; "all answers lost" fails there only because the function is new, the page test shows the behaviour) → `page-unit-tests.txt`, `page-browser-tests.txt` |
| **R7** decoding limits per job, not per page | FIXED *(exception: S9)* | One line for the whole page; no file is read before the one before it is done. An abandoned decode counts until it has ended. At most 404 photos and 1 GB of opened photos. The decoded size must be the announced one, and the sizes inside a WebP must agree. | page: `R7 photos dropped twenty times at once` (peak 1 read, 1 decode; old page 20 and 20); unit: `R7 WebP`; old code fails (2) |
| **R8** success reported for the wrong session | FIXED *(exception: S9)* | While a frame starts again only its address may connect. Success needs address, build just written, half just written, confirmed, no safe mode; everything else has its own message. The address is asked again right before delete, delete all, reset, update. Questions name the frame by name and address. | page: 5 tests `R8 …`: another known frame first, other build, same build from the old half, safe mode, endless check; old code fails (4 of 5; "other build" worked before) → `page-browser-tests.txt` |
| **R9** battery: missing limits | FIXED in the program; **current not measured** *(exception: S3)* | A watch independent of the main loop ends every refresh after 76 s: panel off, restart, counted. Every step of the panel driver has a limit (sum below 66 s, checked by the compiler). A timer that cannot be set leads to a counted restart. When nobody is there the frame sleeps after 4 minutes at the latest and comes back after 15 min, 1 h, 6 h, then daily if something is unfinished. All ways to be awake with their limits: REPORT.md, "Battery". Parity with the original software is not claimed. | host: `test_round retry`, `rules`. Real frame: `doubts` (hang ended after 77 s), `wake`, `stuck`, `lowbatt`, `crash` |
| **R10** test tools can leak photos and change the clock plan | FIXED *(exception: S10)* | What is read from the photo area is kept in a private folder in memory, new files only, mode 0600, removed whatever happens. The Python client sends the same four years of clock changes as the page. Tests remember and restore the time zone (new in INFO: `zone`) and compare every byte of the photos that were there. Two programs can no longer use the port at once. | every device test ends with "left as found: … every byte, the settings and the time zone" → `device-*.txt` |
| **R11** radio check weaker than described | FIXED *(exception: S11)* | Symbols come from the ELF file itself; program, ELF and map must belong together, sections must be filled, every global name must be in the map. Exactly the libraries in `fw/libraries.txt` (reviewed list), no other and none less. | host: `test_radio_check.py`: 14 late or early cuts of map and ELF, mixed builds, unreviewed library → `host-tests.txt`; `firmware-build.txt` |

### Corrections to the reports
| Correction asked for | Status | What changed |
|---|---|---|
| Page cycle used 1 MiB, not half a copy; the "foreign copy" was made from this one | FIXED | REPORT.md says "the first 1 MiB of a copy" and "this copy with a changed address", and that a plain download was used and the restart suppressed. |
| Cuts: time after the start or progress of the library, not a phase of the flash chip | FIXED | Said in REPORT.md, in `tests/interrupted.py` and on top of its logs. |
| Bench → release is no update between released versions | FIXED | 1.1.0 installed next to the original software, then a real update 1.1.0 → 1.2.0 through the page with five photos, their order and five settings → `device-migration-110-120.txt`. |
| Stamps not uniform | FIXED | Every device log names commit, changed files if any, test script, program, frame. Page logs name the page. REPORT.md no longer claims more than that. |
| "at worst" | FIXED | "worst observed, extrapolated". |
| "every flash step" | FIXED | "at sampled moments of a simulated flash and loader". |
| "all fixed", absolute limits | FIXED | REPORT.md lists what was seen; limits are called limits of single steps where that is what they are. |
| Claims in USER_GUIDE.md:57–59, REPORT.md:129–131, FIX1_REPORT.md:24, 35 | FIXED | Guide and report rewritten; FIX1_REPORT.md has a note on top and corrected lines. |
| 60 µA in NEEDS_JT.md is a reporting threshold, not acceptance | FIXED | NEEDS_JT.md, item 7. |

### Release gates
| Gate | State |
|---|---|
| 1. R0–R5 with the counterexamples as regressions, raw slot inspection | done for the counterexamples of that review *(not for the classes behind them: S1 to S5, S7)* |
| 2. R6–R11, claims, repeated host, offline, cut, comparison and identity checks on the exact candidate | done *(exceptions: S8 to S11)*: `host-tests.txt`, `page-unit-tests.txt`, `page-browser-tests.txt`, `old-code-must-fail.txt`, `reproducible-build.txt`, `info-after-install.txt` |
| 3. bench run: clean install, interrupted recovery, real migration, rounds with changes and interruption, failed refresh | done on the test unit: `interrupted-*.txt`, `device-migration-110-120.txt`, `device-rounds.txt`, `device-doubts.txt` |
| 3. unplugged sleep and charge against the original software; Chrome on Windows; the real button; real photos in both directions | **open, needs a person**: NEEDS_JT.md |

## 2. Where the review was not followed to the letter
- **R0, power cut:** if the power goes in the moment between the end of a refresh and its record (well under a second), nobody can know that it
  was completed. The photo is drawn once more. That is the only repeat the random test allows, and it counts these cases.
- **R0, quick presses at the end of a round:** if several presses reach into the next round and would land on the photo already on the screen, it goes
  one further, and that photo keeps its place in the new round.
- **R1, separate recovery record:** there is none besides the receipt on the frame. A frame without a receipt is accepted for going back only if everything
  is still identical. Repairing a frame of version 1.0 (none exists besides the test unit, which has its original loader again) is not part of the page any more.
- **R1, two copies:** the page asks for a tick; it cannot see whether the second copy exists. After the receipt was cut off *and* the original software ran, the
  old copy no longer equals the frame; the page then asks for a new one. *(Corrected: the new copy was refused too, for the same torn receipt, so nothing was left to do. S6.)*
- **R3/R4, writing the index with every picture change:** needed for the round. Measured on the simulated flash: 1600 picture changes erased each of the 16 index sectors 200 times. One change every hour for 10 years: 10,950 erasures per sector; the chip is rated for 100,000 (`host-tests.txt`).
- **R6:** the numbers of an unanswered upload are kept in the open page, not on the disk. Close the page at that moment, send the same file again, and it can be
  stored twice; it can be deleted then. Keeping a list of family photos in the browser's storage seemed the worse choice.
- **R8, checking the address before every command:** done for everything that destroys something, not for "show" and "new order".
- **Going back to 1.1 by hand and forward again** (not offered by the page) leaves the old list of 1.2 in charge: old order, deleted photos listed as damaged. Found on the
  test frame (`device-120-110-120.txt`), described in RESTORE.md, not repaired: no frame except the test unit ever had 1.1, and a version that fails its trial has not written to the list.
- **R9:** the wait for the SPI bus before a short transfer has no limit of its own, because the driver offers none; the watch covers it. Current and comparison
  with the original software need instruments.

## 3. Found during this round, not in the review
- **My first 1.2.0 never drew anything.** ESP-IDF refuses a time limit at the start of a short SPI transfer, so every refresh failed after 0.1 s. All host tests had passed; the
  first refresh on the real frame showed it. The frame behaved as planned meanwhile: nothing was called shown, it kept trying, and it took the repaired program.
- **A button press that woke the frame on battery could be lost**: the program decided to sleep before it had looked at the button's event, so the frame woke and slept again without a
  new picture. The test `wake` on the frame found it. Now it does not sleep while a press is unread or its release is being reported → `device-wake.txt`.
- After several quick presses into a new round the photo on the screen was ticked off without having been drawn. The random test found it.
- One update of the test frame stopped in the middle with "invalid message" from the chip's loader. The frame started with the version it had, and the second try worked
  (`update-failed-write.txt`). The cause is not known; it did not happen again in any later write of a program (this counts the bench and release updates, `interrupted-updates.txt`, `interrupted-original.txt`, `device-migration-110-120.txt` and `page-cycle.txt`, apart from the cuts made on purpose).
- The flash tool died when the program reading its output had ended, and left the frame in its loader, which empties the battery. It now finishes properly.
- The main loop never erased deleted photos while a computer was connected (a mistake of this round, found before the first commit).
- **One slip outside the project folder:** the session's folder for temporary files lies in `~/.hermes/cache/scratch`, so temporary test folders of some early commands were created there, and
  removed again by the scripts. Nothing else there was read or changed; later commands used `/tmp`.

## 4. How to repeat it
`docs/DEVELOPER.md`, "Build and test". Results in detail, battery table and open points: `REPORT.md`, `NEEDS_JT.md`.

FIX2_REPORT_DONE
