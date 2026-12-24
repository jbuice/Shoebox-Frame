# Things only J.T. can do or see

This page is for version 1.4.0 (fix round 4, 2026-12-24). Please write the answer under each item. None of it stops the work.
**Items 1 and 2 matter most:** one decision before the project becomes public, and one test without the cable that nobody here can do.

## 0. The test frame
**PLEASE PRESS THE BUTTON OF THE TEST FRAME ONCE, short, with the cable plugged in (asked 2026-12-24, 19:20 UTC).** Only its button can wake it now: a script of mine failed between two test runs and let the frame start its *original* software, and that one switches USB off
after a few seconds. Nothing is broken and nothing is lost: the original software is complete on the frame, and your seven photos, their order, your settings and the time zone are saved in `owner-photos-fix4`, compared byte for byte. After the press a program here catches the frame within a second or two
and goes on by itself. The picture may stop in the middle of changing; that is all right. **One press is enough. After it, please leave the frame plugged in and do not press again** until this line says that it is free. That will be about four hours after the press.
If nobody can reach the frame: it only sleeps, no harm is done, and everything that needs no frame goes on meanwhile. Item 1 can be answered at any time; everything else is for afterwards.
1. Please look at it: are your photos there, in your order, and your settings?
2. If so, the copies of your photos on this computer are no longer needed. In the project folder:
   `~/.local/share/espenv/bin/python tests/owner.py forget owner-photos-fix4` (it deletes the folder only if the frame has everything that is in it), then `rm -r owner-photos-first owner-photos-raw` (from the round before; the second one is
   a copy of the whole memory of the frame of 2026-12-23, with your photos in it).
3. **Please do not install on other frames yet**, not before the next review has said yes.

## 1. Before the project becomes public: a decision
The files of today are clean: no photo of your room, no address of your frame, no name of a computer or folder (`tools/privacy_check.py` looks for that). **But git keeps every old version, and in the old versions all of that is still there**: `docs/jt_photo_bars.jpg` and
`docs/jt_photo_welcome.jpg`, which show your room, and the address of the test frame in about a hundred files. Both are also in what was pushed to GitHub (remote `github`, up to commit `b05fcf3`). I have not looked whether other people can see it there, and I have
pushed nothing.

`docs/RELEASE.md`, section 1, has the two ways with all commands. In short:
- **A, recommended:** a new, empty repository on GitHub gets a clean copy without the history. The old one stays private, or you delete it. It must never be made public, not even after new commits.
- **B:** the old one becomes public as it is, with everything in it, for good.

Please tell me A or B, or do it yourself. Until then: is the old repository on GitHub private? (On github.com it says so next to its name.)

## 2. The frame without its cable (2 minutes of work, then an hour and a quarter of waiting)
Every test here runs with the cable in, because the tests need it. A test program can pretend that there is no computer, and with that the frame is asleep again right after each picture change. What nobody has seen yet with 1.4.0 is the same with the cable really out. The frame
writes down how long it was awake, so you only have to press:
1. On the photo page, choose "every hour".
2. Pull out the cable. Wait half a minute. Press the button once, short: the picture changes, that takes about 20 seconds.
3. Wait two minutes, press once more.
4. Leave it without the cable for an hour and a quarter. The picture should change once by itself.
5. Plug it in, press the button once, and on this computer, in the project folder: `~/.local/share/espenv/bin/python tools/picpak.py info`. Or just tell me, and I read it.

At `"sleep"`, `"log"` stand the last six times it was awake, the newest first. Good are lines like `["button", 30, 19500, 17900, 1]` and `["timer", 30, 19500, 17900, 1]`: the third number is the time awake in thousandths of a second. **If the third number is above 25000 in a line
that begins with "button" or "timer" and was without the cable, please tell me.** (The line from step 5 itself is longer, that is the computer.)

If you can leave the cable out for a week with "once a day": does the picture change at the right time, and how many minutes is it off?

## 3. The button and the light
Cable out. Does each of these happen?
- a short press: the next photo; three quick presses: three photos further
- with five photos on it: all five come before the first one comes again, also with "Mix the photos"
- hold 2 seconds, the light blinks once, let go: the photo before
- hold 5 seconds until the light stays on: the info page. Can you read it?
- press once, and once more *while the screen flickers*: another photo follows right after the first
- press once, plug the cable into the PC *while the screen flickers*, and press again: Windows notices the frame within a second or two, and the photo that is being drawn stays

## 4. Is the picture right?
Your two photos of 2026-12-23 settled the main points: right way up, not mirrored, colours in the right places. Still open:
- Send one or two real photos and compare them with the preview: brightness and colours about the same?
- In the preview, the cream edge shows what the case covers. Does the same part of the photo disappear on the frame?
- **Upright photos:** send `web/test/fixtures/turned.jpg`. The page assumes that an upright frame stands with its **right** side on top. Is that so when you stand it up the natural way? If not: change it in the page under Settings, and tell me, so that it becomes the default.

## 5. The way in when a frame says nothing at all
The installer page has a last way to a frame that does not start any more: *cable out, hold the button, plug the cable in while you hold it.* Other owners of this kind of frame have written that it then waits in the start program of the chip. I could not try that, it needs a hand. If you
try it: the picture stays as it is, and the button does nothing. Then open `web/install.html`, connect, and choose "Stop here": the frame starts again. Did the page find it without a restart of the frame? If it does not work that way, the page still has its other ways, but
`docs/INSTALL.md` should not promise this one.

## 6. The installer page on Windows (after the next review has said yes)
On a Windows computer, in Chrome and once in Edge, with both files from a download folder:
1. The test frame: update it with the same version once more ("for someone else").
2. One frame that still has its original software: save the copy, install, send photos, and once go all the way back to the original and install again. **After that, and not before,** the other four.
3. Was there any sentence that you had to read twice? Those are the ones that a stranger gets stuck on.

Every copy that the page saves belongs to one frame only and cannot be made again later. Keep each one in two places. They contain what was on the frame, so they are private.

## 7. Current, compared with the original software (needs a power profiler or a good multimeter in the battery line)
This decides whether "battery life at least as good as the original" is true. Until then it is an expectation, and no document claims more.
1. Shoebox, cable out, 30 seconds after the last picture change: the current while it sleeps? Expected about 40 µA. More than 60 µA: something is wrong, please tell me at once.
2. Shoebox, one picture change by the button: the charge in mAh (or the average current and the time)? Expected 0.03 to 0.11 mAh.
3. The same two values with the original software, on a frame that still has it, at the same battery voltage and room temperature, with a similar picture. Passed = Shoebox needs no more than the original in both.
4. If you have the time: the current over the first hour after pulling the cable in the middle of "Delete all". The frame then wakes up every 15 minutes for about 20 seconds until everything is erased.

## 8. What to give to the family
- The file **`web/picpak.html`** (the photo page) and `docs/USER_GUIDE.md`, or a print of it. The photo page cannot install anything on a new frame and cannot bring the original back: you do that, with `web/install.html`.
- **Not** the project folder: `backups/` and the `owner-photos` folders contain what was on your frame. None of them has ever been in the repository.

## Done
- **Button press on the test frame** (asked 2026-12-23): the frame was back at 03:54 UTC. No button press was needed in fix rounds 2, 3 and 4.
- **The photo page on Windows** (2026-12-23, version 1.2.0): "The page worked well." See your note below. Making it prettier comes in a round of its own.

## OWNER NOTE (relayed by Avery, 2026-12-23T13:16 UTC)
J.T. has UNPLUGGED the test frame and taken it on the road to try the page (v1.2.0) on Windows. It is away until he is back (likely this evening). Do host work, simulations and subagent work now; queue the hardware tests and run them when /dev/ttyACM0 with MAC AA:BB:CC:DD:EE:FF reappears. Expect his photos and settings on it when it comes back: back them up first and put them back after tests. Do not wait idle on it.

## OWNER NOTE 2026-12-23T19:44Z: FRAME IS BACK
J.T. plugged the test frame back in at 19:44 UTC. /dev/ttyACM0, serial AA:BB:CC:DD:EE:FF (the test unit, verified). Still on 1.2.0, his photos and settings from the road trip may be on it: back them up first (owner.py), restore them after testing. Run the queued hardware tests now. Same safety rules (BRIEF.md).

## J.T. ANSWER 2026-12-23T19:46Z: Windows page test
J.T. used web/picpak.html v1.2.0 on Windows Chrome on the road: "The page worked well. There were no issues with it from a usability standpoint, but I think it could be made prettier." Windows page check: PASSED (owner). Visual redesign + Shoebox rename planned as a separate round after fix3 GO; do NOT restyle in fix3.

## OWNER NOTE 2026-12-24T14:07Z: FIX4 BRIEF AMENDED, READ IT NOW
J.T.: "This firmware needs to be easily installable for anyone. I am making the project public on GitHub." The owner-only page becomes a PUBLIC step-by-step installer page for any PICPAK owner (see the AMENDMENT at the end of FIX4_BRIEF.md). Re-read FIX4_BRIEF.md before continuing; tell your subagents.
