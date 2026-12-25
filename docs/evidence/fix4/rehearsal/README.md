# Rehearsals

What ran on the real test frame on 2026-12-24 while version 1.4.0 was still being made, with earlier builds of its program and of its pages. The failures are among them. **These logs prove nothing about the final version.** Only the logs in the folder above do that: each of them names the final program and the final pages.

| Logs | With | Ended |
|---|---|---|
| 01 to 21 | program `e2a627e07`, bench program `795de85dd`, and the pages of that hour. None of these is in a commit; the logs have their hashes | all passed, except 09: a tool from before a change of the library beside the library from after it. 10 is the same test with matching files |
| 22 and 29 | the way back to 1.3.0, for the next rehearsal of the update from it | 22 passed. 29 failed: my script had looked for the copy of the original software in the wrong folder. Nothing on the frame was changed by that failure |
| 23 to 28 | the update from 1.3.0, going back, and a first installation, all through the installer page, with program `ae8bfeb11` and the pages that brought it. That is a build number and no commit: that program and these pages are in no commit | all passed. 27 held back the restart at the end, so nobody saw there whether the original starts. 28 began with the frame in its loader already |
| 32 and 33 | writes that are cut off, with program `6a9100e60`, which was meant to be the final one | both passed: a program that crashes at once and six cuts in updates; three cuts while going back, a program that crashes at once and six cuts in a first installation. After each of them the frame started with a complete program |
| 34 | the way back to 1.3.0, for the last run | passed |
| not counted | steps 1 to 5 of the first complete run, with `6a9100e60` | passed; then the simulation found a fault in how the settings are put right (`FIX4_REPORT.md`, section 7), and everything began again |
| not counted | steps 1 to 6 of the second run and 1 to 2 of the third, with `61f1a0be8` | the update worked both times, and so did the rest; the third ended with a false alarm of the test. Why both were stopped stands in `../stopped-runs/` |

Between 29 and 32 somebody had to press its button: the frame had been left with its original software on it, which switches USB off after some seconds (`NEEDS_JT.md`, "Done").
