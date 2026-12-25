# Developer notes

What must always hold, the formats in the flash, and why it is built like this: [DESIGN.md](DESIGN.md). Read that first. This file has the rest: where things are, how to build and test, what is known about the hardware.
The USB protocol is in [PROTOCOL.md](PROTOCOL.md), making a release in [RELEASE.md](RELEASE.md).

## Layout
| Path | What |
|---|---|
| `fw/` | the firmware (C): `main/`, `build.sh`, `version.txt`, `prebuilt/` (the program that both pages contain, with `manifest.json`, `link-audit.json` and `SHA256SUMS`), host tests in `test/`, the simulated board in `test/board/` |
| `web/` | the two pages: `src/`, and `build.mjs`, which makes one file of each: `picpak.html` (photos, settings, updates) and `install.html` (backup, installation, update, going back, rescue). `assets/` (HEIC decoder, weights of the face finder), `heic-wasm/` (its Rust wrapper), `test/` |
| `tests/` | what needs both, the tests on older versions, and the scripts for the test frame |
| `tools/` | for the test frame: `ttycheck.py`, `picpak.py`, `pp_session.py`, `ppflash.mjs` with `serialport.mjs` and `bridge.py`, `catch.sh`. For the logs: `evidence.py`, `mask.py`. For a release: `make_notices.py`, `privacy_check.py`, `public_copy.sh` with `not_public.txt`, `release.sh`. And `battery_estimate.py` |
| `docs/` | for users: `INSTALL.md`, `USER_GUIDE.md`, `RESTORE.md`. For developers: this file, `DESIGN.md`, `PROTOCOL.md`, `RELEASE.md`. `evidence/`: the logs of the tests |

## What you need
All of it lives below the home folder, and nothing needs administrator rights.

| | Where | For |
|---|---|---|
| ESP-IDF v5.5.7 with its tools | `~/esp/esp-idf-v5.5.7` (`IDF_PATH`), `~/esp/tools` (`IDF_TOOLS_PATH`) | the firmware. The tests also compile parts of its sources for the computer: the loader's functions, and the settings storage that older versions used |
| Node.js 22 | `cd web && npm ci` | the pages: esbuild and esptool-js |
| Playwright with Chromium | `~/esp/pw` (`PLAYWRIGHT_DIR`) | the browser tests. On a computer without Chromium's system libraries they find unpacked packages in `~/esp/debs` |
| gcc, Python 3 | | the host tests |
| Rust 1.100.1, and the crates of `web/heic-wasm` | `~/esp/rustup` (`RUSTUP_HOME`), `~/esp/cargo` (`CARGO_HOME`) | to build `heic.wasm` again, and for the texts of the licences. The one of the face model is looked for in `~/esp/dl/yunet/LICENSE` |
| Python with pyserial | `~/.local/share/espenv` (`PY`) | the test frame. And `tests/test_port.py` and the part `tools3` of `tests/on_old_code.sh`, which run with the `python3` of the computer: if that one has no pyserial they say NOT RUN |

ESP-IDF gets there as Espressif describes it: the tag v5.5.7 of its repository with all submodules, then in it `IDF_TOOLS_PATH=~/esp/tools ./install.sh esp32c3`. `fw/idf.sh` is its `idf.py` with these two folders.

**Pinned:** ESP-IDF by commit, and its compiler esp-14.4.0_20261030 (`fw/build.sh` checks both); Rust 1.100.1 (`web/heic-wasm/rust-toolchain.toml`) and its crates (`Cargo.lock`); npm packages (`package-lock.json`); the face model by
SHA-256 (`web/tools/convert_yunet.py`). `web/heic-wasm/build.sh check` builds `heic.wasm` again and compares. No prebuilt file is a flash image: there is only the program, no loader, no partition table.

## Build
```
fw/build.sh              host tests, clean release build -> fw/prebuilt/, radio check
fw/build.sh compare      two more clean builds in other folders must give the same bytes
fw/build.sh bench        two programs for tests: with fault injection -> fw/build-bench/, one that crashes at once -> fw/build-bad/
tools/make_notices.py    licenses/NOTICES.txt; needed whenever fw/prebuilt/ or the packages have changed ("check" only compares)
node web/build.mjs       web/picpak.html and web/install.html
```
In this order: the pages contain `fw/prebuilt/`, refuse a program that does not match its manifest, and contain the licences. The same sources give the same bytes in whatever folder they are built.

## Tests without a frame
`tests/all.sh` runs all of them, three at a time, or four with ten processors or more. The parts of version 1.4.0 took four hours altogether, one after the other. Everything below can be run alone.
```
tests/all.sh [FOLDER [PATTERN]]           everything, or the parts whose name fits the pattern, each with a log in FOLDER. --list: the names

fw/test/run.sh [PART ...]                 parts: those of the firmware that need no hardware, with address and undefined-behaviour checks, and the whole firmware on the simulated board. store, settings, trouble: the three below. --list
fw/test/run_store.sh                      the photo list, places, rounds. run_store.sh lives FROM TO: more random lives of these alone (test_invariants.c)
fw/test/mutants.sh [WORD]                 do these tests notice mistakes? The program with one mistake in it, in 48 ways, and a test has to fail for each of them
fw/test/settings_mutants.sh [WORD]        the same for the tests of the settings, in 34 ways: how an entry, an undecided cell and a reading that fails are told apart, and what the frame remembers
fw/test/settings.sh [all]                 settings, trial and confirmation: part by part, random lives, and the program beside the model of its rules. all: takes hours
fw/test/trouble.sh [all]                  the settings with one of their three places in trouble, or two, or all: at each access, in every way, for a while or for good
fw/test/model/run.sh [long]               the rules of the settings log alone (`DESIGN.md`, section 3), on a flash memory that is only a drawing of one: random lives, one place dead or hardly readable, and 31 of its rules left out, one at a time. Nothing of our program is in it
fw/test/board/build.sh PROGRAM            the simulated board as a program: PROGRAM tells all stories, PROGRAM NAME one of them. STORY=test_promises.c: another file with stories
fw/test/board/observer.sh                 random lives with faults, judged from outside: also lives that begin in 1.2.0, 1.3.0 or 1.4.0, and lives of 1.3.0, in which it has to find something
fw/test/board/versions.sh [COMMIT]        this version, 1.4.0 and this one again, one after the other on the same frame: what does each of them make of the memory that outlives a restart? (test_versions.c)
tests/lives.sh [HOW MANY|FROM-TO|named] [early]   more random lives (fw/test/board/test_chance.c), 240 if nothing is said; and those that a review has named, each with the end that it has to have. early: many starts come to grief in their first tenth of a second
fw/test/board/broken.sh [NAME ...]        does the judge of these lives notice a broken promise? The firmware with one spoilt line, in 54 ways, and the judge or a story has to find each of them

web/test/run.sh                           the pages without a browser: installer, update, note, protocol, texts of the guides; a power cut at every step that writes
web/test/settings.sh [TIMES]              do the pages read the settings as the frame does? `note.js` beside `three_core.c` and beside the model of its rules, at moments by chance in random lives: 150000 areas, or TIMES as many
web/test/browser/run.sh [NAME ...]        both pages in Chromium with simulated frames. fake.mjs, install.mjs, install_cuts.mjs, luck.mjs, chance.mjs, update.mjs and so on: each says at its top what it is for
                                          PART=2/9 before one of these two: every ninth test, beginning with the second one. tests/all.sh runs them in such parts
node tests/served.mjs                     both pages from a web server, as on GitHub Pages: they ask for nothing but themselves

tests/whole_life.sh [WHICH ...]           one flash image goes through everything: installed by the library of the pages, run by the real firmware with the real loader's functions, updated, taken back. Some begin with 1.3.0 or 1.4.0, installed by the pages of that version
tests/migration.sh [COMMIT]               an update from an older version in the middle of a round, both programs on the simulated board
tests/simulated.py [-release] [PART ...]  tests/device.py on the simulated board: all of its parts but keep and page (device.mjs, below, is for that) and drift, which needs a real clock. A real frame gets three of them
tests/test_owner.py [COMMIT]              tests/owner.py on the simulated board: somebody's photos saved from an older version, taken away and put back
tests/test_interrupted.py [PART]          tests/interrupted.py and tests/left_alone.py on the simulated chip; broken_updates_N and broken_original_N let the N-th command to the frame fail
tests/erases.py [PART ...]                how many sectors of the flash the short check of a frame erases, part by part, counted by the simulated board
PY=tests/simulated_bridge.py node web/test/browser/device.mjs photos       the photo page in Chromium with the whole firmware
node web/test/browser/board.mjs [PART ...]                                 the same while something is wrong: calm, lost, unread, settings, picture, cable, erase, row

tests/on_old_code.sh [PART ...]           the tests for the findings of five reviews: each has to fail on the version that was reviewed, for the reason of the finding. Those of the fifth review have to pass on today's code, those of the fourth on 1.4.0 and those of the first three on 1.3.0, which answered them. --list
tests/reviewer_probes4.sh [NAME ...]      the programs of the fourth review, on 1.3.0 and today, both results side by side. They are not in the project: PROBES and PROBES3 name the folders. --list. The last line names those for which a test of this project stands in
tests/reviewer_probes5.sh [NAME ...]      the same for the fifth review, on 1.4.0 and today, with the random lives that it names. PROBES4 is the folder
tests/test_*.py, tests/test_judge.sh      the tools and scripts themselves: which port may be opened, the logs, the privacy check, a release, this documentation, what counts as "fails on the old code"
tests/test_elsewhere.sh                   what they say on a computer that lacks something: pyserial, ESP-IDF, the history of the project, the reviewer's programs
```
- **A test that has not run is not a test that has passed.** Without the history of the project, the reviewer's folders or the sources of ESP-IDF a script says "NOT RUN" or "NOT TESTED", and `tools/evidence.py` takes that for no success, however the script ends.
- **On old code** a crash or the time limit shows nothing: `tests/old/judge.sh` wants the words of the finding, from `tests/old/earlier.txt`, `tests/old/round5_*.sh` and, for the fourth review, from the tables of version 1.4.0.
- **A test that nobody starts has not passed either.** `tests/all.sh` has to start every one, by itself or through another script; `tests/test_evidence.py` looks for new files and new parts that are left out.
- **Random tests** print the seed of a life that failed, and the same seed gives the same life. What each of them allows and what it watches is at the top of its file.
- `SLOWFLASH=1`: the simulated flash chip is as slow as the data sheets of such chips allow at most (0.4 s to erase a sector instead of 35 ms).
- **Pictures:** `web/test/browser/install/shots.mjs FOLDER [NAME ...]` makes one of every screen of the installer page, `web/test/browser/shots.mjs FOLDER PHOTO ...` those of the photo page for README.md and USER_GUIDE.md. In `docs/` are only the ones that a document shows.

**Memory.** All scripts that start compilers, simulations or browsers share the limits in `fw/test/limits.sh`: so many at a time as `PICPAK_JOBS` says (8 at most if it says nothing), 3 GB of addresses each, and one build of the firmware at a time on the
whole computer. On 2026-12-23 some eleven builds with 34 compilers each ran at once, wanted 14 GB, and the session was killed. Programs with the address sanitizer always *reserve* about 20 TB of addresses, which is not memory; they have the
sanitizer's own limit instead (1 GB in use).

### Logs
`tools/evidence.py` runs a command and writes its log: what was run, with which program and which pages (checksums), on what, at which commit, how it ended. `tests/all.sh` and `tests/frame_back.sh` do that for each part.
```
tools/evidence.py list       docs/evidence/fix5/MANIFEST.md and MANIFEST.json: all logs of this version
tools/evidence.py check      is one missing, changed, failed, from another program or other pages, or made with changes that nobody has committed? And in the working
                             repository: does the report have numbers in its two tables that no log has? (A public copy has no such report, and then it says so)
```
Every log goes through `tools/mask.py` before it is written: no address, no home folder, no name of a frame. `tools/privacy_check.py` looks for such things in all files of the project.

## The simulations
They prove nothing about the hardware, and their results never count as results of a frame. Each model is only as good as what is known about the panel, the flash chip and ESP-IDF.
What they cannot show: an interrupt that comes in the middle of something (a task runs until it waits), how long something really takes, anything electrical, how a flash chip or a panel ages, and what the serial driver of Windows does.
The random lives are there to find mistakes. They have far more trouble in two weeks than a frame has in years, and many kinds of it at once, so "none of 240" and "one of 2,000" are no probabilities for a real frame. A life that has failed once is kept by its number (`NAMED` in `tests/lives.sh`).

**The simulated board** (`fw/test/board/`) is the complete firmware except the USB driver and ESP-IDF itself, compiled for the computer: every task, the real settings and photo code, on a simulated flash chip, panel, battery, button, USB plug, clock and
deep sleep (`board.c`). Time is simulated, so a day takes a moment.
- The flash is as unkind as a real one: a write or an erasing that a power cut ends in the middle leaves some bits done, some not, and cells that read differently each time; a worn sector refuses erasing, too. What nobody has measured is
  tried in both ways: whether a cell that was programmed only half is firm after it has been programmed once more.
- `test_board.c`: stories, each with one thing that goes wrong. `test_promises.c`: the rules of `DESIGN.md`, told so that they also run on 1.3.0. `test_wake.c`: waking up, crashes and time awake; they also run on 1.4.0, which fails in them. `test_limits.c`: what this firmware does not promise, and how far that reaches, in numbers. `test_observer.c` and `test_chance.c`: random lives.
- `serve.c` with `tests/simboard.py` puts it behind a simulated serial port, for `tests/simulated.py`, and for a real browser (`tests/simulated_bridge.py` in the place of `tools/bridge.py`).
- `loader.h`: the start records and both halves of the flash as they really are, with the functions of ESP-IDF that the loader consists of. Only `tests/whole_life.sh` uses it; otherwise the loader is a few lines in `board.c`.

**The simulated chip** (`web/test/helpers/sim.mjs`) is the other side: the flash with the rules of the loader, and ESP-IDF's own functions as the judge of that (`web/test/loader.test.mjs`). `simport.mjs` is the port to it, on which `tools/ppflash.mjs` runs unchanged, and in the
browser tests both pages talk to it. The program on it is a stand-in that answers like ours, and keeps its settings in the format of its version. For 1.5 `web/test/note.test.mjs` compares that with `fw/main/three_core.c`, byte for byte,
and what `note.js` reads with what the program says, also in places that were damaged by chance; `web/test/settings.sh` does the latter with many more of them.

## The test frame
Everything that opens a real port works with one frame only: the one that is named in the file `test-frame.local` in the project folder.
```
mac = XX:XX:XX:XX:XX:XX
copy = backups/FOLDER/stock_backup_1.bin
```
`mac` is its address, which is also the serial number of its USB port (on Linux: `ls /dev/serial/by-id`). `copy` is the full copy of its original software, made before Shoebox came onto it. The file is never in git: both belong to somebody. Without it
every program refuses to open a port, and nothing else can name a frame, no option and no variable.

All programs open the port through `open_port` in `tools/ttycheck.py`, those in Node.js by way of `tools/bridge.py`. It locks the port, so that a second program is refused, and looks at the open port itself, not at its name. If that is not the test frame, or
anything else goes wrong, it is closed again before one byte is sent (`tests/test_port.py`).

**It is somebody's present, so it gets one short check for each version and nothing else:** one update, a few photos, one change of the picture, one sleep and one waking up, and everything of the owner's compared. Whatever wears a frame, breaks something on purpose, cuts writes off or repeats
itself is for the simulated board and the simulated chip. The programs refuse it on a real frame before they open its port (`only_simulated` in `tools/ttycheck.py`; `tests/test_device.py present` checks that). [evidence/device-erases.md](evidence/device-erases.md)
counts what the frame has had to bear so far. Whoever runs anything on it adds a row there.
```
tests/frame_back.sh                                the short check, with a log for each step. It saves the owner's photos and settings first, leaves them on the frame, and compares them after the update and at the end.
                                                   NUMBER: go on with that step. unplugged: only the step that needs a person. give-back: only give the owner everything back. --list. OWNER, STOCK, OUT: the folder for the photos, the copy, the logs
$PY tests/device.py page rotation unplugged        three photos through the photo page, which are deleted again; one change of the picture, the next one that the frame has planned if it comes within ten minutes; one sleep, and one waking up without the cable
$PY tests/owner.py save FOLDER                     the owner's photos and settings: save, empty, usable, tidy, restore, forget
$PY tests/interrupted.py ours COPY.bin             our software runs again, whatever has been left on the frame
node web/test/browser/device.mjs photos            the photo page with the frame; "update" as well
node web/test/browser/install_device.mjs           the installer page with the frame, and a person who does what is on the screen: read, update
node tools/ppflash.mjs info                        the flash, with the code of the installer page: also install, update, restore-stock, rescue, compare, backup. Its help says more
$PY tools/picpak.py info                           the commands of the protocol, one by one
tools/catch.sh                                     waits for the frame and holds it in its loader: for the original software, which switches USB off after some seconds
```
- **Sleeping and waking up** needs a person, because the release program does not sleep while a computer is connected: they pull out the cable, press the button once and plug it in again, when `unplugged` says so. If nobody comes within five minutes it says NOT RUN, and the other steps go on. It looks at what the frame has
  written down about those minutes. It shows nothing about a sleep of hours, and measures no current. Everything else about sleep is tested on the simulated board.
- Every part of `device.py` puts photos, order, settings and time zone back and compares all of it with the state before, also when it fails. `rotation` changes nothing that would have to be put back.
- **Destructive ones ask for it by name,** also on the simulated chip: what replaces the whole memory (`interrupted.py original`, `install_device.mjs back` and `first`) wants `--erase-everything-on-the-frame` and a frame without photos. `device.py full`, `rounds` and
  some more run only on an empty frame. **`ppflash.mjs` does not ask:** `restore-stock` and `rescue` write the whole memory above the table, `install` and `repair` begin a new list of photos, and none of them looks whether there are photos on the frame.
- What they read from the photo area is kept in a folder that only this account can read, and removed at the end, also after a failure. (Not if the test program is killed: then look for `picpak-*` in `/dev/shm` or the folder for temporary files.)
- `ppflash.mjs ... --cut ADDRESS:PART` resets the simulated chip in the middle of a write, on purpose. A real frame is refused.
- **An older version on the frame again,** to repeat the update from it: 1.4.0 does not stay on a frame that has had 1.5, nor 1.3.0 on one that has had 1.4 or 1.5 (`RESTORE.md`, "An older version of our software"). So first the original software (`ppflash.mjs restore-stock COPY.bin --stay`), then the *old* tools install the old version:
  `git archive 0b73c45` (1.4.0) or `v1.3.0` into a folder of its own, a copy of `test-frame.local` (for 1.4.0), a link to `web/node_modules`, and `node tools/ppflash.mjs install COPY.bin` there. (Done like this on the test frame between the rehearsals of version 1.4.0. It writes the whole memory, so it is nothing for a frame that is to be spared.)
- `fw/build-bench/` and `fw/build-bad/` are only for tests, and not for a real frame any more. A bench program says `bench: true` in INFO, and the pages show that.

**Measured, not tested:** what the design depends on and no data sheet says clearly enough was measured on this frame, once, with the programs in `tests/measure/`: `panel_in_loader.mjs` (the panel while the chip is in its loader), `loader_watchdog.mjs` (the
watchdog of the chip there) and `sleep_watchdog.py` (the same while it sleeps). They write nothing to the flash. The logs, and what depends on each: [evidence/measured](evidence/measured/README.md).

## Hardware
ESP32-C3 rev 0.4, a flash chip that says it has 32 MB, 400×300 BWRY panel. Pins are in `fw/main/board.h`.

**Nothing of ours reads, writes or erases above 16 MiB,** neither the program nor the pages nor the tools. That is a safety rule: the commands that they use have addresses of 24 bits, so a higher address would begin at 0 again and hit the lower half.
Whether the upper half is memory of its own has not been measured. The partition table of the original gives its pictures the room up to 32 MiB. If there are any above 16 MiB, they are not in the owner's copy, and they stay where they are.

All of this was seen on one frame:
- **No USB power detection.** Deep-sleep wake-up works only on GPIO0–5. GPIO2 is the button and battery divider, 3 and 4 the SPI bus, 5 the motion sensor. GPIO0 and GPIO1 were probed with USB connected: both simply follow the chip's own pull-up and
  pull-down, so nothing drives them. (A charger status output that only pulls low *while* charging would look the same once charging has ended; the cell was at 4.1 V.) Hence "plug in, press the button once".
- **The case covers the edge of the screen**: 8 to 11 pixels left and right, about 10 at the top, measured on a photo. `EDGE` in `web/src/crop.js` is 10: "Whole photo" stays inside, and the preview draws the case.
- GPIO2 carries the button (active low) and the battery divider (×1.45), so the voltage is only measured while the button is up.
- Setting DTR low while RTS is high resets the chip. Open the port with both lines high. A reset during a flash write is harmless for the chip: its loader reads "invalid header: 0xffffff7f" until the flash has finished, then starts.
- The original software switches USB off a few seconds after its start and sleeps; only the button brings it back.
- `erase-flash` must never be used; the stub loader corrupts large transfers. Everything here uses the ROM loader and checks MD5.
- The original loader (ESP-IDF v5.5-1) supports rollback: a program whose record says NEW gets one try. That is why the original software comes back by itself after a first installation that does not work. Seen on the test frame with a program that crashes at once, installed with an earlier build of version 1.4.0; not repeated since, because it wears the frame.
- Never set `RTC_CNTL_FORCE_DOWNLOAD_BOOT`: it survives a reset, and with a battery connected the frame stays in the loader.

Nobody has measured the current that a frame needs, with our software or with the original one, and nobody has compared the two. `tools/battery_estimate.py` calculates from measured times and *assumed* currents, and prints all of them with its result.

## Installation
Our program runs under the **original** loader and partition table, which are never written. What is where in the flash, what each job does and what can be done when something has gone wrong: [RESTORE.md](RESTORE.md). The rules: `DESIGN.md`, sections 1, 4, 5 and 7.

| `web/src/` | |
|---|---|
| `approach.js` | the way to a frame and back: it has to hold still and to say that its program works, before it is taken into its loader (LOADER in the protocol); and afterwards, what has become of it |
| `flasher.js` | reading and writing, and the update. This is all that the photo page contains. `md5.js`: the loader can say the MD5 of any part of the flash, and this is the other side of the comparison |
| `installer.js` | what only `install.html` and `tools/ppflash.mjs` have: the copy, the first installation, an update that erases the original program, going back, the rescue |
| `stock.js` | how the memory is divided, whether a program in it is complete, which one the loader starts next |
| `note.js` | the note that comes with every program, the first settings of a frame, and what its three places for the settings say, in the format of 1.4 and in the present one: the same as its program does, or that nobody knows them (`note.test.mjs` lays it beside `three_core.c`) |

- **Every program gets into its half in the same order** (`load()`): its note; the first sector erased; the rest; the start record; the first sector last. Without that sector the loader finds no program there, whatever a power cut has left. So at every moment only
  something that is proven can start, or the new program, complete, for its one try.
- **Which frame:** every job is bound to one address. It is read again on the open connection before every write of up to 1 MiB, and `write()` refuses everything outside of the areas that the job has named. Loader and table are in no such list.
- **As long as a frame is in its loader** a watchdog of the chip runs (`_leash`). It is the first thing that is set there, before the address is read: 12 minutes, read back, and set back as long as the page is there, also while it only waits for somebody.
  It is never switched off. On the way out it gets 5 seconds, and then the lines of the port start the frame; if they do not, it does. The panel is held in its reset (`_quiet`), and that is read back, too. Without both nothing is written.
  The reset wakes up a panel that was asleep: after either end of such a visit `epd_start` does not believe that it still is. Whatever asks the chip for something goes through `_ask`: otherwise setting the watchdog back can come between a question and its answer.
- **Only `flasher.js` touches the lines,** and right before it does it looks how much is left of the time that the frame, or a person, has allowed. `enter()` in `approach.js` is the one way there, for both pages and the tools: the port stays open from the last answer to the reset.
- **What is not there proves nothing** at the first look. A memory chip that does not answer for a moment reads as blank, everywhere, without any error, and the sum that the chip calculates is wrong in the same way. So every question whose "no" has consequences goes
  through `find()`, which asks once more some seconds later with the memory attached anew, and `situation()` looks at the whole frame twice.
- **Success** is what the frame says afterwards: this address, the build just written, from the half just written, confirmed, not in safe mode, photos and settings in order. Everything else has its own message.

## Firmware
| `fw/main/` | What it does | Rules in `DESIGN.md` | Tests in `fw/test/` |
|---|---|---|---|
| `main.c` | the loop: button, computer, timer; what happens next, and when to sleep | 8 | the simulated board |
| `store_core.c`, `store.c` | photos: slots, the list with its generations, rounds, what is on the screen. The top of `store_core.h` explains states and order | 5, 6 | `test_store.c`, `test_store3.c`, `test_faults.c`, `test_invariants.c` (random lives, with an observer who knows only the rules), `test_store_review3.c`, `test_store_review4.c` |
| `show_core.c` | what to draw next, and what became of it | 6 | `test_round.c`, `test_invariants.c` |
| `three_core.c`, `settings.c` | the settings: a log in three places. Nothing is said before it is certain that every later start finds the same | 3 | `test_settings.c`, `test_lives.c` (random lives of the log), `test_model.c` (the program beside the model of its rules), `test_ones.c` (counting by words), `test_trouble.c` (one place, or two, in trouble), `test_review5.c`, `test_back.c`, `test_from14.c` (the real old versions before a trial, after it, and there and back) |
| `note.c` | reads the installer's note | 4 | `test_settings.c` |
| `guard.c`, `guard_core.h` | trial and confirmation of a new version, crashes in a row, safe mode | 4, 7, 8 | `test_settings.c`, `test_review4.c`, `test_back.c`, `test_from14.c`, `test_rules.c`, the simulated board (`test_wake.c`) |
| `awake_core.h`, `power_core.h` | how long it stays awake, and when it comes back; battery limits, waiting for a computer, a button that is stuck | 8 | `test_awake.c`, `test_rules.c` |
| `schedule_core.h`, `clock_core.h` | when the picture changes; the clock in deep sleep | | `test_schedule.c`, `test_clock.c` |
| `sleep.c` | deep sleep, its two ways to wake up, the account of the time asleep, the watchdog, the last resort | 8 | the simulated board (`test_wake.c`), the test frame |
| `kept_core.h` | memory that outlives a crash, twice | 8 | `test_awake.c`, the simulated board (`test_wake.c`, `test_versions.c`) |
| `display.c`, `epd.c` | the panel: a task with a watch of its own, and the driver | | the simulated board, the test frame |
| `commands.c`, `proto_core.c`, `transport.c` | USB | 9 | `test_proto.c`, the simulated board |
| `input.c`, `battery.c`, `imu.c`, `draw.c` | button and light; voltage; the motion sensor is switched off; the pages that the frame draws itself | | the simulated board, the test frame |
| `bench.c` | fault injection, only in the bench programs | | |

What is easy to break:
- **Unknown is a state of its own.** Damaged, blank or changing is never "empty", "new" or "the usual value". Whoever cannot know says so, changes nothing, and looks again later.
- **Nothing on trial writes,** with one exception. Until a version is confirmed not only the commands refuse: `store_allow` and `settings_allow` keep the functions that write to the flash from doing it. The exception is the proof of the storage (`settings_prove`): it erases one place of the settings and
  writes the entry into it that is in force anyway, twice.
- **An answer holds.** What could change with the next start is put right before anything is said about it (`st_settle`, `three_put_right`).
- **Nothing keeps the frame awake on battery but what `awake_core.h` lists.** Work that has to wait goes to the timer (`come_back`). A new reason belongs there, and in `test_awake.c`.
- **Asleep or awake is written down, not concluded.** `sleep_init` and `plan_recall` are the first things after the watchdog, and nothing that may fail comes before them: a crash there would turn the sleep into time awake. Until `sleep_init` is through the watchdog waits as long as the loader's (`LOADER_MS`), because the next start cannot tell which of the two has come.
- **No start may crash without being counted.** The crash count (`guard_early`) needs the account of the time and the plan, so it comes after them. For a crash before it, or between it and the rest, the first statement of `app_main` counts that a start has begun (`guard_begin`), and that is taken back
  when the start is past these places (`guard_through`). After eight of them in a row the frame rests with `sleep_blind`, which uses nothing of what a start does: any of it may be the reason. Whatever is put in there has to do without the flash, the panel and the account, and must not wait when it is tried again. The way to the usual rest begins with
  `guard_rest`: if it crashes there twice in a row, `sleep_blind` is what is left. The story `any_moment` ends every start 0 to 200 ms after its beginning. Stories take the moment of a crash from what the program is doing (`trap` in `test_wake.c`, `LIE_CRASH` and `LIE_DIP` in `world.h`), not from a number of milliseconds: that number changes with everything that is done before.
- **A row of crashes belongs to the copy that has crashed.** They are counted in memory that outlives resets, with the checksum of the program beside it, and in the settings, as a reserve. What goes there is decided by `guard_note`: a bad contact can repeat every crash and every good start thousands of times a day, and that must not cost flash. A copy that the loader starts for the first time begins with none, also if it is the same version as the one before, as after a repair.
- **What outlives a restart outlives an update as well** (`RTC_NOINIT_ATTR`). Another layout, or another meaning of a field, needs another magic number. Where it lies changes with the program, so a version can also find there what it has left itself, long ago.
- **A drawing is recorded before it begins and when it has ended.** Three in a row that the panel did not end: no planned change draws any more, only one drawing after 6 hours, then one a day (`draw_again`), until one succeeds. The count goes up before a drawing begins, so that a crash forgets nothing.
- **On battery every refresh needs a voltage measured right now,** with the button released. Below 3.35 V no picture change until 3.45 V; after two refreshes that ended in a power failure, not below 3.70 V until one has succeeded.
- **After a failure of the supply** only a picture change lets the panel out of its reset, for the panel may be what makes the supply fail, each time, and nothing would count that. If there is none, the next start out of a sleep sends it to its own sleep, within an hour (`epd_waits`); until then it stands by.
- **When the picture changes** has a fixed rhythm: neither the button nor choosing a photo in the page moves the next automatic change. "Daily" uses the computer's time, which comes with every connection together with the next eight clock changes. The plan
  says for which day it is, so neither a clock that is put right nor daylight saving time brings two changes on one day, or none.

**The clock** in deep sleep is the chip's internal slow oscillator. ESP-IDF measures it before the sleep, with the chip still warm; asleep it runs faster, which put the clock of the test frame ahead by 0.58 %. So it is measured again right after the wake-up, and clock
and timer are corrected. After that it was wrong by 0.05 to 0.24 % in our measurements (`tests/device.py drift`), which is one to three and a half minutes a day. Why it is not less is not known.

**Wear.** A change of the list erases 2 of its 16 sectors, a picture change makes two such changes (`test_round wear` counts them). For a change every hour over ten years that makes 21,900 erasures for each of these sectors, without uploads, deletions, other changes
and sectors that are out of use. A change of the settings is written behind the last one, and each of their three places is erased once in about five changes (`test_settings wear`). These are calculations. How much the chip of a frame endures nobody has measured.

**No WiFi or Bluetooth code is linked.** `fw/check_no_radio.py` reads the linker's map and the symbols in the ELF file itself. It passes only if exactly the libraries in `libraries.txt` are linked (a list reviewed by hand; a new one stops the build), and no symbol or
reference has a radio or network name. The program for the frame is compared with the ELF file byte by byte, and the map has to be complete: it ends with the name `zzzz_end_of_the_map`, which `main.c` defines for this purpose only, because the linker sorts the names.
`link-audit.json` belongs to the shipped program by its checksum. All of this is about what is in our program. Nobody has looked with a radio receiver, and it says nothing about the original software or about the code that the chip has in its ROM.

### Adding the home WiFi picture server later
Commands do not know about USB: `commands_handle(send, frame)` takes a complete frame and a function for the answer, and `FrameClient` in the page only needs `write(bytes)` and `receive(bytes)`. A WiFi transport would feed the same two functions. The radio check has
to be relaxed then. Such a transport needs authentication, which USB does not.

## The pages
One file each, no requests: the Content-Security-Policy allows only the page's own script (by hash) and forbids all connections. Text from photos or from the frame is only ever inserted as text. What a page claims about a frame comes from the frame's last answer.
**What stays in the browser** (`localStorage`, names that begin with `picpak.`). From the photo page: the addresses and names of the last 50 frames and which side of each is up; which of them were left in their loader; and for every upload whose end nobody has heard
the address, the checksum, the time, the side and the number of the upload (`tickets.js`), until that frame has answered. No picture and no title. It is there until somebody clears the data of the page. From the installer page: how many files it has named for which copy; that name has the address of the frame in it.

| `web/src/` | |
|---|---|
| `protocol.js`, `link.js` | the commands, and what every field of INFO has to be; the serial port |
| `health.js` | how is the frame? The only place that judges it, in the words of its owners |
| `ui.js`, `index.html`, `style.css` | the photo page. `tickets.js`: uploads whose end nobody knows |
| `photo.js`, `crop.js`, `pixels.js`, `faces.js` | one photo from the file to the 30,000 bytes: crop, faces, four colours. The preview is drawn from the packed bytes that are sent |
| `sniff.js`, `exif.js`, `heic.js`, `jobs.js`, `worker.js` | which picture is it, and how big, before anything is decoded; HEIC in a worker |
| `install.js`, `install.html` | the installer page: one screen, one thing to do. It decides nothing about safety, and remembers nothing about how a frame is: with every visit, and after every failure, the frame is asked again. (The browser only keeps how many files it has named for which copy) |

Limits before decoding (`sniff.js`): 64 megapixels, HEIC 50, no side above 20,000, files up to 150 MB; type and size are read from the first bytes, and for WebP both places that give a size must agree. All photos of a page go through one line: no file is
read before the one before it is done. HEIC is decoded by a WebAssembly module without imports, a fresh instance per photo, in a worker that is stopped when it takes too long. The browser's own decoder cannot be stopped, so an abandoned one still
counts until it has ended, and the size that comes out must be the one that was announced. At most 404 photos and 1.2 GB of opened photos are kept in the list.
