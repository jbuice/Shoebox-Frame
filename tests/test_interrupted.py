#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""interrupted.py on a simulated chip, so that the script is known to work before the real frame is there: the real tools/ppflash.mjs on the simulated port
(web/test/helpers/simport.mjs), the flash in a file, the photos in that flash. No port is opened. The original software and the program that crashes are made-up ones.
usage: test_interrupted.py [updates|original_0|original_1|broken_PART_N|left_alone]
  original_N          when it begins, our software runs from half N
  broken_PART_N       the N-th command of the flash tool fails, before (N:before) or after (N:after) it has done its work: whatever state that leaves, the same step has to be possible once more,
                      and what tests/frame_back.sh does after a step that failed, and with "give-back", has to give the owner everything back. PART = updates or original; N = all: one after the other
  left_alone          tests/left_alone.py: a frame that waits in its loader and that nobody asks anything any more, or that is told to start by lines that do nothing"""
import contextlib, io, json, os, re, subprocess, sys, tempfile, time, types
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "..")
sys.path.insert(0, HERE)
import test_device                                   # nothing that is connected here can be found any more
import device, interrupted, left_alone, owner, pp_session
HELPERS = "file://" + os.path.realpath(os.path.join(ROOT, "web/test/helpers"))

def node(code, *a):
    r = subprocess.run(["node", "--input-type=module", "-e", "import * as sim from '%s/sim.mjs'; import { readFileSync, writeFileSync } from 'node:fs'; const a = process.argv.slice(1); %s" % (HELPERS, code), *a],
                       capture_output=True, text=True, env={k: v for k, v in os.environ.items() if k != "NODE_OPTIONS"})
    assert r.returncode == 0, r.stderr
    return r.stdout

class Frame(test_device.Frame):
    """Our software on the simulated chip. The photos are in its flash and stay as long as nobody writes there; without our program nobody answers"""
    def place(self, n): return 0x360000 + 0x8000 * ((n - 7) % 404)
    def there(self):
        with open(os.environ["SIM_FLASH"], "rb") as f: b = f.read()
        self.ph = [x for x in self.ph if b[self.place(x[0]["id"]):][:30000] == x[1]]
    def write(self, n, b):
        with open(os.environ["SIM_FLASH"], "r+b") as f: f.seek(self.place(n)); f.write(b)
    def info(self, timeout=3):
        says = json.loads(node("console.log(JSON.stringify(sim.says({ b: readFileSync(a[0]) }) ?? null));", os.environ["SIM_FLASH"]))
        if not says or os.path.exists(os.environ["SIM_FLASH"] + ".held"): raise TimeoutError("our software does not run")
        self.there(); self.lost = says["lost"]; return dict(super().info(), fw=says["version"], build=says["build"], partition="ota_%d" % says["slot"], update="confirmed" if says["confirmed"] else "trial", photos=len(self.ph))
    def wait_idle(self, *a): return self.info()
    def list(self): self.there(); return super().list()
    def upload(self, b, *a, **k): n = super().upload(b, *a, **k); self.write(n, b); return n
    def delete(self, n): self.write(n, b"\xff" * 0x8000); super().delete(n)
    def clear(self):
        if self.lost: node("const f = readFileSync(a[0]); sim.writeList(f, 1); writeFileSync(a[0], f);", os.environ["SIM_FLASH"]); self.ph = []
        [self.delete(x[0]["id"]) for x in self.ph]; super().clear()

class Left(Frame):
    """The same, and when nobody has asked the loader anything for the time that was set in its watchdog, our software starts and knows why"""
    bitten = bites = 0
    def info(self, timeout=3):
        held = os.environ["SIM_FLASH"] + ".held"
        if os.path.exists(held):
            with open(held) as f: dog = json.load(f)
            end = os.path.getmtime(held) - dog["ago"] / 1000 + dog["seconds"] if dog["seconds"] and dog["ago"] is not None else float("inf")          # never, if nobody has set it
            if time.time() < end: time.sleep(0.05); raise TimeoutError("it is in its loader")
            os.unlink(held); self.bitten = end; self.bites += 1
        i = dict(super().info(timeout), crashes=self.bites, settings_gen=1 + self.bites); return dict(i, uptime_s=time.time() - self.bitten, reset="watchdog") if self.bitten else i

@contextlib.contextmanager
def world(kind=Frame):
    with tempfile.TemporaryDirectory(prefix="picpak-") as d:
        stock, flash = d + "/original.bin", d + "/flash"; interrupted.BAD = d + "/bad.bin"
        node("const b = sim.stockImage({ mac: a[0], size: 120000 }); writeFileSync(a[1], b); writeFileSync(a[2], b); writeFileSync(a[3], sim.program('picpak_family', sim.DEAD + ' 1', 300000, 3));", interrupted.ttycheck.ALLOWED_MAC, stock, flash, interrupted.BAD)
        os.environ.update(SIM_FLASH=flash, NODE_OPTIONS="--import=%s/simport.mjs" % HELPERS)
        frame = kind(); pp_session.connect = lambda *a, **k: frame.info() and frame
        interrupted.time = types.SimpleNamespace(sleep=lambda s: None, time=time.time, strftime=time.strftime)        # the simulated chip needs no time
        interrupted.tool("install", stock, "--still"); yield frame, stock, d

def left(held=17, limit=8):
    with world(Left) as (frame, stock, d): 
        frame.upload(os.urandom(30000), "a photo")
        with open(ROOT + "/fw/prebuilt/manifest.json") as f: want = json.load(f)
        says = frame.info(); assert (says["fw"], says["build"]) == (want["version"], want["app"]["build"]), "not the program that was installed: %s, %s" % (says["fw"], says["build"])
        left_alone.main(held, limit)

def rehearse(part):
    with world() as (frame, stock, d):
        if part != "updates":
            for _ in range(int(part[-1])): interrupted.tool("update", stock)
            assert frame.info()["partition"] == "ota_" + "10"[int(part[-1])]; return interrupted.main(["original", stock, "--erase-everything-on-the-frame"])
        for k in range(2): frame.upload(os.urandom(30000), "the owner's %d" % k)
        had = frame.list(), dict(frame.set)
        interrupted.main(["updates", stock]); assert (frame.list(), frame.set) == had, "something of the owner's has changed"

def advice(begins):
    """what tests/frame_back.sh does after a step that failed: the commands in its line that begins like this"""
    with open(HERE + "/frame_back.sh") as f: line = next(l for l in f if l.strip().startswith(begins))
    out = re.findall(r"(interrupted|owner|ppflash)\.(?:py|mjs) (\w+)", line); assert len(out) > 1, line; return out

def broken(part, number, when):
    """the owner's photos are saved, one command fails, then somebody goes on. Each time from the same state. False: there is no such command any more"""
    real, count = interrupted.tool, [0]
    def tool(*a, **k):
        count[0] += 1
        if count[0] == number and when == "before": raise device.Failed("this command failed")
        o = real(*a, **k)
        if count[0] == number: raise device.Failed("this command failed, although its work was done")
        return o
    with world() as (frame, stock, d):
        photos = [os.urandom(30000) for _ in range(4)]; folder = d + "/owner"; job = lambda what: getattr(owner, what)(frame, frame.info(), folder)
        for k, b in enumerate(photos): frame.upload(b, "the owner's %d" % k, taken=k + 1, added=k + 1)
        had = dict(frame.set); job("save"); job("empty"); step = ["updates", stock] if part == "updates" else ["original", stock, "--erase-everything-on-the-frame"]
        interrupted.tool = tool
        try: interrupted.main(step); return False
        except device.Failed: pass
        finally: interrupted.tool = real
        with open(os.environ["SIM_FLASH"], "rb") as f: flash = f.read()
        held, ph, was = os.path.exists(os.environ["SIM_FLASH"] + ".held"), list(frame.ph), dict(frame.set)
        go = lambda begins: [{"interrupted": lambda: interrupted.main([what, stock]), "owner": lambda: job(what), "ppflash": lambda: real(what, stock)}[who]() for who, what in advice(begins)]
        interrupted.main(["ours", stock]); job("tidy"); interrupted.main(step)                       # the same step once more
        for begins in ('[ "$FIRST" -lt 4 ]', "$PY tests/interrupted.py ours"):                       # "Go on with: tests/frame_back.sh N", and "tests/frame_back.sh give-back"
            with open(os.environ["SIM_FLASH"], "wb") as f: f.write(flash)
            frame.ph, frame.set = list(ph), dict(was)
            if held: open(os.environ["SIM_FLASH"] + ".held", "w").close()
            elif os.path.exists(os.environ["SIM_FLASH"] + ".held"): os.unlink(os.environ["SIM_FLASH"] + ".held")
            go(begins); assert [x[1] for x in frame.ph] == photos and frame.set == had, "the owner has not got everything back: %s" % begins
        return True

def sweep(part, which):
    n, when = 0, which.partition(":")[2]
    for number in ([int(which.partition(":")[0])] if when else range(1, 99)):
        for w in [when] if when else ["before", "after"]:
            log = io.StringIO()
            try:
                with contextlib.redirect_stdout(log): found = broken(part, number, w)
            except BaseException: print(log.getvalue()[-6000:]); print("command %d of %s, %s its work" % (number, part, w)); raise
            if not found: print("%s has %d commands" % (part, number - 1)); return n
            n += 1; print("command %d of %s failed %s its work: the step was repeated, and the owner got everything back" % (number, part, w), flush=True)
    return n

if __name__ == "__main__":
    for p in sys.argv[1:] or ("updates", "original_0", "original_1"):
        if p.startswith("broken_"): _, part, which = p.split("_"); assert sweep(part, which), "nothing was tested"
        elif p == "left_alone": left()
        else: rehearse(p)
        print("INTERRUPTED WRITES ON A SIMULATED CHIP, no hardware: PASSED (%s)" % p)
