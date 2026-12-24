# Things only J.T. can do or see

Please write the answer under each item. Nothing here blocks the build; the test unit has our software 1.2.0 on it. No button press was needed in fix round 2.

## 0. The test frame is with you (nothing to do)
The test frame, serial number **AA:BB:CC:DD:EE:FF**, was unplugged here at 13:26:54 UTC on 2026-12-23. It has version 1.2.0 and had no photos on it.
Try whatever you like. When it is plugged in here again, its photos and settings are saved first, and put back after the tests.
- Please **do not install on other frames yet**: the third review of 1.2.0 said NO-GO for them. Version 1.3.0, which answers that review, is being made now.
- On the test frame please leave out "Restore the original": 1.2.0 can get that wrong in rare cases (finding S1). Everything else on the page is fine to try.
- When you are back: plug it into this computer and **press the button once** (it sleeps by then and does not show up on USB otherwise). The tests then start by themselves.

## 1. Done: button press on the test frame
Asked 2026-12-23 02:05 UTC, the frame was back at 03:54 UTC. Thank you, if that was you. All tests on the frame could then be finished. The tool
no longer lets the original software fall asleep in the middle of a test.

## 2. Is the picture right? (mostly answered by your two photos, 2 minutes left)
`jt_photo_bars.jpg` and `jt_photo_welcome.jpg` settle the main points: right way up, not mirrored, black, white, yellow and red
in the right places, no stripes or shifted lines. They also showed that the case covers about 10 pixels at every edge. The
bottom line of the welcome page touched the case; that line, the longest line of the info page and the battery sign have been
moved inwards since. Still open:
- Send one or two real photos and compare them with the preview: brightness and colours about the same? Too dark or too pale?
- In the preview, the cream edge shows what the case covers. Does the same part of the photo disappear on the frame?

## 3. Upright photos
Send `web/test/fixtures/turned.jpg`. The page assumes that the frame is stood up with its **right** side on top. Which side is
up when it stands on its short side the natural way? (On your photos the button is below the screen, so standing upright the
button is on the left or on the right.) If it is the left side: change it in the page under
Settings, and tell me, so that it becomes the default.

## 4. Button
Cable unplugged. Tell me for each whether it happens:
- short press: next photo, after about 20 seconds; three quick presses: three photos further
- with five photos on it: do you see all five before the first one comes again? Also with "Mix the photos"?
- hold 2 seconds, the light blinks once, let go: previous photo
- hold 5 seconds until the light stays on: info page; is the text readable?

## 5. Connecting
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

## 6. The page on Windows
Everything was tested in Chromium on Linux. Please try in Chrome on Windows: choosing the frame in the list, sending an iPhone
photo (HEIC), and Software → "Check the frame".

## 7. Current, compared with the original software (needs a power profiler or a good multimeter in the battery line)
This decides whether "battery life at least as good as the original" is true. Until then it is only an expectation.
1. Our software, USB unplugged, 30 seconds after the last picture change: sleep current? Expected about 40 µA. More than 60 µA: tell me at once, something is wrong then.
   Less than 60 µA is **not** a pass by itself: what counts is the comparison in point 3.
2. Our software, one picture change by the button: charge in mAh (or average current and duration)? Expected 0.03 to 0.11 mAh.
3. The same two values with the original software, on another frame of the family that still has it (do not install anything there), with the same battery
   voltage, room temperature and picture if possible. Passed = ours needs no more than the original in both.
4. If you have the time: current one hour after pulling the cable in the middle of "Delete all" (the frame then wakes up a few times to finish erasing).

## 8. Copies of the original software of the other frames
Both reviews said not to touch the other frames yet; please wait for the next verdict. The page refuses to install before it has a checked copy
of that very frame. Save it twice, in two places. Please keep these copies somewhere safe: they
contain each frame's serial number and calibration, and cannot be made again after the first update. They also contain the photos and settings
that were on the frame then, so keep them private.

## OWNER NOTE (relayed by Avery, 2026-12-23T13:16 UTC)
J.T. has UNPLUGGED the test frame and taken it on the road to try the page (v1.2.0) on Windows. It is away until he is back (likely this evening). Do host work, simulations and subagent work now; queue the hardware tests and run them when /dev/ttyACM0 with MAC AA:BB:CC:DD:EE:FF reappears. Expect his photos and settings on it when it comes back: back them up first and put them back after tests. Do not wait idle on it.

## OWNER NOTE 2026-12-23T19:44Z: FRAME IS BACK
J.T. plugged the test frame back in at 19:44 UTC. /dev/ttyACM0, serial AA:BB:CC:DD:EE:FF (the test unit, verified). Still on 1.2.0, his photos and settings from the road trip may be on it: back them up first (owner.py), restore them after testing. Run the queued hardware tests now. Same safety rules (BRIEF.md).

## J.T. ANSWER 2026-12-23T19:46Z: Windows page test
J.T. used web/picpak.html v1.2.0 on Windows Chrome on the road: "The page worked well. There were no issues with it from a usability standpoint, but I think it could be made prettier." Windows page check: PASSED (owner). Visual redesign + Shoebox rename planned as a separate round after fix3 GO; do NOT restyle in fix3.
