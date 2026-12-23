#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""tests/device.py without the real frame: the same program, talking to the whole firmware on the simulated board (fw/test/board/serve.c).

  simulated.py [-v] [-release] [PART ...]        parts as in device.py; the bench program, unless -release

Time is the simulated one, so waiting costs nothing. This proves that the tests and the bench program do what they are meant to do. It proves nothing
about the hardware: its results never count as device evidence."""
import io, os, runpy, struct, subprocess, sys, tempfile, time, types
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))
args = sys.argv[1:]
verbose = "-v" in args and not args.remove("-v")
release = "-release" in args and not args.remove("-release")
tmp = tempfile.TemporaryDirectory(prefix="picpak-")
board = os.path.join(tmp.name, "board")
subprocess.run(["bash", os.path.join(ROOT, "fw/test/board/build.sh"), board, os.environ.get("MAIN", "../../main")] + ([] if release else ["-DPICPAK_BENCH=1"]), check=True, env=dict(os.environ, STORY="serve.c"))
B = subprocess.Popen([board] + ["-v"] * verbose, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
START, now = time.time(), 0

def ask(op, a=0, b=0, data=b""):
    """one request to the simulated world: (value, bytes)"""
    global now
    B.stdin.write(struct.pack("<cII", op.encode(), a, b) + data); B.stdin.flush()
    h = B.stdout.read(16)
    if len(h) < 16: raise SystemExit("the simulated board has stopped")
    now, value, n = struct.unpack("<QII", h)
    return value, B.stdout.read(n)

def pause(s):
    while s > 0: ask("s", int(min(s, 4000) * 1e6)); s -= 4000

class Serial:
    """as much of pyserial as tools/picpak.py uses"""
    port = baudrate = timeout = exclusive = None
    _number, _buf, _dtr, _rts = 0, b"", True, True
    is_open = property(lambda self: bool(self._number))
    def open(self):
        self._number = ask("p")[0]; self._buf = b""
        if not self._number: raise OSError("no such port")
    def close(self): self._number = 0
    def fileno(self): return -1
    def write(self, b):
        if not self._number or not ask("w", len(b), self._number, bytes(b))[0]: raise OSError("the port has gone")
        return len(b)
    @property
    def in_waiting(self): return len(self._buf)
    def read(self, n=1):
        if not self._buf:
            ok, self._buf = ask("r", int((self.timeout or 0) * 1e6), self._number)
            if not ok: raise OSError("the port has gone")
        b, self._buf = self._buf[:n], self._buf[n:]
        return b
    def reset_input_buffer(self): self._buf = b""
    def _lines(self): ask("l", self._dtr, self._rts)
    dtr = property(lambda self: self._dtr, lambda self, v: (setattr(self, "_dtr", bool(v)), self._number and self._lines())[0])
    rts = property(lambda self: self._rts, lambda self, v: (setattr(self, "_rts", bool(v)), self._number and self._lines())[0])

time.time, time.sleep = lambda: START + now / 1e6, pause
sys.modules["serial"] = types.SimpleNamespace(Serial=Serial, SerialException=OSError)
import ttycheck
ttycheck.find = lambda mac=None: "simulated" if ask("p")[0] else None
ttycheck.verify = ttycheck.hold = lambda *a: None
# the simulated build number, and a program file that has it
program = os.path.join(tmp.name, "program.bin")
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
B.stdin.close(); time.sleep = lambda s: None; B.wait(20)
sys.exit(1 if rc else 0)
