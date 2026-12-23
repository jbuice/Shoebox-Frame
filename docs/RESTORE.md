# Going back to the original software

Every frame needs the copy (16 MiB, `picpak-original-<address>.bin`, a second one `picpak-original-<address>-<checksum>.bin`, or `stock_backup_1.bin`
for the test unit) that was saved from **that** frame. Page and command line use the same code. It accepts a copy only if it has the right length, the
original partition table, both checksums of the original program are right, the frame's address stands in the serial number
record of its settings, and nothing of our software is in it. Then the question is whether it is *the* copy of this frame:
- **Before the first installation** all 16 MiB of the frame must be the same as the copy, byte for byte. Then its checksum is written on the frame, as a
  note (the "receipt"). A complete note is never replaced and never removed, except as the very last step of going back.
- **Afterwards**, for repeating an interrupted installation and for going back, only the copy with exactly the checksum in the note is accepted.
- Loader and partition table are never written. If those on the frame are not the ones in the copy, going back is refused.

**Never run `esptool erase-flash`** on these frames. A full chip erase fails half way and leaves the frame half wiped.
Do not write a copy with plain `esptool` either: it knows nothing about addresses, copies and interruptions. (An earlier edition
of this page suggested it.)

## With the page
"Software" → "Go back to the original software" → choose the copy. The page names the frame and asks. All photos on it are lost.

## Test unit AA:BB:CC:DD:EE:FF, command line
```
cd ~/workspace/projects/picpak
node tools/ppflash.mjs restore-stock backups/AABBCCDDEEFF/stock_backup_1.bin
node tools/ppflash.mjs compare backups/AABBCCDDEEFF/stock_backup_1.bin        is every byte the same? (1 minute)
```
`ppflash.mjs` opens only this one unit and has no command that writes to an arbitrary place.

## If it is interrupted
Whenever the installer is cut off, there is a program on the frame that has proved that it works, and that one starts.

| When | What the frame does | What to do |
|---|---|---|
| Installing over the original software | it starts its original software | "Check the frame" and install again with the same copy |
| Update | it starts the version it had, photos stay | connect it and update again |
| Going back, until the original program is complete | it still starts our software, but photos may be gone | go back again with the same copy |
| Going back, after that | it starts the original software, or waits for the computer | go back again with the same copy |

A program is written into the half that is not running. Its first piece (4 KiB) is erased first and written last, after the start record that names this
half. Without that piece nothing can start there, whatever a power cut has left of the record. After every start record both are read back, and the
page works out which program the frame's loader will take now. Only then does it go on.

Going back is done in this order: photo area, settings of the original software, the original program into the half that is not running, then into its own
half if that is another one, our settings, start records, the other half, a comparison of everything, and last the note. If it is interrupted, the note is
still there and the same copy is accepted again.

"Written" is not the same as "works". The page says that an installation or update has succeeded only after the frame has said so itself. The command line
tool ends earlier: it says what is written and selected, and `python3 tools/picpak.py info` or `ppflash.mjs bootlog` shows what became of it.

**One moment is not in our hands.** At the first start of a new version the frame's own loader rewrites the start record of that version, to note the one try, and
soon after that the new version rewrites it once more to confirm itself. Each takes some hundredths of a second. If the frame loses all power exactly then (with a
charged battery, pulling the cable does not do that), the version before starts again in most cases. But the record can also be left complete with a senseless state. Then the
loader starts the new version every time, as if it had been tried already. From 1.3 on our software notices that and behaves as on trial: if it works it confirms itself and the record is in
order again; if it does not, or crashes, it goes back to the version before. Only a version that crashes before it can do anything at all would start again and again. The version before it is
untouched then, and the supervised rescue below helps. This was tried in the simulation, never seen on a frame.

### The note itself was cut off
The note is the first thing that an installation writes and the last thing that going back removes. If the power fails in just that moment, the rest of a note
is left. It names no copy. The original software starts, changes its own settings and photos, and then no copy fits any more. The page says so and offers to
**remove the damaged note**; then save a new copy and install (`ppflash.mjs clear-receipt` does the same). Only a damaged note is removed, and only
if the original software is the one that starts and there is no trace of ours on the frame: no program, no piece of one, no settings. Otherwise the frame was not at one of
these two moments, a new copy would not be a copy of the original state, and the page refuses. That is a case for the supervised rescue below.

## If the frame does not react to the computer at all
The chip's own loader is in ROM and cannot be damaged. Unplug USB, hold the button, plug USB in while holding, and let go after
two seconds. The frame then waits for the installer: "Check the frame" on the Software page, then choose the copy. It stays
awake in this state, so do not leave it like that on battery.

## When the page refuses
Before anything is erased, one function decides which program on the frame is proven to work. If there is a doubt it writes nothing at all, and the frame goes on
as before. A program that merely looks complete is no proof. What the page says, and what helps:

| It says | It means | What you can do |
|---|---|---|
| An update has not finished yet | a new version is being tried | let the frame start, wait a minute, try again. A version that fails is dropped at the next start |
| ... does not say clearly which of its programs works: **unknown state**, **both start records are lost**, **never tried** | the loader's records do not tell the whole story | the same. If that changes nothing: supervised rescue. If an installation had been begun: go back with your copy, then install |
| ... **one of its two start records is damaged**, or they **were lost once** | the running program can still speak for itself | connect the frame and click "Update now", which writes a new record. Then everything is possible again |
| ... **name the same one**, **have the same number**, **numbers are used up**, **no start record says ...**, **the one that it should start is damaged** | the records contradict each other. Our installer never leaves that behind | supervised rescue |
| What the frame says about its program and what is in its memory do not agree | another program is running than the records say, or the answer is an old one | connect the frame again and repeat. If that changes nothing: supervised rescue |
| This is not the copy that was saved ... | the note on the frame names another one | choose the other copy. A new one does not count. If the right one is lost for good, the frame goes on with the software it has, and ours can still be updated; but there is no way back any more, and an installation that was only begun cannot be finished |
| The copy is not the same as the memory of the frame now | the original software has changed something since | save a new copy, then install |
| The software on the frame is not where the copy has it | the original software has updated itself after an installation was begun | go back with this copy, then install |
| This frame has its original software already ... | there is no complete note, and it runs the original software anyway | nothing. To go back to an older state of the original software: supervised rescue |
| The note on the frame that names its copy is missing | our software runs, but nobody can say which copy belongs to it | supervised rescue |
| The note on the frame cannot be removed | something of ours is on the frame, so this is not the first or last moment | supervised rescue |
| The start program of this frame is not the one in the copy | loader or partition table are not the original ones. Our version 1.0 replaced both | see below, version 1.0 |

If the original program is still in one half byte for byte, going back needs no record at all: it is accepted with every state of the records.

*Version 1.0* replaced the loader and the partition table. No such frame exists besides the test unit, and that one has its original loader and table again.
Version 1.1.0 (commit `1aba9fd`) still has the code that goes back from there.

A frame that its maker has never updated has only one start record, made by its loader. That is accepted for a first installation. None of ours was like that:
seen in the simulation only.

## Supervised rescue
For a frame where the page refuses and nothing in the table helps. Not for a family member alone: somebody has to look at the frame, decide which program works, and
answer for that. The tool cannot know it, that is why the page refuses. It needs the saved copy, the command line, and the address of the frame as `ALLOWED_MAC` in
`tools/ttycheck.py`: the tool opens no other one.
```
node tools/ppflash.mjs info --stay                      what the start records and the note say; the frame stays in its loader
node tools/ppflash.mjs backup before-rescue.bin --stay  everything as it is now, so that nothing gets lost whatever is decided
node tools/ppflash.mjs bootlog 5                        what really starts: "Loaded app from partition at offset 0x50000" is half 0, 0x1d0000 is half 1
node tools/ppflash.mjs run                              let it run, and look at it
```
1. A program works if you have seen it work: the frame shows a picture after a press of its button, or it answers `python3 tools/picpak.py info`. Starting is not
   enough. If the log shows the same half again and again with `rst:` in between, that program crashes.
2. `node tools/ppflash.mjs rescue COPY.bin 1` goes back to the original software and keeps the program in half 1 until the original is complete in the other half
   (0 for half 0). If no program works, say `none`: then nothing is kept, and until the original is written nothing works that did not work before.
3. If it is interrupted, give the same command again, with the same number. Once the original program is complete it is recognised and kept, whatever the number says.
4. `node tools/ppflash.mjs compare COPY.bin` compares all 16 MiB. After that the frame is like on its first day, and ours can be installed as usual.

What the rescue does not relax: the copy has to be complete, startable and from this very frame, the frame's loader has to be the one in the copy, and if there is a complete
note, it has to name this copy. Only if the note is missing or damaged do you answer for the copy as well: it must be the one from before the first installation.

## An older version of our software
The page never installs an older version, and none is installed by itself: a new version that fails its trial has not written anything to the photo memory or the settings yet, so the version before it
finds everything as it was. If somebody installs an older one all the same (command line, an older page), this happens to the photos. Tried with both programs on the same simulated flash:

| From → to | What happens to the photos |
|---|---|
| 1.3 → 1.2 | 1.2 does not know the list of 1.3 and looks for the photos by their own headers. All are there, in the order in which they were sent, and a new round begins. **But photos that were deleted and not erased yet are there again** (after "Delete all", unplugged at once). And if there is no photo left at all, 1.2 says that the photo memory cannot be read, and nothing helps there except 1.3 |
| 1.3 → 1.2 → 1.3 | 1.3 goes on with what 1.2 has left behind, also in the last case |
| 1.2 → 1.1 | 1.1 finds all photos and can add new ones, but their order may be lost |
| 1.2 → 1.1 → 1.2 | **mixes up the list.** 1.2 takes its own old list for the newest one: photos deleted under 1.1 are listed as damaged, and one with a number used twice can be missing. Nothing is overwritten. Seen on the test frame too (`evidence/fix2/device-120-110-120.txt`). The way out is "Delete all" and sending them again. No frame except the test unit ever had 1.1 |

So before somebody goes back to 1.2: delete what has to go, and leave the frame plugged in until the page no longer mentions deleted photos.

## What our installation changes
| Area | First installation | Update |
|---|---|---|
| 0x0 loader, 0x8000 partition table | **never** | **never** |
| 0x9000–0x48FFF original settings, serial number; 0x4B000 calibration | **never** | **never** |
| 0x49000 start records: which half starts | one of two, the other stays | one of two, the other stays |
| 0x4C000–0x4EFFF our settings (unused by the original software) | cleared | untouched |
| 0x4F000 note (receipt): checksum and address of the copy | written | untouched |
| 0x50000 and 0x1D0000 program | only the half that is not running; the original program stays in the other | only the half that is not running |
| 0x350000–0xFFFFFF photos | taken over photo by photo by the new software | untouched |

The first *update* after an installation therefore replaces the original program in the other half. From then on the saved copy is the
only way back. The original software keeps its photos in the same area as ours, so they are lost once ours is used.
