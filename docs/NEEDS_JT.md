# Things only J.T. can do or see

Please write the answer under each item. Nothing here blocks the build; the test unit has our software on it.

## 1. OPEN: press the button on the test frame once (cable stays plugged in)
Asked 2026-12-23 02:05 UTC. During a test that cuts off an installation, the frame started its original software, exactly as it
should, and that software then switched USB off and went to sleep. Nothing is broken. One short press wakes it; a watcher on this
computer (`tools/catch.sh`) then takes over by itself. The tool has been changed so that this cannot happen again the same way.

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
- hold 2 seconds, the light blinks once, let go: previous photo
- hold 5 seconds until the light stays on: info page; is the text readable?

## 5. Connecting
- Unplug, wait 10 seconds, plug into the PC: Windows should **not** notice it (it sleeps). Press the button once: Windows
  makes its sound, the page connects, and the photo does **not** change. Correct?
- While it is connected, unplug it and press the button after 10 seconds: next photo?

- With "once a day" chosen: does the photo still change at the right time after a week without the cable? (The clock was only
  measured over minutes. Please tell me how many minutes it is off.)

## 6. The page on Windows
Everything was tested in Chromium on Linux. Please try in Chrome on Windows: choosing the frame in the list, sending an iPhone
photo (HEIC), and Software → "Check the frame".

## 7. Sleep current (needs a multimeter or power profiler in the battery line)
Unplug USB, wait until the frame sleeps (30 seconds after the last change), measure the current: expected about 40 µA (that is
what the Tesserae firmware was measured at on the same board). With the original software on another frame, for comparison: ?
If it is much more than 60 µA, tell me the value. If you can record a whole picture change, its charge in mAh would replace the
biggest assumption in the battery estimate (REPORT.md).

## 8. Copies of the original software of the other frames
The page refuses to install before it has saved a copy of that very frame. Please keep these copies somewhere safe: they
contain each frame's serial number and calibration, and cannot be made again later.
