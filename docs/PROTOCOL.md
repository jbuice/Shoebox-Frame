# USB protocol, version 1

As version 1.5.0 of Shoebox speaks it; what older versions do otherwise is said where it matters. The rules behind it, and why they hold, are in [DESIGN.md](DESIGN.md).

The frame's USB port is the ESP32-C3's built-in USB serial port (VID 303A, PID 1001). The baud rate has no meaning.
Clients: `web/src/protocol.js` and `approach.js` (both pages), `tools/picpak.py` (command line, test unit only). Frame side: `fw/main/proto_core.c`
(framing) and `fw/main/commands.c`.

**Times** in this document are what the program is written to do ("every 15 minutes"), or what was measured on one frame ("about 19 s"). None of them is a guarantee: a frame that is busy, restarts, has a low
battery or a slow memory needs longer. **Stored, saved, recorded** mean: written to the flash, the list of photos twice, the settings into at least two of their three places, and read back from there. Nothing less is answered with status 0.

## Framing
```
A5 5A | version u8 = 1 | type u8 | seq u16 | length u16 | payload (0..4200) | CRC32 u32
```
All numbers are little endian. The CRC32 (zlib) covers everything from `version` to the end of the payload. Every request
gets exactly one answer with type `request | 0x80` and the same `seq`. The first payload byte of an answer is the status;
after an error, a short English text follows.

| Status | Meaning | | Status | Meaning |
|---|---|---|---|---|
| 0 | done | | 5 | the picture is not stored: it arrived damaged, or no place in the memory took it |
| 1 | bad request | | 6 | flash error: the change may have happened or not. An upload gets it, too, when the places for it refuse to be erased, see "Damaged photos" |
| 2 | unknown command | | 7 | not possible right now |
| 3 | no such photo | | 8 | safe mode: only INFO, LOADER and REBOOT |
| 4 | frame is full: no place is free, and none is left that could be erased | | 9 | other protocol version |
| | | | 10 | "cannot say": the photo memory cannot be read, its list is lost, or it is not certain yet what the next start will find there (nothing is listed and nothing changed then); or UPLOAD_END cannot tell whether a photo is there |

**After status 6 look before you go on** (LIST, INFO). It says "not confirmed", and never "nothing has changed": the list of photos is written twice, the settings into two or three places, and what was written before the
failure may count. The frame itself reads the settings again then, and INFO shows what is in force: the old ones, the new ones, or that they are not known. Whatever INFO says about them stays so, over restarts too, until somebody changes them.
The same goes for a command without an answer. After every other error nothing has changed; only UPLOAD_END with status 10 says that it cannot tell.

**What the frame says about its photos holds**, whatever happens after it. If a damaged place in the list could make the next start find something else, the frame first writes the list again, and answers UPLOAD_BEGIN, UPLOAD_END,
LIST, READ and SHOW only when that has succeeded. Otherwise they get status 10. A version on trial must not write, so it can only answer 10 then; that ends when it has confirmed itself. Ask again after a while.

The frame also prints log text on the same port, never inside an answer. Receivers skip everything that is not a valid
frame. A damaged request gets no answer: repeat it after a timeout, longer than 1 s. The frame drops a half received request when nothing
has come for 1 s; until then it takes whatever comes for the rest of it.

A client must check version, type, `seq`, the status byte and the exact length of every answer; an answer without a status byte is
an error, never a success. "Done" has nothing after the status byte, the position answered to a DATA block must be exactly the end of
that block, and every field of INFO that is used must have a possible value (`web/src/protocol.js` does this for each command).

**Status 7** has these reasons:
- a picture is being drawn, or its end is not recorded yet (REBOOT, SETTINGS_RESET, LOADER);
- an upload is not complete, or UPLOAD_END names another one than UPLOAD_BEGIN did;
- INFO does not say `update: "confirmed"`. Until a version has confirmed itself it changes neither photos nor settings, because the previous version may be back in a moment. Normally that takes about a second after the start; if it
  has not come to that after ten seconds, the previous version comes back. The same holds while the loader's records about it cannot be read (`"unknown"`). One gate in `commands.c` stands before all commands: until then only INFO, LIST, READ, REBOOT, UPLOAD_ABORT, and UPLOAD_END as a question, are answered; LOADER and
  everything else get status 7, also commands that a later version adds;
- the first list of photos has not been begun yet (`store: "new"`), no upload is running, or there is no memory for a picture;
- the settings are not known (`settings_ok: false`): then none of them can be changed, and no photo is taken, because the settings are the witness that there is a list of photos;
- the frame is held for the loader (see below): then only INFO, LIST, READ and LOADER are answered.

## Commands
| Type | Name | Request | Answer after the status byte |
|---|---|---|---|
| 01 | INFO | | JSON, see below |
| 10 | UPLOAD_BEGIN | size u32 = 30000, crc u32, taken u32, added u32, orientation u8 (0..3), flags u8, title length u8, title (UTF-8), tx u16 (may be left out) | |
| 11 | UPLOAD_DATA | offset u32, data (1..4096) | bytes received so far u32 |
| 12 | UPLOAD_END | tx u16, crc u32, added u32, all as in UPLOAD_BEGIN; or empty | id u32, crc u32 of the photo read back from flash |
| 13 | UPLOAD_ABORT | | |
| 20 | LIST | start u16 | total u16, start u16, n u8, n × (id u32, crc u32, taken u32, added u32, orientation u8, flags u8, title length u8, title) |
| 21 | READ | id u32, offset u32, length u16 (≤ 4096) | data |
| 30 | DELETE | id u32 | (answered when the photo is erased. Status 6: ask LIST. If the photo is not there any more it is deleted, but its place could not be erased yet: the frame goes on trying) |
| 31 | REORDER | ids in the new order, u32 each; photos not named follow after them | |
| 32 | CLEAR | the text `ERASE-ALL-PHOTOS` | (answered when the list is empty; erasing follows, see below. On the simulated board with the slowest flash and a worn-out place that took up to 23.7 s, so the page waits 40 s) |
| 40 | SHOW | what u8 (0 photo id, 1 next, 2 previous, 3 info page), id u32 | |
| 50 | SETTINGS | lines `key=value` separated by `\n`; all or nothing | JSON like INFO |
| 51 | TIME | UTC seconds u32, minutes east of UTC i16, then 1 to 8 times: UTC seconds of a daylight saving change u32 (0 = none), minutes east of UTC after it i16 | seconds the frame's clock was off, i32. Status 6: the clock is set, but the time zone could not be saved |
| 52 | SETTINGS_RESET | the text `RESET-SETTINGS` | JSON like INFO. Only needed when INFO says `settings_ok: false`; until then nothing is made up in their place |
| 60 | REBOOT | 0 u8 | |
| 61 | LOADER | seconds u8: 1 to 60, or 0 = let go | (answered when the frame holds still). Not known before 1.4: status 2 |

A photo appears in the list only after UPLOAD_END has succeeded. DATA blocks may be repeated but must not leave gaps. The number (`id`)
of a photo is not given to another one as long as the frame has its list, not even when its upload failed or the photo was deleted. A new list, the first one of a frame or the one after "delete all" for a lost one, begins with a random number far away from
those that are known. Then the frame does not know any more which numbers it has given before: that one of them comes again is improbable, but not impossible. So a client must not guess an id, it is what UPLOAD_END and LIST say;
and before it does something with a number that it has written down in an earlier connection, above all DELETE, it compares the checksum in LIST.
**Exactly once.** `tx` is a number chosen by the sender (1..65535). With `tx`, `crc` and `added`, UPLOAD_END may be repeated when its
answer got lost: a photo that is already stored is found again, even after a restart, and never stored twice. A client repeats END, and what the
answer means is this:

| Answer to a repeated END | Meaning | What to do |
|---|---|---|
| 0 with an id | stored, this is its id | nothing |
| 7 "no upload running" | surely not stored | send the photo again, with the same three numbers |
| 10, 6 | nobody can say now: the photo memory, the header of a photo or the end of this very upload cannot be read | do **not** send it again; ask again later |
| none | nobody knows | keep the three numbers and ask with END, first of all, the next time this frame is seen: before looking at the free space, before sending anything |

A client that only wants to **know** whether an upload has arrived sends UPLOAD_ABORT first, then END. Otherwise a photo whose END never came, but which is still
complete in the frame's working memory, would be stored by the question, though perhaps nobody wants it any more. (Unknown command as the answer to ABORT is no
reason to stop: ask all the same.) The page does the same before "Delete all".

A photo with an unreadable header does not make later uploads impossible: the frame remembers which photos were there when an upload began, and they cannot be
that one. Only when it had to answer 10 for these three numbers, UPLOAD_BEGIN with the same ones is refused with 10 as well (for the last four such
answers since the start). The last eight uploads are in the index itself, so they are found even if their photo cannot be read any more. The page keeps its
open questions in the browser, also after it has been closed (`web/src/tickets.js`: the address of the frame, checksum, time and side of the photo and the number of the upload; no picture and no title). Before it sends, it compares with the photos in the list, whoever has sent those.

**Deleting** first records in the index that the slot has to be erased, then marks its header and erases its 32 KiB, and reads them back.
Only a slot that was found blank is free again. CLEAR writes one new, empty index and erases the slots afterwards. After a power cut the
photo is either still there completely or gone from the list, and the erasing goes on at the next start, or by itself, a little every quarter of an hour, on battery;
slots that are blank already are not erased again. INFO shows in `erasing` how many slots are left, also those of uploads that failed. After DELETE or CLEAR
has been answered no photo comes back, not even if the newest list of photos gets damaged later (see `lost`), but for one case with CLEAR in which several faults come together (`DESIGN.md`, section 10); if CLEAR fails or the power is cut before the
answer, either all photos are still there or none.

**Damaged photos.** When the header of a photo cannot be read, the photo stays in the list with an empty title, and its slot is never
written. That ends when it is deleted, with CLEAR, or at a start at which the header can be read again. INFO counts these photos in `damaged`.
A slot that should be blank and does not look like it at a start is erased again. Worn out ones are left alone: that is a slot that could not be erased at three starts through its own fault, because one or two of its sectors
refused every time while the one beside them did not. They are not `free`. `foreign` counts them, and also the slots that still hold bytes of the original software; those are `free`. CLEAR tries the worn out ones again. If more sectors refuse, or the flash as a whole takes no erase for a while,
nothing is held against the slot: it stays in `erasing` and in `free`, and is tried again, with the next start at the latest. An upload tries at most three slots that refuse to be erased. If it finds no other one it is answered with 6, and with
4 only if fewer than three refused, all of them through their own fault. When only the picture of a photo cannot be read, see "Rounds".

**A lost list.** Every change of the list is written twice. If both copies of the newest one are damaged, an older list would bring back deleted photos, and so would a list made from what is in the slots. So
the frame does neither: INFO says `store: "error"` and `lost: true`, nothing is listed or changed, and only CLEAR helps. It erases everything and begins a new list. A list that is not there at all is lost as well: only the settings,
which the installer writes together with the program, can say that there has never been one. Then INFO says `store: "new"`, for about a second after the version has confirmed itself, and the frame begins an empty list. CLEAR does the
same as for a lost list whenever the photo memory answers with status 10, for whatever reason; without `lost: true` that may be a passing fault, so ask the owner first. An upload that has begun is dropped by it.

SHOW answers at once; drawing takes about 19 s, during which all other commands work (INFO shows `busy`), except REBOOT, SETTINGS_RESET and LOADER.

### Rounds: every photo once before any photo again
Button, timer and SHOW use the same round, which is kept in the photo index together with the list. `next` shows a photo that has not been
shown in this round; when all have been shown, a new round begins, never with the photo that was shown last (if there are two or more).
In order, a round follows the list; with `shuffle` every round is mixed anew by the chip's random numbers.
- A photo has had its turn when the panel has confirmed the complete refresh and that has been recorded, whoever asked for it: also with
  SHOW and an id, or with `previous`. A refresh that failed or was cut off does not count: the photo is drawn again.
- Showing a photo **on purpose** (an id, `previous`) that has had its turn already is always possible. It changes nothing in the round.
- `previous` goes back in the photos shown last (up to 16), over restarts too. Where nothing older is known it takes the one before in the list.
- Several `next` in a row before drawing begins look further ahead; the photos skipped stay in line and come in the same round.
- An uploaded photo joins the running round, a deleted one leaves it. Changing `shuffle` mixes or sorts only the photos still to come.
- A new round has begun when its first photo **has been shown**, also if that one was deleted while it was being drawn. Until then `round` in INFO stays [n, n], and photos that are added belong to the old round and
  come first, also when that first refresh has failed or was cut off.
- REORDER begins the round anew, in that order, also with `shuffle`; the next round is mixed again. If the first photo of the new list is the one shown last, this counts as its turn, and the second one comes next: not showing a photo
  twice in a row goes first. Which photo comes first is what INFO says in `pending` as soon as somebody asks for the next one.
- The round survives sleep, restarts, updates and an empty battery. One exception is unavoidable: if the power goes between the end of a refresh and its record (that takes about a second, or up to a quarter of an hour if the photo memory does not take the record at first), or the frame hangs or crashes before it has seen the end of the refresh, that photo is drawn once more. If the
  record fails for another reason, the drawing is remembered in memory that outlives sleep and restarts, and written down before anything else is changed.
- **A photo whose picture cannot be read** keeps its turn. That is: when it was to be drawn, it was read four times, and its checksum was right in none of them. The others of the round go first, and **the round stays open for it**, however long that
  takes. When it is the only one left, the picture on the screen stays, and `pending` or `blocked` names the photo. It is tried again: with a computer after 1, 5, then every 15 minutes; on battery with the next change or press, or when the timer for
  that ends (after 15 minutes, 1 hour, 6 hours, then once a day). There is no number of tries after which it is given up, and no photo that has had its turn is drawn in its place. The round goes on when it can be read, when the owner
  has deleted it, or with a new order.
- INFO names the photo that keeps the round open in `blocked`, and counts all that could not be read in `unreadable`. The owner gets told on the screen as well: the frame draws a page that says so (`shown` 4294967291), once, and not again while it is on
  the screen. It does that when somebody asks for the next photo, when what is on the screen has to go (a deleted photo, a failed refresh), or by itself on the third *occasion*. The first miss of a photo is one, and after that a miss counts once
  in 15 minutes at most, by the clock that runs on in deep sleep (it begins anew if the power was gone). So waking up, restarting or pressing the button many times does not make the number go up. It decides nothing but when this page comes.
- If the panel does not end a refresh three times in a row (`stuck`; a crash in a refresh counts as well), the button or a command still draws at once, but no planned change does, and the screen is not put in order. By itself the frame then draws
  once after 6 hours, then once a day, on battery only. (Before 1.5: not at all.) That is over as soon as a refresh succeeds.

### Settings
| Key | Values |
|---|---|
| `interval` | automatic change in seconds, exactly one of 0 (off), 3600, 7200, 14400, 21600, 86400 (daily) |
| `daily_at` | minutes after midnight, local time, 0..1439; used by "daily" once the clock has been set. One change for each day of the calendar: neither a clock that is put right (by up to six hours) nor daylight saving time brings a second one or leaves one out. Without a clock: every 24 hours. When a computer brings the time back, a day that has had its change does not get another one |
| `shuffle` | 0, 1 |
| `battery_mark` | 0, 1 |
| `name` | up to 31 bytes UTF-8 |

The clock runs on in deep sleep, by an oscillator inside the chip. On one frame it was wrong by 0.05 to 0.24 % then, which is one to three and a half minutes a day; TIME puts it right.

The settings are stored in flash and survive restarts, empty batteries and updates. They are kept in three places, and nothing is said about them before it is certain that every later start finds the same (`DESIGN.md`, section 3).
- **One place out of order costs nothing:** every change is saved at once, and `settings_ok` stays `true`. The frame puts the place right by itself, if it can. INFO counts in `settings_places` how many are in order.
- **More than one out of order at the same time:** it can be that the settings are **not known**. Then `settings_ok` is `false`, INFO leaves them out, none of them can be changed one by one, nothing is planned anew by them (a change that was planned stays planned),
  and the frame goes on looking. That ends when enough of the three can be read again, or with SETTINGS_RESET, which makes new ones with the usual values. Only the owner can ask for that.
- Before 1.5 a change that would have had to write over one of only two good copies was refused with status 6, for hours or for good, and a change that was answered with status 6 could come into force later.

### INFO
| Field | Meaning |
|---|---|
| `product`, `proto`, `fw`, `build`, `mac` | "picpak-family", the protocol version, the version, the start of the ELF checksum, the address |
| `width`, `height`, `frame_bytes` | of a picture |
| `battery_mv`, `battery_pct` | the voltage, and what a usual curve for such cells makes of it: an estimate, nobody has measured this cell. -1 = could not be measured |
| `battery_low`, `battery_locked`, `deferred` | the sign is drawn; no picture change now; picture changes in a row that were left out for that reason |
| `photos`, `slots`, `free` | in the list; places; places for more photos |
| `store` | "ok"; "new": a first list is about to be begun (see "A lost list"); "error": the photo memory cannot be read, or its list is lost |
| `lost` | the list of photos is damaged beyond doubt: only CLEAR helps |
| `damaged` | photos whose header cannot be read, and worn out slots |
| `foreign` | slots with bytes that belong to no photo in the list: of the original software, which are `free`, and worn out ones, which are not; CLEAR erases them, or tries to |
| `erasing` | slots still to be erased |
| `unreadable`, `blocked` | photos whose picture could not be read when it was their turn; the one of them that keeps the round open, 0 = none. `blocked` is new in 1.4 |
| `records` | the number of the newest list; every new one has a higher one, the empty list after CLEAR a much higher one |
| `settings_ok` | `false`: nobody knows the settings. Then the six fields of the next line are left out. Versions before 1.4 sent the usual values in their place |
| `name`, `interval`, `shuffle`, `battery_mark`, `daily_at`, `zone` | the settings. `zone`: [minutes east of UTC, then for each stored clock change UTC seconds, minutes] |
| `settings_gen` | the number of the settings in force. Every saving makes it higher, and so does the frame's own work on the three places, by one or by many; 0 = not known. New in 1.4 |
| `settings_places` | how many of the three places of the settings were in order when the frame looked last: 3 is normal, 0 = the settings are not known. With 2 everything works, but an update to a new version may go back (`DESIGN.md`, section 3). New in 1.5 |
| `update` | "confirmed", "trial", "unknown" |
| `other` | what the other half of the flash holds, by the name in it: "shoebox", "original", "none", "unknown". New in 1.4 |
| `held` | seconds for which the frame still holds still for the loader, 0 = it does not. New in 1.4 |
| `shown` | what a completed refresh has put on the screen: a photo id; 0 = not known for sure; 4294967294 = info page; 4294967293 = welcome page; 4294967291 = the page that says that the next photo cannot be read |
| `pending` | being drawn or still to be drawn, as in `shown`; 0 = nothing; 4294967292 = the first photo of the next round |
| `busy`, `replacing` | being drawn, or its end not yet recorded; a deleted photo may still be visible (ends only with a completed refresh) |
| `round` | [photos of this round that have been shown, photos] |
| `stuck` | refreshes in a row that the panel did not end |
| `next_change_s`, `time`, `uptime_s` | -1 = no change is planned |
| `safe_mode`, `crashes`, `again_s`, `reset`, `wake`, `partition`, `heap`, `bad_frames` | `crashes`: starts in a row that ended in a crash, a watchdog or a brown-out. From 4 on `safe_mode`, from 8 on the frame rests. A copy of the program that the loader starts for the first time begins with 0 (before 1.5 not if it was the same version). `again_s`: after a row of crashes, the seconds until the frame tries a normal start by itself; 0 = as soon as the computer has gone; -1 = there is no such row. New in 1.5. `reset`: why the chip started last (power, software, crash, watchdog, sleep, brownout, usb, other); `wake`: what this waking period began with: reset, button, timer, or release (a button that was held down for good has come free, or the five seconds' rest after a bad contact are over) |
| `panel` | the last refresh: `ok`; `power_on_ms`, `refresh_ms` and `total_ms` = how long it took; `count` = refreshes since the power came on, `ever` = there was one; `rev` = what the panel says about its version |
| `off` | switched off for sleeping: `panel`, `imu` = motion sensor read back, `imu_id`, `wake` = the chip accepted both wake-up sources |
| `sleep` | `lines` = USB data lines at the last wake-up (0 = a computer holds them low), `lines_driven` = the same with the chip's own pull-up on, `check_us`, `boot_ms`, `wakes`, `arm_fails` = sleeps in a row for which the button or the timer could not be switched on as a wake-up source; `cal_sleep`, `cal_cold`, `fix_ms` = clock correction (`fw/main/clock_core.h`); `log` = the last six waking periods, newest first, each `[started by, start ms, awake ms, of it light sleep ms, refreshes]` |

A client must take a field that is missing for "not known", and a value that it does not know for the worst.

### Into the loader
An update writes the flash with the help of the loader in the chip, and the USB signals that lead there reset the chip at any moment. So a program that wants to do that gets the frame to hold still first (`web/src/approach.js`):
1. LOADER with 30. Status 7: a picture is being drawn, something is being stored, or the version is still on trial; ask again every half second or second. After each such answer the frame begins nothing new for ten seconds, so it comes to an
   end. Status 0: the panel is off, everything is written down, and for that many seconds nothing begins: no drawing, no erasing, no change; the button and the timer wait. The answer can take some seconds, so allow twelve.
2. INFO. With `held` above 0 it is the evidence that this program works, on this frame, from this half, in this build, and that it is confirmed. A state in the loader's records does not prove that: it has no checksum.
3. The reset into the loader, at once, with the port left open since that answer. Right before the lines are touched there have to be 5 s left of `held`, also for a second try; if not, ask again from the beginning. And that answer may be 2.5 s old at most: the frame lets go 3 s after the last sign of life of its computer. One answer is good for one reset.
4. In the loader, before anything else: the chip's own watchdog (RWDT) is set to 12 minutes and read back. If that is not possible nothing is written, and the frame is started again. It is fed as long as somebody is there, and never switched off: it gets 5 s
   when the frame is told to start. So a frame that is left alone in there starts by itself. Then the address of the chip is read and compared. (`DESIGN.md`, section 7)

No answer, or not in time: stop, and touch nothing. LOADER with 0 lets go. The hold ends by itself after its time, or when the computer goes. Versions before 1.4 answer with status 2: there two INFO in a row with `busy` false and
`pending` 0 have to do, each answered at once, and that is good for 4 s. A frame that says nothing at all may only be reset after a person has seen that the picture on it stands still (one exception, for the original software: `DESIGN.md`, section 9).

### Bench programs
They (`fw/build.sh bench`) also say `bench: true` and know command 7E for fault injection (`fw/main/bench.c`). A release
answers 7E like any unknown command; `fw/build.sh` and `tests/device.py release` check that.

## Picture format
400 × 300 pixels, 2 bits each: 0 black, 1 white, 2 yellow, 3 red. Four pixels per byte, the leftmost in the top bits, 100
bytes per row, **bottom row first**. 30,000 bytes in all. `orientation` tells viewers how far the upright picture was
turned clockwise before packing (quarter turns): 0 wide, 1 upright with the frame's right side up, 3 with its left side up.
The frame itself only uses it to put the battery sign into the right corner.
