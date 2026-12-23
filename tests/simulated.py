#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""tests/device.py without the real frame: the same program, talking to the whole firmware on the simulated board (fw/test/board/serve.c).

  simulated.py [-v] [-release] [PART ...]        parts as in device.py; the bench program, unless -release

Time is the simulated one, so waiting costs nothing. This proves that the tests and the bench program do what they are meant to do. It proves nothing
about the hardware: its results never count as device evidence."""
import os, runpy, sys, time, types
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))
args = sys.argv[1:]
verbose = "-v" in args and not args.remove("-v")
release = "-release" in args and not args.remove("-release")
import simboard
from simboard import ask, pause
tmp = simboard.start(release, verbose); START = time.time()

time.time, time.sleep = lambda: START + simboard.now / 1e6, pause
sys.modules["serial"] = types.SimpleNamespace(Serial=simboard.Serial, SerialException=OSError)
import ttycheck
ttycheck.find = lambda mac=None: "simulated" if ask("p")[0] else None
ttycheck.verify = ttycheck.hold = lambda *a: None
# the simulated build number, and a program file that has it
program = os.path.join(tmp, "program.bin")
with open(program, "wb") as f: f.write(bytes(0xB0) + bytes.fromhex("0123456789abcdef") + bytes(24))
os.environ["PICPAK_ALSO"] = program

here = runpy.run_path(os.path.join(ROOT, "tests/device.py"), run_name="device")
def ppflash(self, *a):
    self.p.close()
    if a[0] == "read":
        data = b"".join(ask("f", o, min(1 << 20, int(a[1], 16) + int(a[2], 16) - o))[1] for o in range(int(a[1], 16), int(a[1], 16) + int(a[2], 16), 1 << 20))
        with open(a[3], "wb") as f: f.write(data)
    elif a[0] != "info": here["check"](False, "ppflash %s is not possible without the real frame" % a[0])
    ask("l", 0, 1); ask("l", 0, 0); time.sleep(1)
    self.p = here["pp_session"].connect()
    return "simulated frame " + ttycheck.ALLOWED_MAC
here["Frame"].ppflash = ppflash
sys.argv = ["device.py"] + args
print("SIMULATED BOARD, no hardware")
rc = 0
try: here["main"]()
except SystemExit as e: rc = e.code or 0; print(e.code if isinstance(e.code, str) else "", end="")
time.sleep = lambda s: None; simboard.stop()
sys.exit(1 if rc else 0)
