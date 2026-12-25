# Searches with other random numbers

The tests run the same lives every time (`firmware-parts.txt`, `firmware-lives.txt`). Beside them ran searches with numbers that no test has, on 2026-12-24, on this computer, with the final program and the final pages (`3895432`): the first four from 21:22 to 22:08 UTC, the two with a browser from 22:52 to 23:23.
They stop at a finding, note it, and go on with the next number. They are no evidence for a promise. They say how often something happens that stands under the known limits.

| Search | Numbers | Lives | Findings |
|---|---|---|---|
| `fw/test/test_settings.c`, `silent_lives`: only the settings; places that are silent or damaged for a while, power failures, changes by the owner | 270001 to 1270000 | 1,000,000 | 15, all of one kind: a place keeps failing or comes and goes, the frame takes it for broken, and the power or another place fails while it writes over the two others. Nobody knows the settings then, and the frame says so. Nothing is invented, and photos are not touched (`DESIGN.md`, section 10). The logs that came to their end count 851,557 lives with 51,093,420 starts, 6,245,324 power failures and 10,095,710 silences. 9 times two places had a cell between 0 and 1 in them, so that the settings were known at one start and not at the next |
| the same, `life`: with updates, versions on trial, crashes | 110001 to 291779 | 181,779 | 1 (119779): the judge was wrong, corrected in `63dbc8d`. The number is in `settings.sh` now |
| `fw/test/board/observer.sh lives ... wp`: the whole program, with trouble of the memory and the power | 2561 to 3360 | 800 | none |
| `fw/test/board/test_chance.c`: the whole program | 20001 to 20240 | 240 | 1 (20229): awake for 9,051 s in a day, and the judge allows 9,000. 8,798 s of it were light sleep. For hours neither timer nor button could be armed, and the simulated chip of that life loses its sleep memory whenever its last watchdog comes. The real one keeps it (`../../measured/watchdog-in-sleep.txt`) |
| `web/test/browser/luck.mjs`: the photo page, in which answers are lost or late, cables come out, frames restart | 360 to 1559 | 1,200 | none; 2,352 things went wrong in them (`photo-page.txt`) |
| `web/test/browser/install_cuts.mjs`: the installer page, when everything happens by chance | 1000 to 1039 | 40 | 1 (1039): a rule of the simulated person was wrong, not the page (`../stopped-runs/installer-life-1039.txt`). Corrected, and the life ran again to its good end (`installer-page.txt`) |

`silent_lives.txt`, `life.txt`, `board.txt`: one line for each step. `findings.txt`: the beginning of each log with a finding. Again: `SEED=283280 LIVES=1` with that part of `test_settings.c`, or the number behind the name of the other programs.
