# Final round: version 1.5.1 (2026-12-25)

Three parts, one commit after each, all on `master`, nothing pushed. For J.T. and for the reviewer.

**In short:** the review's fixes are in, the repository is slim, both pages have the approved look, and the test frame runs the new version with its seven photos, their order and its settings as they were. One step of the short check on the frame has **not** run, because somebody has to pull the cable for it.

| Stage | Commit | Program `picpak_family.bin` | `picpak.html` | `install.html` |
|---|---|---|---|---|
| Reviewed 1.5.0 | `a0d4c74` | build `d7edcd813` | | |
| 1. Fixes | `82061e7` | `b48c137b9841ac81` | `094191e7f2bc3145` | `72fee9ee9a9f3c14` |
| 2a. Tests and documents removed | `da280dc` | the same | the same | the same |
| 2b. Test code removed from the product | `9bbb114` | `49c18a23dd71d507` | `62b02daea0d1990c` | `2e435ab8f4692369` |
| 3. The look | `11f6267` | the same as in 2b | `a28a016088f4698a` | `c78d9b8ddaef829e` |

These are the first 16 digits of each SHA-256. The files of the last line, which are the version to review, in full:
```
49c18a23dd71d5072e7f4346699cf20a65539eaf44189e3ed693fabe933ecd05  fw/prebuilt/picpak_family.bin   (build 705657b05, 300,464 bytes)
a28a016088f4698a4a58c2d2f575dd8c07e14cc5bc654ec547e5662f1d31d6d2  web/picpak.html
c78d9b8ddaef829e1d14d6deab139a53473fd95242921a70d72a3de46f29dd67  web/install.html
```
The program of stage 1 also called itself 1.5.1. It was never on the frame and never given away.

## Part 1: the findings of the review
| | Finding | Now |
|---|---|---|
| G1 | A frame with its original software has nothing that starts it again if the page stops in the first moments in the loader; documents named times that nobody had measured | The page does not begin a reset while it is hidden, and says before that it has to stay in front and the computer awake. No such times are named any more. The gap itself is still there, only shorter: it is under "Known limits" |
| G2 | The repair could be told to go on without any readable copy | The installer stops |
| G3 | A blank time beside "Daily" kept "Off" and the other choices from being saved | The time counts only for "Daily" |
| G4 to G6 | Three tests could pass or fail for the wrong reason | Corrected |
| R9 | Battery compared with the original software | **Open.** It needs a meter in the battery line |

Checked then: the firmware tests for parts, store, settings, trouble and versions, all tests of the pages, the browser stories for what had changed, and two more builds with the same bytes. The complete old test run was not repeated.

## Part 2: a slim repository
Lines of C, H, JS, MJS, PY and SH in git, without licences and the code of others:

| | Before (`82061e7`) | After 2a (`da280dc`) | Now | Target |
|---|---|---|---|---|
| Tests | 31,365 | 4,414 | **4,417** | about 4,000 |
| Product | 12,496 | 11,973 | **11,454** | toward 10,000 |
| of it firmware, pages, tools | 7,649 + 3,252 + 1,287 | 7,649 + 3,252 + 764 | 7,169 + 3,252 + 730 | |
| Together | 43,861 | 16,387 | **15,871** | |
| Files with code | 259 | 138 | 136 | |
| Files in git | 807 | 209 | 208 with this report | |

**Both targets are missed by a little.** The three parts of the product do not add up to the whole line, because the build scripts count as product too. What is left above 10,000 is mostly the list of photos (`store_core.c`) and the log of settings (`three_core.c`). Their formats are on frames already, and a search found no function in them that nobody uses. To write them anew for fewer lines would have been the riskiest change of the day, so I did not.

- **Nothing is lost.** The tag `pre-cleanup` and the branch `test-archive` have everything as it was. Both are only on this computer. To run an old test: `git worktree add ../archive test-archive`.
- **Kept:** the unit tests, one test for each realistic failure, the checks for same bytes, privacy and no network, and the short check of the frame. `tests/all.sh` runs everything that needs no frame, in about two and a half minutes.
- **Documents:** README, INSTALL, USER_GUIDE, OWNER_GUIDE, a DESIGN of one page, THIRD_PARTY and this report. What was still open for you is in [OWNER_GUIDE.md](OWNER_GUIDE.md#still-open-only-you-can-do-it). The three briefs that the reviewer needs are still in the project folder; they can go afterwards.
- **Removed from the program (2b):** the fault injection for tests, its command, its builds, and the options of the tools that only it needed. No feature and no step for a realistic failure.
- **Proof for 2b:** compared instruction by instruction, the modules for the store, the settings, the order of the photos, the protocol, the drawing, the position sensor and the USB link do not differ at all; the others differ only where a call to the fault injection was. The archived tests of the whole program (board, promises, waking, limits) also passed with the new source.

## Part 3: the approved look
- The styling of the branch `apple-look` on today's pages, with today's texts: blue #0071E3, the "Do not unplug" box amber, the questions for deleting and resetting with a red button, errors red with a mark, the fonts of the system and none embedded, dark mode.
- **Only looks:** seven lines of the scripts changed, for the ring that shows the progress and for the red button. No step, control or warning is gone.
- Measured: every text has a contrast of at least 4.6 to 1 (on the amber box 13.9, white on red 6.0). At 390, 820 and 1280 pixels everything one can press is at least 44 pixels high, and nothing is wider than the page.
- All 23 pictures in `docs/screenshots` and `docs/images` are new, made from the built pages with simulated frames.
- **The README note about the pictures is not in this repository** and never was. A script outside of it puts it into the copy for GitHub: `picpak_pending/publish_github.sh`, beside the project folder, in its part "Overlay". I did not change that script. **Take that part out, or run it with `OVERLAY=0`, before the next publishing**; otherwise it puts the note and the older pictures back.

## The short check on the test frame
Once, 19:17 to 19:21 UTC, after a rehearsal with a simulated frame. Before it: version 1.5.0, seven photos.

| Step | Result |
|---|---|
| Photos and settings saved to this computer | done, in `owner-photos-1.5.1` |
| Update through the photo page, 1.5.0 to 1.5.1 | 18 seconds; photos and order the same |
| The same after the update | **failed at first: the time zone was another one**, see below. Corrected, then passed |
| Three photos through the page, read back, deleted | every byte the same; order, settings and time zone as before |
| One change of the picture | one drawing, 18.5 seconds, the right photo |
| One sleep and one waking up without the cable | **not run**, nobody was at the frame: `tests/frame_back.sh unplugged`, about 4 minutes |
| Comparison at the end | seven photos, every byte, order, settings and time zone as before |

**The failure was in my check, not in the product.** The photo page gives a frame the time zone of the computer it runs on, as it should; my script did not put yours back. The rehearsal had missed it because it changed the program without the page. The script does it now, and your time zone is back on the frame.

The check cost the frame's memory 148 erased sectors, none of them more than 4 times, and 4 drawings. Since the first day:

| | Erased sectors | At most for one sector |
|---|---|---|
| Settings and receipt | 1,259 and 44 | 476 |
| List of photos | 22,632 | 1,519, that is 1.5 % of what such chips usually bear |
| Places for photos | 58,178 | 250 |
| Start records | 405 | 308 |
| The halves for programs | 24,849 | 194 |
| Radio data and settings of the original | 122 | 30 |
| Drawings of the panel | 1,181 | |

## Still open
1. The review of this version. Until then README.md says "Not ready to install yet".
2. The step without the cable, above.
3. The battery, with a meter (R9).
4. Both pages by hand on Windows. The installer with its new look has not been used on a real frame either.
5. The part "Overlay" of the publishing script, above.

# Last small round: version 1.5.2 (2026-12-25)
The final review of 1.5.1 said "go with fixes" and named three. These three, and nothing else. No frame was touched.

| | Finding | Now |
|---|---|---|
| 1 | At 1280 x 640 the warning "Do not unplug" was below the window during an update and an installation, and the installer could say 100 % while it was still checking | On both pages the amber warning is above the ring, and in a low window the ring is smaller. Measured all the way through an update and an installation at 1280 x 640, not scrolled: the whole warning is always in the window. Ring and window title stop at 99 %; when the check is done, the next screen comes |
| 2 | A half-typed time kept "Off" and the changes every few hours from being saved | Whoever leaves "Daily" with an incomplete time gets the saved one back, and can save. "Daily" with an incomplete or empty time is still refused |
| 3 | OWNER_GUIDE and DESIGN promised a restart after 12 minutes without conditions | Both say now, like INSTALL, when that clock is not running yet, that such a frame waits until its battery is empty, and that it has to be connected again right away |

- **The program on the frame** has the same sources as 1.5.1; only the version number is new, and with it the build number and the checksum.
- **Tests:** two new browser tests for the low window, one for each page, and the one for the time beside "Daily" goes further. With the photo page of 1.5.1 both tests of that page fail, as they should; the one of the installer was not tried with the old page. `tests/all.sh`: ALL TESTS PASSED, with 32 browser tests, and two more clean builds that give the same program.
- **Pictures:** three are new, the work screen and the two that name the version (`install_07_work.png`, `install_11_installed.png`, `install_13_ready.png`). The other eight of the installer came out byte for byte as before. No picture of the photo page shows what has changed, so those were not taken again.

```
f5c95f4382f664b30996c839c9ef3c6f410a5c0a139cbfc6186d9c95ea9da596  fw/prebuilt/picpak_family.bin   (build 7fa69bf37, 300,464 bytes)
dc0013352d0af4bcbf4aa4d24df1eb7a6845ddcbad81b5210dbdf0443e60b35e  web/picpak.html
3de2fe0bcc09d1746c9e516bb1d7992a19f4762ccdc7fd7ec615c7517e2d91be  web/install.html
```
**Still open:** the test frame has 1.5.1, and the short check has not run with 1.5.2. The rest of "Still open" above has not changed: the step without the cable, the battery with a meter, both pages by hand on Windows, and the part "Overlay" of the publishing script. README.md still says "Not ready to install yet"; that this goes is your decision.

# Last small round: version 1.6.1 (2026-12-26)
The independent review of 1.6.0 said "go with fixes" and named five new findings, H1 to H5, and one correction of the recovery instructions. Exactly these, nothing else. No frame was touched: simulated frames and the ordinary suite only.

| | Finding | Now |
|---|---|---|
| H1 | After a power cut inside the boot-chain writes, the wizard still said that the original software "is what starts on the frame" — on a frame on which nothing could boot | The installer now distinguishes a present factory half from a verified boot chain (an understood table and a startable program at 0). When the chain is not complete, the screen for an unfinished frame says instead that the frame may not start by itself, to keep it connected, and how to go on: Install or Restore, with this frame's saved copy; if disconnected, hold the button while plugging in and reopen `install.html`. Both actions stay. Stopping in that state gets the same warning, never "whenever you like", and the unplugged screen asks for the button to be held. The moment in which the table and the start program are written is now named on the screen. Two new single-cut browser checks — one cut in the table write, one in the start-program write — assert the truthful text and both exits: the finished installation, and the byte-for-byte way back |
| H2 | `tools/release.sh` stopped in a clean clone: both tracked pages carried the 1.5.2 provenance line in their notices | Both pages are rebuilt from the sources in this same change, and an ordinary test run now compares the tracked pages with a fresh build (`web/test/build.test.mjs`). `tools/release.sh` ran green on the final commit of this round |
| H3 | The power-cut and rollback claims went beyond the tests: a selector record torn at the final flip can read as confirmed, and the 36 KiB window is an address extent, not a time limit | The claims are corrected in place in FIX6_REPORT (marked "corrected 1.6.1"), INSTALL.md and README: the torn note is not promised to be ignored, the note is nowhere taken as proof of successful bring-up (the frame has to answer healthy, with usable storage), and the one-to-two seconds are an estimate |
| H4 | "Every PICPAK" and an unconditional byte-perfect restore promised more than was shown | The documents now say: both tested factory layouts and compatible ones; a frame with a disabled USB download interface never answers at all (unreachable, not an explicit refusal); going back is verified byte for byte except for listed worn-out places, and boot-chain sectors are never excused that way. The stale comment in `fw/main/board.h` tells the new truth |
| H5 | The automated radio/network audit covered the application; the loader, newly shipped since 1.6.0, was only inspected by hand | `check_no_radio.py --loader` runs the same audit against the loader's own reviewed library list (`fw/loader-libraries.txt`) in every build; its link inventory goes to `fw/prebuilt/loader-link-audit.json` and into the notice review (NOTICES.txt now names the loader and its libraries) |

- **Recovery instructions corrected** as the review's note for you says: if setup stops, reconnect promptly with the button held, reopen `install.html`, and use that frame's saved file to finish or restore — INSTALL.md's unplug table and Known limits, and README, say exactly that; no document sends anybody to the copyless repair for this any more.
- **The program on the frame** does the same as in 1.6.0; only the version number and a corrected comment in `board.h` are new, and with them the build number and the checksums.
- **Tests:** `tests/all.sh`: ALL TESTS PASSED, with the two new chain-cut browser stories, the tracked-pages comparison, and two more clean builds that give the same program, loader and table. (The suite's compare build stops before the link audits; both audits run in the full `bash fw/build.sh`, which produced the committed binaries — corrected 1.6.2.)
- **Pictures:** retaken where the version or a text shows; the others came out byte for byte as before.

```
d7dbf4d85e820333f8e42c9024ec2a8d7b94f133d52f253f22cd1f41e66161cf  fw/prebuilt/picpak_family.bin   (build c30fb0fc2, version 1.6.1)
17866da593c846516d337fc5680452e946f27ed6eb969b9237b4bada07c2ffec  web/picpak.html
cba7557a2f67bd2de717f832eb2b45dada86033ce50397fadc18f81022a6b4b5  web/install.html
```
**Still open, unchanged:** the first real installation of 1.6.x (supervised, on the new frame, after this review round); the short check on the test frame; the step without the cable; the battery with a meter (R9); both pages by hand on Windows; the Overlay part of the publishing script. README.md still carries the early-release warning, and nothing has been published; `tools/release.sh` ran green on this commit, so `dist/` holds the reviewable bundle, unpublished.

# Last fix round: version 1.6.2 (2026-12-26)
The review of 1.6.1 (`review_fix6b/out/ASTRA_REVIEW.md`) said "go with fixes": H2 and H5 closed, and it named what was still open in H1, H3 and H4. Exactly that, nothing else. No frame was touched: simulated frames and the ordinary suite only.

| | Still open | Now |
|---|---|---|
| H1 / H4 regression | An untouched simulated factory frame with a valid but unfamiliar partition table (storage moved) was told the story of an interrupted installation: "Stop here" claimed the start program was incomplete and that a saved copy was in the owner's files — zero files, zero writes | `situation()` tells the two apart by what every cut-off job really leaves behind (install and going back keep the receipt until the very end, the repair writes its note first): an alien table with nothing of ours is the new fail-closed state `unsupported`. Its screen says the layout is not supported, that nothing was written and no backup was saved, offers nothing, and never claims a file; stopping says "Nothing was changed". A frame with a really interrupted installation, its receipt on it, keeps install, restore and repair exactly as before. One focused unit test and one browser story assert both sides |
| H1, return to factory | A power cut at either chain erase during *going back* produced a generic reconnect screen with a single-press hint, not the held-button instruction: the direct chain-write path in `restore`/`rescue` never told the page | The direct path now announces `'chain'` before its first erase, exactly as a first installation does — and only when the chain really differs, so a 1.5.x frame whose chain never left is not alarmed. The reconnect screen then asks for the held button, and while the frame may not start by itself the conflicting "press the button once / it sleeps" hint is left out. A new browser story cuts the table write of going back and asserts the screen, then finishes byte for byte |
| H3 docs | The timing/coverage claims: the 124-moment power-cut sweep was credited to the real saved copies; the optional real-image test says "skipped" while Node counts a pass; the automatic-fallback promise and a comment at the final record flip were too broad | INSTALL.md's "What was tested" now says what runs where: the sampled sweep per synthetic active half, the real images only where `PICPAK_STOCK_IMAGES` names them, one selected cut each, and that a run without them must not be credited with them. The "goes back by itself" line before installation is qualified ("is built to go back… should even that not happen, this page can bring it back with your copy"), and the comment at `point()` in flasher.js now tells the truth: a first installation points at an already complete half, and a record torn at that flip is never taken as proof |
| H4 docs | The unconditional byte-perfect restore promise stood on the confirmation screen and in INSTALL.md's introduction to going back | Both now say: written back and compared byte for byte, with worn-out places in the picture memory as the one named exception, reported at the end |
| H5 note | FINAL_REPORT described the suite alone as running both link audits; the suite's compare build stops before them | Corrected in place: both audits run in the full `bash fw/build.sh`, which produced the committed binaries |

- **The program on the frame** does the same as in 1.6.1; only the version number is new, and with it the build number and the checksums.
- **Tests:** `tests/all.sh`: ALL TESTS PASSED, with the new unsupported-layout unit test and the two new browser stories (unsupported layout stops before the backup; chain cut during going back asks for the held button). The storage-error "Ready" screen the review notes under H3 (route storage/settings errors to a recovery screen, also on reconnect) is a UI-contract change beyond this round's scope and stays under Known limits.
- **Pictures:** retaken where the version or a text shows (`sure`, `sure-back`, `ready` carry new text); `save` and `second` came out byte for byte as before.

```
de654d54bfb90f28e0bfe075322c922565aa0857f93b9b6252d748cfc5830342  fw/prebuilt/picpak_family.bin   (build de8dfe6b9, version 1.6.2)
5e4f7427a1c246edc1fe038c7437a68e14dd372df475ae8f9fee3a8dd27f10ff  web/picpak.html
a1453f67a7fe11d5a0a00d4943498bab75d48bc822b535dad52847ffaedf6244  web/install.html
```
**Still open, unchanged:** the first real installation of 1.6.x (supervised, on the new frame); the short check on the test frame; the step without the cable; the battery with a meter (R9); both pages by hand on Windows; the Overlay part of the publishing script; the recovery screen for storage/settings errors on the ready step. README.md still carries the early-release warning, and nothing has been published.

# Last fix round: version 1.6.3 (2026-12-26)
The review of 1.6.2 (`review_fix6c/out/ASTRA_REVIEW.md`) said NO-GO for public use, with one blocker, and asked that the **class** behind it be closed, not the instance. This round does that with two invariants, each enforced in one place in the installer and each with a test, plus the review's smaller items. No frame was touched: simulated frames and the ordinary suite only.

| | Found by the review | Now |
|---|---|---|
| H1/H4 blocker | On a simulated frame whose unfamiliar layout keeps its **own factory data** in the very sector where a receipt would sit, the installer took those bytes for a damaged Shoebox note, told the story of an interrupted installation, and the recommended "Remove the note" erased that sector **before any backup existed**; "Stop" claimed a saved copy with zero files | Two closures, class and instance. **The class (invariant A):** nothing is written or erased on a frame — no note removal, no record fix-up, nothing — before a full copy of the frame has been saved and verified; the one exception is the resume of a real interrupted installation, proven by its own complete receipt naming this frame. One gate in `Installer.write()` holds this (every write and erase of the installer goes through it); any other state stops with a plain message that nothing was changed. Removing a torn note now first reads the whole frame into a file, which is saved and read back, and `clearReceipt` compares it before the erase. **The instance:** on a layout that is not understood, nonblank bytes at the receipt address are no longer evidence of a prior job — only a complete receipt counts — so that frame is `unsupported`: nothing offered, nothing written, no file claimed. A unit test drives the review's exact fixture (an extra factory-data partition at `0x4F000`, populated) and a forced `clearReceipt` through both closures; a second unit test drives the gate itself (torn receipt without a file: refused; with the checked file: only the note goes; Shoebox in both halves without a receipt: even an update is refused before its first write); the browser story runs both unfamiliar layouts and both choices to the end, with identical flash |
| H3 moderate | With `store: 'error'`, and separately with `settings_ok: false`, the page warned, still offered Gift, and said "Your frame is ready" | **Invariant B:** "Your frame is ready" and the step for a new owner are offered in one place only (`finished()` in install.js), and only when the frame reports healthy storage and settings. Otherwise a screen of its own says what the frame said, what is wrong, and what to do (the photo page), and neither Gift nor Ready appears — also on the reconnect path, which goes through the same place. One browser story asserts both error kinds end on that screen, with Shoebox running and no gift/ready screen on the path |
| H3 minor | The first-install power-cut sweep checked settings but not the two generations on cut runs | The sweep now asserts, at every sampled cut, exactly the two pairs the review measured: settings generation 2 with list 1 (the trial ran), or 1 with no list yet (a torn final selector) — and nothing else. `FIX6_REPORT.md`'s bring-up claim is corrected in place and no longer contradicts INSTALL.md |
| H4 minor | The restore confirmation and guide named only picture memory as what can stay different, though a worn sector can also keep Shoebox's settings or receipt from being erased | The confirmation screen bullet and INSTALL.md now name both: a picture place that refuses its bytes, and something small of Shoebox (settings or note) that cannot be erased; either is reported at the end, and the original software uses none of those places |

- **The program on the frame** does the same as in 1.6.2; only the version number is new, and with it the build number and the checksums.
- **Tests:** `tests/all.sh`: ALL TESTS PASSED, with the two new/extended unit tests (the write gate; the populated factory-data fixture), the generation assertions on every sampled cut, and the two new browser stories (torn note: file first, then the note; storage/settings error: not called ready). The known limit that remains is honest: the page cannot see past the frame's own answer.
- **Pictures:** retaken where the version or a text shows (`sure-back` carries the new wording); `held`, `save` and `second` came out byte for byte as before.

```
b0eb8aee0656a4f94973d68bb83939b63edb2062a9b5cf1077fbc99534530f84  fw/prebuilt/picpak_family.bin   (build 2baee2424, version 1.6.3)
34342c0c82898993d87854c21aab37da23fda2666e36c39163ab4c67e3ff7e1a  web/picpak.html
16621659250d9d5a1d9c973337021f04d0b236286e82edf373742fba2d5b95d2  web/install.html
```
**Still open, unchanged:** the first real installation of 1.6.x (supervised, on the new frame); the short check on the test frame; the step without the cable; the battery with a meter (R9); both pages by hand on Windows; the Overlay part of the publishing script. README.md still carries the early-release warning, and nothing has been published.

# Last fix round: version 1.6.4 (2026-12-26)
The review of 1.6.3 (`review_fix6d/out/ASTRA_REVIEW.md`) found **no release blocker** ("GO WITH FIXES") and named three remaining items. This round fixes exactly those three, as the review describes them, and nothing else. Simulated frames and the ordinary suite only; no frame was touched.

| | Found by the review | Now |
|---|---|---|
| H1/H4 moderate | Stop could still invent a backup: with the synthetic factory partition moved into the **settings space** (`0x4C000`, 16 KiB, first page populated, receipt sector blank), both tables valid, the wizard diagnosed a damaged note, offered restore, and Stop said the boot program was incomplete and "your copy of it is in your files" — with zero files (no new erase: zero writes, identical flash, the original booted) | Two changes, one per layer. **installer.js** no longer treats arbitrary nonblank settings bytes as evidence of prior use: with no recognized layout, no complete receipt naming this frame, and no Shoebox program in either half, the frame is rejected (`unsupported`/`unknown`, nothing offered, nothing written) instead of a damaged note being inferred. **install.js** never infers a saved file from boot uncertainty: the "Not finished yet" text names "your copy … in your files" only where one is known — the complete note on the frame, or the copy in the page's hand. The wider fixture joined the existing refusal unit test and the unsupported-layout browser story (three layouts now, each through both choices); the genuine cut tests, which must keep their recovery, stay green |
| H4 minor | The restore confirmation and INSTALL.md now name settings and the receipt, but say the original uses **none** of the affected places — an assurance that holds for Shoebox metadata, not for factory pictures (in wear replays the original booted with a different picture sector) | Both use the completion screen's distinction, word for word: "The original software can still start. A picture may be damaged. It does not use leftover Shoebox settings or notes." |
| Minor regression, test-frame CLI only | `tools/ppflash.mjs` accepted `clear-receipt` without a file and called `clearReceipt()` with none; the write gate refused safely (`no-backup`, zero writes), so the command could never succeed | `clear-receipt` now requires `BACKUP.bin`, a copy of the frame as it is now, and passes it through; `clearReceipt` compares it with the frame in full before the one-sector erase. The guard itself is unchanged, as the review asked |

- **The program on the frame** does the same as in 1.6.3; only the version number is new, and with it the build number and the checksums.
- **Tests:** `tests/all.sh`: ALL TESTS PASSED, with the wider fixture in the refusal unit test and in the browser story. The two invariants of 1.6.3 (the one write gate; ready only on the frame's healthy answer) and all cut sweeps are unchanged and green.
- **Pictures:** retaken where the version, the build or a text shows (`sure-back` carries the new wording); `welcome` and `why` came out byte for byte as before.

```
8ef4fae875139cfb26b0b05abc88cc88537707fea4aff2c4f0a5c1f6ba656a20  fw/prebuilt/picpak_family.bin   (build 188468920, version 1.6.4)
ef70acf1b7440ef4f8c1058ecef49e85120fd83f6987ff7c7892022c28f0134d  web/picpak.html
77462411a9568e15becca06797f3448890f380786cf2408a768adc0538523cb6  web/install.html
```
**Still open, unchanged:** the first real installation of 1.6.x (supervised, on the new frame); the short check on the test frame; the step without the cable; the battery with a meter (R9); both pages by hand on Windows; the Overlay part of the publishing script. README.md still carries the early-release warning, and nothing has been published.

# Installer round: version 1.7.0 (2026-12-27)
J.T. did the first real install himself (Windows laptop, new frame), found the flow "super clunky", and approved a new one (2026-12-26): **Connect → Back up → Install → Done**, four screens plus the browser's own port picker, and **one** saved copy on the local computer instead of two. This round carries that out in `install.html`/`install.js` and the words around them — the flow and the words, not the safety rules. `installer.js`, which holds the write gate, is untouched. Simulated frames and the ordinary suite only; no frame was touched. The full before/after (screens and clicks, what moved where, why the invariants still hold) is in [INSTALLER_REPORT.md](INSTALLER_REPORT.md).

| | 1.6.4 | 1.7.0 |
|---|---|---|
| Screens that ask for something | 10, then "ready" | 4: Connect, Back up, Install, Done |
| Clicks (page + browser windows) | 14 | 7 |
| With the frame | the hold-the-button dance, first thing | plug in, one press (the hold way appears on the same first screen only if the frame is not found or not answering) |
| Files to save | two, the second by hand | one, verified by the page itself through the same handle ("Checking the saved copy…") |

- **What went where:** welcome and both connect screens became one screen with two moods; "your frame has its original software" became a line in the reading text (the screen stays for the repair way, where it is news); "Read the frame" starts by itself (reading changes nothing); the second-copy screens are gone, and the USB stick is optional advice on the Done screen and in INSTALL.md, never a step; "Shoebox is on your frame", the gift question and "ready" became one Done screen with "Open the photo page" and a small gift link. Every screen that was only a "Go on" click is gone.
- **The one widened rule:** the simple way catches an original-software frame right after the person's press, as the old last-resort screen did — on a first visit the choice in the picker counts as the press, since that software's socket is only on for seconds after waking. DESIGN.md rule 5's exception now names the connect step, the first screen says before the press what can happen to the picture, and the test world holds the same bounds as before.
- **Invariants:** A (nothing written or erased before a saved and verified full copy; the one gate in `Installer.write()`) and B (Ready/Gift only on the frame's own healthy answer; the one place in `finished()`) are unchanged in place and asserted by the same stories, rewritten for the new paths; every 1.6.x cut and refusal story is green against the new flow.
- **The program on the frame** does the same as in 1.6.4; only the version number is new, and with it the build number and the checksums.
- **Tests:** `tests/all.sh`: ALL TESTS PASSED. New stories: the four-screen happy path (exact order, no removed screen, the first screen was enough), the gift step from Done, the hold mood as second try; the saving, wrong-frame, foreign-chip and sleep stories were rewritten for one copy and the new first screen.
- **Pictures:** retaken; `held`, `why`, `second` and `installed` are gone with their screens, `done` is new; README's grid and INSTALL.md (step by step rewritten to four steps) show the new set.

```
24d74f0ce1629c009fd1c80b8acc15ffa550d103f3b5521b457577e69cd3304c  fw/prebuilt/picpak_family.bin   (build 42f56ec9a, version 1.7.0)
b9e8124711868f1de7ad6d32d843f87f2e27e0383189306d8179c54dcd711ccc  web/picpak.html
d3a9ec96e01d8a8c6b17f9959a9ca60b0e2ebccbb2db070536d936501f46b53a  web/install.html
```
**Still open, unchanged:** the first real installation (supervised, on the new frame); the short check on the test frame; the step without the cable; the battery with a meter (R9); both pages by hand on Windows; the Overlay part of the publishing script. README.md still carries the early-release warning, and nothing has been published.
