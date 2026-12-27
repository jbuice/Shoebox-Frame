# Shoebox

**Your photos. Your frame. No cloud.**

Shoebox is open replacement firmware for the **PICPAK** 4.2" four-colour e-ink frame (ESP32-C3, 400x300,
black/white/red/yellow), and two web pages that are one file each: `install.html` puts it on a frame, `picpak.html`
sends photos to it over USB, from Chrome or Edge (Web Serial). **No phone, no app, no account, no Wi-Fi, no
Bluetooth.** The program on the frame has no code for a radio or a network, so nothing in it can phone home.

> **⚠️ Early release.** Version 1.6.0 passed its independent review ("go with fixes", 26 December 2026); versions
> 1.6.1 to 1.6.4 carry out those fixes and the reviews' follow-up findings, and 1.7.0 simplifies the installer's flow to four screens, as the owner asked.
> Versions 1.6.x and 1.7.0 have run on simulated frames only so far; 1.5.x has been tested on
> one real frame. Battery life compared with the original software has not been measured yet. There is no
> published release yet: if you try it, follow [INSTALL.md](docs/INSTALL.md) exactly and always keep a full copy of
> your frame's original software.

## Install
You need a computer with Chrome or Edge, and a USB cable that carries data (some can only charge).

1. Download **`install.html`** and **`picpak.html`** from the [latest release](../../releases/latest) into one folder.
   (If this project has GitHub Pages switched on, the address of the installer is under "About", at the top right of
   this page, and nothing has to be downloaded.)
2. Open `install.html`. It goes with you step by step: it saves a full copy of your frame's original software on your
   computer and checks it, and only then installs Shoebox. **Keep that copy**: with it you can go back at any time.
3. Open `picpak.html` and send your photos. From now on this is the only page you need.

[docs/INSTALL.md](docs/INSTALL.md) has every step in words, how to undo it, and the known limits. The page for photos is
explained in [docs/USER_GUIDE.md](docs/USER_GUIDE.md).

## No phone. No app. No network.
- **No phone needed.** The factory firmware wants the vendor's phone app and Bluetooth. Shoebox needs only a USB
  cable and a computer with Chrome or Edge. No app to install, no account, no sign-in.
- **It can't get on your network.** The factory firmware has Bluetooth and an optional Wi-Fi cloud sync, so a
  made-in-China IoT gadget would sit on your home network talking to servers you don't control. Shoebox removes
  all of that: the Wi-Fi, Bluetooth and networking code is not even built into the firmware, and the build fails if
  any of it sneaks in (`fw/check_no_radio.py` audits the linked program). With no network stack there is nothing to
  join your Wi-Fi, scan your network or phone home.
- **The pages are offline too.** Each is one self-contained file: no CDN, no analytics, no network requests; a rule in
  the file itself forbids them. Your photos go from your computer to the frame over the cable and nowhere else.

## What it does
- Drag photos onto `picpak.html`, crop them (face-aware, landscape or portrait, fill or fit), and see the exact
  four-colour dithered result before sending.
- Stores about 400 photos on the frame; the button steps through them; optional rotation every 1, 2, 4 or 6 hours
  or daily at a chosen time.
- Every photo is shown once before any repeats, in order or shuffled. Only if the supply fails, or the program stops,
  just when a picture is finished, that one can come once more. A photo that cannot be read is not skipped in silence: the
  frame and the page say which one it is.
- A photo that was deleted stays deleted, and a power cut alone does not take back what the frame has confirmed. If its
  memory is damaged so badly that it cannot know something any more, it says so, and makes nothing up. (What is known to
  be left: [Known limits](#known-limits).)
- Deep sleep between changes. The program has no code that could switch a radio on.
- `install.html` saves and checks a full copy of the original software, installs, updates (photos and settings stay),
  goes back to the original software, and helps a frame that does not start any more. The photo page can only update.
  Since 1.6.0 a first installation gives the frame Shoebox's own start program, so it no longer matters which factory
  version a frame came with: see [Known limits](#known-limits) for the few things the page still checks.

## Screenshots
Both pages in Chrome, taken with a simulated frame (`web/test/browser`).

### Start
The page before a frame is connected. Drop photos at any time; connect when you are ready to send.

![Start](docs/screenshots/01_start.png)

### Connect the frame
Plug in the USB cable, press the frame's button once (it sleeps to save battery), then pick
**USB JTAG/serial debug unit** in Chrome's list. No app, no pairing, no Bluetooth.

![Connect](docs/screenshots/02_connect.png)

### Add photos
Drop JPEG, PNG, WebP or iPhone HEIC photos. Each card shows the exact four-colour result. Per photo:
**Crop & adjust** or **Remove**. Bottom bar: **Show the first new photo right away**, **Clear list**,
**Send to the frame** (every photo is checked after sending).

![Add photos](docs/screenshots/03_add_photos.png)

### Crop & adjust: fill the frame
- **Wide** (400x300) or **Upright** (300x400)
- **Fill the frame** or **Whole photo**
- **Zoom** slider, drag to move, **Turn** 90°, **Automatic** (finds faces and centres on them)
- **Brightness**, **Contrast**, **Colour** sliders and **Style** (dithering method)
- **Reset look**, **Same look for all photos**
- **Title**, and arrows to step to the previous or next photo

The preview has exactly the dots that the frame gets, and shows the edge that the case hides.

![Crop: fill the frame](docs/screenshots/04_editor_fill.png)

### Crop & adjust: whole photo
Shows the entire picture with a **Border** in white, black, yellow or red instead of cutting anything off.

![Crop: whole photo](docs/screenshots/05_editor_whole_photo.png)

### On the frame
What is stored on the frame, in your order, with how much room is left (about 400 photos). Drag or use
the arrows to reorder, **Show now**, **Delete**, **Show next photo**, **Delete all…**. Shows the frame's name,
battery level and the photo on the screen right now.

![On the frame](docs/screenshots/07_on_the_frame.png)

### Settings
- **Name of this frame**
- **Show the next photo by itself:** Off (only when I press the button), 1h, 2h, 4h or 6h (every so many hours), or
  **Daily, at** a chosen time. The page shows when the next change will happen.
- **Mix the photos (random order).** In order or mixed, every photo is shown once before any repeats.
- **Show a small battery sign on the photo when the battery is low**
- **Save settings**, **Show the info page on the frame**
- **Upright photos:** which side of the frame is up when it stands on its short side. If they stand on their heads,
  choose the other side and send them again: the page offers to replace the old ones.

![Settings](docs/screenshots/08_settings.png)

### The installer page
One step on each screen, in plain words, with one button that goes on. When something goes wrong it says what has
happened, what became of your photos, and what to do next. [docs/INSTALL.md](docs/INSTALL.md) has all steps in the same words.

| | |
|---|---|
| ![Connect](docs/screenshots/install_01_welcome.png)<br>One screen to connect: plug in, one press, one click. | ![Save the copy](docs/screenshots/install_08_save.png)<br>First of all: the copy of the original software, the only way back, saved and checked on this computer. |
| ![Do not unplug the frame](docs/screenshots/install_07_work.png)<br>While the page is at work. | ![Done](docs/screenshots/install_11_done.png)<br>Done — only when the frame has said itself that all is well. |
| ![Ready for a new owner](docs/screenshots/install_13_ready.png)<br>The optional step for a frame that is a gift. | ![Something went wrong](docs/screenshots/install_51_trouble_back.png)<br>One of the screens for when something went wrong. |

## Known limits
Shoebox is made for one thing going wrong at a time, whenever that is: the battery dies, the cable comes out, the
browser or the computer stops, the frame is full, a photo is odd or huge, a part of the memory wears out. What is left:
- **Several things at once.** A worn-out part of the memory, for example, and a battery that dies in the same tenth of a
  second in which something is saved. Then it can happen that the frame does not know its settings any more: it says so,
  and you choose them again; the photos stay. In very rare cases like that an older setting can come back.
- **The first moment with the original software** (and with Shoebox 1.2 and 1.3). When `install.html` takes such a frame
  into its loader, the frame does not start again by itself until the page has confirmed that it does. If the cable comes
  out before that, the frame stays dark and waits until its battery is empty. Nothing is lost: plug it in again right
  away, not only the next day, and open the page. It lets the frame start.
- **The short moment of a first installation.** The page replaces the frame's small start program with Shoebox's own,
  at the very end, when everything else is written and checked. These 36 KB are the only such place; how long they take
  is an estimate (usually a second or two; a slow or interrupted connection can stretch it), and the page says when it
  happens. If the cable comes out exactly then, the frame stays dark, and it stays dark until this is finished. Nothing
  is lost: reconnect right away with the round button held down while you plug it in, open `install.html` again, and go
  on with this frame's saved copy — install Shoebox, or bring everything back. What answers then is built into the chip.
- **Which frames the page accepts.** A PICPAK with the same chip (ESP32-C3), at least 16 MB of memory, and a memory
  divided like the two factory layouts we have seen or compatibly with them (the page checks the first rows of the
  frame's own table; a layout it cannot recognize is refused), as long as the frame is not locked (secure boot or
  encrypted memory switched on; no PICPAK seen so far is) and the page could save and check the full copy first. Which
  factory version and start program such a frame came with no longer matters. A frame whose USB download interface is
  switched off never answers at all; the page then cannot see it, or say why.
- **Without your copy of the original software there is no way back.** Keep it; a second place, for example a USB stick, cannot hurt.
- **Tried on one real frame only**, with the original software V1.1.21, and in Chrome on Linux. Nobody has tried the
  pages by hand on Windows or on a Mac yet. The full copy of a second, newer frame (V0.3.5, with a different start
  program and a different division of its memory) has passed every simulated installation, rescue and way back.

More of them, in the same plain words: [docs/INSTALL.md](docs/INSTALL.md#known-limits).

## Versions
- `v1.7.0`: the installer flow J.T. asked for after the first real install: four screens — Connect, Back up, Install,
  Done — plus the browser's own port picker. The first screen is the welcome and the connect step (plug in, press the
  button once, one click; the hold-the-button way appears on the same screen only when the frame is not found or not
  answering). One saved and checked copy on this computer is enough; the page verifies it by itself through the same
  file handle, and a USB stick is optional advice on the Done screen, never a step. Every screen that was only a
  "Go on" click is gone. The two installer invariants of 1.6.3, the capability gate and every recovery path are
  unchanged. The program on the frame does the same as in 1.6.4; only the version number is new.
- `v1.6.4`: the three items the 1.6.3 review left open, nothing else. A frame whose memory layout this page has never
  seen is rejected, never told the story of a damaged note — also when its factory data sits where Shoebox keeps its
  settings; a saved file is claimed only where one is known, never from boot uncertainty; the restore wording says
  exactly what the original ignores; and the test-frame CLI's `clear-receipt` needs the checked copy of the frame.
- `v1.6.3`: the class behind the 1.6.2 review's blocker, closed with two invariants, each enforced in one place and tested.
  - Nothing is written or erased on a frame — no note removal, no record fix-up, nothing — before a full copy of the
    frame is saved and verified; the one exception is the resume of a real interrupted installation, proven by its own
    complete receipt. One gate in the installer's write path holds this, whatever state slips past every other check.
  - "Your frame is ready" and the step for a new owner are offered only when the frame reports healthy storage and
    settings; otherwise the page says what is wrong and leads to the photo page.
- `v1.6.2`: what the review of 1.6.1 found still open, nothing else.
  - An untouched frame whose memory is divided in a way the installer has never seen is now turned away before the
    backup step, with the truth: nothing was written, and no backup was saved. It is never again told the story of an
    interrupted installation, or of a safety copy that does not exist. A frame with a really interrupted installation
    (its receipt is on it) keeps its recovery as before.
  - A power cut inside the boot-chain writes of *going back* now gets the same held-button reconnect screen as one
    during an installation; the single-press hint is left out while the frame may not start by itself.
  - Document and screen texts qualified where the review found them too broad (restore promise, automatic fallback,
    test coverage of the power-cut sweep, which build runs the link audits).
- `v1.6.1`: the fixes of the 1.6.0 review, nothing else.
  - The installer never again reports that the original software "is what starts on the frame" when the frame's start
    program or table is not complete: it says instead that the frame may not start, to keep it connected, and how to go
    on with this frame's saved copy (reconnect with the button held, reopen `install.html`). The moment in which the
    start program is written is now named on the screen, and the two ways out of a cut there are regression-tested.
  - The two tracked pages are rebuilt from these sources (they carried a stale provenance line), and an ordinary test
    run now compares them with a fresh build, as `tools/release.sh` does.
  - The second-stage start program gets the same automated radio/network link audit as the application, against its own
    reviewed library list, and its link inventory is part of the notice review.
  - Documents promise only what the tests showed; see "Known limits".
- `v1.6.0`: both factory variants we have, and compatible layouts, can take Shoebox. A first installation now writes Shoebox's
  own start program and its own division of the memory (one fixed layout, everything inside the first 16 MB), right after the
  checked copy and the rest, so the way back no longer depends on which factory version a frame came with. The page refuses a
  frame for what it can check: wrong chip, locked (secure boot or encrypted memory), memory smaller than 16 MB, an unrecognized
  division of the memory, or no saved and verified copy. Going back restores the whole copy, start program and division
  included, verified byte for byte except for small worn-out places, which the page lists. Updates are
  unchanged and never touch the start program; frames installed with 1.5.x keep working and updating as they are.
- `v1.5.2`: three small fixes after the final review. The program on the frame does the same as in 1.5.1.
  - Both pages: "Do not unplug the frame" stands above the ring that shows the progress, and is seen without scrolling in a
    low window, too. The ring no longer says 100 % while the page is still checking.
  - Photo page: a half-typed time beside "Daily" no longer keeps you from saving "Off" or a change every few hours. The time
    that the frame has comes back.
  - Two documents promised too much: a frame that a page has left waiting may not start again by itself.
- `v1.5.1`: the small findings of the sixth independent review.
  - `install.html` takes a frame with the original software only into its loader while the page is in front, and says before
    that the page has to stay there and the computer awake. No document names a time any more that nobody has measured.
  - If a frame does not start any more, your copy is gone, and what is on the frame cannot be read either, the page stops.
    Up to now it could be told to write Shoebox all the same, without a file of what was there.
  - Photo page: an empty time beside "Daily" no longer keeps you from saving "Off" or a change every few hours.
  - A new, calmer look for both pages, also in dark mode. Only the look is new: every step and every button is where it was.
  - The program on the frame no longer contains the switches that only the tests used.
- `v1.5.0`: the settings are kept as a log in three places, so that one worn-out place or a power cut does not lose them. A
  watchdog lets a frame start again when it is left alone in the middle of an update. A saved copy is never deleted or
  replaced by the page.
- `v1.4.0`: the installer page `install.html`. A deleted photo does not come back when the memory is damaged later. A photo
  that cannot be read is not skipped in silence. On battery every waking period has an end.
- `v1.3.0`: safer storage of settings and photos. Not to be installed any more.
- `v1.2.0`: every photo once before any repeats, also over restarts.
- `v1.1.0`: the findings of the first independent review.
- `v1.0.0`: first complete build.

[docs/OWNER_GUIDE.md](docs/OWNER_GUIDE.md) says how to build, test and publish all of this, [docs/DESIGN.md](docs/DESIGN.md) how it works, on
one page.

## Licence
MIT for our own code. Files derived from [open-picpak](https://github.com/gottz/open-picpak) are MPL-2.0 and keep
their notices. See `THIRD_PARTY.md` and `licenses/`.

Not affiliated with PICPAK.
