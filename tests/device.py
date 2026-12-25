#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests on the real test unit (only the one named in tools/ttycheck.py; its USB serial number is checked on the open port and
its address again in every answer to INFO), and many more on the simulated board.

  device.py [page] [rotation] [unplugged]      all that a real frame gets, once for each version: a few photos through the real page (1 min, needs Playwright), one change of the picture
                                   (1 min; if the frame has planned one for the next ten minutes, that one), and one sleep and one waking up without the cable, which needs a person
                                   (4 min; it says what to do. NOT RUN, and exit code 2, if nobody comes in WAIT seconds, 300). It is somebody's present, so everything else is refused there

  tests/simulated.py [-release] [PART ...]      the same program with the simulated board. Without a part: all that fit the program on it, except the long ones. (minutes: what they took on the real frame, until 2026-12-24)

  any program     release storage schedule panel offscreen loader
  bench program   failures doubts gate miss arming gone limit wake cable lowbatt stuck crash sleep      (tools/ppflash.mjs update --app fw/build-bench/picpak_family.bin)
  long            rounds (8 min)   erased (5 min, reads the flash)   page   rotation   unplugged   drift (15 min)   full (4 min)
  long, bench     keep (1 min, needs Playwright, brings the release program)   hangs (7 min)   endless (11 min)   damaged (4 min)   shortwakes (4 min, reads the flash)   notice (5 min)   resort (6 min)   twelve (13 min)

miss, notice, rounds, full, damaged and shortwakes need a frame without photos: tests/owner.py takes the owner's away before and puts them back afterwards.

Every part puts back what it changed, also when it fails: its own photos are deleted; order, settings and the time zone with its clock
changes are restored; then all of it, and every byte of the photos that were there, is compared with the state before.
PICPAK_ALSO=FILE: another program that may be on the frame, for example of an earlier version. "Delete everything" is tested only on a frame without photos."""
import collections, hashlib, json, os, random, struct, subprocess, sys, tempfile, time, zlib
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import picpak, pp_session, ttycheck

T0 = time.time()
TOKEN = b"PICPAK-TEST"
NOTICE = 4294967291                                      # INFO, shown: the page that says that the next photo cannot be read
SETTINGS = ("interval", "daily_at", "shuffle", "battery_mark", "name")
RESET, BUTTON, TIMER = 0, 1, 2                           # kinds of simulated starts
FOR_GOOD = 0xFFFFFFFF
# One waking period as on battery (T_HISTORY in fw/main/bench.c). why: also "gone", the computer went in the middle of it, and it is measured from then on; ms awake; refreshes begun;
# end: how it ended; reset: why the chip had started, "last" is the watchdog that runs on its own clock; wants: seconds until the frame itself wanted to wake up, None = not at all
Waking = collections.namedtuple("Waking", "why ms draws end reset wants")
WHY, END = ("reset", "button", "timer", "release", "gone"), ("cut off", "asleep", "asleep, but not in order")
STARTS = {1: "power", 3: "software", 4: "crash", 5: "watchdog", 6: "watchdog", 7: "last", 8: "sleep", 9: "brownout", 11: "usb"}


class Failed(Exception):
    pass
class NotRun(Exception):
    pass

def log(*a): print("%6.1f" % (time.time() - T0), *a, flush=True)
def check(ok, what):
    log("ok  " if ok else "FAIL", what)
    if not ok:
        raise Failed(what)
def refuses(p, status, typ, payload, what):
    try:
        p.request(typ, payload)
    except picpak.FrameError as e:
        return check(e.status == status, "%s refused (%s)" % (what, e))
    check(False, what + " was accepted")

def zone_at(zone, now):
    """what a time zone as in INFO, [minutes, UTC seconds, minutes, ...], means from `now` on: (minutes, clock changes to come)"""
    off, later = zone[0], []
    for at, then in zip(zone[1::2], zone[2::2]):
        if at <= now: off = then
        else: later.append((at, then))
    return off, later

def pattern(kind):
    """packed frames, bottom row first"""
    rows = []
    for y in range(300):
        if kind == "bars":       # black, white, yellow, red from left to right; top 40 rows white with a black left half
            r = bytes([0x00] * 25 + [0x55] * 25 + [0xAA] * 25 + [0xFF] * 25) if y >= 40 else bytes([0x00] * 50 + [0x55] * 50)
        else:                    # checkerboard of the four colours, 50 px squares
            r = b"".join(bytes([0x55 * ((x // 50 + y // 50) % 4)]) for x in range(0, 400, 4))
        rows.append(r)
    return b"".join(reversed(rows))


def told(h):
    """waking periods in words, for the log"""
    return "; ".join("%s after %s: %.2f s, %d refresh%s, %s%s" % (x.why, x.reset, x.ms / 1000, x.draws, "" if x.draws == 1 else "es", x.end, "" if x.end != "asleep" else
                     ", wants to wake up in %d s" % x.wants if x.wants is not None else ", no wake-up planned") for x in h)

class Frame:
    """One part of the tests: remembers photos, order and settings and puts them back at the end."""
    def __enter__(self):
        self.p = pp_session.connect()
        self.again(); i = self.p.wait_idle(); t = time.time()
        while i["erasing"] and time.time() - t < 400: time.sleep(1); i = self.p.info()          # that would go on in the next waking periods as on battery, and they are measured
        check(i["mac"] == ttycheck.ALLOWED_MAC, "MAC is the test unit")
        check(i["store"] == "ok" and i["settings_ok"] and i["update"] == "confirmed", "photo memory and settings in order, version confirmed")
        self.before, self.set, self.mine = self.p.list(), {k: i[k] for k in SETTINGS}, []
        self.shown, self.zone = i["shown"], i.get("zone")             # version 1.1 does not tell its time zone: then it cannot be put back or compared
        self.data = {x["id"]: self.p.read(x["id"]) for x in self.before}
        return self

    def __getattr__(self, name):
        return getattr(self.p, name)

    def add(self, frame, title="test", **kw):
        n = self.p.upload(frame, title, **kw)
        self.mine.append(n)
        return n

    def again(self, timeout=30):
        """connect again after a restart or sleep"""
        self.p.close()
        self.p = pp_session.connect(timeout)
        t = time.time()                                  # in the first moments a version may still be on trial
        while self.p.info()["update"] == "trial" and not self.p.info()["safe_mode"] and time.time() - t < 3: time.sleep(0.1)
        return self.p.info()

    def ppflash(self, *args):
        """read-only use of the flash tool; the frame restarts"""
        self.p.close()
        r = subprocess.run(["node", os.path.join(ROOT, "tools/ppflash.mjs"), *map(str, args)], capture_output=True, text=True)
        time.sleep(1)
        self.p = pp_session.connect()
        check(r.returncode == 0 and ttycheck.ALLOWED_MAC in r.stdout, "ppflash %s" % " ".join(map(str, args[:3])))
        return r.stdout

    def restart(self):
        self.p.wait_idle()
        self.p.reboot(); self.p.close(); time.sleep(1.2)
        self.p = pp_session.connect()
        return self.p.info()

    def series(self, kind, comeback, more, takes, before=()):
        """1 + more starts as on battery, whatever causes them (timer, crash), takes = seconds for all of them: [Waking]. before: a test command to be given just before"""
        self.p.wait_idle(); self.p.test(27)
        if before: self.p.test(*before)
        self.p.test(10, kind, comeback, 0, more); return self.history(more + 1, takes)

    def goes(self, ms, comeback=8, takes=2):
        """the computer goes in so many ms, whatever the frame is doing then: the rest of this waking period"""
        self.p.test(27); self.p.test(13, ms, comeback); return self.history(1, ms / 1000 + takes + comeback)[0]

    def history(self, n, takes):
        self.p.close(); time.sleep(takes); t, h = time.time(), []
        while True:
            self.again(200); h += self.p.test(27)          # it is told only once
            if len(h) >= n or time.time() - t > 300: break
            self.p.close(); time.sleep(5)           # still in the middle of it: a look at INFO does not disturb a simulated period
        h = [Waking(WHY[a], b, c, END[d], STARTS.get(e, e), None if w < 0 else w) for a, b, c, d, e, w in h]
        check(len(h) == n, "%d waking period%s as on battery: %s" % (n, "" if n == 1 else "s", told(h)))
        return h

    def usb_reset(self):
        """hard reset by the lines of the USB port, whatever it is doing"""
        self.p.s.dtr = False; self.p.s.rts = True; time.sleep(0.1); self.p.s.rts = False; time.sleep(1.5)
        return self.again()

    def run(self, kind, comeback=5, hold=0, takes=3):
        """one waking period as on battery, takes = seconds it should need at most; returns INFO and the frame's log after the
        timer has brought it back. The port stays closed meanwhile, so that nothing here can keep the frame awake."""
        was = self.p.wait_idle()["sleep"]["wakes"]
        self.p.test(10, kind, comeback, hold); self.p.close()
        time.sleep(1 + takes + comeback)
        for _ in range(20):
            i = self.again(60)
            if (i["sleep"]["wakes"] == 1 if kind == RESET else i["sleep"]["wakes"] >= was + 2): break       # a reset clears the counter
            self.p.close(); time.sleep(2)
        else: check(False, "the frame did not come back as planned: %s" % i["sleep"])
        return i, [dict(zip(("why", "boot", "awake", "light", "draws"), x)) for x in i["sleep"]["log"]]

    def __exit__(self, kind, value, tb):
        if kind and kind is not Failed: log("ERROR", kind.__name__, value)
        try:
            for k in range(6):                       # it may be in the middle of a simulated waking period, or of a drawing that will never end
                try:
                    if self.again().get("bench"):
                        for off in ((5, 0, 0), (14, 0), (16, 1, 0), (17, 0, 0), (19, 0), (20, 0), (21, 0, 0), (22, 0), (23, 0, 0), (26, 0, 0, 0), (28, 0), (29, 0, 0), (30, 0, 0), (31, 0, 0), (32, 0)): self.p.test(*off)
                    time.sleep(k * 5); self.p.wait_idle(); break
                except (OSError, TimeoutError): time.sleep(15)
            if self.p.info()["safe_mode"]: self.p.reboot(); time.sleep(1.5); self.again()
            self.p.wait_idle()
            i, t = self.p.info(), time.time()
            while not i["settings_ok"] and time.time() - t < 15: time.sleep(0.5); i = self.p.info()
            if not i["settings_ok"]: log("the settings are gone: new ones"); self.p.reset_settings()
            if i.get("lost") and not self.before: log("the list of photos is gone: a new one"); self.p.clear()
            here = {x["id"] for x in self.p.list()}
            for n in self.mine:
                if n in here: self.p.delete(n)
            old = [x["id"] for x in self.before]
            if old: self.p.reorder(old)
            i = self.p.settings(**{k: v for k, v in self.set.items()})
            self.p.set_time(zone=self.zone)
            if old and self.shown in old: self.p.show(self.shown)
            self.p.wait_idle()
            now = self.p.list()
            i = self.p.info(); t = time.time()
            zone = self.zone is None or zone_at(i["zone"], t) == zone_at(self.zone, t)
            check(now == self.before and {k: i[k] for k in SETTINGS} == self.set and zone and all(self.p.read(n) == d for n, d in self.data.items()),
                  "left as found: %d photos, their order and every byte, the settings and the time zone%s" % (len(now), "" if self.zone else " (UNVERIFIED: this version does not tell it, now this computer's)"))
        finally:
            self.p.close()
        return False


def stamp():
    """what exactly is being tested"""
    sh = lambda *a: subprocess.run(a, cwd=ROOT, capture_output=True, text=True).stdout.strip()
    app = lambda f: open(os.path.join(ROOT, f), "rb").read() if os.path.exists(os.path.join(ROOT, f)) else b""
    p = pp_session.connect(); i = p.info(); p.close()
    log("commit %s%s, tests/device.py %s" % (sh("git", "rev-parse", "--short", "HEAD"), " with changes in " + sh("git", "diff", "--name-only", "HEAD").replace("\n", " ") if sh("git", "status", "--porcelain", "--untracked-files=no") else "",
        hashlib.sha256(open(__file__, "rb").read()).hexdigest()[:12]), time.strftime("%Y-%m-%d %H:%M UTC", time.gmtime()))
    log("frame %s, firmware %s, build %s, runs from %s%s" % (i["mac"], i["fw"], i["build"], i["partition"], ", BENCH PROGRAM" if i.get("bench") else ""))
    for f in ("fw/prebuilt/picpak_family.bin", "fw/build-bench/picpak_family.bin", os.environ.get("PICPAK_ALSO", "")):
        d = app(f)
        if d and d[0xB0:0xD0].hex().startswith(i["build"]): log("that is %s, SHA-256 %s" % (f, hashlib.sha256(d).hexdigest())); break
    else: check(False, "the program on the frame is one of fw/prebuilt, fw/build-bench and $PICPAK_ALSO")
    return i


# ---- any program ----

def release():
    """the release really is one: no test commands, not even with the token"""
    with Frame() as f:
        i = f.info()
        check("bench" not in i, "not a bench program")
        for what in range(1, 33):
            try: f.request(0x7E, TOKEN + bytes([what]) + struct.pack("<I", 1)); check(False, "test command %d accepted" % what)
            except picpak.FrameError as e:
                if e.status != 2: check(False, "test command %d: %s" % (what, e))
        check(f.info()["uptime_s"] >= i["uptime_s"], "all 32 test commands with the right token: unknown command, and the frame runs on")


def storage():
    with Frame() as f:
        if not f.before:
            n = f.add(os.urandom(30000), "x")
            refuses(f, 1, 0x32, b"yes", "delete everything without the token")
            t = time.time(); f.clear()
            check(f.list() == [], "delete everything empties the frame (%.1f s)" % (time.time() - t))
        frames, ids = {}, []
        t = time.time()
        for k in range(12):
            d = os.urandom(30000)
            ids.append(f.add(d, "Föto %d" % k, taken=1000 + k, orientation=k % 4))
            frames[ids[-1]] = d
        log("12 uploads in %.1f s" % (time.time() - t))
        check(all(f.read(n) == frames[n] for n in ids), "all read back byte for byte")
        l = {x["id"]: x for x in f.list()}
        check(all(l[n]["title"] == "Föto %d" % k and l[n]["orientation"] == k % 4 and l[n]["taken"] == 1000 + k
                  and l[n]["crc"] == zlib.crc32(frames[n]) for k, n in enumerate(ids)), "list: title, date, orientation, CRC")
        old = [x["id"] for x in f.before]
        want = old + ids[::-1]
        f.reorder(want)
        check([x["id"] for x in f.list()] == want, "reorder")

        # exactly once: the answer to END gets lost, the sender asks again
        d, tx, added = os.urandom(30000), random.randrange(1, 65536), int(time.time())
        n = f.add(d, "once", tx=tx, added=added); want.append(n); frames[n] = d
        end = struct.pack("<HII", tx, zlib.crc32(d), added)
        check(all(struct.unpack("<II", f.request(0x12, end)) == (n, zlib.crc32(d)) for _ in range(3)), "END repeated three times: the same photo each time")
        check(f.upload(d, "once", tx=tx, added=added) == n and [x["id"] for x in f.list()] == want, "the whole upload repeated: still stored only once")

        d = os.urandom(30000)
        hdr = lambda size, crc, o=0, t=b"": struct.pack("<IIIIBBB", size, crc, 0, 0, o, 0, len(t)) + t
        refuses(f, 1, 0x10, hdr(29999, 0), "wrong size")
        refuses(f, 1, 0x10, hdr(30000, 0, 9), "bad orientation")
        refuses(f, 1, 0x10, hdr(30000, 0)[:-1] + b"\x20", "title length beyond the packet")
        f.request(0x10, hdr(30000, zlib.crc32(d) ^ 1))
        refuses(f, 1, 0x11, struct.pack("<I", 4096) + d[:100], "gap in the upload")
        refuses(f, 7, 0x12, b"", "commit of a half upload")
        for o in range(0, 30000, 4096):
            f.request(0x11, struct.pack("<I", o) + d[o:o + 4096])
        refuses(f, 1, 0x11, struct.pack("<I", 29999) + b"ab", "write past the end")
        refuses(f, 5, 0x12, b"", "upload with a wrong CRC")
        refuses(f, 3, 0x21, struct.pack("<IIH", 0xFFFFFF, 0, 10), "read of a missing photo")
        refuses(f, 1, 0x21, struct.pack("<IIH", ids[0], 29999, 2), "read past the end")
        refuses(f, 2, 0x55, b"", "unknown command")
        refuses(f, 2, 0x7E, b"nope", "test command without the token")
        f.p.s.write(b"\xa5\x5a\x01\x01garbage" + os.urandom(500)); time.sleep(1.2)
        check(f.info()["photos"] == len(want), "still answers after garbage")

        s = f.settings(interval=3600, shuffle=1, battery_mark=0, daily_at=481, name='Oma "Anna"')
        now = lambda i: tuple(i[k] for k in SETTINGS)
        check(now(s) == (3600, 481, 1, 0, "Oma Anna"), "all five settings stored")
        i = f.restart()
        check(now(i) == (3600, 481, 1, 0, "Oma Anna") and i["reset"] == "software", "settings survive a restart")
        check([x["id"] for x in f.list()] == want and all(f.read(n) == d for n, d in frames.items()), "photos and order survive a restart, all %d byte for byte" % len(frames))
        check(struct.unpack("<II", f.request(0x12, end))[0] == n, "END repeated after a restart: still the same photo")
        for n in ids: f.delete(n)
        check([x["id"] for x in f.list()] == want[:len(old)] + want[-1:], "delete; the other photos untouched")
        log("info", {k: f.info()[k] for k in ("heap", "bad_frames", "crashes", "erasing")})


def panel():
    with Frame() as f:
        a = f.add(pattern("bars"), "test bars")
        b = f.add(pattern("check"), "test check")
        f.show(a)
        time.sleep(1)
        check(f.info()["busy"], "refresh running, USB still answers")
        t = time.time()
        c = f.add(os.urandom(30000), "during refresh")
        check(f.info()["busy"] and time.time() - t < 3, "upload during a refresh (%.2f s)" % (time.time() - t))
        f.delete(c)
        refuses(f, 7, 0x60, b"\x00", "restart during a refresh")
        i = f.wait_idle()
        log(i["panel"], i["off"])
        check(i["shown"] == a and i["panel"]["ok"] and 8000 < i["panel"]["refresh_ms"] < 35000, "bars shown")
        check(i["off"]["panel"], "panel confirmed that it switched its power off")
        check(i["off"]["imu"], "motion sensor (id 0x%02x) read back as switched off" % i["off"]["imu_id"])
        n = i["panel"]["count"]
        f.show(a); time.sleep(0.5)
        check(f.info()["panel"]["count"] == n and not f.info()["busy"], "same photo is not drawn again")
        f.step(1); i = f.wait_idle()
        check(i["shown"] == b and i["panel"]["ok"], "next")


def offscreen():
    """a deleted photo leaves the screen, whatever happens in between"""
    with Frame() as f:
        f.settings(shuffle=0)                                # b has to be the next one after a
        a, b, c = (f.add(pattern(k), "off " + k) for k in ("bars", "check", "bars"))
        f.show(a); n = f.wait_idle()["panel"]["count"]
        f.delete(a); i = f.wait_idle()
        check(i["shown"] == b and i["panel"]["count"] == n + 1 and i["panel"]["ok"] and not i["replacing"], "photo deleted while shown: the next one is drawn in its place")
        # the worst moment: deleted while it is being drawn, and a reset before anything else can be drawn
        f.show(c); time.sleep(2); f.delete(c); i = f.info()
        check(i["busy"] and i["replacing"], "photo deleted while it is being drawn: INFO says that a deleted photo is on the screen")
        i = f.usb_reset()
        check(i["reset"] == "usb" and i["uptime_s"] < 5, "hard reset at that moment")
        i = f.wait_idle(); check(i["shown"] == b and i["panel"]["count"] == 1 and i["panel"]["ok"] and not i["replacing"], "after the start the frame replaces it by itself (one refresh since the reset)")


def loader():
    """LOADER: a frame that draws is not reset, and one that is held for the loader begins nothing new (Q4)"""
    with Frame() as f:
        a, b, c = (f.add(pattern(k), "loader " + k) for k in ("bars", "check", "bars")); f.show(a); f.wait_idle(); want = f.list()
        f.show(b); time.sleep(2); check(f.info()["busy"], "a picture is being drawn")
        refuses(f, 7, 0x61, bytes([20]), "holding it for the loader meanwhile")
        t = time.time(); f.hold(20); i = f.info()
        check(i["shown"] == b and i["panel"]["ok"] and not i["busy"] and 18 <= i["held"] <= 20, "held %.0f s later: the drawing has been finished and written down before" % (time.time() - t))
        for typ, payload, what in ((0x10, struct.pack("<IIIIBBB", 30000, 0, 0, 0, 0, 0, 0), "an upload"), (0x30, struct.pack("<I", a), "deleting a photo"), (0x31, struct.pack("<II", b, a), "a new order"),
                                   (0x32, b"ERASE-ALL-PHOTOS", "deleting everything"), (0x40, struct.pack("<BI", 0, c), "another photo"), (0x50, b"interval=3600", "a setting"),
                                   (0x51, struct.pack("<IhIh", int(time.time()), 60, 0, 60), "the time"), (0x52, b"RESET-SETTINGS", "resetting the settings"), (0x60, b"\0", "a restart")): refuses(f, 7, typ, payload, what)
        check(f.list() == want and f.read(b) == pattern("check"), "photos can still be listed and read")
        f.hold(4); t = time.time(); time.sleep(5); i = f.info(); check(i["held"] == 0 and i["shown"] == b and not i["busy"], "4 s, and it is over by itself: nothing has been drawn")
        f.show(c); i = f.wait_idle(); check(i["shown"] == c, "and everything works again")
        f.hold(60); f.hold(0); f.show(a); i = f.wait_idle(); check(i["shown"] == a and i["held"] == 0, "let go before its time")
        f.hold(30); i = f.usb_reset(); check(i["reset"] == "usb" and i["held"] == 0 and i["shown"] == a, "a reset ends it, too")
        i = f.wait_idle(); check(i["panel"]["count"] == 0 and f.list() == want, "nothing had to be drawn again")


CHOICES = (0, 3600, 7200, 14400, 21600, 86400)          # off, 1, 2, 4, 6 hours, daily

def schedule():
    """rotation settings: exactly the agreed choices, kept over a restart; the plan is not moved by choosing a photo"""
    with Frame() as f:
        for v in ("7", "300", "1800", "10800", "43200", "172800", "-3600", "3600x", ""):
            refuses(f, 1, 0x50, ("interval=" + v).encode(), "interval %r" % v)
        for v in ("1440", "-1", "8:00"):
            refuses(f, 1, 0x50, ("daily_at=" + v).encode(), "daily_at %r" % v)
        for v in CHOICES:
            s = f.settings(interval=v)
            ok = s["interval"] == v and (s["next_change_s"] == -1 if v == 0 else v == 86400 or v - 3 <= s["next_change_s"] <= v)
            i = f.restart()
            check(ok and i["interval"] == v and i["reset"] == "software", "interval %d stored and kept over a restart" % v)
        refuses(f, 1, 0x51, struct.pack("<IhIh", 1000, 0, 0, 0), "time in 1970")
        refuses(f, 1, 0x51, struct.pack("<IhIh", 1800000000, 2000, 0, 0), "impossible time zone")
        refuses(f, 1, 0x51, struct.pack("<Ih", 1800000000, 0) + struct.pack("<Ih", 1810000000, 60) * 9, "nine clock changes")
        base = 1800000000 // 86400 * 86400                   # some midnight UTC; the frame is told it is 07:58:20 local
        f.settings(interval=86400, daily_at=480)
        f.set_time(base + 6 * 3600 + 3500, 60)
        n = f.info()["next_change_s"]
        check(97 <= n <= 100, "daily at 08:00, told it is 07:58:20: next change in %d s" % n)
        n = f.settings(daily_at=477)["next_change_s"]
        check(86310 <= n <= 86321, "daily at 07:57: tomorrow (%d s)" % n)
        f.set_time(base + 6 * 3600 + 3500, 60, base + 6 * 3600 + 3600, 120)
        n = f.info()["next_change_s"]
        check(82710 <= n <= 82721, "daylight saving change in between is taken into account (%d s)" % n)
        day = 86400
        f.set_time(base + 6 * 3600 + 3500, 60, base - 300 * day, 0, [(base - 100 * day, 120), (base + 6 * 3600 + 3600, 120), (base + 200 * day, 60)])
        n = f.info()["next_change_s"]
        check(82710 <= n <= 82721, "the same with four changes stored: the right one counts (%d s)" % n)
        i = f.restart()
        check(abs(i["next_change_s"] - n) < 15, "clock changes and plan survive a restart (%d s)" % i["next_change_s"])
        log("clock was off by", f.set_time(), "s (set to the real time again)")
        f.settings(interval=3600)
        a = f.add(pattern("bars"), "plan")
        n0, t0 = f.info()["next_change_s"], time.time()
        f.show(a); time.sleep(1); i = f.wait_idle()
        check(abs(n0 - i["next_change_s"] - (time.time() - t0)) < 2.5, "choosing a photo does not move the plan (%d -> %d)" % (n0, i["next_change_s"]))


# ---- bench program ----

def failures():
    """photo memory or settings memory stop working: nothing is lost, nothing pretends to have worked"""
    with Frame() as f:
        for k in range(3): f.add(os.urandom(30000), "fail %d" % k)
        want = f.list(); data = {x["id"]: f.read(x["id"]) for x in want[-3:]}
        f.wait_idle()
        for n in (1, 2, 17, 18, 19, 200):
            f.test(12, n); time.sleep(1.2); i = f.again()
            if i["store"] != "ok" or f.list() != want: check(False, "read number %d fails: %s" % (n, i["store"]))
        check(True, "one failed read while mounting (number 1, 2, 17, 18, 19, 200): tried again, all photos there")
        f.test(12, 0, 9000); time.sleep(1.5); i = f.again()
        log({k: i[k] for k in ("store", "photos", "pending", "shown", "busy")})
        check(i["store"] == "error", "every read fails for 9 s: the frame says that the photo memory cannot be read")
        refuses(f, 10, 0x20, b"\0\0", "list (no empty list instead)")
        refuses(f, 10, 0x10, struct.pack("<IIIIBBB", 30000, 0, 0, 0, 0, 0, 0), "upload")
        refuses(f, 10, 0x30, struct.pack("<I", want[0]["id"]), "delete")
        refuses(f, 10, 0x31, struct.pack("<I", want[0]["id"]), "reorder")
        refuses(f, 10, 0x40, struct.pack("<BI", 1, 0), "next")         # ("delete everything" is obeyed also now, so it is not asked for here)
        t = time.time()
        while f.info()["store"] != "ok" and time.time() - t < 30: time.sleep(0.5)
        check(f.info()["store"] == "ok", "it came back by itself after %.0f s" % (time.time() - t))
        check(f.list() == want and all(f.read(n) == d for n, d in data.items()), "all photos, their order and their data are unchanged")

        old = {k: f.info()[k] for k in SETTINGS}
        f.test(14, 1)
        refuses(f, 6, 0x50, b"interval=7200\nname=Not saved", "settings that cannot be stored (no false \"Saved\")")
        i = f.info(); check(i["settings_ok"] and {k: i[k] for k in SETTINGS} == old, "the old settings stay in force, and nobody is told to give them up")
        f.test(14, 0); i = f.settings(interval=7200 if old["interval"] != 7200 else 3600); check(i["settings_ok"] and i["interval"] != old["interval"], "works again")

        r = f.test(15, timeout=8)
        log("panel in sleep:", r)
        check(r["reacts_awake"] and not r["reacts_asleep"], "the panel obeys a command when awake and ignores the same command in its sleep")
        log("spare pins:", json.dumps(f.test(6)))
        # a finger while the computer is connected
        f.wait_idle(); a = f.info()["shown"]; f.test(9, 300); time.sleep(1.5); i = f.wait_idle()
        check(i["shown"] != a, "short press while connected: next photo")


def doubts():
    """what cannot be known or written is never taken for done: panel, list of photos, erasing, settings, state of the version"""
    with Frame() as f:
        a, b, c = (f.add(pattern(k), "doubt " + k) for k in ("bars", "check", "bars"))
        f.show(a); f.wait_idle(); want = f.list(); data = {n: f.read(n) for n in (a, b, c)}
        whole = lambda: all(f.read(n) == d for n, d in data.items())

        f.test(16, 1, 1); f.show(b); time.sleep(0.5); t = time.time(); i = f.info()
        while (i["panel"]["ok"] or i["shown"]) and time.time() - t < 60: time.sleep(0.2); i = f.info()      # the end of a drawing counts when it is written down
        check(not i["panel"]["ok"] and i["shown"] == 0 and i["pending"] == b, "the panel reports a failed refresh: what is on the screen counts as unknown, and the photo is still to be drawn")
        i = f.wait_idle(90); check(i["shown"] == b and i["panel"]["ok"], "drawn at the next try, %.0f s later" % (time.time() - t))

        f.test(20, 1); f.show(a); t = time.time(); time.sleep(60); i = f.info()
        check(i["busy"] and i["shown"] == b, "the panel never answers: after 60 s the frame still answers and does not call the photo shown")
        while i["reset"] != "crash" and time.time() - t < 110:
            try: i = f.again(20)
            except (OSError, TimeoutError): pass
            time.sleep(0.5)
        check(i["reset"] == "crash" and i["crashes"] == 1, "it switched the panel off and started again %.0f s after the request" % (time.time() - t))
        i = f.wait_idle(90); check(i["shown"] == a and i["panel"]["ok"] and f.list() == want, "then the photo was drawn")

        # power cut (restart) at the n-th access to the list of photos, 50, 500 and 5000 us after it began
        ids, cuts, new = [x["id"] for x in want], 0, 0
        for n in (1, 2, 3, 4):                               # erase and write the first copy, erase and write the second one
            for us in (50, 500, 5000):
                was = [x["id"] for x in f.list()]; turned = was[::-1]; f.test(17, n, us)
                try: f.reorder(turned)
                except (OSError, TimeoutError): pass
                time.sleep(1.2); i = f.again(); f.test(17, 0, 0); f.wait_idle(); now = [x["id"] for x in f.list()]
                if now not in (was, turned) or i["store"] != "ok" or not whole(): check(False, "cut at access %d, %d us: %s" % (n, us, now))
                cuts += i["uptime_s"] < 8; new += now == turned
        check(cuts == 12, "12 restarts while the list of photos was written: afterwards the old order (%d times) or the new one (%d), every photo whole" % (12 - new, new))
        # the same with the settings: six accesses, the oldest copy first
        cuts = new = 0; old = {k: f.info()[k] for k in SETTINGS}
        for n in range(1, 7):
            for us in (30, 2000):
                was = f.info()["interval"]; then = 7200 if was != 7200 else 14400; f.wait_idle(); f.test(14, 0, n, us)
                try: f.settings(interval=then)
                except (OSError, TimeoutError): pass
                time.sleep(1.2); i = f.again(); f.test(14, 0); f.wait_idle(); cuts += i["uptime_s"] < 8
                if not i["settings_ok"] or i["interval"] not in (was, then) or {**old, "interval": 0} != {k: k != "interval" and i[k] for k in SETTINGS}: check(False, "cut at access %d, %d us: %s" % (n, us, i))
                new += i["interval"] == then
        check(cuts == 12, "12 restarts while the settings were saved: afterwards the old ones (%d times) or the new ones (%d), never others and never none" % (12 - new, new))
        for k in range(8): f.reorder([x["id"] for x in f.list()][::-1])      # every sector takes a whole list again: right after a cut, one failure more would put its pair out of use for good
        turned = [x["id"] for x in f.list()][::-1]; f.test(17, 1, 0); f.reorder(turned); check([x["id"] for x in f.list()] == turned and f.info()["store"] == "ok", "one write of the list fails: tried again at once, the new order is there")
        f.test(17, 1, 0, 3); refuses(f, 6, 0x31, struct.pack("<%dI" % len(ids), *turned[::-1]), "a new order that could not be written, three times in a row")
        t = time.time()
        while f.info()["store"] != "ok" and time.time() - t < 20: time.sleep(0.3)
        check(f.info()["store"] == "ok" and whole(), "the memory is looked at again by itself, everything is there")

        # power cut while a deleted photo is being erased
        x = f.add(os.urandom(30000), "goes"); f.wait_idle(); f.test(19, 3); f.mine.remove(x)
        try: f.delete(x); check(False, "deleting was answered before the cut")
        except (OSError, TimeoutError): pass                 # answered only when the erasing is over
        time.sleep(2.5); i = f.again()
        check(i["uptime_s"] < 8 and i["reset"] == "software", "restart in the middle of erasing a deleted photo")
        t = time.time()
        while f.info()["erasing"] and time.time() - t < 60: time.sleep(0.3)
        check(not f.info()["erasing"] and x not in [y["id"] for y in f.list()] and whole(), "it went on erasing by itself; the photo stays deleted, the others are whole")

        f.wait_idle(); old = {k: f.info()[k] for k in SETTINGS}
        f.test(18, 9000, 0, 0); time.sleep(1.5); i = f.again()
        check(not i["settings_ok"] and not any(k in i for k in SETTINGS + ("zone",)), "settings cannot be read for 9 s after the start: the frame says so, and no values")
        refuses(f, 7, 0x50, b"interval=7200", "changing settings that nobody knows"); refuses(f, 6, 0x51, struct.pack("<IhIh", int(time.time()), 60, 0, 60), "another time zone")
        t = time.time()
        while not f.info()["settings_ok"] and time.time() - t < 30: time.sleep(0.3)
        check({k: f.info()[k] for k in SETTINGS} == old, "read again by itself: the owner's settings, not the usual ones")
        f.wait_idle(); f.test(18, 0, 0, 5000); time.sleep(1.5); i = f.again()
        check(i["update"] == "unknown", "the state of this version cannot be found out: it is not called confirmed")
        refuses(f, 7, 0x30, struct.pack("<I", a), "deleting a photo meanwhile")
        t = time.time()
        while f.info()["update"] != "confirmed" and time.time() - t < 15: time.sleep(0.2)
        check(f.info()["update"] == "confirmed" and f.list() and whole(), "confirmed when the records could be read")


def wake():
    """complete waking periods as on battery, one for each reason: how long is the chip awake?"""
    with Frame() as f:
        for k in ("bars", "check", "bars", "check"): f.add(pattern(k), "wake " + k)
        rows = []
        def one(name, kind, draws, most, mv=0, hold=0, comeback=5):
            f.test(5, mv, 0)
            n = f.wait_idle()["panel"]["count"]
            i, l = f.run(kind, comeback, hold, takes=3 + 19 * draws + hold / 1000)
            e = l[0] if l[0]["why"] == ("reset", "button", "timer")[kind] else check(False, "log %s" % l)
            cpu = e["awake"] - e["light"] + e["boot"]
            rows.append((name, e["boot"], e["awake"], e["light"], cpu, e["draws"]))
            check(e["draws"] == draws and e["awake"] <= most, "%s: %d refreshes, start %d ms, awake %d ms, of it %d ms in light sleep, processor %d ms"
                  % (name, e["draws"], e["boot"], e["awake"], e["light"], cpu))
            f.wait_idle()
            return i
        one("timer, picture changes", TIMER, 1, 20500)
        one("button, next picture", BUTTON, 1, 21000)
        one("reset, nothing to draw", RESET, 0, 1500)
        one("timer, battery too low to draw", TIMER, 0, 1500, mv=3200)
        one("button, battery too low to draw", BUTTON, 0, 2500, mv=3200)
        i = one("button held for 2 s, previous picture", BUTTON, 1, 23000, hold=2000)
        check(i["off"]["panel"] and i["off"]["imu"] and i["off"]["wake"], "panel and motion sensor off, both wake-up sources accepted by the chip")
        log("| start by | start ms | awake ms | light sleep ms | processor ms | refreshes |")
        for r in rows: log("| %s | %d | %d | %d | %d | %d |" % r)
        # The next start is a real one from the timer, with the computer connected: it must notice the computer.
        z = f.info()["sleep"]; log({k: z[k] for k in ("lines", "lines_driven", "check_us", "boot_ms")})
        check(z["lines"] == 0 and z["lines_driven"] & 2, "computer recognised on the data lines, and the look at them can tell the difference")


def cable():
    """the cable is plugged in while the picture changes on battery, and the button pressed: that connects the frame, at once, and does not bring one more picture"""
    with Frame() as f:
        for k in ("bars", "check"): f.add(pattern(k), "cable " + k)
        n = f.wait_idle()["panel"]["count"]
        # pressed at the start and 9 s later, for 1.2 s, because a simulated finger cannot wake the chip from light sleep; the cable comes after 6 s
        f.test(26, 9000, 1200, 10); f.test(28, 6000); f.test(10, BUTTON, 30, 0); f.p.close(); time.sleep(1); t = time.time()
        i = f.again(30); took = time.time() - t
        check(8.5 < took < 14 and i["busy"] and i["panel"]["count"] == n, "the frame answers %.1f s after the start, %.1f s after the second press, while the picture is still being drawn" % (took, took - 9))
        f.wait_idle(); time.sleep(3); i = f.info()
        check(i["panel"]["count"] == n + 1 and i["panel"]["ok"] and not i["busy"], "one picture has been drawn, not two")


def lowbatt():
    """no refresh without a good voltage measured right now, through the real path of button and timer"""
    with Frame() as f:
        for k in ("bars", "check", "bars"): f.add(pattern(k), "low " + k)
        def one(what, draws, mv, fails, kind, hold=0):
            f.test(5, mv, fails); f.wait_idle()
            i, l = f.run(kind, 5, hold, takes=5 + 19 * draws + hold / 1000)
            check(l[0]["draws"] == draws, "%s: %s (awake %d ms)" % (what, "drawn" if draws else "not drawn", l[0]["awake"]))
            f.test(5, 0, 0); f.wait_idle(); return l[0]
        one("3.20 V, timer", 0, 3200, 0, TIMER)
        one("3.20 V, button held while starting (no measurement possible before its release)", 0, 3200, 0, BUTTON, 800)
        one("measurement always fails, button", 0, -1, 0, BUTTON)
        one("measurement always fails, timer", 0, -1, 0, TIMER)
        one("measurement fails twice, then 4.00 V, timer", 1, 4000, 2, TIMER)
        e = one("4.00 V, button held while the timer starts the frame", 1, 4000, 0, TIMER, 1200)
        check(e["awake"] - e["light"] > 1200, "it waited for the release before measuring")
        f.test(5, 3200, 0); i = f.info()
        for _ in range(140):
            if i["battery_low"]: break
            time.sleep(0.25); i = f.info()
        check(i["battery_low"] and i["battery_mv"] == 3200, "low battery reported")


def stuck():
    """something presses on the button for good: the frame sleeps all the same, and wakes up on time"""
    with Frame() as f:
        for k in ("bars", "check"): f.add(pattern(k), "stuck " + k)
        f.show(f.mine[0])
        # Only the program believes in this finger. For the sleeping chip the button is let go at once, and the cable is in: so the computer gets its seconds, but not again within two minutes
        for wake, what in (("release", "let go, and a computer is there: it gets its seconds"), ("timer", "not again so soon: the timer woke it")):
            f.wait_idle(); t = time.time(); i, l = f.run(BUTTON, 20, 3600000, takes=12)
            log(l[:3])
            e = next(x for x in l if x["why"] == "button")
            check(9000 < e["awake"] < 13000 and e["draws"] == 0, "gave up after %.1f s and slept, no picture drawn" % (e["awake"] / 1000))
            check(i["wake"] == wake and time.time() - t < 45, "%s, %.0f s after the start (%s)" % (what, time.time() - t, i["wake"]))


def crash():
    with Frame() as f:
        for k in range(1, 5):
            f.test(1); time.sleep(1.5); i = f.again()
            check(i["crashes"] == k and i["reset"] == "crash" and i["safe_mode"] == (k == 4), "crash %d -> safe mode %s" % (k, i["safe_mode"]))
        refuses(f, 8, 0x20, b"\0\0", "photo commands in safe mode")
        check(f.info()["update"] == "confirmed", "in safe mode it still says that its version is confirmed, so the page can repair it with an update")
        f.reboot(); time.sleep(1.5); i = f.again()
        check(not i["safe_mode"] and i["crashes"] == 0, "restart command leaves safe mode")
        f.wait_idle()
        f.test(3); time.sleep(16.5); i = f.again()
        check(i["reset"] == "watchdog" and i["crashes"] == 1, "a hang is ended by the watchdog")
        f.restart()
        refuses(f, 1, 0x60, b"\1", "any other kind of restart")
        log(f.ppflash("info").splitlines()[0])
        check(f.info()["reset"] == "usb", "into the loader and back by USB signals only, as the page does")


def sleep():
    """real deep sleep with a computer attached, until the timer"""
    with Frame() as f:
        a, b = f.add(pattern("bars"), "s1"), f.add(pattern("check"), "s2")
        f.show(a); i = f.wait_idle(); n = i["panel"]["count"]
        f.set_time()
        t = time.time(); f.test(2, 45); f.p.close()
        while ttycheck.find() and time.time() - t < 5: time.sleep(0.02)
        check(not ttycheck.find(), "asleep: USB device gone after %.1f s" % (time.time() - t))
        while not ttycheck.find() and time.time() - t < 60: time.sleep(0.02)
        up = time.time() - t
        check(44 < up < 48, "stays asleep although a computer is connected, until the timer (45 s) wakes it after %.1f s" % up)
        i = f.again(); i = f.wait_idle()
        log(i["sleep"])
        check(i["wake"] == "timer" and i["shown"] == b and i["panel"]["count"] == n + 1, "timer changes the picture")
        off = f.set_time()
        log("clock after sleep off by", off, "s")
        check(abs(off) <= 1, "clock kept through deep sleep")


def gate():
    """a version that cannot find out whether it is on trial changes nothing, whoever asks for it (S5)"""
    with Frame() as f:
        a, b = f.add(pattern("bars"), "gate 1"), f.add(pattern("check"), "gate 2"); f.show(a); f.wait_idle()
        f.settings(interval=7200, daily_at=481, shuffle=0, battery_mark=0, name="Gate"); old = {k: f.info()[k] for k in SETTINGS}; want, n = f.list(), f.info()["records"]
        f.test(18, 0, 0, 8000); time.sleep(1.5); i = f.again()
        check(i["update"] == "unknown" and i["settings_ok"], "for 8 s the frame cannot find out whether its version is on trial")
        for typ, payload, what in ((0x52, b"RESET-SETTINGS", "resetting the settings"), (0x50, b"interval=3600", "another setting"), (0x51, struct.pack("<IhIh", int(time.time()), 60, 0, 60), "another time zone"),
                                   (0x10, struct.pack("<IIIIBBB", 30000, 0, 0, 0, 0, 0, 0), "an upload"), (0x30, struct.pack("<I", b), "deleting a photo"), (0x31, struct.pack("<II", b, a), "a new order"),
                                   (0x32, b"ERASE-ALL-PHOTOS", "deleting everything"), (0x40, struct.pack("<BI", 1, 0), "the next photo")): refuses(f, 7, typ, payload, what)
        i = f.info(); check(i["update"] == "unknown" and i["records"] == n and i["shown"] == a, "all of that before it knew, and nothing was written or drawn")
        t = time.time()
        while f.info()["update"] != "confirmed" and time.time() - t < 15: time.sleep(0.2)
        same = lambda: f.info()["update"] == "confirmed" and f.list() == want and {k: f.info()[k] for k in SETTINGS} == old
        check(same(), "confirmed when the records could be read: photos and settings as before"); f.restart(); check(same(), "and after a restart")


def miss():
    """a photo that cannot be read for a moment: the round waits for it, at the computer and on battery, and no other one is drawn in its place (A3, S4, Q2)"""
    with Frame() as f:
        check(not f.before, "frame is empty")
        f.settings(shuffle=0, interval=3600); a, b, c = (f.add(pattern(k), "miss " + k) for k in ("bars", "check", "bars")); drawn = []
        def until(n, most):
            """drawn: everything that is on the screen meanwhile"""
            t = time.time(); i = f.info(); drawn.clear()
            while i["shown"] != n and time.time() - t < most:
                time.sleep(0.3); i = f.info()
                if i["shown"] and (not drawn or drawn[-1] != i["shown"]): drawn.append(i["shown"])
            return i["shown"] == n and f.wait_idle()["shown"] == n
        def two():
            for n in (a, b): f.step(1); check(until(n, 60), "photo %d of 3" % (1 + (n == b)))
        two(); f.test(23, 2, 2); f.step(1); check(until(c, 60) and c in drawn and NOTICE not in drawn and f.info()["round"] == [3, 3], "two bad reads of the third one: it is drawn all the same")
        two(); f.test(23, 2, 4); f.step(1)                                       # it tries four times in a row
        check(until(c, 120) and a not in drawn and f.info()["round"] == [3, 3], "four bad reads, and somebody has asked for it: a page says so, then it is drawn by itself: %s" % ["page" if n == NOTICE else "abc"[(a, b, c).index(n)] for n in drawn])
        two(); f.test(23, 2, 4); i, l = f.run(TIMER, 5, takes=4)
        check(l[0]["why"] == "timer" and l[0]["draws"] == 0, "the same on battery, by the timer: nothing drawn, asleep after %.1f s" % (l[0]["awake"] / 1000))
        check(until(c, 120) and a not in drawn and f.info()["round"] == [3, 3], "drawn in the next waking period, before any other photo came again")


def arming():
    """timer or button cannot be switched on for the wake-up: one restart, then the frame sleeps with the one that works (S3)"""
    with Frame() as f:
        for k in ("bars", "check"): f.add(pattern(k), "arming " + k)
        f.wait_idle()
        # each sleep tries twice; what is asleep without its timer is brought back by one that only the bench program has
        for what, timer, button in (("the timer, once", 2, 0), ("the timer, for good", 60, 0), ("the button, once", 0, 2), ("the button, for good", 0, 60)):
            h = f.series(TIMER, 8, 1, 30, before=(21, timer, button)); f.test(21, 0, 0)
            check([x.end for x in h] == ["cut off", "asleep"] and sum(x.draws for x in h) == 1 and h[1].reset == "crash" and h[1].ms < 1500, "cannot be switched on: %s: one restart, then asleep: %s" % (what, told(h)))
            i = f.restart(); check(i["crashes"] == 0 and not i["safe_mode"], "back to normal"); f.wait_idle()


def gone():
    """the computer goes in the middle of something. What can be done now is done, once; every pause that was meant for a computer is over, and what is left waits for the timer (Q8)"""
    with Frame() as f:
        a, b = (f.add(pattern(k), "gone " + k) for k in ("bars", "check")); f.settings(interval=14400, shuffle=0); f.show(a); f.wait_idle(); f.set_time()
        x = f.goes(1000); check(x.end == "asleep" and x.draws == 0 and x.ms < 4500 and 14000 < x.wants <= 14400, "nothing to do: " + told([x])); f.wait_idle()
        n = next(x for x in (a, b) if x != f.info()["shown"]); f.show(n); time.sleep(1); check(f.info()["busy"], "a picture is being drawn"); x = f.goes(2000); i = f.info()
        check(x.end == "asleep" and x.draws == 0 and 5000 < x.ms < 35000 and i["shown"] == n, "it goes now: the drawing is finished first: " + told([x])); f.wait_idle()
        # drawings fail: at a computer the next tries come after 5 s, then 30 s. (After the third failure in a row nothing is drawn by itself for six hours: see hangs)
        n = next(x for x in (a, b) if x != f.info()["shown"]); f.test(16, 1, 2); t = time.time(); tries = f.info()["panel"]["count"]; f.show(n)
        while f.info()["panel"]["count"] == tries and time.time() - t < 60: time.sleep(0.2)
        time.sleep(1); i = f.info(); check(not i["busy"] and i["pending"] == n and not i["panel"]["ok"], "the panel has reported an error, the next try is still to come")
        x = f.goes(1000, takes=20); check(x.end == "asleep" and x.draws <= 1 and x.ms < 40000 and x.wants in range(840, 3601), "one more try at most, then the timer: " + told([x]))
        i = f.wait_idle(700); check(i["shown"] and i["panel"]["ok"], "drawn in the next waking period, when the panel works again")


def limit():
    """a waking period that does not end: the watchdog that runs on its own clock ends it. Here after 30 s, see twelve (P-A)"""
    with Frame() as f:
        for k in ("bars", "check"): f.add(pattern(k), "limit " + k)
        f.wait_idle(); f.test(29, 30000, 0)
        for how, what in ((1, "the program goes on and on"), (2, "the program stands still, and the other watchdogs with it")):
            h = f.series(TIMER, 6, 1, 45, before=(30, how, 1)); i = f.info()
            check(h[0].end == "cut off" and 27000 < h[0].ms < 33500 and h[1].reset == "last" and h[1].end == "asleep" and h[1].ms < 1500 and h[1].draws == 0, "%s: %s" % (what, told(h)))
            check(i["crashes"] == 0 and not i["safe_mode"], "then everything is in order"); f.set_time(); f.wait_idle()


# ---- long ones ----

def hangs():
    """a panel that hangs at every drawing: after the third one nothing is drawn by itself for six hours, then once a day, until a drawing succeeds (S3)"""
    with Frame() as f:
        a, b = f.add(pattern("bars"), "hang 1"), f.add(pattern("check"), "hang 2"); f.show(a); f.wait_idle(); f.settings(interval=3600)
        h = f.series(TIMER, 5, 6, 3 * 85 + 6 * 6, before=(20, 99))
        check([x.draws for x in h] == [1, 0, 1, 0, 1, 0, 0] and all(x.ms < 80000 for x in h), "three drawings that the watch had to end, never two in one waking period, then none for the next hours")
        i = f.info(); check(i["stuck"] == 3 and not i["busy"] and i["pending"] == 0, "it says that the panel has not answered three times, and nothing is waiting to be drawn")
        time.sleep(20); i = f.info(); check(not i["busy"] and not i["safe_mode"] and i["store"] == "ok", "with a computer it does not try by itself either, and answers everything")
        f.test(20, 0); f.show(b); i = f.wait_idle(); check(i["shown"] == b and i["stuck"] == 0, "a command draws once; that works again, and the count is over")


def endless():
    """somebody presses the button again and again: after ten minutes the frame sleeps all the same (A2)"""
    with Frame() as f:
        for k in ("bars", "check", "bars"): f.add(pattern(k), "endless " + k)
        x, = f.series(BUTTON, 5, 0, 690, before=(26, 1700, 300, 3600))
        check(x.end == "asleep" and x.draws > 9 and 590000 < x.ms < 700000, "asleep after %.0f s, %d refreshes meanwhile" % (x.ms / 1000, x.draws))


def twelve():
    """as limit, but with the twelve minutes that it is in the release (P-A)"""
    with Frame() as f:
        f.add(pattern("bars"), "twelve"); h = f.series(TIMER, 6, 1, 740, before=(30, 1, 1))
        check(h[0].end == "cut off" and 670000 < h[0].ms < 770000 and h[1].reset == "last" and h[1].end == "asleep" and h[1].ms < 1500, "ended after %.0f s, then asleep" % (h[0].ms / 1000))


def resort():
    """neither timer nor button can be switched on for the wake-up: one restart, then deep sleep all the same, with the watchdog as the alarm clock. Here every 5 s instead of every minute.
    What was planned comes, and holding the button is the way out"""
    with Frame() as f:
        for k in ("bars", "check", "bars"): f.add(pattern(k), "resort " + k)
        f.show(f.mine[0]); f.wait_idle(); f.settings(shuffle=0)
        def dark(comeback, more, takes, finger=0):
            f.test(21, 99, 99); f.test(29, 0, 5000); f.test(31, finger, 7000 if finger else 0); h = f.series(TIMER, comeback, more, takes); f.test(21, 0, 0); f.test(29, 0, 0)
            check(h[0].end == "cut off" and h[0].draws == 1 and h[1].reset == "crash" and h[1].draws == 0 and h[2].reset == "last", "one restart, and a light sleep that the watchdog ends: " + told(h[:2]))
            return h[2:]
        h = dark(13, 7, 80); quiet = [x for x in h if not x.draws]
        check(all(x.reset == "last" and x.end == "asleep, but not in order" for x in h) and len(quiet) > 3 and all(x.ms < 200 for x in quiet), "from then on deep sleep, the watchdog wakes it, and it sleeps again within moments: " + told(quiet))
        check(len(quiet) < len(h) and h[0].draws == 0, "every 13 s a picture change is planned: it comes with the next look at the clock, %d of them" % (len(h) - len(quiet)))
        i = f.restart(); check(i["crashes"] == 0 and not i["safe_mode"], "back to normal"); f.wait_idle()
        h = dark(40, 5, 80, finger=5); held = [x for x in h if x.why == "button"]
        check(len(held) == 1 and held[0].draws == 1 and held[0].ms > 7000, "a finger that holds the button is noticed when the watchdog wakes it next: the next picture: " + told(h))
        f.restart(); f.wait_idle(); h = f.series(TIMER, 13, 1, 60, before=(21, 99, 0)); f.test(21, 0, 0)
        check(h[1].end == "asleep", "with the timer alone broken the button is enough: " + told(h))


def notice():
    """a photo that can never be read again: the round stays open for it, by the timer, by the button, for days. A page says so, once. Deleting it, or a new order, is the end of that (Q2)"""
    with Frame() as f:
        check(not f.before, "frame is empty")
        f.settings(shuffle=0, interval=3600); a, b, c = (f.add(pattern(k), "notice " + k) for k in ("bars", "check", "bars")); f.show(a); f.wait_idle(); f.step(1); f.wait_idle()
        f.test(32, 900); h = f.series(TIMER, 6, 5, 6 * 9 + 25, before=(23, 2, FOR_GOOD)); i = f.wait_idle()      # each sleep counts as 15 minutes more
        check([x.draws for x in h] == [0, 0, 1, 0, 0, 0] and all(x.end == "asleep" and x.ms < 3000 for x in h if not x.draws), "six times in a row by the timer: nothing, nothing, the page, nothing: " + told(h))
        check(i["shown"] == NOTICE and i["blocked"] == c and i["unreadable"] == 1 and i["round"] == [2, 3], "the frame says which photo it is; the round is still open")
        n = i["panel"]["count"]; h = f.series(BUTTON, 6, 0, 8); f.step(1); time.sleep(5); i = f.wait_idle()
        check(h[0].draws == 0 and i["shown"] == NOTICE and i["blocked"] == c, "asked for by the button and by the page: no other photo instead, and the page is there already")
        f.test(32, 0); f.set_time(); f.test(23, 0, 0); f.step(1); time.sleep(1); i = f.wait_idle(); check(i["shown"] == c and i["round"] == [3, 3] and not i["blocked"], "it can be read again: now it is drawn")
        f.step(1); time.sleep(1); f.wait_idle(); f.test(23, 1, FOR_GOOD); f.step(1); time.sleep(1); i = f.wait_idle(); check(i["shown"] == c and i["round"] == [2, 3] and i["blocked"] == b, "photo 2 cannot be read, but photo 3 is still to come: that one first, and photo 2 keeps the round open")
        f.step(1); time.sleep(5); i = f.wait_idle(); check(i["shown"] == NOTICE and i["blocked"] == b, "asked for the next one: the page, not photo 1 again")
        refuses(f, 6, 0x30, struct.pack("<I", b), "deleted, but its place cannot be read either, so the frame cannot say that it is blank: that is"); f.mine.remove(b); t = time.time()
        while not f.info()["busy"] and time.time() - t < 10: time.sleep(0.2)
        check(f.info()["busy"], "a drawing begins at once (%.1f s), without the pause that was for the photo" % (time.time() - t))
        i = f.wait_idle(120); check(b not in [x["id"] for x in f.list()] and i["shown"] == a and not i["blocked"] and i["round"] == [1, 2], "it is off the list all the same: the round is over, the next one begins")
        f.test(23, 0, 0); f.restart(); t = time.time()
        while f.info()["erasing"] and time.time() - t < 60: time.sleep(1)
        check(not f.info()["erasing"], "its place is erased as soon as that works again")


def damaged():
    """real damage in the flash chip, wrong bits and blank sectors: in the lists of photos, a header, a picture, the settings (S2, S4, S5, S8, Q1, Q5)"""
    with Frame() as f:
        check(not f.before, "frame is empty")
        f.settings(shuffle=0, interval=3600, name="Damaged"); d = [pattern(k) for k in ("bars", "check", "bars", "check")]
        ids = [f.add(x, "damaged %d" % k, tx=k + 1, added=1000 + k) for k, x in enumerate(d)]; f.wait_idle(); want = f.list()
        again = lambda k: struct.unpack("<II", f.request(0x12, struct.pack("<HII", k + 1, zlib.crc32(d[k]), 1000 + k)))[0]       # an upload whose answer got lost, asked for once more
        for which, what in ((1, "a wrong bit in the first copy"), (2, "a wrong bit in the second copy"), (6, "the first copy blank"), (7, "the second copy blank")):
            f.test(24, which, 0); time.sleep(1.5); i = f.again()
            check(i["store"] == "ok" and not i["lost"] and f.list() == want and all(f.read(n) == x for n, x in zip(ids, d)), "list of photos, %s: all photos there" % what); f.wait_idle()

        f.test(24, 5, 1); f.restart(); f.wait_idle(); l = f.list()
        check([x["id"] for x in l] == ids and l[1]["title"] == "" and l[0] == want[0] and f.info()["damaged"] == 1, "a wrong bit in the header of photo 2: it stays in the list, without its title")
        check(again(3) == ids[3] and again(1) == ids[1], "photos sent a moment ago are still found and not stored twice, the damaged one too")
        more = [f.add(os.urandom(30000), "one more", tx=70 + k, added=5) for k in range(8)]; check(len(f.list()) == 12, "new photos can be sent")
        for typ, ask in ((0x12, b""), (0x10, struct.pack("<IIIIBBB", 30000, zlib.crc32(d[1]), 0, 1001, 0, 0, 0))):       # END; BEGIN, which has the number of the upload at its end
            refuses(f, 10, typ, ask + struct.pack("<H", 2) + (b"" if ask else struct.pack("<II", zlib.crc32(d[1]), 1001)), "eight uploads later, is photo 2 there? Neither yes nor no: %s" % ("sending it again" if ask else "the question"))
        for x in more + [ids[1]]: f.delete(x); f.mine.remove(x)
        i = f.info(); check([x["id"] for x in f.list()] == [ids[0], ids[2], ids[3]] and not i["damaged"], "it can be deleted like any other")

        f.show(ids[0]); f.wait_idle(); f.step(1); f.wait_idle(); f.test(24, 4, 2); f.step(1); time.sleep(3); i = f.wait_idle(120)
        check(zlib.crc32(f.read(ids[3])) != zlib.crc32(d[3]) and i["shown"] == NOTICE and i["blocked"] == ids[3] and i["round"] == [2, 3], "a wrong bit in the picture of the last photo of the round: it is not drawn, no other one instead, and a page says so")
        f.delete(ids[3]); f.mine.remove(ids[3]); i = f.wait_idle(120); check(i["shown"] == ids[0] and not i["blocked"] and i["round"] == [1, 2], "deleted: the next round begins")

        old = {k: f.info()[k] for k in SETTINGS}; same = lambda i: i["settings_ok"] and {k: i[k] for k in SETTINGS} == old
        for copy in range(3):
            for bits in (1, 2, 17, 0):
                f.wait_idle(); f.test(25, copy, bits); time.sleep(1.5); i = f.again()
                if not same(i): check(False, "place %d, %d wrong bits in each entry (0: blank): %s" % (copy + 1, bits, i))
        check(True, "one of the three places of the settings damaged, by 1, 2 or 17 wrong bits in each of its entries, or blank: they are the same as before"); f.restart(); check(same(f.info()), "after another restart, too")
        # Not as in 1.4: a frame that has kept its power remembers what it has told last, so two damaged places alone do not make it forget its settings any more, only all three (DESIGN.md, sections 3 and 10)
        for how, bits in (("wrong bits in", 3), ("nothing in", 0)):
            f.wait_idle(); f.test(25, 0, bits, 1); f.test(25, 1, bits); time.sleep(1.5); check(same(f.again()), "%s two of them, and the frame has kept its power: it still knows its settings" % how)
            f.settings(name="Changed"); i = f.info(); f.settings(**old); check(i["settings_ok"] and i["name"] == "Changed" and same(f.info()), "and takes others, and then the first ones again")
            f.wait_idle(); f.test(25, 0, bits, 1); f.test(25, 1, bits, 1); f.test(25, 2, bits); time.sleep(1.5); i = f.again()
            check(not i["settings_ok"] and not any(k in i for k in SETTINGS) and i["settings_places"] == 0 and i["store"] == "ok", "%s all three: the frame says that it does not know its settings" % how)
            refuses(f, 7, 0x50, b"interval=7200", "changing settings that nobody knows"); time.sleep(8); check(not f.info()["settings_ok"], "they are not replaced by the usual ones, nor by anything that is left in the places")
            f.reset_settings(); i = f.info(); check(i["settings_ok"] and i["name"] == "" and i["photos"] == 2, "\"Reset the settings\" makes new ones, the photos stay"); f.settings(**old)

        # last: both copies of the newest list, with wrong bits, and then blank, right after something has been deleted
        for what, which in (("wrong bits in", 3), ("nothing in", 8)):
            here = [x["id"] for x in f.list()]; gone = f.add(os.urandom(30000), "deleted"); f.wait_idle(); f.delete(gone); f.mine.remove(gone); f.wait_idle()
            f.test(24, which, 0); time.sleep(1.5); i = f.again()
            check(i["store"] == "error" and i["lost"], "%s both copies of the list: the frame says that it is lost, and does not go back to an older one, with the photo in it that was deleted" % what)
            refuses(f, 10, 0x20, b"\0\0", "the list"); refuses(f, 10, 0x10, struct.pack("<IIIIBBB", 30000, 0, 0, 0, 0, 0, 0), "a new photo")
            f.restart(); check(f.info()["lost"], "the same after a restart")
            f.clear(); f.mine.clear(); i = f.info(); check(i["store"] == "ok" and not i["lost"] and i["photos"] == 0 and i["erasing"], "\"Delete all\" begins a new list; %d places left to erase" % i["erasing"])
            n = f.add(d[0], "after it"); check(n not in here + more + ids and f.read(n) == d[0], "photos can be sent again, and no number is used twice"); f.wait_idle()


def shortwakes():
    """twelve photos deleted, and from then on the frame is awake only for moments: the erasing gets to the end all the same (S7)"""
    with Frame() as f:
        check(not f.before, "frame is empty")
        f.clear(); t = time.time()                                                # what the original software has left there goes first
        while f.info()["erasing"] and time.time() - t < 300: time.sleep(1)
        check(not f.info()["erasing"], "the whole photo area is blank, after %.0f s" % (time.time() - t))
        marks = [os.urandom(64) for _ in range(12)]
        for k, m in enumerate(marks): d = bytearray(os.urandom(30000)); d[20000:20064] = m; f.add(bytes(d), "short %d" % k)
        f.wait_idle(); f.test(22, 700); f.clear(); f.mine.clear(); i = f.wait_idle()
        check(i["photos"] == 0 and i["erasing"] == 12, "deleted; for this test the computer's presence does not help: %d places left to erase" % i["erasing"])
        h = f.series(TIMER, 5, 5, 6 * 8); i = f.info()
        check(i["erasing"] == 0 and all(x.ms < 3000 for x in h), "all erased in %d waking periods of %s ms" % (len(h), "/".join(str(x.ms) for x in h)))
        f.test(22, 0); f.restart(); f.wait_idle()
        with tempfile.TemporaryDirectory(prefix="picpak-", dir="/dev/shm" if os.access("/dev/shm", os.W_OK) else None) as private:
            f.ppflash("read", "0x350000", "0xcb0000", os.path.join(private, "area"))
            with open(os.path.join(private, "area"), "rb") as x: d = x.read()
        check(not any(m in d for m in marks), "none of the twelve pictures is left in the 12.7 MB of the photo area")


def rounds():
    """no photo is shown again before every photo has been shown once (amendment 3): USB, button and timer, in order and shuffled, with
    skipping, adding, deleting, restarts, and a reset in the middle of a refresh"""
    with Frame() as f:
        check(not f.before, "frame is empty")
        bench, seen, last, story, full = "bench" in f.info(), set(), None, [], 0
        name = {}
        def new(k):
            n = f.add(pattern("bars" if k % 2 else "check"), "photo " + "ABCDEFGH"[k]); name[n] = "ABCDEFGH"[k]; return n
        def look(i, how):
            """a picture change has been completed: allowed now?"""
            nonlocal last, full
            n = i["shown"]; here = {x["id"] for x in f.list()}
            if here <= seen: seen.clear(); full += 1; story.append("|")
            story.append("%s(%s)" % (name[n], how))
            if n in seen or (n == last and len(here) > 1): check(False, "%s shown again too early: %s" % (name[n], " ".join(story)))
            seen.add(n); last = n
            if i["round"] != [len(seen & here), len(here)]: check(False, "the frame counts %s, the test %d of %d: %s" % (i["round"], len(seen & here), len(here), " ".join(story)))
        def watch(how):
            """until nothing is left to draw; every single picture change is looked at"""
            t = time.time(); i = f.info()
            while i["busy"] or i["pending"] or i["shown"] != last:
                if i["shown"] != last and i["shown"] in name: look(i, how)
                if time.time() - t > 100: check(False, "still busy: %s" % i)
                time.sleep(0.2); i = f.info()
        def usb(): f.step(1); watch("usb")
        def skip(): f.step(1); time.sleep(1); f.step(1); f.step(1); watch("usb, then two quick ones")
        def finger():
            if not bench: return usb()
            f.test(9, 300); time.sleep(1.5); watch("button")
        def timer():
            """two automatic changes: one as on battery, and one by the timer that brings the frame back"""
            if not bench: return usb()
            i, l = f.run(TIMER, 5, takes=22); check(l[0]["draws"] == 1 and i["busy"], "one picture change as on battery, the next one is being drawn"); look(i, "battery"); watch("timer")
        def cut():
            """hard reset 6 s after the refresh has begun; the photo comes back by itself"""
            f.step(1); time.sleep(6); i = f.info(); n = i["pending"]; check(i["busy"] and n in name, "reset while photo %s is being drawn" % name.get(n))
            f.usb_reset(); watch("again after the reset")
            check(last == n, "after the start it is drawn again, no other one instead")
        def restart(): f.restart(); usb()
        f.settings(shuffle=0, interval=3600)              # whatever the owner has chosen: first in order, then mixed. A new order begins a new round, in both cases
        for k in range(4): new(k)
        time.sleep(0.5); i = f.info()
        if i["shown"] in name or i["pending"]: watch("first")
        for how in (usb, timer, finger, restart): how()
        if {x["id"] for x in f.list()} <= seen: usb()                       # somebody has to be left in this round
        gone = next(n for n in name if n not in seen); f.delete(gone); f.mine.remove(gone); n = new(4); story.append("-%s+%s" % (name[gone], name[n])); watch("replaced")
        while not {x["id"] for x in f.list()} <= seen: finger()
        check(n in seen and gone not in seen, "photo added in the middle of a round is shown in this round, the deleted one never")
        order = [x["id"] for x in f.list()][::-1]; f.reorder(order); seen.clear(); story.append("| new order")
        if order[0] == last: seen.add(last)                                       # it is on the screen already: that was its turn
        f.settings(shuffle=1, interval=3600); story.append("mixed:")
        for how in (skip, cut, timer, finger, restart): how()
        order = [x["id"] for x in f.list()]; order = order[2:] + order[:2]; f.reorder(order); seen.clear(); story.append("| new order while mixed")
        if order[0] == last: seen.add(last)
        for n in order[len(seen):]:
            usb()
            if last != n: check(False, "%s should have come: %s" % (name[n], " ".join(story)))
        check(seen == set(order), "a new order while mixed: the round began anew, in that order")
        for k in range(len(order)): usb()
        check(full >= 2, "%d pictures over %d turns of the round, none twice in a round: %s" % (sum("(" in s for s in story), full, " ".join(story)))
        i = f.info(); log("changes of the list of photos so far (each writes two of its sectors in turn):", i["records"])



def erased():
    """the bytes of a deleted photo are really gone from the flash chip; reads the whole photo area twice"""
    with Frame() as f:
        mark, title = os.urandom(64), "Secret-%08x" % random.getrandbits(32)
        d = bytearray(os.urandom(30000))
        for o in range(0, 30000 - 64, 1000): d[o:o + 64] = mark
        other = f.add(os.urandom(30000), "stays")
        n = f.add(bytes(d), title); f.wait_idle()
        def area():
            # photos of the family may be in there: a folder for this user only, in memory where possible, removed whatever happens
            with tempfile.TemporaryDirectory(prefix="picpak-", dir="/dev/shm" if os.access("/dev/shm", os.W_OK) else None) as private:
                f.ppflash("read", "0x350000", "0xcb0000", os.path.join(private, "area"))
                with open(os.path.join(private, "area"), "rb") as x: return x.read()
        b = area()
        check(b.count(mark) == 30 and b.count(title.encode()) == 1, "before: the picture is in the flash 30 times by its mark, its title once")
        f.delete(n); f.mine.remove(n)
        t = time.time()
        while f.info()["erasing"] and time.time() - t < 300: time.sleep(0.5)
        i = f.wait_idle(); check(i["erasing"] == 0, "nothing left to erase")
        b = area()
        check(mark not in b and mark[:16] not in b and title.encode() not in b, "after: neither picture nor title anywhere in the 12.7 MB of the photo area")
        check(bytes(d[1064:1500]) not in b, "nor its other bytes")
        check(other in [x["id"] for x in f.list()], "the photo next to it is still there")


def full():
    """fill the frame completely; only on an empty frame, about four minutes"""
    with Frame() as f:
        i = f.info(); n = i["slots"]
        check(i["photos"] == 0, "frame is empty, so this test may fill and clear it")
        g = [bytearray(pattern(k)) for k in ("bars", "check")]; t = time.time(); crc = {}
        for k in range(n):
            d = g[k % 2]; struct.pack_into("<I", d, 0, k); crc[f.upload(bytes(d), "Photo %d with a rather long title, as families like them" % k)] = zlib.crc32(d)
        log("%d photos in %.0f s" % (n, time.time() - t))
        refuses(f, 4, 0x10, struct.pack("<IIIIBBB", 30000, 0, 0, 0, 0, 0, 0), "one more photo")
        l = f.list(); check([x["id"] for x in l] == list(crc) and all(x["crc"] == crc[x["id"]] for x in l), "all %d listed in order" % n)
        check(all(zlib.crc32(f.read(x)) == crc[x] for x in crc), "all %d read back" % n)
        ids = list(crc)[::-1]; f.reorder(ids); check([x["id"] for x in f.list()] == ids, "all reordered")
        if i.get("bench"):
            i, l = f.run(TIMER, 5, takes=22); cpu = l[0]["awake"] - l[0]["light"] + l[0]["boot"]
            check(l[0]["draws"] == 1 and cpu < 2500, "a full frame changes its picture on battery with %.2f s of processor time" % (cpu / 1000))
        else: f.restart()
        check(f.info()["photos"] == n, "nothing lost"); f.wait_idle()
        t = time.time(); f.clear(); check(f.info()["photos"] == 0, "deleted from the list in %.1f s" % (time.time() - t))
        while f.info()["erasing"]: time.sleep(1)
        check(True, "all erased after %.0f s" % (time.time() - t))


def keep():
    """photos and settings survive an update through the photo page (needs Playwright, see docs/DEVELOPER.md). It offers one only if the frame has another build: the bench program"""
    with Frame() as f:
        old = f.info()
        d = {f.add(x, "keep %d" % k): x for k, x in enumerate([os.urandom(30000) for _ in range(5)])}
        new = dict(interval=14400, daily_at=615, shuffle=1, battery_mark=0, name="Keep me")
        f.settings(**new); order = [x["id"] for x in f.list()][::-1]; f.reorder(order); f.wait_idle(); f.p.close()
        r = subprocess.run(["node", os.path.join(ROOT, "web/test/browser/device.mjs"), "update"], capture_output=True, text=True)
        print(r.stdout, end=""); check(r.returncode == 0, "update through the photo page")
        i = f.again()
        check(i["partition"] != old["partition"], "build %s in %s before, now build %s in %s" % (old["build"], old["partition"], i["build"], i["partition"]))
        check([x["id"] for x in f.list()] == order and all(f.read(k) == x for k, x in d.items()), "all photos and their order are unchanged, byte for byte")
        check({k: i[k] for k in SETTINGS} == new, "all five settings kept")


def page():
    """photos and settings through the real page (needs Playwright); whatever it leaves behind after a failure is removed here"""
    with Frame() as f:
        f.p.close()
        r = subprocess.run(["node", os.path.join(ROOT, "web/test/browser/device.mjs"), "photos"], capture_output=True, text=True)
        print(r.stdout, end=""); f.again(); old = {x["id"] for x in f.before}; f.mine += [x["id"] for x in f.list() if x["id"] not in old]
        check(r.returncode == 0, "photos through the page")


def two_photos(p):
    """for a frame that changes its picture: (INFO, photos that had to be sent for it, because there were not two)"""
    i = p.wait_idle(120); check(i["mac"] == ttycheck.ALLOWED_MAC and i["store"] == "ok" and i["settings_ok"] and i["update"] == "confirmed", "the test unit; photo memory and settings in order, version confirmed")
    mine = [p.upload(pattern(k), "test") for k in ("bars", "check")] if len(p.list()) < 2 else []
    return p.wait_idle(120), mine

def theirs(p):
    """what a change of the picture must leave as it is: photos, order, every byte, settings, and that nothing of the settings has been written"""
    l, i = p.list(), p.info(); return l, [p.read(x["id"]) for x in l], {k: i[k] for k in SETTINGS + ("settings_gen", "zone", "crashes")}


def rotation():
    """one change of the picture, as a frame does it every day, and nothing else is different afterwards. If the frame has planned one for the next ten minutes: that one, and nothing here writes anything.
    Otherwise the next photo is asked for, as with its button. On the simulated board, where waiting costs nothing, first the one and then the other"""
    simulated = ttycheck.ALLOWED_MAC == ttycheck.MADE_UP; p = pp_session.connect(); mine = []
    try:
        i, mine = two_photos(p)
        for planned in (True, False) if simulated else (0 <= i["next_change_s"] <= 600,):
            before, was, i, t = p.list(), theirs(p), p.wait_idle(120), time.time()
            log("%d of %d photos of this round have been shown%s" % (*i["round"], "; the frame itself will change the picture in %d s" % i["next_change_s"] if planned else ""))
            due = time.time() + i["next_change_s"]
            if not planned: p.step(1)
            while time.time() - t < (i["next_change_s"] if planned else 0) + 90:
                j = p.info()
                if j["panel"]["count"] > i["panel"]["count"] and not j["busy"]: break
                if j["busy"] and planned and due: check(abs(time.time() - due) < 5, "it has begun by itself, when it was due"); due = None
                time.sleep(0.5)
            here = [x["id"] for x in before]; n = j["shown"]
            check(j["panel"]["count"] == i["panel"]["count"] + 1 and j["panel"]["ok"] and not j["pending"], "one refresh, in order, after %.1f s of drawing" % (j["panel"]["total_ms"] / 1000))
            check(n in here and n != i["shown"], "another photo is on the screen")
            check(j["round"] == ([i["round"][0] + 1, len(here)] if i["round"][0] < len(here) else [1, len(here)]), "it is photo %d of %d of its round%s" % (*j["round"], ": all had been shown, and a new round has begun" if i["round"][0] == len(here) else ""))
            if i["interval"]: check(0 <= j["next_change_s"] <= i["interval"], "the next change comes in %d s" % j["next_change_s"])
            check(theirs(p) == was, "all %d photos are there, in their order, every byte; settings and time zone as before, and nothing of them was written" % len(before))
            log("changes of the list of photos: %d (each writes two of its sectors in turn)" % (j["records"] - i["records"]))
    finally:
        try: [p.delete(n) for n in mine]
        finally: p.close()


def person(what):
    """only somebody at the frame can do this. The simulated board has a person of its own (tests/simboard.py)"""
    log("NOW SOMEBODY AT THE FRAME:", what)

def unplugged():
    """one sleep and one waking up without the cable. While a computer is there the frame does not sleep, so a person has to pull the cable out. Nothing is written but what the change of the picture writes"""
    p, mine, limit = pp_session.connect(), [], float(os.environ.get("WAIT") or 300)
    try:
        i, mine = two_photos(p); was, wakes, shown, up, t = theirs(p), i["sleep"]["wakes"], i["shown"], i["uptime_s"], time.time()
        person("pull out the cable. Wait half a minute, then press the button once, short: the picture changes, which takes about 20 seconds. Two minutes later plug the cable in again and press the button once more.")
        while True:
            time.sleep(2)
            try: i = p.info()
            except (OSError, TimeoutError): p.close(); p = pp_session.connect(3600); t = time.time(); continue          # the cable is out. Whoever has done that has an hour
            n = i["sleep"]["wakes"] - wakes
            if n < 0 or not n and i["uptime_s"] < up: check(False, "no restart in between (the last one: %s)" % i["reset"])
            if n > 1: break
            if time.time() - t > limit: raise NotRun(("the frame has slept, but nobody has pressed its button while the cable was out" if n else "nobody has pulled out the cable, or it was in again before the frame slept") + ". Once more: tests/frame_back.sh unplugged")
        i = p.wait_idle(120); h = [dict(zip(("why", "boot", "awake", "light", "draws"), x)) for x in i["sleep"]["log"]]          # newest first; the one that runs now is not in it yet
        check(len(h) >= n and h[n - 1]["awake"] >= up * 1000, "the start that had the computer has ended in sleep"); h = h[:n - 1]
        for x in h: log("without the cable: started by the %(why)s, awake for %(awake)d ms, %(light)d ms of it in light sleep, %(draws)d drawn" % x)
        check(any(x["why"] == "button" and x["draws"] == 1 for x in h) and (len(h) > 1 or i["shown"] != shown), "the button has woken it up, and another photo is on the screen")
        check(all(x["awake"] < 25000 and x["draws"] <= 1 for x in h), "asleep again within 25 s, each time")
        check(theirs(p) == was, "all %d photos are there, in their order, every byte; settings and time zone as before, and nothing of them was written" % len(was[0]))
    finally:
        try:
            if mine: p.close(); p = pp_session.connect(); p.wait_idle(120); [p.delete(n) for n in mine]
        finally: p.close()


def tick(p):
    """computer time minus frame time, to a few milliseconds: watch the frame's seconds change"""
    last = p.info()["time"]
    while True:
        i = p.info()["time"]
        if i != last: return time.time() - i
        last = i

def drift():
    """how well does the clock keep time in deep sleep? Two sleeps of five minutes, the first one with the frame warm from work.

    The chip measures its slow oscillator once after every wake-up. That one measurement scatters by 0.05 % (standard deviation
    of 30 wake-ups), and after a long time awake the frame first cools down. The first sleep may therefore be off by more; one was, by 0.7 s."""
    with Frame() as f:
        check(f.info()["photos"] == 0, "no photos on the frame, so nothing is drawn")
        f.set_time(); a = tick(f); time.sleep(20); b = tick(f)
        log("awake: %+.1f s per day" % ((a - b) / 20 * 86400))
        f.restart(); f.wait_idle(); t = time.time()
        while time.time() - t < 240: f.info()
        log("four minutes of work: the frame is warm")
        for warm in (True, False):
            f.set_time(); b = tick(f); w = f.info()["sleep"]["wakes"]; t = time.time(); f.test(2, 300); f.p.close()
            time.sleep(290)
            while not ttycheck.find() and time.time() - t < 320: time.sleep(0.02)
            up = time.time() - t; f.again(60); c = tick(f); z = f.info()["sleep"]
            e = b - c; log("asleep, %s: %+.0f ms in 300 s; woke up after %.1f s" % ("cooling down" if warm else "cold", e * 1000, up), z)
            if warm: check(abs(e) < 1.5, "clock error while cooling down below 1.5 s")
            else: check(abs(e) / 300 < 0.0015, "clock error when cold below 0.15 %% (%+.0f s per day)" % (e / 300 * 86400))
            check(298.5 < up < 302, "woke up in time")
            # the first sleep after a restart cannot know the oscillator yet: the timer fires early and the frame sleeps on
            if warm: check(z["wakes"] - w == 2, "timer fired early after a restart, slept on until the planned time")


ANY, BENCH = (storage, schedule, panel, offscreen, loader), (failures, doubts, gate, miss, arming, gone, limit, wake, cable, lowbatt, stuck, crash, sleep)
LONG = (rounds, erased, full, keep, page, rotation, unplugged, drift, hangs, endless, damaged, shortwakes, notice, resort, twelve)
SHORT = ("page", "rotation", "unplugged")                # for a real frame. That everything else is refused is tested in tests/test_device.py
def main():
    parts, todo = {g.__name__: g for g in (release,) + ANY + BENCH + LONG}, sys.argv[1:]
    if any(x not in parts for x in todo): sys.exit(__doc__)
    if ttycheck.ALLOWED_MAC != ttycheck.MADE_UP:         # before the port is opened
        todo = todo or list(SHORT); odd = [x for x in todo if x not in SHORT]
        if odd: ttycheck.only_simulated("device.py " + " ".join(odd))
    bench = stamp().get("bench")
    todo = todo or [g.__name__ for g in (ANY + BENCH if bench else (release,) + ANY)]
    failed, left = [], {}
    for part in todo:
        log("==", part)
        try: parts[part]()
        except Failed as e: failed.append("%s: %s" % (part, e))
        except NotRun as e: left[part] = "%s: %s" % (part, e)
        except Exception as e: failed.append("%s: %s %s" % (part, type(e).__name__, e))
    if left: print("NOT RUN:", *left.values(), sep="\n  ")
    if failed: print("FAILED:", *failed, sep="\n  "); sys.exit(1)
    if len(left) < len(todo): print("DEVICE TESTS PASSED: " + " ".join(x for x in todo if x not in left))
    if left: sys.exit(2)

if __name__ == "__main__":
    main()
