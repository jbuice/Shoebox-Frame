#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Takes out of logs and notes what belongs to one real frame, to its owner, or to this computer.

  mask.py FILE ...     changes these files and says what it has changed
  COMMAND | mask.py    the same, line by line: every log of a test goes through it before it is written

  the address of a real frame, with : or - or nothing    90:64:9B:xx:xx:xx: what is left names only the maker. Made-up addresses (02:...) stay
  the checksum of somebody's copy of the original        its first 8 digits
  the name that the owner has given the frame            (its name): in the page's line about it, and in what the frame has answered (JSON, or as Python and Node.js print it)
  the titles of photos there                             (a title)
  home folders; the names of this account and computer   ~, user, computer. In lists of files every account

Times, voltages and counts stay. They are what the logs are there for, and they say nothing about anybody. tools/privacy_check.py looks for what this has missed."""
import getpass, os, re, socket, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ttycheck

ADDRESS = re.compile(r"(?<![0-9A-Fa-f:-])[0-9A-Fa-f]{2}(?:([:-])[0-9A-Fa-f]{2})(?:\1[0-9A-Fa-f]{2}){4}(?![0-9A-Fa-f]|[:-][0-9A-Fa-f])")
FOLDER = re.compile(r"((?:picpak-(?:original|before-repair)-|backups/))([0-9A-Fa-f]{12})(?![0-9A-Fa-f])")
COPY = re.compile(r"(?:\"sha256\": \"|\bbackup )([0-9a-f]{64})\b|\b([0-9a-f]{64})(?=  \S*stock_backup)")
NAME = re.compile(r"(status: (?:TEST SOFTWARE · )?)(?!Frame ·|Keep me ·|Test |TEST )[^·]+(?= · battery)")
ANSWER = re.compile(r"""((?<![\w.$-])["']?(name|title)["']?\s*:\s*)(?!["']\w*Error\b)(?:"(?:[^"\\\n]|\\.)+(?:"|$)|'(?:[^'\\\n]|\\.)+(?:'|$))""", re.M)          # also one that is cut off at the end of the line
LIST = re.compile(r"^([-dl][-rwxsStT]{9}[.+]? +\d+ )\w+ \w+(?= )", re.M)
HOME = re.compile(r"/(?:home|Users)/[A-Za-z0-9._-]+|-home-[A-Za-z0-9._]+")
digits = lambda a: re.sub(r"[^0-9A-Fa-f]", "", a)
HERE = [(what, re.compile(r"(?<![A-Za-z0-9])%s(?![A-Za-z0-9])" % re.escape(n), re.I)) for what, n in (("user", getpass.getuser()), ("computer", socket.gethostname().split(".")[0]))
        if len(n) > 3 and n.lower() not in ("root", "user", "runner", "build", "localhost", "ubuntu", "debian")]          # a word that says nothing stays
real = lambda a: not int(digits(a)[:2], 16) & 3 and set(digits(a)) not in ({"0"}, {"F"}, {"f"})          # as in ttycheck: bit 1 says "made up", bit 0 "a group"

class Mask:
    def __init__(self): self.addresses, self.copies = {digits(a).upper() for a in [ttycheck.allowed()] if a}, set()
    def learn(self, text):
        self.addresses |= {digits(m[0]).upper() for m in ADDRESS.finditer(text) if real(m[0])} | {m[2].upper() for m in FOLDER.finditer(text) if real(m[2])}
        self.copies |= {m[1] or m[2] for m in COPY.finditer(text)}
    def __call__(self, text):
        """-> the text without all that"""
        self.learn(text)
        text = ADDRESS.sub(lambda m: m[0][:8] + (m[1] + "xx") * 3 if real(m[0]) else m[0], text)
        for a in self.addresses:                               # without colons, and what is left of one at the end of a line that was cut off
            for sep in ("", ":", "-"):
                whole = sep.join(a[i:i + 2] for i in range(0, 12, 2)); maker = 6 + 2 * len(sep)
                for n in range(len(whole), maker + len(sep), -1):
                    text = re.sub(r"(?<![0-9A-Fa-f])%s(?![0-9A-Fa-f])" % re.escape(whole[:n]), lambda m: m[0][:maker] + re.sub("[0-9A-Fa-f]", "x", m[0][maker:]), text, flags=re.I)
        for c in self.copies: text = text.replace(c, c[:8] + "...")
        text = HOME.sub("~", LIST.sub(r"\1user user", ANSWER.sub(lambda m: m[1] + ('"(its name)"' if m[2] == "name" else '"(a title)"'), NAME.sub(r"\1(its name)", text))))
        for what, name in HERE: text = name.sub(what, text)
        return text

if __name__ == "__main__":
    mask, files = Mask(), sys.argv[1:]
    if files in (["-h"], ["--help"]): sys.exit(__doc__)
    if not files:
        for line in iter(sys.stdin.readline, ""): sys.stdout.write(mask(line)); sys.stdout.flush()
        sys.exit()
    texts = {}
    for f in files:
        with open(f, encoding="utf-8", newline="") as h: texts[f] = h.read()
    for t in texts.values(): mask.learn(t)                     # what one file spells out may be written differently in another one
    lines = changed = 0
    for f, was in texts.items():
        now = mask(was)
        if now == was: continue
        with open(f, "w", encoding="utf-8", newline="") as h: h.write(now)
        n = sum(a != b for a, b in zip(was.split("\n"), now.split("\n"))); lines += n; changed += 1; print("%s: %d line%s" % (f, n, "s" * (n > 1)))
    print("%d lines in %d of %d files" % (lines, changed, len(files)))
