# Shoebox

**Your photos. Your frame. No cloud.**

Shoebox is open replacement firmware and a one-file photo page for the **PICPAK** 4.2" four-colour e-ink frame
(ESP32-C3, 400x300, black/white/red/yellow). It loads photos over USB from Chrome or Edge (Web Serial): **no
phone, no app, no account, no Wi-Fi, no Bluetooth.** The frame never touches your network, and nothing phones home.

> **⚠️ Not ready to install yet.** This is work in progress. The latest independent review found failure paths
> (interrupted installs, flash read errors) that could lose photos or make a frame hard to recover. Do not flash a
> frame you care about until a release is tagged as ready. Always keep a full backup of your frame's original flash.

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

## Versions
- `v1.0.0`: first complete build.
- `v1.1.0`: fix round 1 after the first independent review.
- `v1.2.0`: fix round 2 (no-repeat rotation, safer storage).
- `main`: fix round 3 in progress.

See `docs/USER_GUIDE.md`, `docs/DEVELOPER.md`, `docs/PROTOCOL.md` and `docs/RESTORE.md`.

## Licence
MIT for our own code. Files derived from [open-picpak](https://github.com/gottz/open-picpak) are MPL-2.0 and keep
their notices. See `THIRD_PARTY.md` and `licenses/`.

Not affiliated with PICPAK.
