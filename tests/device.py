#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The short check on the real test frame, once for each version, as tests/frame_back.sh calls it. Only the frame named in tools/ttycheck.py is ever opened: its USB serial number is
checked on the open port, and its address again in what it says. It is somebody's present, so this is all that it gets.

  device.py update       the version of the photo page (needs Playwright), if the frame has another one (1 min)
  device.py page         three photos through the real page (needs Playwright), which are deleted again (1 min)
  device.py rotation     one change of the picture (1 min; if the frame has planned one for the next ten minutes, that one)
  device.py unplugged    one sleep and one waking up without the cable (4 min). It says what somebody has to do; NOT RUN, and exit code 2, if nobody comes in WAIT seconds, 300

Afterwards the photos, their order and every byte, the settings and the time zone are compared with what was there before."""
import os, subprocess, sys, time
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools"))
import picpak, pp_session, ttycheck

T0 = time.time()
SETTINGS = ("interval", "daily_at", "shuffle", "battery_mark", "name")
class NotRun(Exception): pass
def log(*a): print("%6.1f" % (time.time() - T0), *a, flush=True)
def check(ok, what):
    log("ok  " if ok else "FAIL", what)
    if not ok: raise SystemExit("FAILED: " + what)

def zone_at(zone, now):
    """what a time zone as in INFO, [minutes, UTC seconds, minutes, ...], means from `now` on: (minutes, clock changes to come)"""
    off, later = zone[0], []
    for at, then in zip(zone[1::2], zone[2::2]):
        if at <= now: off = then
        else: later.append((at, then))
    return off, later

def theirs(p):
    """what belongs to the owner, and must be the same afterwards: photos, order, every byte, settings"""
    l, i = p.list(), p.info(); return l, [p.read(x["id"]) for x in l], {k: i[k] for k in SETTINGS}, zone_at(i["zone"], time.time())

def ready(p):
    i = p.wait_idle(120)
    check(i["mac"] == ttycheck.ALLOWED_MAC and i["store"] == "ok" and i["settings_ok"] and i["update"] == "confirmed", "the test frame, version %s, build %s; photo memory and settings in order" % (i["fw"], i["build"]))
    return i

def through_page(job):
    """something through the real page, which gives the frame the clock and the time zone of this computer. Whatever it leaves behind, also when it fails, is removed here"""
    p = pp_session.connect(); i = ready(p); was = theirs(p); zone = i["zone"]; p.close()
    r = subprocess.run(["node", os.path.join(ROOT, "web/test/browser/device.mjs"), job])
    p = pp_session.connect()
    try:
        p.wait_idle(120); old = [x["id"] for x in was[0]]
        for x in p.list():
            if x["id"] not in old: p.delete(x["id"])
        if old and [x["id"] for x in p.list()] != old: p.reorder(old)
        if {k: p.info()[k] for k in SETTINGS} != was[2]: p.settings(**was[2])
        p.set_time(zone=zone)
        if i["shown"] in old and p.info()["shown"] != i["shown"]: p.show(i["shown"])
        p.wait_idle(120); check(theirs(p) == was, "as before: %d photos, their order and every byte, the settings and the time zone" % len(old))
    finally: p.close()
    check(r.returncode == 0, "through the page: " + job)
def update(): through_page("update")
def page(): through_page("photos")

def two(p):
    """a change of the picture needs two photos: those that had to be sent for it"""
    return [p.upload(bytes([0x55 * c]) * 30000, "test") for c in (1, 3)] if len(p.list()) < 2 else []

def rotation():
    p = pp_session.connect(); mine = []
    try:
        ready(p); mine = two(p); i = p.wait_idle(120); was, planned, t = theirs(p), 0 <= i["next_change_s"] <= 600, time.time()
        log("%d of %d photos of this round have been shown%s" % (*i["round"], "; the frame itself will change the picture in %d s" % i["next_change_s"] if planned else ""))
        if not planned: p.step(1)
        while time.time() - t < (i["next_change_s"] if planned else 0) + 90:
            j = p.info()
            if j["panel"]["count"] > i["panel"]["count"] and not j["busy"]: break
            time.sleep(0.5)
        n, all_ = i["round"][0], len(was[0])
        check(j["panel"]["count"] == i["panel"]["count"] + 1 and j["panel"]["ok"] and not j["pending"], "one refresh, in order, after %.1f s of drawing" % (j["panel"]["total_ms"] / 1000))
        check(j["shown"] != i["shown"] and j["shown"] in [x["id"] for x in was[0]], "another photo is on the screen")
        check(j["round"] == ([n + 1, all_] if n < all_ else [1, all_]), "it is photo %d of %d of its round" % tuple(j["round"]))
        check(theirs(p) == was, "all %d photos are there, in their order, every byte; settings and time zone as before" % all_)
    finally:
        try: [p.delete(n) for n in mine]
        finally: p.close()

def unplugged():
    """one sleep and one waking up without the cable. While a computer is there the frame does not sleep, so a person has to pull the cable out. Nothing is written but what the change of the picture writes"""
    p, mine, limit = pp_session.connect(), [], float(os.environ.get("WAIT") or 300)
    try:
        ready(p); mine = two(p); i = p.wait_idle(120); was, wakes, shown, up, t = theirs(p), i["sleep"]["wakes"], i["shown"], i["uptime_s"], time.time()
        log("NOW SOMEBODY AT THE FRAME: pull out the cable. Wait half a minute, then press the button once, short: the picture changes, which takes about 20 seconds. Two minutes later plug the cable in again and press the button once more.")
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
        check(theirs(p) == was, "all %d photos are there, in their order, every byte; settings and time zone as before" % len(was[0]))
    finally:
        try:
            if mine: p.close(); p = pp_session.connect(); p.wait_idle(120); [p.delete(n) for n in mine]
        finally: p.close()

if __name__ == "__main__":
    parts = {f.__name__: f for f in (update, page, rotation, unplugged)}
    if len(sys.argv) != 2 or sys.argv[1] not in parts: sys.exit(__doc__)
    try: parts[sys.argv[1]]()
    except NotRun as e: print("NOT RUN:", e); sys.exit(2)
    print("DEVICE TEST PASSED: " + sys.argv[1])
