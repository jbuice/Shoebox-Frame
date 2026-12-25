#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""One program at a time on the port of the test frame, and only on the right port: tools/ on a pseudo terminal in the place of the frame. No real port is opened.
usage: test_port.py [NAME ...]        TOOLS=FOLDER: another version of the tools (tests/on_old_code.sh)
The tools open a port with pyserial. On a computer that has none only `named` can run; the others say NOT RUN, and the exit code is 2."""
import importlib.util, json, os, re, shutil, subprocess, sys, tempfile, tty
HERE = os.path.dirname(os.path.abspath(__file__)); TOOLS = os.path.abspath(os.environ.get("TOOLS", os.path.join(HERE, "../tools")))
sys.path.insert(0, TOOLS)
import picpak, ttycheck, pp_session
master, slave = os.openpty(); tty.setraw(slave); PORT = os.ttyname(slave); os.close(slave)
seen = []                                                # what was really looked at: the open port itself, not its name
def verify(fd, *a):
    seen.append(os.ttyname(fd))
    if REFUSE: raise OSError("REFUSED: another device")
REFUSE = False
ttycheck.find, ttycheck.verify, ttycheck.allowed = lambda *a: PORT, verify, lambda: "a frame"

class Bridge:
    """tools/bridge.py as a program of its own, with the same pseudo terminal"""
    def __init__(self, refuse=False, exclusive=True):
        # a pseudo terminal keeps the "exclusive" mark of a program that was killed, a real port does not: for that test only the lock is used
        code = ("" if exclusive else "import termios; termios.TIOCEXCL = termios.TIOCNXCL\n") + "import sys, runpy; sys.path.insert(0, %r); import ttycheck\ndef verify(*a):\n  if %r: raise OSError('REFUSED: another device')\nttycheck.find, ttycheck.verify, ttycheck.allowed = lambda *a: %r, verify, lambda: 'a frame'\nrunpy.run_path(%r, run_name='__main__')" % (TOOLS, refuse, PORT, os.path.join(TOOLS, "bridge.py"))
        self.p = subprocess.Popen([sys.executable, "-c", code], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    def ask(self, op, **k):
        """-> None, or the error"""
        self.p.stdin.write(json.dumps(dict(id=1, op=op, **k)) + "\n"); self.p.stdin.flush()
        while True:
            r = json.loads(self.p.stdout.readline())
            if r.get("id"): self.mac = r.get("mac"); return r.get("error")
    def end(self): self.p.kill(); self.p.wait(); self.p.stdin.close(); self.p.stdout.close()

def busy(f):
    """f must be refused, because somebody else has the port"""
    try: r = f()
    except OSError as e: r = str(e)
    else:
        if hasattr(r, "close"): r.close(); r = None
    return r is not None and ("another program" in str(r) or "busy" in str(r) or "lock" in str(r) or "unavailable" in str(r))
def free():
    try: picpak.Picpak(PORT).close(); return True
    except OSError: return False

def lock():
    """whoever comes second is refused, in both directions, and gets the port as soon as it is free, also after a kill"""
    b = Bridge(); a = picpak.Picpak(PORT)
    assert busy(lambda: picpak.Picpak(PORT)), "a second picpak.py got the port"
    assert busy(lambda: b.ask("open")), "bridge.py got the port while picpak.py had it"
    a.close(); assert b.ask("open") is None, "bridge.py does not get a free port"
    assert busy(lambda: picpak.Picpak(PORT)), "picpak.py got the port while bridge.py had it"
    c = Bridge(); assert busy(lambda: c.ask("open")), "a second bridge.py got the port"; c.end()
    b.ask("close"); assert free(), "bridge.py keeps the port after closing it"; b.end()
    b = Bridge(exclusive=False); assert b.ask("open") is None and not free(), "the lock alone does not keep others out"; b.end(); assert free(), "the lock outlives its program"
    print("lock: picpak.py and bridge.py keep each other out; closing and dying both free the port")

def foreign():
    """a program that knows nothing of the lock is refused by the system"""
    a = picpak.Picpak(PORT)
    try: os.close(os.open(PORT, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)); other = False
    except OSError: other = True
    a.close(); assert other or os.geteuid() == 0, "a foreign program opened the port meanwhile"
    print("foreign: refused by the system while the port is in use")

def verified():
    """the open port itself is checked, and closed at once if it is the wrong one"""
    global REFUSE
    seen.clear(); picpak.Picpak(PORT).close(); assert seen == [PORT]
    REFUSE = True
    try: keep = picpak.Picpak(PORT); assert False, "opened although the check refused it"
    except OSError as e: held = e                        # holding the exception keeps everything alive that __init__ had
    REFUSE = False; assert free(), "the refused port stayed open: %s" % held
    b = Bridge(refuse=True); assert "REFUSED" in b.ask("open") and not b.mac; assert free(), "bridge.py kept a refused port"; b.end()
    b = Bridge(); assert b.ask("open") is None and b.mac == "a frame", "bridge.py does not say whose port it has opened: %s" % b.mac; b.ask("close"); b.end()
    print("verified: the open port is looked at, and closed at once if it is the wrong one; bridge.py says whose it is")

def silent():
    """a frame that does not answer: every try closes the port again"""
    try: pp_session.connect(0.3); assert False
    except TimeoutError as e: held = e
    assert free(), "a try without an answer left the port open: %s" % held
    print("silent: no answer, port closed again")

def named():
    """which frame is the test frame stands in test-frame.local and nowhere else; in doubt there is none, and then no port is even opened"""
    unit, NO = "00:00:5E:00:53:01", ("REFUSED", "names no test frame")            # set aside for examples (RFC 7042): it looks like a real one, and no device has it
    good = "# the test frame\nmac = %s\ncopy = backups/some folder/copy.bin\n" % unit
    with tempfile.TemporaryDirectory(prefix="picpak-") as d:
        os.mkdir(d + "/tools"); shutil.copy(TOOLS + "/ttycheck.py", d + "/tools"); local = d + "/test-frame.local"
        def fresh(text):
            if os.path.exists(local): os.unlink(local)
            if text is not None:
                with open(local, "wb") as f: f.write(text if isinstance(text, bytes) else text.encode())
            s = importlib.util.spec_from_file_location("fresh", d + "/tools/ttycheck.py"); m = importlib.util.module_from_spec(s); s.loader.exec_module(m); return m
        def refusal(f, *a):
            try: f(*a)
            except OSError as e: return str(e)
            return ""
        m = fresh(good); assert m.ALLOWED_MAC == unit, "another frame than the one in test-frame.local may be opened"
        assert m.allowed() == unit and m.named("copy") == "backups/some folder/copy.bin"
        fd = os.open(PORT, os.O_RDWR | os.O_NOCTTY); assert unit in refusal(m.verify, fd), "a port that is no frame at all was accepted"
        m.ALLOWED_MAC = "00:00:5E:00:53:02"; assert unit in refusal(m.verify, fd), "a program can change what the open port is compared with"
        for text in (None, "", b"\xff\xfe", good + good, good.replace(unit, ""), good.replace(unit, unit.lower()), good.replace(unit, unit[:-1]), good.replace(unit, unit + ":02"), good.replace(unit, unit + " " + unit), good.replace(unit, "*"),
                     good.replace(unit, "02:00:00:00:00:01"), good.replace(unit, "01:00:5E:00:00:01"), good.replace(unit, unit.replace(":", "-")), good.replace("mac", "MAC"), good.replace("mac", "#mac")):
            m = fresh(text); why = refusal(m.open_port, "/nowhere/there is no such port")
            assert m.ALLOWED_MAC is None and m.find() is None and all(x in why for x in NO), "%r names %s: %s" % (text, m.ALLOWED_MAC, why)
            why = refusal(m.verify, fd); assert all(x in why for x in NO), why
        os.close(fd)
        r = subprocess.run([sys.executable, d + "/tools/ttycheck.py"], capture_output=True, text=True, env=dict(os.environ, ALLOWED_MAC=unit, MAC=unit, TEST_FRAME=unit)); assert r.returncode == 2 and "names no" in r.stderr and not r.stdout, r
        for a in (unit, "--mac=" + unit, "copy " + unit): r = subprocess.run([sys.executable, d + "/tools/ttycheck.py", *a.split()], capture_output=True, text=True); assert r.returncode == 1 and unit not in r.stdout, r
    # the only place in the whole project that opens a serial port
    hits = []
    for folder in (TOOLS, HERE, os.path.join(HERE, "old"), os.path.join(HERE, "../web/test/browser"), os.path.join(HERE, "../web/test/helpers"), os.path.join(HERE, "../fw")):
        for name in sorted(os.listdir(folder)):
            if name.endswith((".py", ".mjs", ".js", ".sh")):
                with open(os.path.join(folder, name), encoding="utf-8") as f: hits += [name for l in f if re.search(r"serial\.Serial\(|import serial\b|/dev/tty(ACM|USB)|SerialPort\(", l) and "test_port" not in name]
    assert set(hits) == {"ttycheck.py"}, "these open a port, or name one: %s" % sorted(set(hits))
    print("named: only test-frame.local names the test frame; 15 files that are not exactly right name none, and then no port is opened; no other program here opens one")

if __name__ == "__main__":
    jobs = (lock, foreign, verified, silent, named); none = set(sys.argv[1:]) - {j.__name__ for j in jobs}
    if none: sys.exit("there is no such test: " + " ".join(sorted(none)))
    try: import serial; left = ()
    except ImportError: left = [j for j in jobs if j is not named and (len(sys.argv) < 2 or j.__name__ in sys.argv[1:])]
    for j in jobs:
        if j not in left and (len(sys.argv) < 2 or j.__name__ in sys.argv[1:]): j()
    if left: print("NOT RUN: %s. Python has no pyserial on this computer (python3-serial, or pip install pyserial)" % ", ".join(j.__name__ for j in left)); sys.exit(2)
    print("port ok")
