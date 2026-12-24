# Evidence

Logs of the tests. `fix4/` belongs to version 1.4, `fix3/` to 1.3.0, `fix2/` to 1.2.0, `fix1/` to 1.1.0, and the files directly in this folder to 1.0.0. `device-*.txt` come from the real test frame,
everything else from a computer. `fix4/MANIFEST.md` lists the logs of 1.4: what was run, with which program and page, on what, how it ended, and the checksum of each log. `tools/evidence.py` writes and
checks it.

## What has been taken out of the logs
The project is public, and nothing of a real frame belongs in it. On 2026-12-24 `tools/mask.py` replaced in 110 of the older logs and in five documents:
- the address of the test frame by `90:64:9B:xx:xx:xx` (what is left is the maker's part, the same for all frames), also in names of folders
- the checksum of the owner's copy of the original software by its first eight digits
- the name that the owner had given the frame, the name of his account and of his home folder

Nothing else was changed: 275 lines, one for one, and no measured value. New logs go through the same program before they are written. `tools/privacy_check.py` fails if a file of the project still contains such a thing. The numbers that
are left, for example how long the frame was awake or how full its battery was, are what the logs are for.
