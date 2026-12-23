# USB protocol, version 1

The frame's USB port is the ESP32-C3's built-in USB serial port (VID 303A, PID 1001). The baud rate has no meaning.
Clients: `web/src/protocol.js` (page), `tools/picpak.py` (command line, test unit only). Frame side: `fw/main/proto_core.c`
(framing) and `fw/main/commands.c`.

## Framing
```
A5 5A | version u8 = 1 | type u8 | seq u16 | length u16 | payload (0..4200) | CRC32 u32
```
All numbers are little endian. The CRC32 (zlib) covers everything from `version` to the end of the payload. Every request
gets exactly one answer with type `request | 0x80` and the same `seq`. The first payload byte of an answer is the status;
after an error, a short English text follows.

| Status | Meaning | | Status | Meaning |
|---|---|---|---|---|
| 0 | done | | 5 | picture data damaged (CRC) |
| 1 | bad request | | 6 | flash error |
| 2 | unknown command | | 7 | not possible right now |
| 3 | no such photo | | 8 | safe mode: only INFO and REBOOT |
| 4 | frame is full | | 9 | other protocol version |
| | | | 10 | the photo memory cannot be read: nothing is listed and nothing changed |

The frame also prints log text on the same port, never inside an answer. Receivers skip everything that is not a valid
frame. A damaged request gets no answer: repeat it after a timeout. The frame drops a half received request after 1 s.

A client must check version, type, `seq`, the status byte and the exact length of every answer; an answer without a status byte is
an error, never a success (`web/src/protocol.js` does this for each command).

**Status 7** has three reasons: a picture is being drawn (REBOOT, SETTINGS_RESET), an upload is not complete, or a new version is
still on trial. Until a version has confirmed itself (about a second after a normal start) it changes neither photos nor settings,
because the previous version may be back in a moment.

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
| 30 | DELETE | id u32 | (answered when the photo is erased) |
| 31 | REORDER | ids in the new order, u32 each; photos not named follow after them | |
| 32 | CLEAR | the text `ERASE-ALL-PHOTOS` | (answered when the list is empty; erasing follows, see below) |
| 40 | SHOW | what u8 (0 photo id, 1 next, 2 previous, 3 info page), id u32 | |
| 50 | SETTINGS | lines `key=value` separated by `\n`; all or nothing | JSON like INFO |
| 51 | TIME | UTC seconds u32, minutes east of UTC i16, then 1 to 8 times: UTC seconds of a daylight saving change u32 (0 = none), minutes east of UTC after it i16 | seconds the frame's clock was off, i32 |
| 52 | SETTINGS_RESET | the text `RESET-SETTINGS` | JSON like INFO. Only needed when INFO says `settings_ok: false` |
| 60 | REBOOT | 0 u8 | |

A photo appears in the list only after UPLOAD_END has succeeded. DATA blocks may be repeated but must not leave gaps.
**Exactly once.** `tx` is a number chosen by the sender (1..65535). With `tx`, `crc` and `added`, UPLOAD_END may be repeated when its
answer got lost: a photo that is already stored is found again, even after a restart, and never stored twice. So a client repeats
END, and only sends the photo again when END answers 7 ("no upload running").

**Deleting** first marks the photo in its header, then erases its 32 KiB. CLEAR writes one new, empty index and erases the slots
afterwards. After a power cut the photo is either still there completely or gone, and the erasing goes on at the next start. INFO
shows in `erasing` how many slots are left. After CLEAR has been answered no photo comes back; if it fails or the power is cut
before the answer, either all photos are still there or none.

SHOW answers at once; drawing takes about 19 s, during which all other commands work (INFO shows `busy`), except REBOOT.

### Settings
| Key | Values |
|---|---|
| `interval` | automatic change in seconds, exactly one of 0 (off), 3600, 7200, 14400, 21600, 86400 (daily) |
| `daily_at` | minutes after midnight, local time, 0..1439; used by "daily" once the clock has been set |
| `shuffle` | 0, 1 |
| `battery_mark` | 0, 1 |
| `name` | up to 31 bytes UTF-8 |

They are stored in flash and survive restarts, empty batteries and updates.

### INFO
`product` ("picpak-family"), `proto`, `fw`, `build` (start of the ELF checksum), `mac`, `width`, `height`, `frame_bytes`,
`battery_mv` (-1 = unknown), `battery_pct`, `battery_low`, `battery_locked`, `photos`, `slots`, `free`, `store` ("ok", "error"),
`erasing` (slots still to be erased), `settings_ok`, `update` ("confirmed", "trial"), `shown` (photo id,
0 = unknown, 4294967294 = info page, 4294967293 = welcome page), `pending`, `busy`, `replacing` (the photo last put on the screen has been deleted, and drawing
another one has not begun),
`deferred` (picture changes left out because of the battery), the settings, `next_change_s`
(-1 = off), `time`, `uptime_s`, `safe_mode`, `crashes`, `reset`, `wake` (reset, button, timer), `partition`, `heap`,
`bad_frames`, `panel` (last refresh: `ok`, `count`, times in ms), `off` (switched off for sleeping: `panel`, `imu` = motion sensor
read back, `imu_id`, `wake` = the chip accepted both wake-up sources), `sleep`: `lines` = USB data lines at the last wake-up (0 = a
computer holds them low), `lines_driven` = the same with the chip's own pull-up on, `check_us`, `boot_ms`, `wakes`; `cal_sleep`,
`cal_cold`, `fix_ms` = clock correction (`fw/main/clock_core.h`); `log` = the last six waking periods, newest first, each
`[started by, start ms, awake ms, of it light sleep ms, refreshes]`.

Bench programs (`fw/build.sh bench`) also say `bench: true` and know command 7E for fault injection (`fw/main/bench.c`). A release
answers 7E like any unknown command; `fw/build.sh` and `tests/device.py release` check that.

## Picture format
400 × 300 pixels, 2 bits each: 0 black, 1 white, 2 yellow, 3 red. Four pixels per byte, the leftmost in the top bits, 100
bytes per row, **bottom row first**. 30,000 bytes in all. `orientation` tells viewers how far the upright picture was
turned clockwise before packing (quarter turns): 0 wide, 1 upright with the frame's right side up, 3 with its left side up.
The frame itself only uses it to put the battery sign into the right corner.
