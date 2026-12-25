# Fix round 5: what became of every finding

Final version: program 1.5.0, build `d7edcd813`, SHA-256 `9cd356f7cee61376d6fecbcf198b645dc7a143f784d49f3b0de31c8dcebec667`; photo page SHA-256 `f027df64203d00d151917f40cdeffafd3c6f0af81843e8af4073c90ac9e53d62`, installer page SHA-256 `582b4615bc455d4811d20ba0312373bfee95fda257dad8967542299c538b0149`; test program with fault injection from the same source, SHA-256 `567f3c283e0417d38cee9e4ea2288854f542462ef598c11857ce6bd01f36aec2` (two of its commands were put right while the last run went on, section 3; the logs from before that name the build before, `e40128cc…`).
Reviewed code: `53e2eb3` (1.4.0; the tests take `0b73c45`, the next commit, in which only `FIX5_BRIEF.md` is new). Evidence: `docs/evidence/fix5/`; `MANIFEST.md` there names for every log the commit, the program or page, the command and how it ended (`tools/evidence.py check`).

**The measure** (`FIX4_BRIEF.md`, amendments 3 and 4 of 2026-12-25). What has to be handled is *one* realistic event at any moment: the battery dies, the cable comes out, the browser or the computer stops, the frame is full, a photo is odd, somebody clicks twice, a stick is pulled out, a part of the memory wears out.
Two independent faults at once, misreads on top of another fault, and windows of less than a second are known limits (section 7). These amendments came late in the round: until then every find was followed up, also those that need several faults at once. So more has been done than the measure asks for; it was not taken out again, and the long campaigns were ended when the amendment came.

How to read the table. **FIXED** = changed in the code, and shown by a test that fails on 1.4.0 for the reason of the finding and passes now. For texts, claims and tools it means: put right. "Reviewer's" = the program from `review_fix4/out`, compiled against 1.4.0 and against this version.
Everything but section 6 was seen on simulated flash, boards, frames and pages, not on a real one.

## 1. One line per finding

| Finding | At home, this would set it off | Status | What changed | Fails on 1.4.0, passes now → evidence |
|---|---|---|---|---|
| **F1** Blocker: a saving that was answered with "not saved" counts after a restart, and can switch the picture change off | One part of the memory stops answering in the middle of a saving. Rare | FIXED (storage rebuilt) | Nothing is written over any more. A saving is an entry behind the last one, first *prepared* in two places, then *sealed*. "Saved" is said only when a new reading of everything finds it settled; "not saved" only when the old one is settled. If neither is, nobody is told any settings, no picture change is planned by them, and the frame settles it first, by another entry. No count of tries or wake-ups decides any more which settings count | `test_trouble` `saving` → `old-code-settings5.txt`; the reviewer's `saving` (tried at each of 1,857 accesses), life 1311 → `reviewer-probes-5.txt`. Also: `firmware-settings.txt`, `firmware-trouble.txt`, `firmware-model.txt` |
| **F2** Blocker: a frame on battery can be left waiting in its loader for ever | The cable comes out, or the page is closed, just when an update ends. **Likely** | FIXED | From its first command on the page keeps the chip's own watchdog running, reads it back, and never switches it off again: on the way out it is only made short (5 s), so the frame starts by itself also if the page, the cable or the computer fails right then. Where it cannot be had nothing is written and the frame is started at once; if not even that can be made sure, the page says so and what to do, and `_quiet()` no longer goes on | `leash`, `leash_wrong` → `old-code-loader5.txt`; `install_leash`, `update` "F2 …" → `old-code-page5.txt`; the reviewer's `timing` → `reviewer-probes-5.txt`. Also: `leash_random`, `enter` → `page-parts-*.txt`. **What stays** (section 7): the tenths of a second before the first command, for a frame that still has the original, 1.2 or 1.3; and for one that was put there by its button, all the time until a page finds it |
| **F3** High: a port that opens slowly outlives the permission to reset | The computer is slow, or falls asleep, in the middle of an update. Likely | FIXED | The time that is left is looked at right before each reset, after everything that can take long, on two clocks; the port stays open from the last answer of the frame to the reset. A late answer never counts for the next question | `leash_random`, `leash_wrong`, `enter` → `old-code-loader5.txt`; `install_leash` "F3 …" → `old-code-page5.txt`; the reviewer's `timing`, `held` → `reviewer-probes-5.txt` |
| **F4** High: a version on trial stays although no sector for settings can be erased | An update on a frame with a worn-out place in its memory. Rare, after years | FIXED | There is one proof, without a way out: a whole place erased, written and read back, twice. Without it the version goes back, and the page says why | `test_trouble` `trial` → `old-code-settings5.txt`; `update` "one of the three places …" → `old-code-page5.txt`; the reviewer's `quorum` → `reviewer-probes-5.txt` |
| **F5** High: a fault that only concerns reading costs a good copy | A part of the memory cannot be read for some hours. Rare | FIXED | A place that does not answer is not written and not erased, however long that lasts. One that answers and shows nothing good first has to give back a text that is written into its last page. (Two exceptions, `DESIGN.md`, section 3, *Hands off*, both only where the settings are known without this place: after 64 starts in a row like that, if nothing could be saved otherwise; and a place that shows a page of zeros, if the settings could not be told otherwise) | `test_trouble` `outage` → `old-code-settings5.txt`; the reviewer's `readgap` (0 erases in all cases), lives 666 and 1038 → `reviewer-probes-5.txt` |
| **F6** High: a failed check deletes a copy that is intact | The USB stick is pulled out, or the cloud folder is busy, while the copy is checked. **Likely** | FIXED | The page never deletes, empties or replaces a file. A copy that cannot be read back stays and is called "not checked"; it does not count for anything that writes on the frame, and can be chosen and checked again. A file with something else in it is not taken as the place | `copy` (8 tests) → `old-code-loader5.txt`; the reviewer's `savecheck` → `reviewer-probes-5.txt`. Also: `installer.test.mjs` → `page-parts-*.txt`, `page-browser-*.txt` |
| **F7** Medium: a crash early in a start suppresses the wake-ups after it | One crash right after waking up. Rare | FIXED | "Asleep since" is written down before every sleep and settled before anything else at the next start, so a crash cannot turn sleep into time awake. After a row of crashes the frame goes on trying by itself, after 15 minutes, one hour, six hours, then once a day; the button works at once. Starts that crash before the program can count them are counted, too | `wake`, 11 stories → `old-code-board5.txt`; `doubt` "after a row of crashes" → `old-code-page5.txt`; the reviewer's `wake`, life 600 → `reviewer-probes-5.txt` |
| **F8** Medium: restarts put a saving off for ever, and wear the sector out | One worn-out place in the memory. Rare, after years | FIXED | With one place out of order everything is saved at once by the two others, whatever has been before. How often a renewal was tried stands in the entries themselves, so no restart begins the count anew: four tries, then after 8, 16, … 1,024 starts | `test_trouble` `worn` → `old-code-settings5.txt`; `doubt` "one of the three places …" → `old-code-page5.txt`; the reviewer's `lasting`, life 1334 → `reviewer-probes-5.txt` |
| Repair for someone who has no copy: the loss has to be said, a new look at the identity, refuse on doubt, keep a checked copy | – | FIXED | What will be lost for good is on the screen before anybody can agree. Right before the first byte is written the page starts the frame once more, looks at everything anew (address, both halves, start records, the original with its checksum) and refuses if anything is different from what was agreed to, or if any sign says that a Shoebox works. What is still there is saved and checked first | `install_repair` (4 tests) → `old-code-page5.txt`; `page-browser-*.txt` |
| Text: "describe how to reconnect and restart rather than promising it will always recover by waiting" | – | FIXED | The pages and guides say what to look at, then the round button, then the cable, and name the time only where the watchdog was read back | `guide.test.mjs`, `install_leash` → `page-parts-*.txt`, `page-browser-*.txt` |
| Six random lives named in the review: 600, 666, 1038, 1311, 1334, 20229 | – | FIXED | Each has its expected end in `tests/lives.sh named`, and what it showed is a test of its own above | `firmware-lives.txt`, `reviewer-probes-5.txt` (1.4.0 with its judge and with the present one, and this version) |
| Claims that say more than was shown (`FIX4_REPORT.md`, `REPORT.md`, `ui.js`) | – | FIXED | Section 8 lists each place with what it says now | `tools-docs.txt`, `tools-evidence.txt` |
| Tools that failed on the reviewer's computer (pyserial, the sources of ESP-IDF, licence texts) | – | FIXED | They say what is missing and end as "NOT RUN", which is neither passed nor failed | `tests/test_elsewhere.sh` → `tools-elsewhere.txt` |

### Findings of the earlier rounds that the review calls PARTLY or OPEN

The review closes 40 of the 51 earlier findings. Their tests run on in the same suites. These are the other eleven.

| Finding | In the review | Now | By what, and where it is shown |
|---|---|---|---|
| **Q4** a reset while the frame draws | PARTLY, because of F3 | FIXED | F3 |
| **Q6** the proof on trial has gaps | PARTLY, because of F4 | FIXED | F4 |
| **Q7** a saving that has failed | PARTLY, because of F1 | FIXED | F1 |
| **Q8** waiting on battery, and the last fallback | PARTLY, because of F2 | FIXED, except for the window that F2 names | F2, F7 |
| **S5** trial, reset and settings | PARTLY, because of F1 and F4 | FIXED | F1, F4 |
| **S9** health, queue, checking, memory | PARTLY, because of F3 | FIXED | F3: every way to the loader goes through the same look at the time |
| **R5** confirming and keeping | PARTLY, because of F1 and F4 | FIXED | F1, F4 |
| **R9** battery: limits, and as good as the original | OPEN | the limits: FIXED. **The comparison with the original stays open** | Limits: F2, F7. The current has not been measured by anybody, neither with our program nor with the original, and nothing here can measure it. What to measure, and which values are good, is in `NEEDS_JT.md`, item 7. Until then no document says more than "expected" |
| **B1** save, then check | PARTLY, because of F6 | FIXED | F6 |
| **M3** idle, panel, sensor | PARTLY, because of Q4 and Q8 | FIXED, except for the current of the panel at rest, which nobody has measured | F2, F3; `NEEDS_JT.md`, item 7 |
| **M4** bench program, health | PARTLY, because of F4 | FIXED | F4 |

What the review says about the evidence (four rows PARTLY): section 8.

## 2. Patch or rebuild, and why

| Part | Choice | Why |
|---|---|---|
| Settings storage | **rebuilt** | F1, F4, F5 and F8 had one cause: a copy was one record in a sector of its own, so every saving began with destroying a copy, and a doubt was ended by counting tries. Now a place is a log of 15 entries. A saving only appends, in two steps (prepared in two places, then sealed), so what counted before stays there until the new one counts. A sector is only erased after an entry in the two others says so. How often a place was tried, and what was given up, stands in the entries, so no restart begins it anew |
| Proof on trial | **rebuilt** | It was three proofs, the weakest of which any memory could give that can clear a bit. Now there is one: a whole place erased, written and read back, twice |
| Way into and out of the loader | **rebuilt** in its order, same commands | The watchdog was switched off before the reset, and the permission was looked at before the slow part. Now the watchdog is never switched off, only made short; and the time that is left is looked at right before each reset |
| Account of time awake | **rebuilt** where a start begins | It was concluded from the reason of a start, which a crash changes. Now "asleep since" is written down before every sleep and settled before anything else |
| Saving the owner's copy | patched, one rule: no file is ever deleted, emptied or replaced by us | The page had one place that deleted, and one that could write into a file that was there |
| Photo list, rounds, drawing, upload | kept | The review closed them. What we found there ourselves is in the appendix |

An update from 1.4.0, 1.3.0 and 1.2.0 takes the settings over, and it is tested with the real code of these versions (`firmware-versions.txt`, `migration-from-*.txt`, `owner-from-*.txt`). The rules stand in `DESIGN.md`, sections 1, 3, 7 and 8.

## 3. What ran on the final version

`tests/all.sh docs/evidence/fix5`: 103 logs, all passed, each made with exactly this program and these two pages. The seeds of all random tests are printed, and are the same each time. (It was begun twice: half way through the first run it turned out that the licence notices in both pages still named the program of 1.4.0. One line of each page was put right, and nothing of the first run counts. In the second run four of them did not pass at first: `board-damaged`, `board-faults` and `page-trouble-1` because of two commands of the test program, `old-code-page5` because one row of it depended on how fast the computer was. Each time the test was wrong, not the program and not the pages; it was put right and ran again. The rest is in the appendix.)

| What | How much | Log |
|---|---|---|
| The settings with one of their three places in trouble, at every single access of a saving, a start, a renewal and an update | 69,813 savings with one place in trouble: each was confirmed at once. 41,640 with two or all three in trouble, 4,185 of them not confirmed. After no start was anything else found than what the frame had said. 315 frames with a place that is broken for good, 300 changes each: all saved | `firmware-trouble.txt` |
| The settings, all other tests; the program beside its rules; to 1.4.0 and back | 136,008 updates from 1.2.0 or 1.3.0 with a fault or a power cut: the new version has the settings, or the one before comes back and finds everything. The program beside its rules: 149,766 comparisons, the same each time but for 240 at which the two part, as they should | `firmware-settings.txt` |
| The rules of the settings alone, without our program | 290,000 lives with 7,007,765 savings, and all states that a small version can come into: nothing wrong was told, but for a known limit (8 times an older setting after several long moments without any reading, 0 times after trouble in two places). 31 rules left out one by one: noticed each time | `firmware-model.txt` |
| Whole lives of the firmware: two weeks each, with trouble of every kind, judged by what somebody outside can see | 240 + 240 lives, 128,747 starts, 23,633 crashes, 47,066 pictures: every promise kept. The longest time awake on battery at one go: 722.5 s | `firmware-lives.txt`, `firmware-lives-early.txt` |
| The whole firmware on the simulated board, story by story | every story has come to the end that it has to come to; and so have 17 logs of the device tests on the simulated board | `firmware-parts.txt`, `board-*.txt` |
| The photo list, with a power cut at every step | 222,597 power cuts: the list, or nothing that was not said before | `firmware-store.txt` |
| The pages without a browser: way into the loader and out of it, the owner's copy, installer | 572 tests, and steps in them | `page-parts-*.txt` |
| Both pages in a browser, with simulated frames | 332 stories | `page-browser-*.txt` |
| Updates and ways back that are cut off at every command | cut off at 24 places, in the middle of a write or an erase: the frame starts, or can be reached, and everything is there after the same step once more. Four more times a command fails before or after its work, as an example for each kind; and a frame that is left alone in its loader starts by itself | `interrupted-*.txt` |

**The owner's list, event by event** (amendment 3: one of them, at any moment). The files with a name in `.mjs` stand in `web/test` and `web/test/browser`; their logs are `page-parts-*.txt` and `page-browser-*.txt`.

| What happens at home | What the tests do | Where |
|---|---|---|
| The battery dies, or the supply fails | at every single write and erase of a saving, of a renewal and of the photo list; at every command of an installation, an update and a way back; and by chance in whole lives | `firmware-trouble.txt`, `firmware-store.txt`, `interrupted-*.txt`, `firmware-lives*.txt` |
| The cable comes out | at every step of the port, from the first change of a line to the start of the program; at every command; and by chance, while somebody uses the pages | `leash.test.mjs`, `interrupted-*.txt`, `install_cuts.mjs`, `chance.mjs`, `luck.mjs` |
| The page is closed, the browser crashes, the computer falls asleep or is slow | the same steps in the same way; and what the next page says to the frame that it finds then | `leash.test.mjs`, `enter.test.mjs`, `install_leash.mjs`, `install_stranger.mjs` |
| The frame is full | the page names the photos that have to go; the frame changes its pictures as before | `sides.mjs`, `board-full.txt` |
| A photo is odd, huge, damaged, or no photo at all | refused in plain words, with a bound for the work and the memory | `pictures.test.mjs`, `page.test.mjs`, `trouble.mjs`, `page-photos.txt` |
| Two clicks, or two presses | a second click is no answer to what the first one has brought, and sends, moves or deletes nothing twice; a second press while the picture is still being drawn is one more step, nothing else | `clicks.mjs`, `trouble.mjs` (S9), `install.mjs` ("a double click"), `board-rounds.txt`, `firmware-parts.txt` |
| The wrong frame, or something else at the port | found out before anything is written, at the start and after every restart in between | `approach.test.mjs` (B2), `install.mjs` ("another frame …", "something else than a PICPAK frame"), `clicks.mjs` |
| The file with the copy cannot be written or read | it does not count, and nothing is written on the frame; the page touches no file that is there | `copy.test.mjs`, `install.mjs` ("saving: …"), `install_stranger.mjs` |
| Five years of ordinary use | a picture every hour erases each sector of the photo list about 11,000 times in five years, 11 % of what the data sheets of such chips usually name; with twenty presses a day on top 20 %. Counted on a simulated frame, by us and by one of the three who have read everything (section 5). A sector that has worn out all the same: the rows F4 and F8 above | `firmware-store.txt`, `firmware-trouble.txt`, `board-damaged.txt` |

The program that opens iPhone photos in the photo page (`web/assets/heic.wasm`) was built once more from its sources: byte for byte the same (`heic-build.txt`).

Would these tests notice a mistake? On 1.4.0 the tests for the findings fail, each for the reason of its finding (`old-code-*5.txt`). And 48 deliberate mistakes in the photo list, 34 in the settings and 54 in the rest of the program are all noticed (`tools-judge-*.txt`).

## 4. The reviewer's own programs and lives

`tests/reviewer_probes5.sh` takes the programs as they were left in `review_fix4/out`, compiles each against 1.4.0 and against this version, and prints both answers side by side (`reviewer-probes-5.txt`). On 1.4.0 each has to show again what the review found. Where an interface has changed the copy for this version is changed, and the log says which line and why.

| Program | On 1.4.0 it shows again | On this version |
|---|---|---|
| `saving` (F1) | one sector stops answering at one of four accesses: "not saved", and after the next start the new settings are there | tried at each of 1,857 accesses: what was refused never comes into force |
| `timing` (F2, F3) | in its loader without a watchdog, refused or switched off before the reset: still there after 2,160 s. Taken into its loader 1.2 s after its 30 s were over, while it was drawing | it starts by itself, also if the cable comes out right before; whose 30 s are over is not taken into its loader |
| `held` (F3, seen from the frame) | after 30 s it lets go and draws | the same, and meant to be: the page takes it into its loader only within that time |
| `quorum` (F4) | with one sector missing, a version that can erase nothing keeps itself, and then takes 0 of 5 settings | it does not stay, whichever sector is missing; one that can erase stays, and takes settings |
| `readgap` (F5) | a sector that only could not be read is erased six times; then nobody knows the settings | it is as it was, and the settings are known |
| `savecheck` (F6) | the owner's copy is deleted in three cases | no file is removed; what can be read back counts, nothing else does |
| `savelater` (F6; ours) | deleted in all eight cases in which something goes wrong only after the writing | in none of them. `savecheck` does not get that far any more, because the page now opens the file before it writes |
| `wake` (F7) | after a row of crashes no picture for twelve hours, with a press or without; and after a single crash a press one minute later brings none | the pictures go on, and a press brings one |
| `lasting` (F8) | nothing can be saved, and the same sector is erased 36 and 106 times | everything is saved at once, five erases at most |
| the lives 600, 666, 1038, 1311, 1334, 20229 | each ends as the review says | none does |

The programs of the fourth review run in the same way (`reviewer-probes-4*.txt`). The six named lives (600, 666, 1038, 1311, 1334, 20229) stand in `tests/lives.sh named`, each with the end that it has to come to: well, all six.

## 5. What we have found ourselves

Six helpers who had written none of it tried to break one part each, and three others read everything: the firmware (their verdict: GO), the pages and tools (GO WITH FIXES, and those are done), the documents. What they found is fixed and has a test, unless section 7 or the appendix says something else. The whole list is in the appendix. The ones that one ordinary event can set off, nearly all of them already in 1.4.0:
- **A copy of the original software with one changed byte was called "the right copy, and it is complete".** Now the sum that is in its name is compared.
- **A frame that crashes before it has counted its start began again every 0.3 seconds**, until its battery was empty. Now it comes to rest.
- **Three drawings in a row that the panel did not end:** no picture ever came by itself again. Now one after six hours, then one a day.
- **"Try once more" on another day** wrote over new pictures of the original software without asking.
- **"Delete all" on a slow memory with one dead sector** took longer than the watchdog waits. **"Delete all" could say "done"** although the old list could not be read just then; later the deleted photos were back.
- **The page was closed in the middle of an upload and opened again at once:** "The frame does not answer".
- **One worn-out place among the pictures of the original** stopped going back for good. Now up to 64 of them do not matter, and the page says how many.
- **A computer that had fallen asleep** in the middle of a job, in several places of both pages.
- **A double click gave two answers.** The second one went to the screen or the question that the first one had brought, before anybody could read it: "I have put it in a second place" began the installation, and "Delete all" on the photo page answered its own question. Found at the very end, when we went through the owner's list and found no test for it.

## 6. The test frame

One short check, as the owner has decided it (amendment 2), with `tests/frame_back.sh`. The logs are `device-*.txt`. Apart from that it was asked by hand how it is, and its photos were read once more to measure how long the page needs for that. Neither writes anything into its memory, and of neither there is a log.

| What | How it ended | Log |
|---|---|---|
| The owner's seven photos, their order and titles, the settings and the time zone saved, every byte compared | passed | `device-owner-save.txt` |
| The update from 1.4.0 to 1.5.0 through `web/install.html`, with these photos on the frame | passed: 25 seconds, 11 of them for writing; the frame itself then said 1.5.0, build `d7edcd813`, confirmed | `device-migration-140-150.txt` |
| After it everything of the owner's is there | passed, every byte | `device-owner-kept.txt` |
| Three photos through `web/picpak.html`: sent, read back pixel by pixel, one of them drawn, sorted, the settings changed and changed back, deleted again | passed, **at the third try** (below) | `device-page.txt` |
| One change of the picture | passed: 18.5 seconds of drawing, another photo of the round, nothing else changed. **Not by the timer:** none was due within ten minutes, so it was asked for, as the button does it | `device-rotation.txt` |
| One sleep and one waking up without the cable | **NOT RUN.** Somebody has to pull the cable; `NEEDS_JT.md`, item 2 | none |
| At the end the owner's seven photos, their order and titles, the settings and the time zone | every byte as before the update | `device-owner-back.txt` |

**Why three tries.** Twice the step with the three photos ended early, and both times the test was wrong (`web/test/browser/device.mjs`), not the page and not the frame. On the real frame it had always run without photos, and on the simulated board none of the photos there was on the screen. This time the owner's seven were on the frame, and one of them on its screen. The first time it took the mark "On the screen now" of one of them for a photo of its own that had arrived, and opened the page anew while the third one was on its way.
The second time it compared the first picture 1.8 seconds after it had connected again, when the page had not come to it yet: on the real frame each picture takes 0.2 seconds, and seven others come first (measured by hand, reading only). Both times it put everything back, and the owner's photos were compared, every byte. It should have been tried on the simulated board in that state before the real frame saw it. Now a photo is on the screen there, each time (`page-photos-sides.txt`). Both logs are in `docs/evidence/fix5/stopped-runs/`. By chance the first one has shown on the real frame what section 5 says about a page that is closed in the middle of an upload and opened again at once: it found the frame at once, with the two photos that had arrived.

**What that has cost the frame**, in erased sectors of 4 KB (the running count is `docs/evidence/device-erases.md`; the list and the settings by the frame's own numbers, `records` and `settings_gen`, read by hand):

| | Settings | Receipt | Photo list | Places for photos | Start records | Halves for programs | All | Drawings |
|---|---|---|---|---|---|---|---|---|
| Round 5 | 11 | 0 | 104 | 72 | 3 | 76 | 266 | 10 |
| Since the first day | 1,254 | 44 | 22,592 | 58,154 | 402 | 24,773 | 107,219 | 1,177 |

At most 8 times the same sector this time. The most used one of all, in the photo list, is at 1,515 erases, 1.5 % of the 100,000 that the data sheets of such chips usually name. No erase of the whole chip, no fault, no cut, and no restart but those that belong to the update; nothing was written into `backups/`, and both copies there agree with their checksums (`backups.txt`).

## 7. Known limits, and what is left for later

The list for owners is in `README.md` and `docs/INSTALL.md` ("Known limits"), the whole one with all reasons in `DESIGN.md`, section 10.

**One event, and nothing can be done about it from here:**
- With the original software, 1.2 or 1.3 on the frame, there is no watchdog in the first half second after the page has taken it into its loader (1.3 seconds if the page is in a tab in the background). If the cable comes out just then the frame stays dark and waits until its battery is empty. Nothing is lost; plugging it in and opening the page helps. The same for a frame that somebody has put there with its button, before a page has found it.
- One place of the settings that is broken for good: everything goes on with the two others. But a new version that has to prove the storage on that place goes back, and the page says why; the frame keeps the version that it has.
- After a row of crashes, or of drawings that did not end, a picture can come up to a day late although the reason is gone. A press helps at once.

**Two or more things at once** (rated minor by amendment 3):
- With two of the three places out of order nothing can be saved, and after a failure of the supply nobody knows the settings until one of them is back or the owner chooses them again. Photos stay. If two take nothing any more, for good, only the button is left.
- Older settings can be told in a few known cases, a change that was cut off can come into force one start later in one. Each of them takes several faults at once.
- A battery that is almost empty, so that every second write goes wrong for several waking periods: about one of 2,000 such frames (one of 23 if cells stay undecided as well) has to be told its settings again.
- If a place of the settings, or the one with the note, cannot be erased any more when somebody goes back to the original, Shoebox may not come on that frame again.

**For later, not for now:** not using the last free page of a place for an announcement; the installer page remembers only one frame that may still wait in its loader; a file that somebody agrees to replace in the browser's own window is emptied by the browser before the page hears of it; the frame resets itself when its supply falls below about 2.5 V (the level that ESP-IDF sets), and the data sheets of such memory chips usually promise writing only from 2.7 V on: whether there is a stretch in between, on this frame, in which writing goes wrong without a reset is not known, and only a measurement can tell; one line of the way back from the information page (`show_core.c`, "no round is running") has no test that would notice its opposite.

**For the cleanup round after the GO** (amendment 5; nothing new was begun after it). The program for the frame has 7,650 lines (1.3.0: 6,090), the pages 4,010 (2,215), the tests and tools 32,400 (13,400). What can go first without leaving a promise without a test: the model of the settings log (`fw/test/model`, 2,000 lines, and `test_model.c` beside it), the deliberate mistakes (`mutants.sh`, `settings_mutants.sh`, `board/broken.sh`), the checks on the code of the rounds 1 to 4 (`tests/on_old_code.sh`), the programs of the fourth review, and the ways to 1.4.0 and back once nobody has 1.4.0 any more (`test_from14.c`). On this computer only: five folders of helpers from rounds 3 and 4 in `.claude/worktrees`; everything in them is on `master`.

**What only the owner can do or see** is in `NEEDS_JT.md`: the button without the cable, the pages on Windows, the current compared with the original (R9 stays open until then).

## 8. What is not proven, and what was claimed too much

**Where something was claimed too much, and what it says now**

| Where | It said | Now |
|---|---|---|
| `FIX4_REPORT.md`: Q4 to Q8, the limit in the loader, the repair, the reviewer's programs, the random lives, the wear | more than was so, or more than a test had shown | twelve dated notes, with a mark at each place. The text itself was not rewritten |
| `REPORT.md`, installer page, `ui.js`: "it starts by itself after 12 minutes" | as if that were always so | only where the watchdog was read back; everywhere else what to look at and what to do. What is left without a watchdog stands beside it |
| `REPORT.md`: a picture comes "by itself" after crashes | always | after which time, for which kind of crash, and when not (rows 7 and 13 of the table of the battery, and "Known limits") |
| `README.md`, `PROTOCOL.md`, `DESIGN.md` section 1: "never" | without an exception | "this is what the design has to reach"; the cases in which it is known not to are in `DESIGN.md`, section 10 |
| "Every log has passed" | could be taken for "every life that anybody has run" | each log names its lives; lives that have failed in this round run by their numbers |
| `REPORT.md`: numbers written by hand | could be older than the logs | each number of the first table is compared with its log (`tools/evidence.py check`) |

**Not proven**
- Sections 1 to 5 were seen on simulated memory, boards, loaders and pages only. On a real frame version 1.5.0 has had one short check (section 6). No fault was provoked there.
- Never seen by anybody: the real button, also without the cable; the installer page with a frame on which the original software runs; both pages on Windows; the current, and with it how long a battery lasts, compared with the original (`NEEDS_JT.md`, items 2, 3, 6 and 7).
- What a flash cell does that a power cut has left half written is a drawing of ours, not a measurement.
- In the browser tests a write reaches the simulated memory as a whole, while the real loader erases first and then writes block by block. One of the three who have read everything (section 5) has run all jobs of the pages on a stricter chip of their own: nothing went wrong. Our own simulated frame is still the kinder one.
- Two browser stories ("the button never comes in time …", "the last way leads nowhere …") want a reset between 0.9 and 2.0 s after the port by the clock of the page. On a very busy computer they can fail without a fault in the page.

The known limits are in section 7.

**How this round was run.** Nothing was pushed. Some commands of helpers were refused by the permission system of the computer; none was tried in another wrapping to get around it. They concerned scripts with a deletion in them, git in the folder of another helper, a script that edits files (done with the ordinary editor then), a comparison of our sources with the project under the AGPL (done by reading), and one extension of a test (not made). One command of a helper asked the remote for news once (`git fetch`) and brought nothing.

## Appendix: everything that we have found ourselves

"1.4" = the fault was in the reviewed version as well; "new" = made in this round, and closed before this version was final. The name in the last column is the test that has it now. The counts ("14 of 123 moments") are from the search for each fault, and most of them are in no log; the logs show the test that is named.

**Waking up, crashes, time awake**

| What was wrong | In | Test |
|---|---|---|
| A start that crashed before it had counted itself was counted by nobody: a restart every 0.3 s until the battery is empty | 1.4 | `test_wake` `trapped_always`, `trapped_account`, `trapped_press`, `trapped_worse` |
| Three drawings in a row that the panel did not end: no picture ever came by itself again. Now one after six hours, then one a day | 1.4 | `test_promises` `stands_still`; `test_board` `hang` |
| A new copy of the same program was held responsible for the crashes of the old one, so a repair after a row of crashes never held | 1.4 | `test_wake` `new_copy` |
| With the time for the day used up, a frame did not show itself to a computer that was there right after a reset | 1.4 | `test_wake` `plugged_in` |
| A computer that asked in the first moments of a start was told the photo from before | 1.4 | `test_wake` `asked_at_once` |
| Neither timer nor button, and the memory lost at each restart by the watchdog: light sleep every minute, up to 82,000 s in a day | 1.4 | `test_wake` `each_minute` |
| The count of crashes was saved with each contact of a chattering button, 2,160 times in six hours. Now at most four times a day, and five more for each loss of the memory | 1.4 | `test_wake` `chatters` |
| The clock could jump by the whole time awake when a watchdog restarted the chip and left its clock running | 1.4 | `test_wake` `clock_*` |
| Holes in the new count of starts: the memory lost as well, a torn start record, the chip's clock begun anew before the rest | new | `trapped_between`, `trapped_hang`, `bad_copy` |
| A row of crashes within the first 5 ms of the program never came to rest | new | `any_moment` |
| Failures of the supply that took the memory along now and then added up to a "row of crashes": days without a picture | new | `now_and_then` |

**The way into the loader and out of it**

| What was wrong | In | Test |
|---|---|---|
| A frame that is held lets go 3 s after its computer has fallen asleep, and the page counted on 30 s: wrong in 26 of 5,150 moments | 1.4 | `leash.test.mjs` |
| A late answer of the loader was taken for the answer to the next question: a watchdog of 90 seconds, or of 6 or 96 minutes, instead of 12 | 1.4 | `leash_wrong` "one answer comes so late" |
| The computer fell asleep right before the reset, and the page took the silence for "it has started" | new | `leash_wrong` "the computer falls asleep" |
| After a minute of sleep the watchdog was fed in the middle of a question: 14 of 123 moments | 1.4 | `enter` "the computer sleeps for a minute" |
| Waiting times went by the computer's clock, which can be set | 1.4 | `enter` "how long somebody waits" |
| An answer that cannot be right counted as no answer; and after a person's word the frame was asked nothing at all, and reset whatever it would have said | 1.4 | `enter` "a frame that says something that cannot be right" |
| On the last way (screen "Now press the button on the frame once") the original was stopped 2.1 to 3.0 s after its port appeared, in the middle of its picture. Now after about one second, only after all other ways, and the screen says it before | 1.4: 0.7 to 1.3 s | `enter` "the port has only just appeared", `install_leash` |

**The installer page, as strangers use it** (random strangers: `install_stranger.mjs`)

| What was wrong | In | Test |
|---|---|---|
| A copy with one changed byte was called "the right copy, and it is complete"; only the sum in its name shows it | 1.4 | `install_stranger` |
| A copy that names no frame, under the file name of another one, was accepted after a yes. Now refused | 1.4 | `install_stranger` |
| A copy that was only in the cloud: the page stood still | 1.4 | `install_stranger` |
| "Nothing was changed", one minute after an installation | 1.4 | `install_stranger` |
| A loose cable: the page read from the start again and again without a word | 1.4 | `install_stranger` |
| The repair without a copy was written again and again, without an end | 1.4 | `install_repair` |
| "Try once more" on another day wrote over new pictures of the original without asking | 1.4 | `install_stranger` |
| The same with a page that was still open: a yes was good for as long as the page. Now for five minutes; after that it asks again, and looks at the frame anew | 1.4 (read, not run) | `install_stranger` "ten minutes since then" |
| A frame that perhaps waits in its loader for good was named on one screen only, and that one was gone after the next click. Now every screen says it until the frame is found, and closing the page asks first | 1.4 (read, not run) | `install_leash`, `install_stranger` |
| ... and then it was still said of a frame that the page had just told to start | new | `install_stranger` "the frame perhaps waits for good, and with the next try" |
| The computer had slept, and the loader answered only in part since then: the page looked again and again without a word | 1.4 (read, not run) | `install_stranger` "the computer has slept while the page waited" |
| "It is the same, byte for byte", hours after the comparison and with new pictures on the frame | new | `install_stranger` "going back was complete, only the start was missing" |
| An update over the original with a damaged note: the same question without an end | 1.4 | `install_stranger` |
| A frame with an unknown memory that does nothing: no way out | 1.4 | `install_stranger` |
| One worn-out place of 4 KB among the pictures of the original stopped going back and the repair for good | 1.4 | `worn.test.mjs`, `ppflash.test.mjs` |
| One of our places for the settings, or the note, that cannot be erased: going back never said that it was done | 1.4 | `worn.test.mjs` |
| "The original is still on the frame as a reserve", though nobody knew what was in that half | 1.4 | `install_stranger` |
| A repair without the copy that was cut off looked like "on its way back to the original" | 1.4 | `installer.test` "the copy is lost", `install` |
| Screens did not say that the owner's photos go, or said "nothing is lost"; about thirty sentences on both pages and in the guides claimed more than anybody knows | 1.4 | `install`, `build.test` "neither page promises more than anybody knows" |
| A worn place for the settings makes a new version go back: the page sent people into the same update again | 1.4 | `install` "one of these places is out of order" |
| "The picture stands still" also counted for a picture that had begun after the question | 1.4 | `install` "the button is pressed once more just before" |
| The last way interrupts a picture of the original, and no screen said so; "the whole memory of the frame", though nobody has looked at the upper half; a cable that can only charge | 1.4 (read by an independent reader) | `install`, `build.test` |
| The second click of a double click answered the screen or the question that the first one had brought. "Stop here" and then "Stop" also threw away a copy that was not saved yet, but that question is new in this version | 1.4 | `install` "a double click", `clicks` |
| The photo page: "cannot be read" stayed after that had passed; "Delete all" was missing where it is the way out; "the frame is busy" when only the time was used up | 1.4 | `trouble` S7 and S9, `update` Q4 and F3 |
| The page promised that a frame that has crashed again and again tries again by itself at a computer | new | `doubt` |
| The address in the name of a new file was not masked in our logs | new | `test_privacy.py` |

**The settings log, and the way into it**

| What was wrong | In | Test |
|---|---|---|
| Known, but never settled again, so that nothing could be saved any more: a dead end, in 1 of 50,000 lives of the model | new | `model/run.sh`, `test_rules` |
| Seven more ways into settings that nobody knows, or that cannot be saved, each after two troubles that met: each has a rule now. (31 of the rules are left out one by one, and each time a life goes wrong; for a few others no short example is known, and `run.sh` names them) | new | `model/run.sh` |
| A healthy place was locked out for good after two erases that were cut off one on top of the other (life 959) | new | `test_trouble`, `lives.sh` |
| An update from 1.4.0 went back on a healthy frame if 1.4.0 had been cut off while it erased a place: 9 of 60 ways between versions | new | `versions.sh` |
| The owner starts over while one place does not answer, and the power fails while that place gets its copy: the old settings came back for good, or nobody knew them any more | new | `test_from14`, `test_rules` |
| What only the memory knew of the settings could lead to an erase that nothing on the pages announced: a failure of the supply in the middle of it, and nobody knew them any more | new | `watch.h` in `test_trouble`, `test_rules`, `test_from14` |
| After an update from 1.2 or 1.3 the old sector was renewed only at the next start. If the older version came back before that, it told settings from before the owner's last change | new | `test_from14` `older`, `test_model` |
| On trial after 1.4 the first record was written in one piece: one cell that takes no zero could leave a number that never was, and then 1.4 did not know its settings when it came back | new | `test_from14` `cells`, `trial` |
| Two places cannot be read for a while, a change is refused, and the one place that has the settings alone then is damaged as well when the two others come back: nobody knew the settings until the power was gone once, though both places had the right ones | new | `model/run.sh`, `test_rules` |
| The same number given twice after a power cut, with the same settings: taken for a contradiction, and nobody knew them any more: 1 of 30,000 lives of the model | new | `note.test.mjs`, `test_rules` |
| The number of a list of photos was saved by the frame itself while two places were in trouble; that could turn known settings into unknown ones for a while | new | `test_settings` `listed` |
| After an update from 1.2 or 1.3 over a worn sector the settings were lost in 39 of 400 frames; now in none of them | new | `versions.sh` |
| The task that saves had about 0.9 KB of its 8 KB of stack left, counted by hand from the compiled program. Now it has 12 KB | new | no test; `fw/sdkconfig.defaults` |

**Photo list, uploads.** The first five need a memory that is in trouble; none was seen on a real frame. `tests/on_old_code.sh` shows the first seven on 1.4.0 (rows "own" of `store5`, `board5`, `loader5`)

| What was wrong | In | Test |
|---|---|---|
| The list was lost with all eight pairs of its sectors in use: a change had got into only one sector of its pair, that one could not be read for a while after a restart, the frame wrote over this pair first, and the power failed there. 76 of 180,000 cases made for it; now none of 360,000 | 1.4 | `test_store3 half` |
| The same with only two pairs left: one sector damaged, the other unreadable for a moment, and the next record did not get in. 192 of 192 cases made for it; now none | 1.4 | `test_store3 last_two` |
| The list was lost right after the update from 1.2, without a power cut, over one worn-out pair: 5 of 22,848; now none | 1.4 | `test_store3 unwritten` |
| "Delete all" said that it was done although nothing of the old list could be read just then: later the deleted photos were back (1,184 of 7,566 cases made for it), or the list was lost (520), or the new list took no change any more; now none | 1.4 | `test_store3` `unseen`, `again`, `hidden`; `test_promises` `emptied` |
| "Delete all" on the slowest memory with one dead sector took longer than the watchdog waits: no answer, and a restart in the middle of it (22 of 34 cases; now none). After that it worked. The page gave up after 15 s, too; now it waits 40 | 1.4 | `test_promises` `slow_list` |
| The page was closed in the middle of an upload and opened again at once: "The frame does not answer", for its questions counted as the rest of the photo | 1.4 | `protocol.test.mjs` "a page that was closed in the middle of a block" |
| A damaged photo from a phone: the page showed the words of the decoder, which nobody can use | 1.4 | `pictures.test.mjs` "an iPhone photo that cannot be opened" |

**Tests and tools of our own that would have let something pass**

| What was wrong | Now |
|---|---|
| Eleven places in the tests asked the frame something and did not look whether it answered | An answer that nobody looks at does not compile any more |
| The observer of the lives passed with no life at all; three page tests went on without the message that they are about | Both fail |
| `git status` that fails counted as "nothing changed" | Counts as changed |
| The played original software let itself be reset while it was drawing, and nobody noticed; the played frame counted erased places twice; one observer of the page judged by the clock | Each of them fails now |
| Two of the 48 deliberate mistakes in the photo list went through unnoticed after the changes of this round | Two tests ask for them directly; all 48 are noticed (`fw/test/mutants.sh`) |
| The check of every erase compared with a look from an earlier frame of the same test | It looks anew at each start |
| Two browser tests still wanted to read what the page says to a frame of 1.4, though the played frames had become 1.5; a program of the fourth review and the comparison of the settings did not compile any more. The first complete run has shown all four | Repaired, and run again. The program and the pages were right |
| The licence notices, which both pages contain, still named the program of 1.4.0 in their heading. The first complete run has shown that too, but only after 45 of its logs, for the parts that ask for it came last | Made anew: one line of each page is different, nothing else. All logs are made with these pages. `tests/all.sh` asks for this before everything else now |
| Two commands of the test program had not followed the rebuild: damaging a place of the settings only hit an entry that no longer counts, and "the loader's records cannot be read" began after the program had asked them. Three tests of the round before waited in vain for a frame that does not know its settings, or its own state. The complete run has shown it | `bench.c`, which is in no release, follows the new storage and the new start. The three tests pass: the program does in all of them what it promises |
| The test of the photo page had never run on a frame that shows one of its own photos. With the owner's seven there it counted one of them as one that it had sent, and the next time looked at the pictures too early. Two tries on the frame ended early because of that, and put everything back | It counts only what it has sent, and waits for each picture. On the simulated board one of the photos there is on the screen now (`page-photos-sides.txt`) |
| One row of the tests on the old versions (`old-code-page5`) waited for one certain sentence on the screen of 1.4.0. On a slow computer that version goes another of its ways, and fails just the same | It looks for the way that 1.4.0 goes, in any of its forms |
| One step of the settings tests was red for two hours, and so the steps behind it did not run. Nobody had looked at the end of the log | All of them ran again on the final version; `tests/all.sh` ends with a list of what has not passed |

FIX5_REPORT_DONE
