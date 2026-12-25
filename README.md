# Shoebox

**Your photos. Your frame. No cloud.**

Shoebox is open replacement firmware for the **PICPAK** 4.2" four-colour e-ink frame (ESP32-C3, 400x300,
black/white/red/yellow), and two web pages that are one file each: `install.html` puts it on a frame, `picpak.html`
sends photos to it over USB, from Chrome or Edge (Web Serial). **No phone, no app, no account, no Wi-Fi, no
Bluetooth.** The program on the frame has no code for a radio or a network, so nothing in it can phone home.

> **⚠️ Not ready to install yet.** This is work in progress. The last independent review, of version 1.5.0, said "go,
> with fixes". Version 1.5.1 has these fixes, and they have not been reviewed again yet. Do not flash a frame you care
> about until a release is tagged as ready. Always keep a full copy of your frame's original software.

## Install
You need a computer with Chrome or Edge, and a USB cable that carries data (some can only charge).

1. Download **`install.html`** and **`picpak.html`** from the [latest release](../../releases/latest) into one folder.
   (If this project has GitHub Pages switched on, the address of the installer is under "About", at the top right of
   this page, and nothing has to be downloaded.)
2. Open `install.html`. It goes with you step by step: it saves a full copy of your frame's original software on your
   computer and checks it, and only then installs Shoebox. **Keep that copy**: with it you can go back at any time.
3. Open `picpak.html` and send your photos. From now on this is the only page you need.

[docs/INSTALL.md](docs/INSTALL.md) has every step in words, how to undo it, and the known limits. The page for photos is
explained in [docs/USER_GUIDE.md](docs/USER_GUIDE.md), going back and what to do when a frame does not start in
[docs/RESTORE.md](docs/RESTORE.md).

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
  be left: [docs/DESIGN.md](docs/DESIGN.md), section 10.)
- Deep sleep between changes. The program has no code that could switch a radio on.
- `install.html` saves and checks a full copy of the original software, installs, updates (photos and settings stay),
  goes back to the original software, and helps a frame that does not start any more. The photo page can only update.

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
- **Show the next photo by itself:** Off (only when I press the button), every hour, every 2 hours, every 4 hours,
  every 6 hours, or **Daily, at** a chosen time. The page shows when the next change will happen.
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
| ![What you need](docs/screenshots/install_01_welcome.png)<br>What you need, and one button. | ![Connect your frame](docs/screenshots/install_02_held.png)<br>How to connect the frame. |
| ![The copy](docs/screenshots/install_06_why.png)<br>First of all: what the copy of the original software is, and why it belongs in two places. | ![Do not unplug the frame](docs/screenshots/install_07_work.png)<br>While the page is at work. |
| ![Ready](docs/screenshots/install_13_ready.png)<br>Only when the frame has said itself that all is well. | ![Something went wrong](docs/screenshots/install_51_trouble_back.png)<br>One of the screens for when something went wrong. |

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
- **Without your copy of the original software there is no way back.** Keep it in two places.
- **Tried on one frame only**, with the original software V1.1.21, and in Chrome on Linux. Nobody has tried the pages by
  hand on Windows or on a Mac yet.

More of them, in the same plain words: [docs/INSTALL.md](docs/INSTALL.md#known-limits). In detail, for developers:
[docs/DESIGN.md](docs/DESIGN.md), section 10.

## Versions
- `v1.5.1`: the small findings of the sixth independent review.
  - `install.html` takes a frame with the original software only into its loader while the page is in front, and says before
    that the page has to stay there and the computer awake. No document names a time any more that nobody has measured.
  - If a frame does not start any more, your copy is gone, and what is on the frame cannot be read either, the page stops.
    Up to now it could be told to write Shoebox all the same, without a file of what was there.
  - Photo page: an empty time beside "Daily" no longer keeps you from saving "Off" or a change every few hours.
- `v1.5.0`: fix round 5 after the fifth independent review.
  - The settings are a log in three places. Each change is written in two steps, and only counts when it can be read back
    in two of them (or, while two are out of order, in the one that is left): what the frame has once said about its
    settings stays so until somebody changes them, but for the cases in `docs/DESIGN.md`, section 10, in which several
    things fail together. One place that is out of order does not keep anybody from changing them, and one that cannot be
    read is left alone as long as the two others are in order.
  - A frame that waits for the page in its loader has the watchdog of the chip, for 12 minutes after the last word from
    the page, and nothing switches that off any more. What is left: with the original software, 1.2 and 1.3 there is none
    until the page has confirmed it, and one that somebody has put there by hand has none before a page finds it. What helps then: plug it in, and open the page.
  - A crash right after a long sleep does not use up the time that the frame may be awake, and after a row of crashes,
    or of drawings that failed, the frame tries again by itself, later and later.
  - The installer page does not delete a copy any more because it cannot read it back at that moment, and it proposes a new
    name for each one. Before it puts Shoebox on a frame once more without your copy it says what will be lost.
- `v1.4.0`: fix round 4 after the fourth independent review, and an installer page of its own.
  - A deleted photo does not come back when the list of photos gets damaged later, settings are kept in three copies of
    which two must agree, and what cannot be read is not taken for "empty" or "new": the frame says so and changes nothing.
  - A photo that cannot be read keeps the round open until it has been shown or you have deleted it.
  - On battery every waking period of our own program ends after about 12 minutes at the latest, by a watchdog in the
    chip, even if the program hangs. When the cable is pulled out, nothing that was meant for a computer keeps the frame
    awake. (For a frame that waits in the middle of an update or an installation the same was meant, but the watchdog was
    off for a moment at the beginning and at the end. Version 1.5.0 closes that.)
  - `install.html` is new: backup, installation, update, going back and rescue, one step at a time. The photo page can
    only update.
- `v1.3.0`: fix round 3. Not to be installed: the fourth review found the mistakes that 1.4.0 answers.
- `v1.2.0`: fix round 2 (no-repeat rotation, safer storage).
- `v1.1.0`: fix round 1 after the first independent review.
- `v1.0.0`: first complete build.

For developers: [docs/DEVELOPER.md](docs/DEVELOPER.md) (build and tests), [docs/DESIGN.md](docs/DESIGN.md) (the rules that must
always hold, and why they do), [docs/PROTOCOL.md](docs/PROTOCOL.md) (what goes over the cable),
[docs/evidence](docs/evidence/README.md) (the logs of the tests).

## Licence
MIT for our own code. Files derived from [open-picpak](https://github.com/gottz/open-picpak) are MPL-2.0 and keep
their notices. See `THIRD_PARTY.md` and `licenses/`.

Not affiliated with PICPAK.
