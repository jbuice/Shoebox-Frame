# Things only J.T. can do or see

Please write the answer under each item. None of it stops the work; items 1 to 4 and 6 need your eyes or your hands.
**Please look at item 8 first:** two photos that show your room are in the repository on GitHub.

## 0. The test frame is back, tested, and yours again
You plugged it in at 19:44 UTC on 2026-12-23. All tests of version 1.3.0 have run on it since (`REPORT.md`, "What was tested on the real frame"). Before them your photos and settings were saved, after them put back.
**It has version 1.3.0 now.** Please:
1. Have a look at it: are your photos there, in your order, and your settings?
2. If so, delete the saved photos from this computer. In the project folder: `~/.local/share/espenv/bin/python tests/owner.py forget owner-photos-first`, and `rm -r owner-photos-raw` (a copy of the whole memory of the frame as you brought it back,
   with your photos in it; only your account can read it).
3. Please **do not install on other frames yet**, not before the next review has said yes.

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
  With a simulated button that works on the real frame; nobody has pressed the real one.
- **new in 1.3.0:** press once, plug the cable into the PC *while the screen is flickering*, and press again: does Windows notice the frame within a second or two, and does the photo that is being drawn stay?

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

## 5. The page on Windows (answered)
You used it in Chrome on Windows on 2026-12-23, with version 1.2.0: "The page worked well." Thank you. Nothing to do here. Making it prettier, and the new name, come after this round.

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
- **Not** the project folder: `backups/`, `owner-photos-first/` and `owner-photos-raw/` contain what was on your frame. These three have never been in the repository.
- **The repository is on GitHub already.** It was pushed there on 2026-12-23 (remote `github`, the last time at 16:17 UTC, up to commit `6ecf7a8`). In it are `docs/jt_photo_bars.jpg` and `docs/jt_photo_welcome.jpg`, which show
  your room, and in `docs/evidence/` the address and the running times of your test frame. Whether other people can see it there I do not know: I have not looked. Please check that it is private. If it is public and you do not want
  that, make it private first; then these files can be taken out, also from its history. What is there is the state of that moment: the page and the program of 1.2.0, and the first part of the work on 1.3.0. Nothing has
  been pushed from this computer since.
- `backups/` can be read by every user account of this computer that can open your home folder; at the moment that is none besides yours. If you want it to stay that way whatever happens to the
  home folder: `chmod 700 ~/workspace/projects/picpak/backups`. The files themselves stay as they are.

## Done
- **Button press on the test frame**: asked 2026-12-23 02:05 UTC, the frame was back at 03:54 UTC. Thank you, if that was you. No button press was needed in fix rounds 2 and 3.
- **The frame's return** and **the page on Windows**: see your two notes below.

## OWNER NOTE (relayed by Avery, 2026-12-23T13:16 UTC)
J.T. has UNPLUGGED the test frame and taken it on the road to try the page (v1.2.0) on Windows. It is away until he is back (likely this evening). Do host work, simulations and subagent work now; queue the hardware tests and run them when /dev/ttyACM0 with MAC AA:BB:CC:DD:EE:FF reappears. Expect his photos and settings on it when it comes back: back them up first and put them back after tests. Do not wait idle on it.

## OWNER NOTE 2026-12-23T19:44Z: FRAME IS BACK
J.T. plugged the test frame back in at 19:44 UTC. /dev/ttyACM0, serial AA:BB:CC:DD:EE:FF (the test unit, verified). Still on 1.2.0, his photos and settings from the road trip may be on it: back them up first (owner.py), restore them after testing. Run the queued hardware tests now. Same safety rules (BRIEF.md).

## J.T. ANSWER 2026-12-23T19:46Z: Windows page test
J.T. used web/picpak.html v1.2.0 on Windows Chrome on the road: "The page worked well. There were no issues with it from a usability standpoint, but I think it could be made prettier." Windows page check: PASSED (owner). Visual redesign + Shoebox rename planned as a separate round after fix3 GO; do NOT restyle in fix3.

## OWNER NOTE 2026-12-24T14:07Z: FIX4 BRIEF AMENDED, READ IT NOW
J.T.: "This firmware needs to be easily installable for anyone. I am making the project public on GitHub." The owner-only page becomes a PUBLIC step-by-step installer page for any PICPAK owner (see the AMENDMENT at the end of FIX4_BRIEF.md). Re-read FIX4_BRIEF.md before continuing; tell your subagents.
