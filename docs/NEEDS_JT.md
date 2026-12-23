# Things only J.T. can do or see

Please write the answer under each item. Nothing here stops the work on version 1.3.0, but the tests on the real frame (item 0) are missing until the test frame is back.

## 0. The test frame is with you
The test frame, serial number **AA:BB:CC:DD:EE:FF**, was unplugged here at 13:26:54 UTC on 2026-12-23. It had version 1.2.0 and no photos on it. Try whatever you like.
- Please **do not install on other frames yet**: the third review of 1.2.0 said NO-GO for them. Version 1.3.0 answers that review; it has not been on a real frame so far.
- On the test frame please leave out "Go back to the original software" while it has 1.2.0: that version can get it wrong in rare cases (finding S1). Everything else on the page is fine to try.

**When you are back:**
1. Plug it into this computer and **press its button once**. (It sleeps by then and does not show up on USB otherwise.)
2. The tests do not start by themselves. In the project folder: `bash tests/frame_back.sh`. It takes about two hours and needs no button press. It first saves the photos and settings that are on
   the frame into a folder that only you can read (`owner-photos/`), and puts them back at the end. If something fails it stops, and says how to go on or how to end it with your photos back on the frame. Its logs are in `docs/evidence/fix3/`.
3. After that the frame has 1.3.0, your photos and your settings. Have a look at them; then `~/.local/share/espenv/bin/python tests/owner.py forget owner-photos` deletes the saved photos.

## 1. Is the picture right? (mostly answered by your two photos, 2 minutes left)
`jt_photo_bars.jpg` and `jt_photo_welcome.jpg` settle the main points: right way up, not mirrored, black, white, yellow and red
in the right places, no stripes or shifted lines. They also showed that the case covers about 10 pixels at every edge. The
bottom line of the welcome page touched the case; that line, the longest line of the info page and the battery sign have been
moved inwards since. Still open:
- Send one or two real photos and compare them with the preview: brightness and colours about the same? Too dark or too pale?
- In the preview, the cream edge shows what the case covers. Does the same part of the photo disappear on the frame?

## 2. Upright photos
Send `web/test/fixtures/turned.jpg`. The page assumes that the frame is stood up with its **right** side on top. Which side is
up when it stands on its short side the natural way? (On your photos the button is below the screen, so standing upright the
button is on the left or on the right.) If it is the left side: change it in the page under
Settings, and tell me, so that it becomes the default.

## 3. Button
Cable unplugged. Tell me for each whether it happens:
- short press: next photo, after about 20 seconds; three quick presses: three photos further
- with five photos on it: do you see all five before the first one comes again? Also with "Mix the photos"?
- hold 2 seconds, the light blinks once, let go: previous photo
- hold 5 seconds until the light stays on: info page; is the text readable?
- **new in 1.3.0:** press once, and once more *while the screen is flickering*: does another photo follow right after the first? The frame dozes while it draws and has to notice the press in its sleep.
  That works on the simulated board; nobody has seen it on the real one.

## 4. Connecting
- Unplug, wait 10 seconds, plug into the PC: Windows should **not** notice it (it sleeps). Press the button once: Windows
  makes its sound, the page connects, and the photo does **not** change. Correct?
- While it is connected, unplug it and press the button after 10 seconds: next photo?
- Without the cable: does it go back to sleep at once after the picture change? The frame looks at its USB data lines for that. With
  the cable in, the tests could show only that it recognises a computer; that open lines read "no computer" has to be seen
  without the cable. How to check: press the button without the cable, wait a minute, connect, press the button once, then run
  `~/.local/share/espenv/bin/python tools/picpak.py info`. In `sleep` → `log`, the line `["button", …]` should say about 19000 (milliseconds
  awake), not 23000 or more.
- With "once a day" chosen: does the photo still change at the right time after a week without the cable? (The clock was only
  measured over minutes. Please tell me how many minutes it is off.)

## 5. The page on Windows
Everything was tested in Chromium on Linux. Please try in Chrome on Windows: choosing the frame in the list, sending an iPhone
photo (HEIC), and Software → "Check the frame". With 1.3.0 also: update from 1.2.0 through the page.

## 6. Current, compared with the original software (needs a power profiler or a good multimeter in the battery line)
This decides whether "battery life at least as good as the original" is true. Until then it is only an expectation.
1. Our software, USB unplugged, 30 seconds after the last picture change: sleep current? Expected about 40 µA. More than 60 µA: tell me at once, something is wrong then.
   Less than 60 µA is **not** a pass by itself: what counts is the comparison in point 3.
2. Our software, one picture change by the button: charge in mAh (or average current and duration)? Expected 0.03 to 0.11 mAh.
3. The same two values with the original software, on another frame of the family that still has it (do not install anything there), with the same battery
   voltage, room temperature and picture if possible. Passed = ours needs no more than the original in both.
4. If you have the time: current over the first hour after pulling the cable in the middle of "Delete all". The frame then wakes up every 15 minutes for about 20 seconds until everything is erased.

## 7. Copies of the original software of the other frames
All three reviews said not to touch the other frames yet; please wait for the next verdict. The page refuses to install before it has a checked copy
of that very frame. Save it twice, in two places. Please keep these copies somewhere safe: they
contain each frame's serial number and calibration, and cannot be made again after the first update. They also contain the photos and settings
that were on the frame then, so keep them private.

Before a frame gets our software for the first time, please compare its start program with the one of the test frame. Only with that one it was seen that the original software comes back by
itself when a new program does not work. On this computer: `head -c 32768 COPY.bin | sha256sum` has to print
`f2d1da4ca3351d4ffb64afa8b04a263da30f67a81f0f5826bccbef03699a4c48`. If it prints something else, please do not install on that frame, and tell me.

## 8. What to give away, and what not
- The family needs one file: **`web/picpak.html`** (and `docs/USER_GUIDE.md` or a print of it). It contains the program for the frame and all licences.
- **Not** the project folder or its repository: `docs/jt_photo_*.jpg` show your room, `docs/evidence/` has the address and the running times of your test frame, `backups/` and `owner-photos/` contain
  what was on it. Before publishing the repository anywhere, take these out, also from its history.
- `backups/` can be read by every user account of this computer that can open your home folder; at the moment that is none besides yours. If you want it to stay that way whatever happens to the
  home folder: `chmod 700 ~/workspace/projects/picpak/backups`. The files themselves stay as they are.

## Done
- **Button press on the test frame**: asked 2026-12-23 02:05 UTC, the frame was back at 03:54 UTC. Thank you, if that was you. No button press was needed in fix rounds 2 and 3.

## OWNER NOTE (relayed by Avery, 2026-12-23T13:16 UTC)
J.T. has UNPLUGGED the test frame and taken it on the road to try the page (v1.2.0) on Windows. It is away until he is back (likely this evening). Do host work, simulations and subagent work now; queue the hardware tests and run them when /dev/ttyACM0 with MAC AA:BB:CC:DD:EE:FF reappears. Expect his photos and settings on it when it comes back: back them up first and put them back after tests. Do not wait idle on it.
