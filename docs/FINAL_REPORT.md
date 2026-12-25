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
