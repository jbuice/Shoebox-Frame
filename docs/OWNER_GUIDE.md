# For the owner of the project

What only you can do or decide, how to look after the frames, and how to build, test and publish. For the people who use a frame there are [USER_GUIDE.md](USER_GUIDE.md) and [INSTALL.md](INSTALL.md).

## Still open, only you can do it
1. **Look at the test frame.** Are your photos there, in your order, and your settings? Then the copies of them on this computer can go: `~/.local/share/espenv/bin/python tests/owner.py forget FOLDER` for the newest folder, `owner-photos-1.5.1`,
   (it deletes only if the frame has everything that is in it), then `rm -r` for the older ones. `owner-photos-raw` is a copy of the whole memory of 2026-12-23, with your photos in it.
2. **Do not install on other frames** until the review of this version has said yes.
3. **Publishing: a clean copy, or the old repository?** Recommended is a new repository that gets only the files of today. The old one has two photos of your room and the address of the test frame in its history, also on GitHub, and git keeps that for good. Is the old one on GitHub private?
4. **The frame without its cable** (2 minutes, then an hour and a quarter of waiting). No test can do that. Set "every hour". Pull the cable, wait half a minute, press once: the picture changes in about 20 seconds. Wait two minutes, press again. Leave it for an hour and a quarter: it changes by itself.
   Then plug it in, press once, and run `~/.local/share/espenv/bin/python tools/picpak.py info`: `sleep.log` has one line for each time it was awake; the second number, in thousandths of a second, should be below 25000. Or run `tests/frame_back.sh unplugged`, which says what to do; it is the one step of the check of 1.5.1 that has not run, because nobody was at the frame.
5. **The button and the light**, cable out: short press = next photo; hold 2 seconds = the one before; hold 5 seconds = the info page. Can you read it?
6. **The picture:** brightness and colours as in the preview? Does the case hide what the cream edge shows? Send an upright photo: is its top where you expect it when the frame stands on its short side?
7. **The way in with the button held down** (cable out, hold the button, plug in, count to three, let go). It is the first thing the installer page asks for, and nobody here has tried it with a hand. Do not leave a frame like that without opening the page: it stays awake until its battery is empty.
8. **The installer page on Windows**, in Chrome and Edge, with one frame that still has its original software: copy, installation, photos, all the way back, and installation again. Only after that the other frames.
9. **The current**, with a power profiler or a good multimeter in the battery line. Expected: about 40 µA asleep (more than 60 µA is a fault), 0.03 to 0.11 mAh for one change of the picture. Until it has been compared with the original software nobody can say which one lasts longer.
10. **May four times 32 bytes be read from the upper half of the memory chip?** It says that it has 32 MB, we use and copy 16. If the upper half is real, the original software may keep pictures there when it has more than about 400; they are not in the copy, and "Delete all" does not reach them. Reading wears nothing, but it is not on the list of what may be done with your frame.

## For the family
Give them `web/picpak.html` and `docs/USER_GUIDE.md`. That page cannot install or remove Shoebox; you do that with `web/install.html`. Do not give away the project folder: `backups/` and the `owner-photos` folders hold what was on your frame.

**The copies of the original software** (`picpak-original-....bin`, `backups/`) belong to one frame each and can never be made again. Keep each one in two places. They are private.

## When a frame needs help
Open `web/install.html`, connect the frame, and follow it: it finds out what is on the frame, and offers going on, going back, or the rescue of a frame that does nothing any more. [INSTALL.md](INSTALL.md#when-something-goes-wrong) has all its messages. If a page has left a frame in its loader, a clock in the chip should start it again after about 12 minutes. **Do not rely on it, and do not just wait:** plug the frame in again right away, and let the page start it.
That clock is not running yet if the cable comes out, or the page is closed, before the page has set it and read it back (with the original software, and Shoebox 1.2 and 1.3), nor if the button was held down while the frame was plugged in and the page never found it. Such a frame waits until its battery is empty.
Never run `esptool erase-flash`: it fails half way and leaves the frame half wiped. Do not write a copy with plain `esptool` either.

On the command line `tools/ppflash.mjs` does the same with the same code, but only for the test frame: `node tools/ppflash.mjs info`, `backup FILE`, `compare COPY.bin`, `update`, `restore-stock COPY.bin`, `rescue COPY.bin --dead`.

## The test frame
It is a gift. So it gets **one short check for each version and nothing else**: one update, a few photos, one change of the picture, one sleep and one waking up. No faults on purpose, no repeated writing, no series of restarts, never a full erase. Everything else runs on simulated frames.
- `test-frame.local` in the project folder names it: `mac = XX:XX:XX:XX:XX:XX` and `copy = backups/FOLDER/stock_backup_1.bin`. It is not in git. Every tool refuses every other port (`tools/ttycheck.py`, `tests/test_port.py`).
- `tests/frame_back.sh` is the check. It saves your photos and settings first, and compares every byte at the end. If a step fails: `tests/frame_back.sh give-back`.
- **What the tests have cost its memory** since the first day, by a count that is partly an estimate; such chips usually bear 100,000 erasures of each sector. Whoever runs something on the frame adds it here.

| Up to version 1.5.1, 2026-12-25 | Erased sectors | At most for one sector |
|---|---|---|
| Settings (3 sectors) and receipt (1) | 1,259 and 44 | 476 |
| List of photos (16) | 22,632 | 1,519, that is 1.5 % |
| Places for photos (3,232) | 58,178 | 250 |
| Start records (2) | 405 | 308 |
| The halves for programs (768) | 24,849 | 194 |
| Radio data and settings of the original (65) | 122 | 30 |
| Drawings of the panel | 1,181 | |

One short check costs about 150 sectors, none more than 4 times, and 3 or 4 drawings. The frame's own change of the picture every hour erases four sectors of the list each time.

## Building it
Everything lives below the home folder:

| What | Where |
|---|---|
| ESP-IDF v5.5.7 and its tools: clone the tag with submodules, `IDF_TOOLS_PATH=~/esp/tools ./install.sh esp32c3` | `~/esp/esp-idf-v5.5.7` (`IDF_PATH`), `~/esp/tools` |
| Node.js 22, and `npm ci` in `web/` | |
| Playwright with Chromium, for the tests in a browser | `~/esp/pw` (`PLAYWRIGHT_DIR`) |
| gcc and Python 3 for the tests; Python with pyserial for the test frame | `~/.local/share/espenv` |
| Rust 1.100.1, only to build the HEIC decoder again (`web/heic-wasm/build.sh`) and for the texts of its licences | `~/esp/rustup`, `~/esp/cargo` |

```
fw/build.sh                      tests of the firmware, then the program -> fw/prebuilt/
fw/build.sh compare              two more clean builds have to give the same bytes
python3 tools/make_notices.py    licenses/NOTICES.txt, whenever the program or a package has changed
node web/build.mjs               web/picpak.html and web/install.html, which contain that program
tests/all.sh                     every test that needs no frame, in a few minutes
```
In this order. The same sources give the same bytes in whatever folder. The pictures in the documents: `node web/test/browser/shots.mjs FOLDER PHOTO...` and `node web/test/browser/install/shots.mjs FOLDER NAME...`.

## A release
1. A new number in `fw/version.txt`, and a paragraph for it in README.md, "Versions". A number is never used twice.
2. Build as above, commit, `tests/all.sh`: "ALL TESTS PASSED". Then `tests/frame_back.sh` once.
3. By hand what no program can see: both pages from a download folder on Windows, and every picture in `docs/`.
4. An independent review of this very version. The note "Not ready to install yet" in README.md goes only when it has said yes.
5. `tools/release.sh` puts `install.html`, `picpak.html`, `SHA256SUMS` and the text of the release into `dist/`. It uploads nothing.
6. Publish from a clean copy, never by a push from the working repository, for its history would go along:
```
mkdir ~/shoebox && git archive HEAD | tar -x -C ~/shoebox     # the files of today, without history
rm ~/shoebox/*BRIEF*.md                                       # notes between us, with the address of the test frame
cp test-frame.local ~/shoebox/ && cd ~/shoebox && git init -b main && git add .
python3 tools/privacy_check.py                                # has to say "0 findings"; test-frame.local is not added, only looked at
git commit -m "Shoebox"                                       # then: git remote add, git push, and a release with the files from dist/
```
