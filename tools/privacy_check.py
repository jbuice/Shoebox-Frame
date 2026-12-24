#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Is there anything in the project that belongs to a real frame, to its owner or to somebody's computer? Says where, and exits 1 if so, 2 if it could not look.

  privacy_check.py [FOLDER]     all files that git has or would take, in this project or in another checkout
  --no-exceptions               the owner's own documents too, the ones with ! in tools/not_public.txt: for the copy that is published, tools/public_copy.sh
  --known-frame                 not without test-frame.local: the address of the test frame has to be looked for, too. For everything that is published

It looks for: addresses (MAC) of real devices, however they are spelled; flash images, parts of them and dumps; pictures with camera data, a place or a text; every
picture and every binary file that is not on the lists below; the names of files in the owner's folders; the name of a real frame, and titles of photos; e-mail addresses; home folders,
and the names of this account and this computer. It does not repeat what it finds: its own output ends up in logs.
tools/mask.py takes such things out. The two share no patterns, so that each notices what the other has missed."""
import base64, fnmatch, getpass, glob, os, re, socket, struct, subprocess, sys

LISTED = os.path.join(os.path.dirname(os.path.realpath(__file__)), "not_public.txt")    # its lines with ! are the only exceptions. A public copy does not have that file
PICTURES = ["docs/images/*.png", "docs/screenshots/*.png", "web/test/fixtures/*"]      # made by programs, of the free pictures named in THIRD_PARTY.md
BINARY = ["fw/prebuilt/picpak_family.bin", "web/assets/heic.wasm", "web/assets/yunet.bin", "web/test/fixtures/face.rgba.z"]
PAGES = ["web/picpak.html", "web/install.html"]                                        # built from the other files, with coded data in them
AUTHORS = ["licenses/NOTICES.txt", "fw/main/font8x8.h"]                                # the addresses of authors that belong to their licences
NEVER = ["test-frame.local", "backups/*", "owner-photos*", "review*", "chain*", "*.log"]     # not in git, whatever is in them

MADE_UP = re.compile(r"020000.{6}|00005E0053..|01005E0000..|(00){6}|(FF){6}", re.I)     # of simulated frames (given by no maker), for documents (RFC 7042), of groups
MAKER = "90649B"                    # the first half of a frame's address. Alone it names the maker; with one more digit it is somebody's frame
HEX = r"[0-9A-Fa-f]"
ADDRESS = [re.compile(p) for p in (
    r"(?<![0-9A-Za-z:-])(%s{2}(?:([:-])%s{2})(?:\2%s{2}){4})(?![0-9A-Fa-f]|[:-]%s)" % ((HEX,) * 4),                   # with : or - between
    r"(?<!%s)(%s{4}(?:\.%s{4}){2})(?!\.?%s)" % ((HEX,) * 4),                                                         # in three groups
    r"(?<!\\x..)((?:\\x%s{2}){6})(?!\\x)" % HEX, r"[\[({]\s*((?:0x%s{1,2}\s*,\s*){5}0x%s{1,2})\s*[\])}]" % (HEX, HEX),  # as bytes in a program
    r"(?i)(?:backups/|original-|\bmac\b\W{0,4}|serial\W{0,4}|address\W{0,4})(?-i:(%s{12}))(?!%s)" % (HEX, HEX))]    # without anything between, where one is expected
EMAIL = re.compile(r"(?<![A-Za-z0-9._%+-])(?!git@)[A-Za-z0-9._%+-]+@((?:[A-Za-z0-9-]+\.)+[A-Za-z]{2,})")
HOME = re.compile(r"(?:/home/|/Users/|[A-Z]:\\{1,2}Users\\{1,2}|-home-)[A-Za-z0-9]")
STATUS = re.compile(r"status: (?:TEST SOFTWARE · )?(?!Frame ·|Keep me ·|Test |TEST |\(its name\))[^·\n]+ · battery")   # the page's line about a frame begins with its name
SAID = re.compile(r"""(?:\A|[^\w.$-])(?:name|title)["']? ?: ?["'](?!["']|\w*Error\b|\(its name\)|\(a title\)|$)""", re.M)       # in docs/, where the logs are: what a frame has answered to a program
DUMP = re.compile(r"(?m)(?:^[ \t]*(?:0x)?%s{4,8}:?[ \t]+(?:%s{2,8}[ \t|]+){4,}.*\n?){4}|(?:(?:0x|\\x)?%s{2}[ \t\r\n,:]{0,3}){256}" % ((HEX,) * 3))
CODED = re.compile(r"[A-Za-z0-9+/]{400,}={0,2}")

TABLE = re.compile(rb"\xaa\x50[\0\1].\0[\0\x10\x20\x30\x40\x50\x60\x70\x80\x90\xa0\xb0\xc0\xd0\xe0\xf0].\0.{4}[ -~]{2}", re.S)      # an entry of the partition table
SETTINGS = re.compile(rb"[\xfe\xfc\xf8]\xff\xff\xff.{4}[\xfe\xff]\xff{19}", re.S)                                                    # the head of a page of the original's settings
PROGRAM = re.compile(rb"\x32\x54\xcd\xab.{12}.{32}([^\0]*)\0", re.S)                                                                 # a program says its name
PLAIN = {0x100, 0x101, 0x102, 0x103, 0x106, 0x112, 0x115, 0x11a, 0x11b, 0x128, 0x132, 0x213, 0x8769, 0x9000, 0x9003, 0x9004, 0x9101, 0xa000, 0xa001, 0xa002, 0xa003}   # size, way up, time
TELLING = {0x10e: "a text", 0x10f: "the maker of the camera", 0x110: "the camera", 0x13b: "a name", 0x8825: "a place", 0xa430: "a name", 0xa431: "the number of the camera", 0xa434: "the lens"}

def exif(b):
    """-> what the picture says besides its size, its time and which way is up"""
    e = "<" if b[:1] == b"I" else ">"; todo, seen, out = [struct.unpack_from(e + "I", b, 4)[0]], set(), set()
    while todo:
        at = todo.pop()
        if at in seen: continue
        seen.add(at)
        for i in range(struct.unpack_from(e + "H", b, at)[0]):
            tag, _, _, v = struct.unpack_from(e + "HHII", b, at + 2 + 12 * i)
            if tag not in PLAIN: out.add(TELLING.get(tag, "something (%#x)" % tag))
            if tag == 0x8769: todo.append(v)
    return out

def binary(b):
    """-> what a file or a piece of coded data gives away, whatever its name is"""
    for m in PROGRAM.finditer(b):
        if m[1] != b"picpak_family": yield "a program that is not ours"
    if TABLE.search(b): yield "a partition table: part of a flash image"
    if SETTINGS.search(b): yield "settings of the original software: part of a flash image"
    if len(b) >= 0x400000: yield "%d MiB: a flash image?" % (len(b) >> 20)
    for m in re.finditer(rb"II\*\0|MM\0\*", b):
        try: yield from ("a picture that names " + x for x in exif(b[m.start():m.start() + 0x20000]))
        except struct.error: yield "a picture with data that cannot be read"
    if re.search(rb"ns\.adobe\.com/xap|<x:xmpmeta|Photoshop 3\.0\0", b): yield "a picture with a description (XMP, IPTC)"
    if b[:3] == b"\xff\xd8\xff" and b"\xff\xfe" in b[:b.find(b"\xff\xda")] or b[:8] == PNG and {b"tEXt", b"iTXt", b"zTXt", b"eXIf"} & set(chunks(b)): yield "a picture with a text"
    if re.search(rb"/home/[a-z]|/Users/[A-Za-z]|\\Users\\", b): yield "a home folder"

PNG = b"\x89PNG\r\n\x1a\n"
def chunks(png):
    at = 8
    while at + 8 <= len(png): yield png[at + 4:at + 8]; at += 12 + struct.unpack_from(">I", png, at)[0]

def stop(text): print("privacy: " + text, file=sys.stderr); sys.exit(2)
def owners():
    try:
        with open(LISTED, encoding="utf-8") as h: return [l[1:].strip() for l in h if l.startswith("!")]
    except FileNotFoundError: return []
def git(folder, *args):
    r = subprocess.run(["git", "-C", folder, *args], capture_output=True)
    if r.returncode: stop("%s: git cannot say what is in it" % folder)
    return r.stdout

class Check:
    def __init__(self, folder, exceptions=True):
        names = lambda *args: [f for f in git(folder, *args, "-z").decode().split("\0") if f]
        self.folder, self.known = folder, set(names("ls-files"))
        self.files = sorted(self.known | set(names("ls-files", "-o", "--exclude-standard")))                 # also what the next "git add" would take: new logs
        self.changed = set(names("diff", "--name-only", "--relative"))                                       # what git has is what will be published
        if not self.known: stop("%s: there is nothing in it" % folder)
        self.skipped = [f for f in self.files if exceptions and self.among(f, owners())]
        self.authors = {m[0].lower() for f in self.files if f in AUTHORS for b in self.versions(f) for m in EMAIL.finditer(b.decode("utf-8", "replace"))}
        self.words = [("the name of this " + what, w) for what, w in (("account", getpass.getuser()), ("computer", socket.gethostname().split(".")[0]))
                      if len(w) > 3 and w.lower() not in ("root", "user", "runner", "build", "localhost", "ubuntu", "debian")]
        here = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))                                 # the owner's things are beside this tool, not in a copy
        try:
            with open(os.path.join(here, "test-frame.local"), encoding="utf-8") as h: self.unit = "".join(re.findall(r"(?m)^mac\s*=\s*(\S+)", h.read())).replace(":", "").upper()
        except FileNotFoundError: self.unit = None
        if self.unit is not None and not re.fullmatch(HEX + "{12}", self.unit): stop("test-frame.local does not name one address")
        self.owned = {n for d in ["backups"] + glob.glob("owner-photos*", root_dir=here) for _, folders, names in os.walk(os.path.join(here, d)) for n in folders + names
                      if len(n) > 5 and not re.fullmatch(r"stock_backup.*|SHA256SUMS.*|README.*|[a-z]+\.log|frame\.json|\d{3}\.bin|[0-9a-f]{8}\.(bin|json)", n)}      # these names the project gives itself, the last ones with tests/owner.py
        self.owned_re = re.compile(r"(?<![\w-])(?:%s)(?!\w)" % "|".join(map(re.escape, sorted(self.owned))), re.I) if self.owned else None

    among = staticmethod(lambda f, patterns: any(fnmatch.fnmatchcase(f, p) for p in patterns))
    def versions(self, f):
        """-> the file as it is here, and as git has it if that is not the same"""
        path = os.path.join(self.folder, f); out = []
        if os.path.islink(path): out.append(os.readlink(path).encode())
        elif os.path.exists(path):
            try:
                with open(path, "rb") as h: out.append(h.read())
            except OSError as e: stop("%s: cannot be read (%s)" % (f, e.strerror))
        if f in self.changed: out.append(git(self.folder, "show", ":./" + f))
        return out or stop("%s: has gone" % f)

    def coded(self, f, line, b):
        """the bytes themselves: only the address in test-frame.local can be recognised among them"""
        for x in set(binary(b)): yield line, x
        if self.unit and any(x in b for x in (bytes.fromhex(self.unit), bytes.fromhex(self.unit)[::-1])): yield line, "the address of the test frame, as bytes"

    def text(self, f, t):
        at = lambda m: t.count("\n", 0, m.start()) + 1
        for p in ADDRESS:
            for m in p.finditer(t):
                d = re.sub(r"0x|\\x|[^0-9A-Fa-f]", "", m[1])
                if not MADE_UP.fullmatch(d): yield at(m), "the address of a device"
        for n, line in enumerate(t.split("\n"), 1):                                    # any other spelling: as two numbers, in pieces, with quotes between
            plain = re.sub(r"0x|\\x|[^0-9A-Za-z]", "", line).upper()
            if re.search(MAKER + HEX, plain): yield n, "the address of a frame"
            if self.unit and (self.unit in plain or bytes.fromhex(self.unit)[::-1].hex().upper() in plain): yield n, "the address of the test frame"
            if self.unit and self.unit[6:] in plain and not re.search("%s{16}" % HEX, line): yield n, "the second half of the test frame's address"
        for m in EMAIL.finditer(t):
            if m[0].lower() not in self.authors and not re.search(r"(^|\.)(example(\.\w+)?|invalid|test|localhost)$", m[1].lower()): yield at(m), "an e-mail address"
        for m in HOME.finditer(t): yield at(m), "a home folder"
        for what, w in self.words:
            for m in re.finditer(r"(?<![A-Za-z0-9])%s(?![A-Za-z0-9])" % re.escape(w), t, re.I): yield at(m), what
        for m in STATUS.finditer(t): yield at(m), "the name of a frame"
        for m in SAID.finditer(t) if f.startswith("docs/") else (): yield at(m), "the name of a frame, or the title of a photo"
        for m in self.owned_re.finditer(t) if self.owned_re else (): yield at(m), "the name of a file in the owner's folders"
        for m in DUMP.finditer(t):
            if len(set(m[0])) > 8: yield at(m), "a dump"                               # not a row of zeros, or of A in coded data
        for m in CODED.finditer(t):
            if f not in PAGES: yield at(m), "a long piece of coded data"
            yield from self.coded(f, at(m), base64.b64decode(m[0][:len(m[0]) // 4 * 4]))

    def one(self, f):
        if self.among(f, NEVER): yield 0, "this file is the owner's, or not for others"
        yield from self.text(f, f)                                                     # its name says something too
        for b in self.versions(f):
            try: t = None if b"\0" in b else b.decode("utf-8")
            except UnicodeDecodeError: t = None
            if t is not None: yield from self.text(f, t); continue
            picture = b[:3] == b"\xff\xd8\xff" or b[:8] == PNG or b[4:8] == b"ftyp" or b[8:12] == b"WEBP" or b[:4] in (b"GIF8", b"II*\0", b"MM\0*") or b[:2] == b"BM"
            if not self.among(f, PICTURES if picture else BINARY): yield 0, "%s that nobody has put on the list in this tool" % ("a picture" if picture else "a binary file")
            yield from self.coded(f, 0, b)

    def run(self): return [(f, n, x) for f in self.files if f not in self.skipped for n, x in sorted(set(self.one(f)))]

if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if a not in ("--no-exceptions", "--known-frame")]
    if len(args) > 1 or any(a.startswith("-") for a in args): sys.exit(__doc__)
    c = Check(args[0] if args else os.path.dirname(os.path.dirname(os.path.realpath(__file__))), "--no-exceptions" not in sys.argv)
    if "--known-frame" in sys.argv and not c.unit: stop("there is no test-frame.local here, so nobody can look for the address of the test frame. If this computer has none: --no-test-frame")
    files = {}
    for f, n, x in c.run(): files.setdefault(f, []).append((":%d" % n if n else "") + ": " + x)
    for f, lines in files.items():
        name = re.sub(r"%s{2}([:-]?%s{2}){5}" % (HEX, HEX), "(an address)", f)
        for x in lines[:5] + [": and %d more" % (len(lines) - 5)] * (len(lines) > 5): print(name + x)
    print("privacy: %d files, %d of them with something that does not belong there. Not looked at: %s" % (len(c.files) - len(c.skipped), len(files),
          "%d documents of the owner, the lines with ! in tools/not_public.txt" % len(c.skipped) if c.skipped else "none"))          # not by name: this goes into a log that is published, and they are not
    print("privacy: the address in test-frame.local was%s looked for, and %d names of files in the owner's folders" % ("" if c.unit else " not (no such file here)", len(c.owned)))
    sys.exit(1 if files else 0)
