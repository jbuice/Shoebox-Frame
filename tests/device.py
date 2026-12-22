#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""End-to-end tests against the real test unit (identified by MAC; no other unit is touched).

  device.py storage | panel | sleep | crash [...]      each part takes about a minute or less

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
    refuses(p, 1, 0x50, b"interval=7", "silly interval")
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


def sleep():
    p = pp_session.connect()
    p.wait_idle()
    a, b = p.upload(pattern("bars"), "s1"), p.upload(pattern("check"), "s2")
    p.show(a); p.wait_idle()
    p.test(2, 86400); p.close()                      # deep sleep; next change far away
    t = time.time()
    while ttycheck.find() and time.time() - t < 5: time.sleep(0.02)
    check(not ttycheck.find(), "asleep: USB device gone after %.1f s" % (time.time() - t))
    while not ttycheck.find() and time.time() - t < 30: time.sleep(0.02)
    up = time.time() - t
    p = pp_session.connect(); i = p.info()
    log(i["sleep"], "next change", i["next_change_s"])
    check(i["wake"] == "usb" and up < 12, "computer noticed without a button press after %.1f s" % up)
    check(i["shown"] == a and 86000 < i["next_change_s"] < 86400, "picture and timer kept over sleep")
    n = i["panel"]["count"]
    p.test(2, 3); p.close(); time.sleep(3)
    p = pp_session.connect(); i = p.wait_idle()
    check(i["wake"] == "timer" and i["shown"] == b and i["panel"]["count"] == n + 1, "timer changes the picture")
    p.delete(a); p.delete(b); p.wait_idle()


def battery():
    p = pp_session.connect(); p.wait_idle()
    a, b = p.upload(pattern("bars"), "b1"), p.upload(pattern("check"), "b2")
    p.show(a); i = p.wait_idle(); n = i["panel"]["count"]
    p.test(5, 3200)
    check(p.info()["battery_low"], "low battery reported")
    p.test(5, 0)
    p.test(4); p.close(); t = time.time()             # as on battery: refresh with light sleep, then deep sleep, then USB found
    time.sleep(24)
    p = pp_session.connect(45); i = p.info()
    log("%.0f s" % (time.time() - t), i["panel"], i["sleep"])
    check(i["shown"] == b and i["panel"]["ok"] and i["panel"]["count"] == n + 1, "battery-mode refresh finished")
    check(i["wake"] == "usb" and i["reset"] == "sleep", "went to deep sleep afterwards and came back on USB")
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
    p.reboot(True); p.close(); time.sleep(1)
    import subprocess
    r = subprocess.run([os.path.expanduser("~/.local/share/espenv/bin/esptool"), "--chip", "esp32c3", "-p", ttycheck.find(), "--no-stub",
                        "--before", "no-reset", "--after", "hard-reset", "read-mac"], capture_output=True, text=True)
    check(ttycheck.ALLOWED_MAC.lower() in r.stdout.lower(), "reboot into the ROM loader (used by the updater)")
    time.sleep(2)
    check(pp_session.connect().info()["reset"] == "usb", "and back")


if __name__ == "__main__":
    for part in sys.argv[1:] or ["storage", "panel", "sleep", "battery", "crash"]:
        log("==", part)
        {"storage": storage, "panel": panel, "sleep": sleep, "battery": battery, "crash": crash}[part]()
    print("DEVICE TESTS PASSED")
