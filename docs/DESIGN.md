# How Shoebox is built

The frame: ESP32-C3, 4.2" four-colour e-ink panel, 400×300, a button, a battery, USB. The program (`fw/main`, C, ESP-IDF) sleeps, and wakes up for the button, the timer or a cable. Two pages (`web/src`), each built into one file without any network access, talk to it over USB:
`picpak.html` for photos, settings and updates, `install.html` for the copy of the original software, the installation, the way back and the rescue.

## The rules that must hold
1. **Photos.** A deleted photo never comes back. What cannot be read is neither "empty" nor "free": the frame says so and changes nothing. What it has confirmed to the computer is still so after the next start.
2. **Rounds.** Every photo is shown once before any repeats, in order or mixed. A photo that cannot be read keeps the round open until it has been shown or its owner has deleted it. A new order begins a new round.
3. **Power.** On battery every waking period ends by itself, by a watchdog in the chip, also if the program hangs. Work that cannot be done now waits for the timer. After a row of crashes or failed drawings the frame tries again later and later.
4. **Programs.** At every moment something that is proven to work can start, or the job can be begun again from the loader in the chip. Proven is: our program that has just said so over USB, or the original one, byte for byte as in the owner's copy.
   The photo page and updates never write the start program (0x0) or the table that divides the memory (0x8000). Only the installer writes them, and only after the copy rules of its job: a first installation puts Shoebox's own there (one fixed table for every frame, everything inside the first 16 MiB), a repair writes them anew, first of all when they are broken, and the way back writes the ones in the owner's copy. Everything else is in place and checked before they are touched, so the moment in which the frame cannot start by itself is the writing of these 36 KiB and nothing more; the loader in the chip (the button held while the cable goes in) leads out of it, whatever is on the frame. The original program is only written over when the copy has been checked again, nothing above 16 MiB is touched, and never `erase-flash`.
5. **The cable.** The page asks the frame to hold still before it takes it into its loader, so that no drawing is interrupted. While it is there a watchdog of 12 minutes should let it start again if nobody comes back.
   Nobody should rely on that: it only counts once the page has set it and read it back. If the cable comes out or the page is closed before (original software, Shoebox 1.2 and 1.3), or the button was held down while plugging in and the page never finds the frame, the frame waits until its battery is empty. What helps is to connect it again right away.
   One exception, the installer's ways to a frame with the original software that begin with a press of its button, asked for by the page (since 1.7.0 the connect step, "Connect my frame"; and the last way, "Now press the button on the frame once"): such a frame can only be caught in the seconds after a press, while it draws the picture that the press has begun. The screen says so before the press.
6. **Files.** A file that the owner has saved is never deleted, emptied or replaced.

## The memory
| From | What |
|---|---|
| 0x0 | the start program, and at 0x8000 the table that divides the memory. The factory ones until a first installation of 1.6.0 or later, Shoebox's own from then on; the way back brings the factory ones back from the copy |
| 0x9000 | settings of the original software, never touched by our program; 0x49000: start records (which half starts) |
| 0x4C000 | our settings, three sectors. Each is a log of entries with a checksum; an entry is prepared and then sealed, and it counts when two of the three have it. A sector is erased only after the two others hold everything (`three_core.c`) |
| 0x4F000 | the receipt: checksum of the owner's copy. Written first by an installation, removed last on the way back |
| 0x50000, 0x1D0000 | the two halves for programs, 1.5 MiB each. The last sector of a half has the installer's note with the first settings |
| 0x350000 | the list of photos: eight pairs of sectors, used in turn, each list written twice (`store_core.c`) |
| behind it, up to 16 MiB | the photos, 404 places of 32 KiB, used in turn so that they wear evenly |

A new program gets one try. It confirms itself after it has read settings and photos and seen that the storage works; otherwise the one before it starts again. An older version than the one on the frame does not stay on it.
The start program enforces the one try, and Shoebox's own one and every factory one seen do it the same way (all come from ESP-IDF, and use the same start records): trial and way back work under both, so frames installed before 1.6.0 go on as they are.

## The protocol
`A5 5A | version 1 | type | seq u16 | length u16 | payload | CRC32`, little endian. Each request gets one answer of type `request | 0x80`; its first byte is the status, 0 = done. The numbers are in `fw/main/commands.h`, the client is `web/src/protocol.js`, a small one for the command line `tools/picpak.py`.
A picture is 30,000 bytes, two bits for each dot: black, white, yellow, red. INFO is JSON and says everything that the pages show. After a flash error nobody can say whether a change has happened: ask INFO and LIST.

## Known limits
The design is for one thing going wrong at a time. If two of the three settings sectors fail together, or one is worn out and the supply fails in just the wrong tenth of a second, the settings can be unknown (then the owner chooses them again) or, very rarely, an older one. Photos are not affected.
Between the end of a drawing and its record, about a second, a power cut lets one photo come twice. The current has never been measured, so nothing is claimed about the battery compared with the original software. More, in plain words: [INSTALL.md](INSTALL.md#known-limits).

The long version of this page, with each rule of the settings log, the protocol byte by byte and all reviews, is in the branch `test-archive` of the working repository.
