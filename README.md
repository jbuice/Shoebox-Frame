# Shoebox

**Your photos. Your frame. No cloud.**

Shoebox is open replacement firmware and a one-file photo page for the **PICPAK** 4.2" four-colour e-ink frame
(ESP32-C3, 400x300, black/white/red/yellow). It loads photos over USB from Chrome or Edge (Web Serial): **no
phone, no app, no account, no Wi-Fi, no Bluetooth.** The frame never touches your network, and nothing phones home.

> **⚠️ Not ready to install yet.** This is work in progress. The latest independent review found failure paths in
> version 1.2.0 (interrupted installs, flash read errors) that could lose photos or make a frame hard to recover.
> Version 1.3.0 answers them, but so far it has only been tested on a computer: it has not run on a real frame, and
> it has not been reviewed again. Do not flash a frame you care about until a release is tagged as ready. Always keep
> a full backup of your frame's original flash.

## No phone. No app. No network.
- **No phone needed.** The factory firmware wants the vendor's phone app and Bluetooth. Shoebox needs only a USB
  cable and a computer with Chrome or Edge. No app to install, no account, no sign-in.
- **It can't get on your network.** The factory firmware has Bluetooth and an optional Wi-Fi cloud sync, so a
  made-in-China IoT gadget would sit on your home network talking to servers you don't control. Shoebox removes
  all of that: the Wi-Fi, Bluetooth and networking code is not even built into the firmware, and the build fails if
  any of it sneaks in (`fw/check_no_radio.py` audits the linked program). With no network stack there is nothing to
  join your Wi-Fi, scan your network or phone home.
- **The page is offline too.** `web/picpak.html` is one self-contained file: no CDN, no analytics, no network
  requests. Your photos go from your computer to the frame over the cable and nowhere else.

## What it does
- Drag photos onto `web/picpak.html` (one offline file), crop them (face-aware, landscape or portrait, fill or fit),
  and see the exact four-colour dithered result before sending.
- Stores about 400 photos on the frame; the button steps through them; optional rotation every 1, 2, 4 or 6 hours
  or daily at a chosen time.
- Every photo is shown once before any repeats, in order or shuffled.
- Deep sleep between changes for long battery life; radios are off.
- Installs and restores firmware from the same page, keeping the original factory firmware restorable.

## Screenshots

Everything happens in one page, `web/picpak.html`, opened in Chrome or Edge. These were taken with a simulated
frame (`web/test/browser/shots.mjs`); the page still says "Photo Frame" until the Shoebox name lands in it.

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

The preview is exactly what the frame will show, including the edge hidden by the case.

![Crop: fill the frame](docs/screenshots/04_editor_fill.png)

### Crop & adjust: whole photo
Shows the entire picture with a **Border** in white, black, yellow or red instead of cutting anything off.

![Crop: whole photo](docs/screenshots/05_editor_whole_photo.png)

### On the frame
What is stored on the frame, in the order it shows them, with how much room is left (about 400 photos). Drag or use
the arrows to reorder, **Show now**, **Delete**, **Show next photo**, **Delete all…**. Shows the frame's name,
battery level and the photo on the screen right now.

![On the frame](docs/screenshots/07_on_the_frame.png)

### Settings
- **Name of this frame**
- **Show the next photo by itself:** Off (only when I press the button), every hour, every 2 hours, every 4 hours,
  every 6 hours, or **Daily at** a chosen time. The page shows when the next change will happen.
- **Mix the photos (random order).** In order or mixed, every photo is shown once before any repeats.
- **Show a small battery sign on the photo when the battery is low**
- **Save settings**, **Show the info page on the frame**
- **Upright photos:** which side of the frame is up when it stands on its short side

![Settings](docs/screenshots/08_settings.png)

### Software
- **Check the frame**, then install Shoebox (after saving and verifying a full copy of the original software) or
  **Update now** (photos and settings stay)
- **Go back to the original software** from the copy saved from that frame
- **About this page:** version, the no-internet promise, and the MPL source of the open-picpak parts, saved
  straight from the page

![Software](docs/screenshots/09_software.png)

Sample photos: [dog](https://commons.wikimedia.org/wiki/File:Dog_in_Chacachacare.jpg),
[Paris at Christmas](https://commons.wikimedia.org/wiki/File:Avenue_des_Champs-Elys%C3%A9es,_Paris_12_December_2020.jpg)
and [beach](https://commons.wikimedia.org/wiki/File:Arambol_Beach_post_sunset.jpg) from Wikimedia Commons (CC0);
astronaut Eileen Collins from the test fixtures (NASA, public domain; NASA does not endorse this project).

## Versions
- `v1.0.0`: first complete build.
- `v1.1.0`: fix round 1 after the first independent review.
- `v1.2.0`: fix round 2 (no-repeat rotation, safer storage).
- `main`: 1.3.0, fix round 3 after the third independent review (`docs/FIX3_REPORT.md`). Not tested on a real frame yet.

See `docs/USER_GUIDE.md`, `docs/DEVELOPER.md`, `docs/PROTOCOL.md` and `docs/RESTORE.md`.

## Licence
MIT for our own code. Files derived from [open-picpak](https://github.com/gottz/open-picpak) are MPL-2.0 and keep
their notices. See `THIRD_PARTY.md` and `licenses/`.

Not affiliated with PICPAK.
