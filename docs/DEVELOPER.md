# Developer notes

## Layout
| Path | What |
|---|---|
| `fw/` | firmware (ESP-IDF v5.5.7, C), `build.sh`, `prebuilt/` with `manifest.json` and `SHA256SUMS`, host tests in `test/` |
| `web/` | the page: `src/`, `build.mjs` → `picpak.html`; `assets/` (HEIC decoder, face weights), `heic-wasm/` (Rust wrapper), `test/` |
| `tools/` | test unit only, named in `ttycheck.py`: `picpak.py` (USB client), `ppflash.mjs` (flashing with the code of the page), `bridge.py` (its serial port); `make_notices.py` |
| `tests/` | `device.py` (tests on the real test unit), `on_old_code.sh` (the tests for the review's findings must fail on the reviewed code) |
| `docs/` | this file, `PROTOCOL.md`, `RESTORE.md`, `USER_GUIDE.md`, `REPORT.md`, `evidence/` (test logs) |

## Build and test
```
fw/build.sh                         host tests, clean release build -> fw/prebuilt/, radio check          1 min
fw/build.sh bench                   bench programs with fault injection -> fw/build-bench/, fw/build-bad/
fw/build.sh compare                 two more clean builds in other folders must give the same bytes
tools/make_notices.py               licenses/NOTICES.txt again; needed whenever fw/prebuilt/ changes
cd web && npm ci && npm run build   web/picpak.html
web/test/run.sh                     all unit tests of the page, the installer with a cut at every flash step   20 s
web/test/browser/run.sh             page in Chromium with simulated frames, no hardware                        2 min
tests/on_old_code.sh                the review's findings on the old and the new code
```
With the test unit (one program at a time, they share one serial port; PY is a Python with pyserial, ~/.local/share/espenv/bin/python):
```
node tools/ppflash.mjs info                                   what is on it
node tools/ppflash.mjs update [--app fw/build-bench/picpak_family.bin]
$PY tests/device.py                                           all tests that fit the program on the frame
$PY tests/device.py erased page keep drift                    longer ones
node web/test/browser/device.mjs                              the page with the real frame; says what it can do
```
**Destructive ones ask for it by name.** `device.mjs cycle` replaces the whole memory and wants `--erase-everything-on-the-frame` and an
empty frame; `device.py full` runs only on an empty frame. All other tests put photos, order and settings back and compare them with
the state before, also when they fail. `ppflash.mjs ... --cut ADDRESS:PART` resets the frame in the middle of a write, on purpose.

Build the firmware before the page: the page contains `fw/prebuilt/` and refuses files that do not match the manifest.

**Pinned:** ESP-IDF v5.5.7 by commit and its compiler esp-14.4.0_20261030 (`fw/build.sh` checks both); Rust 1.100.1
(`web/heic-wasm/rust-toolchain.toml`) and crates (`Cargo.lock`); npm packages (`package-lock.json`); the face model by SHA-256
(`web/tools/convert_yunet.py`). `web/heic-wasm/build.sh check` builds `heic.wasm` again and compares. No prebuilt file is a flash
image: there is only the program, no loader, no table and no HEX file.

Everything is installed below the home directory: ESP-IDF in `~/esp`, Playwright in `~/esp/pw`. Chromium's system libraries come from
unpacked packages in `~/esp/debs`, which the browser tests find by themselves; on a computer that has them that folder is not needed.

## Hardware
ESP32-C3 rev 0.4, 32 MB flash chip of which only the lower 16 MiB is usable (the upper half mirrors it), 400×300 BWRY panel.
Pins are in `fw/main/board.h`. Facts worth knowing:
- **No USB power detection.** Deep-sleep wake-up works only on GPIO0–5. GPIO2 is the button and battery divider, 3 and 4 the
  SPI bus, 5 the motion sensor. GPIO0 and GPIO1 were probed on the test unit with USB connected: both simply follow the
  chip's own pull-up and pull-down, so nothing drives them. (A charger status output that only pulls low *while* charging
  would look the same once charging has ended; the cell was at 4.1 V.) Hence "plug in, press the button once".
- **The case covers the edge of the screen**: 8 to 11 pixels left and right, about 10 at the top, measured on a photo of the test
  frame (one frame, one photo). `EDGE` in `web/src/crop.js` is 10: "Whole photo" stays inside, and the preview draws the case.
- GPIO2 carries the button (active low) and the battery divider (×1.45), so the voltage is only measured while the button is up.
- Setting DTR low while RTS is high resets the chip. Open the port with both lines high. A reset during a flash write is harmless for the
  chip: its loader reads "invalid header: 0xffffff7f" until the flash has finished, then starts.
- The original software switches USB off a few seconds after its start and sleeps; only the button brings it back.
- `erase-flash` must never be used; the stub loader corrupts large transfers. Everything here uses the ROM loader and checks MD5.
- The original loader (ESP-IDF v5.5-1) supports rollback: a program whose record says NEW gets one try. That was seen on the test unit
  (`evidence/fix1/first-install.txt`) and is what makes the first installation safe.
- Never set `RTC_CNTL_FORCE_DOWNLOAD_BOOT`: it survives a reset, and with a battery connected the frame stays in the loader.

## Installation
Our program runs under the **original** loader and partition table; the installer never writes them. `web/src/stock.js` knows the
layout, `web/src/flasher.js` does the work, for the page and for `tools/ppflash.mjs`.
- *Install:* receipt (0x4F000: address, checksum of the copy) → our settings area blank → program into the half that is not running →
  one record "NEW" into the unused record sector. Until that last 32-byte write the original software starts; after it our program has one
  try. If it does not confirm itself, the loader goes back to the original.
- *Update:* program into the half that does not hold the confirmed version, then the record. While a version is on trial it is
  the one that gets replaced, never the confirmed one. Without a complete confirmed program nothing is written.
- *Confirming* (`guard_core.h`): our program confirms itself when photo memory, settings, tasks and USB work. If the photo memory cannot be
  read the version stays on trial and goes back. Until it is confirmed it changes neither photos nor settings.
- *Going back:* see `RESTORE.md`. Frames with version 1.0 have another loader and table ("v1"); updates leave them, going back replaces them.
- *Which frame:* every job is bound to one address (MAC). It is read again on the open connection before every write of up to 1 MiB, and
  `write()` refuses everything outside the areas the job has named. The test tools also accept only the one test unit.
- *The copy* (`verifyCopy`): length, original table, program with both checksums, and the address in the serial number record of
  the settings, not just anywhere. It counts only after it has been read back from where it was saved, or was compared with the frame.

## Firmware
- `store_core.c`: photo store in 32 KiB slots, 404 of them; the viewing order is a log in 16 sectors. A photo is written, read back and
  checked, and its header is written last, so a power cut never leaves half a photo. Slots are used in turn, also when the frame is emptied and
  restarted in between, because the index keeps the position. If anything cannot be read at the start, the store stays closed: nothing is
  listed, written or erased, and it tries again every 5 seconds. After a failed write it is read again before the next change.
- Deleting erases. The erasing of slots runs step by step (`st_scrub_step`), while a computer is connected or 2 seconds per wake-up.
- What is on the screen is compared with the store at every start, so a deleted photo leaves the screen even after a reset.
- `schedule_core.h`: when the picture changes. Off, 1, 2, 4, 6 hours, daily. The rhythm is fixed: neither the button nor choosing a photo in
  the page moves the next automatic change. "Daily" uses the computer's time, sent at every connection together with the next eight
  clock changes (four years). Without a clock (never connected since the battery was empty) it means every 24 h.
- `clock_core.h`: in deep sleep the chip's internal slow oscillator keeps the time. ESP-IDF measures it before the sleep, with the chip still
  warm; asleep it runs faster, which put the clock ahead by 0.58 % (8 minutes a day). So it is measured again right after the
  wake-up, and clock and timer are corrected. Remaining error: see REPORT.md. If the timer fired early, the frame sleeps on for the rest.
- `sleep.c`: deep sleep with exactly two wake-up sources, button and timer. At a wake-up the data lines are looked at once for 0.1 ms.
- `power_core.h`: the frame waits for a computer only while the data lines show one (4 s after a start, 3 s after it was lost), also after a
  reset and in safe mode. Without that evidence it draws and sleeps. A button held for more than 10 s counts as stuck: it is ignored, and the
  frame sleeps and wakes at its release.
- On battery every refresh needs a voltage measured right now, with the button released. No measurement, no refresh. Below 3.35 V no
  picture change until 3.45 V; after two refreshes that ended in a power failure, not below 3.70 V until one has succeeded.
- `guard.c`: four crashes in a row → safe mode: no panel, no store, only INFO and REBOOT over USB. The count is kept in flash and in RTC
  memory, so it works with broken settings. The button or a power cycle gives the normal start another try.
- Settings: a write that fails is reported and undone. A settings area that cannot be read is never erased by itself; the page offers the reset.
- Button: short = next (several quick presses skip several), hold 1.5 s (light blinks once) = previous, hold 5 s (light stays on) = info page.
- No WiFi or Bluetooth code is linked. `check_no_radio.py` reads the whole link map and the symbol table and passes only if every library is on
  its list; missing, empty or unreadable input fails. `prebuilt/link-audit.json` belongs to the shipped program by its checksum.

## Adding the home WiFi picture server later
Commands do not know about USB: `commands_handle(send, frame)` takes a complete frame and a function for the answer, and
`FrameClient` in the page only needs `write(bytes)` and `receive(bytes)`. A WiFi transport would feed the same two functions.
The radio check (`fw/check_no_radio.py`) has to be relaxed then. Such a transport needs authentication, which USB does not.

## Page
One file, no requests: the Content-Security-Policy allows only the page's own script (by hash) and forbids all connections.
Text from photos or from the frame is only ever inserted as text. Photo files are decoded by the browser, HEIC by a
WebAssembly module without imports, a fresh instance per photo. The preview is drawn from the packed bytes that are sent.

Limits before decoding (`sniff.js`): 64 megapixels, HEIC 50, no side above 20,000, files up to 150 MB; type and size are read from the first
bytes. One photo is decoded at a time in a worker that is stopped when it takes too long; nothing expensive runs in the window itself.
