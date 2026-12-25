#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""tools/privacy_check.py finds what must not be in the project, and lets pass what is made up. What looks real here is made by chance while this runs, so nothing of it is in this file."""
import base64, os, random, subprocess, sys, tempfile
TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../tools/privacy_check.py")
P = ["%02X" % (random.randrange(64) * 4 | 4)] + ["%02X" % random.randrange(256) for _ in range(5)]; table = b"\xaa\x50\1\2\0\x90\0\0\0\0\4\0nvs" + bytes(17)
BAD = {"an address": ("docs/a.txt", ":".join(P)), "with -": ("a.c", "x %s y" % "-".join(P).lower()), "in one piece": ("docs/picpak-original-%s.txt" % "".join(P), "x"),
       "an e-mail address": ("a.md", "ask some.body" + "@" + "mail-house.com"), "a home folder": ("a.txt", "in /ho" + "me/somebody/x"), "a picture": ("docs/a.png", b"\x89PNG\r\n\x1a\n\0"),
       "a flash image": ("web/assets/heic.wasm", bytes(99) + table), "coded": ("web/install.html", "'%s'" % base64.b64encode(bytes(300) + table + bytes(99)).decode()), "never": ("backups/x", "x")}
GOOD = {"README.md": "A frame says 02:00:00:00:00:01 and 90:64:9B:xx:xx:xx. Mail: a@example.com, in ~/x", "docs/images/a.png": b"\x89PNG\r\n\x1a\n\0", "X_BRIEF.md": ":".join(P)}
def check(files):
    with tempfile.TemporaryDirectory() as d:
        for f, b in files.items():
            os.makedirs(os.path.dirname(os.path.join(d, f)) or d, exist_ok=True)
            with open(os.path.join(d, f), "wb") as h: h.write(b.encode() if isinstance(b, str) else b)
        subprocess.run(["git", "init", "-q", d], check=True); r = subprocess.run([sys.executable, TOOL, d], capture_output=True, text=True); assert not r.stderr, r.stderr
        return r.returncode, r.stdout
assert check(GOOD)[0] == 0, check(GOOD)
for what, (f, b) in BAD.items():
    rc, said = check({**GOOD, f: b}); assert rc == 1, "not found: " + what; assert ":".join(P) not in said and "".join(P) not in said, "it repeats " + what
print("privacy check ok: %d things found, and nothing else" % len(BAD))
