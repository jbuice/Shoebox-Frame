# Evidence

Logs of the tests. The folder `fix4/` belongs to version 1.4. [fix4/MANIFEST.md](fix4/MANIFEST.md) lists its logs: what was run, with which program and which pages, how it ended, and the checksum of each log.
`tools/evidence.py` writes that list and checks it; every log begins and ends with the same block, so that it can speak for itself. "Frame: real" is the test frame, on the cable of a computer. "Frame: simulated" is the whole program on a
simulated board (`fw/test/board`), or the installer on a simulated chip (`web/test/helpers/sim.mjs`). A log says only what is in it: a test on the simulated board is no test of the real frame.
Of the logs of the real frame (`device-*.txt`) `tests/frame_back.sh` names only those of the short check. The others were made with the same version before the owner of that frame put an end to tests that wear it.

`measured/` has something else: what the design depends on and no data sheet says clearly enough, measured once on the test frame ([measured/README.md](measured/README.md)). Those logs belong to no version.

[device-erases.md](device-erases.md) is the running count of what all runs together have cost the test frame: erased sectors of its flash memory, and drawings.

The working repository of the project also has the logs of the older versions: `fix3/` (1.3.0), `fix2/` (1.2.0), `fix1/` (1.1.0), and 1.0.0 directly in this folder. And in `fix4/` it has four folders with what is no evidence for the version that counts: runs that failed or were stopped, and why (`first-run/`, `stopped-runs/`), rehearsals on the test frame (`rehearsal/`), and searches with other random numbers (`searches/`). In a public copy all of them are left out: nobody should use those versions.

## What has been taken out of the logs
Nothing of a real frame belongs in a public project. On 2026-12-24 `tools/mask.py` replaced in 110 of the older logs and in five documents:
- the address of the test frame by `90:64:9B:xx:xx:xx` (what is left is the maker's part, the same for all frames), also in names of folders
- the checksum of the owner's copy of the original software by its first eight digits
- the name that the frame had been given, the name of an account and of a home folder

Nothing else was changed: 275 lines, one for one, and no measured value. New logs go through the same program before they are written. `tools/privacy_check.py` fails if a file of the project still contains such a thing. The numbers that
are left, for example how long the frame was awake or how full its battery was, are what the logs are for.
