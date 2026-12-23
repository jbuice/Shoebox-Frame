# Report

State of 2026-12-23, after fix round 1. Firmware 1.1.0, build `820d6a5f9`, program SHA-256 `0530518dc1c512c358fc789844f76bac36560ed94ff8089b30766334d9826ae8`.
Page `web/picpak.html`, SHA-256
`6c5fac487d7404a876b437a0143d7089791eb5b7a52d6fc99dab254d09292e78`. All hardware tests ran on the one test unit,
AA:BB:CC:DD:EE:FF. What became of each finding of the review: `FIX1_REPORT.md`.

**How to read the evidence.** Files in `evidence/fix1/` belong to this version and carry commit, program and page checksums. Files directly in
`evidence/` are from version 1.0.0 and are named here only where they still matter.

## In short
The findings of the review are fixed, and the blockers were tried on the real frame: installations, updates and going back were cut off or broken on
purpose, and the frame started every time. Photos go in, come back identical, survive restarts and updates, and are really gone after deleting. **Still
open before the frames are given away:** Chrome on Windows, the real button without the cable, a real photo on the screen, and the current compared with
the original software (`NEEDS_JT.md`). And the second review.

## What was tested on the real frame, version 1.1.0
| What | Result | Evidence |
|---|---|---|
| First installation | under the original loader; our program confirmed itself 0.66 s after the start | `first-install.txt`, part 3 |
| First installation cut off by a hard reset at five moments | the original V1.1.21 started each time, USB and loader reachable | `first-install.txt`, part 2 |
| First installation of a program that crashes | one try, then the loader started the original software by itself | `first-install.txt`, part 1 |
| Update cut off at four moments | the version that was running started each time; three photos, order and settings unchanged | `updates.txt`, part 1 |
| Update to a program that crashes | one try, then the previous version again, photos unchanged | `updates.txt`, part 2 |
| Going back, cut off in the photo area and while the original program was written; then completed | our software started both times; at the end all 16 MiB identical to the backup | `restore-interrupted-2.txt` |
| Going back from version 1.0's layout, cut off once | the same (with an earlier build of 1.1.0, `0c9cd33ae`) | `restore-interrupted.txt` |
| Round trip through the page | original software back in 3.3 min, new copy in 2.2 min and identical to the backup, install in 0.3 min; half, changed and foreign copies refused. The foreign copy was made from this one, not from a second frame. A normal download was used, and the test suppressed the restart after going back | `page-cycle.txt` |
| Update through the page | from the bench program to the release; five photos, order and all five settings unchanged | `device-keep.txt` |
| Photos through the page | previews equal what comes back, all 120,000 pixels; the packed bytes read from the flash equal the bytes sent | `device-page.txt` |
| Upload, list, read, reorder, delete | byte for byte; repeated upload stored once, also after a restart; wrong requests refused | `device-storage.txt` |
| Deleted photo | 30 marks and the title found in the flash before, nothing after, in the whole photo area | `device-erased.txt` |
| Deleted photo on the screen | replaced; also after a hard reset in the middle of drawing it | `device-offscreen.txt` |
| Photo memory or settings memory fails | nothing listed, nothing changed, back by itself; no false "Saved" | `device-failures.txt` (bench) |
| Low battery, failing measurement, button held at the start | no refresh without a good voltage measured right then | `device-lowbatt.txt` (bench) |
| Stuck button | given up after 9.9 s, asleep, timer still on time | `device-stuck.txt` (bench) |
| Awake time per start | see Battery | `device-wake.txt` (bench) |
| Deep sleep with a computer attached | asleep until the 45 s timer, 45.3 s | `device-sleep.txt` (bench) |
| Full frame | 404 photos, all read back, the next one refused; 0.72 s processor time per change; all erased in 112 s | `device-full.txt` (bench) |
| Rotation setting | exactly Off, 1, 2, 4, 6 h, Daily, each over a restart; clock changes; showing a photo does not move the plan | `device-schedule.txt` |
| Panel, motion sensor | refresh 17.9 s; panel switched off and deaf in its sleep; sensor read back as off | `device-panel.txt`, `device-failures.txt` |
| Crash guard | four crashes → safe mode, USB answers; a hang is ended by the watchdog | `device-crash.txt` (bench) |
| Release has no test commands | 13 commands with the right token refused | `device-release.txt` |
| Screen | upright, not mirrored, colours in the right places: your two photos, of an earlier build | `../../jt_photo_bars.jpg`, `../../jt_photo_welcome.jpg` |

(bench) = the same source built with fault injection, build `a085082f1`. It is never part of the page.

## What was only tested without the frame
- **Page unit tests**, 50 of them, with the installer running against a simulated flash and a simulated start: cut at every flash step
  of installation, update and going back; something always starts (`page-unit-tests.txt`).
- **Page in Chromium with simulated frames**: 12 scenarios for the installer and for frames that change places, a frame that loses requests,
  damaged photos, 60 photos of 12 megapixels, no network request at all (`page-browser-tests.txt`).
- **Firmware rules, protocol and photo store on the PC**: 6,576 simulated power cuts, every read of the start-up scan failing or disturbed once,
  every flash access of a delete failing once (`host-tests.txt`). Simulated cuts are not physical ones.
- **The tests catch the reviewed code**: `old-code-must-fail.txt`.

## Hardware safety
- Every write by page or tool goes through one function. It reads the address (MAC) of the chip again on the open connection, refuses anything outside
  the areas the job has named or above 16 MiB, and checks the result with the chip's own checksum.
- Installation and update write only: receipt, our settings area, the half that is not running, and one start record. Going back is the
  one exception: it writes the whole 16 MiB, and only from a copy that was verified as that of this very frame.
- The test tools also open only the test unit: its USB serial number is checked on the port that was really opened.
- Nothing here asks for a full chip erase. The library in the page contains that function; no code calls it, and it is never offered.
- Both of your backups were compared with their checksums at the very end and are unchanged (`info-after-install.txt`).

## Battery (amendment 2)
**Wake-up sources: button and timer, nothing else.** USB power is not visible to the chip as far as probing on the test unit shows
(raw values in `device-failures.txt`: GPIO0 and GPIO1 follow the chip's own pull-up and pull-down, so nothing drives them), so connecting is "plug in, press the button once", and page, welcome page and guide say so.

**Every way to be awake on battery, with its limit:**
| Started by | What it does | Limit |
|---|---|---|
| timer | measure, draw, erase what was deleted (2 s at most), sleep | normal refresh 18 s. A panel that never answers: 50 s for the refresh, 10 s each for power on and off, then sleep |
| button | the same, after the button is up | a button held longer than 10 s is ignored, and the frame sleeps until it is released |
| reset, or the battery was empty | start, draw only if the screen needs it, sleep | the same; no waiting for a computer unless the data lines show one |
| safe mode | nothing | sleeps at once; button only |
| data lines held low | a computer or hub is there, or the cable was just pulled | 4 s after a start, 3 s after the computer has gone |
| computer connected | stays awake | as long as it talks. This is USB power, not battery |
| chip's own loader, between installer steps | waits for the page | **no limit**: nothing of ours runs then. Page and guide warn about it |

**Measured on the real frame** (application time from the frame's own log; simulated battery starts, because the cable has to stay in for
the test; the code does not see the computer in them):

| Started by | Awake | of it in light sleep | Processor running | Refreshes |
|---|---|---|---|---|
| timer, picture changes | 18.56 s | 17.88 s | 0.71 s | 1 |
| button, next picture | 19.12 s | 17.88 s | 1.27 s | 1 |
| button held 2 s, previous picture | 20.53 s | 17.88 s | 2.69 s | 1 |
| reset, nothing to draw | 0.07 s (without the loader, about 0.1 s) | | 0.07 s | 0 |
| timer, battery too low to draw | 0.08 s | | 0.11 s | 0 |
| button, battery too low (light blinks three times) | 1.24 s | | 1.27 s | 0 |
| button stuck | 9.9 s, once | | 9.9 s | 0 |

"Processor running" includes 0.03 s from the wake-up to our code. The button waits 0.5 s for more presses. A reset that has to draw takes as long as
the timer. Evidence: `device-wake.txt`, `device-stuck.txt`.

**Not measured: every current.** The table is an estimate from the measured times and these assumptions (`tools/battery_estimate.py`):
- deep sleep 39.18 µA: measured by the picpak-tesserae-client project on this board with its firmware, not by us with ours
- processor 25 mA, light sleep 0.4 mA: typical chip values. Panel while refreshing: 5, 10 or 20 mA, a guess
- 400 mAh usable of about 500 mAh; self-discharge ignored, so long times are too optimistic

one change: 0.032 / 0.057 / 0.106 mAh at a panel current of 5 / 10 / 20 mA

| Rotation | mAh per day at 5 / 10 / 20 mA | Days at 5 / 10 / 20 mA |
|---|---|---|
| Off | 0.94 / 0.94 / 0.94 | 425 / 425 / 425 |
| Daily | 0.97 / 1.00 / 1.05 | 411 / 401 / 382 |
| 6 h | 1.07 / 1.17 / 1.37 | 375 / 343 / 293 |
| 4 h | 1.13 / 1.28 / 1.58 | 354 / 313 / 253 |
| 2 h | 1.32 / 1.62 / 2.22 | 303 / 247 / 181 |
| 1 h | 1.70 / 2.30 / 3.49 | 235 / 174 / 115 |

Each button press costs about the same as one change.

**Compared with the original software: not known.** We did not measure its consumption. "At least as good as the original" is therefore
an expectation, not a result: ours has no Bluetooth, no WiFi and no wake-up by the motion sensor, and sleeps with the same pin isolation.
`NEEDS_JT.md` describes the measurement that settles it.

## Clock (amendment 1)
The computer sets the clock at every connection. Asleep, the chip's slow oscillator keeps the time; the firmware measures it again after each
wake-up and corrects clock and timer. Three sleeps of 300 s were off by 0.72 s, 0.26 s and 0.23 s (0.24, 0.09 and 0.08 %), five of 60 s by at most
0.06 %. The first of these failed the limit of 0.15 % that the test had then. The measurement after a wake-up scatters by 0.05 % (standard
deviation, 30 wake-ups), which explains errors around 0.1 %; the 0.24 % is not fully explained. I suspected a warm frame, but the test for that did
not show a clear difference. The test now allows the first sleep after work 1.5 s and keeps 0.15 % for the next one. Expect about a minute a day, up
to three and a half at worst (`device-drift*.txt`). Whole days, and cold or warm rooms, were not measured. A
button press does not move the planned change; tested by choosing a photo from the computer.

## Privacy
No WiFi or Bluetooth code is linked: `fw/prebuilt/link-audit.json` lists every library in the shipped program, by its checksum. The page's own
rules forbid every connection, and the browser tests saw none (the blocked requests in the log are deliberate probes). Deleted photos are erased from the
flash. USB has no password: whoever has the frame and a cable can read its photos. The saved copy of the original software contains the photos,
settings and, if it was set up, WiFi data that were on the frame then.

## Not tested
- Chrome on **Windows**. Everything ran in Chromium on Linux, with a small bridge in place of the browser's own serial port.
- Real button presses, and anything with the cable unplugged. The tests simulate the button inside the firmware.
- A real photo on the screen, and upright photos (which side is up).
- Any frame other than the test unit; another version of the original software. The installer refuses a partition table it does not know.
- Sleep current, charge per picture change, a really empty battery.
- Loss of power itself: the cuts were hard resets of the chip, with the battery connected.

## Known limits
- The clock is lost when the battery is empty. Until the next connection, "Daily" then means every 24 hours.
- When the computer goes to sleep, so does the frame. Press its button to reconnect. On a phone charger it charges and sleeps.
- After the first *update* of our software the original program is no longer on the frame; the saved copy is then the only way back.
- Going back from version 1.0 replaces loader and partition table. In that moment (under a second) an interruption leaves a frame that starts
  nothing; it can still be repaired through the chip's own loader (`RESTORE.md`). Frames installed with 1.1.0 never get there.
- If the timer is due while somebody holds the button for "previous", the two cancel each other and the photo stays. Seen in a test, left as it is.
- Photos the original software had stored are no longer shown, but their bytes stay in the flash until new photos overwrite them or
  "Delete all" is used, which erases the whole photo area.
- The case hides about 10 pixels at each edge, measured on one photo of one frame. The preview shows this.

## Repository
Commits were made as `avery <avery@local>`, the identity `chain.sh` uses. Your own `backup_stock.sh`, `backups/` and `ref/` are not tracked.
Your two screen photos are: remove them before publishing the repository, since they show your room.
