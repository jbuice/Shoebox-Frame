#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""interrupted.py on a simulated chip, so that the script is known to work before the real frame is there: the real tools/ppflash.mjs on the simulated port
(web/test/helpers/simport.mjs), the flash in a file, the photos in memory. No port is opened. The original software and the program that crashes are made-up ones.
usage: test_interrupted.py [updates|original_0|original_1]       original_N: when it begins, our software runs from half N"""
import json, os, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "..")
sys.path.insert(0, HERE)
import test_device                                   # nothing that is connected here can be found any more
import interrupted, pp_session
HELPERS = "file://" + os.path.realpath(os.path.join(ROOT, "web/test/helpers"))

def node(code, *a):
    r = subprocess.run(["node", "--input-type=module", "-e", "import * as sim from '%s/sim.mjs'; import { readFileSync, writeFileSync } from 'node:fs'; const a = process.argv.slice(1); %s" % (HELPERS, code), *a],
                       capture_output=True, text=True, env={k: v for k, v in os.environ.items() if k != "NODE_OPTIONS"})
    assert r.returncode == 0, r.stderr
    return r.stdout

class Frame(test_device.Frame):
    """Our software on the simulated chip. The photos and settings stay when the program changes; without our program nobody answers"""
    def info(self, timeout=3):
        says = json.loads(node("console.log(JSON.stringify(sim.says({ b: readFileSync(a[0]) }) ?? null));", os.environ["SIM_FLASH"]))
        if not says or os.path.exists(os.environ["SIM_FLASH"] + ".held"): raise TimeoutError("our software does not run")
        return dict(super().info(), build=says["build"], partition="ota_%d" % says["slot"], update="confirmed" if says["confirmed"] else "trial", photos=len(self.ph))
    def wait_idle(self, *a): return self.info()

def rehearse(part):
    with tempfile.TemporaryDirectory(prefix="picpak-") as d:
        stock, flash = d + "/original.bin", d + "/flash"; interrupted.BAD = d + "/bad.bin"
        node("const b = sim.stockImage({ mac: a[0], size: 120000 }); writeFileSync(a[1], b); writeFileSync(a[2], b); writeFileSync(a[3], sim.program('picpak_family', sim.DEAD + ' 1', 300000, 3));", interrupted.ttycheck.ALLOWED_MAC, stock, flash, interrupted.BAD)
        os.environ.update(SIM_FLASH=flash, NODE_OPTIONS="--import=%s/simport.mjs" % HELPERS)
        frame = Frame(); pp_session.connect = lambda *a, **k: frame.info() and frame
        interrupted.tool("install", stock); interrupted.stamp()
        if part != "updates":                        # by then our programs have been in both halves, and our photos in the photo area
            for _ in range(1 + int(part[-1])): interrupted.tool("update")
            node("const b = readFileSync(a[0]); b.fill(0x5A, 0x354000, 0x600000); writeFileSync(a[0], b);", flash)
            assert frame.info()["partition"] == "ota_" + part[-1]; return interrupted.original(stock)
        for k in range(2): frame.upload(os.urandom(30000), "the owner's %d" % k)
        had = [dict(x[0]) for x in frame.ph], dict(frame.set)
        interrupted.updates(); assert (frame.list(), frame.set) == had, "something of the owner's has changed"

if __name__ == "__main__":
    for p in sys.argv[1:] or ("updates", "original_0", "original_1"): rehearse(p); print("INTERRUPTED WRITES ON A SIMULATED CHIP, no hardware: PASSED (%s)" % p)
