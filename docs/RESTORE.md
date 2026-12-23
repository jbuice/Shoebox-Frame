# Going back to the original software

Every frame needs the copy (16 MiB, `picpak-original-<address>-<checksum>.bin`, or `stock_backup_1.bin` for the test unit) that was
saved from **that** frame. Page and command line use the same code. It accepts a copy only if it has the right length, the
original partition table, both checksums of the original program are right, the frame's address stands in the serial number
record of its settings, and nothing of our software is in it. Then the question is whether it is *the* copy of this frame:
- **Before the first installation** all 16 MiB of the frame must be the same as the copy, byte for byte. Then its checksum is written on the frame (the
  receipt). A receipt that is there is never replaced.
- **Afterwards**, for repeating an interrupted installation and for going back, only the copy with exactly the checksum in the receipt is accepted.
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
| When | What the frame does | What to do |
|---|---|---|
| Installing over the original software | it starts its original software | "Check the frame" and install again; the copy you have stays valid |
| Update | it starts the old or the new version, photos stay | "Check the frame" and look; update again if needed |
| Going back, first part (photos area, second program half) | it still starts our software | go back again with the same copy |
| Going back, last part | it starts the original software, or waits for the computer | go back again with the same copy |

Going back is finished in this order: photo area, the half that is not running, switch-over, the other half, settings, start records, a
comparison of everything, and last the receipt. If it is interrupted, the receipt is still there and the same copy is accepted again.

If the *receipt itself* is cut off while it is written during a first installation, nothing else has been changed yet. The original software
starts, and it may change its own settings; then the old copy is no longer the same as the frame, and the page asks for a new one.

## If the frame does not react to the computer at all
The chip's own loader is in ROM and cannot be damaged. Unplug USB, hold the button, plug USB in while holding, and let go after
two seconds. The frame then waits for the installer: "Check the frame" on the Software page, then choose the copy. It stays
awake in this state, so do not leave it like that on battery.

## Frames that the installer refuses
Nothing is erased when there is a doubt. The page then says what is wrong, and somebody has to look at the frame by hand:
- *Loader or partition table differ from the copy*: a frame installed with our version 1.0, which replaced both. No such frame exists besides the
  test unit, and that one has its original loader and table again. Version 1.1.0 (commit `1aba9fd`) still has the code that goes back from there.
- *The records that say which half starts are missing, damaged, contradict each other, or belong to a version still on trial*: let the frame start,
  wait a minute, try again. An unfinished version is dropped by the loader at the next start. A frame whose records are completely blank
  (never updated by its maker) is refused too; none of ours was like that, so it has not been tried.
- *What the frame says about its running program is not what its memory says*: the same.

## An older version of our software
Version 1.2 keeps its list of photos in a new form and takes over the list of 1.1. Version 1.1 does not know the new form: on the simulated flash it
still found all photos by their own headers and could add new ones, but their order may be lost. This way back is not offered by the page.

**Going 1.2 → 1.1 → 1.2 mixes up the list.** At the second update 1.2 finds its own old list and takes it for the newest one. Seen on the test frame (`evidence/fix2/device-120-110-120.txt`, the
order was the old one) and on the simulated flash: photos deleted under 1.1 are listed as damaged, and one with a number used twice can be missing from the
list. Nothing is overwritten. The way out is "Delete all photos" and sending them again. This cannot happen by itself: a new version that fails its trial has not
written to the list yet. And no frame except the test unit ever had version 1.1.

## What our installation changes
| Area | First installation | Update |
|---|---|---|
| 0x0 loader, 0x8000 partition table | **never** | **never** |
| 0x9000–0x48FFF original settings, serial number, calibration | **never** | **never** |
| 0x49000 which half starts | one of two records, the other stays | one of two records |
| 0x4C000–0x4EFFF our settings (unused by the original software) | cleared | untouched |
| 0x4F000 receipt: checksums and address of the copy | written | untouched |
| 0x50000 and 0x1D0000 program | only the half that is not running; the original program stays in the other | only the half that is not running |
| 0x350000–0xFFFFFF photos | taken over photo by photo by the new software | untouched |

The first *update* after an installation therefore replaces the original program in the other half. From then on the saved copy is the
only way back. The original software keeps its photos in the same area as ours, so they are lost once ours is used.
