#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""tools/privacy_check.py finds each thing that must not be in the project, when it is put into a small project of its own; it lets pass what is made up; it never
repeats what it has found. And tools/mask.py takes all of that out of a log. Everything that looks real here is made by chance while the test runs: nothing of this file could be found by the check itself."""
import base64, os, random, re, shutil, socket, struct, subprocess, sys, tempfile
TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../tools")
rnd = random.Random(); seed = rnd.randrange(1 << 30); rnd.seed(seed)
tmp = tempfile.mkdtemp(prefix="picpak-privacy-"); n = 0

def project(files, tool=None):
    """a checkout with these files. tool: what lies beside the check: the owner's own things"""
    global n; n += 1; d = "%s/%d" % (tmp, n)
    base = {"README.md": "A frame says 02:00:00:00:00:01 and 90:64:9B:xx:xx:xx.\n", ".gitignore": "ignored/\n", "licenses/NOTICES.txt": "Some Author <%s>\n" % author}
    for f, b in {**base, **files}.items():
        os.makedirs(os.path.dirname("%s/%s" % (d, f)), exist_ok=True)
        with open("%s/%s" % (d, f), "wb") as h: h.write(b.encode() if isinstance(b, str) else b)
    subprocess.run(["git", "init", "-q", d], check=True, stderr=subprocess.DEVNULL); subprocess.run(["git", "-C", d, "add", "-A"], check=True)
    return d

def check(d, *args, tool=TOOLS + "/privacy_check.py", env=None):
    r = subprocess.run([sys.executable, tool, d, *args], capture_output=True, text=True, env={**os.environ, **(env or {})})
    assert "Traceback" not in r.stderr, r.stderr
    return r.returncode, r.stdout + r.stderr

def png(*parts):
    out = b"\x89PNG\r\n\x1a\n"
    for k, b in [(b"IHDR", bytes(13)), *parts, (b"IEND", b"")]: out += struct.pack(">I", len(b)) + k + b + bytes(4)
    return out
def jpeg(tags, more=b""):
    """a picture with these entries: number -> (type, count, value)"""
    ifd = struct.pack("<H", len(tags)) + b"".join(struct.pack("<HHII", k, *v) for k, v in tags.items()) + bytes(4)
    data = b"Exif\0\0II*\0" + struct.pack("<I", 8) + ifd
    return b"\xff\xd8\xff\xe1" + struct.pack(">H", len(data) + 2) + data + more + b"\xff\xda" + bytes(40)

real = [rnd.randrange(0, 256, 4)] + [rnd.randrange(256) for _ in range(5)]; real[0] |= 4                     # as a maker gives it: neither made up nor a group
P = ["%02X" % x for x in real]; frame = ["%02X" % x for x in (0x90, 0x64, 0x9B)] + P[3:]; blob = bytes(rnd.randrange(256) for _ in range(600))
author = "author" + "@" + "somewhere.net"; person = "some.body%d" % seed + "@" + "mail-house.com"; home = "/ho" + "me/somebody%d/x" % seed; name = "Grandma %d" % seed
half = struct.pack("<2sBBII16sI", b"\xaa\x50", 1, 2, 0x9000, 0x40000, b"nvs", 0)

OFFENDERS = {                                                                                             # what, where, content, what the check says about it
    "an address": ("docs/log.txt", "first line\nport: %s\n" % ":".join(P), "address of a device"),
    "an address with -": ("docs/log.txt", "port: %s\n" % "-".join(P).lower(), "address of a device"),
    "an address in groups": ("docs/log.txt", "%s%s.%s%s.%s%s\n" % tuple(P), "address of a device"),
    "an address as bytes": ("a.c", 'memcpy(mac, "%s", 6);\n' % "".join("\\x" + x for x in P), "address of a device"),
    "an address as numbers": ("a.js", "const mac = [%s];\n" % ", ".join("0x" + x for x in P), "address of a device"),
    "an address in a file's name": ("docs/picpak-original-%s.txt" % "".join(P), "nothing\n", "address of a device"),
    "a frame's address in one piece": ("docs/log.txt", "opened %s at once\n" % "".join(frame), "address of a frame"),
    "a frame's address as two numbers": ("a.js", "if (a === 0x%s && b === 0x%s)\n" % ("".join(frame[:4]), "".join(frame[4:])), "address of a frame"),
    "a frame's address, cut off": ("docs/log.txt", "opened %s" % ":".join(frame[:4]), "address of a frame"),
    "an e-mail address": ("docs/a.md", "ask %s\n" % person, "e-mail address"),
    "a home folder": ("docs/log.txt", "wrote %s\n" % home, "home folder"),
    "a home folder in another name": ("docs/log.txt", "kept in /tmp/work/-ho" + "me-somebody%d-projects/x\n" % seed, "home folder"),
    "a home folder of Windows": ("docs/log.txt", "wrote C:\\Us" + "ers\\somebody%d\\x\n" % seed, "home folder"),
    "the name of a frame": ("docs/log.txt", "status" + ": %s · battery 71 %%\n" % name, "name of a frame"),
    "its name in an answer": ("docs/log.txt", '{"zone":[60],"na' + 'me":"%s","interval":3600}\n' % name, "name of a frame"),
    "its name, one line for each value": ("docs/log.txt", ' "daily_at": 480,\n "na' + 'me": "%s",\n' % name, "name of a frame"),
    "its name as Python prints it": ("docs/log.txt", "{'shuffle': 1, 'na" + "me': '%s'}\n" % name, "name of a frame"),
    "its name as Node.js prints it": ("docs/log.txt", "{ shuffle: 1, na" + "me: '%s' }\n" % name, "name of a frame"),
    "a title in a list of photos": ("docs/log.txt", "{'id': 3, 'ti" + "tle': \"%s's cat\", 'crc': 5}\n" % name, "title of a photo"),
    "a title that is cut off": ("docs/log.txt", '[{"id":3,"ti' + 'tle":"%s and\n' % name, "title of a photo"),
    "a dump": ("docs/log.txt", "".join("%08x: %s\n" % (i * 16, " ".join(blob[i * 16 + k:i * 16 + k + 2].hex() for k in range(0, 16, 2))) for i in range(8)), "a dump"),
    "a dump without places": ("docs/log.txt", "\n".join(blob[i:i + 30].hex() for i in range(0, 600, 30)) + "\n", "a dump"),
    "coded data": ("docs/a.txt", base64.b64encode(blob).decode() + "\n", "coded data"),
    "a partition table as coded data": ("web/picpak.html", "<script>%s</script>" % base64.b64encode(half + blob).decode(), "partition table"),
    "a partition table": ("fw/prebuilt/picpak_family.bin", blob + b"\0" + half + b"\0", "partition table"),
    "settings of the original": ("fw/prebuilt/picpak_family.bin", b"\0" + blob + b"\xfe\xff\xff\xff\5\0\0\0\xfe" + b"\xff" * 19 + bytes(4), "settings of the original"),
    "another program": ("fw/prebuilt/picpak_family.bin", b"\xe9" + bytes(31) + b"\x32\x54\xcd\xab" + bytes(12) + b"1.0".ljust(32, b"\0") + b"another".ljust(32, b"\0"), "not ours"),
    "a program with a home folder": ("fw/prebuilt/picpak_family.bin", b"\0" + home.encode() + b"\0", "home folder"),
    "a whole flash": ("fw/prebuilt/picpak_family.bin", bytes(16 << 20), "flash image"),
    "an unknown binary file": ("docs/slot.bin", b"\0" + blob, "binary file that nobody"),
    "a packed file": ("docs/logs.gz", b"\x1f\x8b\x08\0" + blob, "binary file that nobody"),
    "a photo": ("docs/room.jpg", jpeg({}), "picture that nobody"),
    "a photo with a place": ("web/test/fixtures/a.jpg", jpeg({0x112: (3, 1, 1), 0x8825: (4, 1, 8)}), "names a place"),
    "a photo with a camera": ("web/test/fixtures/a.jpg", jpeg({0x110: (2, 4, 0)}), "names the camera"),
    "a photo with something else": ("web/test/fixtures/a.jpg", jpeg({0x927c: (7, 4, 0)}), "names something"),
    "a photo that is damaged": ("web/test/fixtures/a.jpg", jpeg({})[:16], "cannot be read"),
    "a photo with a description": ("web/test/fixtures/a.jpg", jpeg({}, b"\xff\xe1\0\x20http://ns.adobe.com/xap/1.0/\0"), "description"),
    "a photo with a remark": ("web/test/fixtures/a.jpg", jpeg({}, b"\xff\xfe\0\4ab"), "with a text"),
    "a picture with a text": ("docs/images/a.png", png((b"tEXt", b"Author\0x")), "with a text"),
    "a photo in a web format": ("web/test/fixtures/a.webp", b"RIFF\0\0\0\0WEBPEXIF" + jpeg({0x8825: (4, 1, 8)})[12:], "names a place"),
    "the file that names the frame": ("test-frame.local", "nothing", "the owner's"),
    "a photo of the owner": ("owner-photos/1.txt", "nothing", "the owner's"),
}
FINE = {"docs/a.md": "02:00:00:00:00:09, 00:00:5E:00:53:01, ff:ff:ff:ff:ff:ff, 2026-12-24 10:11:12, %s, you@example.org, git@github.com:ACCOUNT/x.git\nsha256 %s, build 1bf694715a9c\n" % (author, blob[:32].hex()),
        "web/picpak.html": "<script>%s</script>Some Author <%s>" % (base64.b64encode(blob).decode(), author), "docs/images/a.png": png((b"IDAT", blob)),
        "web/test/fixtures/a.jpg": jpeg({0x112: (3, 1, 6), 0x132: (2, 20, 0)}), "fw/prebuilt/picpak_family.bin": b"\xe9" + bytes(31) + b"\x32\x54\xcd\xab" + bytes(12) + b"1.4.0".ljust(32, b"\0") + b"picpak_family\0",
        "docs/log.txt": "status: Frame · battery 80 %\nstatus: (its name) · battery 80 %\n{\"name\":\"\",\"title\":\"(a title)\"} name: 'AssertionError'\nopened 90:64:9B:xx:xx:xx, picpak-original-90649Bxxxxxx.bin\n"}
secrets = ["".join(P), ":".join(P), "-".join(P), "".join(frame), ":".join(frame), person, "somebody%d" % seed, name]

try:
    code, out = check(project(FINE)); assert code == 0, out
    for what, (f, content, say) in OFFENDERS.items():
        code, out = check(project({**FINE, f: content}))
        assert code == 1 and say in out and out.count("\n") >= 3, "%s: exit %d\n%s" % (what, code, out)
        for s in secrets: assert s.lower() not in out.lower(), "%s: the check repeats it\n%s" % (what, out)
    print("%d things that must not be there: each is found, none is repeated" % len(OFFENDERS))

    log = [w for w in OFFENDERS if re.match("an address$|an address with -|a frame's address in one|a home folder($| in)|the name of|its name|a title", w)]; assert len(log) == 12, log       # what mask.py promises
    for what in log:
        r = subprocess.run([sys.executable, TOOLS + "/mask.py"], input="frame %s\n" % ":".join(frame) + OFFENDERS[what][1], capture_output=True, text=True); assert r.returncode == 0, r.stderr
        code, out = check(project({"docs/log.txt": r.stdout})); assert code == 0, "%s: still there after mask.py: %s\n%s" % (what, r.stdout, out)
        for s in secrets: assert s.lower() not in r.stdout.lower(), what
    here = {"LOGNAME": "somebody%d" % seed}; text = "%s@x:~$ ls\nfor %s on %s, someone\n" % (here["LOGNAME"], here["LOGNAME"].upper(), socket.gethostname())
    code, out = check(project({"docs/log.txt": text}), env=here); assert code == 1 and "docs/log.txt:1: the name of this account" in out and "docs/log.txt:2: the name of this account" in out, out
    r = subprocess.run([sys.executable, TOOLS + "/mask.py"], input=text, capture_output=True, text=True, env={**os.environ, **here}); assert r.stdout.startswith("user@x:~$ ls\nfor user on ") and r.stdout.endswith(", someone\n"), r.stderr
    code, out = check(project({"docs/log.txt": r.stdout}), env=here); assert code == 0, "the names of this account and this computer are still there after mask.py\n" + out
    for name in "picpak-original-%s-0123456789abcdef.bin", "picpak-before-repair-%s-0123456789abcdef.bin":      # the files that the installer page saves. Nothing else in such a line says that this is an address
        r = subprocess.run([sys.executable, TOOLS + "/mask.py"], input="saved %s\n" % name % "".join(P), capture_output=True, text=True); assert "".join(P[3:]).lower() not in r.stdout.lower() and "0123456789abcdef.bin" in r.stdout, name
    print("%d of them can get into a log, and the names of the account and the computer: mask.py takes each of them out" % len(log))

    bad = OFFENDERS["an address"][1]; listed = tmp + "/listed/tools"; os.makedirs(listed); shutil.copy(TOOLS + "/privacy_check.py", listed)
    d = project({f: bad for f in ("SECRET.md", "OWN9_NOTES.md", "docs/NEEDS.md")}); code, out = check(d, tool=listed + "/privacy_check.py"); assert code == 1 and "3 of them" in out, "without a list there are no exceptions: " + out
    with open(listed + "/not_public.txt", "w") as h: h.write("# a remark\n!SECRET.md\n!OWN*_NOTES.md\n!docs/NEEDS.md\ndocs/WORK.md\n")
    code, out = check(d, tool=listed + "/privacy_check.py"); assert code == 0 and "Not looked at: 3 documents of the owner" in out and "NEEDS" not in out, out
    code, out = check(d, "--no-exceptions", tool=listed + "/privacy_check.py"); assert code == 1 and "3 of them" in out, out
    for f in ("docs/SECRET.md", "MY_SECRET.md", "docs/NEED.md", "docs/WORK.md"): code, out = check(project({f: bad}), tool=listed + "/privacy_check.py"); assert code == 1, f
    code, out = check(project({}), "--known-frame", tool=listed + "/privacy_check.py"); assert code == 2 and "test-frame.local" in out, "nobody could look for the address: %d %s" % (code, out)

    d = project({"docs/log.txt": bad}); open(d + "/docs/log.txt", "w").write("masked\n")
    code, out = check(d); assert code == 1 and "docs/log.txt" in out, "git still has the old text: " + out
    os.unlink(d + "/docs/log.txt"); code, out = check(d); assert code == 1 and "docs/log.txt" in out, "deleted here, but not in git: " + out
    d = project({}); open(d + "/new.txt", "w").write(bad); code, out = check(d); assert code == 1 and "new.txt" in out, "a new file: " + out
    d = project({}); os.mkdir(d + "/ignored"); open(d + "/ignored/x.txt", "w").write(bad); code, out = check(d); assert code == 0, "an ignored file: " + out
    print("only the owner's documents are left out; what git has, what is here and what is new are looked at, what git ignores is not")

    os.makedirs(tmp + "/none"); code, out = check(tmp + "/none"); assert code == 2, "no checkout: %d %s" % (code, out)
    subprocess.run(["git", "init", "-q", tmp + "/none"], stderr=subprocess.DEVNULL); code, out = check(tmp + "/none"); assert code == 2, "an empty one: %d %s" % (code, out)

    own = tmp + "/own"; os.makedirs(own + "/tools"); shutil.copy(TOOLS + "/privacy_check.py", own + "/tools"); tool = own + "/tools/privacy_check.py"
    os.makedirs(own + "/owner-photos/At the lake"); open(own + "/owner-photos/At the lake/Aunt M.jpg", "w").close()
    os.makedirs(own + "/owner-photos-2/left")                                           # tests/owner.py gives these names, and nobody else
    for name in ("000.bin", "frame.json", "left/0a1b2c3d.bin", "left/0a1b2c3d.json"): open(own + "/owner-photos-2/" + name, "w").close()
    os.makedirs(own + "/backups/1"); open(own + "/backups/1/progress.log", "w").close()   # so do the tools that made the first copy of a frame
    open(own + "/test-frame.local", "w").write("mac = %s\n" % ":".join(P))
    code, out = check(project({}), "--known-frame", tool=tool); assert code == 0, out
    code, out = check(project({"tests/owner.py": "frame.json 000.bin 0a1b2c3d.bin 0a1b2c3d.json\n", "docs/log.txt": "908 progress.log\n"}), tool=tool); assert code == 0, "names that the project gives itself: " + out
    for what, f, b, say in (("a photo's name", "docs/log.txt", "sent aunt m.jpg\n", "owner's folders"), ("a folder's name", "docs/log.txt", "from At the lake/1\n", "owner's folders"),
                            ("the address in one piece", "docs/log.txt", "opened %s\n" % "".join(P), "of the test frame"), ("its second half", "docs/log.txt", "frame %s\n" % ":".join(P[3:]), "second half"),
                            ("backwards", "docs/log.txt", "word %s\n" % "".join(P[::-1]), "of the test frame"), ("as bytes", "fw/prebuilt/picpak_family.bin", blob + bytes(real) + b"\0", "as bytes"),
                            ("as bytes in coded data", "web/picpak.html", "<script>%s</script>" % base64.b64encode(blob + bytes(real) + blob).decode(), "as bytes")):
        d = project({f: b}); code, out = check(d, tool=tool); assert code == 1 and say in out, "%s: exit %d\n%s" % (what, code, out)
        for s in secrets: assert s.lower() not in out.lower(), out
    open(own + "/test-frame.local", "w").write("mac = here\n"); code, out = check(project({}), tool=tool); assert code == 2, "a file that names no address: %d %s" % (code, out)
    print("with the owner's things beside it: the names of the files, and the address of the test frame however it is written")
except AssertionError: print("seed %d" % seed); raise
finally: shutil.rmtree(tmp)
print("PASS privacy")
