#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Writes that are cut off by a hard reset, or bring a program that crashes: does something always start, is USB reachable, is everything still there?
For the simulated chip (tests/test_interrupted.py). A real frame gets only "ours" from here; until 2026-12-24 the others ran on it, too, and the texts below still tell of that.

  interrupted.py updates BACKUP.bin         an update cut off at six moments, one to a program that crashes, a complete one; needs our
                                            software on the frame, and fw/build-bad (fw/build.sh bench). Photos and settings stay.
  interrupted.py original BACKUP.bin --erase-everything-on-the-frame
                                            going back to the original software, cut off three times, then complete and compared; a first
                                            installation of a program that crashes; one cut off at six moments; the real one. Empty frame only.
  interrupted.py ours BACKUP.bin            our software runs again, whatever one of the two has left behind when it failed: nothing else is done

Both can be begun again after a failure, whatever state it has left: a frame that is held in its loader is let go, the original software makes room for
ours, and photos and settings of an earlier try are removed. Before anything is cut off, both halves get another program than the one that is written then.
Nothing of ours is overwritten before the program on the frame has said that it works: so it has to run between two cuts. The original software says nothing at all.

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
SLOTS, NOTE = {"ota_0": 0x50000, "ota_1": 0x1D0000}, 0x17F000            # NOTE: the last sector of a half. An installer begins there, with what the new version has to find
BAD = os.path.join(ROOT, "fw/build-bad/picpak_family.bin")
MINE, NEW = "interrupted %d", dict(interval=14400, daily_at=615, shuffle=1, battery_mark=0, name="Update test")        # what the photos and settings here look like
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

def up(*otherwise):
    """our software, confirmed and idle. otherwise: commands of ppflash.mjs to be tried if it does not answer"""
    for k in range(len(otherwise) + 1):
        try: p = pp_session.connect(40 if k == len(otherwise) else 12); break
        except TimeoutError:
            if k == len(otherwise): raise
            log("our software does not answer"); tool(*otherwise[k], ok=(0, 1)); time.sleep(3)
    t = time.time()
    while p.info()["update"] != "confirmed" and time.time() - t < 15: time.sleep(0.2)
    return p, p.wait_idle()

def ours(backup):
    """on the way back to the original software and to ours again it may stop in the loader, or while the original software is on the frame"""
    p, i = up(("run",), ("install", backup, "--still")); check(i["mac"] == ttycheck.ALLOWED_MAC and i["update"] == "confirmed", "our software %s runs from %s" % (i["build"], i["partition"]))
    return p, i

def tidy(p):
    """the photos of an earlier try, or of this one"""
    for x in p.list():
        if re.fullmatch(MINE.replace("%d", "[0-9]+"), x["title"]): p.delete(x["id"])

def updates(backup):
    p, i = up(("run",)); check(i["mac"] == ttycheck.ALLOWED_MAC and i["update"] == "confirmed", "our software %s runs from %s" % (i["build"], i["partition"]))
    tidy(p); before, was = p.list(), {k: i[k] for k in SETTINGS}
    if was == NEW: was = dict(interval=86400, daily_at=480, shuffle=0, battery_mark=1, name=""); log("an earlier try has left its settings; what they were before it nobody knows: the defaults")
    try: cut_off(p, i, backup)
    finally:
        p, _ = up(("run",)); tidy(p); old = [x["id"] for x in before]
        if old: p.reorder(old)
        p.settings(**was); check(p.list() == before, "own photos and settings removed again"); p.close()

def cut_off(p, i, backup):
    for k in range(3): p.upload(os.urandom(30000), MINE % k)
    p.settings(**NEW)
    p.reorder([x["id"] for x in p.list()][::-1]); p.wait_idle(); want = p.list(); data = {x["id"]: p.read(x["id"]) for x in want}; zone = p.info()["zone"]
    def same(what, builds):
        p, i = up()
        try:
            check(i["store"] == "ok" and i["build"] in builds and p.list() == want and all(p.read(n) == d for n, d in data.items()) and {k: i[k] for k in SETTINGS} == NEW and i["zone"] == zone and not i["safe_mode"],
                  "%s: build %s runs from %s, %d photos byte for byte, order, settings and time zone as before" % (what, i["build"], i["partition"], len(want)))
            return i
        finally: p.close()
    p.close(); i = same("before", [i["build"]]); now, here = i["build"], i["partition"]; other = SLOTS["ota_1" if here == "ota_0" else "ota_0"]
    with open(os.path.join(ROOT, "fw/prebuilt/picpak_family.bin"), "rb") as f: release = f.read()[0xB0:0xD0].hex()[:9]
    crash = lambda: (tool("update", backup, "--app", BAD), time.sleep(4), same("after an update to a program that crashes at once", [now, release]))
    crash(); r, good = records(); record = 0x49000 + 0x1000 * (1 - good["sector"]); tool("run"); same("after a look", [now])
    for cut in ("%#x:erase" % (other + NOTE), "%#x:erase" % other, "%#x:0.5" % other, "%#x:0.9" % other, "%#x:erase" % record, "%#x:start" % other):
        o = tool("update", backup, "--cut", cut); check("RESET while" in o and "USB and loader reachable" in o, "cut at %s; something started, USB and loader reachable" % cut)
        tool("run"); i = same("after the cut", [now, release])
        if i["partition"] != here: log("the switch-over was already complete"); break
    crash(); tool("update", backup); time.sleep(3); same("after a complete update", [release])

def original(backup):
    digest = hashlib.sha256(open(backup, "rb").read()).hexdigest(); image = open(backup, "rb").read(); log("backup", digest)
    p, i = ours(backup); tidy(p); check(not p.list(), "no photos on the frame that could be lost")
    for k in range(24): p.upload(os.urandom(30000), MINE % k)               # so there is something to write everywhere, also when the original software has been here a moment ago
    p.wait_idle(); p.close(); tool("update", backup, "--app", BAD); time.sleep(4); p, i = up(); p.close(); check(True, "photos of this test in the photo area, a program that crashes at once in the other half; build %s runs from %s" % (i["build"], i["partition"]))
    log("---- going back, cut off in the photo area, then while a program is written, then when that program is let in")
    half = SLOTS["ota_0" if i["partition"] == "ota_1" else "ota_1"]
    for cut in ("0x400000:0.5", "%#x:0.5" % half, "%#x:start" % half):
        o = tool("restore-stock", backup, "--cut", cut); still = "Project name:     picpak_family" in o; late = cut.endswith("start") and "Project name:     PicPak" in o
        check("RESET while" in o and (still or late) and "USB and loader reachable" in o, "cut at %s: %s, USB and loader reachable" % (cut, "our software still starts" if still else "the original was complete already, and starts"))
        if still: tool("run"); up()[0].close()
    log("---- to the end"); tool("restore-stock", backup, "--stay"); o = tool("compare", backup, "--stay"); check("IDENTICAL, all 16 MiB" in o, "the whole memory is the backup")
    log("---- first installation of a program that crashes at once")
    r, good = records(); new, first = SLOTS["ota_1" if good["slot"] == 0 else "ota_0"], SLOTS["ota_%d" % good["slot"]]; record = 0x49000 + 0x1000 * (1 - good["sector"])
    tool("install", backup, "--app", BAD, "--stay"); o = tool("bootlog", "3")
    check("bench: a bad update" in o and o.rindex("Project name:     PicPak") > o.index("bench: a bad update"), "one try, then the loader started the original software by itself")
    log("---- first installation cut off")
    for cut in ("%#x:erase" % (new + NOTE), "%#x:erase" % new, "%#x:0.5" % new, "%#x:0.9" % new, "%#x:erase" % record, "%#x:start" % new):
        o = tool("install", backup, "--cut", cut); check("RESET while" in o and "USB and loader reachable" in o, "cut at %s: USB and loader reachable" % cut)
        done = "Project name:     picpak_family" in o
        if done: check(cut.endswith("start") or cut.startswith("%#x" % record), "the switch-over was already complete, our program runs"); break
        check("Project name:     PicPak" in o, "the original software started")
    log("---- the real installation")
    if done: tool("run")
    else: tool("install", backup)
    time.sleep(3); p, i = up(); check(i["update"] == "confirmed" and i["photos"] == 0, "build %s runs from %s, confirmed" % (i["build"], i["partition"])); p.close()
    with tempfile.TemporaryDirectory(prefix="picpak-") as private:           # the original program is still in its half, and loader and table are the original ones
        for o, n, what in ((first, 0x180000, "the original program in the other half"), (0, 0x9000, "loader and partition table")):
            f = os.path.join(private, "x%x" % o); tool("read", hex(o), hex(n), f)
            with open(f, "rb") as x: check(x.read() == image[o:o + n], what + ": every byte as in the backup")
    check(hashlib.sha256(open(backup, "rb").read()).hexdigest() == digest, "the backup file is unchanged")

def main(a):
    if not (len(a) == 2 and a[0] in ("updates", "ours")) and not (len(a) == 3 and a[0] == "original" and a[2] == "--erase-everything-on-the-frame"): sys.exit(__doc__)
    if a[0] != "ours": ttycheck.only_simulated("interrupted.py " + a[0])
    backup = os.path.abspath(a[1]); (up(("run",)) if a[0] == "updates" else ours(backup))[0].close()
    if a[0] != "ours": stamp(); (updates if a[0] == "updates" else original)(backup); print("INTERRUPTED WRITES: PASSED (%s)" % a[0])

if __name__ == "__main__": main(sys.argv[1:])
