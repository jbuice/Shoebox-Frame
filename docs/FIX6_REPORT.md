# Fix round 6 report: both factory variants get the same Shoebox (version 1.6.0)

*(Amended in 1.6.1: the review of 1.6.0 found three claims below that went beyond what the tests show. They are corrected
in place and marked "corrected 1.6.1". The work described is otherwise unchanged.)*

J.T.'s decision of 2026-12-26 ("the install procedure is putting the frame in diagnostic mode… Yes, go") carried out:
a first installation now writes the whole boot chain, and the variant gate is gone. All suites green (`tests/all.sh`:
ALL TESTS PASSED — firmware, pages, browser, reproducible build, licences, port, privacy, docs). No serial port was
opened this round; the real frame was never touched. Avery does the one real install on the new frame with J.T. after
the review.

## The brief, item by item
1. **Own boot chain on first install — DONE.** `install()` writes, in this order: receipt → factory start record made
   orderly → our settings + photo-list clear → our complete program into the free half (nothing points at it yet) →
   our table (one sector, 0x8000) → our start program (0x0–0x8000) → only then the record that lets the loader try
   ours (`web/src/installer.js`: `chain()`, `_first()`). Every part is read back and checked (MD5 by the chip) before
   the next. `fw/prebuilt` now ships `bootloader.bin` (19,296 B; DIO, 16 MB/80 MHz header, hash appended) and
   `partition-table.bin` (3,072 B, byte-identical to what `fw/partitions.csv` generates; storage ends exactly at
   16 MiB), both byte-identical across two independent clean builds (`fw/build.sh compare`). The ROM download mode
   rescue: `repair()` and `rescue()` write the chain FIRST when it is broken, so a frame cut inside the window is made
   startable again before anything else — proven from all 28 unbootable cut states (below).
2. **Capability gate — DONE.** Before any write a frame is refused only for: not an ESP32-C3 (`not-a-frame`); secure
   boot, flash encryption or secure download mode (`locked`, read with the ROM's own GET_SECURITY_INFO, bits cited
   from the pinned esptool in the code); memory under 16 MB (`small`); or no saved and verified full copy (the
   unchanged backup rule). The known-loader refusal and the factory-version allow-list are deleted; both factory variants
   pass, and so does a changed storage length (`coreLayout`: five fixed rows, storage size free) — a moved partition or a
   new project identifier is still refused, which is a safety stop, not a defect (corrected 1.6.1: this is "both tested
   layouts and compatible ones", not literally every PICPAK; and a frame whose secure download interface is disabled
   never answers the page at all — that case is unreachable, not an explicit refusal). The backup receipt now records the factory app version, the
   sha256 of the factory start-program region and the parsed table rows; old receipts stay valid. Evidence:
   `installer.test.mjs` R2 (gate exercised through a real `open()` → `_enter` against the simulated ROM, nothing
   written on refusal), receipt fields asserted, both real backups accepted.
3. **Going back = the whole copy — DONE.** `restore()`/`rescue()` write the copy's table and start program too
   (chain-first when broken, otherwise after the halves and records), and the final check compares all 16 MiB from
   offset 0. The old "the start program is never replaced here" refusal is deleted. Evidence: the inverted R1 test;
   byte-for-byte equality asserted after going back from every cut moment, for both synthetic variants and both real
   images (corrected 1.6.1: on a frame whose memory still takes every write — worn-out picture sectors are retried,
   listed and excepted from the comparison, and the page says so; boot-chain sectors are never excused that way).
4. **Updates unchanged, both chains — DONE.** `update()` and the photo page never write below 0x9000 — the tests keep
   that assertion with teeth on every update path (56 cut moments each, boot area byte-equal throughout). Trial and
   rollback run the same under our bootloader and the factory one (same ESP-IDF start-record rules); R3 proves updates
   on a frame with our chain and on a 1.5.x frame with the factory chain. Frames installed by 1.5.x are not migrated
   by updates; only a repair rebuilds the chain (written in the code as intended behaviour).
5. **Tests — DONE, simulator only (no serial port this round).** First install simulated from BOTH real backup images
   (via `PICPAK_STOCK_IMAGES`, which `tests/all.sh` sets where `backups/` lies beside the repository; everywhere else
   the test skips — the runner reports that as skipped, not as passed — and every suite stays green) and from two
   synthetic factory variants, always on. Power cut at every write step of the first install: 124 cut moments per
   variant, 28 of them leave nothing bootable — every one inside the chain window (< 0x9000) — and from each of the 28
   the repair (ROM mode, no copy) brought Shoebox back, and the re-run install completed; one regression per step via
   the existing cut machinery (no new harness). (Corrected 1.6.1: these moments run against the simulated flash with
   one boot-record algorithm standing in for either real loader's machine code, and the active half is switched as a
   separate variant — they are deliberately chosen model tests, not 124 independent cuts replayed on each real backup.) ROM rescue both
   ways (repair without copy; rescue with it → byte-for-byte factory). Going back for both images and both variants,
   byte-for-byte. The real images are identified in test output only by factory version and storage size, never by
   address.
6. **Docs — DONE.** INSTALL.md and README "Known limits": "Frames that are a little different" replaced by the
   capability gate ("Which frames the page accepts") and "The short moment of the first installation" with the
   recovery (hold the button, plug in, open the page); new trouble rows "This frame is locked" and "The memory of this
   frame is too small"; the unplug table and the going-back words updated; DESIGN.md rule 4 and the memory map tell
   the new truth; `fw/partitions.csv`'s comment too. Version 1.6.0 in `fw/version.txt`, manifest, README versions.

## Write order and the length of the no-boot window
Order on a first installation: **receipt · settle factory record · settings + list · note + complete program ·
table · start program · record flip.** Up to the table write, and again from the completed start-program write on, the
frame starts the factory software by itself wherever a cut falls (our table under the factory loader and every other
completed in-between state boots: all core offsets are identical, verified against both real factory chains). The flip
at the end is one record write (corrected 1.6.1: a record torn by a cut need **not** be ignored — the loader accepts a
stable state, and a torn write can read as a confirmed selector, so the new version can stand without having proven
itself; the tests allow exactly that outcome. Whichever half such a record points at holds a complete program, the
factory half stays beside it, and the selector is never taken as proof of successful bring-up: setup waits for the
frame's own answer. (Corrected 1.6.3: until 1.6.2 the ready screen still accepted an answer that reported unreadable
storage or settings, and only warned — the 1.6.2 review caught this. Now such an answer leads to the photo page, and
the frame is not called ready. The torn-selector regression now asserts the two generation pairs on cut runs:
settings 2 with list 1, or settings 1 with no list yet.)

**The window is the writing of the table sector and the start-program region: 36 KiB (0x9000 bytes) of addresses —
an extent, not a time limit** (corrected 1.6.1). At the measured write speed of the app (7 s for 1.5 MiB, compressed
transfer) that is an estimated one to two seconds; setup, erase, checksums, scheduling, pauses and a lost connection
are not proportional to size, so no elapsed-time ceiling is claimed, and a frame cut there stays dark until it is
repaired. The page shows the moment. The simulator cut power at all 28 distinct moments inside it, with every torn
remain the flash model produces; nothing boots then, and every one of the 28 states was brought back without the copy
(button held while plugging in → repair writes the chain first), and byte-for-byte with it. Repeated installs, repairs
and going back open the window only when the chain really differs: every write skips what is already there, checked by
the chip's own sum.

## Line counts (the slim size is kept)
Tracked source and documents (without the two built pages, `package-lock.json` and this report):
**20,408 lines before → 20,684 after (+276)** for the whole round — the chain write and gate in the installer, the
inverted and new regressions, and the documentation. No new harness, simulator, model or campaign; no new dependency.
`tests/all.sh` runs everything without a frame in about 3 minutes.

FIX6_REPORT_DONE
