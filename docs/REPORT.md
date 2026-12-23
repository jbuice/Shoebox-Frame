# Report

State of 2026-12-23. Firmware 1.0.0, build `6cefebaba`. Page `web/picpak.html`, SHA-256 `4e33116ff902ddfbc84333a44d0ef522db59f29702c4da0e7bc093132f69dec3`.
All hardware tests ran on the one test unit, AA:BB:CC:DD:EE:FF. Logs are in `docs/evidence/`.

## In short
The firmware and the page work together on the real frame: photos go in, come back identical, survive restarts and updates,
and the original software can be put back and replaced again from the page. Your two photos show the picture the right way up
with the right colours. **Before giving the frames away**, someone has to try the page once in Chrome on Windows, press the
button with the cable unplugged, and look at a real photo on the screen (`NEEDS_JT.md`; about 15 minutes).

## What was tested on the real frame
| What | Result | Evidence |
|---|---|---|
| Recovery, before our first flash | stock copy written back in 16 checked regions, 441 s; original V1.1.21 started | `recovery-restore.txt`, `recovery-stock-boot.txt` |
| Same round trip through the finished page | original software back in 2.0 min, new copy saved in 2.2 min and identical to your backup, our software installed in 0.3 min. Half copies and copies of another frame are refused | `page-cycle.txt` |
| Failed update | a new program that is reset before it has confirmed itself is dropped, the previous one starts again (happened through a fault in my command line tool, now fixed) | not logged |
| Restore cut off half way (a test bug, not planned) | the frame still started from the other program slot | `interrupted-restore-boot.txt` |
| Upload, list, read back, reorder, delete, clear | byte for byte; damaged, wrong or incomplete requests refused | `device-storage.txt` |
| Full frame | 404 photos stored and listed in order, samples read back identical, the next one refused; still draws and sleeps as fast | `device-full.txt` |
| Photos through the page | previews equal the pictures read back, pixel by pixel | `page-photos.txt` |
| Update through the page | photos, order and settings unchanged | `device-keep.txt` |
| Rotation setting | exactly Off, 1, 2, 4, 6 h, Daily; each survives a restart, anything else is refused; Daily with time of day and daylight saving; choosing a photo does not move the plan | `device-schedule.txt` |
| Deep sleep and timer | sleeps with a computer attached, 45 s timer woke it after 45.3 s, clock kept | `device-sleep.txt` |
| Awake time per change | 18.53 s | `device-wake.txt` |
| Panel | refresh finishes in 17.9 s without error, USB answers meanwhile | `device-panel.txt` |
| Low battery | reported with a faked voltage; one change, then deep sleep | `device-battery.txt` |
| Crash guard | four crashes → safe mode, USB still answers; a hang is ended by the watchdog | `device-crash.txt` |
| Clock drift | asleep −22 s and +8 s per day in two runs of 5 minutes; before a fix it was 8 minutes per day | `device-drift.txt`, `device-drift-before-fix.txt` |
| Screen | upright, not mirrored, black, white, yellow and red in the right places | `../jt_photo_bars.jpg`, `../jt_photo_welcome.jpg` (earlier build) |

Without the frame: 23 unit tests of the page; the page in Chromium with no network request at all (`page-offline.txt`); with a
simulated frame that loses requests, damages a photo and is unplugged (`page-simulated.txt`); 60 photos of 12 megapixels at
once (`page-many-photos.txt`); firmware rules, protocol and photo store on the PC, with 6040 simulated power cuts
(`firmware-build.txt`).

## Hardware safety
- Every write tool compares the MAC first; `tools/` and the tests refuse any other unit than the test unit.
- Nothing here can erase the whole chip. The page writes only inside the areas named in its manifest.
- Your backups are unchanged (both SHA-256 sums checked again at the end).
- The page installs over original software only after a checked copy of that very frame exists.
- The page asks and warns while a frame waits in the chip's loader, and `RESTORE.md` has the exact commands for every way back.

## Battery (amendment 2)
**Wake-up sources: button and timer, nothing else.** USB power is not visible to the chip on this board as far as probing on
the test unit shows (`DEVELOPER.md`, Hardware), so connecting is "plug in, press the button once", and the page, the welcome
page and the guide say so. The frame never waits for USB on battery: at a wake-up it looks at the data lines once for 0.13 ms.
Without a computer it draws, then sleeps. With one it stays awake until 3 s after the computer has gone. One exception: after a
cold start (battery was empty, or a reset) it waits up to 4 s once.

**Measured:** awake 18.53 s per change (17.88 s of it in light sleep, processor running 0.65 s, 0.03 s from wake-up to
our code). Deep sleep is entered with all pins isolated.

**Not measured: every current.** The table is an estimate from these assumptions:
- deep sleep 39.18 µA: measured by the picpak-tesserae-client project on this board with its firmware, not by us with ours
- processor 25 mA, light sleep 0.4 mA: typical chip values. Panel while refreshing: 5, 10 or 20 mA, a guess
- 400 mAh usable of about 500 mAh (size from the picpak-tesserae-client README); self-discharge ignored, so long times are too optimistic

| Rotation | mAh per day at 5 / 10 / 20 mA | Days at 5 / 10 / 20 mA |
|---|---|---|
| Off | 0.94 | 425 |
| Daily | 0.97 / 1.00 / 1.05 | 411 / 401 / 381 |
| 6 h | 1.07 / 1.17 / 1.38 | 374 / 341 / 291 |
| 4 h | 1.13 / 1.29 / 1.59 | 353 / 311 / 251 |
| 2 h | 1.33 / 1.63 / 2.25 | 302 / 245 / 178 |
| 1 h | 1.71 / 2.33 / 3.56 | 234 / 172 / 112 |

One change costs about 0.03 / 0.06 / 0.11 mAh; each button press costs the same.

**Compared with the original software:** its consumption is unknown, we did not measure it. Its program text shows the same
pin isolation in sleep, and beyond that Bluetooth, a daily WiFi sync if WiFi is set up, and a wake-up by the motion sensor.
Ours has none of these, so it should use no more for the same number of changes. That is reasoning, not proof;
`NEEDS_JT.md` item 7 describes the measurement that would settle it.

## Clock (amendment 1)
The computer sets the clock at every connection. In deep sleep the chip's internal oscillator keeps the time, and it runs faster
asleep than ESP-IDF assumes: the first measurement gave 8 minutes a day. The firmware now measures the oscillator again right
after each wake-up and corrects clock and timer. Five sleeps on the test unit since then were off by
0.01 to 0.08 %: two of 300 s (`device-drift.txt`) and three of 30 to 60 s on a test build, not kept as a file. That is 8 to 70
seconds a day, about 20 in the two longer runs at most. Sleeps of a whole day, and cold or warm rooms, were not
measured. A button press does not move the planned change: tested by choosing a photo from the computer; the button itself takes
the same path in the code.

## Privacy
No WiFi or Bluetooth code is linked (the build fails otherwise). The page's own rules forbid every connection, and the browser
tests saw none. Photos leave the computer only over the cable.

## Not tested
- Chrome on **Windows**. Everything ran in Chromium on Linux, with a small bridge in place of the browser's own serial port,
  so the browser's port list and Windows' serial driver are untried.
- Real button presses, short, long and very long, and anything with the cable unplugged. Tests used the timer and test commands.
- A real photo on the screen, upright photos (which side is up), and the text and battery sign moved inwards after your photos.
- Any frame other than the test unit. Another original software version should work, since the page checks chip, size,
  partition table and copy, but was not tried.
- Sleep current, and a really empty battery.

## Known limits
- The clock is lost when the battery is empty. Until the next connection, "Daily" then means every 24 hours.
- The clock drifts by some seconds up to about a minute a day (see Clock). Connecting sets it right.
- When the computer goes to sleep, so does the frame. Press its button to reconnect. On a phone charger it charges and sleeps.
- A frame left in the chip's loader (between installer steps) stays awake and empties its battery. The page warns about it, also when the cable
  is pulled at that moment. Way out: plug in, "Check the frame", then finish or stop.
- Photos on a frame with original software are lost when ours is installed. The saved copy contains them.
- The case hides about 10 pixels at each edge, measured on one photo of one frame. The preview shows this.
- USB has no password: whoever has the frame and a cable can read its photos.

## Repository
Commits were made as `avery <avery@local>`, the identity `chain.sh` uses. Your own `backup_stock.sh`, `backups/` and `ref/` are not
tracked. Your two screen photos are: remove them before publishing the repository, since they show your room.
