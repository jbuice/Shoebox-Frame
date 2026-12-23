# Going back to the original software

Every frame needs the copy (16 MiB, `picpak-original-<address>-<checksum>.bin`, or `stock_backup_1.bin` for the test unit) that was
saved from **that** frame. Page and command line use the same code. It accepts a copy only if it has the right length, the
original partition table, both checksums of the original program are right, and the frame's address stands in the serial number
record of its settings. Whether it is *the* copy of this frame is then decided by comparing it with the frame itself.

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

Going back is finished in this order: photo area, the half that is not running, switch-over, the other half, settings, and only then loader and
partition table if they differ. On a frame that was installed with version 1.0 those two do differ. In the moment they are written, less than a
second, an interruption leaves a frame that starts nothing. The way out is the next section.

## If the frame does not react to the computer at all
The chip's own loader is in ROM and cannot be damaged. Unplug USB, hold the button, plug USB in while holding, and let go after
two seconds. The frame then waits for the installer: "Check the frame" on the Software page, then choose the copy. It stays
awake in this state, so do not leave it like that on battery.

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
