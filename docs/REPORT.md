# Report

State of 2026-12-25, in the night (UTC), after fix round 4. Firmware 1.4.0, build `9eb103cd1`, program SHA-256 `e6e116ffbd2dd04166292efeb198b5aed51ed4c7984c263bdcdce443a7d84aa1`.
Photo page `web/picpak.html`, SHA-256 `1f0cf2bbb8d13136a6e2b038b4f33252a838ec9f7e8e6e96fabeb29649bd440f`. Installer page `web/install.html`, SHA-256 `f66c7d4d98571050e25fff4f6b207d0c4fb93c77b504493cdab2e4e5975305c4`.
What became of each finding of the fourth review: `FIX4_REPORT.md`; of the earlier ones: `FIX3_REPORT.md`, `FIX2_REPORT.md`, `FIX1_REPORT.md`. The rules that the software has to keep, and why it keeps them: `DESIGN.md`.

> **What has run where.** Two kinds of evidence, never mixed: the **real frame** (the test unit named in `test-frame.local`, the only one that has ever been opened) and **this computer** (the whole firmware on a simulated board, its parts on simulated memory, the pages in a browser with
> simulated frames and a simulated loader). A simulation knows the order of things and their limits, not voltages, currents, ink or real times. It does not show an interrupt that comes in the middle of something either, nor how a flash chip or a panel ages, nor the serial driver of Windows.
> The random lives have far more trouble in two weeks than a frame has in years. That none of so many fails, or that one does, says nothing about how often it happens to a real one.

**How to read the evidence.** Everything named here is in `evidence/fix4/`. `MANIFEST.md` there names for every log the commit, the program and the pages with their hashes, the command, what it ran on and how it ended; `tools/evidence.py check` compares the folder with it.
`device-*.txt` come from the real frame, everything else from this computer. (bench) = the same source built with fault injection, build `bbcc5eee5`, which is never part of a page or a release.

## In short
The fourth review found 1.3.0 not fit to be given away: deleted photos could come back after a false reading, a photo could be left out unseen, damaged settings could silently become the usual ones, and the installer believed a record that proves nothing. Version 1.4.0 does not patch these
cases one by one. Where a rule could not follow from the design, that part was rebuilt: what cannot be read is a state of its own everywhere, never "empty" and never "the usual value" (`DESIGN.md`).

The page is two pages now. **`picpak.html`** is for the family: photos, settings, and updates of Shoebox itself. It contains no way to install on a frame with its original software, to go back to it, or to erase the copy of it that is on the frame. **`install.html`** is for everybody who owns such a frame: save the
original software, install, update, go back, one step per screen (`INSTALL.md`).

**Open before frames are given away or the project is made public** (`NEEDS_JT.md`): the real button, also without the cable; real photos on the screen in both directions; the installer page in Chrome on Windows with a real frame; the current compared with the original software; and the reviewer's verdict.

## What was tested without a frame
| What | How | Result | Evidence |
|---|---|---|---|
| **The parts of the firmware**: photo list, rounds, settings, waking time, drawing, clock, protocol | compiled for this computer with checks for bad memory accesses and undefined behaviour; a flash in memory that lies, refuses, wears out, and loses its power at every single access | all of them passed: 87 different ones, and 63 stories on the simulated board. Among them 135,263 power cuts in the photo list | `firmware-parts.txt` |
| **The whole firmware on the simulated board**: each promise of `DESIGN.md`, and each kind of trouble, as a story of its own | the real program; chip, flash, panel, battery, button and computer are simulated | all stories passed | `firmware-parts.txt` |
| **Random lives** of it, with troubles of every kind | the simulated panel compares each picture bit by bit with the photo that was sent | 240 lives of two weeks each, every promise kept: 52,043 starts, 4,753 crashes, 22,557 pictures; no waking period on battery longer than 722.3 s. That is about these 240. Six others are known in which 1.4.0 broke a promise: 600, 666, 1038, 1311, 1334 and 20229 (`FIX4_REPORT.md`, the notes) | `firmware-lives.txt` |
| **The observer**: random lives, judged only by what an owner can see | see `FIX4_REPORT.md`, section 5 | 340 lives, 100 of them begun with 1.3.0 or 1.2.0, and 2,160 more with other random numbers: no promise broken. (In 2 of the 2,160 something was lost, and the frame said so; the observer allows that. Where nobody outside can tell whether a drawing was recorded he follows both possibilities. When there are more than 4,096 he has lost the thread, says so, and begins with that round anew.) The same trouble with 1.3.0: 52 of 60 lives | `observer.txt`, `observer-lives.txt` |
| **Do these tests notice anything?** | the test for each finding on the version that had it; and mistakes that were put into the program on purpose | every finding of this review is shown on 1.3.0, for its own reason, and is gone in this version (the six `old-code-…4.txt`). The other twelve show the findings of the earlier rounds on the versions of that time, and that 1.3.0 had answered them. All 38 mistakes in the photo list and all 14 in the rest are noticed. In the settings 18 more were tried by hand, and 15 were noticed (`FIX4_REPORT.md`, section 9; no log) | `old-code-*.txt`, `tools-judge*.txt` |
| **The reviewer's own programs** | on 1.3.0 and on this version | 15 of the 31 show something on 1.3.0, as the review says; here none of them does. The others have nothing to say on either. Three could not be carried over to this version, and tests of this project stand in for them (`FIX4_REPORT.md`, section 4) | `reviewer-probes.txt` |
| **Updates** from 1.2.0 and 1.3.0, with photos, in the middle of a round | the old program first, then the new one on what the old one has left | photos, order, round, settings and time zone as before; or the new version goes back | `migration-from-1.2.0.txt`, `migration-from-1.3.0.txt` |
| **One flash image through everything**: installation, trial, photos, update, repair, going back; also with cuts at random places | the real library of the pages, the real firmware, a simulated loader of the chip | one life step by step, one that begins with 1.3.0, and 30 by chance (11 of them begin with 1.3.0) with 63 cuts in the middle of erasing or writing: every frame works afterwards. Damage done on purpose is noticed | `whole-life.txt` |
| **The device tests**: 30 of the 33 parts of `device.py`, the writes that are cut off, and the way of the owner's photos away and back | the same scripts as on the real frame, on the simulated board and the simulated chip. Of the three others `keep` and `page` have logs of their own (`page-update.txt`, `page-photos.txt`), and `drift` needs a real clock. A real frame gets two of the 33 parts now | all passed | `board-*.txt`, `interrupted-*.txt`, `owner-from-*.txt` |
| **The pages without a browser**: library, protocol, photos, texts, the two built files | simulated frames and a simulated chip with its loader; cuts at every write of every job | all 372 tests passed. Among them 7,349 cuts in the middle of a job, each followed by a second try, or by what the page recommends then, and that comes to its end; 370 moments from which on another frame is at the port, and it is never written to; 17,401 jobs on frames with start records of every kind, every second pair of them or every ninth (7,296 done, 10,105 refused without a single write), looked at in 1,886,133 moments at which the power could fail; and 80 random lives with bad luck. Whatever starts afterwards works. In the long form of these tests (`page-parts-long.txt`) it was every pair, 85,550 jobs and 7,561,989 moments | `page-parts.txt` |
| **Both pages in Chromium** | a person's clicks, with frames that answer late, wrongly or not at all | all 244 tests passed. Among them 360 random lives of the photo page, and on the installer page 57 cuts in the middle of a write, and 369 times the cable out, the battery empty, the computer asleep or the page closed at one of its screens (`FIX4_REPORT.md`, section 5) | `page-browser.txt` |
| **The photo page with the whole firmware** | both sides are the real ones, on the simulated board, while something is wrong with the frame | all passed | `page-photos.txt`, `page-photos-sides.txt`, `page-update.txt`, `page-trouble-1.txt` to `-3.txt` |
| **Both pages from a web server**, as GitHub Pages hands them out | the server and the browser count what is asked for | one file, and nothing else, also while somebody uses the page | `page-served.txt` |
| **Two clean builds** in other folders | compared with the program in the repository | the same bytes | `firmware-build.txt` |
| **Tools, documents, licences, privacy** | | all passed | `tools-*.txt`, `licences.txt`, `privacy.txt` |

## What was tested on the real frame
With version 1.4.0, on 2026-12-24 (the last picture change and the last comparison a few minutes after midnight, UTC), all of it on the one test frame. The head of each log names the program in the repository; what ran on the frame stands in the lines after it. In the last column the names of the logs `device-*.txt`. In the browser tests a small bridge stands in the place of the browser's own serial port.

| What | Result | Log |
|---|---|---|
| **The update that every owner does**: 1.3.0 → 1.4.0 through `install.html`, with the owner's 7 photos on the frame | the frame itself said 1.4.0, confirmed, from the other half, 21 s after the page was opened, 10 of them for writing. All 7 photos byte for byte, their order, titles, settings and time zone as before | `owner-save`, `migration-130-140`, `owner-kept` |
| **Release program** | no test command answers; 12 uploads read back byte for byte, lost answers repeated without a second copy, wrong or cut-off ones refused; photos, order and settings survive restarts; the six rotation times, "Daily" and time zones; the way into the loader, held by the frame itself | `release` |
| **Photo page** in Chromium (a bridge in the place of the browser's serial port) | three photos sent, read back pixel by pixel, sorted, deleted; no network request | `page` |
| **Rounds** (amendment 3) | no photo twice in a round, in order and mixed, by timer, button and page; one added in the middle joins, a deleted one never comes; a reset in the middle of a drawing brings the same photo again; a new order begins the round anew, also when mixed | `rounds-release`, `rounds` (bench) |
| **Deleted means erased** | before: the picture is in the flash 30 times by its mark, its title once. After: nowhere in the 12.7 MB | `erased`, `shortwakes` (bench) |
| **A page that goes away while the frame is in its loader** | with the limit set to 40 s for the test: held for 100 s it stays, left alone it starts by itself after 38 s, with everything as before | `left-alone` |
| **Memory that cannot be read or written for a moment** (bench) | says so, lists nothing, changes nothing, and comes back by itself; a photo that is due and cannot be read keeps its turn | `faults` |
| **Settings and list damaged** (bench) | one of three copies wrong or blank: the settings are right. Two: "unknown", never the usual values, until the owner restores them. Both copies of the list: "lost", never an older list, until "Delete all" | `damaged` |
| **A photo that can never be read again** (bench) | photos that nobody has seen in this round come first, and it keeps the round open. After them neither timer nor button brings another one instead: a page on the screen says so, once. Deleting it is the end of that | `notice` |
| **Restarts in the middle of things** (bench) | 12 while the list was written, 12 while the settings were saved: the old state or the new one, nothing else | `faults` |
| **Battery** (bench; the times stand in `REPORT.md`, "Battery") | asleep right after the drawing; wakes at the planned moment with a computer connected; clock kept | `battery` |
| **The computer goes away** (bench) | nothing to do: asleep after 0.09 s. Drawing: finished first. Panel had failed: one more try, then the timer | `faults` (gone) |
| **Neither timer nor button can be armed** (bench) | one restart, a light sleep that the chip's watchdog ends, then deep sleep; that watchdog wakes it every few seconds (in the release every minute) for 0.01 s; the planned change and a held button are noticed then | `resort` |
| **A waking period that would never end** (bench) | ended by the chip's watchdog, which the test had set to 30 s instead of 12 minutes, after 29.9 s; then asleep | `faults` (limit) |
| **Panel that hangs** (bench) | three drawings ended by the watch, one per waking period, then none by itself any more; a command draws again | `hangs` |
| **Crashes** (bench) | after four in a row safe mode, USB alive; a hanging program is restarted; back to normal by a command | `battery` (crash) |
| **One change of the picture**, the way every frame does it, with the owner's photos on it | the change that the frame had planned itself, only watched: it began when it was due, one drawing (18.5 s), another photo, number 2 of 7 of its round; all seven photos, their order, the settings and the time zone as before, and nothing written but the two changes of the list that belong to it | `rotation` |
| **An update through the photo page**, from the bench program to the release, with the owner's 7 photos on the frame | "Updated. The frame lists 7 photos, as before", after 12 s; nothing went over the network | `page-update` |
| **At the end** | the owner's 7 photos, their order, titles, settings and time zone are on the frame, compared byte for byte, the clock is set, and 1.4.0 runs. (The first comparison after the update through the photo page had failed at the time zone: that page had just set the one of its computer. The owner's was written again, and then it passed) | `owner-restore`, `owner-back` |

**Not on the real frame with this version.** The frame is a gift, and on the evening of that day its owner decided that no test that wears it runs on it any more. By then nearly all tests above had passed, and the ones below had not run yet (one of them for a few minutes). They ran on the frame with earlier builds of the same day, as far as that is said here,
and with the final version on the simulated board and the simulated chip only. That is less than the real frame would have shown, and nothing here claims more.

| What | Seen on the real frame | With the final version, simulated |
|---|---|---|
| Somebody presses again and again | with an earlier build of the same day: asleep after 618 s, 33 pictures (`rehearsal/20-endless.txt`). With the final version it ran for six and a half minutes, was stopped, and shows nothing (`stopped-runs/device-endless.txt`) | `board-endless` |
| The limit of 12 minutes in its full length | with the same earlier build: a waking period ended after 721 s, then asleep (`rehearsal/21-twelve.txt`) | `board-twelve` |
| Updates that are cut off | with another earlier build of that day (`6a9100e60`): to a program that crashes at once, twice, and six cuts; each time a complete program started, and three photos, order, settings and time zone were as before (`rehearsal/32-interrupted-updates.txt`) | `interrupted-updates`, `page-parts` |
| Going back, and a first installation, cut off | with that build, too: three cuts while going back, a program that crashes at once, and six cuts in a first installation; each time a complete program started, and the original was there byte for byte in the end (`rehearsal/33-interrupted-original.txt`) | `interrupted-original_0`, `interrupted-original_1`, `page-parts` |
| The installer page: back to the original software, and a first installation with a new copy | with an earlier build of that day (program `ae8bfeb11`; that program and the pages with it are in no commit): 4.4 minutes and 6.9 minutes. After going back the page itself had compared the whole memory with the copy, byte for byte; whether the original then starts was not looked at there, for the test held the restart back. After the first installation the two copies that the page had saved were compared with the original one, byte for byte. That installation began with the frame in its loader already: the page has never connected to a real frame on which the original software was running (`rehearsal/27-page-back.txt`, `rehearsal/28-page-first.txt`) | `page-browser`, `page-parts` |
| The first update after an installation, the one that writes over the original software and asks for the copy first | with an earlier build of that day (`rehearsal/03-page-update.txt`). In the run of the final version both halves already held Shoebox, so the page did not ask | `page-browser`, `page-parts` |
| The installer page: Shoebox once more on a frame that does not start any more, with the copy lost | never on a real frame | `page-browser`, `page-parts` |
| A full frame, 404 photos | only with 1.3.0: sent in 118 s, read back, shown, deleted (`../fix3/device-full.txt`) | `board-full` |
| How exact the clock is in deep sleep | only with earlier versions, 0.05 to 0.24 % (`../fix3/device-drift.txt`, `../fix1/device-drift-first-try-failed.txt`). How a sleep is measured and corrected (`clock_core.h`) has not changed since then. With 1.4.0 one sleep of 45 s: no difference that can be seen in whole seconds (`battery`) | - |

"Cut off" means a reset by the USB lines some milliseconds after a write was begun, or when the library reported a certain progress. It is not a measured phase of the flash chip, and not a loss of power.

**What the tests have cost the frame** (a running count: `docs/evidence/device-erases.md`): since the first day at most 1,507 erases of one and the same sector, in the list of photos; that is 1.5 % of the usual figure of 100,000. All other places: under 0.5 %. The panel has drawn about 1,170 times. From now on each version costs 145 erased sectors and three drawings.

## Hardware safety
- **What is proven to work?** One decision for every job, on both pages and on the command line: a program that has just said so itself over USB (this frame, this half, this build, confirmed, not in safe mode), or the original program, byte for byte as in the owner's checked copy. A record of the loader
  proves nothing. Without a proven program no program is written over, but for two jobs that a person has to ask for by saying twice that the frame does nothing: the **rescue**, which writes back the owner's copy, and the **repair** for someone who has lost it, which writes Shoebox once more into its own half, next to an original that is
  complete by its own checksum (nobody can compare it with the copy then). A third job takes a half-written note away, if nothing else of ours is on the frame.
- Every write goes through one function. It reads the address (MAC) of the chip again on the open connection, refuses everything outside the areas that the job has named or above 16 MiB, and checks the result with the chip's own checksum.
- The loader and the partition table are never written, by no job. Installing and updating write only: the receipt (once), the installer's note and the program in the half that is not running, our settings area (at the first installation), one start record, and, if there is a list of our photos from before, its 64 KB (an installation that is begun again, and the repair). Going back writes everything above the table.
- **Which copy?** The one that the note on the frame names, or one that names this frame itself. Only if neither says anything any more a person has to say that it is the right one.
- The first piece of a program is written last, so a half that was cut off can never start. The original program on the frame is replaced by the first update through these pages only, and only after the owner's copy has been checked once more. (A photo page of version 1.2 or 1.3 does not know that rule: see "Known limits".)
- Before the frame is taken into its loader it says that its panel is at rest, and holds still for 30 seconds from then on; and the panel's reset line is held while the loader waits. **With gaps in 1.4.0:** the page does not look again whether those 30 seconds are over before it resets the frame, and if that line could not be held it goes on (F3 and F2 of the fifth review). A frame that says nothing is restarted only after a person has said that its picture stands still. (One command for developers does it at once, whatever the frame does: `ppflash.mjs bootlog`.)
- Nothing here asks for a full chip erase. The library in the pages contains that function; no code calls it.
- The owner's backups are read-only. Their checksums were compared at the end of the last round (`fix3/backups.txt`) and at the end of this one (`backups.txt`).

## Battery (amendment 2)
**Wake-up sources: the button and the timer, nothing else.** USB power is not visible to the chip as far as probing on the test unit shows, so connecting is "plug in, press the button once". On battery the frame never waits for a cable; it listens only while the data line shows a computer or a hub.

**Every way to be awake on battery, with its limit.** The limit in the last line of the table holds for every waking period, whatever the program does: a watchdog in the chip, with a clock of its own, ends it.

Times are from the simulated board (`fw/test/board`), which runs the real `main.c`, `sleep.c`, `commands.c`, `store.c`, `settings.c` and `guard.c`. "Longest" is one waking period, "24 h" the sum of a day with that fault or that habit, all day long unless the row says something else. The simulated times contain the panel's, the flash's and all waiting times, but not the
processor's own calculating (about 0.1 s per picture) nor the start of the chip (0.03 s after deep sleep, 0.3 s after a reset). What is tested is a limit, not each number: every story of the simulated board fails as soon as any waking period on battery reaches 725 s, and most have a narrower limit of their own for the longest waking period or for the sum of a day. Often that one is still far above what the table shows. The numbers are what this version needs.

| Awake because of | It ends after at most | Enforced by (constant, file) | Longest | 24 h | Shown by |
|---|---|---|---|---|---|
| **anything at all** | 720 s after the start or the last real contact with a computer | RWDT, the chip's own watchdog: `AWAKE_END_MS` (awake_core.h), `sleep_watch` (sleep.c), the first statement of `app_main`. It runs on in light sleep, is off in deep sleep, and only a computer that talks moves it along | 720.3 s; 722.3 s in the random lives (`firmware-lives.txt`) | 8,643 s; more only in the case of row 13 | `paths`, `stands_still` |
| **somebody or something that never stops** | an allowance of 30 min, which grows by 1 min in 12: at most 2.5 h in any 24 h, as long as each waking period comes to its end by itself (else see row 13) | `ALLOW_MOST_MS`, `ALLOW_GROWS`, `ALLOW_NEED_MS` (awake_core.h) | 617.8 s | 8,278 s (a bad contact); 4,778 s (a press every 21 s for twelve hours) | `fidget`, `paths`, `bad_contact`, `dead_hub`, test_awake.c |
| **1. Wake sources** timer (picture due) | the end of the drawing | see 6 | 18.6 s | 446 s (24 pictures) | `paths`, `rotation` |
| button | the end of the drawing | see 5 and 6 | 19.3 s | 463 s (24 presses) | `paths` |
| release of a button that was held for long | at once | `WAKE_RELEASE` (main.c) | 0.0 s | 0 s | `unseen` |
| **2.** Alarm before its time; hourly look at a held button | at once, nothing is mounted | `early` (main.c), `LOOK_US` (sleep.c) | 0.0 s | 0 s | `paths`, `unseen` |
| Press with the allowance used up | at once: the light flashes, 5 s of rest | `too_much` (main.c), `REST_US` (sleep.c) | the chip runs for 6 to 9 % of the time | - | `chatter` |
| **3. Power-on, reset, brown-out** | as after a wake-up; a drawing that was cut off is not repeated in the same waking period | `look_back`, `P.enough` (main.c) | 0.4 s | 1 s (battery out 24 times) | `paths`, `crash` |
| Brown-out whenever the panel starts | later and later: 15 min, 1 h, 6 h, 1 day | `show_retry_s` (show_core.h) | 0.6 s; 0.9 s with a press | 2 s (9 starts) | `dip`, `paths` |
| Supply gone altogether whenever the panel starts | nothing counts that: about three short starts an hour, for as long as it lasts | `s_dip`, `epd_waits` (epd.c) | 0.5 s; 0.9 s with a press | 7 s (69 starts); 8 s with a press (71 starts) | `dip` |
| ... and the button cannot be armed | the same, with one restart more each time | the same | 0.6 s | 12 s (91 starts) | `uncounted` (its last part, first day) |
| ... and nobody knows the settings, so that nothing at all can count | two short starts an hour; three if the button cannot be armed | the same | 0.5 s | 7 s (48 starts); 8 s (70 starts). The same with brown-outs | `uncounted` |
| ... only one place of the settings is silent, and the button cannot be armed | three short starts an hour | the same | 0.4 s | 2 s (72 starts); with brown-outs under 1 s (24 starts) | `uncounted` |
| The panel after a failure of the supply | it stands by, while the chip sleeps. Within an hour one start sends it to sleep; a press or a picture does that at once. If the timer cannot be armed, only those | `s_dip`, `epd_waits` (epd.c), `LOOK_US` (sleep.c) | 0.1 s (that start) | one start | `put_in`, `no_hour` |
| **4. Version on trial** | confirmed after half a second | `TRIAL_MIN_MS` (guard_core.h) | 18.6 s | 447 s (with 24 pictures) | `trial`, `paths` |
| ... which cannot prove itself | 10 s, then back to the version before | `TRIAL_MAX_MS` (guard_core.h) | 10.3 s | 10 s | `trial`, `paths` |
| Unknown version (loader's record unreadable) | 10 s, restart; after the 4th time safe mode; a press gives it another 10 s | `TRIAL_MAX_MS`, `GUARD_LIMIT` (guard_core.h) | 10.3 s | 270 s (24 presses) | `paths` |
| **5. Presses** short, three quick ones, long | the end of the last drawing | see 6 | 20.6 s | 956 s (48 pictures) | `paths` |
| Press of 6 s: info page | the end of the drawing | see 6 | 24.6 s | 589 s (24 pages) | `paths` |
| Button held for a day | 10 s, then it does not count until it is released | `BTN_STUCK_MS` (power_core.h) | 9.9 s | 10 s | `paths` |
| Presses without an end | 240 s after the last press, 600 s after the start, plus the drawing that is running; then the allowance | `AWAKE_QUIET_MS`, `AWAKE_MOST_MS` (awake_core.h) | 615 s | 4,778 s (a press every 21 s for twelve hours) | `fidget`, `paths` |
| Bad contact of the button | the same | the same | 617.8 s | 8,106 to 8,260 s without a cable, up to 8,278 s (2.3 h) at a computer that is switched off | `paths`, `chatter`, `bad_contact`, `dead_hub` |
| **6. Drawing** | the panel's own end, 18 s; the driver waits 66 s at most, the watch restarts the chip after 76 s | `EPD_MAX_MS` (epd.h), `DISPLAY_MAX_MS` (display.h) | 18.6 s | - | all |
| **7. Failed drawing** panel stays busy | two tries, then 15 min, 1 h, then only the button | `SHOW_TRIES`, `SHOW_STUCK_MAX` (show_core.h), `come_back` (awake_core.h) | 91.6 s | 137 s | `hang`, `paths` |
| Drawing in the cold: 47 s instead of 18 | the panel's own end; else as in the row above | the same | 91.6 s (a second try) | 335 s; 1,132 s with a press every hour | `cold` |
| Panel driver hangs | 76 s, then 15 s for the way to sleep | `DISPLAY_MAX_MS`; `CONFIG_ESP_TASK_WDT_TIMEOUT_S` (sdkconfig.defaults) | 76.3 s | 245 s | `hang`, `paths` |
| Panel does not answer | two tries, then 15 min, 1 h, 6 h, 1 day | `SHOW_TRIES`, `show_retry_s` (show_core.h) | 12.0 s | 17 s | `dead`, `paths` |
| End of a drawing cannot be recorded | 12 s | `AWAKE_RECORD_MS` (awake_core.h) | 30.5 s; 37.9 s if the list cannot be read for two days | 411 s; up to 704 s in `unrecorded`, with the usual pictures of that day | `paths`, `unrecorded` |
| **8. Unreadable** photo, one of three | no waiting: one try per waking period, the rest goes to the timer | `PICK_LATER`, `P.enough` (main.c), `show_retry_s` | 18.6 s; 19.3 s with a press | 58 s; 76 s with four photos, 95 s if somebody presses as well | `waits`, `paths` |
| no photo readable | the same | the same | 18.6 s | 20 s | `paths` |
| list of photos | at once; a look after 15 min, then every hour | `READ_AGAIN_S` (awake_core.h) | 0.2 s | 5 s | `paths` |
| settings | at once; the change already planned is made, then a look every hour | `READ_AGAIN_S` | 18.6 s | 20 s | `unknown`, `paths` |
| one place of the settings takes nothing any more: the frame comes back for it | at once; a start after 15 min, then every hour, four in all, and none after that | `settings_waiting` (settings.c), `READ_AGAIN_S` (awake_core.h) | 19.3 s (the press) | 19 s (one press) | `paths`, `one_place` |
| **9. Erasing deleted photos** | 20 s per waking period, again after 15 min while there is progress | `SCRUB_MS` (main.c), `ERASE_AGAIN_S` (awake_core.h) | 20.4 s | 135 s (404 photos) | `erase`, `paths` |
| Going to sleep | 2 s if the panel does not answer; a press meanwhile counts as one | `go_to_sleep` (main.c), `epd_rest` (epd.c) | in the rows above | - | `dead`, `impatient` |
| **10. Battery low** (3.3 V) | no drawing below 3.35 V, again from 3.45 V | `BATT_CRITICAL_MV`, `BATT_RESUME_MV` (power_core.h) | 0.1 s; 1.4 s with a press | 1.6 s without a press, 33.9 s with 24, 66.2 s with 48 | `lowbatt` |
| Battery cannot be measured | five measurements of 0.5 s, then no drawing | `draw_wanted` (main.c), `input_battery_now` (input.c) | 1.9 s | 46 s (24 presses) | `paths` |
| **11. Cable** charger | as without a cable | `host_wait` (power_core.h) | 19.3 s | 446 s | `cables`, `paths` |
| Hub, or a computer that never talks | 4 s, then as without a cable | `HOST_WAIT_MS` (power_core.h) | 22.6 s with a picture, 23.1 s with a press | 542 s (24 pictures), 554 s (24 presses) | `cables`, `paths` |
| Computer goes, nothing to do | at once (3 s if the cable stays in) | `HOST_LOST_MS` (power_core.h) | 0.1 s | - | `unplugged`, `paths` |
| ... in the middle of a drawing | the end of the drawing | see 6 | 16.3 s | - | `paths` |
| ... with a change pending that had to wait (Q8) | one try, then sleep; the rest goes to the timer | `show_unplugged` (show_core.h) | under 25 s | - | `unplugged` |
| ... and the panel stays busy | 76 s and one more try | `DISPLAY_MAX_MS` | 74.1 s | - | `paths`, `unplugged` |
| **12. Shared rules against lingering** all reasons together, in every combination | 240 s, with presses 600 s, at once without a reason; ten days of presses: 30 min + 1/12 of the time + one drawing | `awake_why`, `awake_over`, `allow_after_waking` (awake_core.h) | - | - | test_awake.c |
| **13. Crash** at every start | 4 crashes: safe mode; 8 (at a hub 16): only the button, nothing else is touched | `GUARD_LIMIT`, `GUARD_DEAD`, `GUARD_DEAD_USB` (guard_core.h) | 1.3 s if it crashes at once; else until the crash, 91.6 s at most | 16 s; up to 69 s if it crashes later | `crash`, `paths` |
| Safe mode | at once without a computer; 4 s at a hub | `safe_mode` (main.c), `HOST_WAIT_MS` | 4.3 s | 5 s | `paths` |
| Main program hangs | 15 s, a restart (counts as a crash) | `CONFIG_ESP_TASK_WDT_TIMEOUT_S`, with panic (sdkconfig.defaults) | 15.6 s; 33.5 s with a picture | 377 s (24 presses); 818 s with a picture every hour | `paths`, `each_time` |
| ... and the task watchdog with it, or the program's clock stands still | 720 s, a restart | `AWAKE_END_MS`; the hanging time is taken from the allowance | 720.3 s | 8,643 s (24 presses). If it happens at each of 24 planned pictures: 17,296 s (4.8 h), at a hub 18,735 s, with a press every ten minutes 18,766 s (5.2 h). The start after it goes to sleep as it should, and that counts as health, so the frame does not give up. No fault like this is known | `paths`, `stands_still`, `each_time` |
| **14. Wake source cannot be armed** timer | sleeps with the button alone (one restart as a first try) | `arm` (sleep.c) | 18.6 s | 19 s | `timer`, `paths` |
| button | sleeps with the timer alone, a look every hour | `arm`, `LOOK_US` (sleep.c) | 18.7 s | 446 s (24 pictures) | `deaf`, `paths` |
| neither (Q8) | three light sleeps within 60 s, once; then deep sleep with the RWDT as alarm clock, a look of some milliseconds every minute | `last_resort`, `ALARM_MS` (sleep.c) | 60.5 s | 521 s (24 pictures) | `unarmed`, `paths` |
| neither, and light sleep refused | the same without light sleep | the same | 18.9 s; 37.7 s in `unarmed` | 461 s (24 pictures); 887 s in `unarmed`, with the loader's part | `unarmed`, `paths` |
| neither, and no picture due: only the looks | some milliseconds every minute | `ALARM_MS`, `sleep_was_last_resort` (sleep.c) | 0.3 s | 16 s (1,422 starts) | `each_minute` |
| ... at a hub without power, also with a panel that does not answer | the same: in such a start only a finger on the button makes it wait for a computer | `likely`, `sleep_was_last_resort` (main.c) | 0.3 s | 16 s (1,422 starts) | `each_minute` |
| **15. Before our program**: the chip's loader and ESP-IDF's start | the loader's own watchdog; 45 ms per start are taken from the allowance | `bootloader_config_wdt` (ESP-IDF); `ALLOW_START_MS` (awake_core.h) | not simulated; on the frame a start after deep sleep takes 33 ms by its own count | - | `boot_ms` in `device-battery.txt` |
| **16. The chip's own loader** (installing, updating, going back) | 12 min after the last word from the page: closed, cable out, or the computer asleep | the RWDT again, set by the page in every session, whatever program the frame has, and fed as long as the page holds it: `_leash` (web/src/flasher.js). **With gaps in 1.4.0:** the page switched it off for a moment to set it, and once more right before it started the frame, and went on if it could not be set. A cable that comes out just then leaves the frame in its loader until its battery is empty (found by the fifth review, in a simulation). Before that the installer asks with LOADER, so no drawing is running and the panel sleeps | 720.9 s on the frame, with a bench build and before the pages set and fed that watchdog themselves (`docs/evidence/measured/loader-left-alone.txt`, part 1) | - | as it is now: `device-left-alone.txt` on the frame, with a limit of 40 s; `interrupted-left_alone.txt` on the simulated chip, with 5 s; the pages' tests; `hold` (the part before it). All of them leave the frame alone while the watchdog is running, none in one of the gaps |

What the table does not say: (a) At a computer that talks there is no limit, the cable gives the power then. That one is there the program concludes from the signals on the data lines alone (`transport.c`); if they went on without a computer, nothing would end that waking period. (b) Row 16: a frame that somebody has put into its loader by hand (button held while the cable goes in), and that no page has spoken to there, stays there: nothing of ours runs in it that could end that. In 1.4.0 the same was so in the gaps of that row. Its consumption was not measured. (c) That the RWDT ends a deep sleep and a long light sleep was measured on the real frame (`docs/evidence/measured/watchdog-in-sleep.txt`); the story
`unarmed` also runs the case that it would not. The same measurement shows that this chip keeps its sleep memory over such a restart, and there the program writes down that it has tried light sleep already. A chip that lost it would try again every minute, and so be in light sleep nearly all day, for as long as neither timer nor button can be armed (story `unarmed`, "the clock and the memory": 85,859 of 86,400 s, never more than 60.5 s at a time; one of 240 further random lives: 9,051 s in a day, 8,798 of them light sleep). So the limit for one waking period, the time awake in a day, and light sleep are three different things, and 1.4.0 has no limit for the third. (d) Row 14 cannot be provoked on the real frame from outside: there it can only be shown with the bench program. Rows 15 and 16 happen at every installation. The program prints a shorter form of this table itself: story `paths` of `fw/test/board/test_promises.c`, 44 ways.

**Measured on the real frame** (the frame's own log; simulated battery starts with the cable in, because the test needs it; the code does not see the computer in them):

| Started by | Awake | of it light sleep | Processor running | Refreshes |
|---|---|---|---|---|
| timer, picture changes | 18.73 s | 17.89 s | 0.88 s | 1 |
| button, next picture | 19.32 s | 17.89 s | 1.46 s | 1 |
| reset, nothing to draw | 0.10 s | 0.00 s | 0.10 s | 0 |
| timer, battery too low to draw | 0.11 s | 0.00 s | 0.14 s | 0 |
| button, battery too low to draw | 1.27 s | 0.00 s | 1.30 s | 0 |
| button held for 2 s, previous picture | 20.69 s | 17.89 s | 2.83 s | 1 |

Evidence: `device-battery.txt` (bench). "Processor running" includes 0.03 s from the wake-up to our code.

**Not measured: every current.** What follows is an estimate from the measured times and these assumptions (`battery-estimate.txt`): deep sleep 39.18 µA, measured by the picpak-tesserae-client project on this board with its own firmware, not by us with ours; processor 25 mA and light sleep 0.4 mA,
typical values of the chip; panel while it refreshes 5, 10 or 20 mA, a guess; 400 mAh usable of about 500 mAh; self-discharge ignored, so long times are too optimistic. The times are from two programs: 17.89 s in light sleep and 0.88 s of processor time from the bench program, 17.90 s of drawing from the release program (nearly the same seconds as the light sleep, not to be added).
It is an estimate for normal use. It says nothing about a frame on which something is wrong, and it does not show that this one sleeps with 40 µA or less, or lasts as long as with its original software.

One change: 0.033 / 0.058 / 0.107 mAh at a panel current of 5 / 10 / 20 mA

| Rotation | mAh per day at 5 / 10 / 20 mA | Days at 5 / 10 / 20 mA |
|---|---|---|
| Off | 0.94 / 0.94 / 0.94 | 425 / 425 / 425 |
| Daily | 0.97 / 1.00 / 1.05 | 411 / 401 / 382 |
| 6 h | 1.07 / 1.17 / 1.37 | 373 / 341 / 292 |
| 4 h | 1.14 / 1.29 / 1.59 | 352 / 311 / 252 |
| 2 h | 1.34 / 1.63 / 2.23 | 300 / 245 / 179 |
| 1 h | 1.73 / 2.33 / 3.52 | 231 / 172 / 114 |

**Compared with the original software: not known, and not claimed.** We have not measured its consumption. `NEEDS_JT.md` describes the measurement that settles it.

**Wear.** A picture change writes the list twice, a change of the list once, each time both sectors of the next of 8 pairs. In a test 1600 picture changes, and nothing else, erased each of the 16 sectors 400 times. One change every hour for ten years would be 21,900 erasures of each sector, **without** uploads, deletions, new
orders and settings, which come on top, and with all pairs in use. The usual figure in the data sheets of such chips is 100,000. That is arithmetic, not a test of a real chip's life (`firmware-parts.txt`). What the test frame has had to bear is counted in `evidence/device-erases.md`.

## Clock (amendment 1)
The computer sets the clock at every connection. Asleep, the chip's slow oscillator keeps the time; the firmware measures it again after each wake-up and corrects clock and timer. On the real frame, with 1.4.0, one sleep of 45 s left no difference that can be seen in whole seconds (`device-battery.txt`). Longer ones were
measured with earlier versions only, with the same way of measuring and correcting: sleeps of 300 s were off by 0.05 and 0.06 % (`fix3/first-run/device-drift.txt`), 0.10 and 0.12 % (`fix3/device-drift.txt`), and once, with 1.1.0, by 0.24 % (`fix1/device-drift-first-try-failed.txt`). The 0.24 % is not explained. That is one to three and a half minutes a day if it went on like this; whole days, and cold or warm rooms, were not measured.

"Once a day" means once for each day of the calendar, also if the clock is set forwards or back by up to six hours. A button press does not move the plan.

## Privacy
No WiFi or Bluetooth code is linked: exactly the 30 libraries of a reviewed list are in the program (`fw/libraries.txt`, `fw/prebuilt/link-audit.json`), and the check refuses an incomplete program file, map or table. That is a statement about our program, not about the original software, which stays on the frame until the first
update, and not a measurement with an antenna. Both pages carry rules that forbid every connection, and the browser tests saw none. The photo page keeps some things in the browser: addresses and names of frames, and the checksum and time of uploads whose end nobody has heard. No pictures, no titles (`DEVELOPER.md`, "The pages").

**Deleted photos** are erased from the flash and read back as blank, not only taken off the list. That needs time: about 0.3 s for each while the frame is connected, or about 20 s in a waking period on battery (the program looks at the time between two sectors, so it can be a little more). Until it is done the page says so. The screen keeps its picture until the next drawing has ended.

USB has no password: whoever has the frame and a cable can read its photos. The saved copy of the original software contains the photos, the settings and, if it was set up, the WiFi password that were on the frame then. The installer says so before it saves it.

## Not tested
- The installer page and this version of the photo page in Chrome or Edge on **Windows**. The owner used the page of 1.2.0 there, without trouble. All browser tests ran in Chromium on Linux.
- Real button presses, and anything with the cable unplugged. The tests simulate the button inside the firmware. Whether "hold the button while plugging in" brings this chip into its loader is known from others only; it is the first thing that the installer asks a new owner to do, and it goes on in another way if that does not work.
- How real photos look on the screen, and which side is up for upright photos: nobody has reported that yet.
- The installer page with a real frame on which the original software is running: on the test frame both first installations by the page began with the frame in its loader already.
- Any frame other than the test unit, and any other version of the original software. The installer refuses a partition table it does not know, and says so before the first installation if the start program is not the one that we have tried.
- The tests of the second table above, on a real frame with this version.
- Sleep current, charge per picture change, a really empty battery, loss of power itself (the cuts on the real frame were hard resets with the battery connected), a panel that really hangs, real wear of the flash.
- What `README.md` says about the original software and its app. The copy of the test frame contains code for Bluetooth, Wi-Fi and HTTP; what that does was not tested.

## Known limits
Rounds
- If the power goes between the end of a drawing and its record, that photo is drawn once more in the same round. That is about a second, or up to a quarter of an hour if the photo memory did not take the record at first. After a crash or a reset it is not: the drawing is remembered.
- A photo that can never be read again stops the automatic change until somebody deletes it or sends it again. That is the price of never skipping one. The frame says so on its screen, once, and the photo page names it.
- "Previous" and "Show now" repeat a photo on purpose.

Photo memory
- If both copies of the newest list are damaged for good, the list is lost, and the photos have to be sent again: the frame cannot tell them from deleted ones. It says so and changes nothing by itself.
- A place of the photo memory that can neither be erased nor written over any more keeps what it holds. The page goes on saying that something is left, and that is true.
- If passing writing errors have put six of the eight sector pairs of the photo list out of use, and then a sector of one of the last two really wears out, the frame keeps its last picture, takes no change any more and usually cannot list its photos. "Delete all" makes it work again, and the photos have to be sent once more. In random lives with far more failures than a real chip has (4000 events, about 100 periods of failing writes each) that happened in 0 of 40 lives without a worn-out sector, and in 11 of 39 with two to four of them (from the notes of the day, no log has it).
- If the memory refuses three erasures in a row, the frame goes on with erasing only after its next start, although the page says "Leave it plugged in" meanwhile.
- With a very slow and worn memory "Delete all" can take longer than the program's own watchdog allows: one restart, and the page may get no answer. It is done all the same.

Settings
- If two of the three copies are damaged for good, the settings are gone. In 1.4.0 that does not need two damages at the same time: a place that only cannot be read for a while is erased and written again, up to six times at one start, and is no copy any more when something happens to another one later (F5 of the fifth review). The frame says so, does not guess, and plans nothing new by them; the owner chooses them again.
- If one of the three places stops working for good, nothing is lost, but the frame refuses new settings until it has slept and woken up four times, about three hours by its timer. Starts that are no waking up do not count for that: with those alone it refuses for ever, and each of them erases that place some more (F8). Then it takes that place for broken and goes on with the two others. If it stops in the very moment in which something is saved, it can be that nobody knows the settings for that time, and that the new ones are in force after it; the change that was planned before is still made.
- With one place broken there is a fraction of a second in each change by the owner in which only one copy is there. If the power fails right then, or the other places have a bad moment, too, the settings are gone, as above.
- If a place stops working in the middle of a saving, for good or for a moment, that saving may come to light later although it was said not to be done, and although the page has read the old settings from the frame after it. "Off" can become "every hour" like that, or the other way round (F1 of the fifth review, which calls it a blocker). That ends with the next saving.
- A new version keeps itself although it can erase none of the three places, if one of them was blank or missing before, and then it takes no settings (F4).
- If two of the three places take nothing any more, the owner cannot choose the settings again. The button and the photos on the frame still work, but no picture changes by the timer, and no new photo is taken. What is left is the button, or going back to the original software.
- If a place of the settings comes and goes, or keeps failing for about three hours and the power fails at just the wrong moment then, the settings can be lost: in 15 of 1,000,000 simulated lives with trouble at most of their starts (`searches/`). The photos stay. The frame says so, and the owner chooses the settings again.
- Two power failures, each in the very last moment of a saving, can leave two copies that read now one way and now the other. The frame then knows its settings at one start and not at the next, until something is saved (9 of about 850,000 such lives; the count is from notes, the logs that are kept do not have it).
- When a place has failed for good in the middle of a saving, the photo page offers "Reset the settings…", too, but says that waiting comes first, and that is right: after about three hours the settings that were chosen last come back by themselves. After a reset new ones are refused until these three hours are over.

Updates and installation
- After the first update of Shoebox the original software is no longer on the frame; the owner's copy is then the only way back. The installer asks for a second place for that file. Whether there really is a second one, somewhere else, no program can see.
- **The installer page of 1.4.0 asks the browser to remove the file that it has just saved** if that file cannot be opened, read or compared at once, although it may be complete, or be one that was there before and was chosen in the dialog (F6 of the fifth review). It installs nothing then. The copy has to be saved once more, under a new name.
- **An old photo page.** The `picpak.html` of 1.2 and of 1.3 does not notice that a frame has a newer version, and offers its own as an update. Whoever clicks on that writes over the other half, also if it still holds the original software, and is not asked for the copy. 1.3 then gives itself up after ten seconds, and nothing else has changed; 1.2 stays, with the usual settings, and photos that were deleted and not erased yet are there again (`RESTORE.md`, "An older version of our software"). The guides say that old pages are to be deleted.
- **A repair without the copy** goes by a person's word. Who says twice that the frame does nothing, although Shoebox on it works and only did not answer, loses the photos on it. And if the memory of the frame says nothing for more than three seconds just while the page looks which half works, it is the same. A repair that is cut off, and taken up again after the page was closed, may find the original software running; then the page asks for the copy.
- An update that is cut off can also start the new version: the last write may have been complete.
- If a place where our settings lie takes nothing any more and still shows what it held, going back ends with the message that it could not be written, each time, although the original software is complete and starts.
- Going back with an *older* copy, not the one that the frame names: the start program, the partition table, the original program and its settings in that file have checksums, its pictures have none. If the file is damaged there, nobody notices it before.
- **Power lost in the first seconds of a new version**: the frame's own loader and the new version each rewrite its start record once. A power failure in just these hundredths of a second can leave a record that makes no sense. The new version then still proves itself or goes back by itself. Only one that crashes in its
  very first moments would start again and again (`RESTORE.md`). With a charged battery, pulling the cable is no power failure.
- Whether the original program works is known from the time before the installation only: it ran, and the copy was made from it.
- Going back from 1.4 to an older version of Shoebox is not offered. Versions 1.0 and 1.1 are not taken over; such a frame goes back to the original software first.

Power and clock
- A frame that a page has left in its loader (closed, cable out, computer asleep) starts by itself after 12 minutes: the page sets the chip's own watchdog for that. **Not always with the pages of 1.4.0:** if the cable comes out in the moment in which the page sets that watchdog, or right before it starts the frame, or if it could not be set, nothing ends that stay (F2 of the fifth review).
  If the frame was put there by hand and no page has spoken to it, nothing ends it either. Then it stays there, awake, and its button does nothing, until a page finds it and lets it start, or its battery is empty.
- A start is counted from about 8 ms after our program has begun if it ends in a crash or a brown-out. If the supply is gone altogether nothing is counted: starts that die within about 50 ms, or within about 0.15 s when a picture is due, are repeated as long as that lasts, for example with a battery that is almost empty. (These times were read off the simulated board while the rule was made; no log has them.)
- After a power failure the panel stays in its standby for up to an hour if nothing is drawn meanwhile; then the frame wakes up once and sends it to sleep. It does not do that at once, because the panel may be what has broken the supply down.
- If the program of 1.4.0 crashes in the first twentieth of a second after it has woken up from more than half an hour of sleep, the whole sleep before that counts as time awake. For up to two and a half hours the button may then only make the light flash. After one such crash changes by the timer go on (one that was due just then comes 15 minutes late), and a computer can connect.
  **After several in a row they do not:** in its safe state the frame sets no timer any more, and no picture comes by itself until somebody has pressed the button at a moment at which it counts (F7 of the fifth review; none in twelve hours in its simulation). No such crash is known; a simulation that provokes crashes has found it.
- With a button contact that is broken and closes several times a second, and a cable to a computer that is switched off, no picture changes by itself until one of the two is gone.
- If the program hung at every planned picture, and the watchdog that ESP-IDF has for that hung with it, the frame would try it again at each picture: with one an hour it would be awake for up to 5.2 hours a day, twelve minutes at a time, for as long as that lasted (story `each_time`). No fault like that is known.
- The clock is lost when the battery is empty. Until the next connection "Daily" then means every 24 hours.
- The clock is late after a page was closed in the middle of a job: the frame then starts by itself 12 minutes after the last word from the page (or not at all, see above), and cannot know how long the page had worked before. "Daily" comes later by that time, until a page connects; every connection sets the clock.
- "Plug in, press the button once": if the frame happens to wake for a planned change between the two, it is connected already, and the press also brings the next photo.
- When the computer goes to sleep, so does the frame. On a phone charger it charges and sleeps.
- The case hides about 10 pixels at each edge, measured on one photo of one frame. The preview shows this.

## Repository
Commits were made as `avery <avery@local>`. `backups/`, `ref/`, `owner-photos*/`, `test-frame.local` and the reviewers' folders are not tracked. What a stranger gets is made by `tools/public_copy.sh` (`RELEASE.md`): it leaves out the reports of the rounds, the notes to the owner and old evidence, and `tools/privacy_check.py` looks
for addresses, names, photos and copies of frames in what is left (`privacy.txt`). It does not look at six documents of the owner, the briefs and `NEEDS_JT.md`, which have the address of the test frame and stay out of a public copy. The two photos of a room that were in the repository until round 3 are not in it any more, but they are in its history, and in what was pushed to GitHub, the last time on 2026-12-24 at 19:02 UTC up to `863ecca` (not by the agents of this round). What to do about that is the owner's decision: `NEEDS_JT.md`.
