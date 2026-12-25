#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""owner.py on the simulated board, as on the day when the test frame is back: a frame with somebody's photos and settings has version OLD. They are saved and taken away, the
frame gets the present version, and everything is put back. The whole firmware of both versions runs; the frame is handed on in a file. No port is opened, nothing about hardware.
usage: test_owner.py [COMMIT of OLD, default cb4f887 = version 1.3.0]"""
import json, os, runpy, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "..")
sys.path.insert(0, os.path.join(ROOT, "tools")); sys.path.insert(0, HERE)
import simboard
SETTINGS = dict(interval=14400, daily_at=1111, shuffle=1, battery_mark=0, name="Oma & Opa")
META = ("crc", "taken", "added", "orientation", "flags", "title")

def owner(job, folder):
    """one call of the script, exactly as the shell does it"""
    sys.argv = ["owner.py", job, folder]
    try: runpy.run_path(os.path.join(HERE, "owner.py"), run_name="__main__")
    except SystemExit as e: assert not e.code, "owner.py %s: %s" % (job, e.code)

def connect():
    import pp_session
    p = pp_session.connect(); return p, p.wait_idle(120)
def state(p, i): return [tuple(x[k] for k in META) for x in p.list()], [p.read(x["id"]) for x in p.list()], {k: i[k] for k in SETTINGS}

def main(old):
    if subprocess.run(["git", "cat-file", "-e", old + "^{commit}"], cwd=ROOT, stderr=subprocess.DEVNULL).returncode: print("This copy of the project has no history, so the old version is not here. NOT RUN"); sys.exit(2)
    with tempfile.TemporaryDirectory(prefix="picpak-") as t:
        subprocess.run("git archive %s fw/main fw/version.txt | tar -x -C %s" % (old, t), shell=True, check=True, cwd=ROOT)
        os.environ.update(WORLD=t + "/frame", MAIN=t + "/fw/main"); folder = t + "/owner-photos"
        simboard.start(True); simboard.pretend(); p, i = connect(); print("== version %s, build %s" % (i["fw"], i["build"]), flush=True)
        for k in range(23): p.upload(os.urandom(30000), "Größe %d" % k if k % 3 else "", taken=1_600_000_000 + k, orientation=k % 4, added=1_700_000_000 + k)
        p.settings(**SETTINGS); ids = [x["id"] for x in p.list()]; p.reorder(ids[5:] + ids[:5]); p.show(ids[9]); i = p.wait_idle(120); was = state(p, i); assert i["shown"] == ids[9]; p.close()
        with open(t + "/fw/version.txt") as f: assert i["fw"] == f.read().strip(), i["fw"]
        owner("save", folder); owner("empty", folder); p, i = connect(); p.close(); assert simboard.stop() == 0
        with open(t + "/said", "w") as f: json.dump(i, f, separators=(",", ":"), ensure_ascii=False)          # what the page asks the old version before it installs the new one
        del os.environ["MAIN"]; os.environ["SAID"] = t + "/said"; simboard.start(True); simboard.pretend(); p, i = connect(); print("== version %s, build %s" % (i["fw"], i["build"]), flush=True)
        with open(os.path.join(ROOT, "fw", "version.txt")) as f: now = f.read().strip()
        assert i["photos"] == 0 and i["fw"] == now and i["update"] == "confirmed" and {k: i[k] for k in SETTINGS} == SETTINGS, i
        p.upload(os.urandom(30000), "of a test"); n = p.list()[0]["id"]; p.delete(n); p.settings(interval=0, name="Test")      # what the tests do to it
        for k in range(2): p.upload(os.urandom(30000), "of a test that failed")
        p.close(); owner("tidy", folder); p, i = connect(); assert p.list() == [] and len(os.listdir(folder + "/left")) == 4, "not tidied up"; p.close()
        owner("restore", folder); p, i = connect(); assert state(p, i) == was, "not the same as before"; place = [x["id"] for x in p.list()].index(i["shown"]); assert was[0][place] == was[0][(9 - 5)], "another photo is on the screen"; p.close()
        p.close(); refused = False
        try: owner("forget", folder)
        except Exception: refused = True
        assert refused and os.path.exists(folder + "/left"), "forgotten, although there is something that nobody has looked at"; shutil.rmtree(folder + "/left")
        owner("forget", folder); assert not os.path.exists(folder) and simboard.stop() == 0
    print("THE OWNER'S PHOTOS ON THE SIMULATED BOARD, no hardware: PASSED (23 photos, order, settings and the photo on the screen, from the old version to the present one)")

if __name__ == "__main__": main(sys.argv[1] if len(sys.argv) > 1 else "cb4f887")
