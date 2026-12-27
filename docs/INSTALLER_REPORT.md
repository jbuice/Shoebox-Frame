# Installer round: four screens, one copy (version 1.7.0, 2026-12-27)

J.T. did the first real install himself and found the installer "super clunky". He approved the flow **Connect → Back up → Install → Done** and decided
that one saved copy, on the local computer, suffices (2026-12-26). This round changes the flow and the words of `install.html`, and nothing of the safety
rules: the two installer invariants of 1.6.3, the capability gate and every recovery path are exactly as they were. `installer.js`, which holds the write
gate, was not touched at all. No real frame was touched: simulated frames and the ordinary suite only.

## Screens and clicks, before and after

A first installation, happy path, counted from opening the page to the photo page. "Clicks" are clicks on the page and in the browser's own windows
(the port picker counts as two: the line and *Connect*; a save window as one: *Save*). Work/progress screens ask for nothing and are not counted.

| | 1.6.4 | 1.7.0 |
|---|---|---|
| Screens that ask for something | **10** — welcome, connect (held), picker help, "has its original software" (Go on), "first, a copy" (Read the frame), save, second copy, confirm, "Shoebox is on your frame" (Go on), gift question — then ready | **4** — Connect, Back up (save), Install (confirm), Done — plus the browser's own port picker |
| Clicks | **14** (10 on screens, 2 picker, 2 save windows) | **7** (4 on screens, 2 picker, 1 save window) |
| Doing with the frame | the hold-the-button-while-plugging-in dance, first thing | plug in, press the button once |
| Files to save | two, the second by hand on a USB stick | one, checked by the page itself |

## What moved where

- **Welcome + "Connect your frame" (held) + "press once" became one screen.** The first screen is the welcome and the connect step: one sentence on what
  Shoebox is, three short steps (plug in, press once, click **Connect my frame**), and nothing else. The simple way is tried first. The
  hold-the-button-while-plugging-in instructions appear **on the same screen**, as its second mood, only when the frame was not found (the picker came back
  empty twice — the "No frame was chosen" checklist comes in between) or did not answer. "Find my frame" is called "Connect my frame" everywhere now.
- **How the simple way can work at all.** The original software says nothing over USB and switches its socket off a few seconds after a press; the one way
  in is to catch it right after the press. For a frame the browser already knows, the page sees the port appear after the press and uses that moment, as
  the old "press once" way did. For a first visit the browser reports nothing about an unchosen port — but a frame with the original software that can
  still be chosen in the picker has, for the same reason, woken only seconds ago. So on the connect way the choice in the picker counts as the press.
  This widens the one exception of DESIGN.md rule 5 (the stopped picture) from the old last-resort screen to the connect step; the first screen says
  before the press what can happen to the picture, as the rule demands, and the test world's observer holds the same bounds as before (only right after
  a press, a bounded moment, a bounded number of times). The "is the picture still changing?" question stays only where the page truly cannot know, as
  one tap.
- **"Your frame has its original software" is no longer a screen with a Go on button** on the usual way. An untouched frame goes straight to the backup —
  reading changes nothing on it — and the sentence became the first line of the reading progress text. The screen itself stays for the one person for whom
  it is news: whoever came with "Repair it" and finds that the frame answers after all.
- **"First, a copy of the original software" (Read the frame) is gone.** Reading starts by itself right after connect. Its facts about the file (the only
  way back; one frame, one file; it is private) moved onto the save screen, three bullets above the one button.
- **The second copy is gone.** `places` is 1; the "second" and "second-self" screens were removed. The saved file is verified automatically through the
  same file handle ("Checking the saved copy…"), with no second picker and no wording that sounds like loading. Only the downloads fallback — where the
  browser truly writes without a handle the page could read back — still asks the person to choose the file once, and now says why. The Done screen and
  INSTALL.md suggest a USB stick as optional advice, in so many words: "good to have, never a step you owe this page."
- **Install** is unchanged in substance: one confirm ("Install Shoebox"), progress with the amber do-not-unplug box, then the frame's own confirmation.
- **"Shoebox is on your frame" + the gift question + "Your frame is ready" became one Done screen**: confirmed by the frame, where the copy was saved,
  "Open the photo page" as the main button, and "Getting this frame ready as a gift?" as a small secondary link into the existing gift path. The "ready"
  screen remains as the end of the gift step, an update and the way back.

## The invariants, and why they still hold

- **Invariant A (nothing written or erased before a saved and verified full copy, except a resume proven by its receipt).** The one gate in
  `Installer.write()` is untouched — `web/src/installer.js` has no change in this round. On the page's side, every job still calls `keep()` right before
  it writes, and `keep()` still refuses to return until at least one file has been read back in full and found identical (`same()`, byte for byte, same
  sha256); only the *number* of required files changed from two to one. The torn-note story still asserts a complete, re-read file exists before the
  first write; the unfamiliar-layout stories still end with zero writes and no claimed file.
- **Invariant B (Ready/Gift only when the frame reports healthy storage and settings).** The gate in `finished()` is where it was; the new Done screen and
  the gift link sit below it, in the same function, and are unreachable otherwise. The storage/settings-error story now also asserts that the Done screen
  never appears on that path.
- **Capability gate and recovery:** `can()`/`JOBS` and every trouble/recover path are unchanged; all cut and refusal stories of 1.6.x run against the new
  flow and are green, including both power-cuts inside the chain writes with both ways out.

## Tests and pictures

- `tests/all.sh`: ALL TESTS PASSED. The installer browser stories were rewritten for the new flow (same coverage, new paths): the four-screen happy path
  asserts the exact order and that no removed screen appears; new stories for the gift step from Done and for the first screen's second mood; the saving
  story (cancelled, no room, damaged, stick out, permission) now runs against the one copy; wrong frame, foreign chip, sleep of the computer, dead new
  version, and every 1.6.x cut/refusal story are green. The test world's observer allows the rule-5 exception from the connect step under the same bounds
  as from "once", and in fast worlds scales that bound with the clock.
- **Pictures:** retaken for every screen that changed; `02_held`, `06_why`, `09_second` and `11_installed` are gone with their screens, `11_done` is new.
  README and INSTALL.md show the new set; INSTALL.md's step by step was rewritten to the four steps, and the update/go-back/gift sections follow the new
  first screen.

```
24d74f0ce1629c009fd1c80b8acc15ffa550d103f3b5521b457577e69cd3304c  fw/prebuilt/picpak_family.bin   (build 42f56ec9a, version 1.7.0)
b9e8124711868f1de7ad6d32d843f87f2e27e0383189306d8179c54dcd711ccc  web/picpak.html
d3a9ec96e01d8a8c6b17f9959a9ca60b0e2ebccbb2db070536d936501f46b53a  web/install.html
```

**Still open, unchanged:** the first real installation of 1.6.x/1.7.0 (supervised, on the new frame); the short check on the test frame; the step without
the cable; the battery with a meter (R9); both pages by hand on Windows; the Overlay part of the publishing script. README.md still carries the
early-release warning, and nothing has been published.
