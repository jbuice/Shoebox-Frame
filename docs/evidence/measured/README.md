# What was measured on the real frame before something was designed

`docs/DESIGN.md` depends on a few properties of the chip and of the panel that no data sheet says clearly enough. So they were measured on the test frame, once, with programs that write nothing to its flash.
They are not to be repeated there: that frame gets one short check for each version and nothing else (`docs/DEVELOPER.md`, "The test frame").
They are no tests of a version: those are in `../fix5`, and `tools/evidence.py check` compares them with the program and the pages. The remarks at the beginning of each log were written by hand; the output below them is the original one.

| Log | Question | Program | What depends on it |
|---|---|---|---|
| `panel-in-loader.txt` | What does the panel do while the chip is in its loader, and does the reset pin end it? | `tests/measure/panel_in_loader.mjs` | DESIGN, sections 7 and 9: the panel is held in its reset as long as the frame is in the loader |
| `watchdog-in-sleep.txt` | Does the watchdog on the slow clock (RWDT) go on while the chip sleeps, and does it restart a chip in deep sleep? | `tests/measure/sleep_watchdog.py` | DESIGN, section 8: the end of every waking period, and the alarm clock of last resort |
| `loader-left-alone.txt` | How long does a frame stay in its loader when nobody asks it anything any more? | `tests/measure/loader_watchdog.mjs`, and `tools/ppflash.mjs` | DESIGN, sections 7 and 8: the end of every stay in the loader. Tested for each version by `tests/left_alone.py`, on the simulated chip |
