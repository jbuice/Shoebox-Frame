# Report

State of 2026-12-25 (UTC), after fix round 5. Firmware 1.5.0. Which program and which pages these are, by build and checksum, stands at the beginning of `evidence/fix5/MANIFEST.md`, and in the head of every log there.
What became of each finding of the fifth review: `FIX5_REPORT.md`; of the earlier ones: `FIX4_REPORT.md` (with dated notes about what the fifth review has shown to be otherwise), `FIX3_REPORT.md`, `FIX2_REPORT.md`, `FIX1_REPORT.md`. The rules that the software has to keep, and why it keeps them: `DESIGN.md`.

> **What has run where.** Two kinds of evidence, never mixed: the **real frame** (the test unit named in `test-frame.local`, the only one that has ever been opened) and **this computer** (the whole firmware on a simulated board, its parts on simulated memory, the pages in a browser with
> simulated frames and a simulated loader). A simulation knows the order of things and their limits, not voltages, currents, ink or real times. It does not show an interrupt that comes in the middle of something either, nor how a flash chip or a panel ages, nor what a cell does that a power cut has left half written, nor the serial driver of Windows.
> The random lives have far more trouble in two weeks than a frame has in years. That none of so many fails, or that one does, says nothing about how often it happens to a real one.

**How to read the evidence.** A log that is named without a folder is in `evidence/fix5/`. `MANIFEST.md` there names for every log the commit, the program and the pages with their hashes, the command, what it ran on and how it ended; `tools/evidence.py check` compares the folder with it, every number of the first table below with the logs that its row names, and every time in the table of the battery with the stories that its row names.
`device-*.txt` come from the real frame, everything else from this computer. (bench) = the same source built with fault injection, which is never part of a page or a release. What the real frame has shown with 1.4.0 is in `evidence/fix4/`, and it is always said when that is meant.

## In short
The fifth review found 1.4.0 not fit to be given away. A saving of the settings that had been answered with "not saved" could come into force later. A place of the settings that could only not be read for a while was erased all the same, one that was broken for good was erased again at each start, and as long as one of the three was in trouble the frame refused new
settings. A new version could keep itself although it was not able to erase any of the three. After a crash right after waking up, the hours of sleep before it counted as time awake, and after a row of such crashes no picture came by itself any more. The installer switched the last watchdog in the frame's loader off for a moment, twice; it did not look whether the time was over for which the frame
holds still; and it asked the browser to remove the owner's copy if that could not be read back at once.

Version 1.5.0 does not answer these cases with exceptions, but with rules from which they cannot follow (`DESIGN.md`). **The settings are a log now**, in the same three places: a change is first prepared on two of them, read back, and only then sealed; nothing is told before every later start would find the same; and one place in trouble keeps nobody from saving. **Whether the frame sleeps or is awake is written down**, as the last
thing before a sleep and the first thing of each start, and after a row of crashes it tries again by itself, later and later. **In the loader the watchdog is never switched off.** **The page deletes, empties and replaces no file of the owner.**

There are two pages. **`picpak.html`** is for the family: photos, settings, and updates of Shoebox itself. It contains no way to install on a frame with its original software, to go back to it, or to erase the copy of it that is on the frame. **`install.html`** is for everybody who owns such a frame: save the
original software, install, update, go back, one step per screen (`INSTALL.md`).

**Open before frames are given away or the project is made public** (`NEEDS_JT.md`): the real button, also without the cable; real photos on the screen in both directions; the installer page in Chrome on Windows with a real frame; the current, and with it how long a battery lasts, compared with the original software; and the reviewer's verdict.

## What was tested without a frame
| What | How | Result | Evidence |
|---|---|---|---|
| **The parts of the firmware**: photo list, rounds, settings, waking time, drawing, clock, protocol | compiled for this computer with checks for bad memory accesses and undefined behaviour; a flash in memory that lies, refuses, wears out, and loses its power at every single access | all of them passed. Among them {{135,263}} power cuts in the photo list | `firmware-parts.txt`, `firmware-store.txt` |
| **The settings, with one place in trouble**, or two, or all three | the real code. Trouble of 35 kinds comes at each single access of a saving, moves to another place or not, and goes again or not; the power fails; after it an owner saves once more | with one place in trouble every saving was confirmed at once, {{22,176}} for each of the three places, and nothing was ever told that a later start did not find. With two or three nothing wrong was told either, but nobody knows the settings then as long as it lasts, and up to {{8}} starts longer | `firmware-trouble.txt` |
| ... **that place broken for good** | {{105}} frames for each place, each with 300 changes and a restart after each | all changes were saved at once. The place is erased {{9}} times at most, or {{294}} times if the supply fails after each change | `firmware-trouble.txt` |
| ... **the rules alone**, without our program | a drawing of a flash memory; one rule after the other is left out as well | in {{320,000}} lives nothing wrong was told, and every one of the {{15}} rules that were left out was missed | `firmware-model.txt` |
| **The whole firmware on the simulated board**: each promise of `DESIGN.md`, and each kind of trouble, as a story of its own | the real program; chip, flash, panel, battery, button and computer are simulated | all stories passed | `firmware-parts.txt` |
| **Random lives** of it, with troubles of every kind | the simulated panel compares each picture bit by bit with the photo that was sent | {{240}} lives of two weeks each, and {{240}} more in which the trouble begins in the first minutes: every promise kept. {{52,043}} starts, {{4,753}} crashes, {{22,557}} pictures; no waking period on battery longer than {{722.3}} s. That is about these lives, not about all. The six in which 1.4.0 broke a promise (600, 666, 1038, 1311, 1334 and 20229) run with them, and end well | `firmware-lives.txt`, `firmware-lives-early.txt` |
| **The observer**: random lives, judged only by what an owner can see | see `FIX4_REPORT.md`, section 5 | {{400}} lives, {{160}} of them begun with 1.2.0, 1.3.0 or 1.4.0: no promise broken | `observer.txt` |
| **Do these tests notice anything?** | the test for each finding on the version that had it; and mistakes that were put into the program on purpose | every finding of this review is shown on 1.4.0, for its own reason, and is gone in this version (`old-code-…5.txt`). The others show the findings of the earlier rounds on the versions of that time. All {{42}} mistakes in the photo list and all {{41}} in the rest are noticed | `old-code-*.txt`, `tools-judge*.txt` |
| **The reviewers' own programs** | of the fourth and of the fifth review, each on the version that was reviewed and on this one | those that show something there show nothing here. What had to be changed in a copy so that it still runs is said in the log, line by line, with the reason | `reviewer-probes-4.txt`, `reviewer-probes-4-pages.txt`, `reviewer-probes-5.txt` |
| **Updates** from 1.2.0, 1.3.0 and 1.4.0, with photos, in the middle of a round | the old program first, then the new one on what the old one has left | photos, order, round, settings and time zone as before; or the new version goes back | `migration-from-1.2.0.txt`, `migration-from-1.3.0.txt`, `migration-from-1.4.0.txt` |
| ... **from 1.4.0 and back again**, with every kind of trouble and power cuts | the program of 1.4.0 and the present one take turns on one simulated board | {{60}} ways: nothing is lost. Once the present version is confirmed, 1.4.0 does not know the settings any more; put on such a frame, it goes back after ten seconds, draws nothing and changes nothing, and the present one goes on as before | `firmware-versions.txt` |
| **One flash image through everything**: installation, trial, photos, update, repair, going back; also with cuts at random places | the real library of the pages, the real firmware, a simulated loader of the chip | one life step by step, two that begin with 1.3.0 and 1.4.0, and {{30}} by chance: every frame works afterwards. Damage done on purpose is noticed | `whole-life.txt`, `whole-life-more.txt` |
| **The device tests**: the parts of `device.py`, the writes that are cut off, and the way of the owner's photos away and back | the same scripts as for a real frame, on the simulated board and the simulated chip. Of the {{33}} parts `keep` and `page` have logs of their own (`page-update.txt`, `page-photos.txt`), and `drift` needs a real clock | all passed. **A real frame gets only three of these parts now**: `page`, `rotation`, `unplugged` | `board-*.txt`, `interrupted-*.txt`, `owner-from-*.txt` |
| **The pages without a browser**: library, protocol, photos, texts, the two built files | simulated frames and a simulated chip with its loader; cuts at every write of every job | all tests passed | `page-parts-1.txt` to `page-parts-3.txt` |
| **Both pages in Chromium** | a person's clicks, with frames that answer late, wrongly or not at all | all tests passed | `page-browser-1.txt` to `page-browser-9.txt` |
| **The photo page with the whole firmware** | both sides are the real ones, on the simulated board, while something is wrong with the frame | all passed | `page-photos.txt`, `page-photos-sides.txt`, `page-update.txt`, `page-trouble-1.txt` to `page-trouble-3.txt` |
| **Both pages from a web server**, as GitHub Pages hands them out | the server and the browser count what is asked for | one file, and nothing else, also while somebody uses the page | `page-served.txt` |
| **Two clean builds** in other folders | compared with the program in the repository | the same bytes | `firmware-build.txt` |
| **Tools, documents, licences, privacy** | also without what this computer happens to have: pyserial, ESP-IDF, a temporary folder outside of every git repository | all passed; what cannot be tested without these says NOT RUN | `tools-*.txt`, `licences.txt`, `privacy.txt` |

## What was tested on the real frame
**Version 1.5.0: one short check**, as the owner has decided for every version, because the frame is a gift: `tests/frame_back.sh`. The logs are `evidence/fix5/device-*.txt`.

| What | Result | Log |
|---|---|---|
| The update that every owner does, 1.4.0 → 1.5.0 through the page, with the owner's photos on the frame | {{result}} | {{logs}} |
| A few photos sent, read back, shown and deleted | {{result}} | {{logs}} |
| One change of the picture by the timer | {{result}} | {{logs}} |
| One sleep without the cable, and one press (needs a person at the frame) | {{result, or NOT RUN}} | `unplugged` |
| At the end the owner's photos, their order, titles, settings and time zone, compared byte for byte | {{result}} | {{logs}} |

The update can be tried once on a frame: 1.4.0 does not stay on one that has had 1.5 (`RESTORE.md`, "An older version of our software"). To repeat it the original software has to come back first, and that writes the whole memory.
No fault was provoked on it, and no log of 1.5.0 says how a real frame behaves when something goes wrong. That was tested on the simulated board and the simulated chip only.

**Version 1.4.0, on 2026-12-24** (the last picture change and the last comparison a few minutes after midnight, UTC), on the same frame; the names in the last column are those of the logs `evidence/fix4/device-*.txt`. It is kept here because most of the program is still the one that ran there. **Four parts are not:** how the settings are stored; what is written down at waking up and after crashes; the way into the loader and out of it;
and the installer page. What the table says about these four was seen with the older code. In the browser tests a small bridge stood in the place of the browser's own serial port.

| What | Result | Log |
|---|---|---|
| **The update** 1.3.0 → 1.4.0 through `install.html`, with the owner's 7 photos on the frame | the frame itself said 1.4.0, confirmed, from the other half, 21 s after the page was opened, 10 of them for writing. All 7 photos byte for byte, their order, titles, settings and time zone as before | `owner-save`, `migration-130-140`, `owner-kept` |
| **Release program** | no test command answers; 12 uploads read back byte for byte, lost answers repeated without a second copy, wrong or cut-off ones refused; photos, order and settings survive restarts; the six rotation times, "Daily" and time zones; the way into the loader, held by the frame itself (the page did that part as 1.4.0 does) | `release` |
| **Photo page** in Chromium (a bridge in the place of the browser's serial port) | three photos sent, read back pixel by pixel, sorted, deleted; no network request | `page` |
| **Rounds** (amendment 3) | no photo twice in a round, in order and mixed, by timer, button and page; one added in the middle joins, a deleted one never comes; a reset in the middle of a drawing brings the same photo again; a new order begins the round anew, also when mixed | `rounds-release`, `rounds` (bench) |
| **Deleted means erased** | before: the picture is in the flash 30 times by its mark, its title once. After: nowhere in the 12.7 MB | `erased`, `shortwakes` (bench) |
| **A page that goes away while the frame is in its loader** | with the limit set to 40 s for the test: held for 100 s it stays, left alone it starts by itself after 38 s, with everything as before | `left-alone` |
| **Memory that cannot be read or written for a moment** (bench) | says so, lists nothing, changes nothing, and comes back by itself; a photo that is due and cannot be read keeps its turn | `faults` |
| **Settings and list damaged** (bench; the settings in the format of 1.4.0) | one of three copies wrong or blank: the settings are right. Two: "unknown", never the usual values, until the owner restores them. Both copies of the list: "lost", never an older list, until "Delete all" | `damaged` |
| **A photo that can never be read again** (bench) | photos that nobody has seen in this round come first, and it keeps the round open. After them neither timer nor button brings another one instead: a page on the screen says so, once. Deleting it is the end of that | `notice` |
| **Restarts in the middle of things** (bench) | 12 while the list was written, 12 while the settings were saved (as 1.4.0 did it): the old state or the new one, nothing else | `faults` |
| **Battery** (bench; the times stand below, "Battery") | asleep right after the drawing; wakes at the planned moment with a computer connected; clock kept | `battery` |
| **The computer goes away** (bench) | nothing to do: asleep after 0.09 s. Drawing: finished first. Panel had failed: one more try, then the timer | `faults` (gone) |
| **Neither timer nor button can be armed** (bench) | one restart, a light sleep that the chip's watchdog ends, then deep sleep; that watchdog wakes it every few seconds (in the release every minute) for 0.01 s; the planned change and a held button are noticed then | `resort` |
| **A waking period that would never end** (bench) | ended by the chip's watchdog, which the test had set to 30 s instead of 12 minutes, after 29.9 s; then asleep | `faults` (limit) |
| **Panel that hangs** (bench) | three drawings ended by the watch, one per waking period, then none by itself any more; a command draws again | `hangs` |
| **Crashes** (bench) | after four in a row safe mode, USB alive; a hanging program is restarted; back to normal by a command | `battery` (crash) |
| **One change of the picture**, the way every frame does it, with the owner's photos on it | the change that the frame had planned itself, only watched: it began when it was due, one drawing (18.5 s), another photo, number 2 of 7 of its round; all seven photos, their order, the settings and the time zone as before, and nothing written but the two changes of the list that belong to it | `rotation` |
| **An update through the photo page**, from the bench program to the release, with the owner's 7 photos on the frame | "Updated. The frame lists 7 photos, as before", after 12 s; nothing went over the network | `page-update` |
| **At the end** | the owner's 7 photos, their order, titles, settings and time zone are on the frame, compared byte for byte, the clock is set, and 1.4.0 ran. (The first comparison after the update through the photo page had failed at the time zone: that page had just set the one of its computer. The owner's was written again, and then it passed) | `owner-restore`, `owner-back` |

**Not on the real frame with 1.4.0, and not with 1.5.0 either.** On the evening of that day the owner decided that no test that wears the frame runs on it any more. The tests below had not run with the final 1.4.0 by then (one of them for a few minutes). They ran on the frame with earlier builds of the same day, as far as that is said here,
and since then on the simulated board and the simulated chip only. That is less than the real frame would show, and nothing here claims more.

| What | Seen on the real frame | With this version, simulated |
|---|---|---|
| Somebody presses again and again | with an earlier build of the same day: asleep after 618 s, 33 pictures (`rehearsal/20-endless.txt`). With the final version it ran for six and a half minutes, was stopped, and shows nothing (`stopped-runs/device-endless.txt`) | `board-endless` |
| The limit of 12 minutes in its full length | with the same earlier build: a waking period ended after 721 s, then asleep (`rehearsal/21-twelve.txt`) | `board-twelve` |
| Updates that are cut off | with another earlier build of that day (`6a9100e60`): to a program that crashes at once, twice, and six cuts; each time a complete program started, and three photos, order, settings and time zone were as before (`rehearsal/32-interrupted-updates.txt`) | `interrupted-updates`, `page-parts` |
| Going back, and a first installation, cut off | with that build, too: three cuts while going back, a program that crashes at once, and six cuts in a first installation; each time a complete program started, and the original was there byte for byte in the end (`rehearsal/33-interrupted-original.txt`) | `interrupted-original_0`, `interrupted-original_1`, `page-parts` |
| The installer page: back to the original software, and a first installation with a new copy | with an earlier build of that day (program `ae8bfeb11`; that program and the pages with it are in no commit): 4.4 minutes and 6.9 minutes. After going back the page itself had compared the whole memory with the copy, byte for byte; whether the original then starts was not looked at there, for the test held the restart back. After the first installation the two copies that the page had saved were compared with the original one, byte for byte. That installation began with the frame in its loader already: the page has never connected to a real frame on which the original software was running (`rehearsal/27-page-back.txt`, `rehearsal/28-page-first.txt`) | `page-browser`, `page-parts` |
| The first update after an installation, the one that writes over the original software and asks for the copy first | with an earlier build of that day (`rehearsal/03-page-update.txt`). In the run of the final version both halves already held Shoebox, so the page did not ask | `page-browser`, `page-parts` |
| The installer page: Shoebox once more on a frame that does not start any more, with the copy lost | never on a real frame | `page-browser`, `page-parts` |
| A full frame, 404 photos | only with 1.3.0: sent in 118 s, read back, shown, deleted (`../fix3/device-full.txt`) | `board-full` |
| How exact the clock is in deep sleep | only with earlier versions, 0.05 to 0.24 % (`../fix3/device-drift.txt`, `../fix1/device-drift-first-try-failed.txt`). The arithmetic for it (`clock_core.h`) has not changed since then; where it takes its times from has, with 1.5.0 (`settle` in `sleep.c`). With 1.4.0 one sleep of 45 s: no difference that can be seen in whole seconds (`battery`) | - |

"Cut off" means a reset by the USB lines some milliseconds after a write was begun, or when the library reported a certain progress. It is not a measured phase of the flash chip, and not a loss of power.

**What the tests have cost the frame** (a running count: `docs/evidence/device-erases.md`): since the first day at most 1,507 erases of one and the same sector, in the list of photos; that is 1.5 % of the usual figure of 100,000. All other places: under 0.5 %. The panel has drawn about 1,170 times. From now on each version costs 145 erased sectors and three drawings.

## Hardware safety
- **What is proven to work?** One decision for every job, on both pages and on the command line: a program that has just said so itself over USB (this frame, this half, this build, confirmed, not in safe mode), or the original program, byte for byte as in the owner's checked copy. A record of the loader
  proves nothing. Without a proven program no program is written over, but for two jobs that a person has to ask for, after saying twice that the frame does nothing: the **rescue**, which writes back the owner's copy, and the **repair** for someone who has lost it, which writes Shoebox once more into its own half, next to an original that is
  complete by its own checksum (nobody can compare it with the copy then). Before the repair the page says what will be lost by it, starts the frame once more and asks it who it is. A third job takes a half-written note away, if nothing else of ours is on the frame.
- Every write goes through one function. It reads the address (MAC) of the chip again on the open connection, refuses everything outside the areas that the job has named or above 16 MiB, and checks the result with the chip's own checksum.
- The loader and the partition table are never written, by no job. Installing and updating write only: the receipt (once), the installer's note and the program in the half that is not running, our settings area (at the first installation), one start record, and, if there is a list of our photos from before, its 64 KB (an installation that is begun again, and the repair). Going back writes everything above the table.
- **Which copy?** The one that the note on the frame names, or one that names this frame itself. Only if neither says anything any more a person has to say that it is the right one.
- The first piece of a program is written last, so a half that was cut off can never start. The original program on the frame is replaced by the first update through these pages only, and only after the owner's copy has been checked once more. (A photo page of version 1.2 or 1.3 does not know that rule: see "Known limits".)
- Before the frame is taken into its loader it says that its panel is at rest, and holds still for 30 seconds from then on. Right before every reset, also a repeated one, the page looks whether 5 of them are left, and whether the frame has answered in the last 2.5 seconds (it lets go when it hears nothing for 3); if not, the page touches no line, and asks the frame anew. (Versions before 1.4 cannot hold still. There the page asks twice whether anything is going on, and that is good for 4 seconds.)
  A frame that says nothing is restarted only after a person has said that its picture stands still. (One command for developers does it at once, whatever the frame does: `ppflash.mjs bootlog`.) In the loader the page holds the reset line of the panel and reads back whether it does. If it cannot, it writes nothing.
- **A frame in its loader has a watchdog.** The first thing that the page does there is to set the chip's last watchdog to 12 minutes, and to read that back; if it cannot, it writes nothing. From then on it is never off: on the way out it gets 5 seconds, and then the page starts the frame. What is left without one: the original software and our 1.2 and 1.3 have none running when they are reset, so a cable that comes out in the
  first tenths of a second after that finds none (up to half a second, or 1.3 s if the page is in a tab in the background; `DESIGN.md`, section 7).
- **No file of the owner is deleted, emptied or replaced by the page.** It writes only into a new, empty one. If somebody agrees in the browser's own window to replace a file, the browser empties that one before the page hears of it; the page says so before.
- Nothing here asks for a full chip erase. The library in the pages contains that function; no code calls it.
- The owner's backups are read-only, and no script writes there. Their checksums were compared the last time at the end of round 4 (`evidence/fix4/backups.txt`).

## Battery (amendment 2)
**Wake-up sources: the button and the timer, nothing else.** USB power is not visible to the chip as far as probing on the test unit shows, so connecting is "plug in, press the button once". On battery the frame never waits for a cable; it listens only while the data line shows a computer or a hub.

**Every way to be awake on battery, with its limit.** The limit in the last line of the table holds for every waking period, whatever the program does: a watchdog in the chip, with a clock of its own, ends it.

Times are from the simulated board (`fw/test/board`), which runs the real `main.c`, `sleep.c`, `commands.c`, `store.c`, `settings.c` and `guard.c`. "Longest" is one waking period, "24 h" the sum of a day with that fault or that habit, all day long unless the row says something else. The simulated times contain the panel's, the flash's and all waiting times, but not the
processor's own calculating (about 0.1 s per picture) nor the start of the chip (0.03 s after deep sleep, 0.3 s after a reset). What is tested is a limit, not each number: every story of the simulated board fails as soon as any waking period on battery reaches 725 s, and most have a narrower limit of their own for the longest waking period or for the sum of a day. Often that one is still far above what the table shows. The numbers are what this version needs. "Awake" contains light sleep; the program judges the two on their own for a day, because light sleep costs about as much as deep sleep.

| Awake because of | It ends after at most | Enforced by (constant, file) | Longest | 24 h | Shown by |
|---|---|---|---|---|---|
| **anything at all** | 720 s after the start or the last real contact with a computer | RWDT, the chip's own watchdog: `AWAKE_END_MS` (awake_core.h), `sleep_watch` (sleep.c), the first statement of `app_main`. It runs on in light sleep, is off in deep sleep, and only a computer that talks moves it along | 720.3 s; {{722.3}} s in the random lives (`firmware-lives.txt`) | 8,643 s; more only in the case of row 13 | `paths`, `stands_still` |
| **somebody or something that never stops** | an allowance of 30 min, which grows by 1 min in 12: at most 2.5 h in any 24 h, as long as each waking period comes to its end by itself (else see row 13) | `ALLOW_MOST_MS`, `ALLOW_GROWS`, `ALLOW_NEED_MS` (awake_core.h) | 617.8 s | 8,278 s (a bad contact); 4,803 s (a press every 21 s for twelve hours) | `fidget`, `paths`, `bad_contact`, `dead_hub`, test_awake.c |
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
| Unknown version (loader's record unreadable) | 10 s, restart; after the 4th time safe mode; a press gives it another 10 s | `TRIAL_MAX_MS`, `GUARD_LIMIT` (guard_core.h) | 10.3 s | 301 s (24 presses) | `paths` |
| **5. Presses** short, three quick ones, long | the end of the last drawing | see 6 | 20.6 s | 956 s (48 pictures) | `paths` |
| Press of 6 s: info page | the end of the drawing | see 6 | 24.6 s | 589 s (24 pages) | `paths` |
| Button held for a day | 10 s, then it does not count until it is released | `BTN_STUCK_MS` (power_core.h) | 9.9 s | 10 s | `paths` |
| Presses without an end | 240 s after the last press, 600 s after the start, plus the drawing that is running; then the allowance | `AWAKE_QUIET_MS`, `AWAKE_MOST_MS` (awake_core.h) | 615 s | 4,803 s (a press every 21 s for twelve hours) | `fidget`, `paths` |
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
| one or two places of the settings in trouble | nothing: it is looked at again with each start that happens anyway, and no start is made for it | `three_core.c` | in the rows above | - | `paths` |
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
| **13. Crash** at every start | 4 crashes: safe mode; 8 (at a hub 16): at rest, nothing else is touched. In both the timer brings one normal start after 15 min, then 1 h, 6 h, and then once a day; a press brings one at once | `GUARD_LIMIT`, `GUARD_DEAD`, `GUARD_DEAD_USB` (guard_core.h); `row_try` (awake_core.h) | 1.3 s if it crashes at once; else until the crash, 91.6 s at most | 1 s; up to 69 s if it crashes later; 23 to 35 starts in the first week | `crash`, `paths`, `later`, `recovers`, `at_once` |
| Safe mode | at once without a computer; 4 s at a hub | `safe_mode` (main.c), `HOST_WAIT_MS` | 4.3 s | 16 s at a hub | `paths`, `later` |
| Main program hangs | 15 s, a restart (counts as a crash) | `CONFIG_ESP_TASK_WDT_TIMEOUT_S`, with panic (sdkconfig.defaults) | 15.6 s; 33.5 s with a picture | 377 s (24 presses); 818 s with a picture every hour | `paths`, `each_time` |
| ... and the task watchdog with it, or the program's clock stands still | 720 s, a restart | `AWAKE_END_MS`; the hanging time is taken from the allowance | 720.3 s | 8,643 s (24 presses). If it happens at each of 24 planned pictures: 17,296 s (4.8 h), at a hub 18,735 s, with a press every ten minutes 18,766 s (5.2 h). The start after it goes to sleep as it should, and that counts as health, so the frame does not give up. No fault like this is known | `paths`, `stands_still`, `each_time` |
| **14. Wake source cannot be armed** timer | sleeps with the button alone (one restart as a first try) | `arm` (sleep.c) | 18.6 s | 19 s | `timer`, `paths` |
| button | sleeps with the timer alone, a look every hour | `arm`, `LOOK_US` (sleep.c) | 18.7 s | 446 s (24 pictures) | `deaf`, `paths` |
| neither (Q8) | three light sleeps within 60 s, once; then deep sleep with the RWDT as alarm clock, a look of some milliseconds every minute | `last_resort`, `ALARM_MS` (sleep.c) | 60.5 s | 521 s (24 pictures) | `unarmed`, `paths` |
| neither, and light sleep refused | the same without light sleep | the same | 18.9 s; 37.7 s in `unarmed` | 461 s (24 pictures); 887 s in `unarmed`, with the loader's part | `unarmed`, `paths` |
| neither, and no picture due: only the looks | some milliseconds every minute | `ALARM_MS`, `sleep_was_last_resort` (sleep.c) | 0.3 s | 16 s (1,422 starts) | `each_minute` |
| ... at a hub without power, also with a panel that does not answer | the same: in such a start only a finger on the button makes it wait for a computer | `likely`, `sleep_was_last_resort` (main.c) | 0.3 s | 16 s (1,422 starts) | `each_minute` |
| **15. Before our program**: the chip's loader and ESP-IDF's start | the loader's own watchdog, 9 s; from the end of the sleep on it counts as time awake | `bootloader_config_wdt` (ESP-IDF); `settle` (sleep.c) | 9 s, if it hangs; on the frame a start after deep sleep takes 33 ms by its own count (1.4.0) | 1,035 s, if it hangs in every second start for a whole day in which nothing else can wake the frame | `one_failure`, `each_minute`; `boot_ms` in `evidence/fix4/device-battery.txt` |
| **16. The chip's own loader** (installing, updating, going back) | 12 min after the last word from the page: closed, cable out, or the computer asleep; 5 s on the way out | the RWDT again, set by the page as the first thing in every session, read back, fed as long as the page holds it, and never switched off: `_leash` (web/src/flasher.js). If it cannot be set nothing is written, and the frame is started. Before that the installer asks with LOADER, so no drawing is running and the panel sleeps | 720.9 s on the frame, with a bench build and before the pages set that watchdog themselves (`docs/evidence/measured/loader-left-alone.txt`, part 1) | - | on the simulated chip `interrupted-left_alone.txt` with a limit of 5 s, and the pages' tests, which take the cable out before and after each command of a session; on the frame with 1.4.0 `evidence/fix4/device-left-alone.txt`, with 40 s. The 12 minutes in full were never waited for with a page on a real frame |

What the table does not say: (a) At a computer that talks there is no limit, the cable gives the power then. That one is there the program concludes from the signals on the data lines alone (`transport.c`); if they went on without a computer, nothing would end that waking period. (b) Row 16: a frame that somebody has put into its loader by hand (button held while the cable goes in), and that no page has spoken to there, stays there: nothing of ours runs in it that could end that. The same if the cable
of a frame with the original software, 1.2 or 1.3 comes out in the first tenths of a second after the reset. Its consumption was not measured. (c) That the RWDT ends a deep sleep and a long light sleep was measured on the real frame (`docs/evidence/measured/watchdog-in-sleep.txt`), and that the chip keeps its sleep memory over such a restart. Light sleep is tried once in such a row, also by a chip that would lose that memory each time: a start that the watchdog has made is never the first one
(story `unarmed`: 60 s of light sleep in that day; with 1.4.0 it had been 85,859 s). (d) Row 14 cannot be provoked on the real frame from outside: there it can only be shown with the bench program. Rows 15 and 16 happen at every installation. The program prints a shorter form of this table itself: story `paths` of `fw/test/board/test_promises.c`, {{44}} ways.

**Measured on the real frame, with 1.4.0** (the frame's own log; simulated battery starts with the cable in, because the test needs it; the code does not see the computer in them):

| Started by | Awake | of it light sleep | Processor running | Refreshes |
|---|---|---|---|---|
| timer, picture changes | 18.73 s | 17.89 s | 0.88 s | 1 |
| button, next picture | 19.32 s | 17.89 s | 1.46 s | 1 |
| reset, nothing to draw | 0.10 s | 0.00 s | 0.10 s | 0 |
| timer, battery too low to draw | 0.11 s | 0.00 s | 0.14 s | 0 |
| button, battery too low to draw | 1.27 s | 0.00 s | 1.30 s | 0 |
| button held for 2 s, previous picture | 20.69 s | 17.89 s | 2.83 s | 1 |

Evidence: `evidence/fix4/device-battery.txt` (bench). "Processor running" includes 0.03 s from the wake-up to our code.

**Not measured: every current.** What follows is an estimate from the measured times and these assumptions (`evidence/fix4/battery-estimate.txt`): deep sleep 39.18 µA, measured by the picpak-tesserae-client project on this board with its own firmware, not by us with ours; processor 25 mA and light sleep 0.4 mA,
typical values of the chip; panel while it refreshes 5, 10 or 20 mA, a guess; 400 mAh usable of about 500 mAh; self-discharge ignored, so long times are too optimistic. The times are from two programs: 17.89 s in light sleep and 0.88 s of processor time from the bench program, 17.90 s of drawing from the release program (nearly the same seconds as the light sleep, not to be added).
It is an estimate for normal use, with the times of 1.4.0; 1.5.0 draws in the same way, and nobody has measured it on a frame. It says nothing about a frame on which something is wrong, and it does not show that this one sleeps with 40 µA or less, or lasts as long as with its original software.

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
orders and settings, which come on top, and with all pairs in use. The usual figure in the data sheets of such chips is 100,000. That is arithmetic, not a test of a real chip's life (`firmware-store.txt`). The settings are written by the owner and by the frame itself, seldom: each of the three places is erased about once in five savings, {{59}} times in 300 (`firmware-trouble.txt`). What the test frame has had to bear is counted in `evidence/device-erases.md`.

## Clock (amendment 1)
The computer sets the clock at every connection. Asleep, the chip's slow oscillator keeps the time; the firmware measures it again after each wake-up and corrects clock and timer. On the real frame, with 1.4.0, one sleep of 45 s left no difference that can be seen in whole seconds (`evidence/fix4/device-battery.txt`). Longer ones were
measured with earlier versions only, with the same way of measuring and correcting: sleeps of 300 s were off by 0.05 and 0.06 % (`evidence/fix3/first-run/device-drift.txt`), 0.10 and 0.12 % (`evidence/fix3/device-drift.txt`), and once, with 1.1.0, by 0.24 % (`evidence/fix1/device-drift-first-try-failed.txt`). The 0.24 % is not explained. That is one to three and a half minutes a day if it went on like this; whole days, and cold or warm rooms, were not measured.

"Once a day" means once for each day of the calendar, also if the clock is set forwards or back by up to six hours. A button press does not move the plan.

## Privacy
No WiFi or Bluetooth code is linked: exactly the 30 libraries of a reviewed list are in the program (`fw/libraries.txt`, `fw/prebuilt/link-audit.json`), and the check refuses an incomplete program file, map or table. That is a statement about our program, not about the original software, which stays on the frame until the first
update, and not a measurement with an antenna. Both pages carry rules that forbid every connection, and the browser tests saw none. The photo page keeps some things in the browser: addresses and names of frames, and the checksum and time of uploads whose end nobody has heard. No pictures, no titles (`DEVELOPER.md`, "The pages").

**Deleted photos** are erased from the flash and read back as blank, not only taken off the list. That needs time: about 0.3 s for each while the frame is connected, or about 20 s in a waking period on battery (the program looks at the time between two sectors, so it can be a little more). Until it is done the page says so. The screen keeps its picture until the next drawing has ended.

USB has no password: whoever has the frame and a cable can read its photos. The saved copy of the original software contains the photos, the settings and, if it was set up, the WiFi password that were on the frame then. The installer says so before it saves it.

## Not tested
- Both pages of this version in Chrome or Edge on **Windows**. The owner used the page of 1.2.0 there, without trouble. All browser tests ran in Chromium on Linux.
- Real button presses, and anything with the cable unplugged, but for the one step of the short check that a person has to do (`unplugged`, above). All other tests simulate the button inside the firmware. Whether "hold the button while plugging in" brings this chip into its loader is known from others only; it is the first thing that the installer asks a new owner to do, and it goes on in another way if that does not work.
- How real photos look on the screen, and which side is up for upright photos: nobody has reported that yet.
- The installer page with a real frame on which the original software is running: on the test frame both first installations by the page began with the frame in its loader already.
- Whether the upper half of the memory chip is memory of its own. The chip says 32 MB; our program, the pages and the tools use the first 16 MiB only, and so does the owner's copy. The partition table of the original gives its pictures the room up to 32 MiB. If there are any above 16 MiB, they are not in the copy, and they stay where they are.
- Any frame other than the test unit, and any other version of the original software. The installer refuses a partition table it does not know, and says so before the first installation if the start program is not the one that we have tried.
- Everything that can go wrong, on a real frame with this version: a memory that lies or takes nothing, power cuts, crashes, a panel that does not answer, updates that are cut off. For the settings, for what follows a crash and for the way into the loader, nobody has seen the new code do that on a real chip.
- Sleep current, charge per picture change, how long a battery lasts and how that compares with the original software (`NEEDS_JT.md`, item 7), a really empty battery, loss of power itself (the cuts on the real frame were hard resets with the battery connected), a panel that really hangs, real wear of the flash.
- What `README.md` says about the original software and its app. The copy of the test frame contains code for Bluetooth, Wi-Fi and HTTP; what that does was not tested.

## Known limits
Rounds
- In two cases a photo is drawn once more in the same round, because nobody can know then that it was shown. The power goes between the end of a drawing and its record: that is about a second, or up to a quarter of an hour if the photo memory did not take the record at first. Or the program is stopped before it has heard from the panel that the picture is complete: by a crash or a reset in the few thousandths of a second after that, or by a hang during the drawing, which the panel ends alone. After every other crash or reset the drawing is remembered.
- A photo that can never be read again stops the automatic change until somebody deletes it or sends it again. That is the price of never skipping one. The frame says so on its screen, once, and the photo page names it.
- "Previous" and "Show now" repeat a photo on purpose.

Photo memory
- If both copies of the newest list are damaged for good, or both sectors of the pair after it, which have to show that nothing newer was there, the list is lost, and the photos have to be sent again: the frame cannot tell them from deleted ones. It says so and changes nothing by itself. The photos that are sent then get numbers that begin at a random place; that an old number comes again is unlikely, not impossible.
- A place of the photo memory that can neither be erased nor written over any more keeps what it holds. The page goes on saying that something is left, and that is true.
- If passing writing errors have put six of the eight sector pairs of the photo list out of use, and then a sector of one of the last two really wears out, the frame keeps its last picture, takes no change any more and usually cannot list its photos. "Delete all" makes it work again, and the photos have to be sent once more. In random lives with far more failures than a real chip has (4000 events, about 100 periods of failing writes each) that happened in 0 of 40 lives without a worn-out sector, and in 11 of 39 with two to four of them (with 1.4.0, from the notes of the day; no log has it). "Delete all" does not always work at the first try then, and if the only pairs that are left break for good at the same time and keep what they hold, it is never reported as done.
- A place with three or more sectors that are broken for good is never given up, because that looks like a memory that takes nothing just now. It is tried again at each start, and the page goes on saying that something is left.
- If the memory refuses three erasures in a row, the frame goes on with erasing only after its next start, although the page says "Leave it plugged in" meanwhile.
- With a very slow and worn memory "Delete all" can take longer than the program's own watchdog allows: one restart, and the page may get no answer. It is done all the same.

Settings (`DESIGN.md`, section 3)
- **With one of the three places in trouble** everything goes on: each change is saved at once. A place that is broken for good is tried again less and less often, but once more after every failure of the supply. Such a frame also **keeps the version that it has**: a new one cannot prove the storage, and goes back.
- **With two of them in trouble at the same time** nobody knows the settings as long as that lasts, and none can be saved. The frame says so, guesses nothing, and plans no new change by them; one that was planned before is still made. When the trouble is over they are known again at the first start in most cases, and after {{8}} starts at most (`firmware-trouble.txt`); by its timer the frame starts once an hour then.
  If they do not come back, the owner chooses the settings again.
- If two of the three take nothing any more, for good, the owner cannot choose them again either. The button and the photos on the frame still work, but no picture changes by the timer, and no new photo is taken. What is left is the button, or going back to the original software.
- If the power fails in the tenth of a second in which a place is renewed, about three times in five savings, and one of the two others does not answer at the next start, nobody knows the settings until it does. The same after several power failures in a row, each of them in the few thousandths of a second of a saving. With one bad place and power cuts in nearly every life the model of the rules came to that in one life of {{1,400}} (`firmware-model.txt`).
- **Older settings can come back in one case that is known.** The power fails in the tenth of a second in which one place is erased; at the next start the second one cannot be read; and the third one, which had taken nothing before, shows an older state of itself. As long as the frame has power it remembers that it knew better, and says "unknown". After a failure of the supply it cannot.
- If the owner has started over ("Reset the settings…") while one place did not answer, and later both others fail at the same time while that one comes back, it can show the settings from before.
- What tells the settings from before and after such a new beginning apart is a random number of the chip. If it gave the same one twice, older settings could count again.
- Settings of 1.5 are "unknown" for every older version. An older one goes back by itself after ten seconds and changes nothing, but for 1.2, which stays with the usual settings; put back after that, 1.5 goes on with those (`firmware-settings.txt`; `RESTORE.md`, "An older version of our software").

Updates and installation
- After the first update of Shoebox the original software is no longer on the frame; the owner's copy is then the only way back. The installer asks for a second place for that file. Whether there really is a second one, somewhere else, no program can see.
- **A file that somebody agrees to replace** in the browser's own window is emptied by the browser before the page hears of it. The page proposes a new name each time, and says before what to click; it cannot prevent it, nor can it see what was in that file.
- **The original software, 1.2 and 1.3: the cable must not come out in the first tenths of a second after the reset into the loader.** Then no watchdog is running yet, the frame stays in its loader, and its button does nothing. A page that is opened again finds it there and starts it.
- **An old photo page.** The `picpak.html` of 1.2 and of 1.3 does not notice that a frame has a newer version, and offers its own as an update. Whoever clicks on that writes over the other half, also if it still holds the original software, and is not asked for the copy. 1.3 then gives itself up after ten seconds, and nothing else has changed; 1.2 stays, with the usual settings, and photos that were deleted and not erased yet are there again (`RESTORE.md`, "An older version of our software"). The guides say that old pages are to be deleted.
- **A repair without the copy** goes by a person's word in the end. The page says before what will be lost (the photos, and perhaps the way back for good), starts the frame once more and asks it who it is; an answer ends the repair. But a frame that works and cannot be heard, because of the cable for instance, looks like one that does nothing. Who says so twice loses the photos on it, but for the file that the page has saved before.
  A repair that is cut off, and taken up again after the page was closed, may find the original software running; then the page asks for the copy.
- An update that is cut off can also start the new version: the last write may have been complete.
- If a place where our settings lie takes nothing any more and still shows what it held, going back ends with the message that it could not be written, each time, although the original software is complete and starts.
- Going back with an *older* copy, not the one that the frame names: the start program, the partition table, the original program and its settings in that file have checksums, its pictures have none. If the file is damaged there, nobody notices it before.
- **Power lost in the first seconds of a new version**: the frame's own loader and the new version each rewrite its start record once. A power failure in just these hundredths of a second can leave a record that makes no sense. The new version then still proves itself or goes back by itself. Only one that crashes in its
  very first moments would start again and again (`RESTORE.md`). With a charged battery, pulling the cable is no power failure.
- Whether the original program works is known from the time before the installation only: it ran, and the copy was made from it.
- An update from 1.2 or 1.3 goes back if the spare sector takes nothing, and in the tenth of a second after its confirmation only one place has the settings.
- Going back to an older version of Shoebox is not offered. Versions 1.0 and 1.1 are not taken over; such a frame goes back to the original software first.

Power and clock
- A frame that a page has left in its loader (closed, cable out, computer asleep) starts by itself after 12 minutes: the page sets the chip's own watchdog for that. Nothing ends that stay if no watchdog is running: a frame that somebody has put there by hand and that no page has spoken to; one with the original software, 1.2 or 1.3 whose cable came out in the first tenths of a second (above);
  and one whose button is held down in the very moment in which the watchdog ends it, for then the chip goes into its loader once more. It stays there, awake, and its button does nothing, until a page finds it and lets it start, or its battery is empty.
- If the computer falls asleep in the few thousandths of a second between the last look at the time and the reset into the loader, nothing can notice it. A drawing could begin just then.
- A start that ends in a crash or a brown-out is counted from its first statement on, and a row of them ends in a rest (story `any_moment`). But if the supply is gone altogether each time, the memory for that is gone as well, and it is counted only from about 0.16 s on, when a picture is due. What ends sooner is repeated at once, for as long as the reason lasts, for example a battery that is almost empty (story `counted`, `firmware-parts.txt`).
- After a power failure the panel stays in its standby for up to an hour if nothing is drawn meanwhile; then the frame wakes up once and sends it to sleep. It does not do that at once, because the panel may be what has broken the supply down.
- After four crashes in a row the frame rests, and tries a normal start by itself after 15 minutes, then after 1 hour, after 6 hours, and then once a day. So after a longer row a planned picture can come up to a day late although the reason is gone, and up to two days if the memory that counts this is damaged as well (stories `recovers` and `forgets`). A press brings one at once.
- After three drawings in a row that the panel did not end, no planned change draws any more. On battery the frame tries one drawing by itself after 6 hours, and then once a day, until one succeeds; so a picture can come a day late although the reason is gone, and up to 30 hours if there was a row of crashes as well. At a computer it does not try by itself. The button and a command draw at once.
- A panel that misses the command to draw, and is ready again within the 45 s that the driver waits, looks like a slow one, as it is in a cold room: that photo counts as shown, and comes again only in the next round.
- With a button contact that is broken, and a cable to a computer that is switched off, it can be that no planned picture comes until one of the two is gone: in one of five rhythms that were tried there was none in a whole day, in the four others more than enough (story `planned`, `firmware-parts.txt`).
- If the program hung at every planned picture, and the watchdog that ESP-IDF has for that hung with it, the frame would try it again at each picture: with one an hour it would be awake for up to 5.2 hours a day, twelve minutes at a time, for as long as that lasted (story `each_time`). No fault like that is known.
- The clock is lost when the battery is empty. Until the next connection "Daily" then means every 24 hours.
- After a failure of the supply that begins the chip's clock anew but leaves its memory as it is, the frame does not know how long it had been awake before. Its clock can be some 20 s behind after each of them, and these seconds are not taken from the allowance.
- If a start hangs in the chip's loader, or in the first steps of our program, right after a crash, the clock is 12 minutes ahead until a page connects: the frame cannot tell which watchdog has ended it.
- If each start ended before the first statement of our program, in the loader of the chip or in the start-up code of ESP-IDF, it would be repeated again and again until the battery is empty. No watchdog helps against that.
- The clock is wrong, by 12 minutes and more, after a page was closed in the middle of a job: the frame then starts by itself 12 minutes after the last word from the page, and cannot know how long the page had worked before. "Daily" comes later by that time, until a page connects; every connection sets the clock.
- "Plug in, press the button once": if the frame happens to wake for a planned change between the two, it is connected already, and the press also brings the next photo.
- When the computer goes to sleep, so does the frame. On a phone charger it charges and sleeps.
- The case hides about 10 pixels at each edge, measured on one photo of one frame. The preview shows this.

## Repository
Commits were made as `avery <avery@local>`. `backups/`, `ref/`, `owner-photos*/`, `test-frame.local` and the reviewers' folders are not tracked. What a stranger gets is made by `tools/public_copy.sh` (`RELEASE.md`): it leaves out the reports of the rounds, the notes to the owner and the evidence of older versions, and `tools/privacy_check.py` looks
for addresses, names, photos and copies of frames in what is left (`privacy.txt`). It does not look at six documents of the owner, the briefs and `NEEDS_JT.md`, which have the address of the test frame and stay out of a public copy. The two photos of a room that were in the repository until round 3 are not in it any more, but they are in its history, and in what was pushed to GitHub, the last time on 2026-12-24 at 19:02 UTC up to `863ecca` (not by the agents of this round). What to do about that is the owner's decision: `NEEDS_JT.md`.
