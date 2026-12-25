# Things only J.T. can do or see

This page is for version 1.5.0 (fix round 5, 2026-12-25). Please write the answer under each item. None of it stops the work.
**Items 1 and 2 matter most:** one decision before the project becomes public, and one test without the cable that nobody here can do.

## 0. The test frame
It is yours again. **Version 1.5.0 runs on it** (build `d7edcd813`), with your seven photos in your order, your settings and your time zone. All of that was compared with what I had saved before the check, every byte, on 2026-12-25 at 16:09 UTC (`device-owner-back.txt`). Its clock is right, too.
1. Please look at it: are your photos there, in your order, and your settings?
2. What the frame had to do this time: one update from 1.4.0, in the installer page; three test photos sent with the photo page, looked at, sorted and deleted again, and your settings changed for a moment and put back; and one change of the picture that I asked for. The step with the three photos ran three times instead of once, because my test was wrong twice, not the page and not the frame. After each time your photos were compared, every byte. In all it has drawn ten pictures. Nothing else ran on it. That has cost its memory 266 erasures. All that the tests have cost it since the first day is counted in `docs/evidence/device-erases.md`: the most used place of it has used up about 1.5 % of what such a chip usually bears.
3. If all is there, the copies of your photos on this computer are no longer needed. In the project folder:
   `~/.local/share/espenv/bin/python tests/owner.py forget owner-photos-fix5` (it deletes the folder only if the frame has everything that is in it), then `rm -r owner-photos-fix4 owner-photos-first owner-photos-raw` (from the rounds before; the last one is
   a copy of the whole memory of the frame of 2026-12-23, with your photos in it).
4. **Please do not install on other frames yet**, not before the next review has said yes.
5. Nothing urgent: test runs that were ended by force have left about 2 GB of simulated frames in `/tmp` of this computer (names that begin with `pp5d` or `picpak-`). I have searched them for your photos, and for the pictures in your copy of the original software: nothing of them is there. They can go when no test is running: `rm -r /tmp/pp5d* /tmp/picpak-*`. I have left them there because the permission system refused that deletion to one of my helpers.

## 1. Before the project becomes public: a decision
What belongs into a public copy is clean today: no photo of your room, no address of your frame, no name of a computer or folder (`tools/privacy_check.py` looks for that). Seven documents of yours still have the address of the test frame in full, and stay out of such a copy: `BRIEF.md`, the five `FIX*_BRIEF.md`, and this page.
**And git keeps every old version, and in the old versions all of that is still there**: `docs/jt_photo_bars.jpg` and `docs/jt_photo_welcome.jpg`, which show your room, and the address of the test frame in about a hundred files. Both are also in what was pushed to GitHub (remote `github`). The last push was on 2026-12-24 at 19:02 UTC,
up to commit `863ecca`. It came neither from me nor from one of my helpers; I have pushed nothing. I have not looked whether other people can see it there.

| | A. A clean copy in a new repository (recommended) | B. The old repository as it is |
|---|---|---|
| Others see | the files of today without the notes between us, as one commit; later one commit for each release | every version of every file since the first day, with all of the above, for good |
| The old repository | stays private with its history (some tests need it), or you delete it on GitHub | is the public one |

**A.** In the project folder:
```
tools/public_copy.sh ~/shoebox            # a new folder with one commit. It stops if the privacy check finds anything, or if a file is new and nobody has decided about it
git -C ~/shoebox show --stat | less       # which files; and please open every picture in docs/ once: no program can see what a picture shows
```
On github.com: New repository → a name → Public → without README, .gitignore and licence → Create. Then, with your account and that name:
```
git -C ~/shoebox remote add origin git@github.com:ACCOUNT/NAME.git
git -C ~/shoebox push -u origin main
```
(Please keep the `git -C ~/shoebox`: without it the same command, typed in the project folder, would publish the whole history.) Or do it together with the first release: `RELEASE.md`, section 3.

The commit is by "Shoebox <shoebox@localhost>", which is nobody. If it shall have your name: `GIT_AUTHOR_NAME="..." GIT_AUTHOR_EMAIL="..." tools/public_copy.sh ~/shoebox` (GitHub gives you an address for this that says nothing: Settings → Emails).
**Do not make the old repository public instead, not even after new commits:** GitHub shows old commits to everybody who has their number, also after a forced push. If it was public at some time, delete it (Settings → General → Danger Zone).

**B.** `git push github master:main`, then on github.com: the repository → Settings → General → Danger Zone → Change visibility → Public.

Your name stands in the file `LICENSE`, as the one who has the copyright; that is usual, and has been so since the first version. If you would rather have another name there, say which one.

Please tell me A or B, or do it yourself. Until then: is the old repository on GitHub private? (On github.com it says so next to its name.)

## 2. The frame without its cable (2 minutes of work, then an hour and a quarter of waiting)
This is the last part of the short check, "one sleep and one waking up": the program does not sleep while a computer is connected, so only you can do it. Every test here runs with the cable in, because the tests need it. A test program can pretend that there is no computer, and with that the frame is asleep again right after each picture change. What nobody has seen yet with 1.5.0 is the same with the cable really out. The frame
writes down how long it was awake, so you only have to press:
1. On the photo page, look whether "every hour" is still chosen.
2. Pull out the cable. Wait half a minute. Press the button once, short: the picture changes, that takes about 20 seconds.
3. Wait two minutes, press once more.
4. Leave it without the cable for an hour and a quarter. The picture should change once or twice by itself.
5. Plug it in, press the button once, and on this computer, in the project folder (or just tell me, and I read it):
```
~/.local/share/espenv/bin/python tools/picpak.py info | python3 -c "import json, sys; [print(*x) for x in json.load(sys.stdin)['sleep']['log']]"
```
That prints the last six times it was awake, one line for each, the newest first, for example `timer 33 18700 17900 1` and `button 33 19500 17900 1`. The second number is the time awake in thousandths of a second: 19500 are 19.5 seconds. The first three or four lines are the ones without the cable: one or two with `timer`, then two
with `button`. **If the second number is above 25000 in one of these, please tell me.** (The line after them may be much longer: that was step 1, with the computer. What the frame does since step 5 is not in the list yet.)

If you can leave the cable out for a week with "once a day": does the picture change at the right time, and how many minutes is it off?

## 3. The button and the light
Cable out. Does each of these happen?
- a short press: the next photo; three quick presses: three photos further
- with five photos on it: all five come before the first one comes again, also with "Mix the photos"
- hold 2 seconds, the light blinks once, let go: the photo before
- hold 5 seconds until the light stays on: the info page. Can you read it?
- press once, and once more *while the screen flickers*: another photo follows right after the first
- press once, plug the cable into the PC *while the screen flickers*, and press again: Windows notices the frame within a second or two, and the photo that is being drawn stays
- new in 1.5: if its program has crashed several times in a row, a press makes the light flash five times, and then it tries to start as always. You should never see that. If you do, please tell me.

## 4. Is the picture right?
Your two photos of 2026-12-22 settled the main points: right way up, not mirrored, colours in the right places. Still open:
- Send one or two real photos and compare them with the preview: brightness and colours about the same?
- In the preview, the cream edge shows what the case covers. Does the same part of the photo disappear on the frame?
- **Upright photos:** send `web/test/fixtures/turned.jpg`. The page assumes that an upright frame stands with its **right** side on top. Is that so when you stand it up the natural way? If not: change it in the page under Settings, and tell me, so that it becomes the default.

## 5. The way in with the button held down
This is the first thing that the installer page and `docs/INSTALL.md` ask a new owner to do: *cable out, hold the button, plug the cable in while you hold it, count to three, let go.* Other owners of this kind of frame have written that it then waits in the start program of the chip. I could not try that, it needs a hand. If you try it: the
picture stays as it is, and the button does nothing. Then open `web/install.html`, click "Put Shoebox on my frame", let the page find it, and choose "Stop here…": the frame starts again. Did the page find it at once? If this way does not work, the page has two others and goes on with them; but then it should not begin with this one, so please tell me.
**Do not leave the frame like that:** if no page has found it, it stays awake, with a dead button, until its battery is empty. As soon as a page has spoken to it, it starts again by itself after twelve minutes at the latest.

## 6. The installer page on Windows (after the next review has said yes)
On a Windows computer, in Chrome and once in Edge, with both files from a download folder:
1. The test frame: only look. The page finds the newest version on it and has nothing to do.
2. One frame that still has its original software: save the copy, install, send photos, and once go all the way back to the original and install again. **After that, and not before,** the other four.
3. Was there any sentence that you had to read twice? Those are the ones that a stranger gets stuck on.

Every copy that the page saves belongs to one frame only and cannot be made again later. Keep each one in two places. They contain what was on the frame, so they are private.

## 7. Current, compared with the original software (needs a power profiler or a good multimeter in the battery line)
This decides whether "battery life at least as good as the original" is true. Until then it is an expectation, and no document claims more.
1. Shoebox, cable out, 30 seconds after the last picture change: the current while it sleeps? Expected about 40 µA. More than 60 µA: something is wrong, please tell me at once.
2. Shoebox, one picture change by the button: the charge in mAh (or the average current and the time)? Expected 0.03 to 0.11 mAh.
3. The same two values with the original software, on a frame that still has it, at the same battery voltage and room temperature, with a similar picture. Passed = Shoebox needs no more than the original in both.
4. If you have the time: the current over the first hour after pulling the cable in the middle of "Delete all". The frame then wakes up every 15 minutes for about 20 seconds until everything is erased.

## 8. One question about the memory chip: may I read 128 bytes from it in a special way?
The chip in the frame says that it has 32 MB. Shoebox, its pages and your copies use only the first 16. I had believed that the second half is only a mirror of the first one, because another project had written so; but nobody has measured it here, and it is more likely real memory. If it is, the original software may keep
pictures there once it has very many (more than about 400). Nothing of ours reads, writes or erases up there, so nothing gets lost by that. But then those pictures are not in the copy, and "Delete all" does not reach them. The pages and guides say it like that now.
To know it, I would read four times 32 bytes from the chip, at a moment when the frame waits in its loader anyway (for example at the next update), with a read command that is not used otherwise. It writes nothing and wears nothing. But it is not on the list of what may be done with your frame, so I have not done it. Yes or no?
(For whoever does it: command 0x13, read with a 32-bit address: 0x00008000 first, which has to be the partition table, then 0x01008000; then 0x00350000 against 0x01350000. Different answers mean real memory.)

## 9. What to give to the family
- The file **`web/picpak.html`** (the photo page) and `docs/USER_GUIDE.md`, or a print of it. The photo page cannot install anything on a new frame and cannot bring the original back: you do that, with `web/install.html`.
- **Not** the project folder: `backups/` and the `owner-photos` folders contain what was on your frame. None of them has ever been in the repository.

## Done
- **Button press on the test frame** (asked 2026-12-23): the frame was back at 03:54 UTC. None was needed in rounds 2 and 3. One was needed in round 4 (asked 2026-12-24, 19:18 UTC; pressed at 19:34): between two test runs a script of mine had let the frame start its original software, which switches USB off after some seconds. Nothing was lost.
- **The photo page on Windows** (2026-12-23, version 1.2.0): "The page worked well." See your note below. Making it prettier comes in a round of its own.
- **"May one long test run?"** (asked 2026-12-24, item 9 of that page): no longer needed. A crash in the first moments after waking up is counted now before anything else can happen, and the button works again at once (finding F7). It was tried in simulations as they always run here.

## OWNER NOTE (relayed by Avery, 2026-12-23T13:16 UTC)
J.T. has UNPLUGGED the test frame and taken it on the road to try the page (v1.2.0) on Windows. It is away until he is back (likely this evening). Do host work, simulations and subagent work now; queue the hardware tests and run them when /dev/ttyACM0 with MAC AA:BB:CC:DD:EE:FF reappears. Expect his photos and settings on it when it comes back: back them up first and put them back after tests. Do not wait idle on it.

## OWNER NOTE 2026-12-23T19:44Z: FRAME IS BACK
J.T. plugged the test frame back in at 19:44 UTC. /dev/ttyACM0, serial AA:BB:CC:DD:EE:FF (the test unit, verified). Still on 1.2.0, his photos and settings from the road trip may be on it: back them up first (owner.py), restore them after testing. Run the queued hardware tests now. Same safety rules (BRIEF.md).

## J.T. ANSWER 2026-12-23T19:46Z: Windows page test
J.T. used web/picpak.html v1.2.0 on Windows Chrome on the road: "The page worked well. There were no issues with it from a usability standpoint, but I think it could be made prettier." Windows page check: PASSED (owner). Visual redesign + Shoebox rename planned as a separate round after fix3 GO; do NOT restyle in fix3.

## OWNER NOTE 2026-12-24T14:07Z: FIX4 BRIEF AMENDED, READ IT NOW
J.T.: "This firmware needs to be easily installable for anyone. I am making the project public on GitHub." The owner-only page becomes a PUBLIC step-by-step installer page for any PICPAK owner (see the AMENDMENT at the end of FIX4_BRIEF.md). Re-read FIX4_BRIEF.md before continuing; tell your subagents.

## OWNER NOTE 2026-12-24T23:01Z: STOP STRESS TESTS ON THE FRAME NOW
J.T.: "Lets not torture test the frame currently plugged in, please. Its still a gift and I dont want to reduce its life." Stop any running fault-injection, corruption, endurance, power/reset-loop or long refresh tests on the device at the next safe point (never mid-write), finish only the short functional check in AMENDMENT 2 of FIX4_BRIEF.md, restore his photos, and report the device flash-erase count. Tell your subagents.

## OWNER NOTE 2026-12-25T14:17Z: BE REASONABLE, WRAP UP ROUND 5
J.T.: "We dont need any research project. Lets be more reasonable. Failures like that are probably not going to happen." Read AMENDMENT 3 at the end of FIX4_BRIEF.md now: realistic single failures only; stop formal models, mutation runs and long campaigns; finish the realistic fixes for F1, F2 and F6 (and the highs that have a realistic trigger) with ordinary tests, write the report and hand off. Stacked faults go to Known limits. Tell your subagents.

## OWNER NOTE 2026-12-25T14:24Z: DONE TODAY - HAND OFF BY 17:00 UTC
J.T.: "This needs to get done today." Read AMENDMENT 4 at the end of FIX4_BRIEF.md: round 5 report written and suites green by 17:00 UTC; realistic blockers first, everything else to Known limits / follow-ups.
