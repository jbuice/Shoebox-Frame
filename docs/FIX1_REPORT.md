# Fix round 1: what became of every finding

**IN PROGRESS: the results on the real frame marked @@ are still missing.**

Reviewed code: `3c04248`. All evidence files are in `docs/evidence/fix1/`. "Old code fails" means: the same test, run on the reviewed
code by `tests/on_old_code.sh`, fails there (`old-code-must-fail.txt`).

## 1. One line per finding

| Finding | Status | What changed | Test → evidence |
|---|---|---|---|
| **B1** backup "saved and checked" without a file | FIXED | A copy counts only after the saved file was read back and is equal to what was read from the frame. A plain download must be chosen again. Cancelled, refused, blocked, full disk, cut short: nothing can be installed. One strict check for page and tool: length, original table, both checksums of the original program, address in the serial number record. A receipt on the frame says which copy belongs to it. | page: `B1 …` (4 tests), unit: `B1 …` (3 tests); old code fails → `page-browser-tests.txt`, `page-unit-tests.txt`, `old-code-must-fail.txt` |
| **B2** another frame than the confirmed one | FIXED | Port, address and approval belong together; unplugging cancels an open question. The address is read again on the open connection before every write. Questions name the frame and its address. Unknown frames are not touched without a click. Test tools check the USB serial number on the port they really opened. | page: `B2 …` (5), unit: `B2 …`; old code fails → same files |
| **B3** first installation and update not atomic | FIXED | Loader and partition table are never written. The original program stays in its half, ours goes into the other, one record switches over, and a version that does not prove itself is dropped by the loader. An update never touches the confirmed version. | unit: `B3 …`, cut at every flash step; old code fails → `page-unit-tests.txt`. Real frame: @@B3@@ |
| **B4** read error makes photos look free | FIXED | The store opens only after a complete scan. Otherwise nothing is listed, written or erased, uploads get their own error, and a new version is not confirmed. After a failed write it is read again first. "Delete everything" is one record: all or nothing. | host: `test_faults` mount, disturbed, live; old code fails → `host-tests.txt`. Real frame: `failures` → @@F@@ |
| **M1** shortcuts around the protection | FIXED | `ppflash.py`, `otadata.py` and the HEX file are gone. `ppflash.mjs` uses the installer of the page and has no command for writing to an arbitrary place. The raw 16 MiB write is out of RESTORE.md. The destructive page test wants an explicit option and an empty frame. Device tests put photos, order and settings back and compare. | every device test ends with "left as found" → `device-*.txt` |
| **M2** low-voltage guard bypassed at a button wake | FIXED | Every refresh on battery needs a voltage measured right then, with the button up; five tries, otherwise no refresh. Cut-off history is cleared only by a complete refresh. | host: `rules`; real frame, through the real path: `lowbatt` → @@L@@ |
| **M3** awake waits, stuck button, peripherals | FIXED, current still to be measured by J.T. | Waiting only while the data lines show a computer, also after a reset and in safe mode. A button held for 10 s is ignored and the frame sleeps. Motion sensor read back as off; panel obeys no command in its sleep. | host: `rules`; real frame: `wake`, `stuck`, `failures` → @@W@@ |
| **M4** fault injection shipped, silent failures | FIXED | Test commands exist only in bench builds; the build and a device test check that. Failed settings writes are reported and undone, unreadable settings are never erased by themselves. A version confirms itself only when photo memory, settings, tasks and USB work. Bounded work per poll. | `release`, `failures` → @@R@@; page: `messages` → `page-browser-tests.txt` |
| **M5** double upload, malformed answers | FIXED | Each upload has a number that is stored with the photo; asking again returns the first result, also after a restart. The page checks version, status byte, exact lengths and list bounds. | unit: `M2 every photo arrives exactly once` and 3 more (numbered M2 there); page with 17 lost requests → `page-unit-tests.txt`, `page-browser-tests.txt`; real frame: `storage` → @@S@@ |
| **M6** deleted photo stays | FIXED | The 32 KiB of the photo are erased, inside the photo area only. The screen is compared with the store at every start. INFO says what is left to erase and whether the screen still shows a deleted photo. | host: `erased`; old code fails → `old-code-must-fail.txt`. Real frame: `offscreen`, `erased` → @@E@@ |
| **M7** huge or broken photos | FIXED | Size is read from the first bytes and limited before decoding (64 megapixels, HEIC 50, 20,000 per side, 150 MB). Decoder memory at most 1 GiB. One job at a time, time limits, stuck workers are replaced, no fallback in the window. | unit: `M7 …` (4) → `page-unit-tests.txt` |
| **M8** radio check can pass with matches | FIXED | `fw/check_no_radio.py` reads the whole map and symbol table and passes only for libraries on its list. Empty, missing, one and many matches fail. The audit names the checksum of the shipped program. | `test_radio_check.py` → `host-tests.txt`; `fw/prebuilt/link-audit.json` |
| **M9** MPL source and notices | FIXED | The page contains `epd.c` and `epd.h` as downloads, byte for byte the compiled files, and a notice file made from what is really linked. | page: `M9 …` → `page-browser-tests.txt`; `tools/make_notices.py check` |
| **N1** crop and preview | FIXED | Without faces the crop is in the middle. Send is blocked while pictures are redrawn. The guide says where preview and screen differ. | unit: `N1 …` → `page-unit-tests.txt` |
| **N2** reproducibility | FIXED | Compiler, Rust and face model pinned and checked. No HEX file any more. | two more clean builds, decoder and face weights identical → `reproducible-build.txt` |
| **N3** wear and power cuts | FIXED | The position in the ring is kept in the index, so emptying and restarting does not begin at the first slot again. Meaning of an interrupted "delete everything" is in PROTOCOL.md. | host: 240 times upload, empty, restart: each slot erased 40 times; 6,576 simulated power cuts in the store tests → `host-tests.txt` |
| **N4** daily time and clock changes | FIXED | Eight clock changes (about four years) instead of one; the guide says so. | host: `schedule`; unit: time zone test; real frame: `schedule` → @@C@@ |

### Corrections to the hardware report
| Row | Status | What changed |
|---|---|---|
| Recovery, page cycle, failed update, final backup checks | @@R1@@ |
| Final build, update, settings | @@R2@@ |
| Sleep, battery, guard, clock | @@R3@@ |
