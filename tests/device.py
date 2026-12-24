#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Tests on the real test unit (only the one named in tools/ttycheck.py; its USB serial number is checked on the open port and
its address again in every answer to INFO).

  device.py [PART ...]       without a part: all that fit the program on the frame, except the long ones

  any program     release storage schedule panel offscreen
  bench program   failures doubts gate miss arming wake cable lowbatt stuck crash sleep      (tools/ppflash.mjs update --app fw/build-bench/picpak_family.bin)
  long            rounds (6 min)   erased (5 min, reads the flash)   keep, page (1 min each, need Playwright)   drift (15 min)   full (4 min)
  long, bench     hangs (7 min)   endless (11 min)   damaged (2 min)   shortwakes (4 min, reads the flash)

miss, rounds, full, damaged and shortwakes need a frame without photos: tests/owner.py takes the owner's away before and puts them back afterwards.

Every part puts back what it changed, also when it fails: its own photos are deleted; order, settings and the time zone with its clock
changes are restored; then all of it, and every byte of the photos that were there, is compared with the state before.
PICPAK_ALSO=FILE: another program that may be on the frame, for example of an earlier version. "Delete everything" is tested only on a frame without photos."""
import hashlib, json, os, random, struct, subprocess, sys, tempfile, time, zlib
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import picpak, pp_session, ttycheck

T0 = time.time()
TOKEN = b"PICPAK-TEST"
WELCOME = 4294967293
SETTINGS = ("interval", "daily_at", "shuffle", "battery_mark", "name")
RESET, BUTTON, TIMER = 0, 1, 2                           # kinds of simulated starts


class Failed(Exception):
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


class Frame:
    """One part of the tests: remembers photos, order and settings and puts them back at the end."""
    def __enter__(self):
        self.p = pp_session.connect()
        self.again(); i = self.p.wait_idle()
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

    def series(self, kind, comeback, more, takes, waits=False):
        """1 + more starts as on battery, whatever causes them (timer, crash), takes = seconds for all of them: [(reason, ms awake, refreshes begun, slept in order)];
        waits: a photo that cannot be read is waiting, so only the end of a drawing is waited for"""
        while waits and self.p.info()["busy"]: time.sleep(0.25)
        if not waits: self.p.wait_idle()
        self.p.test(27)
        self.p.test(10, kind, comeback, 0, more); self.p.close(); time.sleep(takes); t = time.time()
        while True:
            self.again(60); h = self.p.test(27)
            if len(h) > more or time.time() - t > 300: break
            self.p.close(); time.sleep(5)           # still in the middle of it: a look at INFO does not disturb a simulated period
        check(len(h) == more + 1, "%d waking periods as on battery: %s" % (more + 1, h))
        return [(("reset", "button", "timer", "release")[a], b, c, bool(d)) for a, b, c, d in h]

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
                        for off in ((5, 0, 0), (14, 0), (16, 1, 0), (17, 0, 0), (19, 0), (20, 0), (21, 0, 0), (22, 0), (23, 0, 0), (26, 0, 0, 0), (28, 0)): self.p.test(*off)
                    time.sleep(k * 5); self.p.wait_idle(); break
                except (OSError, TimeoutError): time.sleep(15)
            if self.p.info()["safe_mode"]: self.p.reboot(); time.sleep(1.5); self.again()
            self.p.wait_idle()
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
        for what in range(1, 29):
            try: f.request(0x7E, TOKEN + bytes([what]) + struct.pack("<I", 1)); check(False, "test command %d accepted" % what)
            except picpak.FrameError as e:
                if e.status != 2: check(False, "test command %d: %s" % (what, e))
        check(f.info()["uptime_s"] >= i["uptime_s"], "all 28 test commands with the right token: unknown command, and the frame runs on")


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
        f.p.s.dtr = False; f.p.s.rts = True; time.sleep(0.1); f.p.s.rts = False
        time.sleep(1.5); i = f.again()
        check(i["reset"] == "usb" and i["uptime_s"] < 5, "hard reset at that moment")
        i = f.wait_idle(); check(i["shown"] == b and i["panel"]["count"] == 1 and i["panel"]["ok"] and not i["replacing"], "after the start the frame replaces it by itself (one refresh since the reset)")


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
        for k in range(8): f.reorder([x["id"] for x in f.list()][::-1])      # every sector takes a whole list again: right after a cut, one failure more would put its pair out of use for good
        f.test(17, 1, 0); refuses(f, 6, 0x31, struct.pack("<%dI" % len(ids), *ids[::-1] if [x["id"] for x in f.list()] == ids else ids), "a new order that could not be written")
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
        check(not i["settings_ok"], "settings cannot be read for 9 s after the start: the frame says so")
        refuses(f, 6, 0x50, b"interval=7200", "changing settings nobody could read")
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
        f.show(f.mine[0]); f.wait_idle()
        t = time.time(); i, l = f.run(BUTTON, 20, 3600000, takes=12)
        log(l[:3])
        e = next(x for x in l if x["why"] == "button")
        check(9000 < e["awake"] < 13000 and e["draws"] == 0, "gave up after %.1f s and slept, no picture drawn" % (e["awake"] / 1000))
        check(i["wake"] == "timer" and time.time() - t < 45, "the timer still woke it, %.0f s after the start" % (time.time() - t))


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
    """the last photo of a round cannot be read for a moment: the round waits for it, at the computer and on battery (A3, S4)"""
    with Frame() as f:
        check(not f.before, "frame is empty")
        f.settings(shuffle=0, interval=3600); a, b, c = (f.add(pattern(k), "miss " + k) for k in ("bars", "check", "bars"))
        def until(n, most):
            t = time.time(); i = f.info()
            while i["shown"] != n and time.time() - t < most: time.sleep(0.3); i = f.info()
            return f.wait_idle()["shown"] == n
        for n in (a, b): f.step(1); check(until(n, 60), "photo %d of 3" % (1 + (n == b)))
        f.test(23, 2, 2); f.step(1); check(until(c, 60) and f.info()["round"] == [3, 3], "two bad reads of the third one, the reviewer's case: it is drawn all the same")
        for n in (a, b): f.step(1); check(until(n, 60), "next round")
        f.test(23, 2, 4); f.step(1); time.sleep(2); i = f.info()                  # it tries four times in a row
        check(i["shown"] == b and i["pending"] == c and i["round"] == [2, 3], "four bad reads: nothing else is drawn in its place, and it is still to come")
        check(until(c, 120) and f.info()["round"] == [3, 3], "it is drawn by itself when it can be read")
        for n in (a, b): f.step(1); check(until(n, 60), "next round")
        f.test(23, 2, 4); i, l = f.run(TIMER, 5, takes=4)
        check(l[0]["why"] == "timer" and l[0]["draws"] == 0, "the same on battery: nothing drawn, asleep after %.1f s" % (l[0]["awake"] / 1000))
        check(until(c, 120) and f.info()["round"] == [3, 3], "drawn in the next waking period, before any other photo came again")


def arming():
    """timer or button cannot be switched on for the wake-up: one restart, then the frame sleeps with the one that works (S3)"""
    with Frame() as f:
        for k in ("bars", "check"): f.add(pattern(k), "arming " + k)
        f.wait_idle()
        # each sleep tries twice; what is asleep without its timer is brought back by one that only the bench program has
        for what, timer, button, crashes in (("the timer, once", 2, 0, 1), ("the timer, for good", 60, 0, 1), ("the button, once", 0, 2, 1), ("the button, for good", 0, 60, 1), ("both, for good", 60, 60, 4)):
            f.test(21, timer, button); h = f.series(TIMER, 8, crashes, takes=30); f.test(21, 0, 0)
            check([x[3] for x in h] == [False] * crashes + [True] and sum(x[2] for x in h) == 1 and h[-1][1] < (1500 if crashes == 1 else 12000),
                  "cannot be switched on: %s: %d restart%s, then asleep%s: %s" % (what, crashes, "s" * (crashes > 1), " in safe mode" * (crashes > 1), h))
            i = f.restart(); check(i["crashes"] == 0 and not i["safe_mode"], "back to normal"); f.wait_idle()


# ---- long ones ----

def hangs():
    """a panel that hangs at every drawing: after the third one nothing is drawn by itself any more, until a drawing succeeds (S3)"""
    with Frame() as f:
        a, b = f.add(pattern("bars"), "hang 1"), f.add(pattern("check"), "hang 2"); f.show(a); f.wait_idle(); f.settings(interval=3600)
        f.test(20, 99); h = f.series(TIMER, 5, 6, takes=3 * 85 + 6 * 6)
        log(h); check([x[2] for x in h] == [1, 0, 1, 0, 1, 0, 0] and all(x[1] < 80000 for x in h), "three drawings that the watch had to end, never two in one waking period, then none any more")
        i = f.info(); check(i["stuck"] == 3 and not i["busy"] and i["pending"] == 0, "it says that the panel has not answered three times, and nothing is waiting to be drawn")
        time.sleep(20); i = f.info(); check(not i["busy"] and not i["safe_mode"] and i["store"] == "ok", "with a computer it does not try by itself either, and answers everything")
        f.test(20, 0); f.show(b); i = f.wait_idle(); check(i["shown"] == b and i["stuck"] == 0, "a command draws once; that works again, and the count is over")


def endless():
    """somebody presses the button again and again: after ten minutes the frame sleeps all the same (A2)"""
    with Frame() as f:
        for k in ("bars", "check", "bars"): f.add(pattern(k), "endless " + k)
        f.wait_idle(); f.test(26, 1700, 300, 3600); h = f.series(BUTTON, 5, 0, takes=690)
        check(h[0][3] and h[0][2] > 9 and 590000 < h[0][1] < 680000, "asleep after %.0f s, %d refreshes meanwhile" % (h[0][1] / 1000, h[0][2]))


def damaged():
    """real wrong bits in the flash chip: in one copy of the list of photos, in a header, in a picture, in the settings, and last in both copies of the list (S2, S4, S5, S8)"""
    with Frame() as f:
        check(not f.before, "frame is empty")
        f.settings(shuffle=0, interval=3600, name="Damaged"); d = [pattern(k) for k in ("bars", "check", "bars", "check")]
        ids = [f.add(x, "damaged %d" % k, tx=k + 1, added=1000 + k) for k, x in enumerate(d)]; f.wait_idle(); want = f.list()
        again = lambda k: struct.unpack("<II", f.request(0x12, struct.pack("<HII", k + 1, zlib.crc32(d[k]), 1000 + k)))[0]       # an upload whose answer got lost, asked for once more
        for which in (1, 2):
            f.test(24, which, 0); time.sleep(1.5); i = f.again()
            check(i["store"] == "ok" and not i["lost"] and f.list() == want and all(f.read(n) == x for n, x in zip(ids, d)), "a wrong bit in copy %d of the list: all photos there" % which); f.wait_idle()

        f.test(24, 5, 1); f.restart(); f.wait_idle(); l = f.list()
        check([x["id"] for x in l] == ids and l[1]["title"] == "" and l[0] == want[0] and f.info()["damaged"] == 1, "a wrong bit in the header of photo 2: it stays in the list, without its title")
        check(again(3) == ids[3] and again(1) == ids[1], "photos sent a moment ago are still found and not stored twice, the damaged one too")
        more = [f.add(os.urandom(30000), "one more", tx=70 + k, added=5) for k in range(8)]; check(len(f.list()) == 12, "new photos can be sent")
        for typ, ask in ((0x12, b""), (0x10, struct.pack("<IIIIBBB", 30000, zlib.crc32(d[1]), 0, 1001, 0, 0, 0))):       # END; BEGIN, which has the number of the upload at its end
            refuses(f, 10, typ, ask + struct.pack("<H", 2) + (b"" if ask else struct.pack("<II", zlib.crc32(d[1]), 1001)), "eight uploads later, is photo 2 there? Neither yes nor no: %s" % ("sending it again" if ask else "the question"))
        for x in more + [ids[1]]: f.delete(x); f.mine.remove(x)
        i = f.info(); check([x["id"] for x in f.list()] == [ids[0], ids[2], ids[3]] and not i["damaged"], "it can be deleted like any other")

        t = time.time(); f.show(ids[0]); f.wait_idle(); f.step(1); f.wait_idle(); f.test(24, 4, 2); f.step(1); time.sleep(3); i = f.info()
        check(zlib.crc32(f.read(ids[3])) != zlib.crc32(d[3]) and i["shown"] == ids[2] and i["round"] == [2, 3], "a wrong bit in the picture of the last photo of the round: it is not drawn, and no other one instead")
        h = f.series(TIMER, 5, 4, takes=5 * 8 + 40, waits=True); i = f.wait_idle()
        check([x[2] for x in h].count(1) >= 1 and i["unreadable"] == 1 and i["shown"] in (ids[0], ids[2]) and len(f.list()) == 3, "after three attempts it is set aside, the round goes on without it, and it stays in the list: %s" % h)

        was = {k: f.info()[k] for k in SETTINGS}; same = lambda i: i["settings_ok"] and {k: i[k] for k in SETTINGS} == was
        f.test(25, 1); time.sleep(1.5); check(same(f.again()), "a wrong bit in the settings: all of them are still right"); f.wait_idle(); f.restart(); check(same(f.info()), "after another restart, too"); f.wait_idle()
        f.test(25, 2); time.sleep(1.5); i = f.again(); check(not i["settings_ok"] and i["store"] == "ok", "two wrong bits: the frame says that it cannot read them")
        refuses(f, 6, 0x50, b"interval=7200", "changing settings that nobody can read"); time.sleep(6); check(not f.info()["settings_ok"], "they are not replaced by the usual ones by themselves")
        f.reset_settings(); i = f.info(); check(i["settings_ok"] and i["name"] == "" and i["photos"] == 3, "\"Reset the settings\" makes new ones, the photos stay")

        f.wait_idle(); f.test(24, 3, 0); time.sleep(1.5); i = f.again()
        check(i["store"] == "error" and i["lost"], "wrong bits in both copies of the list: the frame says that the list is lost, and does not go back to an older one")
        refuses(f, 10, 0x20, b"\0\0", "the list"); refuses(f, 10, 0x10, struct.pack("<IIIIBBB", 30000, 0, 0, 0, 0, 0, 0), "a new photo")
        f.restart(); check(f.info()["lost"], "the same after a restart")
        f.clear(); f.mine.clear(); i = f.info(); check(i["store"] == "ok" and not i["lost"] and i["photos"] == 0 and i["erasing"], "\"Delete all\" begins a new list; %d places left to erase" % i["erasing"])
        n = f.add(d[0], "after it"); check(n > max(more) and f.read(n) == d[0], "photos can be sent again, and no number is used twice"); f.wait_idle()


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
        h = f.series(TIMER, 5, 5, takes=6 * 8); i = f.info()
        check(i["erasing"] == 0 and all(x[1] < 3000 for x in h), "all erased in %d waking periods of %s ms" % (len(h), "/".join(str(x[1]) for x in h)))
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
            f.p.s.dtr = False; f.p.s.rts = True; time.sleep(0.1); f.p.s.rts = False; time.sleep(1.5); f.again(); watch("again after the reset")
            check(last == n, "after the start it is drawn again, no other one instead")
        def restart(): f.restart(); usb()
        f.settings(shuffle=0, interval=3600)              # whatever the owner has chosen: first in order, where a new order begins a new round, then mixed, where it does not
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
        while not {x["id"] for x in f.list()} <= seen: usb()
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
    """photos and settings survive an update through the page (needs Playwright, see docs/DEVELOPER.md)"""
    with Frame() as f:
        old = f.info()
        d = {f.add(x, "keep %d" % k): x for k, x in enumerate([os.urandom(30000) for _ in range(5)])}
        new = dict(interval=14400, daily_at=615, shuffle=1, battery_mark=0, name="Keep me")
        f.settings(**new); order = [x["id"] for x in f.list()][::-1]; f.reorder(order); f.wait_idle(); f.p.close()
        r = subprocess.run(["node", os.path.join(ROOT, "web/test/browser/device.mjs"), "update"], capture_output=True, text=True)
        print(r.stdout, end=""); check(r.returncode == 0, "update through the page")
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


def tick(p):
    """computer time minus frame time, to a few milliseconds: watch the frame's seconds change"""
    last = p.info()["time"]
    while True:
        i = p.info()["time"]
        if i != last: return time.time() - i
        last = i

def drift():
    """how well does the clock keep time in deep sleep? Two sleeps of five minutes, the first one with the frame warm from work.

    The chip measures its slow oscillator once after every wake-up. That one measurement scatters by 0.05 % (standard deviation,
    docs/evidence/fix1/device-drift-oscillator.txt), and after a long time awake the frame first cools down. The first sleep may
    therefore be off by more; one was, by 0.7 s (device-drift-first-try-failed.txt)."""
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


ANY, BENCH, LONG = (storage, schedule, panel, offscreen), (failures, doubts, gate, miss, arming, wake, cable, lowbatt, stuck, crash, sleep), (rounds, erased, full, keep, page, drift, hangs, endless, damaged, shortwakes)
def main():
    parts = {g.__name__: g for g in (release,) + ANY + BENCH + LONG}
    if any(x not in parts for x in sys.argv[1:]): sys.exit(__doc__)
    bench = stamp().get("bench")
    todo = sys.argv[1:] or [g.__name__ for g in (ANY + BENCH if bench else (release,) + ANY)]
    failed = []
    for part in todo:
        log("==", part)
        try: parts[part]()
        except Failed as e: failed.append("%s: %s" % (part, e))
        except Exception as e: failed.append("%s: %s %s" % (part, type(e).__name__, e))
    if failed: print("FAILED:", *failed, sep="\n  "); sys.exit(1)
    print("DEVICE TESTS PASSED: " + " ".join(todo))

if __name__ == "__main__":
    main()
