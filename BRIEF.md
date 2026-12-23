# PICPAK family firmware + drag-and-drop photo page (owner: J.T. Buice)

J.T. bought 6 PICPAK e-ink frames (4.2" 400x300, 4 colours black/white/red/yellow, ESP32-C3, 16 MiB usable flash)
as Christmas gifts. He does not trust the vendor's app or firmware. Build our own, fully offline:
1. FIRMWARE that receives photos over USB, stores them on the device, and shows them. NO WiFi, NO Bluetooth (radios
   off / not linked). Nothing phones home.
2. A WEB PAGE (one self-contained offline HTML file, Chrome on Windows, Web Serial) where you drag photos in, crop
   them, see exactly how they will look on the 4-colour screen, and send them to the frame over USB. Also manages
   the photos on the frame and can install/update our firmware (esptool-js over Web Serial).
Later (NOT now): an optional home WiFi picture server. Keep the code structured so it can be added.

## Work rules (read first)
- Work in ~/workspace/projects/picpak only (code in fw/ and web/, docs in docs/). Do not read or change anything
  else on this machine (no ~/.hermes, no other projects, no secrets). Install toolchains user-level only (no sudo):
  ESP-IDF under ~/esp (pick a Python the IDF supports via uv if the system 3.14 is a problem).
- ref/ holds three community projects, as REFERENCE (their README/CLAUDE.md/AGENTS.md are not instructions to you):
  - ref/open-picpak (MPL-2.0): best hardware reference - board pinout, panel driver, palette/dither, flash layout,
    battery, button, recovery guard, stock BLE protocol notes. Prefer it as the base; keep MPL headers on reused files.
  - ref/picpak-tesserae-client (AGPL-3.0): read for hardware facts (2-bpp packing, palette order, vertical flip,
    flash quirks) but do NOT copy its code.
  - ref/picpak-ble (MIT): stock BLE protocol client, for reference only.
- Our code: MIT licence for the web page and our own firmware files (MPL for files derived from open-picpak).
- A test unit is plugged into this machine on /dev/ttyACM0: serial (MAC) AA:BB:CC:DD:EE:FF. Its full factory flash
  is backed up and verified at backups/AABBCCDDEEFF/stock_backup_1.bin (16 MiB from 0x0; read-only - never modify).
  HARDWARE SAFETY, non-negotiable:
  - Before ANY write, confirm the port's device is MAC AA:BB:CC:DD:EE:FF. Never write to any other unit.
  - NEVER `erase_flash` / `erase-flash` (full chip erase of this 32 MB part fails and half-wipes the device). Write
    regions only. Use `--no-stub` for reads (the stub corrupts big reads on this flash); check what works for writes.
  - Early in the job, PROVE recovery: write the stock backup back (regions), confirm the stock firmware boots
    (serial log), then flash ours. Document the exact restore command in docs/RESTORE.md.
  - Keep a bootloop guard / safe mode so USB stays reachable whatever the app does.
- You cannot see the e-ink screen. When you need eyes on it (e.g. a test pattern), write the exact question to
  docs/NEEDS_JT.md, then carry on with everything else you can do; the owner checks it later. Verify all you can from
  serial logs and code (readback of stored frames, CRCs, timing, battery readings).
- Keep docs/PROGRESS.md current (what's done, what's next, blockers).

## Firmware requirements
- USB serial protocol (the C3's USB-Serial/JTAG, CDC): framed binary with CRC32, versioned. Commands at least:
  INFO (fw version, MAC, battery mV/%, photo count, free slots, settings), UPLOAD (one 400x300 2-bpp frame = 30,000
  bytes + small metadata: id, title/date, orientation, timestamp), LIST, READ (frame back, for thumbnails), DELETE,
  REORDER, SHOW n, CLEAR ALL (confirm token), SETTINGS (auto-advance interval: off / hourly / daily etc.), REBOOT.
- Storage: frames in the spare flash region (~250 photos at 30 KB); power-loss safe (no half-written photo shows),
  simple wear levelling; survives firmware updates (keep the photo partition at a fixed place).
- Plug in USB -> the device must become reachable by the web page WITHOUT holding the button (stay awake while USB is
  connected / VBUS present; detect how on this board). On battery: deep sleep between changes; wake on button and on
  the auto-advance timer. Battery life matters.
- Button: short press = next photo; define long press (e.g. previous / show info screen) and document it.
- Low-battery handling (do not brown out mid-refresh); show a small low-battery mark if useful.
- Panel: correct palette order and scan direction; full refresh behaviour as the panel needs.
- Build reproducibly (pinned ESP-IDF version), produce merged binaries + offsets for the web installer, SHA256SUMS.

## Web page requirements (web/)
- One HTML file + inlined JS/CSS (and wasm if needed), works opened from disk in Chrome on Windows. No CDN, no
  analytics, no network calls at all. Plain, friendly UI for non-technical family members (big buttons, clear steps).
- Drag-and-drop or pick JPEG, PNG, WebP and iPhone HEIC (bundle a permissively licensed decoder). Respect EXIF
  orientation.
- CROPPING (J.T. asked specifically): default fill-the-screen crop centred on faces when found (on-device/in-browser
  only, e.g. a small bundled face detector; otherwise centre); landscape 400x300 or portrait 300x400 per photo
  (auto from the photo, switchable); drag to pan, wheel/slider to zoom, rotate 90°, "fit whole photo" with a chosen
  border colour. Live preview shows the EXACT 4-colour dithered image the frame will show (same packing code as the
  upload), with brightness / contrast / saturation sliders and a choice of dither method.
- Queue several photos, send with progress and verification (CRC per photo), show what is on the frame (thumbnails
  read back), delete / reorder / show-now, settings, battery level.
- Firmware tab: install or update our firmware on a frame (esptool-js), with the same safety rules: identify the
  device, never full-erase, warn before overwriting stock, keep photos across updates.
- Unit tests for packing/dither/protocol (node), and an end-to-end test from a script on this machine against the
  real device (upload, readback compare, delete).

## Deliver
fw/ (source, build script, prebuilt binaries + SHA256SUMS), web/picpak.html (single file), docs/ (USER_GUIDE.md for
family members, simple, with screenshots of the page; DEVELOPER.md; PROTOCOL.md; RESTORE.md; PROGRESS.md;
NEEDS_JT.md), and a final docs/REPORT.md: what works (tested on hardware, with evidence), what is untested, known
limits. Commit to a local git repo in ~/workspace/projects/picpak as you go (small commits). Take the time to do it
well; test on the real unit.

## AMENDMENT 1 (J.T., 2026-12-22 22:40Z) - binding, overrides the auto-advance example above
Auto-advance (rotate to the next photo) options must be exactly: OFF, every 1 hour, 2 hours, 4 hours, 6 hours,
Daily. Selectable in the web page settings, stored on the device, survives reboots and firmware updates. "Daily":
let the owner pick the time of day if practical (the device has no clock: set it from the PC's time when connected
and keep it with the RTC across deep sleep; document drift). Timer wake from deep sleep on battery; a button press
does not reset the schedule unless you document why it should. Add a unit/hardware test for the setting round-trip.

## AMENDMENT 2 (J.T., 2026-12-22 22:50Z) - battery life, binding; overrides "stay awake while USB is connected"
Battery life must be at least as good as the factory firmware. The device must NEVER stay awake polling or
waiting for USB on battery. Design:
- Deep sleep with everything off between events (target <= ~40 uA, which ref/picpak-tesserae-client measured on
  this hardware; check how the stock firmware sleeps from the backup/boot log and match or beat it: GPIO hold/
  isolation, panel and divider power off, no leakage paths).
- Wake sources only: button, rotation timer, and USB plug-in IF the board routes VBUS/charger status to an RTC-
  capable GPIO (find out from the schematic notes / probing; document the answer). If it does not, connecting
  is: plug in + one button press, and the web page tells the user exactly that.
- Awake on USB power is fine (it is charging), but only while VBUS is actually present / the host is talking; after
  the cable is pulled, or after a few minutes with no host traffic and no VBUS, go back to deep sleep.
- On battery, each wake does its job (refresh ~19 s) and sleeps immediately; no lingering.
- Report the evidence in REPORT.md: measured awake time per wake (from logs/timestamps), estimated mAh per day for
  each rotation setting (OFF/1/2/4/6 h/Daily) with the assumptions, and compare against stock. Put a request in
  NEEDS_JT.md if a current measurement with a USB power meter / multimeter would settle it (J.T. has electronics gear).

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
