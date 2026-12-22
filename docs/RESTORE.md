# Going back to the original software

Every frame needs the copy (16 MiB, `stock_backup_1.bin` or `picpak-original-<address>.bin`) that was saved from **that**
frame. The page and `ppflash.py` compare the address inside the copy with the frame and refuse any other.

**Never run `esptool erase-flash`** on these frames. A full chip erase fails half way and leaves the frame half wiped.

## With the page
Software → "Go back to the original software" → choose the copy.

## Test unit AA:BB:CC:DD:EE:FF, command line
```
cd ~/workspace/projects/picpak
~/.local/share/espenv/bin/python tools/ppflash.py restore-stock backups/AABBCCDDEEFF/stock_backup_1.bin
~/.local/share/espenv/bin/python tools/ppflash.py run
```
This takes about 7½ minutes. Every 1 MiB region is verified by the chip's own checksum, and the start-up region is written
last. `ppflash.py` works only with this one unit. If it is interrupted, run it again.

## Any frame, plain esptool (v5)
First check that the address shown is the one the copy came from:
```
esptool --chip esp32c3 -p PORT --no-stub --after no-reset read-mac
esptool --chip esp32c3 -p PORT --no-stub write-flash --flash-mode keep --flash-freq keep --flash-size keep 0x0 COPY.bin
```

## If the frame does not react to the computer at all
The chip's loader is in ROM and cannot be damaged. Unplug USB, hold the button, plug USB in while holding, and let go after
two seconds. The frame then waits for the installer: use the Software page or the commands above. It stays awake in this
state, so do not leave it like that on battery.

## What our installation changes
| Area | First installation | Update |
|---|---|---|
| 0x0 loader, 0x8000 partition table | replaced (same layout, photo area renamed and limited to the real 16 MiB) | loader only if different |
| 0x9000–0x48FFF original settings, serial number, calibration | **untouched** | untouched |
| 0x49000 which copy starts | written | one record written |
| 0x4C000 our settings (unused by the original software) | cleared | untouched |
| 0x50000 and 0x1D0000 program | both written | only the unused one |
| 0x350000–0xFFFFFF photos | taken over photo by photo | untouched |

The original software keeps its photos in the same area, so they are lost once ours is used.
