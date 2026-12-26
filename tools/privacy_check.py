#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Is there anything in the project that belongs to a real frame, to its owner or to somebody's computer? Says where, and exits 1 if so: privacy_check.py [FOLDER]

It looks at every file that git has or would take, for: the address (MAC) of a real device, in any usual spelling; flash images and parts of them; every picture and binary file that is
not on the lists below; the names of files in the owner's folders; e-mail addresses; home folders, and the names of this account and this computer. It does not repeat what it finds."""
import base64, fnmatch, getpass, glob, os, re, socket, subprocess, sys

OWNERS = ["*BRIEF*.md"]                                                                # the owner's own documents, which name the test frame. Never part of a release
PICTURES = ["docs/images/*.png", "docs/screenshots/*.png", "web/test/fixtures/*"]      # made by programs, of the free pictures named in THIRD_PARTY.md
BINARY = ["fw/prebuilt/picpak_family.bin", "fw/prebuilt/bootloader.bin", "fw/prebuilt/partition-table.bin", "web/assets/heic.wasm", "web/assets/yunet.bin"]
PAGES = ["web/picpak.html", "web/install.html"]                                        # with coded data in them
AUTHORS = ["licenses/NOTICES.txt", "fw/main/font8x8.h"]                                # the addresses of authors that belong to their licences
NEVER = ["test-frame.local", "backups/*", "owner-photos*", "review*", "chain*", "*.log"]
MADE_UP = re.compile(r"020000.{6}|00005E0053..|01005E0000..|(00){6}|(FF){6}", re.I)     # of simulated frames, for documents (RFC 7042), of groups
ADDRESS = [re.compile(p) for p in (r"(?<![0-9A-Za-z:-])([0-9A-Fa-f]{2}(?:([:-])[0-9A-Fa-f]{2})(?:\2[0-9A-Fa-f]{2}){4})(?![0-9A-Fa-f]|[:-][0-9A-Fa-f])",
    r"(?i)(?:backups/|original-|\bmac\b\W{0,4}|serial\W{0,4}|address\W{0,4})(?-i:([0-9A-Fa-f]{12}))(?![0-9A-Fa-f])")]
EMAIL = re.compile(r"(?<![A-Za-z0-9._%+-])(?!git@)[A-Za-z0-9._%+-]+@((?:[A-Za-z0-9-]+\.)+[A-Za-z]{2,})")
HOME = re.compile(r"(?:/home/|/Users/|[A-Z]:\\{1,2}Users\\{1,2}|-home-)[A-Za-z0-9]")
FLASH = re.compile(rb"\xaa\x50[\0\1].\0[\0-\xff].\0.{4}[ -~]{2}|\x32\x54\xcd\xab.{12}.{32}(?!picpak_family\0)", re.S)       # an entry of a partition table; a program that is not ours
CODED = re.compile(r"[A-Za-z0-9+/]{400,}={0,2}")
matches = lambda f, patterns: any(fnmatch.fnmatchcase(f, p) for p in patterns)

def main(folder, here):
    git = lambda *a: subprocess.run(["git", "-C", folder, *a], capture_output=True, check=True).stdout.decode()
    files = sorted(f for f in set(git("ls-files", "-co", "--exclude-standard", "-z").split("\0")) if f and os.path.exists(os.path.join(folder, f)))
    try: unit = re.search(r"(?m)^mac\s*=\s*(\S+)", open(os.path.join(here, "test-frame.local")).read())[1].replace(":", "").upper()
    except (OSError, TypeError): unit = None
    owned = {n for d in ["backups"] + glob.glob("owner-photos*", root_dir=here) for _, folders, names in os.walk(os.path.join(here, d)) for n in folders + names
             if len(n) > 5 and not re.fullmatch(r"stock_backup.*|SHA256SUMS.*|README.*|[a-z]+\.log|frame\.json|\d{3}\.bin|[0-9a-f]{8}\.(bin|json)", n)}
    words = [w for w in (getpass.getuser(), socket.gethostname().split(".")[0]) if len(w) > 3 and w.lower() not in ("root", "user", "runner", "build", "localhost", "ubuntu", "debian")]
    names = re.compile(r"(?<![\w-])(?:%s)(?!\w)" % "|".join(map(re.escape, sorted(owned) + words)), re.I) if owned or words else None
    read = lambda f: open(os.path.join(folder, f), "rb").read()
    authors = {m[0] for f in files if f in AUTHORS for m in EMAIL.finditer(read(f).decode())}

    # Since 1.6.0 the release carries Shoebox's own partition table, which is by shape "part of a flash image". Only that one exact content is waived,
    # as the file and as the block coded into the pages; any other table-shaped bytes, wherever they are, stay a finding, and the addresses are looked for everywhere.
    ours = read("fw/prebuilt/partition-table.bin") if "fw/prebuilt/partition-table.bin" in files else None
    def raw(b):
        if (FLASH.search(b) and b != ours) or len(b) >= 0x400000: yield "part of a flash image"
        if unit and (bytes.fromhex(unit) in b or bytes.fromhex(unit)[::-1] in b): yield "the address of the test frame"
    def text(f, t):
        if any(not MADE_UP.fullmatch(re.sub("[:-]", "", m[1])) for p in ADDRESS for m in p.finditer(t)): yield "the address of a device"
        if unit and unit in re.sub(r"0x|\\x|[^0-9A-Za-z]", "", t).upper(): yield "the address of the test frame"
        if any(m[0] not in authors and not re.search(r"(^|\.)(example(\.\w+)?|invalid|test|localhost)$", m[1].lower()) for m in EMAIL.finditer(t)): yield "an e-mail address"
        if HOME.search(t): yield "a home folder"
        if names and names.search(t): yield "a name from this computer or the owner's folders"
        for m in CODED.finditer(t):
            if f not in PAGES: yield "a long piece of coded data"
            yield from raw(base64.b64decode(m[0][:len(m[0]) // 4 * 4]))
    def one(f):
        if matches(f, NEVER): yield "this file is the owner's, or not for others"
        yield from text(f, f)
        b = read(f)
        try: t = None if b"\0" in b else b.decode("utf-8")
        except UnicodeDecodeError: t = None
        if t is not None: yield from text(f, t); return
        if not matches(f, PICTURES + BINARY): yield "a picture or binary file that is not on the lists in this tool"
        yield from raw(b)
    looked = [f for f in files if not matches(f, OWNERS)]; bad = [(f, x) for f in looked for x in sorted(set(one(f)))]
    for f, x in bad: print("%s: %s" % (re.sub(r"[0-9A-Fa-f]{2}([:-]?[0-9A-Fa-f]{2}){5}", "(an address)", f), x))
    print("privacy: %d files, %d findings; not looked at: %d documents of the owner; the address of the test frame was%s looked for" % (len(looked), len(bad), len(files) - len(looked), "" if unit else " not"))
    return 1 if bad else 0

if __name__ == "__main__":
    here = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))
    if len(sys.argv) > 2 or sys.argv[1:2] and sys.argv[1][0] == "-": sys.exit(__doc__)
    sys.exit(main(sys.argv[1] if sys.argv[1:] else here, here))
