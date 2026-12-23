# Shoebox

**Your photos. Your frame. No cloud.**

Shoebox is open replacement firmware and a one-file photo page for the **PICPAK** 4.2" four-colour e-ink frame
(ESP32-C3, 400x300, black/white/red/yellow). It loads photos over USB from Chrome or Edge (Web Serial), with no app,
no account, no Wi-Fi and no Bluetooth. Nothing phones home.

> **⚠️ Not ready to install yet.** This is work in progress. The latest independent review found failure paths
> (interrupted installs, flash read errors) that could lose photos or make a frame hard to recover. Do not flash a
> frame you care about until a release is tagged as ready. Always keep a full backup of your frame's original flash.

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
