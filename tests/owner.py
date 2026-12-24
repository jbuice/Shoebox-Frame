#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The owner's photos and settings on the test unit: save them before tests that need an empty frame, and put them back afterwards.

  owner.py save FOLDER       photos, their order, settings and time zone into a new folder that only this user can read; nothing on the frame changes.
                             FOLDER appears when the copy is complete and compared. If it is there already the frame has to be as it says
  owner.py empty FOLDER      delete the photos from the frame, but only if every one of them is in FOLDER
  owner.py usable FOLDER     the frame has a list of photos and settings again, if a test that failed has left them so that nobody can read them; otherwise nothing changes.
                             An update is refused as long as it has none
  owner.py tidy FOLDER       the frame is to be empty again, whatever a test that failed has left on it: photos that are not in FOLDER are moved to FOLDER/left
  owner.py restore FOLDER    put everything back, compare every byte, and set the clock; can be repeated after an interruption. Photos on the frame that are not in FOLDER
                             (a test that failed has left them, or somebody has put them there since) are moved to FOLDER/left first
  owner.py forget FOLDER     delete FOLDER, but only if the frame has everything that is in it, and nothing is in FOLDER/left

Titles, names and pictures are private: nothing of them is printed. Not restored, because the protocol has no way to say it: the numbers (ids) of the
photos, and which of them have had their turn in the present round."""
import json, os, shutil, sys, time, zlib
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools")); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pp_session, ttycheck
from device import SETTINGS, check, log, zone_at
META = ("crc", "taken", "added", "orientation", "flags", "title")

def put(path, data):
    with os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as f: f.write(data); f.flush(); os.fsync(f.fileno())

def picture(p, x):
    b = p.read(x["id"])
    if zlib.crc32(b) != x["crc"]: check(False, "photo %d cannot be read from the frame without errors" % x["id"])
    return b

def load(d):
    check(os.path.exists(os.path.join(d, "frame.json")) and os.stat(d).st_mode & 0o77 == 0, "the folder holds a complete copy, and only this user can read it")
    with open(os.path.join(d, "frame.json")) as f: j = json.load(f)
    pictures = []
    for k, x in enumerate(j["photos"]):
        with open(os.path.join(d, "%03d.bin" % k), "rb") as f: pictures.append(f.read())
        if len(pictures[-1]) != 30000 or zlib.crc32(pictures[-1]) != x["crc"]: check(False, "photo %d in the folder is damaged" % k)
    return j, pictures

def on_frame(p, j, pictures):
    """positions of the photos in the folder that are on the frame, byte for byte: {position: id}"""
    here, found = p.list(), {}
    for k, x in enumerate(j["photos"]):
        n = next((y["id"] for y in here if y["id"] not in found.values() and all(y[m] == x[m] for m in META)), None)
        if n is not None and p.read(n) == pictures[k]: found[k] = n
    return here, found

def save(p, i, d):
    if os.path.exists(d):                                # never over the only copy
        log("the folder is there already. If the frame has changed since then, its photos need another folder"); j, pictures = load(d); return compare(p, j, pictures)
    t = time.time()
    while i["erasing"] and time.time() - t < 400: time.sleep(1); i = p.info()          # deleted a moment ago
    check(i["store"] == "ok" and i["settings_ok"] and not i["erasing"], "photo memory and settings in order (version %s, build %s)" % (i["fw"], i["build"]))
    photos, part = p.list(), d + ".part"
    if os.path.exists(part): log("an earlier try was broken off"); shutil.rmtree(part)      # not a copy of anything: the frame has not been touched yet
    os.mkdir(part, 0o700)
    for k, x in enumerate(photos): put(os.path.join(part, "%03d.bin" % k), picture(p, x))
    shown = next((k for k, x in enumerate(photos) if x["id"] == i["shown"]), None)
    put(os.path.join(part, "frame.json"), json.dumps({"mac": i["mac"], "fw": i["fw"], "build": i["build"], "saved": int(time.time()), "photos": [{m: x[m] for m in META} for x in photos],
        "shown": shown, "round": i.get("round"), "settings": {k: i[k] for k in SETTINGS}, "zone": i.get("zone")}).encode())
    j, pictures = load(part); here, found = on_frame(p, j, pictures)
    check(p.list() == photos and len(found) == len(here) == len(photos), "%d photos, order, settings and time zone saved, every byte compared with the frame" % len(photos))
    os.rename(part, d); f = os.open(os.path.dirname(d), os.O_RDONLY); os.fsync(f); os.close(f)

def erased(p):
    p.wait_idle(); t = time.time()
    while p.info()["erasing"] and time.time() - t < 400: time.sleep(1)
    check(not p.info()["erasing"], "what was deleted is erased")

def usable(p, i, d):
    """a test that failed may have left a list of photos or settings that nobody can read any more. What the owner had is in the folder, and that is looked at first"""
    load(d); i, t = p.info(), time.time()
    while (i.get("lost") or i["store"] != "ok" or not i["settings_ok"]) and time.time() - t < 20: time.sleep(1); i = p.info()          # only for a moment?
    if i.get("lost"): log("the list of photos on the frame is lost: a new one"); p.clear()
    if not i["settings_ok"]: log("the settings of the frame are lost: new ones"); p.reset_settings()
    check(p.info()["store"] == "ok", "the photo memory works")

def empty(p, i, d):
    j, pictures = load(d); here, found = on_frame(p, j, pictures)
    check(len(found) == len(here), "all %d photos on the frame are in the folder" % len(here))
    if here: p.clear()
    erased(p); check(p.list() == [], "the frame is empty")

def set_aside(p, d, left):
    d = os.path.join(d, "left"); os.makedirs(d, 0o700, exist_ok=True)
    for x in left:
        b = p.read(x["id"]); crc = zlib.crc32(b); name = os.path.join(d, "%08x" % crc)       # a damaged one goes there as it is
        if not os.path.exists(name + ".json"):           # it may be there already, if this was broken off, or if it was on the frame twice
            if os.path.exists(name + ".bin"): os.unlink(name + ".bin")
            put(name + ".bin", b); put(name + ".json", json.dumps(dict({m: x[m] for m in META}, damaged=crc != x["crc"])).encode())
        p.delete(x["id"])
    log("%d photos that are not in the folder were on the frame; they are in FOLDER/left now" % len(left)); erased(p)

def tidy(p, i, d):
    usable(p, i, d); j, pictures = load(d); here, found = on_frame(p, j, pictures); left = [x for x in here if x["id"] not in found.values()]
    if left: set_aside(p, d, left)
    empty(p, i, d)

def restore(p, i, d):
    j, pictures = load(d); check(i["mac"] == j["mac"], "it is the same frame"); usable(p, i, d)
    here, found = on_frame(p, j, pictures); log("%d of %d photos are there already" % (len(found), len(j["photos"])))
    left = [x for x in here if x["id"] not in found.values()]
    if left: set_aside(p, d, left)
    for k, x in enumerate(j["photos"]):
        if k not in found: found[k] = p.upload(pictures[k], x["title"], taken=x["taken"], orientation=x["orientation"], flags=x["flags"], added=x["added"])
    order = [found[k] for k in range(len(j["photos"]))]
    if order: p.reorder(order)
    p.settings(**j["settings"])
    p.set_time(zone=j["zone"])
    if j["shown"] is not None: p.show(order[j["shown"]])
    i = p.wait_idle(120); check(abs(i["time"] - time.time()) < 3, "the clock of the frame is right"); compare(p, j, pictures)

def compare(p, j, pictures):
    i = p.info(); here, found = on_frame(p, j, pictures); t = time.time()
    check([x["id"] for x in here] == [found.get(k) for k in range(len(j["photos"]))], "all %d photos are on the frame, in their order, every byte" % len(here))
    check({k: i[k] for k in SETTINGS} == j["settings"], "all settings are the owner's")
    if j["zone"]: check(zone_at(i["zone"], t) == zone_at(j["zone"], t), "the time zone and its clock changes are the owner's")
    else: log("time zone: that version did not tell it, now this computer's (UNVERIFIED)")

def forget(p, i, d):
    j, pictures = load(d); compare(p, j, pictures)
    check(not os.path.exists(os.path.join(d, "left")), "nothing is in FOLDER/left. (Otherwise: look at it, and delete it by hand if nobody needs it)")
    for name in ["%03d.bin" % k for k in range(len(pictures))] + ["frame.json"]: os.unlink(os.path.join(d, name))
    os.rmdir(d); check(not os.path.exists(d), "the folder is gone; the frame has everything")

if __name__ == "__main__":
    jobs = {g.__name__: g for g in (save, empty, usable, tidy, restore, forget)}
    if len(sys.argv) != 3 or sys.argv[1] not in jobs: sys.exit(__doc__)
    p = pp_session.connect()
    try:
        i = p.wait_idle(120); check(i["mac"] == ttycheck.ALLOWED_MAC and i["update"] == "confirmed" and not i["safe_mode"], "the test unit, version confirmed")
        jobs[sys.argv[1]](p, i, os.path.abspath(sys.argv[2]))
    finally: p.close()
    print("OWNER'S PHOTOS: %s done" % sys.argv[1])
