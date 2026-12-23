# Report

State of 2026-12-23, after fix round 2. Firmware 1.2.0, build `e48b8290e`, program SHA-256 `1ab7abcf4a6f99e04625bfe7acb6ec9493eba78c4b974217e7902d0f2043c07c`.
Page `web/picpak.html`, SHA-256 `594c7d44e52130a4002c5dac9309e77fc110f303d55a35de6eb53e544e917abe`. All hardware tests ran on
the one test unit, AA:BB:CC:DD:EE:FF. What became of each finding of the second review: `FIX2_REPORT.md`; of the first: `FIX1_REPORT.md`.

**How to read the evidence.** Files in `evidence/fix2/` belong to this version. Device logs name commit, files changed since, test script, program and
frame; page logs with the real frame name the page. Files in `evidence/fix1/` (version 1.1.0) and directly in `evidence/` (1.0.0) are named here only where nothing
newer exists.

## In short
Every photo is now shown once before any is shown again (amendment 3), and the findings of the second review were worked off one by one; two points are followed
only in part, and the report says which. Installations, updates and going back were cut off or broken on purpose on the test frame, and in every one of these trials
something started and USB stayed reachable. **Still open before the frames are given away:** Chrome on Windows, the real button without the cable, real photos on the
screen in both directions, and the current compared with the original software (`NEEDS_JT.md`). And the reviewer's verdict.

## What was tested on the real frame, version 1.2.0
| What | Result | Evidence |
|---|---|---|
| **No repeats (A3)** | 16 picture changes by USB, button, timer and on battery, in order and mixed, with quick presses, one photo added, one deleted, a restart and a reset in the middle of drawing: no photo twice in a round, none left out | `device-rounds.txt` (bench) |
| Update from version 1.1.0 | 1.1.0 really installed first, next to the original software; then the update through the page: five photos byte for byte, their order and five settings unchanged | `device-migration-110-120.txt` |
| First installation | under the original loader; loader, table and the original program in the other half unchanged, read back byte by byte | `interrupted-original.txt` |
| First installation cut off by a reset at four moments (three while the program was written, one while the start record was) | the original V1.1.21 started each time, USB and loader reachable | `interrupted-original.txt` |
| First installation of a program that crashes | one try, then the loader started the original software by itself | `interrupted-original.txt` |
| Update cut off by a reset at four moments; to a program that crashes; complete | the version before, or at the end the new one; three photos, order, settings and time zone unchanged each time | `interrupted-updates.txt` |
| Going back, cut off in the photo area and while a program was written; then completed | our software started both times; at the end all 16 MiB identical to the backup | `interrupted-original.txt` |
| Round trip through the page | original software back in 3.2 min; a new copy in 2.2 min, byte for byte equal to the backup; installed, running and confirmed after 0.3 min; four wrong copies refused | `page-cycle.txt` |
| Refresh fails, panel never answers | not called shown, drawn at the next try; after 77 s panel off and restart, then drawn | `device-doubts.txt` (bench) |
| Restart at six moments while the list is written, and while a deleted photo is erased | the old list or the new one, photos whole; erasing goes on by itself | `device-doubts.txt` (bench) |
| Settings or the loader's records cannot be read after the start | said so, nothing changed meanwhile, the owner's settings back by themselves | `device-doubts.txt` (bench) |
| Photo memory or settings memory fails | nothing listed, nothing changed, back by itself; no false "Saved" | `device-failures.txt` (bench) |
| Upload, list, read, reorder, delete | byte for byte; repeated upload stored once, also after a restart; wrong requests refused | `device-storage.txt` (bench), `device-storage-release.txt` |
| Photos through the page | previews equal what comes back, all 120,000 pixels; the packed bytes read from the flash equal the bytes sent | `device-page.txt` |
| Deleted photo | 30 marks and the title found in the flash before, nothing after, in the whole photo area | `device-erased.txt` |
| Deleted photo on the screen | replaced; also after a hard reset in the middle of drawing it | `device-offscreen.txt` (bench), `device-offscreen-release.txt` |
| Low battery, failing measurement, button held at the start | no refresh without a good voltage measured right then | `device-lowbatt.txt` (bench) |
| Stuck button | gave up after 9.9 s, slept without drawing, and the timer still woke it | `device-stuck.txt` (bench) |
| Awake time per start | see Battery | `device-wake.txt` (bench) |
| Deep sleep with a computer attached | USB gone at once, stayed asleep until its timer after 45.3 s, picture changed, clock within a second | `device-sleep.txt` (bench) |
| Full frame | 404 photos listed, read back and reordered, the next one refused; a picture change on battery takes 0.80 s of processor time; all erased in 114 s | `device-full.txt` (bench) |
| Rotation setting | exactly Off, 1, 2, 4, 6 h, Daily, each over a restart; clock changes; showing a photo does not move the plan | `device-schedule.txt` (bench) |
| Panel, motion sensor | refresh 17.9 s; panel switched off and deaf in its sleep; sensor read back as off | `device-panel.txt`, `device-failures.txt` (bench) |
| Crash guard | four crashes → safe mode, USB answers; a hang is ended by the watchdog | `device-crash.txt` (bench) |
| Release has no test commands | 19 commands with the right token refused | `device-release.txt` |
| Screen | upright, not mirrored, colours in the right places: your two photos, of version 1.0 | `../../jt_photo_bars.jpg`, `../../jt_photo_welcome.jpg` |

(bench) = the same source built with fault injection, build `1c5675495`. It is never part of the page. "Cut off" means a reset by the USB lines some
milliseconds after a write was begun, or when the library reported a certain progress. It is not a measured phase of the flash chip, and not a loss of power.
In the round trip a normal download was used, the refused "copy of another frame" was this copy with a changed address, and the test suppressed the restart after going back.

## What was only tested without the frame
- **Rounds**: 120 random sequences on the real round and storage code: 381,628 drawings in 68,881 rounds, 48,105 uploads, 41,566 deletions, 9,406 new orders, 82,231 starts, 53,994 power cuts (9,355 of them between the end of a drawing and its record), and the reviewer's sequences (`host-tests.txt`). Between any two picture changes a round had no repeat and left nothing out, except photos whose refresh was cut off.
- **Photo store**: 708 + 1,224 + 1,882 simulated power cuts, reads that fail or lie once or for good, raw search of all slots for bytes of deleted photos (`host-tests.txt`).
- **Settings and confirmation**: a fault at every single access during a trial (`host-tests.txt`).
- **Page unit tests**, 58 of them, with the installer running against a simulated flash and a simplified loader: installation, update and going back cut off at sampled
  moments (every small write; beginning, middle and end of long ones); something always starts (`page-unit-tests.txt`).
- **Page in Chromium with simulated frames**: 19 scenarios for the installer, uploads and frames that change places, a frame that loses requests, damaged photos, 60 photos
  of 12 megapixels, no network request at all (`page-browser-tests.txt`).
- **The tests catch the reviewed code** of both reviews: `old-code-must-fail.txt`.

Simulated cuts are not physical ones: they stop between or inside flash operations as the simulation knows them.

## Hardware safety
- Every write by page or tool goes through one function. It reads the address (MAC) of the chip again on the open connection, refuses anything outside
  the areas the job has named or above 16 MiB, and checks the result with the chip's own checksum.
- Loader and partition table are never written, by no job. Installation and update write only: receipt (once), our settings area, the half that is not running, and
  one start record. Going back writes everything above the table, and only from the copy that the receipt on this very frame names.
- Before the first installation the copy is compared with all 16 MiB of the frame. Doubtful start records stop everything before the first erase.
- The test tools also open only the test unit: its USB serial number is checked on the port that was really opened.
- Nothing here asks for a full chip erase. The library in the page contains that function; no code calls it, and it is never offered.
- Both of your backups were compared with their checksums at the very end and are unchanged (`info-after-install.txt`).

## Battery (amendment 2)
**Wake-up sources: button and timer, nothing else.** USB power is not visible to the chip as far as probing on the test unit shows
(raw values in `../fix1/device-failures.txt`: GPIO0 and GPIO1 follow the chip's own pull-up and pull-down, so nothing drives them; that is one board), so connecting is
"plug in, press the button once", and page, welcome page and guide say so. On battery the frame never waits for a cable, and it listens to USB only while the data lines
show a computer or a hub. The button frees the frame from every state in which our software sleeps.

**Every way to be awake on battery, with its limit.** The limits are programmed ones. An operation of the flash chip or the panel that has begun may still end after them, and
after 15 s without progress a watchdog restarts the chip, wherever that is (`main.c`: it is switched on before anything else). "Story" is a run of the whole firmware for days
on a simulated board (`board-stories.txt`), not a measurement.

| Started by, or kept awake by | Limit | Where; tested by |
|---|---|---|
| **Asleep.** The timer is set only for a planned change, for something unfinished (below), and once an hour while the button is held down or cannot be switched on as a wake-up source | with the rotation off and nothing unfinished: never awake | `awake_core.h` wake_time; story `rotation`: 0 starts in 5 days |
| Timer too early, a stuck button comes free, a press beyond the allowance (below) | asleep again after about 10 ms, 30 ms with the flash of the light | `main.c`; story `fidget` |
| **Planned change** | one drawing. Measuring the battery first: 5 tries, 2.9 s | measured 18.6 s awake, 17.9 s of it light sleep |
| **A drawing** | sum of all steps 66 s, checked by the compiler; a watch of its own switches the panel off and restarts the chip after 76 s, also from light sleep. If the timer cannot be set there is no light sleep | `epd.c`, `display.c`; story `hang` |
| A drawing that failed | a second one after 1 s, then sleep. Again after 15 min, 1 h, 6 h, then daily; the planned changes wait for that too | `show_core.c`, `awake_core.h`; stories `hang`, `crash` |
| **A panel that hangs** or a crash while drawing | counted in the photo memory *before* a drawing begins, so no restart forgets it. After 3 in a row nothing is drawn by itself any more, only once for a press or a command, until a drawing succeeds | `store_core.c`, `show_core.h` SHOW_STUCK_MAX; stories `hang`, `crash` |
| The end of a drawing cannot be written down | 12 s of tries, then sleep | `awake_core.h` AWAKE_RECORD_MS |
| **Button** | 0.5 s for more presses, then the drawing. Held for 10 s it counts as stuck and is ignored; its release only wakes the chip for a moment | `input.c`; measured 19.2 s for one press |
| Somebody goes on pressing | 4 min after the last press, 10 min in one piece, whatever happens. And an **allowance**: 30 min of being awake, growing again by 1 min in 12 while asleep. Used up: a press only makes the light flash | `awake_core.h`; `test_awake.c`, story `fidget`: 31 to 45 min awake in 47 to 180 min of constant pressing |
| **Erasing** what was deleted | 20 s per waking period and not with a low battery. Again every 15 min as long as it gets further, otherwise later and later. What is done is written down every 8 photos and before sleeping | `main.c` SCRUB_MS; story `erase` |
| Settings or list of photos cannot be read | sleep at once; again after 15 min, 1 h, 6 h, then daily | story `defaults` |
| Battery too low, or not measurable | no drawing, sleep | story `lowbatt`: 15 s a day |
| **Start** after a reset, a crash or an empty battery | the same limits; the chip's loader has a watchdog of 9 s. Measured 0.1 s if there is nothing to do | `device-wake.txt` |
| **New version on trial** | stays awake until it has worked for half a second without a break; after 10 s it goes back | `guard_core.h`; stories `trial`, `refused` |
| **Crashes** | four in a row: safe mode, asleep at once, only the button wakes it. Eight: asleep before anything else is touched. The row ends only when the frame has slept in order, or has worked for two minutes at a computer | `guard_core.h`; story `crash`: a crash at any time after every start costs at most 4.3 min a day |
| **A wake-up source cannot be switched on** | one restart, the first time in a row. Then it sleeps with the one that works. With neither: light sleep (about 0.4 mA) until the button is pressed | `sleep.c`; stories `timer`, `nowake` |
| Data lines held low: a computer, a hub, or the cable just pulled | 4 s after a start, 3 s after the last contact | `power_core.h`; story `cables` |
| **A computer that talks** | none: this is USB power, not the battery. When it goes to sleep the frame does too | |
| **The chip's own loader**, between two steps of the installer | **none**: nothing of ours runs then. The page says at the end whether the frame has really started again, asks for the button or the cable if not, warns before leaving, and reminds at the next start; `RESTORE.md` says what to do | not covered by our software |

**Measured on the real frame** (application time from the frame's own log; simulated battery starts with the cable in, because the test needs it; the code does not see the
computer in them):

| Started by | Awake | of it light sleep | Processor running | Refreshes |
|---|---|---|---|---|
| timer, picture changes | 18.64 s | 17.88 s | 0.80 s | 1 |
| button, next picture | 19.23 s | 17.88 s | 1.38 s | 1 |
| reset, nothing to draw | 0.10 s | 0.00 s | 0.10 s | 0 |
| timer, battery too low to draw | 0.11 s | 0.00 s | 0.14 s | 0 |
| button, battery too low to draw | 1.27 s | 0.00 s | 1.30 s | 0 |
| button held for 2 s, previous picture | 20.60 s | 17.88 s | 2.75 s | 1 |

"Processor running" includes 0.03 s from the wake-up to our code. Evidence: `device-wake.txt`, `device-stuck.txt`.

**Not measured: every current.** The table is an estimate from the measured times and these assumptions (`tools/battery_estimate.py`):
- deep sleep 39.18 µA: measured by the picpak-tesserae-client project on this board with its firmware, not by us with ours
- processor 25 mA, light sleep 0.4 mA: typical chip values. Panel while refreshing: 5, 10 or 20 mA, a guess
- 400 mAh usable of about 500 mAh; self-discharge ignored, so long times are too optimistic

One change: 0.032 / 0.057 / 0.107 mAh at a panel current of 5 / 10 / 20 mA

| Rotation | mAh per day at 5 / 10 / 20 mA | Days at 5 / 10 / 20 mA |
|---|---|---|
| Off | 0.94 / 0.94 / 0.94 | 425 / 425 / 425 |
| Daily | 0.97 / 1.00 / 1.05 | 411 / 401 / 382 |
| 6 h | 1.07 / 1.17 / 1.37 | 374 / 342 / 292 |
| 4 h | 1.13 / 1.28 / 1.58 | 353 / 312 / 253 |
| 2 h | 1.33 / 1.63 / 2.22 | 301 / 246 / 180 |
| 1 h | 1.72 / 2.31 / 3.50 | 233 / 173 / 114 |

Each button press costs about the same as one change.

**Compared with the original software: not known, and not claimed.** We did not measure its consumption. "At least as good as the original" is the goal of
amendment 2; reasons to expect it are that ours has no Bluetooth, no WiFi and no wake-up by the motion sensor. `NEEDS_JT.md` describes the measurement that settles it.

**Wear.** The round is recorded in flash: a picture change writes the index twice, a list change once, each time into the next of 16 sectors. 1600 picture changes erased each of the 16 index sectors 200 times. One change every hour for 10 years: 10,950 erasures per sector; the chip is rated for 100,000 (`host-tests.txt`).

## Clock (amendment 1)
The computer sets the clock at every connection. Asleep, the chip's slow oscillator keeps the time; the firmware measures it again after each
wake-up and corrects clock and timer. Three sleeps of 300 s were off by 0.72 s, 0.26 s and 0.23 s (0.24, 0.09 and 0.08 %), five of 60 s by at most
0.06 %. The first of these failed the limit of 0.15 % that the test had then. The measurement after a wake-up scatters by 0.05 % (standard
deviation, 30 wake-ups), which explains errors around 0.1 %; the 0.24 % is not fully explained. I suspected a warm frame, but the test for that did
not show a clear difference. The test now allows the first sleep after work 1.5 s and keeps 0.15 % for the next one. That is about a minute a day; the
worst observed error, extrapolated, is three and a half (`fix1/device-drift*.txt`; the clock code has not changed since). Whole days, and cold or warm rooms, were not measured. A
button press does not move the planned change; tested by choosing a photo from the computer.

## Privacy
No WiFi or Bluetooth code is linked: exactly the 32 libraries of a reviewed list are in the program, by its checksum (`fw/libraries.txt`,
`fw/prebuilt/link-audit.json`). The original software, which stays on the frame until the first update, is not covered by this. The page's own
rules forbid every connection, and the browser tests saw none (the blocked requests in the log are deliberate probes). Deleted photos are erased from the
flash, as soon as the frame is awake for long enough; until then the page says so. USB has no password: whoever has the frame and a cable can read its photos. The saved copy of
the original software contains the photos, settings and, if it was set up, WiFi data that were on the frame then.

## Not tested
- Chrome on **Windows**. Everything ran in Chromium on Linux, with a small bridge in place of the browser's own serial port.
- Real button presses, and anything with the cable unplugged. The tests simulate the button inside the firmware.
- A real photo on the screen, and upright photos (which side is up).
- Any frame other than the test unit; another version of the original software. The installer refuses a partition table it does not know, and a frame whose start records
  are blank.
- Sleep current, charge per picture change, a really empty battery.
- Loss of power itself: the cuts were hard resets of the chip, with the battery connected. A panel that really hangs: that was simulated in the program.

## Known limits
- If the power goes between the end of a refresh and its record, well under a second, that photo is drawn once more in the same round.
- The clock is lost when the battery is empty. Until the next connection, "Daily" then means every 24 hours.
- When the computer goes to sleep, so does the frame. Press its button to reconnect. On a phone charger it charges and sleeps.
- After the first *update* of our software the original program is no longer on the frame; the saved copy is then the only way back.
- If all answers to an upload got lost and the page is closed before "Send" was clicked again, sending the same file later can store it twice.
- An update that is cut off can also start the new version: the last write may have been complete.
- Photos the original software had stored are no longer shown, but their bytes stay in the flash until new photos overwrite them or
  "Delete all" is used, which erases the whole photo area.
- The case hides about 10 pixels at each edge, measured on one photo of one frame. The preview shows this.

## Repository
Commits were made as `avery <avery@local>`, the identity `chain.sh` uses. Your own `backup_stock.sh`, `backups/` and `ref/` are not tracked.
Your two screen photos are: remove them before publishing the repository, since they show your room.
