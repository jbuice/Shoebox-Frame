#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The whole firmware on the simulated board (fw/test/board/serve.c) as a frame at a serial port, for simulated.py, simulated_bridge.py and test_owner.py.
MAIN=FOLDER: the sources of another version of the firmware. WORLD=FILE: the frame is kept there from one run to the next. WEAR=FILE: see count()."""
import atexit, json, os, signal, struct, subprocess, sys, tempfile, threading, time, types
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
_one = threading.Lock()                                  # one request at a time
_real = time.time, time.sleep; _began = None

def start(release=False, verbose=False):
    """build the board and let it run"""
    global _tmp, _board
    signal.signal(signal.SIGTERM, lambda *a: sys.exit(143))      # tools/serialport.mjs ends simulated_bridge.py that way. This folder has to go then, too
    _tmp = tempfile.TemporaryDirectory(prefix="picpak-"); program = os.path.join(_tmp.name, "board")
    rc = subprocess.run(["bash", os.path.join(ROOT, "fw/test/board/build.sh"), program, os.path.abspath(os.environ["MAIN"]) if "MAIN" in os.environ else "../../main"] + ([] if release else ["-DPICPAK_BENCH=1"]),
        stdout=2, env=dict(os.environ, STORY="serve.c")).returncode
    if rc: sys.exit(2 if rc == 2 else "the simulated board cannot be built")          # 2: there are no sources of ESP-IDF here, and the script has said so
    _board = subprocess.Popen([program] + ["-v"] * verbose, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    return _tmp.name
def stop(): _wear(); time.time, time.sleep = _real; _board.stdin.close(); return _board.wait(20)
def pretend():
    """from now on every program in this process finds the simulated frame instead of a real one, and waits in its time, which costs nothing"""
    global _began
    if _began is None: _began = time.time() - now / 1e6
    time.time, time.sleep = lambda: _began + now / 1e6, pause
    sys.modules["serial"] = types.SimpleNamespace(Serial=Serial, SerialException=OSError)
    import ttycheck
    ttycheck.ALLOWED_MAC = ttycheck.MADE_UP; ttycheck.allowed = lambda: ttycheck.MADE_UP      # the address of the simulated frame (fw/test/board/board.c); no real one can have it
    ttycheck.find = lambda: "simulated" if ask("p")[0] else None
    ttycheck.verify = ttycheck.hold = lambda *a: None

now = 0                                                  # its time in microseconds
def ask(op, a=0, b=0, data=b""):
    """one request to the simulated world: (value, bytes)"""
    global now
    with _one:
        _board.stdin.write(struct.pack("<cII", op.encode(), a, b) + data); _board.stdin.flush()
        h = _board.stdout.read(16)
        if len(h) < 16: raise SystemExit("the simulated board has stopped")
        now, value, n = struct.unpack("<QII", h)
        return value, _board.stdout.read(n)

_wear = lambda: None
def erased(): n, b = ask("e", 0, 4096); return struct.unpack("<4096I", b) + (n,)          # how often each sector has been erased, and last how often the panel has drawn
def count(since=None):
    """from now on (or from an erased() on): WEAR=FILE gets at the end what has come since (tests/erases.py)"""
    global _wear
    if "WEAR" not in os.environ: return
    was = erased() if since is None else since
    def _wear():
        atexit.unregister(_wear)
        with open(os.environ["WEAR"], "w") as f: json.dump([b - a for a, b in zip(was, erased())], f)
    atexit.register(_wear)

def pause(s):
    while s > 0: ask("s", int(min(s, 4000) * 1e6)); s -= 4000

def person(what):
    """does what device.py, unplugged() asks for"""
    print("       (a simulated person:)", what)
    press = lambda: ask("k", 0, 150_000)
    ask("c", 0); pause(30); press(); pause(140); ask("c", 1); pause(1); press()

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
