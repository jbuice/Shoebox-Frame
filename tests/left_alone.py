#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""For the simulated chip (tests/test_interrupted.py left_alone); on 2026-12-24 it was the last time on the real frame, without what is said about the lines here.

How long does the test frame stay in its loader? As long as somebody holds it (tools/ppflash.mjs, with the code of the pages), and not for good after that: the watchdog of the chip starts it.

Here with a limit of 40 seconds instead of 12 minutes (ppflash.mjs --limit): held for 100 seconds it has to be there still; left alone it has to start by itself, with everything as it was.
That 12 minutes are 12 minutes was measured once: docs/evidence/measured/loader-left-alone.txt. Nothing in the flash is changed. The clock of the frame is set again at the end: it counts
12 minutes for a watchdog that has ended something, and here they were less than one.
Then it is told to start, by lines of the port that do nothing (only the simulated chip can have that). The watchdog is not switched off for the way out, it gets 5 seconds (DESIGN.md, section 7): so the
frame starts all the same, and nobody has to say one more word. The limit has to be another number than these 5, or nobody sees which of the two it was."""
import os, subprocess, sys, time
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools")); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pp_session, ttycheck
from device import check
SAME = ("fw", "build", "photos", "records", "store", "settings_ok", "interval", "shuffle", "daily_at", "name", "update", "shown")

def info():
    p = pp_session.connect(20)
    try: return p.info()
    finally: p.close()

def tool(*a, **env): return subprocess.run(["node", os.path.join(ROOT, "tools/ppflash.mjs"), "info", *map(str, a)], capture_output=True, text=True, env=dict(os.environ, **env)), time.time()

def starts(t, limit, before, least=0.75):
    """nobody says anything to it since t: it starts by itself after so many seconds, knows why, and everything is as it was"""
    now = None
    while not now and time.time() - t < 3 * limit:
        p = None
        try: p = pp_session.connect(1); now = p.info(); after = time.time() - t
        except TimeoutError: pass
        finally:
            if p: p.close()
    check(now, "it starts by itself" if now else "it has not started within %d s" % (3 * limit))
    check(least * limit < after - now["uptime_s"] < 1.4 * limit, "after %.1f s (the watchdog runs on a clock of the chip that is not exact)" % (after - now["uptime_s"]))
    check(now["reset"] == "watchdog", "and it knows why: reset %s, crashes in a row %s" % (now["reset"], now["crashes"]))
    other = {k: (before.get(k), now.get(k)) for k in SAME if before.get(k) != now.get(k)}; check(not other, "everything is as it was: %d photos, the settings" % now["photos"] if not other else "not as before: %s" % other)
    # The watchdog has ended something, and that counts as a crash. The count is kept with the settings (DESIGN.md, sections 3 and 8), so they have been written once more, and only then. (Their number says that they were, not how often: a
    # place that has got full by that is begun anew, and that takes numbers, too)
    check((now["settings_gen"] > before["settings_gen"]) == (now["crashes"] != before["crashes"]), "the settings with the count of crashes: number %d, before that %d" % (now["settings_gen"], before["settings_gen"]))
    p = pp_session.connect(20); p.set_time(zone=before["zone"]); p.close()

def main(held=100, limit=40, short=5):
    ttycheck.only_simulated("left_alone.py"); assert limit > 1.4 * short
    before = info(); check(before["update"] == "confirmed" and before["store"] == "ok" and before["settings_ok"], "our software is on the frame, %s, build %s, and all is well" % (before["fw"], before["build"]))
    r, t = tool("--stay", "--limit", limit, "--wait", held)
    check(r.returncode == 0 and "still in its loader after %d s of waiting" % held in r.stdout, "with a limit of %d s it is still in its loader after %d s, because it is held. Then it is left alone" % (limit, held) if r.returncode == 0 else r.stdout[-300:])
    starts(t, limit, before); before = info()
    r, t = tool(SIM_BAD="lines"); check(r.returncode == 0 and "may still wait" not in r.stdout, "it is told to start, and the lines of the port do nothing" if r.returncode == 0 else r.stdout[-300:])
    starts(t, short, before, 0)      # the tool takes some of that time to come to its own end
    print("LEFT ALONE: PASSED")

if __name__ == "__main__": main()
