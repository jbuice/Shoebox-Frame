# Developer notes

## Layout
| Path | What |
|---|---|
| `fw/` | firmware (ESP-IDF v5.5.7, C), `build.sh`, `prebuilt/` with `manifest.json` and `SHA256SUMS`, host tests in `test/` |
| `web/` | the page: `src/`, `build.mjs` → `picpak.html`; `assets/` (HEIC decoder, face weights), `heic-wasm/` (Rust wrapper), `test/` |
| `tools/` | test unit only, named in `ttycheck.py`: `picpak.py` (USB client), `ppflash.mjs` (flashing with the code of the page), `bridge.py` (its serial port); `make_notices.py` |
| `fw/test/board/` | the whole firmware on a simulated board, see below |
| `tests/` | `all.sh` (everything that needs no frame), `frame_back.sh` (everything that needs the test frame, in the right order; `N` goes on with step N, `give-back` only gives the owner everything back), `device.py` (the tests on the frame), `simulated.py` (the same tests on the simulated board), `interrupted.py` (writes cut off on the frame), `owner.py` (saves the owner's photos before the tests, puts them back, and takes away what a test that failed has left), `on_old_code.sh` (the tests for the findings of the three reviews must fail on the reviewed code; `old/` helps with that), `reviewer_probes.sh` (the third reviewer's own programs) |
| `docs/` | this file; `DESIGN.md` (the rules that must always hold, the formats, and why it is built like this); `PROTOCOL.md` (USB); `INSTALL.md`, `USER_GUIDE.md`, `RESTORE.md` (for users); `RELEASE.md` (how a release is made); `evidence/` (logs of the tests) |

## Build and test
```
fw/build.sh                         host tests, clean release build -> fw/prebuilt/, radio check          some minutes
fw/build.sh bench                   bench programs with fault injection -> fw/build-bench/, fw/build-bad/
fw/build.sh compare                 two more clean builds in other folders must give the same bytes
tools/make_notices.py               licenses/NOTICES.txt again; needed whenever fw/prebuilt/ changes
cd web && npm ci && npm run build   web/picpak.html
tests/all.sh FOLDER                 everything below, three at a time, each with a log in FOLDER
web/test/run.sh                     all unit tests of the page, the installer with a cut at every flash step; the page file is the same, byte for byte, in whatever folder it is built
web/test/browser/run.sh             page in Chromium with simulated frames, no hardware. `chance.mjs` (SEEDS=11,12): somebody who clicks at random; `clicks.mjs`: what that has found;
                                    `jobs.mjs` (SEEDS=21,22): one job after the other on the Software page, two frames, and everything goes wrong that can
fw/test/run.sh                      host tests of the firmware, with address and undefined-behaviour checks
fw/test/board/build.sh OUT          the simulated board: OUT runs all stories, OUT NAME one of them
tests/simulated.py [PART ...]       tests/device.py on the simulated board, which has somebody's settings, not the usual ones
tests/migration.sh [COMMIT]         an update from an older version, in the middle of a round, on the simulated board
PY=tests/simulated_bridge.py node web/test/browser/device.mjs photos       the page in Chromium with the firmware on the simulated board
web/test/browser/board.mjs [PART ...]   the same pair while something is wrong: a panel that hangs, an index that is lost, settings that cannot be read, a cable that comes out
tests/simulated_cycle.sh            the page's hardware test that writes programs, on a simulated chip with its loader: update, original back, copy, installation
tests/test_interrupted.py [PART]    tests/interrupted.py on that simulated chip; broken_updates_N and broken_original_N[:before|:after] let the N-th command to the chip fail
tests/test_owner.py [COMMIT]        tests/owner.py on the simulated board: photos saved and taken away from an older version, put back on the present one
tests/on_old_code.sh [PART ...]     the reviews' findings on the old and the new code
```
**Memory.** All scripts that start compilers or simulations share the limits in `fw/test/limits.sh`: at most 8 at a time in one script (`PICPAK_JOBS`), 3 GB of addresses
each, and one firmware build at a time on the whole computer. On 2026-12-23 some eleven builds with 34 compilers each ran at once, wanted 14 GB, and the session was
killed. Programs with the address sanitizer always *reserve* about 20 TB of addresses, which is not memory, and cannot start under `ulimit -v`; they have the
sanitizer's own limits instead (1 GB in use, 512 MB for one allocation).

With the test unit (PY is a Python with pyserial, ~/.local/share/espenv/bin/python). Every program opens the port through `open_port` in `tools/ttycheck.py`, also the Node ones
(by way of `bridge.py`): it locks the port, so that a second program is refused, and then looks at the open port itself, not at its name. If that is not the test unit, or if anything
else goes wrong, the port is closed again at once (`tests/test_port.py`):
```
node tools/ppflash.mjs info                                   what is on it
node tools/ppflash.mjs update [--app fw/build-bench/picpak_family.bin]
$PY tests/device.py                                           all tests that fit the program on the frame
$PY tests/device.py rounds erased page keep drift             longer ones; without a part: its help text lists all of them
tests/frame_back.sh                                           all of it in the right order, with the owner's photos saved before and put back afterwards.
                                                              OWNER, STOCK and OUT in the environment name the folder for the photos, the backup and the logs
$PY tests/interrupted.py updates                              updates cut off at five moments, one to a program that crashes
node web/test/browser/device.mjs                              the page with the real frame; says what it can do
```
**Destructive ones ask for it by name.** `device.mjs cycle` and `interrupted.py original` replace the whole memory and want
`--erase-everything-on-the-frame` and an empty frame; `device.py full` and `rounds` run only on an empty frame. All other tests put photos, order,
settings and time zone back and compare all of it, every byte of the photos included, with the state before, also when they fail. What they read
from the photo area is kept in a folder that only this account can read, in memory if the computer has `/dev/shm` and on the disk if not, and is removed at the end, also after a failure. (Not if
the test program is killed: then look for `picpak-*` there.) `ppflash.mjs ... --cut ADDRESS:PART` resets the frame in the middle of a write, on purpose.

**To repeat the update from 1.2.0** (step 3 of `frame_back.sh`) the frame has to run 1.2.0 again. `ppflash.mjs update --app` does not bring it there: on a frame that 1.3.0 has emptied, 1.2.0 says that the photo memory
cannot be read (`RESTORE.md`, "An older version of our software"), so it does not prove itself, and the frame goes back to 1.3.0 by itself, as it should. With an **empty** frame, and `git show 4a006b4:fw/prebuilt/picpak_family.bin > 1.2.0.bin`:
`ppflash.mjs restore-stock backups/.../stock_backup_1.bin --stay`, then `ppflash.mjs install backups/.../stock_backup_1.bin --app 1.2.0.bin`.

Build the firmware before the page: the page contains `fw/prebuilt/` and refuses files that do not match the manifest.

**Pinned:** ESP-IDF v5.5.7 by commit and its compiler esp-14.4.0_20261030 (`fw/build.sh` checks both); Rust 1.100.1
(`web/heic-wasm/rust-toolchain.toml`) and crates (`Cargo.lock`); npm packages (`package-lock.json`); the face model by SHA-256
(`web/tools/convert_yunet.py`). `web/heic-wasm/build.sh check` builds `heic.wasm` again and compares. No prebuilt file is a flash
image: there is only the program, no loader, no table and no HEX file.

Everything is installed below the home directory: ESP-IDF in `~/esp`, Playwright in `~/esp/pw`. Chromium's system libraries come from
unpacked packages in `~/esp/debs`, which the browser tests find by themselves; on a computer that has them that folder is not needed.

## The simulated board
`fw/test/board/` compiles the complete firmware, except the USB driver and ESP-IDF itself, for the computer: every task, the real settings and photo code, on a simulated
flash chip, panel, battery, button, USB plug, clock and deep sleep. Time is simulated, so a day takes a moment.
- `test_board.c`: stories, each with what must hold in it, for example `hang` (a panel that never answers), `nowake` (the button cannot be switched on as a wake-up source for
  three days), `defaults` (settings unreadable for twelve hours). `tests/on_old_code.sh board3` shows that they fail on version 1.2.0.
- The flash of the board is as unkind as a real one: the chip programs 64 bytes at once, a write or an erasing that a power cut or a crash ends in the middle leaves some bits done, some not, and cells that read
  differently each time; a worn sector refuses erasing, too. The clocks of the chip run a little wrong.
- What nobody has measured is tried in both ways: whether a cell that was programmed only half is firm after it has been programmed once more (`firm` in `world.h` and `simflash.h`).
- `test_chance.c`: random lives of a frame, with several faults at once. `chance FROM TO` runs these seeds, `-only KINDS` allows only some kinds of trouble, `-v` tells
  what happens. At every step the program checks the rules: no photo again before the others, nothing lost, nothing deleted that comes back, no high voltage without
  an end, no more than so many seconds awake. Every failure names its seed, and the same seed gives the same life.
- `serve.c` with `tests/simboard.py`: the same board behind a simulated serial port. So the tests for the frame and the bench program can be tried without the frame
  (`tests/simulated.py`), and the page in a real browser can talk to the real firmware (`tests/simulated_bridge.py`, in the place of `tools/bridge.py`).

The board has no loader, so nothing can be installed on it. For that there is a second, simpler simulation: `web/test/helpers/sim.mjs` is the flash with the loader's rules
(compared with ESP-IDF's own functions in `web/test/loader.test.mjs`), `helpers/simport.mjs` the port to it, on which `tools/ppflash.mjs` runs unchanged. The program on it is only a
stand-in that answers like ours. With it every script that will write programs on the real frame has been run from beginning to end before (`tests/simulated_cycle.sh`,
`tests/test_interrupted.py`).

With `SLOWFLASH=1` in the environment the simulated flash chip is as slow as the data sheets of such chips allow at most (0.4 s to erase a sector instead of 35 ms). The frame and the page
work with that too; what is exceeded are the times that the stories and the tests for the frame expect from a healthy chip.

It proves nothing about the hardware: its results never count as device evidence. The model of the panel, the flash chip and ESP-IDF is only as good as what is known about them.

## Hardware
ESP32-C3 rev 0.4, 32 MB flash chip of which only the lower 16 MiB is usable (the upper half mirrors it), 400×300 BWRY panel.
Pins are in `fw/main/board.h`. Facts worth knowing:
- **No USB power detection.** Deep-sleep wake-up works only on GPIO0–5. GPIO2 is the button and battery divider, 3 and 4 the
  SPI bus, 5 the motion sensor. GPIO0 and GPIO1 were probed on the test unit with USB connected: both simply follow the
  chip's own pull-up and pull-down, so nothing drives them. (A charger status output that only pulls low *while* charging
  would look the same once charging has ended; the cell was at 4.1 V.) Hence "plug in, press the button once".
- **The case covers the edge of the screen**: 8 to 11 pixels left and right, about 10 at the top, measured on a photo of the test
  frame (one frame, one photo). `EDGE` in `web/src/crop.js` is 10: "Whole photo" stays inside, and the preview draws the case.
- GPIO2 carries the button (active low) and the battery divider (×1.45), so the voltage is only measured while the button is up.
- Setting DTR low while RTS is high resets the chip. Open the port with both lines high. A reset during a flash write is harmless for the
  chip: its loader reads "invalid header: 0xffffff7f" until the flash has finished, then starts.
- The original software switches USB off a few seconds after its start and sleeps; only the button brings it back.
- `erase-flash` must never be used; the stub loader corrupts large transfers. Everything here uses the ROM loader and checks MD5.
- The original loader (ESP-IDF v5.5-1) supports rollback: a program whose record says NEW gets one try. That was seen on the test frame
  and is what makes the first installation safe.
- Never set `RTC_CNTL_FORCE_DOWNLOAD_BOOT`: it survives a reset, and with a battery connected the frame stays in the loader.

## Installation
Our program runs under the **original** loader and partition table; the installer never writes them. `web/src/stock.js` knows the
layout, `web/src/flasher.js` does the work, for the page and for `tools/ppflash.mjs`.
- *Before anything:* `matches()` compares all 16 MiB with the copy, or asks the receipt for exactly this checksum. Then `confirmedSlot()` (`stock.js`) says which program is proven to
  work. It is the only place where that is decided, for installing, updating and going back alike, before the first byte is written. It wants the loader's two records without
  any contradiction, and refuses whatever leaves a doubt: unknown states, a version on trial, two records with the same number or for the same half, none at all. A program that merely
  looks complete proves nothing. An update may get along with one damaged record, because there the running program can speak for itself. Loader and table are in no list of areas that may be written.
- *Every program* gets into its half by `load()`: its first sector is erased first and written last, after the start record. Without that sector the loader finds no program there, whatever
  a power cut has left of the record or its state. So at every moment only programs that are proven can start, or the new one, complete, for its one try. After every record both are read
  back, and `chosen()` works out by the loader's own rules what will start now; if that is not what was meant the job ends there.
- *Install:* receipt (0x4F000: address, checksum of the copy; written once) → our settings area blank → our program into the half that is not running, record "NEW". The loader gives it
  one try. If it does not confirm itself, the original starts again.
- *Update:* the frame first says over USB which build runs from which half and that it is confirmed. Only when that agrees with the records and with the program found there, the
  other half is written.
- *Success* is what the frame says afterwards: this address, the build just written, from the half just written, confirmed, not in safe mode, photos and settings in order.
  Everything else gets its own message (`reconnect()` and `outcome()` in `ui.js`). Meanwhile no other frame may connect.
- *Confirming* (`guard.c`): a new version keeps itself when photo memory, settings, tasks and USB have worked for half a second without a break, looked at ten times or more, and when the
  settings memory has just kept a complete new sector, which is erased again. Nothing of the owner's is changed for that. If it does not come to that within 10 s it goes back. If the
  power failed while its record was written, by the loader at its first start or by itself, the record can have a state that nobody ever writes; the loader would then start it for ever, so it is still on
  trial: it has to prove itself, and goes back after its first crash, which is otherwise the loader's part. If the loader's records about it cannot be read it is "unknown", which is treated like a trial and ends in a restart, counted as a crash. Until it is confirmed it cannot change one byte of the
  photos or settings: not only the commands refuse, the functions that write to the flash do (`store_allow`, `settings_allow`).
- *Going back:* see `RESTORE.md`.
- *Which frame:* every job is bound to one address (MAC). It is read again on the open connection before every write of up to 1 MiB, and
  `write()` refuses everything outside the areas the job has named. The test tools also accept only the one test unit.
- *The copy* (`verifyCopy`): length, original table, program with both checksums, and the address in the serial number record of
  the settings, not just anywhere. It counts only after it has been read back from where it was saved, or was compared with the frame.

## Firmware
- `store_core.c`: photo store in 32 KiB slots, 404 of them. The index is the only authority on what a slot is for: state of every slot, list, round, screen, the last uploads, next id, all
  in one record. Every change writes a new one, a new generation, **twice**, into the next of 8 pairs of sectors, and is reported as done when both have been read back. So every change
  happens completely or not at all, and one damaged sector changes nothing. If both copies of the newest generation are gone, the pair after it gives that away: it has to hold the oldest
  record there is. Then nothing older is used in its place, deleted photos would come back; nothing is listed or changed until the owner has everything deleted (`ST_ERR_LOST`,
  `st_start_over`). The top of `store_core.h` explains states and order.
- **An answer holds, whatever happens after it.** A record that could not be read back when it was written, and was therefore reported as failed, may be readable at a later start, and what was refused would happen after
  all. So every sector of the ring has to prove what it holds. That is looked at with every start and put right with a new record (`st_settled`, `st_settle`) before anything is said about the photos or a place is erased for a new one; until then LIST, READ and
  END answer 10, "cannot say". What cannot be read back is overwritten with zeros, which needs no erasing before. A sector that failed is remembered, also over deep sleep; if it does not take the next record either,
  its pair is left out, and so is a pair of which neither sector can prove any more that it is the older one. A sector that has taken a record and lost it, and then loses the next one as well, has a cell that does
  not keep its charge: its pair is left out, too, as long as more than half of the pairs are in use. Otherwise it would have all pairs written anew with every start. What is out of use is erased once, and if that
  does not work, not again before the next restart.
- **Nothing is free because it cannot be read, or because it looks blank.** A slot is recorded as "to be erased" before an upload programs its first byte and before a deletion starts, and until it has been read back as blank. Its last sector, with
  the header, is erased last, so a slot that looks blank after a power cut is blank but for that sector, and only that is done again. The last word of a slot is made 0 before the first byte of a picture: where an
  upload was cut off it never looks blank, whatever its half programmed cells say. A flash chip that does not answer reads as blank everywhere and reports no error, so the newest record has to be seen before and after
  each sector that is looked at (`ask_blank`); if it is not, nothing is known, and the store is read again. A slot that nobody can explain, or that could not be erased with three
  starts, is no longer used (`SL_QUARANTINE`); only "Delete all" tries it again. An upload tries at most three places that refuse to be erased, each of them takes seconds; if there is no other one it ends with a flash error, not with "full".
- An upload whose end was cut off is kept if it is complete and given up if it is not. Its header may have been programmed only half and be readable today, but not later: so it is programmed once more before a record says that
  the photo is there (`make_firm`). If neither can be read for certain, the slot waits for the next starts, and the third gives it up. Until then a sender
  who asks hears "cannot say", not "not there".
- The first start after version 1.0 or 1.1, which had no states for slots: a listed photo whose header cannot be read stays in the list as damaged if there is only one place where it can be. If there are more, none of them
  is erased or written to.
- If the flash itself cannot be read at the start, the store stays closed: nothing is listed, written or erased, and it tries again every 5 seconds. After a failed write it is read again
  before the next change.
- **Rounds.** Only a drawing that has succeeded gives a photo its turn, whoever asked for it. A photo that cannot be read keeps its turn and stays in the round. After three occasions, 15 minutes
  apart or in different waking periods, the round no longer waits for it; it still gets one try at the end of every round. INFO counts such photos in `unreadable`.
- `show_core.c`: what to draw next, and what became of it. Drawing is recorded before it begins and when it has ended. Failed ones are tried again: with a computer connected after a while, on
  battery twice per waking period, then after 15 minutes, 1 hour, 6 hours, then daily, also with the rotation switched off. **Three drawings in a row that the panel did not end**
  (counted before each one begins, so a crash or a restart forgets nothing): then nothing is drawn by itself any more, only for a press or a command, until one succeeds.
- `display.c`: the panel task has a watch of its own (a timer, not the main loop): 76 s after the start of a refresh it switches the panel off and restarts the frame. Every step of the
  driver has a limit; they add up to 66 s at most (`epd.c`, checked by the compiler).
- A panel that does not answer when it is sent to sleep gets two seconds for that, once in each start (`epd_rest`), and then the button is looked at once more. A start that has nothing to do, for a bad contact for example,
  does not ask it at all.
- `awake_core.h`: everything that decides how long the frame stays awake and when it comes back, in one place, with a test that goes through all of it (`test_awake.c`). `DESIGN.md`, section 8,
  has the limits.
- The erasing of slots runs step by step (`st_scrub_step`): while a computer is connected, or 20 seconds per waking period on battery, which comes again every 15 minutes as long as it gets
  further. A slot that is blank already is only read, and what has been done is written down every 8 slots and before sleeping.
- Wear: one change of the index erases 2 of its 16 sectors, a picture change makes two changes. `test_round wear` counts them. Settings: one erasure for each change, and two of the three sectors take turns (`test_health wear`).
- `schedule_core.h`: when the picture changes. Off, 1, 2, 4, 6 hours, daily. The rhythm is fixed: neither the button nor choosing a photo in
  the page moves the next automatic change. "Daily" uses the computer's time, sent at every connection together with the next eight
  clock changes (four years). Without a clock (never connected since the battery was empty) it means every 24 h. The plan says for which day it is: the two clocks of the chip run apart a
  little and every computer puts the time right, and neither may bring two changes on one day, or none. While a computer keeps the frame awake the plan follows the time, minute by minute. The plan also remembers when the
  last planned change was: if the clock was lost and a computer brings the time back, a day that has had its change does not get another one. (If the time comes between the chosen hour and the 24 h that count without a clock,
  that day has none.)
- `clock_core.h`: in deep sleep the chip's internal slow oscillator keeps the time. ESP-IDF measures it before the sleep, with the chip still
  warm; asleep it runs faster, which put the clock ahead by 0.58 % (8 minutes a day). So it is measured again right after the
  wake-up, and clock and timer are corrected. What remains is less than 0.15 %, two minutes a day (`tests/device.py drift`, on the test frame). If the timer fired early, the frame sleeps on for the rest.
- `sleep.c`: deep sleep with exactly two wake-up sources, button and timer. At a wake-up the data lines are looked at once for 0.1 ms. If a source cannot be switched on: one restart, the
  first time in a row; after that it sleeps with the one that works, and with neither of them in light sleep until the button is pressed.
- `power_core.h`: the frame waits for a computer only while the data lines show one (4 s after a start, 3 s after it was lost), also after a
  reset and in safe mode. Without that evidence it draws and sleeps. A button held for more than 10 s counts as stuck: it is ignored, and the
  frame sleeps and wakes at its release. Pressing again and again has an allowance of 30 minutes awake, which grows by 1 minute in 12 while the frame sleeps. Everything a press
  causes counts, the start of the chip too. When it is used up the light flashes once and the button is left alone for five seconds, so a contact that chatters does not start the chip all the time.
- A press looks for a computer also while the frame is awake on battery already, for example in the middle of a picture change (`main.c`, main loop): only if the data line is held, for at most 4 s, and only then is it decided what
  the press means. If a computer answers it was "plug in, press once" and the photo stays; if not, the press does what it always does. During a drawing on battery the chip sleeps lightly and USB is off; the look ends that for as long as it takes, and
  for good if a computer answers.
- On battery every refresh needs a voltage measured right now, with the button released. No measurement, no refresh. Below 3.35 V no
  picture change until 3.45 V; after two refreshes that ended in a power failure, not below 3.70 V until one has succeeded.
- `guard.c`: four crashes in a row → safe mode: no panel, no store, only INFO and REBOOT over USB. Eight, or sixteen on the cable of a computer → it sleeps at once until the button is pressed. The row ends only with proof that a start
  has come to its proper end: a wake-up from a sleep that was entered in order, or two minutes at a computer with no drawing open. A crash while drawing never leads to safe mode by itself,
  it counts for the panel (above). The count is kept in RTC memory first and in flash as soon as this version may write, so it works with broken settings. The button or a power cycle gives the normal
  start another try.
- `settings.c`: reads and writes the sector format of ESP-IDF's settings library (NVS), so that older versions can read what it writes and the other way round, but without the library, which erases what it
  cannot read. Every sector is read until two readings agree. A change is a complete new sector with a checksum of its own, which comes into force with one last bit; until then the old one
  counts. One wrong bit is put right with the checksum, and the sector is written anew as soon as something may be written; two are never taken for one. A saving that fails changes
  nothing and leaves no mark: `settings_loaded()` only says whether the saved settings are in use. "Not there" and "cannot be read" are different answers (`cfg_get`), and the first is only given when it is certain. Values that nobody can have saved are "cannot be read", not
  replaced by the usual ones. An unreadable settings area is never erased by itself, and tried again; the page offers the reset. The bit that puts a new sector into force may have been cut off and read differently each time: what the first start after it has
  read counts for good (`settle`). If that is the new sector and the one before it is still there, everything is written anew into a third one, with a bit that has been written completely: for the old one may take nothing any more,
  not even that it is over. After three savings in a row that did not work only what the owner changes is still tried, until that works or the chip restarts: the frame has something of its own to note at
  nearly every wake-up, and each try may cost erasures.
- Button: short = next (several quick presses skip several), hold 1.5 s (light blinks once) = previous, hold 5 s (light stays on) = info page.
- No WiFi or Bluetooth code is linked. `check_no_radio.py` reads the linker's map and the symbols in the ELF file itself. It passes only if exactly the libraries in `libraries.txt`
  are linked (a list reviewed by hand; a new one stops the build), and no symbol or reference has a radio or network name. The three files must belong together and be complete: the
  program for the frame is read as the chip reads it (parts, length, checksum, SHA-256) and compared with the ELF file byte by byte; and the map has to end with the name
  `zzzz_end_of_the_map`, which `main.c` defines for this purpose only, because the linker sorts the names. `prebuilt/link-audit.json` belongs to the shipped program by its checksum.

## Adding the home WiFi picture server later
Commands do not know about USB: `commands_handle(send, frame)` takes a complete frame and a function for the answer, and
`FrameClient` in the page only needs `write(bytes)` and `receive(bytes)`. A WiFi transport would feed the same two functions.
The radio check (`fw/check_no_radio.py`) has to be relaxed then. Such a transport needs authentication, which USB does not.

## Page
One file, no requests: the Content-Security-Policy allows only the page's own script (by hash) and forbids all connections.
Text from photos or from the frame is only ever inserted as text. Photo files are decoded by the browser, HEIC by a
WebAssembly module without imports, a fresh instance per photo. The preview is drawn from the packed bytes that are sent.

Limits before decoding (`sniff.js`): 64 megapixels, HEIC 50, no side above 20,000, files up to 150 MB; type and size are read from the first
bytes, and for WebP both places that give a size must agree. All photos of a page go through one line, however often files are chosen or dropped: no file is
read before the one before it is done. HEIC is decoded in a worker that is stopped when it takes too long. The browser's own decoder cannot be stopped, so an
abandoned one still counts until it has ended, and the size that comes out must be the one that was announced. At most 404 photos and 1 GB of opened
photos are kept in the list.
