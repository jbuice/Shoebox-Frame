# Evidence

Logs of the tests. The folder `fix5/` belongs to version 1.5. [fix5/MANIFEST.md](fix5/MANIFEST.md) lists its logs: what was run, with which program and which pages, how it ended, and the checksum of each log.
`tools/evidence.py` writes that list and checks it; every log begins and ends with the same block, so that it can speak for itself. "Frame: real" is the test frame, on the cable of a computer. "Frame: simulated" is the whole program on a
simulated board (`fw/test/board`), or the installer on a simulated chip (`web/test/helpers/sim.mjs`). "Frame: none" is neither of them; so `firmware-model.txt` tries out the rules by which the settings are kept (`docs/DESIGN.md`, section 3) without the program that keeps them. A log says only what is in it: a test on the simulated board is no test of the real frame.
The logs of the real frame (`device-*.txt`) are those of the short check that it gets once for each version (`tests/frame_back.sh`): the update, a few photos, one change of the picture, one sleep and one waking up without the cable. For the last one somebody has to be there who pulls the cable out; if nobody was, the list says that it was not run.
Everything else ran on this frame only with older versions, until its owner put an end to tests that wear it, or never.

**What the list does not say.** "Every one has passed" is about these logs, each of them one run, and not about every test that anybody has ever made with this version.
- Random lives (`firmware-lives.txt`, `observer.txt` and others) are those with the numbers that stand in the log, always the same ones. With other numbers there can be a life that breaks a promise: that is how the reviews have found some. Those that they have named run at the end of `firmware-lives.txt`, each with the end that it has to come to. These lives have far more trouble than a
  frame meets; how many of them end well says nothing about how often something happens to a real one.
- The programs that the reviewers have written themselves are in no public copy. Not each of them could be carried over to this version. The last line of `reviewer-probes-….txt` says how many ran as they were written, and names those in whose place a test of ours ran.
- What the flash of the test frame has had to bear is an estimate ([device-erases.md](device-erases.md)). A frame has no counter for that.
- Nothing here has measured a current, or compared the battery with that of the original software, or listened for radio.

`measured/` has something else: what the design depends on and no data sheet says clearly enough, measured once on the test frame ([measured/README.md](measured/README.md)). Those logs belong to no version.

[device-erases.md](device-erases.md) is the running count of what all runs together have cost the test frame: erased sectors of its flash memory, and drawings.

The working repository of the project also has the logs of the older versions: `fix4/` (1.4.0), `fix3/` (1.3.0), `fix2/` (1.2.0), `fix1/` (1.1.0), and 1.0.0 directly in this folder. In `fix4/` there are four folders with what is no evidence for a version: runs that failed or were stopped, and why (`first-run/`, `stopped-runs/`), rehearsals on the test frame (`rehearsal/`), and searches with other random numbers (`searches/`). In a public copy all of them are left out: nobody should use those versions.

## What has been taken out of the logs
Nothing of a real frame belongs in a public project. On 2026-12-24 `tools/mask.py` replaced in 110 of the older logs and in five documents:
- the address of the test frame by `90:64:9B:xx:xx:xx` (what is left is the maker's part, the same for all frames), also in names of folders
- the checksum of the owner's copy of the original software by its first eight digits
- the name that the frame had been given, the name of an account and of a home folder

Nothing else was changed: 275 lines, one for one, and no measured value. New logs go through the same program before they are written. `tools/privacy_check.py` fails if a file of the project still contains such a thing. The numbers that
are left, for example how long the frame was awake or how full its battery was, are what the logs are for.
