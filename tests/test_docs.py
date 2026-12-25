#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The documents and the project say the same: links and pictures lead somewhere, every picture is shown, every file that a document names exists."""
import glob, os, re, subprocess, sys, unicodedata
os.chdir(os.path.dirname(os.path.dirname(os.path.realpath(__file__)))); bad = []
files = {f for f in subprocess.run(["git", "ls-files", "-co", "--exclude-standard"], check=True, capture_output=True, text=True).stdout.split("\n") if os.path.exists(f) and f}
docs = sorted(f for f in files if re.fullmatch(r"README\.md|THIRD_PARTY\.md|docs/\w+\.md", f)); names = {os.path.basename(f) for f in files}; shown = set()
text = lambda f: open(f, encoding="utf-8").read()
OTHERS = {"idf.py", "test-frame.local", "stock_backup_1.bin", "RELEASE_NOTES.md", "Node.js", "node.js"}

def anchors(f):
    """as GitHub makes them of the headings"""
    out = set()
    for h in re.findall(r"(?m)^#{1,6} +(.*?) *#*$", re.sub(r"(?ms)^```.*?^```", "", text(f))):
        out.add("".join(c for c in h.replace("`", "").replace("*", "").lower() if c in " -_" or unicodedata.category(c)[0] in "LN").replace(" ", "-"))
    return out

for f in docs:
    t = text(f); wrong = lambda m, what: bad.append("%s:%d: %s" % (f, t[:m.start()].count("\n") + 1, what))
    for m in re.finditer(r"\]\(([^)\s]+)\)", t):
        to, _, anchor = m[1].partition("#"); target = os.path.normpath(os.path.join(os.path.dirname(f), to)) if to else f
        if re.match(r"[a-z]+:|(\.\./){2,3}releases(/|$)", m[1]): continue
        if target not in files and not os.path.isdir(target): wrong(m, "the link to %s leads nowhere" % m[1])
        elif anchor and target.endswith(".md") and anchor not in anchors(target): wrong(m, "%s has no heading for #%s" % (target, anchor))
        shown.add(target)
    for m in re.finditer(r"(?<![\w./~<-])((?:fw|web|tests|tools|docs|licenses)/[\w./*-]*[\w*/])", t):
        if not re.match(r"web/node_modules", m[1]) and not glob.glob(m[1]): wrong(m, "there is no " + m[1])
    for m in re.finditer(r"(?<![\w./*~<-])([\w-]+\.(?:c|h|js|mjs|py|sh|html|css|md|rs))\b(?![\w(])", t):
        if m[1] not in names | OTHERS: wrong(m, "there is no " + m[1])
pictures = {f for f in files if re.match(r"docs/.*\.(png|jpe?g|svg|webp)$", f)}; assert len(docs) >= 6 and len(pictures) > 5
bad += ["%s: no document shows this picture" % f for f in sorted(pictures - shown)]
if bad: sys.exit("\n".join(bad))
print("docs ok: %d documents, %d pictures" % (len(docs), len(pictures)))
