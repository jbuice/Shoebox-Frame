#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The owner's photos and settings on the test unit: save them before tests that need an empty frame, and put them back afterwards.

  owner.py save FOLDER       photos, their order, settings and time zone into a new folder that only this user can read; nothing on the frame changes
  owner.py empty FOLDER      delete the photos from the frame, but only if every one of them is in FOLDER
  owner.py restore FOLDER    put everything back and compare every byte; can be repeated after an interruption
  owner.py forget FOLDER     delete FOLDER, but only if the frame has everything that is in it

Titles, names and pictures are private: nothing of them is printed. Not restored, because the protocol has no way to say it: the numbers (ids) of the
photos, and which of them have had their turn in the present round."""
import json, os, sys, time, zlib
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools")); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pp_session, ttycheck
from device import SETTINGS, check, log, zone_at
META = ("crc", "taken", "added", "orientation", "flags", "title")

def put(path, data):
    with os.fdopen(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as f: f.write(data); f.flush(); os.fsync(f.fileno())

def load(d):
    check(os.stat(d).st_mode & 0o77 == 0, "the folder is private")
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
    t = time.time()
    while i["erasing"] and time.time() - t < 400: time.sleep(1); i = p.info()          # deleted a moment ago
    check(i["store"] == "ok" and i["settings_ok"] and not i["erasing"], "photo memory and settings in order (version %s, build %s)" % (i["fw"], i["build"]))
    photos = p.list(); os.mkdir(d, 0o700)
    for k, x in enumerate(photos):
        b = p.read(x["id"])
        if zlib.crc32(b) != x["crc"]: check(False, "photo %d cannot be read from the frame without errors" % k)
        put(os.path.join(d, "%03d.bin" % k), b)
    shown = next((k for k, x in enumerate(photos) if x["id"] == i["shown"]), None)
    put(os.path.join(d, "frame.json"), json.dumps({"mac": i["mac"], "fw": i["fw"], "build": i["build"], "saved": int(time.time()), "photos": [{m: x[m] for m in META} for x in photos],
        "shown": shown, "round": i.get("round"), "settings": {k: i[k] for k in SETTINGS}, "zone": i.get("zone")}).encode())
    j, pictures = load(d); here, found = on_frame(p, j, pictures)
    check(p.list() == photos and len(found) == len(here) == len(photos), "%d photos, order, settings and time zone saved, every byte compared with the frame" % len(photos))

def empty(p, i, d):
    j, pictures = load(d); here, found = on_frame(p, j, pictures)
    check(len(found) == len(here), "all %d photos on the frame are in the folder" % len(here))
    if here: p.clear()
    p.wait_idle(); t = time.time()
    while p.info()["erasing"] and time.time() - t < 400: time.sleep(1)
    check(p.list() == [] and not p.info()["erasing"], "the frame is empty")

def restore(p, i, d):
    j, pictures = load(d); check(i["mac"] == j["mac"], "it is the same frame")
    here, found = on_frame(p, j, pictures); check(len(found) == len(here), "nothing else is on the frame (%d of %d photos are there already)" % (len(here), len(j["photos"])))
    for k, x in enumerate(j["photos"]):
        if k not in found: found[k] = p.upload(pictures[k], x["title"], taken=x["taken"], orientation=x["orientation"], flags=x["flags"], added=x["added"])
    order = [found[k] for k in range(len(j["photos"]))]
    if order: p.reorder(order)
    p.settings(**j["settings"])
    p.set_time(zone=j["zone"])
    if j["shown"] is not None: p.show(order[j["shown"]])
    p.wait_idle(120); compare(p, j, pictures)

def compare(p, j, pictures):
    i = p.info(); here, found = on_frame(p, j, pictures); t = time.time()
    check([x["id"] for x in here] == [found.get(k) for k in range(len(j["photos"]))], "all %d photos are on the frame, in their order, every byte" % len(here))
    check({k: i[k] for k in SETTINGS} == j["settings"], "all settings are the owner's")
    if j["zone"]: check(zone_at(i["zone"], t) == zone_at(j["zone"], t), "the time zone and its clock changes are the owner's")
    else: log("time zone: that version did not tell it, now this computer's (UNVERIFIED)")

def forget(p, i, d):
    j, pictures = load(d); compare(p, j, pictures)
    for name in ["%03d.bin" % k for k in range(len(pictures))] + ["frame.json"]: os.unlink(os.path.join(d, name))
    os.rmdir(d); check(not os.path.exists(d), "the folder is gone; the frame has everything")

if __name__ == "__main__":
    jobs = {g.__name__: g for g in (save, empty, restore, forget)}
    if len(sys.argv) != 3 or sys.argv[1] not in jobs: sys.exit(__doc__)
    p = pp_session.connect()
    try:
        i = p.wait_idle(120); check(i["mac"] == ttycheck.ALLOWED_MAC and i["update"] == "confirmed" and not i["safe_mode"], "the test unit, version confirmed")
        jobs[sys.argv[1]](p, i, os.path.abspath(sys.argv[2]))
    finally: p.close()
    print("OWNER'S PHOTOS: %s done" % sys.argv[1])
