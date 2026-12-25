# What the tests have cost the test frame

The test frame is a gift. On 2026-12-24 the owner decided: no stress test runs on it any more, only one short check for each version, and there is to be a running count of what is erased in its flash memory. This is that count.
Flash memory wears out by being erased, 4 KB (one sector) at a time. 100,000 times is the usual figure in the data sheets of such chips. It is not a measurement of this one.

## Where it stands: 2026-12-25, 16:09 UTC, with version 1.5.0 on it, at the end of round 5

| Region | Round 5 | Since the first day | On average for a sector | At most for one sector | Share of 100,000 |
|---|---|---|---|---|---|
| Our settings (3 sectors) | 11 | 1,254 | 418 | 473 | 0.47 % |
| Receipt (1) | 0 | 44 | 44 | 44 | 0.04 % |
| List of photos (16) | 104 | 22,592 | 1,412 | 1,515 | 1.5 % |
| Places for photos (3,232) | 72 | 58,154 | 18 | 249 | 0.25 % |
| Start records (2) | 3 | 402 | 201 | 305 | 0.31 % |
| The two halves for programs (768) | 76 | 24,773 | 32 | 192 | 0.19 % |
| Radio data, the original's settings (65) | 0 | 122 | 2 | 30 | 0.03 % |
| Drawings of the panel | 10 | 1,177 | | | |

- "At most": the highest number of each run, added up as if it had been the same sector every time. The true figure is between the average and this one.
- Everything before round 4 is an estimate. How the numbers were found stands below.
- The list of photos has had the most, 1.5 % by this count. A change of the picture erases four sectors of it, so with a change every hour each of the 16 sectors is erased 6 times a day. All tests together have cost the list
  about as much as eight months of that, and the panel as much as 49 days. No figure for the life of the panel is at hand.
- The loader and the table of partitions are not in the table: by the logs about six times each. 1.0.0 wrote them with each installation and each way back, and leaving 1.0 in round 1 put the original ones back. Since then nothing of ours writes there.

## Run by run

Erased sectors in each region. In brackets: the most for a single sector. Times are UTC. The numbers in brackets behind a run are those of its log in `fix4/rehearsal/`.
From: **M** = measured on the simulated board with the same test (`tests/erases.py`). **L** = counted from the log. **E** = estimated; how, stands below.

| When (UTC) | What | Settings | Receipt | List | Places | Start records | Halves | Drawings | From |
|---|---|---|---|---|---|---|---|---|---|
| 22 Dec 22:25 to 23 Dec 00:34 | 1.0.0: about ten builds written into both halves; the whole memory written back once (each sector), and two more ways back; every part about twice, a full frame once | 29 (16) | 5 (5) | 1,356 (92) | 7,816 (19) | 36 (22) | 3,515 (18) | 84 | E |
| 23 Dec 01:39 to 05:45 | Round 1 (1.1.0): three ways back, the first one with a full photo area; two series of cuts; six updates more, by the numbers of the start records; the bench parts twice, the others once, a full frame once | 28 (18) | 8 (8) | 1,447 (98) | 8,784 (28) | 82 (63) | 5,072 (39) | 98 | E |
| 23 Dec 06:27 to 08:31 | Round 2 (1.2.0): two ways back, one series of cuts, ten updates by the numbers of the start records, every part once, a full frame once | 23 (17) | 6 (6) | 1,579 (107) | 5,194 (25) | 68 (58) | 3,444 (29) | 94 | E |
| 23 Dec 19:44 to 24 Dec 00:13 | Round 3 (1.3.0), first run: all steps of `tests/frame_back.sh`, with a full frame, cuts, and two ways back | 120 (49) | 4 (4) | 3,990 (265) | 5,274 (34) | 47 (36) | 2,519 (21) | 199 | E |
| 24 Dec 04:30 to 06:38 | Round 3, final run: the way back to 1.2.0, then all steps again | 124 (50) | 6 (6) | 3,988 (266) | 5,722 (35) | 53 (41) | 3,231 (24) | 190 | E |
|  | **Before round 4** | 324 (150) | 29 (29) | 12,360 (828) | 32,790 (141) | 286 (220) | 17,781 (131) | 665 |  |
| 24 Dec, 14:27 to 17:27 | What the panel and the last watchdog do in the loader and in sleep. The programs were in RAM; a crash is counted in the settings | 15 (5) | 0 | 16 (1) | 0 | 0 | 0 | 4 | E |
| 16:17 to 18:29 | First rehearsal, logs 02 to 21: update from 1.3.0, `empty`, the six parts of the release program, `page`, `rounds`, `erased` (twice), the bench program with seven parts for faults, six for the battery, `rounds`, `left-alone`, `notice`, `damaged`, `hangs`, `resort`, `shortwakes`, `endless`, `twelve` | 310 (108) | 0 | 2,846 (193) | 4,330 (38) | 6 (6) | 144 (4) | 214 | M, L |
| 18:29 to 18:36 | The original software back, 1.3.0 into both halves, 7 photos (22) | 8 (3) | 2 (2) | 70 (6) | 472 (2) | 9 (5) | 779 (3) | 2 | L, E |
| 18:59 to 19:01 | Update from 1.3.0 (24), `foreign` (26) | 3 (1) | 0 | 834 (53) | 3,232 (1) | 3 (3) | 71 (2) | 1 | L, M |
| 19:01 to 19:13 | The original software back (27), first installation (28) | 9 (3) | 2 (2) | 36 (3) | 416 (1) | 6 (5) | 714 (4) | 1 | L, M |
| 19:13 to 19:40 | The original software back, twice (29, and once more because it had run), 1.3.0 into both halves, 7 photos | 8 (3) | 2 (2) | 70 (6) | 472 (2) | 11 (6) | 779 (4) | 2 | E |
| 19:54 to 20:02 | First complete run, stopped: update, `foreign`, six parts of the release program | 57 (19) | 0 | 1,092 (70) | 3,432 (7) | 3 (3) | 71 (2) | 17 | L, M |
| 20:02 to 20:05 | Updates: a program that crashes at once, twice; six cuts; one complete (32) | 54 (18) | 0 | 30 (2) | 24 (1) | 13 (13) | 434 (9) | 4 | E |
| 20:05 to 20:23 | Going back with three cuts, then complete; first installation: a program that crashes, six cuts, one complete (33) | 40 (14) | 3 (3) | 60 (4) | 520 (2) | 20 (11) | 1,230 (12) | 8 | E |
| 20:24 to 20:28 | Back to 1.3.0 as above, 7 photos (34) | 8 (3) | 2 (2) | 70 (6) | 472 (2) | 9 (5) | 779 (3) | 2 | L, E |
| 20:50 to 21:01 | Second complete run, stopped: update, `foreign`, six parts, `page`, `rounds` | 75 (25) | 0 | 1,262 (81) | 3,496 (9) | 3 (3) | 71 (2) | 43 | L, M |
| 21:01 to 21:20 | Back to 1.3.0, third complete run (stopped after the update), back to 1.3.0 again | 19 (7) | 4 (4) | 160 (14) | 944 (4) | 21 (13) | 1,629 (8) | 4 | L, E |
| 21:22 to 21:53 | Final run: update, `foreign`, six parts, `page`, `rounds`, `erased`, `left-alone` (twice) | 87 (29) | 0 | 1,278 (82) | 3,512 (10) | 3 (3) | 71 (2) | 43 | L, M |
| 21:53 to 22:58 | Final run: the bench program, seven parts for faults, six for the battery, `rounds`, `notice`, `damaged`, `hangs` | 199 (71) | 0 | 2,008 (136) | 3,826 (23) | 3 (3) | 73 (2) | 121 | L, M |
| 22:58 to 23:17 | Final run: `resort`, `shortwakes`, `endless` (stopped after 60 %), 7 photos, update through the photo page, the time zone | 27 (9) | 0 | 292 (21) | 144 (3) | 3 (3) | 71 (2) | 35 | M, E |
| 23:53 to 00:03 | The change of the picture that the frame had planned itself, observed (`rotation`); nothing was written for the test | 0 | 0 | 4 (1) | 0 | 0 | 0 | 1 | M |
|  | **Round 4** | 919 (318) | 15 (15) | 10,128 (679) | 25,292 (105) | 113 (82) | 6,916 (59) | 502 |  |
|  | **Until the end of round 4** | 1,243 (468) | 44 (44) | 22,488 (1,507) | 58,082 (246) | 399 (302) | 24,697 (190) | 1,167 |  |
| 25 Dec, 15:51 to 15:53 | Round 5 (1.5.0): the update from 1.4.0 with the installer page, seven photos on the frame; `page`, first try, ended while the third of its photos was on its way | 5 (3) | 0 | 26 (2) | 24 (1) | 3 (3) | 76 (2) | 3 | L, M |
| 16:01 to 16:02 | `page`, second try, ended after its three photos had arrived | 3 (1) | 0 | 34 (3) | 24 (1) | 0 | 0 | 3 | L |
| 16:07 to 16:09 | `page`, complete; `rotation` | 3 (1) | 0 | 44 (3) | 24 (1) | 0 | 0 | 4 | L |
|  | **Round 5** | 11 (5) | 0 | 104 (8) | 72 (3) | 3 (3) | 76 (2) | 10 |  |
|  | **Since the first day** | 1,254 (473) | 44 (44) | 22,592 (1,515) | 58,154 (249) | 402 (305) | 24,773 (192) | 1,177 |  |

The logs of rounds 1 to 3 and the folders `rehearsal`, `first-run` and `stopped-runs` in `fix4` are in the working repository of the project only. The regions are the ones above. Not in this table: radio data and the original's settings, 18 in round 4 and 122 in all.

**Why `page` ran three times in round 5.** Both times it was the test (`web/test/browser/device.mjs`) that was wrong, not the page and not the frame. On the real frame it had always run without photos, and on the simulated board none of the photos there was on the screen. This time the owner's seven were on the frame, and one of them on its screen. First it took the mark of that one for a photo that it had sent, and went on too early;
then it looked at the pictures before the frame had been asked for all ten. Both times it put everything back, and the owner's photos were compared, every byte. It should have been tried on the simulated board in that state before. Now a photo is on the screen there, each time (`page-photos-sides.txt`).

## Where the numbers come from

**Measured (M).** `tests/erases.py` runs each part of `tests/device.py` on the simulated board, which is the complete program of 1.4.0 on a simulated flash chip, and that chip counts. What a part leaves to be erased is waited for and counted, too.
The release program and the bench program gave the same, except for `rounds` (140 in the list with the release program). In brackets: the most for a single sector.

| Part, with 1.4.0 | Settings | List | Places | Drawings |
|---|---|---|---|---|
| `release` | 0 | 0 | 0 | 0 |
| `storage` | 6 (2) | 126 (8) | 112 (1) | 0 |
| `schedule` | 42 (14) | 14 (1) | 8 (1) | 2 |
| `panel` | 0 | 32 (2) | 24 (1) | 3 |
| `offscreen` | 6 (2) | 44 (3) | 32 (2) | 5 |
| `loader` | 0 | 42 (3) | 24 (1) | 6 |
| `rounds` | 9 (3) | 146 (10) | 40 (1) | 25 |
| `erased` | 0 | 16 (1) | 16 (1) | 0 |
| `page` | 9 (3) | 30 (2) | 24 (1) | 1 |
| `empty` | 0 | 20 (2) | 56 (1) | 1 |
| `restore` | 0 | 34 (3) | 0 | 1 |
| `foreign` | 0 | 814 (51) | 3,232 (1) | 1 |
| `rotation` | 0 | 4 (1) | 0 | 1 |
| `first` | 3 (1) | 20 (2) | 0 | 1 |
| `failures` | 6 (2) | 30 (2) | 24 (1) | 3 |
| `doubts` | 44 (19) | 198 (14) | 34 (2) | 6 |
| `gate` | 6 (2) | 28 (2) | 16 (1) | 3 |
| `miss` | 6 (2) | 72 (5) | 24 (1) | 11 |
| `arming` | 24 (8) | 50 (4) | 16 (1) | 9 |
| `gone` | 6 (2) | 52 (4) | 16 (1) | 9 |
| `limit` | 12 (4) | 34 (3) | 16 (1) | 5 |
| `wake` | 0 | 70 (5) | 32 (1) | 10 |
| `cable` | 0 | 24 (2) | 16 (1) | 3 |
| `lowbatt` | 0 | 60 (4) | 24 (1) | 10 |
| `stuck` | 0 | 32 (2) | 16 (1) | 5 |
| `crash` | 21 (7) | 0 | 0 | 0 |
| `sleep` | 0 | 26 (2) | 16 (1) | 3 |
| `notice` | 6 (2) | 72 (5) | 48 (4) | 10 |
| `damaged` | 35 (12) | 1,076 (69) | 3,472 (4) | 6 |
| `hangs` | 24 (8) | 38 (3) | 16 (1) | 3 |
| `resort` | 24 (8) | 70 (5) | 24 (1) | 12 |
| `shortwakes` | 0 | 90 (6) | 96 (1) | 0 |
| `endless` | 0 | 164 (11) | 24 (1) | 36 |
| `twelve` | 6 (2) | 14 (1) | 8 (1) | 2 |

`empty` and `restore`: `tests/owner.py` with seven photos. `foreign`: `empty`, when the original software has been on the frame since the last time; then each of the 404 places is erased. `rotation`: one change of the picture. `first`: the first start after an installation.

**Counted from the logs (L).** `install_device.mjs` prints how much went over the cable. An update: 284 KB for the half that does not run, which is 71 sectors with the note in it (1.5.0: 304 KB, 76 sectors), and one start record. Going back: 1,728 KB of the photo area, 1,032 and 1,540 KB
of the two halves, 12 KB of our settings, 4 KB for the receipt, 12 KB of start records, 4 KB of radio data. The start record of a new version is written twice more, by the loader ("being tried") and by the version itself ("works"), so an update erases that sector three times.
`tools/ppflash.mjs` uses the same code but prints no amounts; for it the same amounts are taken.

**Estimated (E).**
- Rounds 1 to 3: they were to be measured in the same way, with the old programs on the simulated board. The permission system of the computer refused one command that this needed, so they stay estimates. Which parts ran, and how often, is in their logs. For each part the figures of 1.4.0 were taken and changed by what the older source says: 1.3.0 erased one sector for each saving of the settings, not three; 1.2.0 and older wrote the list once, not twice,
  and saved their settings with the library of ESP-IDF, which hardly ever erases. A full frame: 404 photos sent and deleted.
- The numbers in the start records show updates that have no log: ten in round 2, six in round 1.
- Writes that were cut off: what had been written until then, by the place and the share in the log; each cut also counts as a crash, and that is a saving of the settings.
- 1.0.0: about ten builds while it was being made. That is a guess from the history of the project, and the weakest number here.
- **What nobody wrote down is not in it:** more tries during the development of 1.0.0 to 1.3.0. How many there were cannot be known any more. If they were as much again as all that stands here before round 4, the list would be at 2.3 %.

**Compared with the frame's own counters.** Each change of the list raises INFO `records` by one, and erases two sectors. Each saving of the settings raises `settings_gen` by one, and erases three. For the last run (21:22 to 23:17) the simulated board says 648 changes until the end of `rounds`
with the release program (37 of them, from before the first test, are estimated), then 419 until the end of `rounds` with the bench program, then 749. The frame says 636, 376 and 717. (Taken out: the jumps of 1,000 that the program makes at a start after a change that was cut off, ten and four of them if the rest is to fit, and two jumps of 1,000,000 in
`damaged`, where a lost list is begun anew.) Savings of the settings: 25 until 21:50 and 77 after that by the simulated board, 26 and 76 by the frame. So the measured numbers are right within about a tenth, and rather too high than too low.
**With 1.5.0** `records` still goes up by one for two erased sectors of the list. `settings_gen` goes up by one for each entry, and by 256 more for each place that is erased and taken in anew. In round 5 the list is counted from the frame's own numbers, read by hand (INFO): `records` 2,015,761 before the update, then 2,015,774, 2,015,791 and 2,015,813 after the three tries.
So are the settings: `settings_gen` 102, 879, 1,655 and 2,434, that is three places each time (and two more erases in the update, the proof of the new version, which has no number). The drawings are the panel's own count.

## How it goes on

For each version the test frame gets one short check, once: `owner.py save`, the update through `install_device.mjs`, `owner.py save`, `device.py page`, `device.py rotation`, `owner.py save`. Saving only reads. From 1.4.0 to 1.5.0 that costs, with two changes of the picture:

| Settings | List | Places | Start records | Halves | Drawings | From |
|---|---|---|---|---|---|---|
| 5 (3) | 38 (4) | 24 (1) | 3 (3) | 76 (2) | 3 | M |

146 sectors in all, and not more than 4 times the same one: 0.004 % of 100,000. (In round 5 it was 266, and at most 8 times the same one, because `page` ran three times; and with photos on the frame it changes the list a few times more than here.) Measured with `tests/erases.py update page rotation unplugged`; what the page writes, with the installer on the simulated chip and a program of 300,496 bytes. The five of the settings are the proof that the new version can save, and the change to its format. After that a saving
does not erase three sectors any more, as with 1.4.0, but about three in five savings. If `rotation` sends photos of its own, each of them costs 4 more in the list and 8 in the places.

Whoever runs something on the test frame adds a row here, with the time and what ran, and adds it to the sums. What a part costs: `tests/erases.py PART`, on the simulated board. Whether the row is right: read `records` and `settings_gen` (INFO) before and after.
At the end of this count they were 2,015,813 and 2,434. As long as the frame is plugged in it goes on changing its picture every hour, by the owner's own setting. That is its normal work and not counted here: four sectors of the list and one drawing each time.
