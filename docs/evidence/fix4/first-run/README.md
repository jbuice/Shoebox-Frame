# Logs of tests that have failed

They belong to the version that was meant to be the last one (program build `6a9100e60`, commit `2f497ab`). These five ended with "FAILED". So there is a later version, and all tests were run again with that one: the logs one folder up, and `MANIFEST.md` there. Nothing in here is evidence for the version that counts.

| Log | What had failed | What became of it |
|---|---|---|
| `observer.txt` | In 6 of 240 random lives, and in 1 of 60 with an update from 1.3.0, a promise was broken. In six of these seven nobody knew the settings any more, for good: a place of the settings had been silent for some seconds, and the program had taken it for broken and written over the two others, which were still needed. In the seventh (141p) it was the judge that was wrong: a drawing had ended, the memory had not taken that for twelve seconds, and then the power failed. That the photo comes once more then is a known limit | The settings were changed: every saving goes to all three places, and a copy that is needed is written over only when the trouble has lasted over several waking periods. The judge knows the limit now |
| `tools-judge-lives.txt` | The test that puts mistakes into the program did not find the line that it wanted to spoil: that line had been changed | The test was corrected |
| `tools-docs.txt` | 58 pictures of the pages were not shown in any document | 53 were taken out, the others are in the guides, with new ones |
| `privacy.txt`, `tools-release.txt` | Six bytes in a test of the photo memory looked like the address of a device. They were invented, and belong to nothing | The test uses other numbers |
