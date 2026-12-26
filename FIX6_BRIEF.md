# Fix round 6: every PICPAK variant gets the same Shoebox (version 1.6.0)

J.T. (2026-12-26): "Why does any of the startup program stuff matter? If we're just wiping the frame clean with
1.5.2, I don't understand the hang up. Especially if part of the install procedure is putting the frame in
diagnostic mode." Then: "Yes, go." He is right; this round makes the first install write the WHOLE boot chain.

BRIEF.md and FIX4_BRIEF.md with ALL amendments (2: spare the gift frames; 3: realistic single failures only; 4: time
boxes; 5: no new harnesses) apply in full. Time box: **3 hours** to a written docs/FIX6_REPORT.md with suites green.

## What we found (Avery, read-only, 2026-12-26)
A brand-new frame, MAC AA:BB:CC:DD:EE:F0, differs from the test frame (AA:BB:CC:DD:EE:FF):
- Factory app **V0.3.5** (built Apr 15 2026, IDF v5.5), only in ota_0. Test frame: V1.1.21 (Aug 12 2026) in both slots.
- **Different 2nd-stage bootloader** build (0x0-0x8000 differs; image header byte 3 = 0x4f vs 0x5f, i.e. flash size
  field 16 MB vs 32 MB).
- **Different partition table:** same nvs/otadata/phy_init/ota_0 (0x50000, 0x180000)/ota_1 (0x1d0000, 0x180000),
  but `storage` at 0x350000 is **0xc00000** (12 MB) instead of 0x1cb0000.
- Same chip: ESP32-C3 (QFN32) rev v0.4, flash ID reports 32 MB. eFuses (espefuse summary, read-only): SECURE_BOOT_EN
  False, SPI_BOOT_CRYPT_CNT disabled (no flash encryption), DIS_DOWNLOAD_MODE False, USB-Serial-JTAG download enabled.
- Its full verified 16 MiB backup: `backups/AABBCCDDEEF0/stock_backup_1.bin` (sha256 07c418c7ff83...). READ-ONLY.
  Use it ONLY as a simulator input via an environment variable / path outside the repo. Never copy any backup or
  frame image into git (privacy check must still pass).

## Do this
1. **First install writes our own boot chain** on any ESP32-C3 PICPAK whose eFuses allow it: Shoebox's own
   2nd-stage bootloader, Shoebox's own partition table (one fixed layout for every frame; choose it so it fits in the
   first 16 MiB that every backup covers, or explain), otadata and the app. After the verified full backup only, as
   today. Order the writes so the window in which the frame cannot boot by itself is as short as possible (e.g.
   app + table first, bootloader last, each read back and verified); state that window in the report. The ROM
   download mode (button held while plugging in) is the recovery path: the installer's rescue must rewrite the whole
   Shoebox boot chain from ROM mode even when nothing on the frame answers.
2. **Variant gate replaced by a capability gate.** Stop refusing frames because their bootloader or factory version is
   unknown. Refuse only, before any write and with a plain message, if: the chip is not an ESP32-C3; secure boot or
   flash encryption is enabled; download mode is disabled; the flash is smaller than our layout needs; or the full
   backup could not be saved and verified. Record the factory app version, bootloader hash and partition table in
   the backup receipt.
3. **Going back to factory** = restore the whole saved copy, bootloader and partition table included, then verify.
4. **Updates stay as they are:** they never touch the bootloader or partition table. Frames already on Shoebox
   1.5.x with the factory boot chain (the test frame) keep working and keep updating; do not force-migrate them.
   Shoebox must run correctly (trial + rollback) under both our bootloader and the test frame's factory one.
5. **Tests (ordinary, AMENDMENT 5):** simulate a first install starting from BOTH backup images (test frame's and the
   new frame's), a power cut during each write step of the first install (one regression each, AMENDMENT 3), ROM
   rescue, and going back to factory for both. No real hardware this round: **do not open any serial port.** Avery
   does the one real install on AA:BB:CC:DD:EE:F0 with J.T. after the review.
6. **Docs:** INSTALL.md and README Known limits: replace "frames that are a little different" with the capability
   gate and the short first-install window plus how to recover (hold the button, plug in, open the page). Plain
   American English, short sentences. Version 1.6.0.

Report: docs/FIX6_REPORT.md, first section one line per item above with evidence; the write order and the length of
the no-boot window; line counts before/after (keep the slim size). Reply with a 6-line summary.
