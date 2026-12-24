# Fix round 3: what became of every finding

Final version: program 1.3.0, build `2fb687f68`, SHA-256 `15de023385a25196e2c8f0cee20c8bc7ba56dd173dc32771c4ed7b6d215a6ed2`; bench program with fault injection from the same source, build `f04c7196d`;
page SHA-256 `32928d9f1bcd914d648942a71d47f34472fd01005e57fc9b058bb7d4373a193d`. Reviewed code: `4a006b4` (1.2.0). Evidence files are in `docs/evidence/fix3/`.

> **On the real frame.** The test frame was away until 19:44 UTC on 2026-12-23. The fixes were made and tested without it; since then every test for the real frame has run on it with exactly this program (`tests/frame_back.sh`, logs
> `device-*.txt`). The owner's photos and settings were saved first and put back at the end. "FIXED" means: changed in the code, and shown by tests on this computer; where the real frame has shown it too, the row says so.

"Fails on 1.2.0" means: the same test, run on the reviewed code by `tests/on_old_code.sh`, fails there for the reason that it names (`old-code-*.txt`). The reviewer's own probes from
`review_r3/out/` were run by `tests/reviewer_probes.sh` on 1.2.0, where they give the reviewer's logs, and on 1.3.0 (`reviewer-probes.txt`). A **story** is a run of the whole firmware on the simulated board
(`fw/test/board`: the real `main.c`, drivers, storage and sleep code; chip, flash, panel, battery, button and computer are simulated).

## 1. One line per finding

| Finding | Status | What changed | Regression test → evidence |
|---|---|---|---|
| **S1** restore can erase the only proven program | FIXED | **One decision for every job** (install, update, going back; page and command line) before the first erase: which program is proven to work? Unknown, unfinished, contradictory, tied, used-up or missing records are refused with nothing written, and the refusal says what helps. Accepted without records only: the original program, if it is there byte for byte. The proven half is not touched until the new program is complete, checked and selected. **The class:** a program that only looks whole can never be chosen, because the first 4 KiB of a program are erased first and written last, after its record. The next number is checked before it is used, both records are read back, and the page works out what the loader will take. The command line says "written and selected", not "works". Where nobody can know the answer there is a supervised rescue (`ppflash.mjs rescue`, `RESTORE.md`). | `installer.test.mjs` "S1 …": every pair of record states for every job, with whole and with cut-off programs; the review's seven cases; a power cut at any moment of every job followed by what the page then advises; random lives. `ppflash.test.mjs`: the command line on a simulated port. Fails on 1.2.0 → `page-unit-tests.txt`, `old-code-installer3.txt`. On the real frame: 13 writes cut off (update, first installation, going back), each time the program started that had worked before → `device-interrupted-updates.txt`, `device-interrupted-original.txt` |
| **S2** an acknowledged "Delete all" can be undone; a stale record can erase a live picture | FIXED | Every change of the list is written **twice** and read back before it is reported as done. If both copies are damaged, that is **noticed** (the place after the newest record always holds an older one), and an older list is never used in its place: the frame says `lost`, lists nothing, changes nothing, and only "Delete all" helps, with numbers far above all used ones. A used memory without any index is a loss, not a first use. The slot of an upload is erased only when its header was read and is not that photo; if it cannot be read, nothing is decided at that start. **The class:** "the highest number that survives wins" is gone, and with it "what cannot be read is not there": each sector of the list has to prove what it holds, at every start and before anything is said about the photos. What cannot be proved is written anew, or its sectors are left out. | `test_store3`: 49 steps, each with one copy, both copies or an old record destroyed, with a power cut at every border, and with both; indexes of 1.0 to 1.2 with every single wrong bit; raw search for deleted bytes. Stories `lost`, `late`, `doubt`, `worn`. Fails on 1.2.0 → `host-tests.txt`, `board-stories.txt`, `old-code-store3.txt`, `old-code-board3.txt`. On the real frame: a wrong bit written into one copy of the list, then into both; 12 restarts while it is written → `device-damaged.txt`, `device-faults.txt` |
| **S3** a panel that hangs for good, or a timer that cannot be set, restarts the frame for ever | FIXED | A drawing is counted in the photo memory **before** it begins, and taken back only when it has ended: after 3 in a row that the panel did not end, nothing is drawn by itself any more, only once for a press or a command. The next tries come after 15 minutes and 1 hour, also over restarts. The count of crashes ends only when the frame has slept in order or has worked for two minutes at a computer, no longer after 20 s. Timer and button are set and read back one by one; if one fails: one restart, then sleep with the other one; if both fail: light sleep. The panel is held in reset or put to sleep whenever it does not draw. After 8 crashes in a row (16 on the cable of a computer) the frame sleeps at once; before that it only puts the panel to sleep, and leaves even that out if it was the end of a start before. | Stories `hang` (panel hangs at every drawing), `timer`, `nowake`, `dip` (the voltage breaks down whenever the panel is started), `crash` (a crash at any time after every start, from 12 ms on): at most 81 s awake a day. Fails on 1.2.0: it never stops → `board-stories.txt`, `old-code-board3.txt`. On the real frame: three drawings that never end, timer and button that cannot be switched on → `device-hangs.txt`, `device-faults.txt` |
| **S4** a read miss uses up a photo that nobody has seen | FIXED | Three different things now: shown, waiting, given up. A photo that cannot be read **keeps its turn**: the others of the round go first, the round stays open, the screen stays as it is, and it is tried again (at a computer after 1, 5, then 15 min; on battery at the next change or after 15 min). Only after three separate occasions, 15 min apart or in different waking periods, is it given up for this round; it gets a try at the end of every round, the page says so, and it is in line again as soon as it can be read. The rules that the review calls contradictory are written down once and tested: *previous* and "Show now" may repeat a photo on purpose and count as its turn; a new order starts with its first photo, except if that one was shown last (then this was its turn); while mixed, a new order changes only the list. | `test_round`: every place, both orders, one to three presses, restarts; the review's sequences; random lives with reading faults and an observer of their own. Story `unreadable` (less than an hour, four hours, for good). Fails on 1.2.0 → `host-tests.txt`, `old-code-store3.txt`, `old-code-board3.txt`. On the real frame: the review's case, four bad readings, also as on battery (`miss`), and a wrong bit in a picture → `device-faults.txt`, `device-damaged.txt` |
| **S5** a version on trial can keep wrong settings; the reset is not gated | FIXED | **The storage library no longer runs on the frame.** It erases what it cannot read at the moment, and calls it "never saved" from then on. Our own code reads the raw sectors, each until two readings agree, and changes nothing by reading. Its answers are "there", "never saved" (only if that is certain) and "cannot be read or makes no sense"; the last one is never replaced by the usual settings, never written over, and only the owner's reset ends it. A change is a complete new sector: written where nothing is needed, read back, then put into force by one single bit. So a power cut leaves the old values or the new ones, and older versions can read them. A trial ends well only after half a second of health without a break and after the storage has kept a new value; no sector in use is touched for that. **The class:** a version that is not confirmed cannot write one byte of photos or settings, because the storage itself refuses, not only the commands. | `test_health`: a fault at every single access, a wrong bit, a power cut at any moment, two of them together, on frames with 14 different pasts, partly with ESP-IDF's original library for what the older versions did; random histories in which 1.2 and 1.3 write in turn. The real command dispatcher in every state (`round3_settings.c`). Stories `trial`, `torn`, `refused`, `bit`, `defaults`. Fails on 1.2.0 → `host-tests.txt`, `board-stories.txt`, `old-code-settings3.txt`. On the real frame: eight commands to a version that is not confirmed yet (`gate`), one and two wrong bits in the settings → `device-faults.txt`, `device-damaged.txt` |
| **S6** a torn receipt strands a frame that still works | FIXED | The rest of a note is recognised as what it is. The page offers to remove it, but only if the original software is the one that starts and there is no trace of ours on the frame; then a new copy can be saved and installed. A complete note is never removed or replaced. In every other case the page refuses and says why (`RESTORE.md`, "The note itself was cut off"). The command line has the same (`clear-receipt`). | `installer.test.mjs` "S6 …": the note cut before, while and after it is written, and while going back removes it, the original software changing its data in between; page test "S6 the damaged note …". Fails on 1.2.0 → `page-unit-tests.txt`, `page-browser-tests.txt`, `old-code-installer3.txt`. Not tried on the real frame |
| **S7** erasing may never get further; the warning about the screen can disappear | FIXED | What has been erased is written down every 8 photos and before every sleep, and the search goes on where it stopped; a slot that is blank already is not erased again. On battery 20 s per waking period (was 2 s), and the frame comes back every 15 minutes as long as it gets further. Which photos may be visible is remembered until a drawing has succeeded, also over failed drawings and restarts. "Delete all" also works with an empty list and with a lost one, erases what the original software has left, and writes over all old index sectors. The page says "nothing is left" only when the frame has found every place blank. | Story `erase` (404 places, short waking periods); `test_store3`; `test_round` "a deleted photo on the screen …"; page tests "S7 …". Fails on 1.2.0 → `board-stories.txt`, `old-code-board3.txt`, `old-code-page3.txt`. On the real frame: 12 photos erased in short waking periods, then the whole photo area searched for them → `device-shortwakes.txt`, `device-erased.txt` |
| **S8** an upload can still be stored twice | FIXED | The last eight uploads are part of the index, so they are found even if their photo cannot be read. For older ones an unreadable header means "cannot say" (10), never "not there"; the same if the end of this very upload was cut off and cannot be read yet. The page keeps the numbers of an open upload in the browser, also when it is closed, and asks before it sends. Beyond that it compares: a picture that is on the frame already is not sent again, whoever has sent it. | Stories `ticket`, `doubt`; `protocol.test.mjs` and page tests "S8 …" (the answer lost, the header unreadable, the memory not working, the cable pulled). Fails on 1.2.0 → `board-stories.txt`, `page-browser-tests.txt`, `old-code-page3.txt`. On the real frame: a photo with a wrong bit in its header is found and not stored twice; eight uploads later "cannot say" → `device-damaged.txt` |
| **S9** the page contradicts its own status, sends a removed photo, believes anything, holds too much | FIXED | **Health:** one place (`health.js`) judges what the frame says; every message goes through it, and nothing is called a success while the frame has a problem. "Updated" says nothing about photos except how many the frame lists. **Send:** one lock from the click to the last answer; what is sent is what was in the list at the click. **Validation:** what a frame has to say follows from its version; impossible or contradictory numbers, unknown intervals and a frame that changes during a connection end it. **Memory:** the photo that comes in, its file and the work on it count together, before it is opened. | `page.test.mjs`, `protocol.test.mjs`, browser tests "S9 …", the memory peak measured with many big photos. Fails on 1.2.0 → `page-unit-tests.txt`, `page-browser-tests.txt`, `old-code-page3.txt` |
| **S10** a fixed time zone is not restored; the lock is incomplete | FIXED | Every time zone is put back and compared, also one without clock changes; one that cannot be known is called unknown. Every tool opens the port through one function that locks it, checks the **open** port (not its name) and closes it on any doubt; a second program is refused. What tests read from the photo area goes into a new private folder and is removed at once; the folder is in memory only where the computer offers that (`/dev/shm`), and the documents no longer promise more. `backups/`: only this account can reach the folder. What must not go into a bundle for the family: `NEEDS_JT.md`, item 8. | `test_device.py` (zones), `test_port.py` (contention, a port that changes, wrong device). Fails on 1.2.0 → `host-tests.txt`, `old-code-tools3.txt` |
| **S11** the radio check accepts a partial program | FIXED | The program file is read like the chip reads it: every segment, checksum, SHA-256 and length; then compared byte by byte with the ELF file. The linker's map needs an end mark, so a missing line is noticed. | `test_radio_check.py`: the review's files (208 bytes, last byte missing, last line of the map missing) and cuts in between. Fails on 1.2.0 → `host-tests.txt`, `old-code-tools3.txt`, `firmware-build.txt` |

## 2. Amendment 2: the ways to be awake
The table in `REPORT.md`, "Battery", has every path with its limit and its test. What the review marked, line by line:

| Path | What the review found | Now |
|---|---|---|
| Asleep; early timer; stuck button | no USB or sensor wake-up; a failing timer aborts without end | one restart, then sleep with what works. A wake-up without a reason ends after about 10 ms. Stories `timer`, `nowake`, `rotation` (off: no start in 5 days) |
| Start after a reset, a crash, an empty battery | no limit before the main loop | the watchdog (15 s) is switched on before anything else; crashes are counted before settings and storage are touched. Story `crash` |
| Motion sensor | a failed order was only logged | repeated with every start until the sensor confirms it. Story `sensor` |
| Trial, unknown version | "half a second" was uptime, not health; earlier if it slept | half a second of health without a break, and no sleep before the decision; after 10 s it goes back. Stories `trial`, `refused` |
| Planned change; unreadable photo | up to 2 × count + 1 tries | one search tries each photo that is left once, with up to four readings; then the frame sleeps and comes back later. Story `unreadable` |
| Button | repeated presses had no total limit | 4 min after the last press, 10 min in one piece, and an allowance of 30 min that grows by 1 min in 12. Presses during light sleep are seen. Stories `fidget`, `impatient` |
| Low battery | – | unchanged. Story `lowbatt`. (Corrected in round 4: "15 s a day at most" stood here. That was the result of this one story, not a limit; the fourth review measured 2, 34 and 66 s awake a day at 3.3 V with 0, 24 and 48 presses) |
| Drawing | 66 s is not strictly below 66; not a total limit | the sum of all steps is checked by the compiler, a watch ends it after 76 s, also from light sleep, and 3 such ends in a row stop it. Story `hang` |
| Failed drawing, record, storage, settings | the retry alarm could be bypassed by a crash | the row of retries survives crashes; planned changes wait for it as well. Stories `hang`, `defaults`, `crash` |
| Computer, cable just pulled, suspended computer | evidence, not proof | 4 s after a start, 3 s after the last contact, then asleep; the limits above hold there too. Story `cables`. A computer that talks supplies power: no limit |
| Safe mode | no 4-minute limit in its loop | the same rules as the main loop. Story `crash` |
| The chip's own loader | no limit | **still none**, nothing of ours runs then. The page checks whether the frame has started again and warns before it is closed. If a frame was left there, a line on the page names it, also after the next start of the page, until it is known to have started again. Until then it empties its battery. Tests: `clicks.mjs`, "waits" |

**Energy:** the value 3.50 was wrong with its inputs, it was 3.51; with the times that 1.3.0 needs on the real frame it is 3.52. The inputs are printed with the table now (`battery-estimate.txt`), and also what every limit allows at most. **No current has been measured, and "at least as good as the
original" is not claimed**; the measurement is described in `NEEDS_JT.md`, item 6.

## 3. Claims

| Claim | Status | What changed |
|---|---|---|
| `REPORT.md`: containment of repeated failures, no repeats without exception | FIXED | Rewritten for 1.3.0. The exceptions are listed under "Known limits": the power fails between a drawing and its record; a photo given up after three occasions; the screen has to change and nothing due can be read |
| `USER_GUIDE.md` 53–63: progress of erasing | FIXED | says how far the frame gets by itself, in which steps, and when it waits; how to empty a frame before giving it away |
| `USER_GUIDE.md` 112–117: interrupted installation and going back | FIXED | the promise names what it needs (the same copy, a charged battery), and what to do if the page refuses or speaks of a damaged note |
| `FIX2_REPORT.md`: rows that need the exceptions S1 to S11 | FIXED | note on top, exception in every row concerned |
| `REPORT.md`: 3.50 mAh a day | FIXED | it was 3.51; now 3.52, measured again with 1.3.0, inputs logged |
| `PROTOCOL.md` 63–71 and 79–85 | FIXED | deleting, lost list, repeated uploads and the rules of a round as they are now |
| 1.2 → new version in the middle of a round: not proven | TESTED | `tests/migration.sh`, on the simulated board: 1.2.0 stops in the middle of a round and of erasing, 1.3.0 goes on with the same memory → `migration.txt`. On the real frame: 1.2.0 → 1.3.0 through the page, photos, order and settings kept byte for byte → `device-migration-120-130.txt` |
| Evidence of a bench program called evidence of the release | FIXED | the tables say (bench) where it was one; `REPORT.md` separates what the real frame has shown from what only tests on this computer have |
| Wear: 200 erasures of each index sector for 1600 changes | CHANGED | 400 now, for the second copy: 21,900 per sector in ten years with one change an hour (rated for 100,000). Counts erasures of the simulated flash, says nothing about real endurance |

## 4. The reviewer's own probes
`tests/reviewer_probes.sh` runs copies of them; on 1.2.0 they print what stands in the reviewer's logs. In eight places the copies are changed for 1.3.0, mostly where a probe demanded that something is drawn or
kept that must not be drawn or kept any more; each change and its reason stand in the script. They only report. What they report (`reviewer-probes.txt`):

| Probe | On 1.2.0 | On 1.3.0 |
|---|---|---|
| "last photo two bad reads", "exactly two temporary bad data reads" (S4) | 1, 2, **1**: photo 3 has lost its turn | first probe: 1, 2, 0: nothing is drawn, the round stays open for 3. Second one: 1, 2, 3, because another reading succeeds |
| "third unreadable, double press" (S4) | the second press finds nothing | 1, 2: the photo that was skipped comes, 3 waits |
| "one persistent index bit wrong", "single physical bit error in newest index" (S2) | after "Delete all" the deleted photos are listed again, whole | 0 listed; all 12 places are still to be erased |
| "index absent" (S2) | taken for a new frame, the deleted photos are listed | refused (-7, the list is lost), nothing listed |
| "latest completed draw index bit error" (S2, S3) | photo 2 is drawn again | nothing is drawn again |
| "newest commit damaged + bad header" (S2) | the only copy of the photo is erased | the photo is there and listed |
| "bounded scrub wake", "wake 1" to "wake 6" (S7) | every waking period begins at 404 (12) again and erases the same places | 404, 404, 396, 388, 380, 372: each waking period erases further places and writes that down; the 12 places are blank after five |
| "draw 2 fails, then delete 1" (S7) | no warning that photo 1 may still be visible | warning |
| "post PANIC" (S3) | drawn again after every crash | after three crashes nothing is drawn by itself any more |
| "watch abort boot" (S3) | the count of crashes ends at 0 each time | 1, 2, 3, 4: safe mode. (With the real order of calls the photo memory counts these, see story `hang`) |
| "uncertain upload" (S8) | "surely not stored" for a photo that is there | found |
| "silent read fault", "SETTINGS_RESET" (S5) | confirmed with 86,400 s instead of 7,200; the reset is done, its other values gone | no such line; the reset is refused, nothing has changed. (Status 6: the probe brings the command of 1.2.0 with it, which goes straight to the storage, and the storage refuses by itself. The command of 1.3.0 is refused before that, with 7) |
| `installer-probe` (S1) | going back erases the proven program in four of five cases; contradictory, tied and used-up records are accepted | all refused, 0 steps |
| `receipt-probe` (S6) | every way is refused without a way out | also 0 steps, but the first message names the way out: remove the damaged note |
| `queue-race`, `media-probe`, `postcheck` (S9) | a photo removed from the list while the page waits is stored all the same; two clicks begin two uploads; two photos counted as 600 MB each are accepted; "photos cannot be read" stands next to "Updated. The photos are still on the frame."; "Delete all" is off when the list is empty | the list is locked from the click to the last answer, so the probe's click on "Clear list" waits in vain (exit code 1, that is right); two clicks begin one upload; the second photo is refused with a reason; "The new software runs on the frame … But there is a problem: …"; "Delete all" stays possible |
| `upload-probe` (S9) | interval 17, 404 photos and 404 free, 1.2.0 without `store`: accepted | rejected |
| `audit-probe` (S11) | program cut to 208 bytes, without its last byte, map without its last line: pass | refused |
| `zone-probe` (S10) | a fixed time zone is replaced by the computer's | the same, because the probe has that line of the old `tests/device.py` in itself. What does it now is tested in `test_device.py` |

## 5. Where the review was not followed to the letter
- **S1, "resolve by actual boot/rollback":** the page does not start programs to find out. It asks the person to let the frame start and try again, which is the same thing without a second kind of writing.
- **S2, "quarantine inconsistent pending allocations":** the slot is left alone and looked at again with the next two starts, or until the next upload begins; then it is given up and erased. Otherwise one bad place would stay blocked for ever. A place that three
  starts could not erase, or that holds something nobody can explain, is not used any more until "Delete all".
- **S3, "arm a known-safe button wake and expose diagnostic USB":** the frame does not wait for USB on battery, not even then (amendment 2). It sleeps, the button wakes it, and at a computer it answers in every state.
- **S4, "never mark it seen merely for exhausting tries":** after three separate occasions the round goes on without the photo. Otherwise one damaged photo would stop the frame for good. It is not marked as shown, the page names it, and
  it gets its try at the end of every round.
- **S6, "independently retained pre-install record":** there is none besides the note on the frame. Instead the only two moments in which a note can be torn are recognised by what else is on the frame.
- **S10, permissions of `backups/`:** not changed. The brief says never to touch them; the folder above is closed to other accounts. `NEEDS_JT.md`, item 8 has the command.
- **S11, "compare a regenerated image":** done by `fw/build.sh compare` for the release, not inside the check.
- **"Delete all" when the photo memory cannot be read:** the frame obeys it then, too. The page offers it only if the list is lost for certain, because any other fault may pass, and with it the photos would be gone for nothing.

## 6. Found besides the review
Most of these were found by the simulated board, above all by its random lives, in 1.2.0 or in the first versions of the fixes:
- A panel that is refreshing when the chip restarts goes on by itself and then keeps its high voltage on. It is now held in reset from the first moment of every start, and put to sleep before the chip sleeps.
- A crash while the panel is switched off would have repeated with every start. It is remembered from its first moment, and the next start leaves that step out.
- After a failed read of the settings the times for the next change came from the usual settings and stayed.
- A press while the frame dozed during a drawing was lost.
- One wrong bit in the first word of an index record made another version of it. In records of 1.0 to 1.2 this is noticed now too.
- **A new round counted as begun when its first drawing began**, in 1.2.0 even before that. If that drawing failed and photos were added before the next try, an old photo came again before the new ones had
  been seen (amendment 3). Now a round has begun when its first photo has been shown; until then the old one goes on (story `opening`, `test_round`). The first version of this fix forgot one case, which
  one of 8,000 random lives found: the first photo of a round is deleted while it is being drawn. `test_round` now changes the list during drawings all the time.
- The page sent a photo again if only its title had been changed, or if it was on the frame but damaged there. Both are found by comparing the pictures.
- The loader itself rewrites the start record when a trial begins, and our program when it ends. If the power fails in just that moment the record can keep a state that nobody writes, with a right
  checksum. The loader then starts this version for ever, and 1.2.0 never confirmed itself: a working frame ended in safe mode. Such a version now counts as still on trial: it proves itself, or it goes
  back, also after its first crash (`guard.c`, story `torn`).
- INFO counted the drawing that was still running as one that the panel had not ended, so the new page would have reported a problem with the screen after every photo that was sent. Found by running the
  real page with the whole real firmware (`web/test/browser/board.mjs`); a frame without any trouble is now asked all the time and must never complain (story `calm`).
- The simulated loader of the installer tests is now compared with ESP-IDF's own functions on 106,276 states of the start records (`loader.test.mjs`).
- The storage library of the older versions, when the power fails between a value and its index item: version 1.2 then loses the old value and the new one at its next start. 1.3 finds them again (`test_health library`).
- The scripts for the real frame themselves: all of them have run from beginning to end without it, those that write programs on a simulated chip with its loader (`page-on-chip.txt`,
  `interrupted-on-chip-*.txt`), the one for the owner's photos with 1.2.0 and 1.3.0 on the simulated board (`owner-on-board.txt`).
- **At a computer, no picture change after 24.8 days.** The time of the next try stayed where it was, and after that many days a time long gone looks like one still to come: neither the timer nor a click nor the button drew
  anything any more, until the frame was unplugged. 1.2.0 did that too (story `months`, 60 days: it stops on day 26).
- **A worn-out sector of the photo index.** In 1.2.0, one of the 16 sectors that takes nothing any more left up to 51 deleted photos in the memory for good, or "Delete all" was refused again and again. Now one or two changes
  fail, then its pair is left out, also if the frame sleeps right after the failure (story `worn`, every one of the 16).
- **A gap in the first version of the fix for S2:** the list is written twice, and if only one of the two copies was taken the frame answered "data check failed", which says that nothing has changed. Now it says
  "flash error": the change may have happened. The page then reads the list again (`test_store3 life`, page test "S8 a change that ends with …").
- **Three gaps in the first version of the fix for S3**, found by thousands of random lives: on the cable of a computer that is switched off the limit of 8 crashes did not hold, and the frame would have gone on restarting on its
  battery (story `crash`, "on a dead cable"). And if the button could not be switched on for the wake-up, every power failure counted one crash more, until safe mode ended the planned changes although nothing else was wrong
  (story `nowake`). And if neither the button nor the timer could be switched on, a press of 50 ms was not noticed.
- **Settings that look erased.** If the storage of a used frame reads as blank for a while, that is no longer "never saved": every version writes something there at its first start, before there is a list of photos. 1.2.0 kept a
  new version that had never seen the owner's settings, and wrote the usual ones over them (story `blind`, `test_health stuck`).
- Asking whether an upload had arrived could itself store it, when it was complete and only not ended. The page now gives it up first, then asks.
- An open upload outlived "Delete all" and could be finished afterwards.
- The page kept messages that were no longer true: "was disconnected" on a frame that is connected, "does not answer. Unplug it" on one that answers again, "it is not certain that the new version works" after the frame had said
  how the update ended. They now go or change with the next answer.

**Found by a first extra check of this round's own code.** When the fixes were finished for the first time, three agents that had not written them were asked to break them: the photo store, starts and sleep, page and installer.
Every fault was reproduced first. Those of the firmware and the page have a test that fails on the code before.
- *Photo store* (stories `late`, `doubt`; `test_store3`)
  - A list record that could not be read back was reported as failed, but stayed where it was. If it could be read at a later start, what had been refused happened after all. Now it is overwritten, and every sector has to prove
    what it holds before anything is said about the photos.
  - A record or a header that is read wrongly only now and then was "not there" at one start and there at the next. Now the frame settles it with a new record, or answers "cannot say".
  - A new record could go over the last sign that something newer had been there. A pair of sectors that cannot prove any more to be the older one is left out.
  - A place whose erasing was cut off can look blank and lose that again. The last sector of a place is now erased last, and it holds something until then.
  - "Delete all" did not work while the photo memory could not be read for another reason than a lost list.
  - Lists of 1.2.0 whose last record had been cut off were taken for lost.
- *Starts and sleep* (stories `daily`, `dip`, `fidget`, `chatter`, `nowake`, `misread`)
  - "Once a day" could bring two changes on one day or none, because the chip's two clocks run apart and every computer puts the time right. The plan now says for which day it is.
  - A voltage that breaks down whenever the panel is started made the frame restart without end, on the way to sleep.
  - Right after a start the frame believed for 4 ms that a computer was there, and that filled up the allowance for pressing again.
  - The allowance did not count pictures that took longer, nor very short starts. A button contact that chatters cost up to 330 mAh a day; now the chip rests for five seconds each time, and it is 31 to 65.
  - A stuck button whose release nobody had noticed stayed dead: the hourly look did not look.
  - One misread bit in the loader's record together with one crash threw a confirmed version away.
- *Settings* (`test_health mends`): one bit that changed for good while the frame lay around cost all settings. It is put right by the checksum now; two are never taken for one.
- *Page and installer* (`clicks.mjs`, `installer.test.mjs`)
  - The page could take a frame into its loader in the middle of a drawing; the panel would have kept its high voltage for as long as that lasted. Now it waits until the drawing has ended.
  - It could try to connect a frame by itself and take it into the loader at the same time; then neither worked. An older click could still open the browser's list over what a newer one had begun.
  - Unplugging one frame ended the installation that was prepared for another one.
  - After an installation that had been cut off, or had been given up by the frame, the page asked for a new copy, although only the first one can be used; and it did not say that the new software had already failed once.
  - Two frames that had been left in their loader: the reminder knew only the last one. And it was a message like any other: whoever went on with another frame lost it with the next one. And it was
    written only when the page had finished looking at the frame, not when the cable came out before that. Now it is written as soon as the address is known, and has a line of its own, which stays until the frame is known to
    have started again.
  - "Earlier" and "Later" went by places, not by photos, and could move another photo if the list had just changed. Walking through the settings with the Tab key switched the frame to "once a day".
  - Going back to the original software when there was nothing left to write did not start the frame again.
- *The frame's own memory on the simulated board:* with the exact contents of the real frame a rehearsal of the update showed one more: who plugged the cable in **during** a picture change on battery and pressed the button got another picture and no
  connection. Now every press asks the data line again (story `joins`, device part `cable`).
- *Rejected:* "the page says there is room for 0 more photos while deleted ones are still being erased". A frame, of every version, counts these places as free; only the stand-in frame of the page tests did not. That is corrected.

**Found by the first run on the real frame** (all 23 steps of `tests/frame_back.sh`, on 2026-12-23): no fault of the new program.
- One of 1.2.0 that had stayed: after a single saving that failed the frame said until its next restart that its settings cannot be read, and the page locked the form. A saving that fails leaves no mark now, and the next click saves.
- Three expectations of the test scripts were out of date, and one step of the round trip proved nothing: it looked for a message while the message bar was hidden. It asks for the words of the refusal now.

**Found by a second extra check**, after that run, again by three agents that were asked to break it, with random lives of their own and with faults that had not been simulated so far: cells that are programmed only half,
a flash chip that does not answer for a moment, sectors that refuse, a clock that is lost, two frames that change places in the middle of a job. Each fault was reproduced first, and has a test that fails on the code before.
- *Photo store* (`test_store3`: `begun`, `firm`, `moment`, `refuse`, `dead`, `drift`, `missing`)
  - If the power failed during the very first bytes of a picture the place could still look blank, and a later photo on it could lose bits some day. The last word of a place is now made 0 before the first byte.
  - The header of an upload could be cut off so that it is readable today, but not later. The frame said "stored", and later the photo could not be read (1.2.0 has this fault, too). It is programmed once more before a record says that the photo is there.
  - While the flash chip does not answer for a moment, everything reads as blank and no error is reported: the remains of a deleted photo stayed in a place that counted as free. A place counts as blank only if the index could be seen before and after each sector.
  - An upload tried all places that refuse to be erased, up to 404, and then said "full". Now three, and "flash error".
  - One cell that does not keep its charge, in a frame that has nothing to change, had all pairs of the index written anew with every start, for years. The pair is left out. A dead sector out of use was erased again with every start.
  - The first start after 1.0 or 1.1: a photo whose header could not be read at that moment was dropped from the list, and erased if "Delete all" had not ended yet.
- *Starts, sleep and settings* (stories `days`, `dead`, `undecided`, `stuckbit`; `test_health` `cuts`, `worn`; `test_schedule` `reconnects`)
  - A saving that was cut off in its deciding bit could be in force at one start and not at the next. The first start after it decides for good, also when the sector with the old settings takes nothing any more.
  - A cell of the settings that stays 0 cost up to 72 erasures a day; a storage that takes nothing, some 78 at each wake-up.
  - The name for "nothing in this sector counts any more" could be cut off so that 1.2.0, after going back to it, took the sector for one of its own, found every value twice and erased both.
  - "Daily" when the clock had been lost: a day could have two pictures. When a computer came while the settings could not be read: none. After days at a computer: up to eight minutes early or late.
  - A panel that does not answer took four seconds before each sleep, in which nobody looked at the button; and with a bad contact in the button as well the frame was awake for half of the time.
- *Page and installer* (`clicks.mjs`, `trouble.mjs`, `installer.mjs`, `build.test.mjs`; `jobs.mjs`: random jobs on two frames)
  - It could still take a frame into its loader in the middle of a drawing, if that had begun in the last five seconds.
  - The line about a frame that waits in its loader: once closed it stayed closed when the same frame waited again; a message about one frame hid the line about another; it named frames that had started again; and it was missing when the cable came out
    right after the reset.
  - "Sent" stood at photos that were no longer on the frame, after going back or after a loss, and then "Send" left them out.
  - Of two frames that were updated one after the other only the last one was told how that had ended, and compared with the wrong number of photos.
  - "The new software was tried and did not work" was said when that was not so, and not said when it was.
  - The page file had other bytes when it was built in another folder.

**After that everything ran once more with the final program**, and found nothing: all tests on the computer, also in a fresh clone of the repository (34 logs); 26,000 random lives of the whole firmware
(`board-chance.txt`, `board-chance-more.txt`); and all 23 steps on the real frame, from the update of a 1.2.0 to the owner's photos back in their place (`device-*.txt`; the logs of the first run are in `first-run/`).

## 7. What is not shown
- With hands: the real button (the tests press it inside the program), the cable pulled or plugged in by somebody, a frame that is only on its battery. Every current. Real loss of power: on the frame a cut was a reset of the chip.
- On any frame but this one.
- The simulation knows the order of things and their limits, not the electronics. A power cut stops between or inside operations as the simulated flash knows them.
- What the loader of the chip and Espressif's loader program do in two rare cases was read in their source code, not seen on a frame: that a half without its first sector is skipped, and how a large erase that does not begin at a
  64 KiB border is split up. The page uses only steps whose result it can read back.
- If the damaged note of an installation **and** the rest of a cut-off program come together, the page cannot decide; that needs the supervised rescue in `RESTORE.md`. If the owner has lost the saved copy that the note names, there is
  no way back to the original software.
- Settings: one wrong bit is put right. If two bits of the same record are wrong, or its whole sector is lost, the frame says that its settings cannot be read, and keeps working with the usual ones; they have to be entered again.
- Three faults together, a sector of the settings that takes nothing any more and two power failures at two exact moments, can bring settings from long ago back. The second extra check found that in lives made for it. It is not
  closed ("Known limits" in `REPORT.md`).
- An index sector that is worn out while the battery is taken out after every single try ("Known limits" in `REPORT.md`).
- What 1.2.0 has lost before the update stays lost: values whose place its library had already erased.
- The first start after version 1.0 or 1.1 with **two** headers that cannot be read or look blank at the same time, one of them of a photo that these versions had not listed yet: one of the two photos can be lost (no frame has these versions any more).
- A press of the button can be lost within the first 0.4 s after the battery has come back, and perhaps in safe mode while a panel that does not answer is asked for the last time (two seconds). The next one counts.
- Small things on the page that stay, all harmless: who clicks "Connect frame" and chooses the copy for going back within the next five seconds may have to choose it once more. A second window can show the line about a frame that the
  first one is working on. If the cable comes out in the tenth of a second in which a frame is told to start, the line says that it may still be waiting. And, suspected but not tried: "Check the frame" in the first second of a new
  version can make the loader give that version up; then the one before runs, and the update has to be repeated.
- Back from 1.3.0 to 1.2.0 by a trial that failed: if the power had failed both in the middle of a change of sectors by the library of 1.2.0 and in the middle of the first saving of 1.3.0, 1.2.0 can find no settings. 1.3.0 finds them.

## 8. The interrupted session
The session of 14:24 UTC was not stopped by a runaway allocation. The program `health` used about 350 MB; the 21 TB in the kernel's message are addresses that the address sanitizer reserves and never uses, as it does in every
program built with it. The memory went to about 150 compilers that several test scripts had started at the same time (some 14 GB). Now `fw/test/limits.sh` limits how many run at once, compilers and programs without the sanitizer get
`ulimit -v`, and programs with it, which cannot run under that, get the sanitizer's own limits (`ASAN_OPTIONS`). ESP-IDF's settings library is built once and kept.

There was one real runaway later in this round, in a test that was still being written: the random lives of the installer, 3,000 of them in one process, used 18.8 GB, and the kernel stopped that process at 15:27 UTC, nothing else. The
test keeps checksums that it has already calculated, and with them it kept every 16 MiB copy alive that a simulated owner had saved. Now such a copy goes when nothing else uses it (a `WeakMap` in `installer.test.mjs`); 250 lives in
one process need 397 MB at most. The test in the project runs 80 lives.

FIX3_REPORT_DONE
