#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The documents and the project say the same: links and pictures lead somewhere, every picture is shown, every file that is named exists, the protocol has the commands and
fields of the firmware, RESTORE.md the situations and codes of the installer, DEVELOPER.md knows every part, and every test is called by some script. Whether a sentence is true no program can see."""
import fnmatch, glob, os, re, subprocess, sys, unicodedata
ROOT = os.path.dirname(os.path.dirname(os.path.realpath(__file__))); os.chdir(ROOT); bad = []
files = set(f for f in subprocess.run(["git", "ls-files", "-co", "--exclude-standard"], check=True, capture_output=True, text=True).stdout.split("\n") if os.path.exists(f) and f)
names = {os.path.basename(f) for f in files}; text = lambda f: open(f, encoding="utf-8").read()
private = [l.strip().lstrip("!") for l in text("tools/not_public.txt").split("\n") if l and l[0] != "#"] if os.path.exists("tools/not_public.txt") else []
docs = sorted(f for f in files if re.fullmatch(r"README\.md|docs/[^/]+\.md|docs/evidence/(\w+/)?README\.md", f) and not any(fnmatch.fnmatch(f, p) for p in private))
MADE = ("docs/evidence/fix4/MANIFEST.md", "docs/evidence/fix4/MANIFEST.json",                              # by tools/evidence.py, from the logs, when all tests have run
        "tools/not_public.txt")                              # only the working repository has it: docs/RELEASE.md says so, also in a public copy
def wrong(f, at, what): bad.append("%s:%s: %s" % (f, at if isinstance(at, int) else text(f)[:at.start()].count("\n") + 1, what))

def anchors(f):
    """as GitHub makes them of the headings"""
    seen, out = {}, set(re.findall(r"(?:id|name)=\"([^\"]+)\"", text(f)))
    for h in re.findall(r"(?m)^#{1,6} +(.*?) *#*$", re.sub(r"(?ms)^```.*?^```", "", text(f))):
        h = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", h).replace("`", "").replace("*", "").lower()
        h = "".join(c for c in h if c in " -_" or unicodedata.category(c)[0] in "LN").replace(" ", "-"); n = seen.get(h, 0); seen[h] = n + 1; out.add(h + ("-%d" % n if n else ""))
    return out
shown = set()
for f in docs:
    for m in re.finditer(r"\]\(<?([^)>\s]+)[^)]*\)|(?:src|href)=\"([^\"]+)\"", text(f)):
        link = m[1] or m[2]; to, _, anchor = link.partition("#"); target = os.path.normpath(os.path.join(os.path.dirname(f), to)) if to else f
        if re.match(r"[a-z]+:", link) or re.match(r"(\.\./){2,3}releases(/|$)", to): continue              # on GitHub, beside the files
        if target not in files and not os.path.isdir(target) and target not in MADE: wrong(f, m, "the link to %s leads nowhere" % link)
        elif anchor and target.endswith(".md") and anchor not in anchors(target): wrong(f, m, "%s has no heading for #%s" % (target, anchor))
        shown.add(target)
pictures = [f for f in files if f.startswith("docs/") and re.search(r"\.(png|jpe?g|gif|svg|webp)$", f)]; assert len(pictures) > 5
for f in sorted(set(pictures) - shown): bad.append("%s: no document shows this picture" % f)

# names of files in the documents. In capitals: to be filled in by whoever reads it
OTHERS = {"idf.py", "test-frame.local", "stock_backup_1.bin", "SHA256SUMS", "RELEASE_NOTES.md", "sdkconfig.h", "Node.js", "node.js"}
BUILT = re.compile(r"(fw/build(-\w+)?|web/node_modules|web/(picpak|install)\.html|docs/evidence/fix4)(/|$)")
for f in docs:
    for m in re.finditer(r"(?<![\w./~<-])((?:fw|web|tests|tools|docs|licenses)/[\w./*-]*[\w*/])", text(f)):
        if not BUILT.match(m[1]) and not re.search(r"\b[A-Z]{3,}\b(?!\.md|_)", m[1].replace("README", "")) and m[1] not in MADE and not glob.glob(m[1]): wrong(f, m, "there is no " + m[1])
    for m in re.finditer(r"(?<![\w./*~<-])([\w-]+\.(?:c|h|js|mjs|py|sh|html|css|md|local|rs))\b(?![\w(])", text(f)):
        if m[1] not in names | OTHERS and not any(m[1] in MADE_ for MADE_ in MADE): wrong(f, m, "there is no " + m[1])

# commands: what follows the name of a script, in small letters, has to be something that the script knows
paths = {}
for f in files:
    if re.search(r"\.(py|sh|mjs)$", f): paths.setdefault(f, f); paths.setdefault(os.path.basename(f), f)
commands = 0
for f in docs:
    for m in re.finditer(r"(?ms)^```.*?^```|`[^`\n]+`", text(f)):
        for n, line in enumerate(m[0].strip("`").split("\n"), text(f)[:m.start()].count("\n") + 1):
            c = re.match(r" *(?:(?:\w+=\S+|node|python3|bash|\$PY) )*([\w./-]+\.(?:py|sh|mjs))((?: [^\s]+)+)", line)
            if not c or c[1] not in paths: continue
            commands += 1; known = text(paths[c[1]])
            for w in c[2].split():
                if re.fullmatch(r"(--)?[a-z][a-z0-9-]*", w) and not re.search(r"(?<![\w-])%s(?![\w-])" % re.escape(w), known): wrong(f, n, "%s does not know \"%s\"" % (c[1], w))
assert commands > 40, commands

# the protocol: numbers, answers and fields as the firmware has them, no more and no less
P, code, head = "docs/PROTOCOL.md", text("fw/main/commands.c"), text("fw/main/commands.h"); table = lambda title: re.search(r"(?ms)^#+ %s$.*?(?=^#)" % re.escape(title), text(P))[0]
have = {n: int(x, 16) for n, x in re.findall(r"\bCMD_(\w+) = (0x\w+)", head)}; bench = have.pop("BENCH"); said = {n: int(x, 16) for x, n in re.findall(r"(?m)^\| ([0-9A-F]{2}) \| ([A-Z_]+) \|", table("Commands"))}
if have != said or len(have) < 14 or "command %02X" % bench not in text(P): bad.append("%s: other commands than fw/main/commands.h: %s" % (P, sorted(set(have.items()) ^ set(said.items()))))
have = {int(x) for x in re.findall(r"\bRSP_\w+ = (\d+)", head)}; said = {int(x) for x in re.findall(r"\| (\d+) (?=\|)", table("Framing"))}
if have != said or len(have) < 10: bad.append("%s: other answers than fw/main/commands.h: %s" % (P, sorted(have ^ said)))
info = re.search(r"(?ms)^static void cmd_info\(void\)\n\{.*?^\}", code)[0]; inner = {"panel": "ever ok count power_on_ms refresh_ms total_ms rev", "off": "panel imu imu_id wake", "sleep": "lines lines_driven check_us boot_ms wakes arm_fails cal_sleep cal_cold fix_ms log"}
flat = "".join(re.findall(r'add\("((?:[^"\\]|\\.)*)"', info)).replace("\\", ""); deep = {k: re.search(r'"%s":\{(.*?)\}' % k, flat)[1] for k in inner}
for k, v in deep.items(): flat = flat.replace("{%s}" % v, "", 1)
have = set(re.findall(r'"(\w+)":', flat)) - {"bench"}; rows = dict(); said = set()
for first, rest in re.findall(r"(?m)^\| (`[^|]*) \| (.*) \|$", table("INFO")):
    for n in re.findall(r"`(\w+)`", first): said.add(n); rows[n] = first + rest
if have != said or len(have) < 40: bad.append("%s: other fields of INFO than fw/main/commands.c: %s" % (P, sorted(have ^ said)))
for k, v in deep.items():
    for n in re.findall(r'"(\w+)":', v):
        if "`%s`" % n not in rows.get(k, ""): bad.append("%s: %s.%s of INFO is not explained" % (P, k, n))
have = set(re.findall(r'\bstrcmp\(key, "(\w+)"\)', text("fw/main/settings.c"))); said = set(re.findall(r"(?m)^\| `(\w+)` \|", table("Settings")))
if have != said or len(have) < 5: bad.append("%s: other settings than fw/main/settings.c: %s" % (P, sorted(have ^ said)))

# RESTORE.md: every situation that the installer can find, and every code with which the pages stop
R, src = "docs/RESTORE.md", {os.path.basename(f): text(f) for f in files if re.fullmatch(r"web/src/\w+\.js", f)}
column = lambda title: {n for r in re.findall(r"(?m)^\| (`[^|]*) \|", re.search(r"(?ms)^## %s$.*?(?=^## )" % re.escape(title), text(R))[0]) for n in re.findall(r"`([\w-]+)`", r)}
states = set(re.findall(r"(?:\b(?:is|rest)\(|\bstate: )'([\w-]+)'", re.search(r"(?s)\n  situation\(.*?\n  async listed\(", src["installer.js"])[0])); told = column("What the installer finds, and what it offers")
if states != told or len(states) < 9: bad.append("%s: other situations than web/src/installer.js: %s" % (R, sorted(states ^ told)))
codes = {c for s in src.values() for c in re.findall(r"new Stop\('([\w-]+)'", s)} | set(re.findall(r"[?:] '(\w+)'", re.search(r"(?m)^export const became = .*$", src["approach.js"])[0])) - {"ok"}; told = column("When it refuses")
if codes != told or len(codes) < 20: bad.append("%s: other codes than web/src/*.js: %s" % (R, sorted(codes ^ told)))

# DEVELOPER.md knows every part
D = text("docs/DEVELOPER.md")
for f in sorted(files):
    if re.fullmatch(r"fw/main/\w+\.c|web/src/\w+\.(js|html|css)|(tests|tests/measure|tools)/[\w-]+\.(py|sh|mjs|txt)|fw/\w+\.(sh|py)|fw/test/board/\w+\.sh|fw/test/(board/)?test_\w+\.c", f) and not re.search(r"(?<![\w-])%s" % re.escape(os.path.basename(f)), D) \
       and not any(fnmatch.fnmatch(f, p) for p in re.findall(r"[\w/]+\*[\w.*]*", D)): bad.append("docs/DEVELOPER.md: says nothing about " + f)

# every test is called by a script. Two that somebody had written with much care were not, and nobody noticed
def called(script):
    """the names of files in it, with {a,b}.mjs and `for t in a b; do ... test_$t.py` written out"""
    s = re.sub(r"(?m)^ *(#|//).*$", "", script); names = {n.lstrip("-") for n in re.findall(r"[\w.*-]+", s)}
    for a, words, b in re.findall(r"([\w.-]*)\{([\w,]+)\}([\w.]*)", s): names |= {a + w + b for w in words.split(",")}
    for v, words, rest in re.findall(r"\bfor (\w+) in ([^;\n]+);([^\n]*)", s):
        for w in words.split(): names |= set(re.findall(r"[\w.-]+", re.sub(r"\$(?:%s\b|\{%s\})" % (v, v), lambda m: w, rest)))
    return names
calls = {f: called(text(f)) for f in files if re.fullmatch(r"(fw|web/test|tests)/.*\.(sh|mjs|py)", f)}
tests = [f for f in sorted(files) if re.fullmatch(r"(fw/test|tests|web/test)/(\w+/)*(test_[\w-]+\.(c|py|sh)|[\w-]+\.test\.mjs)|tests/old/\w+\.sh|web/test/browser/\w+\.mjs", f) and os.path.basename(f) != "shots.mjs"]      # shots.mjs: by hand
for f in tests:
    base = os.path.basename(f); also = base[:-2] if f.endswith(".c") else base            # a program in C is also called by its name alone
    if not any(also in s or any(fnmatch.fnmatch(base, n) for n in s if len(n.strip("*.")) > 4) for g, s in calls.items() if g != f): bad.append(f + ": no script calls this test")
assert len(tests) > 40, tests

if bad: sys.exit("\n".join(bad) + "\n%d places" % len(bad))
print("%d documents, %d pictures, %d calls of scripts, %d commands, %d fields of INFO, %d settings, %d situations, %d codes\nPASS docs" % (len(docs), len(pictures), commands, len(re.findall(r"\bCMD_\w+ =", head)), len(rows), len(have), len(states), len(codes)))
