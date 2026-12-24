#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""device.py and owner.py with a frame in memory: what belongs to the owner comes back. No port is opened.
usage: test_device.py [zone|gone|owner|parts|present]        TESTS=FOLDER: other versions of the scripts (tests/on_old_code.sh)"""
import contextlib, io, os, re, shutil, subprocess, sys, tempfile, time, types, zlib
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools")); sys.path.insert(0, os.environ.get("TESTS", HERE))
sys.modules.setdefault("serial", types.ModuleType("serial"))
import device, picpak, pp_session, ttycheck
waited = [0]                                         # nobody has to wait for a frame in memory
CLOCK = types.SimpleNamespace(**dict(vars(time), time=lambda: time.time() + waited[0], sleep=lambda s: waited.__setitem__(0, waited[0] + s)))
device.time = picpak.time = CLOCK
ttycheck.find = lambda *a: None                      # whatever is connected here: not for this test
ttycheck.ALLOWED_MAC = ttycheck.MADE_UP

class Frame(picpak.Picpak):
    """answers like the frame, without a port"""
    def __init__(self, zone=(0,), tells_zone=True):
        self.ph, self.next, self.zone, self.tells, self.shown, self.left, self.erasing = [], 7, list(zone), tells_zone, 0, None, 0
        self.set = dict(interval=3600, daily_at=481, shuffle=1, battery_mark=0, name="x"); self.lost, self.known, self.slow = False, True, 1000
    def info(self, timeout=3):
        i = dict(mac=ttycheck.ALLOWED_MAC, fw="1.4.0", build="b", store="error" if self.lost else "ok", lost=self.lost, settings_ok=self.known, erasing=self.erasing, update="confirmed", safe_mode=False, time=int(CLOCK.time() - self.slow),
                 shown=self.shown, busy=False, pending=0, blocked=0, round=[1, 3], **self.set if self.known else {})
        self.erasing = max(0, self.erasing - 1)
        return dict(i, zone=list(self.zone)) if self.tells and self.known else i
    def list(self):
        if self.lost: raise picpak.FrameError(10, "the list of photos is damaged")
        return [dict(x[0]) for x in self.ph]
    def read(self, n): return next(x[1] for x in self.ph if x[0]["id"] == n)
    def upload(self, b, title="", taken=0, orientation=0, flags=0, added=0, **k):
        if self.left == 0: raise TimeoutError("cable")
        if self.left: self.left -= 1
        self.ph.append((dict(id=self.next, crc=zlib.crc32(b), taken=taken, added=added, orientation=orientation, flags=flags, title=title), b)); self.next += 1; return self.next - 1
    def delete(self, n): self.ph = [x for x in self.ph if x[0]["id"] != n]
    def reorder(self, ids): self.ph.sort(key=lambda x: ids.index(x[0]["id"]))
    def clear(self): self.ph = []; self.shown = 0; self.lost = False
    def reset_settings(self): self.known = True; self.set = dict(interval=86400, daily_at=480, shuffle=0, battery_mark=1, name=""); self.zone = [0]
    def show(self, n): self.shown = n
    def settings(self, **k):
        if not self.known: raise picpak.FrameError(7, "the settings cannot be read")
        self.set.update(k); return self.info()
    def request(self, typ, payload=b"", timeout=3):  # set_time() is the real one: what does it send?
        assert typ == 0x51; self.slow = CLOCK.time() - int.from_bytes(payload[:4], "little")
        n = [int.from_bytes(payload[4:6], "little", signed=True)]
        for o in range(6, len(payload), 6):
            if at := int.from_bytes(payload[o:o + 4], "little"): n += [at, int.from_bytes(payload[o + 4:o + 6], "little", signed=True)]
        self.zone = n; return bytes(4)
    def close(self): pass

def part(p, work):
    """one part of device.py on this frame; its log, or what went wrong"""
    pp_session.connect = lambda *a, **k: p
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        try:
            with device.Frame() as f: work(f)
        except (device.Failed, picpak.FrameError) as e: return "failed: %s" % e
    return out.getvalue()

def zone():
    """a time zone is put back and compared, whatever it is: also one without clock changes"""
    later = 4_000_000_000
    for z in ([330], [0], [-210], [60, later, 120], [60, 1_000_000_000, 120, later, 60]):
        p = Frame(z); o = part(p, lambda f: f.p.set_time(1_800_000_000, 60, 1_800_000_100, 120))
        assert "left as found" in o and p.zone == z, "zone %s became %s: %s" % (z, p.zone, o)
    class Forgets(Frame):
        def request(self, *a, **k): self.zone = [60]; return bytes(4)
    o = part(Forgets([330]), lambda f: f.p.set_time(1_800_000_000, 0)); assert o.startswith("failed"), "a lost time zone was not noticed: " + o
    o = part(Frame([330], tells_zone=False), lambda f: None); assert "UNVERIFIED" in o, "a time zone that nobody knows was called compared: " + o
    print("zone: put back and compared, with and without clock changes; a lost one is noticed, an unknown one is said to be unknown")

def gone():
    """a part that fails leaves settings that nobody can read, or an empty frame whose list of photos is lost: both are put in order. With photos on it the list is never given up"""
    def spoil(f): f.p.known = False; f.p.lost = not f.before; raise device.Failed("in the middle")
    p = Frame([330]); o = part(p, spoil); assert o.startswith("failed: in the middle") and p.known and not p.lost and p.set["interval"] == 3600 and p.zone == [330], o
    p = Frame([330]); p.upload(b"\1" * 30000)
    def lose(f): f.p.lost = True; raise device.Failed("in the middle")
    o = part(p, lose); assert o.startswith("failed") and p.lost and len(p.ph) == 1, "photos of somebody were given up: " + o
    print("gone: settings and an empty list are made anew when a part has destroyed them; a list with photos is not")

def refuse(e): raise e

def owner():
    import owner; owner.time = CLOCK
    with tempfile.TemporaryDirectory(prefix="picpak-") as t, contextlib.redirect_stdout(io.StringIO()) as out:
        d = os.path.join(t, "private"); p = Frame([330])
        pics = [os.urandom(30000) for _ in range(5)]; pics.append(pics[0])                          # one photo twice
        for k, b in enumerate(pics): p.upload(b, "Tïtle", taken=5 + k // 5, added=9, orientation=k % 4)
        p.shown = 9; was, before = [(dict(x[0], id=0), x[1]) for x in p.ph], dict(p.set)
        def refused(job):
            try: job(p, p.info(), d)
            except (device.Failed, TimeoutError): return True
        real, p.read = p.read, lambda n: real(n) if n != 10 else refuse(TimeoutError("cable"))         # the cable comes off while it is being saved
        assert refused(owner.save) and not os.path.exists(d), "a part of the photos looks like a copy of all"
        p.read = real; p.erasing = 3; owner.save(p, p.info(), d); assert not p.erasing and not os.path.exists(d + ".part")      # something was deleted a moment ago: it waits
        owner.save(p, p.info(), d)                                                                     # once more: everything is there already
        assert os.stat(d).st_mode & 0o777 == 0o700 and all(os.stat(os.path.join(d, x)).st_mode & 0o777 == 0o600 for x in os.listdir(d))
        p.upload(os.urandom(30000), "new"); assert refused(owner.empty) and refused(owner.save) and len(p.ph) == 7, "deleted a photo that was not saved, or called the old copy complete"
        p.ph.pop(); owner.empty(p, p.info(), d); assert not p.ph
        p.set.update(interval=0, name="test"); p.zone = [60, 1_900_000_000, 120]
        p.left = 3; assert refused(owner.restore) and len(p.ph) == 3                                # the cable comes off
        p.left = None; left = [os.urandom(30000) for _ in range(3)]                                    # and meanwhile there are other photos on it: whose they are nobody knows
        for b in left: p.upload(b, "of a test")
        p.left = 1; assert refused(owner.restore); p.left = None; p.known = False; owner.restore(p, p.info(), d)          # and nobody can read the settings any more
        put = [open(os.path.join(d, "left", x), "rb").read() for x in os.listdir(os.path.join(d, "left")) if x.endswith(".bin")]; assert sorted(put) == sorted(left), "photos that were not in the folder are gone"
        assert refused(owner.forget) and os.path.isdir(d); shutil.rmtree(os.path.join(d, "left"))
        assert [(dict(x[0], id=0), x[1]) for x in p.ph] == was and p.set == before and p.zone == [330] and p.shown == p.ph[2][0]["id"] and p.slow < 2
        good = p.ph[2]; p.ph[2] = (good[0], good[1][:-1] + bytes([good[1][-1] ^ 1]))
        assert refused(owner.forget) and os.path.isdir(d), "forgot the copy although a photo on the frame is damaged"
        p.ph[2] = good; owner.forget(p, p.info(), d); assert not os.path.exists(d)
    assert "tle" not in out.getvalue(), "a title was printed"
    print("owner: saved, emptied, restored after an interruption, forgotten; nothing is deleted that is not safe elsewhere, and a save that was broken off is no copy")

def parts():
    """what tests/frame_back.sh names is there, and nothing of device.py is forgotten in it"""
    with open(os.path.join(HERE, "frame_back.sh")) as f: text = f.read()
    names = lambda t: {x for l in re.findall(r"^  device \S+ +(.+)$", t, re.M) for x in l.split()}
    there = {g.__name__ for g in (device.release,) + device.ANY + device.BENCH + device.LONG}; assert names(text) == there, "only in one of the two: %s" % ", ".join(sorted(names(text) ^ there))
    real = re.search(r"^steps\(\) \{$(.*?)^\}$", text, re.M | re.S)[1]; assert names(real) == set(device.SHORT), "the real frame gets %s" % sorted(names(real))
    assert text.count("board_only") == 2 and not re.search(r"interrupted\.py (?!ours)|left_alone|--cut|bench|page-(again|back|first)|\$PAGE (?!update)", real), "what is for the simulated board only is called for the real frame"
    print("parts: frame_back.sh names all %d parts of device.py, and only %s for the real frame" % (len(there), " and ".join(device.SHORT)))

def present():
    """the test frame is somebody's present. It gets the short check, and whatever wears it or breaks something is refused before a port is opened"""
    import interrupted, left_alone
    was, wanted = (ttycheck.ALLOWED_MAC, pp_session.connect, sys.argv), []
    def connect(*a, **k): wanted.append(1); raise device.Failed("it would have opened the port")
    def says(f, *a):
        del wanted[:]
        try: f(*a); return "it went on to the end"
        except SystemExit as e: return "%s%s" % (e.code, ", but only after it had opened the port" if wanted else "")
        except device.Failed as e: return str(e)
    ttycheck.ALLOWED_MAC, pp_session.connect = "00:00:5E:00:53:01", connect          # set aside for examples (RFC 7042): it looks like a real one, and no device has it
    try:
        def main(*parts): sys.argv = ["device.py", *parts]; return says(device.main)
        there, NO = {g.__name__ for g in (device.release,) + device.ANY + device.BENCH + device.LONG}, re.compile(r"REFUSED: .* is for the simulated board only, never for a real frame \(.*\)")
        for x in sorted(there - set(device.SHORT)): assert NO.fullmatch(main(x)), "%s: %s" % (x, main(x))
        assert NO.fullmatch(main("page", "full")) and all(main(*x) == "it would have opened the port" for x in ((), ("page",), ("rotation",), device.SHORT)), "the short check itself has to be possible"
        for f, *a in ((interrupted.main, ["updates", "copy.bin"]), (interrupted.main, ["original", "copy.bin", "--erase-everything-on-the-frame"]), (left_alone.main,)): assert NO.fullmatch(says(f, *a)), says(f, *a)
        assert says(interrupted.main, ["ours", "copy.bin"]) == "it would have opened the port", "a frame could not be helped any more"
    finally: ttycheck.ALLOWED_MAC, pp_session.connect, sys.argv = was
    page = os.path.join(HERE, "../web/test/browser/install_device.mjs"); env = dict(os.environ, PY="/bin/false")        # whatever it does, nothing can open a port
    for x in ("again", "back", "first"):
        r = subprocess.run(["node", page, x, "copy.bin", "--erase-everything-on-the-frame"], capture_output=True, text=True, env=env); assert r.returncode == 2 and "REFUSED: %s is for the simulated chip only" % x in r.stdout, r.stdout + r.stderr
    print("present: a real frame gets %s; the %d other parts, writes that are cut off, the wait in the loader and the way back through the page are refused before a port is opened" % (" and ".join(device.SHORT), len(there) - len(device.SHORT)))

if __name__ == "__main__":
    jobs = {"zone": zone, "gone": gone, "owner": owner, "parts": parts, "present": present}
    for j in sys.argv[1:] or jobs: jobs[j]()
    print("device scripts: all tests passed")
