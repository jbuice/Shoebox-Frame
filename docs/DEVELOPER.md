# Developer notes

## Layout
| Path | What |
|---|---|
| `fw/` | firmware (ESP-IDF v5.5.7, C), `build.sh`, `prebuilt/` with `manifest.json` and `SHA256SUMS`, host tests in `test/` |
| `web/` | the page: `src/`, `build.mjs` → `picpak.html`; `assets/` (HEIC decoder, face weights), `heic-wasm/` (Rust wrapper), `test/` |
| `tools/` | `picpak.py` (command line client), `ppflash.py` (guarded flashing, test unit only), `ttycheck.py` (finds that unit) |
| `tests/device.py` | tests on the real test unit |
| `docs/` | this file, `PROTOCOL.md`, `RESTORE.md`, `USER_GUIDE.md`, `REPORT.md`, `evidence/` (test logs) |

## Build and test
```
fw/build.sh                                   host tests, clean build, prebuilt/     (needs ESP-IDF v5.5.7 in ~/esp/esp-idf-v5.5.7)
cd web && npm ci && npm test && npm run build unit tests, web/picpak.html
node web/test/browser/offline.mjs             page in Chromium, no frame             (Playwright in ~/esp/pw)
node web/test/browser/fake.mjs                page with a simulated frame
node web/test/browser/many.mjs                60 photos of 12 megapixels at once
PY=~/.local/share/espenv/bin/python           a Python with esptool 5 and pyserial
$PY tests/device.py                           the standard device tests, one after another, about 7 minutes
$PY tests/device.py keep full drift           longer ones: update keeps photos (1 min), full frame (4), clock (11)
node web/test/browser/device.mjs photos       page in Chromium with the real frame
node web/test/browser/device.mjs update       update through the page
node web/test/browser/device.mjs cycle backups/AABBCCDDEEFF/stock_backup_1.bin    original software back, copy, install
```
Only one program can use the serial port at a time, so never run two device tests together. Build the firmware before the page:
the page contains `fw/prebuilt/` and refuses files that do not match the manifest. Two clean builds give identical files.

`web/assets/heic.wasm`: `cargo build --release --target wasm32-unknown-unknown` in `web/heic-wasm`, versions pinned in
`Cargo.lock`. `web/assets/yunet.bin`: `web/tools/convert_yunet.py` from OpenCV Zoo's `face_detection_yunet_2023mar.onnx`.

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
- Setting DTR low while RTS is high resets the chip. Open the port with both lines high.
- `erase-flash` must never be used; the stub loader corrupts large transfers. Everything here uses the ROM loader and checks MD5.
- Never set `RTC_CNTL_FORCE_DOWNLOAD_BOOT`: it survives a reset, and with a battery connected the frame stays in the loader.

## Firmware
- `store_core.c`: photo store in 32 KiB slots, 404 of them; the viewing order is a log in 16 sectors. A
  photo is written, read back and checked, and its header is written last, so a power cut never leaves half a photo. Slots are
  used in turn (wear).
- `schedule_core.h`: when the picture changes. Off, 1, 2, 4, 6 hours, daily. The rhythm is fixed: neither the button nor
  choosing a photo in the page moves the next automatic change. "Daily" uses the computer's time, sent at every connection
  together with the next daylight saving change. Without a clock (never connected since the battery was empty) it means every 24 h.
- `clock_core.h`: in deep sleep the chip's internal slow oscillator keeps the time. ESP-IDF measures it before the sleep, with
  the chip still warm; asleep it runs faster, which put the clock ahead by 0.58 % (8 minutes a day). So it is measured again
  right after the wake-up, and clock and timer are corrected. Remaining error: see REPORT.md, "Clock". If the timer fired
  early, the frame sleeps on for the rest.
- `sleep.c`: deep sleep with exactly two wake-up sources, button and timer. ESP-IDF isolates all pins, as in the original
  firmware. At a wake-up the data lines are looked at once for 0.1 ms. Held low = a computer is there, so wait up to 4 s for it;
  otherwise draw at once and sleep again. A button press that wakes the frame while a computer is connected only connects it.
- While a computer is connected (USB start-of-frame packets arrive) the frame stays awake; 3 s after they stop it sleeps.
- Battery refresh: the chip light-sleeps while the panel works. Below 3.35 V no picture change until 3.45 V.
- `guard.c`: four crashes in a row → safe mode: no panel, no store, only INFO and REBOOT over USB. The button or a power
  cycle gives the normal start another try. An update that does not reach the main loop is rolled back by the bootloader.
- Button: short = next (several quick presses skip several), hold 1.5 s (light blinks once) = previous, hold 5 s (light stays
  on) = info page.
- No WiFi or Bluetooth code is linked; `build.sh` fails if any appears in the link map.

## Adding the home WiFi picture server later
Commands do not know about USB: `commands_handle(send, frame)` takes a complete frame and a function for the answer, and
`FrameClient` in the page only needs `write(bytes)` and `receive(bytes)`. A WiFi transport would feed the same two functions.
The radio check in `build.sh` has to be relaxed then. Such a transport needs authentication, which USB does not.

## Page
One file, no requests: the Content-Security-Policy allows only the page's own script (by hash) and forbids all connections.
Text from photos or from the frame is only ever inserted as text. Photo files are decoded by the browser, HEIC by a
WebAssembly module without imports, a fresh instance per photo. The preview is drawn from the packed bytes that are sent.

The installer (`flasher.js`) writes only inside the areas named in the manifest, never erases the chip, checks every write
with the chip's MD5, and demands a checked copy of the original software before it replaces it.
