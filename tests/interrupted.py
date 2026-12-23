#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Writes on the real test unit that are cut off by a hard reset, or bring a program that crashes: does something always start, is USB
reachable, is everything still there? Only the unit named in tools/ttycheck.py is ever opened.

  interrupted.py updates                    an update cut off at five moments, one to a program that crashes, a complete one; needs our
                                            software on the frame, and fw/build-bad (fw/build.sh bench). Photos and settings stay.
  interrupted.py original BACKUP.bin --erase-everything-on-the-frame
                                            going back to the original software, cut off three times, then complete and compared; a first
                                            installation of a program that crashes; one cut off at five moments; the real one. Empty frame only.

The cuts are resets by the USB lines, at a time or at a progress of the library, not at a measured phase of the flash chip. The last one is always in the
write that lets the new program in; if it comes too late, the new program is complete and starts, which is right too. The frame is
always held in its loader afterwards, because the original software would switch USB off after a few seconds. The receipt is never cut
off here: the original software would run in between and change its settings, and the copy would no longer be the same as the frame
(tested in the simulation: web/test/installer.test.mjs)."""
import hashlib, json, os, re, subprocess, sys, tempfile, time
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools")); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import picpak, pp_session, ttycheck
from device import SETTINGS, check, log, stamp
SLOTS = {"ota_0": 0x50000, "ota_1": 0x1D0000}
BAD = os.path.join(ROOT, "fw/build-bad/picpak_family.bin")
KEEP = re.compile(r"^(rst:|USB and loader|FAILED|written|IDENTICAL|DIFFERENT|running now|.*RESET while|.*(boot: Loaded|app_init: (Project|App version|ELF)|PICPAK family|store:|guard:|abort|bench:))")

def tool(*a, ok=(0,)):
    log("$ ppflash.mjs", *(os.path.relpath(x, ROOT) if str(x).startswith("/") else x for x in a))
    r = subprocess.run(["node", os.path.join(ROOT, "tools/ppflash.mjs"), *map(str, a)], capture_output=True, text=True)
    for l in r.stdout.splitlines():
        if KEEP.match(l): print("         ", l[:170], flush=True)
    if r.returncode not in ok: check(False, "exit %d: %s" % (r.returncode, r.stdout[-300:]))
    return r.stdout

def records():
    """[(sector, seq, state, slot)] of the loader, and its sector for the version that runs"""
    o = tool("info", "--stay"); r = json.loads(o[o.index("{"):o.rindex("}") + 1])["records"]
    return r, max((x for x in r if x["state"] == 2), key=lambda x: x["seq"])

def up():
    p = pp_session.connect(40); t = time.time()
    while p.info()["update"] != "confirmed" and time.time() - t < 15: time.sleep(0.2)
    return p, p.wait_idle()

def updates():
    p, i = up(); check(i["mac"] == ttycheck.ALLOWED_MAC and i["update"] == "confirmed", "our software %s runs from %s" % (i["build"], i["partition"]))
    before = p.list(); mine = [p.upload(os.urandom(30000), "interrupted %d" % k) for k in range(3)]
    was = {k: i[k] for k in SETTINGS}; new = dict(interval=14400, daily_at=615, shuffle=1, battery_mark=0, name="Update test"); p.settings(**new)
    p.reorder([x["id"] for x in p.list()][::-1]); p.wait_idle(); want = p.list(); data = {x["id"]: p.read(x["id"]) for x in want}; zone = p.info()["zone"]
    def same(what, builds):
        p, i = up()
        try:
            check(i["store"] == "ok" and i["build"] in builds and p.list() == want and all(p.read(n) == d for n, d in data.items()) and {k: i[k] for k in SETTINGS} == new and i["zone"] == zone and not i["safe_mode"],
                  "%s: build %s runs from %s, %d photos byte for byte, order, settings and time zone as before" % (what, i["build"], i["partition"], len(want)))
            return i
        finally: p.close()
    p.close(); i = same("before", [i["build"]]); now, here = i["build"], i["partition"]; other = SLOTS["ota_1" if here == "ota_0" else "ota_0"]
    with open(os.path.join(ROOT, "fw/prebuilt/picpak_family.bin"), "rb") as f: release = f.read()[0xB0:0xD0].hex()[:9]
    r, good = records(); record = 0x49000 + 0x1000 * (1 - good["sector"]); tool("run"); same("after a look", [now])
    for cut in ("%#x:erase" % other, "%#x:0.5" % other, "%#x:0.9" % other, "%#x:erase" % record, "%#x:start" % other):
        o = tool("update", "--cut", cut); check("RESET while" in o and "USB and loader reachable" in o, "cut at %s; something started, USB and loader reachable" % cut)
        tool("run"); i = same("after the cut", [now, release])
        if i["partition"] != here: log("the switch-over was already complete"); break
    o = tool("update", "--app", BAD); time.sleep(4); i = same("after an update to a program that crashes at once", [now, release])
    o = tool("update"); time.sleep(3); i = same("after a complete update", [release])
    p, _ = up(); [p.delete(n) for n in mine]; old = [x["id"] for x in before]
    if old: p.reorder(old)
    p.settings(**was); check(p.list() == before, "own photos and settings removed again"); p.close()

def original(backup):
    digest = hashlib.sha256(open(backup, "rb").read()).hexdigest(); image = open(backup, "rb").read(); log("backup", digest)
    p, i = up(); check(i["mac"] == ttycheck.ALLOWED_MAC and i["photos"] == 0, "no photos on the frame that could be lost; build %s from %s" % (i["build"], i["partition"])); p.close()
    log("---- going back, cut off in the photo area, then while a program is written, then when that program is let in")
    half = SLOTS["ota_0" if i["partition"] == "ota_1" else "ota_1"]
    for cut in ("0x400000:0.5", "%#x:0.5" % half, "%#x:start" % half):
        o = tool("restore-stock", backup, "--cut", cut); ours = "Project name:     picpak_family" in o; late = cut.endswith("start") and "Project name:     PicPak" in o
        check("RESET while" in o and (ours or late) and "USB and loader reachable" in o, "cut at %s: %s, USB and loader reachable" % (cut, "our software still starts" if ours else "the original was complete already, and starts"))
    log("---- to the end"); tool("restore-stock", backup, "--stay"); o = tool("compare", backup, "--stay"); check("IDENTICAL, all 16 MiB" in o, "the whole memory is the backup")
    log("---- first installation of a program that crashes at once")
    r, good = records(); new, first = SLOTS["ota_1" if good["slot"] == 0 else "ota_0"], SLOTS["ota_%d" % good["slot"]]; record = 0x49000 + 0x1000 * (1 - good["sector"])
    tool("install", backup, "--app", BAD, "--stay"); o = tool("bootlog", "3")
    check("bench: a bad update" in o and o.rindex("Project name:     PicPak") > o.index("bench: a bad update"), "one try, then the loader started the original software by itself")
    log("---- first installation cut off")
    for cut in ("%#x:erase" % new, "%#x:0.5" % new, "%#x:0.9" % new, "%#x:erase" % record, "%#x:start" % new):
        o = tool("install", backup, "--cut", cut); check("RESET while" in o and "USB and loader reachable" in o, "cut at %s: USB and loader reachable" % cut)
        ours = "Project name:     picpak_family" in o
        if ours: check(cut.endswith("start") or cut.startswith("%#x" % record), "the switch-over was already complete, our program runs"); break
        check("Project name:     PicPak" in o, "the original software started")
    log("---- the real installation")
    if ours: tool("run")
    else: tool("install", backup)
    time.sleep(3); p, i = up(); check(i["update"] == "confirmed" and i["photos"] == 0, "build %s runs from %s, confirmed" % (i["build"], i["partition"])); p.close()
    with tempfile.TemporaryDirectory(prefix="picpak-") as private:           # the original program is still in its half, and loader and table are the original ones
        for o, n, what in ((first, 0x180000, "the original program in the other half"), (0, 0x9000, "loader and partition table")):
            f = os.path.join(private, "x%x" % o); tool("read", hex(o), hex(n), f)
            with open(f, "rb") as x: check(x.read() == image[o:o + n], what + ": every byte as in the backup")
    check(hashlib.sha256(open(backup, "rb").read()).hexdigest() == digest, "the backup file is unchanged")

if __name__ == "__main__":
    a = sys.argv[1:]
    if a == ["updates"]: job = updates
    elif len(a) == 3 and a[0] == "original" and a[2] == "--erase-everything-on-the-frame": job = lambda: original(os.path.abspath(a[1]))
    else: sys.exit(__doc__)
    stamp(); job(); print("INTERRUPTED WRITES: PASSED (%s)" % a[0])
