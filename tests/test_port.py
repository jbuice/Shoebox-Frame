#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Only the test frame's port is ever opened, and by one program at a time: tools/ on a pseudo terminal in the place of the frame. No real port is opened. Needs pyserial."""
import importlib.util, os, re, shutil, sys, tempfile, tty
HERE = os.path.dirname(os.path.abspath(__file__)); TOOLS = os.path.join(HERE, "../tools"); sys.path.insert(0, TOOLS)
import picpak, pp_session, ttycheck
master, slave = os.openpty(); tty.setraw(slave); PORT = os.ttyname(slave); os.close(slave); wrong = False
def verify(fd):
    if wrong or os.ttyname(fd) != PORT: raise OSError("REFUSED: another device")
ttycheck.find, ttycheck.verify, ttycheck.allowed = lambda: PORT, verify, lambda: "a frame"
def refused(f, *a):
    try: r = f(*a)
    except OSError as e: return str(e)
    r.close(); return ""
def free(): return not refused(picpak.Picpak, PORT)

a = picpak.Picpak(PORT); assert refused(picpak.Picpak, PORT), "a second program got the port"; a.close(); assert free(), "the port stayed taken"
wrong = True; assert "REFUSED" in refused(picpak.Picpak, PORT), "the wrong device was opened"; wrong = False; assert free(), "the refused port stayed open"
try: pp_session.connect(0.3); assert False
except TimeoutError: assert free(), "a try without an answer left the port open"

# Which frame it is stands in test-frame.local and nowhere else. In doubt there is none, and then no port is opened
unit = "00:00:5E:00:53:01"; good = "# the test frame\nmac = %s\ncopy = backups/some folder/copy.bin\n" % unit       # for examples (RFC 7042): it looks real, and no device has it
with tempfile.TemporaryDirectory(prefix="picpak-") as d:
    os.mkdir(d + "/tools"); shutil.copy(TOOLS + "/ttycheck.py", d + "/tools")
    def fresh(text):
        if text is not None: open(d + "/test-frame.local", "w").write(text)
        s = importlib.util.spec_from_file_location("fresh", d + "/tools/ttycheck.py"); m = importlib.util.module_from_spec(s); s.loader.exec_module(m); return m
    for text in (None, "", good + good, good.replace(unit, unit[:-1]), good.replace(unit, "02:00:00:00:00:01"), good.replace("mac", "MAC")):
        m = fresh(text); assert m.ALLOWED_MAC is None and m.find() is None and "names no test frame" in refused(m.open_port, "/nowhere"), "%r names a frame" % text
    m = fresh(good); fd = os.open(PORT, os.O_RDWR | os.O_NOCTTY)
    assert m.ALLOWED_MAC == unit and m.named("copy") == "backups/some folder/copy.bin"
    try: m.verify(fd); assert False, "a port that is no frame was accepted"
    except OSError as e: assert unit in str(e)
hits = {n for folder in (TOOLS, HERE, HERE + "/../web/test/browser", HERE + "/../fw") for n in os.listdir(folder) if n.endswith((".py", ".mjs", ".sh"))
        if re.search(r"serial\.Serial\(|import serial\b|/dev/tty(ACM|USB)", open(os.path.join(folder, n), encoding="utf-8").read())}
assert hits <= {"ttycheck.py", "test_port.py"}, "these open a port, or name one: %s" % hits
print("port ok: one program at a time, only the frame that test-frame.local names, and nothing else opens a port")
