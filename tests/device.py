#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""End-to-end tests against the real test unit (identified by MAC; no other unit is touched).

  device.py storage | schedule | panel | sleep | wake | drift | full | keep | battery | crash [...]      each part takes about a minute, drift eleven, full four

Photos already on the frame are kept: the tests delete only what they uploaded. "clear" is tested only on an empty frame."""
import os, struct, sys, time, zlib
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import picpak, pp_session, ttycheck

T0 = time.time()
def log(*a): print("%6.1f" % (time.time() - T0), *a, flush=True)
def check(ok, what):
    log("ok  " if ok else "FAIL", what)
    if not ok:
        sys.exit(1)
def refuses(p, status, typ, payload, what):
    try:
        p.request(typ, payload)
    except picpak.FrameError as e:
        return check(e.status == status, "%s refused (%s)" % (what, e))
    check(False, what + " was accepted")

def pattern(kind):
    """packed frames, bottom row first"""
    rows = []
    for y in range(300):
        if kind == "bars":       # black, white, yellow, red from left to right; top 40 rows white with a black left half
            r = bytes([0x00] * 25 + [0x55] * 25 + [0xAA] * 25 + [0xFF] * 25) if y >= 40 else bytes([0x00] * 50 + [0x55] * 50)
        else:                    # checkerboard of the four colours, 50 px squares
            r = b"".join(bytes([0x55 * ((x // 50 + y // 50) % 4)]) * 1 for x in range(0, 400, 4))
        rows.append(r)
    return b"".join(reversed(rows))


def storage():
    p = pp_session.connect()
    before = p.list()
    check(p.info()["mac"] == ttycheck.ALLOWED_MAC, "MAC is the test unit")
    if not before:
        a = p.upload(os.urandom(30000), "x")
        refuses(p, 1, 0x32, b"yes", "clear without the token")
        p.clear()
        check(p.list() == [], "clear empties the frame")
    frames, ids = {}, []
    t = time.time()
    for i in range(12):
        f = os.urandom(30000)
        ids.append(p.upload(f, "Föto %d" % i, taken=1000 + i, orientation=i % 4))
        frames[ids[-1]] = f
    log("12 uploads in %.1f s" % (time.time() - t))
    check(all(p.read(i) == frames[i] for i in ids), "all read back byte for byte")
    l = {x["id"]: x for x in p.list()}
    check(all(l[i]["title"] == "Föto %d" % k and l[i]["orientation"] == k % 4 and l[i]["taken"] == 1000 + k
              and l[i]["crc"] == zlib.crc32(frames[i]) for k, i in enumerate(ids)), "list: title, date, orientation, CRC")
    old = [x["id"] for x in before]
    want = old + ids[::-1]
    p.reorder(want)
    check([x["id"] for x in p.list()] == want, "reorder")
    f = os.urandom(30000)
    hdr = lambda size, crc, o=0, t=b"": struct.pack("<IIIIBBB", size, crc, 0, 0, o, 0, len(t)) + t
    refuses(p, 1, 0x10, hdr(29999, 0), "wrong size")
    refuses(p, 1, 0x10, hdr(30000, 0, 9), "bad orientation")
    refuses(p, 1, 0x10, hdr(30000, 0)[:-1] + b"\x20", "title length beyond the packet")
    p.request(0x10, hdr(30000, zlib.crc32(f) ^ 1))
    refuses(p, 1, 0x11, struct.pack("<I", 4096) + f[:100], "gap in the upload")
    refuses(p, 7, 0x12, b"", "commit of a half upload")
    for o in range(0, 30000, 4096):
        p.request(0x11, struct.pack("<I", o) + f[o:o + 4096])
    refuses(p, 1, 0x11, struct.pack("<I", 29999) + b"ab", "write past the end")
    refuses(p, 5, 0x12, b"", "upload with a wrong CRC")
    refuses(p, 3, 0x21, struct.pack("<IIH", 0xFFFFFF, 0, 10), "read of a missing photo")
    refuses(p, 1, 0x21, struct.pack("<IIH", ids[0], 29999, 2), "read past the end")
    refuses(p, 2, 0x55, b"", "unknown command")
    refuses(p, 2, 0x7E, b"nope", "test command without the token")
    p.s.write(b"\xa5\x5a\x01\x01garbage" + os.urandom(500)); time.sleep(1.2)
    check(p.info()["photos"] == len(want), "still answers after garbage")
    s0 = p.info()
    s = p.settings(interval=3600, shuffle=1, name='Oma "Anna"')
    check((s["interval"], s["shuffle"], s["name"]) == (3600, 1, "Oma Anna"), "settings stored")
    p.reboot(); p.close(); time.sleep(1.5)
    p = pp_session.connect()
    s = p.info()
    check((s["interval"], s["shuffle"], s["name"], s["reset"]) == (3600, 1, "Oma Anna", "software"), "settings survive a restart")
    check([x["id"] for x in p.list()] == want and p.read(ids[3]) == frames[ids[3]], "photos and order survive a restart")
    p.settings(interval=s0["interval"], shuffle=s0["shuffle"], name=s0["name"])
    p.wait_idle()
    p.show(old[0]) if old else None
    for i in ids: p.delete(i)
    check([x["id"] for x in p.list()] == old, "delete; earlier photos untouched")
    log("info", {k: p.info()[k] for k in ("heap", "bad_frames", "crashes")})


def panel():
    p = pp_session.connect()
    p.wait_idle()
    a = p.upload(pattern("bars"), "test bars")
    b = p.upload(pattern("check"), "test check")
    try:
        p.show(a)
        time.sleep(1)
        check(p.info()["busy"], "refresh running, USB still answers")
        t = time.time()
        c = p.upload(os.urandom(30000), "during refresh")
        check(p.info()["busy"] and time.time() - t < 3, "upload during a refresh (%.2f s)" % (time.time() - t))
        p.delete(c)
        refuses(p, 7, 0x60, b"\x00", "restart during a refresh")
        i = p.wait_idle()
        log(i["panel"])
        check(i["shown"] == a and i["panel"]["ok"] and 8000 < i["panel"]["refresh_ms"] < 35000, "bars shown")
        n = i["panel"]["count"]
        p.show(a); time.sleep(0.5)
        check(p.info()["panel"]["count"] == n and not p.info()["busy"], "same photo is not drawn again")
        p.step(1); i = p.wait_idle()
        check(i["shown"] == b and i["panel"]["ok"], "next")
    finally:
        p.delete(a); p.delete(b)
    log("left on screen by delete:", p.wait_idle()["shown"])


CHOICES = (0, 3600, 7200, 14400, 21600, 86400)          # off, 1, 2, 4, 6 hours, daily

def schedule():
    """rotation settings: exactly the agreed choices, kept over a restart; the plan is not moved by choosing a photo"""
    p = pp_session.connect(); p.wait_idle()
    old = p.info()
    for v in ("7", "300", "1800", "10800", "43200", "172800", "-3600", "3600x", ""):
        refuses(p, 1, 0x50, ("interval=" + v).encode(), "interval %r" % v)
    for v in ("1440", "-1", "8:00"):
        refuses(p, 1, 0x50, ("daily_at=" + v).encode(), "daily_at %r" % v)
    for v in CHOICES:
        s = p.settings(interval=v)
        ok = s["interval"] == v and (s["next_change_s"] == -1 if v == 0 else v == 86400 or v - 3 <= s["next_change_s"] <= v)
        p.reboot(); p.close(); time.sleep(1.2)
        p = pp_session.connect(); i = p.info()
        check(ok and i["interval"] == v and i["reset"] == "software", "interval %d stored and kept over a restart" % v)
    refuses(p, 1, 0x51, struct.pack("<IhIh", 1000, 0, 0, 0), "time in 1970")
    refuses(p, 1, 0x51, struct.pack("<IhIh", 1800000000, 2000, 0, 0), "impossible time zone")
    base = 1800000000 // 86400 * 86400                   # some midnight UTC; the frame is told it is 07:58:20 local
    p.settings(interval=86400, daily_at=480)
    p.set_time(base + 6 * 3600 + 3500, 60)
    n = p.info()["next_change_s"]
    check(97 <= n <= 100, "daily at 08:00, told it is 07:58:20: next change in %d s" % n)
    n = p.settings(daily_at=477)["next_change_s"]
    check(86310 <= n <= 86321, "daily at 07:57: tomorrow (%d s)" % n)
    p.set_time(base + 6 * 3600 + 3500, 60, base + 6 * 3600 + 3600, 120)
    n = p.info()["next_change_s"]
    check(82710 <= n <= 82721, "daylight saving change in between is taken into account (%d s)" % n)
    log("clock was off by", p.set_time(), "s (set to the real time again)")
    p.settings(interval=3600)
    a = p.upload(pattern("bars"), "plan")
    n0, t0 = p.info()["next_change_s"], time.time()
    p.show(a); time.sleep(1); i = p.wait_idle()
    check(abs(n0 - i["next_change_s"] - (time.time() - t0)) < 2.5, "choosing a photo does not move the plan (%d -> %d)" % (n0, i["next_change_s"]))
    p.delete(a); p.wait_idle()
    p.settings(interval=old["interval"], daily_at=old["daily_at"])


def sleep():
    """deep sleep without any activity until the timer; needs no button because the timer always runs in these tests"""
    p = pp_session.connect(); p.wait_idle()
    a, b = p.upload(pattern("bars"), "s1"), p.upload(pattern("check"), "s2")
    p.show(a); i = p.wait_idle(); n = i["panel"]["count"]
    p.set_time()
    t = time.time(); p.test(2, 45); p.close()
    while ttycheck.find() and time.time() - t < 5: time.sleep(0.02)
    check(not ttycheck.find(), "asleep: USB device gone after %.1f s" % (time.time() - t))
    while not ttycheck.find() and time.time() - t < 60: time.sleep(0.02)
    up = time.time() - t
    check(44 < up < 48, "stays asleep although a computer is connected, until the timer (45 s) wakes it after %.1f s" % up)
    p = pp_session.connect(); i = p.wait_idle()
    log(i["sleep"])
    check(i["wake"] == "timer" and i["shown"] == b and i["panel"]["count"] == n + 1, "timer changes the picture")
    check(i["sleep"]["lines"] == 0, "computer recognised on the data lines")
    check(i["sleep"]["lines_driven"] & 2, "D+ reads high when the chip pulls it up, so the check can tell the difference")
    off = p.set_time()
    log("clock after sleep off by", off, "s")
    check(abs(off) <= 1, "clock kept through deep sleep")
    p.delete(a); p.delete(b); p.wait_idle()


def full():
    """fill the frame completely; only on an empty frame, about four minutes"""
    p = pp_session.connect(); p.wait_idle(); i = p.info(); n = i["slots"]
    check(i["photos"] == 0, "frame is empty, so this test may fill and clear it")
    f = [bytearray(pattern(k)) for k in ("bars", "check")]; t = time.time(); crc = {}
    for k in range(n):
        g = f[k % 2]; struct.pack_into("<I", g, 0, k); crc[p.upload(bytes(g), "Photo %d with a rather long title, as families like them" % k)] = zlib.crc32(g)
    log("%d photos in %.0f s" % (n, time.time() - t))
    refuses(p, 4, 0x10, struct.pack("<IIIIBBB", 30000, 0, 0, 0, 0, 0, 0), "one more photo")
    l = p.list(); check([x["id"] for x in l] == list(crc) and all(x["crc"] == crc[x["id"]] for x in l), "all %d listed in order" % n)
    check(all(zlib.crc32(p.read(x)) == crc[x] for x in list(crc)[::37]), "samples read back")
    ids = list(crc)[::-1]; p.reorder(ids); check([x["id"] for x in p.list()] == ids, "all reordered")
    p.wait_idle(); p.settings(interval=3600); p.test(8, 30); p.test(2, 2); p.close(); time.sleep(27)
    p = pp_session.connect(60); z = p.info()["sleep"]
    check(z["awake_ms"] - z["light_ms"] < 2500, "a full frame changes its picture on battery with %.2f s of processor time" % ((z["awake_ms"] - z["light_ms"]) / 1000))
    check(p.info()["photos"] == n, "nothing lost over sleep"); p.wait_idle()
    p.settings(interval=86400); t = time.time(); p.clear(); check(p.info()["photos"] == 0, "cleared in %.1f s" % (time.time() - t)); p.wait_idle()


def keep():
    """photos and settings survive an update through the page (needs Playwright, see docs/DEVELOPER.md)"""
    import subprocess
    p = pp_session.connect(); p.wait_idle(); old = p.info(); before = p.list()
    f = {p.upload(d, "keep %d" % k): d for k, d in enumerate([os.urandom(30000) for _ in range(5)])}
    p.settings(interval=14400, name="Keep me", shuffle=1); order = [x["id"] for x in p.list()][::-1]; p.reorder(order); p.close()
    r = subprocess.run(["node", os.path.join(ROOT, "web/test/browser/device.mjs"), "update"], capture_output=True, text=True)
    print(r.stdout, end=""); check(r.returncode == 0, "update through the page")
    p = pp_session.connect(); i = p.info()
    check(i["partition"] != old["partition"], "now running from %s instead of %s" % (i["partition"], old["partition"]))
    check([x["id"] for x in p.list()] == order and all(p.read(k) == d for k, d in f.items()), "all photos and their order are unchanged, byte for byte")
    check((i["interval"], i["name"], i["shuffle"]) == (14400, "Keep me", 1), "settings kept")
    p.settings(interval=old["interval"], name=old["name"], shuffle=old["shuffle"]); p.wait_idle()
    for k in f: p.delete(k)
    check(len(p.list()) == len(before), "test photos removed"); p.wait_idle()


def tick(p):
    """computer time minus frame time, to a few milliseconds: watch the frame's seconds change"""
    last = p.info()["time"]
    while True:
        i = p.info()["time"]
        if i != last: return time.time() - i
        last = i

def drift():
    """how well does the clock keep time in deep sleep? twice five minutes, because a short sleep shows too little"""
    p = pp_session.connect(); p.wait_idle(); p.set_time(); a = tick(p); time.sleep(20); b = tick(p)
    log("awake: %+.1f s per day" % ((a - b) / 20 * 86400))
    n = p.info()["photos"]; check(n == 0, "no photos on the frame, so nothing is drawn")
    p.reboot(); p.close(); time.sleep(2); p = pp_session.connect(); p.wait_idle()
    for again in (False, True):
        p.set_time(); b = tick(p); w = p.info()["sleep"]["wakes"]; t = time.time(); p.test(2, 300); p.close()
        time.sleep(290)
        while not ttycheck.find() and time.time() - t < 320: time.sleep(0.02)
        up = time.time() - t; p = pp_session.connect(60); c = tick(p); z = p.info()["sleep"]
        e = (b - c) / 300; log("asleep: %+.0f ms in 300 s = %+.1f s per day; woke up after %.1f s" % ((b - c) * 1000, e * 86400, up), z)
        check(abs(e) < 0.0015, "clock error below 0.15 %"); check(299.5 < up < 302, "woke up in time")
        # the first sleep after a restart cannot know the oscillator yet: the timer fires early and the frame sleeps on
        if not again: check(z["wakes"] - w == 2, "timer fired early after a restart, slept on until the planned time")
    p.wait_idle()


def wake():
    """one complete timer wake-up as on battery: how long is the chip awake? (numbers for the battery estimate)"""
    p = pp_session.connect(); p.wait_idle()
    a, b = p.upload(pattern("bars"), "w1"), p.upload(pattern("check"), "w2")
    p.show(a); i = p.wait_idle(); n = i["panel"]["count"]
    p.test(8, 30)                                    # the next wake-up ignores the computer, the one after comes 30 s later
    p.test(2, 2); p.close(); t = time.time()         # sleep 2 s, change the picture, sleep, wake up again
    time.sleep(24)
    check(not ttycheck.find(), "asleep again after the picture change")
    while not ttycheck.find() and time.time() - t < 60: time.sleep(0.02)
    p = pp_session.connect(); i = p.info(); z = i["sleep"]
    log("second wake-up after %.1f s" % (time.time() - t), i["panel"], z)
    check(z["wakes"] >= 2 and 18000 < z["awake_ms"] < 20000, "awake for %.2f s per change, %.2f s of it in light sleep" % (z["awake_ms"] / 1000, z["light_ms"] / 1000))
    check(z["awake_ms"] - z["light_ms"] < 1500, "processor running for %.2f s per change, start %.2f s" % ((z["awake_ms"] - z["light_ms"]) / 1000, z["boot_ms"] / 1000))
    i = p.wait_idle(); check(i["panel"]["ok"] and i["panel"]["count"] == n + 2, "both pictures drawn")
    p.delete(a); p.delete(b); p.wait_idle()


def battery():
    p = pp_session.connect(); p.wait_idle()
    a, b = p.upload(pattern("bars"), "b1"), p.upload(pattern("check"), "b2")
    p.show(a); i = p.wait_idle(); n = i["panel"]["count"]
    p.test(5, 3200)
    check(p.info()["battery_low"], "low battery reported")
    p.test(5, 0)
    # As on battery: refresh with light sleep, then deep sleep at once. The timer brings the unit back.
    p.settings(interval=3600)
    p.test(7, 60); p.test(4); p.close(); t = time.time()
    time.sleep(24)
    check(not ttycheck.find(), "asleep after the refresh")
    while not ttycheck.find() and time.time() - t < 80: time.sleep(0.02)
    log("back after %.1f s" % (time.time() - t))
    p = pp_session.connect(); i = p.info()
    z = i["sleep"]
    log(i["panel"], z)
    check(i["wake"] == "timer" and i["reset"] == "sleep", "one refresh, then deep sleep until the timer")
    i = p.wait_idle()
    check(i["panel"]["ok"] and i["panel"]["count"] == n + 2, "both refreshes finished")
    p.delete(a); p.delete(b); p.wait_idle()


def crash():
    p = pp_session.connect(); p.wait_idle()
    for k in range(1, 5):
        p.test(1); p.close(); time.sleep(1.5)
        p = pp_session.connect(); i = p.info()
        check(i["crashes"] == k and i["reset"] == "crash" and i["safe_mode"] == (k == 4), "crash %d -> safe mode %s" % (k, i["safe_mode"]))
    refuses(p, 8, 0x20, b"\0\0", "photo commands in safe mode")
    p.reboot(); p.close(); time.sleep(1.5)
    p = pp_session.connect(); i = p.info()
    check(not i["safe_mode"] and i["crashes"] == 0, "restart command leaves safe mode")
    p.test(3); p.close(); time.sleep(16.5)
    p = pp_session.connect(); i = p.info()
    check(i["reset"] == "watchdog" and i["crashes"] == 1, "a hang is ended by the watchdog")
    p.reboot(); p.close(); time.sleep(1.5)
    p = pp_session.connect()
    refuses(p, 1, 0x60, b"\1", "any other kind of restart")
    # What the installer does: straight from the running firmware into the ROM loader and back, by USB reset signals only.
    p.close()
    import subprocess
    r = subprocess.run([os.path.expanduser("~/.local/share/espenv/bin/esptool"), "--chip", "esp32c3", "-p", ttycheck.find(), "--no-stub",
                        "--after", "hard-reset", "read-mac"], capture_output=True, text=True)
    check(ttycheck.ALLOWED_MAC.lower() in r.stdout.lower(), "USB reset into the ROM loader (used by the updater)")
    time.sleep(2)
    p = pp_session.connect()
    check(p.info()["reset"] == "usb", "and back")


if __name__ == "__main__":
    for part in sys.argv[1:] or ["storage", "schedule", "panel", "sleep", "wake", "battery", "crash"]:
        log("==", part)
        {"storage": storage, "schedule": schedule, "panel": panel, "sleep": sleep, "wake": wake, "drift": drift, "full": full, "keep": keep, "battery": battery, "crash": crash}[part]()
    print("DEVICE TESTS PASSED")
