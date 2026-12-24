# Fix round 1: what became of every finding

> **Superseded.** The second review found that several of these fixes were not complete (B1, B2, B3, B4, M1, M3 to M8, N4). What counts now is `FIX2_REPORT.md`.
> Two lines that claimed more than was true are corrected below and marked *(corrected)*. "Cut at every flash step" was: at sampled moments of a simulated flash.

Final version: program 1.1.0, build `820d6a5f9`; bench program with fault injection from the same source, build `a085082f1`. All tests on the real frame ran on
90:64:9B:xx:xx:xx only.

Reviewed code: `3c04248`. All evidence files are in `docs/evidence/fix1/`. "Old code fails" means: the same test, run on the reviewed
code by `tests/on_old_code.sh`, fails there (`old-code-must-fail.txt`).

## 1. One line per finding

| Finding | Status | What changed | Test → evidence |
|---|---|---|---|
| **B1** backup "saved and checked" without a file | FIXED | A copy counts only after the saved file was read back and is equal to what was read from the frame. A plain download must be chosen again. Cancelled, refused, blocked, full disk, cut short: nothing can be installed. One strict check for page and tool: length, original table, both checksums of the original program, address in the serial number record. A receipt on the frame says which copy belongs to it. | page: `B1 …` (4 tests), unit: `B1 …` (3 tests); old code fails → `page-browser-tests.txt`, `page-unit-tests.txt`, `old-code-must-fail.txt` |
| **B2** another frame than the confirmed one | FIXED | Port, address and approval belong together; unplugging cancels an open question. The address is read again on the open connection before every write. Questions name the frame and its address. Unknown frames are not touched without a click. Test tools check the USB serial number on the port they really opened. | page: `B2 …` (5), unit: `B2 …`; old code fails → same files |
| **B3** first installation and update not atomic | FIXED | Loader and partition table are never written. The original program stays in its half, ours goes into the other, one record switches over, and a version that does not prove itself is dropped by the loader. An update never touches the confirmed version. | unit: `B3 …`, cut at every flash step; old code fails → `page-unit-tests.txt`. Real frame: 5 cuts of an installation, 4 of an update, 3 of going back, two programs that crash: something started every time → `first-install.txt`, `updates.txt`, `restore-interrupted*.txt` |
| **B4** read error makes photos look free | FIXED | The store opens only after a complete scan. Otherwise nothing is listed, written or erased, uploads get their own error, and a new version is not confirmed. After a failed write it is read again first. "Delete everything" is one record: all or nothing. | host: `test_faults` mount, disturbed, live; old code fails → `host-tests.txt`. Real frame: `failures` → `device-failures.txt` |
| **M1** shortcuts around the protection | FIXED | `ppflash.py`, `otadata.py` and the HEX file are gone. `ppflash.mjs` uses the installer of the page and has no command for writing to an arbitrary place. The raw 16 MiB write is out of RESTORE.md. The destructive page test wants an explicit option and an empty frame. Device tests put photos, order and settings back and compare. | every device test ends with "left as found" → `device-*.txt` |
| **M2** low-voltage guard bypassed at a button wake | FIXED | Every refresh on battery needs a voltage measured right then, with the button up; five tries, otherwise no refresh. Cut-off history is cleared only by a complete refresh. | host: `rules`; real frame, through the real path: `lowbatt` → `device-lowbatt.txt` |
| **M3** awake waits, stuck button, peripherals | FIXED, current still to be measured by J.T. | Waiting only while the data lines show a computer, also after a reset and in safe mode. A button held for 10 s is ignored and the frame sleeps. Motion sensor read back as off; panel obeys no command in its sleep. | host: `rules`; real frame: `wake`, `stuck`, `failures` → `device-wake.txt`, `device-stuck.txt`, `device-failures.txt` |
| **M4** fault injection shipped, silent failures | FIXED | Test commands exist only in bench builds; the build and a device test check that. Failed settings writes are reported and undone, unreadable settings are never erased by themselves. A version confirms itself only when photo memory, settings, tasks and USB work. Bounded work per poll. | `release`, `failures` → `device-release.txt`, `device-failures.txt`; page: `messages` → `page-browser-tests.txt` |
| **M5** double upload, malformed answers | FIXED | Each upload has a number that is stored with the photo; asking again returns the first result, also after a restart. The page checks version, status byte, exact lengths and list bounds. | unit: `M2 every photo arrives exactly once` and 3 more (numbered M2 there); page with 17 lost requests → `page-unit-tests.txt`, `page-browser-tests.txt`; real frame: `storage` → `device-storage.txt` |
| **M6** deleted photo stays | FIXED | The 32 KiB of the photo are erased, inside the photo area only. The screen is compared with the store at every start. INFO says what is left to erase and whether the screen still shows a deleted photo. | host: `erased`; old code fails → `old-code-must-fail.txt`. Real frame: `offscreen`, `erased` → `device-offscreen.txt`, `device-erased.txt` |
| **M7** huge or broken photos | FIXED | Size is read from the first bytes and limited before decoding (64 megapixels, HEIC 50, 20,000 per side, 150 MB). Decoder memory at most 1 GiB. One job at a time, time limits, stuck workers are replaced, no fallback in the window. | unit: `M7 …` (4) → `page-unit-tests.txt` |
| **M8** radio check can pass with matches | FIXED | `fw/check_no_radio.py` read map and symbol list and failed for libraries and names on a list of forbidden ones; there was no list of allowed ones, and a symbol list that had lost its end passed *(corrected)*. Empty, missing, one and many matches fail. The audit names the checksum of the shipped program. | `test_radio_check.py` → `host-tests.txt`; `fw/prebuilt/link-audit.json` |
| **M9** MPL source and notices | FIXED | The page contains `epd.c` and `epd.h` as downloads, byte for byte the compiled files, and a notice file made from what is really linked. | page: `M9 …` → `page-browser-tests.txt`; `tools/make_notices.py check` |
| **N1** crop and preview | FIXED | Without faces the crop is in the middle. Send is blocked while pictures are redrawn. The guide says where preview and screen differ. | unit: `N1 …` → `page-unit-tests.txt` |
| **N2** reproducibility | FIXED | Compiler, Rust and face model pinned and checked. No HEX file any more. | two more clean builds, decoder and face weights identical → `reproducible-build.txt` |
| **N3** wear and power cuts | FIXED | The position in the ring is kept in the index, so emptying and restarting does not begin at the first slot again. Meaning of an interrupted "delete everything" is in PROTOCOL.md. | host: 240 times upload, empty, restart: each slot erased 40 times; 6,576 simulated power cuts in the store tests → `host-tests.txt` |
| **N4** daily time and clock changes | FIXED | Eight clock changes (about four years) instead of one; the guide says so. | host: `schedule`; unit: time zone test; real frame: `schedule` → `device-schedule.txt` |

### Corrections to the hardware report
| Row | Status | What changed |
|---|---|---|
| Recovery, page cycle, failed update, final backup checks | FIXED | The page test now says in its log that it uses a normal download, a made-up foreign copy and a suppressed restart, and REPORT.md repeats it. The start of the original software is shown separately, by the command line. Interrupted and failed updates are logged now, and the final check of both backups too. → `page-cycle.txt`, `first-install.txt`, `updates.txt`, `info-after-install.txt` |
| Final build, update, settings | FIXED | Most logs start with commit, program, page or build; some say only "+ changes", some lack the address or the page's checksum *(corrected)*. The update test goes from one build to another and compares all five settings. It is still no update between two released versions; one from 1.0 to 1.1.0 was done early in this round with two photos and kept them, but its log was not kept. REPORT.md says that the button itself was not tested. → `device-keep.txt`, `device-schedule.txt` |
| Sleep, battery, guard, clock | FIXED, except what needs J.T. | Forced behaviour is called simulated. Raw pin values are in the log. Every drift run is logged, also the failed one. Parity with the original software is no longer claimed. Current, behaviour without the cable and drift over days are open in NEEDS_JT.md. → `device-failures.txt`, `device-drift*.txt` |

## 2. Where the review was not followed to the letter
- **B1, two copies:** the page asks for a second copy and offers a button, but does not force it. It cannot see whether the second one is on another disk.
- **B1, receipt:** without a receipt (frames installed with 1.0) a copy is accepted if the original settings area on the frame is identical to it.
- **B2, allowlist:** the page has none, because it is meant for all frames of the family. It names the frame and asks. The bench tools do have one.
- **B3, what remains:** going back from version *1.0* must replace loader and table. A cut in that moment (under a second) leaves a frame that only starts through
  the chip's own loader. That was not provoked on the real frame. Frames installed with 1.1.0 keep the original loader and never get there.
- **B3, what the old update did:** with an *unchanged* loader the reviewed update did survive cuts in the simulation. It failed with a new loader, and while a version
  was on trial. The tests cover exactly those two.
- **M3:** current and comparison with the original software were not measured; that needs instruments.

## 3. Found during this round, not in the review
- A press or release at the very moment of falling asleep restarted the frame; press and plan were lost. Fixed (`sleep.c`), test `stuck`.
- The page offered "Update now" while the frame was still restarting; a quick click asked for the port again. Fixed, test "whole way".
- The Espressif library waited forever when the cable was pulled during a write. Fixed (`flasher.js`), test "whole way".
- An interruption test of mine left the original software running; it went to sleep, and the test frame was away for two hours until its button was pressed. The tool now
  holds the frame at once.

## 4. How to repeat it
`docs/DEVELOPER.md`, "Build and test". Details of all results, battery table and open points: `REPORT.md`, `NEEDS_JT.md`.

FIX1_REPORT_DONE
