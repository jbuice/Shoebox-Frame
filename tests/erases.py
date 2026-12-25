#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""How many sectors of the flash does each part of the device tests erase, and how often is the picture drawn? For docs/evidence/device-erases.md, the running count of what the real test frame
has had to bear. Everything here runs on the simulated board (tests/simulated.py), and no port is opened.

  erases.py [PART ...]                     parts as in device.py, with the bench program; PART/release: with the release program. Or: page (the photo page), empty and restore (owner.py, with 7 photos),
                                           foreign (empty, when the original software has been on the frame since the last time), rotation (one picture change), unplugged (the sleep without the cable, with the picture change
                                           that the person asks for), first (the first start of our software), update (the first start after the version before, with 7 photos)
  JSON=FILE: the numbers of every sector go there as well

What tests/frame_back.sh costs a real frame: erases.py update page rotation unplugged, and what the installer writes. That is not in here: the board has no loader."""
import concurrent.futures, json, os, runpy, subprocess, sys, tempfile
BEFORE = "0b73c45"          # 1.4.0, the version that the test frame has before it gets this one
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "..")
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(ROOT, "tools"))
REGIONS = {"settings": (0x4C, 3), "receipt": (0x4F, 1), "list": (0x350, 16), "places": (0x360, 404 * 8)}        # first sector, number of sectors (docs/DESIGN.md, section 2)
OTHERS = "empty restore foreign rotation unplugged first update".split()
BOTH = "storage schedule panel offscreen loader rounds erased".split()
ALL = ["release/release"] + [p + "/release" for p in BOTH] + ["page"] + OTHERS + BOTH + \
    "failures doubts gate miss arming gone limit wake cable lowbatt stuck crash sleep notice damaged hangs resort shortwakes endless twelve".split()

def alone(part):
    """in a process of its own: what is not a part of device.py"""
    import simboard
    if part == "update":                                 # the frame is handed on in a file
        t = tempfile.TemporaryDirectory(prefix="picpak-"); os.environ.update(WORLD=t.name + "/frame", MAIN=t.name + "/fw/main")
        subprocess.run("git archive %s fw/main fw/version.txt | tar -x -C %s" % (BEFORE, t.name), shell=True, check=True, cwd=ROOT)
    simboard.start(True); simboard.pretend(); import pp_session
    def connect(): p = pp_session.connect(); p.wait_idle(120); return p
    def owner(job):
        sys.argv = ["owner.py", job, folder]
        try: runpy.run_path(os.path.join(HERE, "owner.py"), run_name="__main__")
        except SystemExit as e: assert not e.code, e.code
    if part == "first": simboard.count([0] * 4097); connect().close(); return simboard.stop()
    p = connect(); p.settings(interval=7200, daily_at=1111, shuffle=1, battery_mark=0, name="Oma")
    if part != "foreign":                                # a frame that has been emptied before: each place for a photo has been erased
        p.clear()
        while p.info()["erasing"]: simboard.pause(1)
    for k in range(7): p.upload(os.urandom(30000), "Photo %d" % k, added=1000 + k)
    p.show(p.list()[3]["id"]); i = p.wait_idle(120); p.close()
    if part == "update":
        was = simboard.erased(); assert simboard.stop() == 0
        with open(t.name + "/said", "w") as f: json.dump(i, f, separators=(",", ":"), ensure_ascii=False)          # what the page asks the old version before it installs the new one
        del os.environ["MAIN"]; os.environ["SAID"] = t.name + "/said"; simboard.start(True); simboard.count(was); simboard.pretend(); p = connect(); j = p.info(); simboard.pause(60); p.close()
        assert j["update"] == "confirmed" and j["photos"] == 7 and j["settings_ok"] and j["name"] == "Oma", j
        return simboard.stop()
    with tempfile.TemporaryDirectory(prefix="picpak-") as t:
        folder = t + "/photos"
        if part == "rotation": simboard.count(); p = connect(); p.step(1); p.wait_idle(120); p.close()
        elif part == "unplugged": import device; device.person = simboard.person; simboard.count(); device.unplugged()
        else:
            owner("save"); part != "restore" and simboard.count(); owner("empty")
            if part == "restore": simboard.count(); owner("restore")
    return simboard.stop()

def run(part):
    """-> what every sector got, and last the drawings; or what went wrong"""
    name, _, kind = part.partition("/")
    with tempfile.NamedTemporaryFile(prefix="picpak-", suffix=".json") as f:
        at = lambda *a: os.path.join(ROOT, *a); env = dict(os.environ, WEAR=f.name, PY=at("tests/simulated_bridge.py"))         # PY: whatever starts a browser finds the simulated frame, never the real one
        if name == "page": cmd = ["node", at("web/test/browser/device.mjs"), "photos"]
        elif name in OTHERS: cmd = [sys.executable, at("tests/erases.py"), "-alone", name]
        else: cmd = [sys.executable, at("tests/simulated.py")] + ["-release"] * (kind == "release") + [name]
        r = subprocess.run(["nice", "-n", "10"] + cmd, env=env, capture_output=True, text=True); d = f.read()
        return (json.loads(d) if d else None), (None if r.returncode == 0 else (r.stdout + r.stderr)[-600:])

def row(part, w):
    return "%-18s" % part + "".join("%9d %5d" % (sum(w[a:a + n]), max(w[a:a + n])) for a, n in REGIONS.values()) + "%9d" % w[4096]

if __name__ == "__main__":
    args = sys.argv[1:]
    if args[:1] == ["-alone"]: sys.exit(alone(args[1]))
    if any(p not in ALL for p in args): sys.exit(__doc__)
    print("SIMULATED BOARD, no hardware. Erased sectors in each region, and after them how often the one that got the most of them; last: drawings of the panel")
    print("%-18s" % "part" + "".join("%9s %5s" % (r, "most") for r in REGIONS) + "%9s" % "drawings", flush=True)
    seen, bad = {}, 0; todo = args or ALL
    with concurrent.futures.ThreadPoolExecutor(int(os.environ.get("PICPAK_JOBS", 3))) as pool:
        for part, (w, wrong) in zip(todo, pool.map(run, todo)):
            print(row(part, w) if w else "%-18s nothing counted" % part, flush=True); seen[part] = w
            if wrong: bad += 1; print("    THIS PART HAS FAILED:", wrong, flush=True)
    if "JSON" in os.environ:
        with open(os.environ["JSON"], "w") as f: json.dump(seen, f)
    sys.exit(1 if bad else 0)
