# Report

State of 2026-12-24, after fix round 3. Firmware 1.3.0, build `2fb687f68`, program SHA-256 `15de023385a25196e2c8f0cee20c8bc7ba56dd173dc32771c4ed7b6d215a6ed2`.
Page `web/picpak.html`, SHA-256 `32928d9f1bcd914d648942a71d47f34472fd01005e57fc9b058bb7d4373a193d`. What became of each finding of the third review: `FIX3_REPORT.md`; of the
second: `FIX2_REPORT.md`; of the first: `FIX1_REPORT.md`.

> **What has run where.** The test frame, 90:64:9B:xx:xx:xx, was away on 2026-12-23 from 13:26 to 19:44 UTC. Most of version 1.3.0 was written and tested without it: the whole program on a simulated board, its parts on simulated memory, the
> page in a browser with simulated frames. Then every test for the real frame ran on it with exactly this program (`tests/frame_back.sh`). Each of the two has a table of its own below. No other frame has been touched.

**How to read the evidence.** `evidence/fix3/` belongs to this version: `device-*.txt` come from the real frame, everything else from this computer. `evidence/fix2/` belongs to 1.2.0, `evidence/fix1/` to 1.1.0, and the files directly in `evidence/`
to 1.0.0; they are named here only where nothing newer exists. Logs of the real frame name commit, files changed since, test script, program and frame.
`evidence/fix3/first-run/` has the logs of a first complete run on that frame, on 2026-12-23, with an earlier build of 1.3.0 (`c0366d453`). What was changed after it stands in section 6 of `FIX3_REPORT.md`; the tables here speak of the final build.

## In short
The third review confirmed the normal operation of 1.2.0 and found that its fixes held only as long as faults come one at a time and go away again. Version 1.3.0 is built for faults that stay, come back, or come together:
a second fault, a restart or a power cut in the middle of handling the first one is part of the tests now. Every finding, S1 to S11, the list of awake paths and the claims have been worked off, each with a test that
fails on 1.2.0 (`FIX3_REPORT.md`).

**Still open before the frames are given away:** the real button, also without the cable; real photos on the screen in both directions; the current compared with the original software (`NEEDS_JT.md`); and the reviewer's verdict.
The page in Chrome on Windows was tried by the owner, with version 1.2.0: "The page worked well."

## What was tested for version 1.3.0, without a frame
| What | How | Result | Evidence |
|---|---|---|---|
| **The whole program** on a simulated board: its own `main.c`, panel driver, photo memory, settings, guard, clock and sleep code, with a simulated chip, flash, panel, battery, button and computer | 37 stories of hours to days each, with hangs, crashes at any moment, an empty battery, cables, wrong bits and people who go on pressing | awake time, drawings, order of the photos and what is left in the flash are as described here | `board-stories.txt` |
| The same with **random lives** | 26,000 random sequences of everything above, several faults at once; an observer of its own checks the rules after every step (no photo twice in a round, none left out, nothing deleted that comes back, no waking period beyond its limit) | no rule broken | `board-chance.txt` (2,000 of them), `board-chance-more.txt` (the others, results only) |
| **The tests for the real frame**, all that `tests/frame_back.sh` runs, tried without it first | the parts of `tests/device.py` and the page's photo test on the simulated board; everything that writes programs (read, update, round trip, first installation and update cut off) on a simulated chip with the loader's rules; your photos and settings saved from 1.2.0, taken away and put back on 1.3.0 | passed; times and currents of a simulation mean nothing | `simulated-device-*.txt`, `page-on-board-1.txt`, `page-on-chip.txt`, `interrupted-on-chip-*.txt`, `owner-on-board.txt` |
| **The page with the real program**: page in Chromium, firmware on the simulated board | a frame without any trouble, asked all the time; sending, showing, deleting, settings; the list damaged, settings damaged, a picture damaged, the cable pulled at several moments; a flash chip that is as slow as data sheets allow at most | what the page says is what is in the flash, and it never reports a problem that is none | `page-on-board-*.txt` |
| **Update 1.2.0 → 1.3.0 → restart** on the simulated board | the memory that 1.2.0 leaves behind, in the middle of a round and of erasing | photos, order, settings and round go on; the erasing is finished | `migration.txt` |
| **Photo memory** | every step of adding, deleting, reordering, clearing and drawing with a power cut before, in and after it; one copy or both of the newest list destroyed; places that lie or fail for a while or for good; worn sectors; both together. Afterwards a search of the raw memory for bytes of deleted photos | `test_store3`, `test_faults`, `test_store` | `host-tests.txt` |
| **Rounds** | 10 random lives with 19,013 drawings in 2,617 rounds, 7,863 uploads, 6,325 deletions and 1,796 new orders (13,368 of these changes while a photo was being drawn), 5,660 starts, 3,070 power cuts, 929 failures of the panel, 707 crashes, 1,160 reading faults and 1,124 damaged copies of the list; and each special case by itself | no repeat and none left out, except where the power went between the end of a drawing and its record, and where nothing that was due could be read ("Known limits") | `host-tests.txt` |
| **Settings and the trial of a new version** | on frames with 14 different pasts: a fault at every single access during a trial (276,819 trials), the power cut at 70,955 moments, one wrong bit 68,424 times for a while and 110,125 times for good; and 210,000 savings in 1,050 random histories in which 1.2 and 1.3 write in turn, 25,958 of them cut off | never confirmed with wrong settings, never replaced without a command, nothing lost | `host-tests.txt` |
| **Installer** | cut off at every small write and at sampled moments of long ones, with all kinds of damaged start records and notes, on a simulated flash with a simplified loader, page and command line. That loader was compared with ESP-IDF's own functions on 106,276 states of the start records | always the program that has been proven to work, or nothing changed | `page-unit-tests.txt` |
| **Page** | 219 unit tests; 85 browser tests with simulated frames: installer, frames that change places, lose requests, are slow, damaged or full, 60 photos of 12 megapixels, random jobs on two frames | no success is reported while the frame has a problem; no connection to the internet was tried | `page-unit-tests.txt`, `page-browser-tests.txt` |
| **The reviewer's own probes** | the same scripts as in the review, on 1.2.0 and on this version | none of the faults that they showed is left; what each of them prints now stands in section 4 of `FIX3_REPORT.md` | `reviewer-probes.txt` |
| **The new tests on old programs** | every test for a finding, run on 1.2.0 | they fail there | `old-code-*.txt` |

The simulated board runs the real source code, but the chip around it is a model: it knows the order of things and their limits, not voltages, currents or real times. A power cut stops between or
inside operations as the simulation knows them.

## What was tested on the real frame
With version 1.3.0, on 2026-12-24, all of it on the one test frame. In the last column the names of the logs `device-*.txt`; (bench) = the same source built with fault injection, build `f04c7196d`, which is never part of the page.

| What | Result | Log |
|---|---|---|
| **The owner's photos and settings** | saved before the first test and compared byte for byte; put back after the last one and compared again | `owner-save`, `owner-restore` |
| **Update from 1.2.0** through the page | 20 s; five photos byte for byte, their order and five settings unchanged | `migration-120-130` |
| **No repeats (A3)** | two runs of 15 picture changes, with the bench program by USB, button, timer and as on battery, with the release by USB; in order and mixed, with quick presses, one photo added, one deleted, two restarts and a reset in the middle of drawing: no photo twice in a round, none left out | `rounds-release`, `rounds` (bench) |
| **A photo that cannot be read (S4)** | two bad readings: drawn all the same. Four: nothing else is drawn in its place, it is still to come, and it is drawn when it can be read; the same on battery, asleep after 0.2 s | `faults` (bench) |
| **Real wrong bits in the flash chip (S2, S4, S5, S8)** | one bit in either copy of the list: all photos there. In a header: the photo stays listed, without its title; eight uploads later the frame says "cannot say" when asked for it, and refuses to store it again. In a picture: it is not drawn, and no other one instead; after three separate occasions it is set aside, the round goes on. One bit in the settings: all of them still right; two: they cannot be read, and nothing replaces them until the reset. Both copies of the list: lost, nothing listed, only "Delete all" helps, and no number is used twice | `damaged` (bench) |
| **A version that cannot find out whether it is on trial (S5)** | eight commands refused, among them the reset of the settings and "Delete all"; nothing written or drawn; confirmed when the loader's records could be read | `faults` (bench) |
| **A panel that hangs (S3)** | three drawings that never ended: the watch ended each one after 76 s, never two in one waking period. After that nothing is drawn by itself any more, the next waking period took 0.2 s, and the frame says that the panel has not answered three times. A command draws once; that worked again, and the count was over | `hangs` (bench) |
| **Timer or button cannot be switched on (S3)** | one restart, then asleep with the one that works; with neither, four restarts, then asleep in safe mode (light sleep, because nothing could end a deep one); everything normal again afterwards | `faults` (bench) |
| **Awake without end (amendment 2)** | with a simulated press every 1.7 s, which never ended, the frame went to sleep after 618 s, 33 pictures later | `endless` (bench) |
| **Erasing in short waking periods (S7)** | 12 deleted photos, and time for two or three of them in each waking period: erased in 6 periods of at most 1.1 s; none of the marks that were in their pictures is left in the 12.7 MB of the photo area | `shortwakes` (bench) |
| Deleted photo | 30 marks and the title found in the flash before, nothing after, in the whole photo area | `erased` |
| Deleted photo on the screen | replaced; also after a hard reset in the middle of drawing it | `release` |
| The cable comes while the picture changes on battery | the frame answers 0.9 s after the press, in the middle of drawing; one picture is drawn, not two | `battery` (bench) |
| Refresh fails, panel never answers | not called shown, drawn at the next try; after 77 s panel off and restart, then drawn | `faults` (bench) |
| Restart at 12 moments while the list is written, and while a deleted photo is erased | the old list or the new one, photos whole; erasing goes on by itself | `faults` (bench) |
| Settings or the loader's records cannot be read after the start | said so, nothing changed meanwhile, the owner's settings back by themselves | `faults` (bench) |
| Photo memory or settings memory fails | nothing listed, nothing changed, back by itself; no false "Saved" | `faults` (bench) |
| Upload, list, read, reorder, delete | byte for byte; repeated upload stored once, also after a restart; wrong requests refused | `release` |
| Photos through the page | previews equal what comes back, all 120,000 pixels; the packed bytes read from the flash equal the bytes sent | `page` |
| Low battery, failing measurement, button held at the start | no refresh without a good voltage measured right then | `battery` (bench) |
| Stuck button | gave up after 9.9 s, slept without drawing, and the timer still woke it | `battery` (bench) |
| Deep sleep with a computer attached | USB gone at once, stayed asleep until its timer after 45.4 s, picture changed, clock within a second | `battery` (bench) |
| Crash guard | four crashes → safe mode, USB answers; a hang is ended by the watchdog | `battery` (bench) |
| Full frame | 404 photos in 118 s, one more refused; all listed, read back and put in another order; a picture change as on battery needs 0.91 s of the processor (0.90 s with few photos); "Delete all" took 0.2 s, the erasing 118 s | `full` (bench) |
| Clock in deep sleep | 300 s while cooling down: −373 ms; 300 s cold: −291 ms (0.10 %, 84 s a day); in the first run −147 and +179 ms. Awake: 3 to 13 s a day | `drift` (bench) |
| Rotation setting | exactly Off, 1, 2, 4, 6 h, Daily, each over a restart; clock changes; showing a photo does not move the plan | `release` |
| Panel, motion sensor | refresh 17.9 s; panel switched off and deaf in its sleep; sensor read back as off | `release`, `faults` (bench) |
| Release has no test commands | 28 commands with the right token refused | `release` |
| **Update cut off** | a program that crashes at once was tried once, then the old one ran again; five writes cut off (while the other half is erased, at half and at nine tenths of the program, at the start record, at the first piece): each time the version that had worked before started, with all photos, their order, the settings and the time zone. Then a complete update | `interrupted-updates` |
| **First installation and going back, cut off** | going back cut off three times (in the photo area, while the original program is written, when it is let in): our software still started; then finished, all 16 MiB the same as the copy. A first installation of a program that crashes at once: one try, then the original software by itself. A first installation cut off at five moments: the original software started each time. Then a complete one; the original program in the other half, loader and partition table are the bytes of the copy | `interrupted-original` |
| **Round trip through the page** | original software written back in 3.0 min and compared; a new copy saved in 2.2 min, the same as the backup, byte for byte; installed and confirmed in 0.3 min. Four wrong copies refused | `page-cycle` |

"Cut off" means a reset by the USB lines some milliseconds after a write was begun, or when the library reported a certain progress. It is not a measured phase of the flash chip, and not a loss of power. In the round trip a normal download was used, the
refused "copy of another frame" was this copy with a changed address, and the test suppressed the restart after going back.

Only with older versions: the screen itself, upright, not mirrored, colours in the right places (two photos of version 1.0, `../../jt_photo_bars.jpg`, `../../jt_photo_welcome.jpg`); the update from 1.1.0 (`../fix2/device-migration-110-120.txt`).

## Hardware safety
- Every write by page or tool goes through one function. It reads the address (MAC) of the chip again on the open connection, refuses anything outside
  the areas the job has named or above 16 MiB, and checks the result with the chip's own checksum.
- Loader and partition table are never written, by no job. Installation and update write only: receipt (once), our settings area, the half that is not running, and
  one start record. Going back writes everything above the table, and only from the copy that the receipt on this very frame names.
- **One decision for all jobs** (install, update, going back, page and command line): which program on the frame has been proven to work? If the start records are in doubt, contradict each other, are used up or
  damaged, nothing is erased at all. The proven program stays untouched until the new one is complete, checked and selected. The first piece of a program is written last, so that a half that was
  cut off can never start.
- Before the first installation the copy is compared with all 16 MiB of the frame.
- The test tools also open only the test unit: its USB serial number is checked on the port that was really opened.
- Nothing here asks for a full chip erase. The library in the page contains that function; no code calls it, and it is never offered.
- Your backups are read-only and were not touched. At the end of round 2 both were compared with their checksums (`../fix2/info-after-install.txt`), at the end of this round again (`backups.txt`).

## Battery (amendment 2)
**Wake-up sources: button and timer, nothing else.** USB power is not visible to the chip as far as probing on the test unit shows
(raw values in `../fix1/device-failures.txt`: GPIO0 and GPIO1 follow the chip's own pull-up and pull-down, so nothing drives them; that is one board), so connecting is
"plug in, press the button once", and page, welcome page and guide say so. On battery the frame never waits for a cable, and it listens to USB only while the data lines
show a computer or a hub. The press counts also in the middle of a picture change on battery: the frame then looks at the data lines again, and waits for the computer only if they are held, 4 s at most. The button frees the frame from every state in which our software sleeps.

**Every way to be awake on battery, with its limit.** The limits are programmed ones. An operation of the flash chip or the panel that has begun may still end after them, and
after 15 s without progress a watchdog restarts the chip, wherever that is (`main.c`: it is switched on before anything else). "Story" is a run of the whole firmware for days
on a simulated board (`board-stories.txt`), not a measurement.

| Started by, or kept awake by | Limit | Where; tested by |
|---|---|---|
| **Asleep.** The timer is set only for a planned change, for something unfinished (below), and once an hour while the button is held down or cannot be switched on as a wake-up source | with the rotation off and nothing unfinished: never awake | `awake_core.h` wake_time; story `rotation`: 0 starts in 5 days |
| Timer too early, a stuck button comes free, a press beyond the allowance (below) | asleep again after about 10 ms, 30 ms with the flash of the light. After a press beyond the allowance the button is left alone for 5 s, so a contact that chatters cannot start the chip all the time | `main.c`; stories `fidget`, `chatter`: 31 to 65 mAh a day with a contact that never rests |
| **Planned change** | one drawing. Measuring the battery first: 5 tries, 2.9 s | measured 18.7 s awake, 17.9 s of it light sleep |
| **A drawing** | sum of all steps 66 s, checked by the compiler; a watch of its own switches the panel off and restarts the chip after 76 s, also from light sleep. If the timer cannot be set there is no light sleep | `epd.c`, `display.c`; story `hang` |
| A drawing that failed | a second one after 1 s, then sleep. Again after 15 min, 1 h, 6 h, then daily; the planned changes wait for that too | `show_core.c`, `awake_core.h`; stories `hang`, `crash` |
| **A panel that hangs** or a crash while drawing | counted in the photo memory *before* a drawing begins, so no restart forgets it. After 3 in a row nothing is drawn by itself any more, only once for a press or a command, until a drawing succeeds | `store_core.c`, `show_core.h` SHOW_STUCK_MAX; stories `hang`, `crash` |
| The end of a drawing cannot be written down | 12 s of tries, then sleep | `awake_core.h` AWAKE_RECORD_MS |
| A panel that does not answer when it is sent to sleep | 2 s, once in each start. Then it is only held in reset, and the button is looked at once more | `epd.c` epd_rest; story `dead`: with a bad contact in the button as well 39 min awake in 3 hours, the allowance |
| **Button** | 0.5 s for more presses, then the drawing. Held for 10 s it counts as stuck and is ignored; its release only wakes the chip for a moment | `input.c`; measured 19.3 s for one press |
| Somebody goes on pressing | 4 min after the last press, 10 min in one piece, whatever happens. And an **allowance**: 30 min of being awake, growing again by 1 min in 12 while asleep. Used up: a press only makes the light flash | `awake_core.h`; `test_awake.c`, story `fidget`: 31 to 41 min awake in 47 to 180 min of constant pressing. Every start and every picture is counted; what is too much is a debt that has to be slept off first |
| **Erasing** what was deleted | 20 s per waking period and not with a low battery. Again every 15 min as long as it gets further, otherwise later and later. What is done is written down every 8 photos and before sleeping | `main.c` SCRUB_MS; story `erase` |
| Settings or list of photos cannot be read | sleep at once; again after 15 min, 1 h, 6 h, then daily | story `defaults` |
| Settings cannot be saved, or a cell of them stays as it is | no reason to be awake, and no reason to erase at every wake-up: after three failures the frame itself notes nothing any more until the next restart | `settings.c` cfg_set, settle; `test_health`, story `stuckbit` |
| Battery too low, or not measurable | no drawing, sleep | story `lowbatt`: 15 s a day |
| **Start** after a reset, a crash or an empty battery | the same limits; the chip's loader has a watchdog of 9 s. Measured 0.1 s if there is nothing to do | `device-battery.txt` |
| **The motion sensor**, which the original software may have left running | not a reason to be awake, but it would use current all the time. It gets the order to switch off with every start until it has confirmed it once, and it cannot wake the chip | `imu.c`, `main.c`; story `sensor` |
| **New version on trial** | stays awake until it has worked for half a second without a break; after 10 s it goes back | `guard_core.h`; stories `trial`, `refused` |
| **Crashes** | four in a row: safe mode, asleep at once, only the button wakes it. Eight: asleep without a look at settings or photos; sixteen if the data lines show a computer, for one that is switched off looks the same. Before that the panel is put to sleep, once: if this ends the start, the next one leaves it alone. The row ends only when the frame has slept in order, or has worked for two minutes at a computer | `guard_core.h`, `main.c`; story `crash`: a crash at any time after every start costs at most 81 s awake a day; story `dip`: the battery breaks down whenever the panel is started |
| **A wake-up source cannot be switched on** | one restart, the first time in a row. Then it sleeps with the one that works. With neither: light sleep (about 0.4 mA) until the button is pressed | `sleep.c`; stories `timer`, `nowake` |
| Data lines held low: a computer, a hub, or the cable just pulled | 4 s after a start, 3 s after the last contact | `power_core.h`; story `cables` |
| **A computer that talks** | none: this is USB power, not the battery. When it goes to sleep the frame does too | |
| **The chip's own loader**, between two steps of the installer | **none**: nothing of ours runs then. The page says at the end whether the frame has really started again, asks for the button or the cable if not, and warns before leaving. If a frame was left in there, a line on the page names it until it is known to have started again; `RESTORE.md` says what to do | not covered by our software; the page: `page-browser-tests.txt` |

**Measured on the real frame** (application time from the frame's own log; simulated battery starts with the cable in, because the test needs it; the code does not see the
computer in them):

| Started by | Awake | of it light sleep | Processor running | Refreshes |
|---|---|---|---|---|
| timer, picture changes | 18.74 s | 17.88 s | 0.90 s | 1 |
| button, next picture | 19.32 s | 17.88 s | 1.47 s | 1 |
| reset, nothing to draw | 0.12 s | 0.00 s | 0.12 s | 0 |
| timer, battery too low to draw | 0.13 s | 0.00 s | 0.16 s | 0 |
| button, battery too low to draw | 1.29 s | 0.00 s | 1.32 s | 0 |
| button held for 2 s, previous picture | 20.69 s | 17.89 s | 2.84 s | 1 |

"Processor running" includes 0.03 s from the wake-up to our code. Evidence: `device-battery.txt` (bench). Compared with 1.2.0 (`../fix2/device-wake.txt`) a picture change needs 0.1 s more of the processor, about 0.0007 mAh: every record of the photo memory is
written twice, and the settings are read more carefully.

**Not measured: every current.** The table is an estimate from the measured times and these assumptions (`tools/battery_estimate.py`; its inputs and everything it assumes stand in `battery-estimate.txt`):
- deep sleep 39.18 µA: measured by the picpak-tesserae-client project on this board with its firmware, not by us with ours
- processor 25 mA, light sleep 0.4 mA: typical chip values. Panel while refreshing: 5, 10 or 20 mA, a guess
- 400 mAh usable of about 500 mAh; self-discharge ignored, so long times are too optimistic

One change: 0.033 / 0.058 / 0.108 mAh at a panel current of 5 / 10 / 20 mA

| Rotation | mAh per day at 5 / 10 / 20 mA | Days at 5 / 10 / 20 mA |
|---|---|---|
| Off | 0.94 / 0.94 / 0.94 | 425 / 425 / 425 |
| Daily | 0.97 / 1.00 / 1.05 | 411 / 401 / 382 |
| 6 h | 1.07 / 1.17 / 1.37 | 373 / 341 / 292 |
| 4 h | 1.14 / 1.29 / 1.59 | 351 / 311 / 252 |
| 2 h | 1.34 / 1.64 / 2.23 | 299 / 245 / 179 |
| 1 h | 1.73 / 2.33 / 3.52 | 231 / 172 / 114 |

Each button press costs about the same as one change.

**What the limits allow at most when something goes wrong** (same assumptions, panel at 20 mA):

| What | Awake | mAh |
|---|---|---|
| nobody presses any more, and something keeps it awake | 240 s, once | 1.7 |
| one waking period, whatever happens in it (a drawing under way still ends) | 676 s, once | 5.1 |
| the button is pressed all the time: the allowance, processor and panel at work | 1800 s, once | 22.5 |
| ... and what grows again, as long as that goes on | 7200 s a day | 90.0 |
| a button contact that chatters without end, when the allowance is used up | 7 to 9 % of the time | 31 to 65 a day (story `chatter`, panel at 10 mA) |
| the panel hangs at every drawing, until the frame gives up | 3 x 76 s, once | 2.9 |
| all 404 places for photos have to be erased, 20 s at a time | about 125 s, once | 0.9 |
| neither timer nor button can wake it: light sleep until the button is pressed | all day | 9.6 |

**Compared with the original software: not known, and not claimed.** We did not measure its consumption. "At least as good as the original" is the goal of
amendment 2; reasons to expect it are that ours has no Bluetooth, no WiFi and no wake-up by the motion sensor. `NEEDS_JT.md` describes the measurement that settles it.

**Wear.** The round is recorded in flash: a picture change writes the index twice, a change of the list once, each time both sectors of the next of 8 pairs. 1600 picture changes erased each of the 16 index
sectors 400 times, twice as often as in 1.2.0: that is the price for a second copy. One change every hour for 10 years: 21,900 erasures per sector; the chip is rated for 100,000. While photos
are erased the index is written after every 8th, not after each one. Settings: each change erases one sector, and two of the three take turns: 1000 changes erase each of the two 500 times; saving what is there already erases nothing (`host-tests.txt`).

## Clock (amendment 1)
The computer sets the clock at every connection. Asleep, the chip's slow oscillator keeps the time; the firmware measures it again after each
wake-up and corrects clock and timer. Three sleeps of 300 s were off by 0.72 s, 0.26 s and 0.23 s (0.24, 0.09 and 0.08 %), five of 60 s by at most
0.06 %. The first of these failed the limit of 0.15 % that the test had then. The measurement after a wake-up scatters by 0.05 % (standard
deviation, 30 wake-ups), which explains errors around 0.1 %; the 0.24 % is not fully explained. I suspected a warm frame, but the test for that did
not show a clear difference. The test now allows the first sleep after work 1.5 s and keeps 0.15 % for the next one. (`fix1/device-drift*.txt`; the
clock code has not changed since.) With 1.3.0 four more sleeps of 300 s were off by 0.05 to 0.12 % (`fix3/device-drift.txt`, `fix3/first-run/device-drift.txt`). That is one or two minutes a day; the
worst error ever observed, extrapolated, is three and a half. Whole days, and cold or warm rooms, were not measured. A
button press does not move the planned change; tested by choosing a photo from the computer.

**"Once a day" means once for each day of the calendar.** The chip counts the time awake and asleep with two clocks that do not run alike, and every computer puts the time right, so 8:00 may come twice on a day or not at all.
The plan therefore says for which day it is. A correction of up to six hours, forwards or back, and daylight saving time neither bring a second change nor leave one out (story `daily`, `test_schedule`). While a computer keeps the
frame awake, for days if need be, the plan follows the time every minute (story `days`). If the clock was lost and a computer brings the time back, a day that has had its change does not get another one.

## Privacy
No WiFi or Bluetooth code is linked: exactly the 30 libraries of a reviewed list are in the program, by its checksum (`fw/libraries.txt`,
`fw/prebuilt/link-audit.json`), and the check refuses an incomplete program file, map or table. The original software, which stays on the frame until the first update, is not covered by this. The page's own
rules forbid every connection, and the browser tests saw none (the blocked requests in the log are deliberate probes).

**Deleted photos** are erased from the flash and read back as blank, not only taken off the list. This needs time: about 0.3 s for each, while the frame is connected, or 20 s every quarter of an hour on battery. Until it is done
the page says so, and if the newest list gets damaged meanwhile, the frame does not go back to an older one that still has them. What the original software has stored is counted too (`foreign`), and "Delete all" erases it, also
with an empty list. Only when the page says that no picture is left in its memory has the frame found every place blank. The screen keeps its picture until the next drawing has ended.

USB has no password: whoever has the frame and a cable can read its photos. The saved copy of the original software contains the photos, settings and, if it was set up, WiFi data that were on the frame then. What of this
project should not be given away with a frame: `NEEDS_JT.md`, item 8.

## Not tested
- Version 1.3.0 of the page in Chrome on **Windows**. The owner used 1.2.0 there, without trouble. All tests ran in Chromium on Linux, with a small bridge in place of the browser's own serial port.
- Real button presses, and anything with the cable unplugged. The tests simulate the button inside the firmware.
- How real photos look on the screen, and upright photos (which side is up): nobody has reported that yet.
- Any frame other than the test unit; another version of the original software. The installer refuses a partition table it does not know, and a frame whose start records
  are blank.
- Sleep current, charge per picture change, a really empty battery.
- Loss of power itself: the cuts on the real frame were hard resets of the chip, with the battery connected. A panel that really hangs: that was simulated in the program.
- Real wear: worn and stuck places of the flash were only simulated.

## Known limits
- If the power goes between the end of a refresh and its record, well under a second, that photo is drawn once more in the same round.
- If a photo cannot be read on three separate occasions, the round goes on without it. If that was a passing fault, it gets its turn at the end of the next round.
- If the screen has to change and nothing that is due can be read, an earlier photo comes back. That is the only repeat besides the first point, and only if a deleted photo is on the screen, a drawing has failed, or the info page is showing.
- A place of the photo memory that can neither be erased nor written over any more keeps what it holds. It is tried with three starts, then it is not used any more; the page goes on saying that something is left in the memory,
  and that is true. "Delete all" tries it again.
- Every change of the list needs two sectors of the index. One that is worn out costs one or two failed changes, then its pair is left out and everything goes on, also when the frame sleeps in between. Not covered: it loses
  its power, down to the battery, after exactly one try each time. Then it does not learn from it, and no change succeeds as long as that goes on. No photo is lost by that.
- A pair of index sectors that is left out stays out, also after "Delete all". Two of the eight pairs are enough to work with. A pair with a cell that does not keep its charge is left out only as long as more than four are in use.
- If both copies of the newest list of photos are damaged, the photos cannot be used any more, although their pictures may be whole: the frame cannot tell them from deleted ones. "Delete all", then send them again.
- If the flash chip does not answer at all while the frame starts, longer than its three tries take, the frame can say for five seconds that its list is lost, until it looks again. The page asks the frame once more before it deletes anything.
- An update from 1.2.0: that version wrote its list only once. If the power failed in the very last piece of that one record, the list can look as if a newer one had been lost, and the frame then asks for "Delete all".
  In a test that aims at this piece it was 1 of about 4,000 records (`host-tests.txt`).
- Settings: one wrong bit is put right by its checksum. If two bits of the same record are wrong, or the whole sector is lost, the frame says that its settings cannot be read, and goes on with the usual ones. Then they have to be entered again.
- If the settings memory takes nothing three times in a row, the frame does not try to write notes of its own there any more until its next restart. What the owner changes is still tried every time.
- Settings from long ago can come back if three things meet: a sector that still holds them and takes neither writing nor erasing any more; a power failure in the very moment, some millionths of a second, in which new ones
  are put into force; and another one within a tenth of a second at the start after that. Seen only in a simulation that was made for it.
- A start that ends before our program has noted it cannot be counted: in the chip's loader, or in about the first hundredth of a second after it (story `crash` begins at 12 ms). With a battery so empty that every start breaks down at once the chip therefore tries again and again, until it
  is charged. (A new version that crashes so early is given up by the loader after its first try.)
- An upload whose answers all got lost is cleared up at the next "Send", also after the page was closed. If the browser keeps nothing (private window), the page compares the pictures instead; the same photo sent with
  another crop or other colours is another picture and is stored as one.
- The clock is lost when the battery is empty. Until the next connection, "Daily" then means every 24 hours. If the computer brings the time back after the chosen hour, but before these 24 hours are over, that day has no change by itself. A drop of the voltage that restarts the frame takes the time and the plan with it, so the day on which that happens can have two changes by itself, or none. The same if a new time is chosen at a computer whose own clock is wrong.
- "Plug in, press the button once": if the frame happens to wake for a planned change between the two, it is connected already, and the press also brings the next photo.
- When the computer goes to sleep, so does the frame. Press its button to reconnect. On a phone charger it charges and sleeps.
- After the first *update* of our software the original program is no longer on the frame; the saved copy is then the only way back.
- An update that is cut off can also start the new version: the last write may have been complete.
- **Power lost in the first seconds of a new version**: the frame's own loader and the new version each rewrite its start record once. A power failure in just these hundredths of a second can leave a record that makes no sense.
  The new version then still proves itself or goes back, by itself. Only one that crashes in its very first moments would start again and again (`RESTORE.md`, "One moment is not in our hands"). With a charged battery, pulling the cable is no power failure.
- If version 1.2.0 was cut off by a power failure just while it moved its settings to another sector, there is no room for the proof that a new version has to give. The update then goes back by itself, without a changed byte;
  1.2.0 tidies up with its next start, and the next update succeeds.
- Going back from 1.3 to 1.2 is not offered. What it would do to the photos stands in `RESTORE.md`.
- The case hides about 10 pixels at each edge, measured on one photo of one frame. The preview shows this.

## Repository
Commits were made as `avery <avery@local>`, the identity `chain.sh` uses. Your own `backup_stock.sh`, `backups/` and `ref/` are not tracked.
Your two screen photos are, and they show your room. They are also in what was pushed to GitHub on 2026-12-23, up to `6ecf7a8`: `NEEDS_JT.md`, item 8. Page and program there are those of 1.2.0; nothing has been pushed since.
