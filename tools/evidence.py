#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Logs of tests that say what was run, with which program and pages, on what, and how it ended; and the list of all of them.

  evidence.py run FRAME LOG COMMAND ...   runs the command and writes the log. FRAME: none, simulated or real. Exits as the command does; with 2 if that has ended well,
                                          but has said NOT RUN or NOT TESTED: what leaves something out has not passed.
                                          SHOW=1: also on the screen. LIMIT=seconds: a test that hangs is ended, and has failed (default: 3 hours)
  evidence.py list [FOLDER]               writes MANIFEST.json and MANIFEST.md for the logs in the folder (docs/evidence/fix5)
  evidence.py check [FOLDER]              compares the folder with its list, and changes nothing

Both of the last two fail, and say why, if a log is missing that tests/all.sh or tests/frame_back.sh writes, if one was changed after it was written, does not say how it
ended, did not pass, was made with changes that nobody has committed, or belongs to another program or other pages than the ones that are in the project now. So they do if
the document with the table "What was tested without a frame" still has an open place, {{like this}}, or if that table has a number that stands in none of the logs that its row
names, or its table of the battery a time that none of the stories of the simulated board that its row names has told. That document is in the working repository only, and has to be
there; a public copy has none, and there both say that nothing was compared with it.
A step that needs somebody at the frame (tests/frame_back.sh names it with a *) may be missing. Then both say that it was NOT RUN.
What goes into a log has been through tools/mask.py: nothing of a real frame, its owner or this computer."""
import fnmatch, glob, hashlib, json, os, re, shlex, signal, subprocess, sys, threading, time
ROOT = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import mask

FOLDER, BEGIN, END = "docs/evidence/fix5", "===== what is tested =====", "===== how it ended ====="
LINE = "=" * len(BEGIN)
now = lambda: time.strftime("%Y-%m-%d %H:%M:%S UTC", time.gmtime())
def sha(f):
    with open(os.path.join(ROOT, f), "rb") as h: return hashlib.sha256(h.read()).hexdigest()
def git(*args): return subprocess.run(["git", "-C", ROOT, *args], capture_output=True, text=True).stdout.strip()
def not_committed():
    """What is not committed here. If git cannot say that, it has not said 'nothing'"""
    r = subprocess.run(["git", "-C", ROOT, "status", "--porcelain", "--", "fw", "web", "tools", "tests"], capture_output=True, text=True)
    return "nobody knows: git status has ended with %d" % r.returncode if r.returncode else ", ".join(re.sub(r"^\s*\S+\s+", "", l) for l in r.stdout.split("\n") if l) or "nothing"

def tested():
    """-> the program and the pages that are in the project now, and the two programs for tests if they are built"""
    with open(os.path.join(ROOT, "fw/prebuilt/manifest.json")) as h: m = json.load(h)
    out = {"program": "%s, build %s, sha256 %s" % (m["version"], m["app"]["build"], sha("fw/prebuilt/" + m["app"]["file"]))}
    out.update((os.path.basename(f), "sha256 " + sha(f)) for f in ("web/picpak.html", "web/install.html") if os.path.exists(os.path.join(ROOT, f)))
    return out

def run(frame, log, cmd):
    if frame not in ("none", "simulated", "real") or not cmd: sys.exit(__doc__)
    clean = mask.Mask()
    text = lambda s: clean(s.replace(ROOT + "/", "").replace(ROOT, "."))
    head = {"log": os.path.basename(log), "command": " ".join(map(shlex.quote, cmd)), "frame": frame, "commit": git("rev-parse", "--short=12", "HEAD") or "none",
            "not committed": not_committed(), **tested()}
    for name in ("bench", "bad"):
        f = "fw/build-%s/picpak_family.bin" % name
        if frame != "none" and os.path.exists(os.path.join(ROOT, f)): head[name + " program"] = "sha256 " + sha(f)
    head["began"] = now(); t = time.time(); total = hashlib.sha256()
    with open(log, "w", encoding="utf-8") as h:
        lock = threading.Lock()
        def write(s):
            with lock:
                if h.closed: return
                h.write(s); h.flush(); total.update(s.encode())
            if os.environ.get("SHOW"): sys.stdout.write(s); sys.stdout.flush()
        write("\n".join([BEGIN] + ["%s: %s" % (k, text(v)) for k, v in head.items()] + [LINE, ""]))
        why = None
        try: p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, start_new_session=True)
        except OSError as e: p, code, why = None, 127, "could not be started: " + e.strerror
        if p:
            last = [""]; left_out = []
            def copy():
                for line in iter(p.stdout.readline, b""):
                    last[0] = text(line.decode("utf-8", "replace").replace("\r\n", "\n")); write(last[0])
                    if re.search(r"\bNOT (RUN|TESTED)\b", last[0]): left_out.append(1)
            reader = threading.Thread(target=copy, daemon=True); reader.start()
            def stop(n, _): raise InterruptedError(signal.Signals(n).name)
            for s in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP): signal.signal(s, stop)
            try: code = p.wait(float(os.environ.get("LIMIT") or 10800))
            except subprocess.TimeoutExpired: code, why = 124, "ended because it took too long"
            except InterruptedError as e: code, why = 130, "ended from outside (%s)" % e
            for s in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP): signal.signal(s, signal.SIG_IGN)
            if why:
                try: os.killpg(p.pid, signal.SIGTERM); p.wait(10)
                except (ProcessLookupError, subprocess.TimeoutExpired): pass
            reader.join(3)
            try: os.killpg(p.pid, signal.SIGKILL)               # whatever the command has left behind
            except ProcessLookupError: pass
            reader.join(3)
            if last[0] and not last[0].endswith("\n"): write("\n")
            if code in (0, 2) and left_out: code, why = 2, "something was not tested"
        if code < 0: code, why = 128 - code, "ended by signal %s" % signal.Signals(-code).name
        with lock:
            tail = "\n".join([END, "ended: " + now(), "seconds: %d" % (time.time() - t), "exit code: %d" % code, "result: " + ("passed" if code == 0 else "FAILED" + (", " + why if why else "")),
                              "sha256 of the lines above this block: " + total.hexdigest(), LINE, ""])
            h.write(tail); h.close()
    if os.environ.get("SHOW"): print(tail, end="", flush=True)
    return code

def read(path):
    """-> what the log says about itself, and what is wrong with it"""
    with open(path, "rb") as h: raw = h.read()
    t = raw.decode("utf-8", "replace"); wrong = []
    a, b = t.find(BEGIN + "\n"), t.rfind("\n" + END + "\n")
    fields = lambda s: dict(l.split(": ", 1) for l in s.split("\n") if ": " in l)
    head = fields(t[:t.find("\n" + LINE + "\n")]) if a == 0 else {}
    tail = fields(t[b:]) if b > 0 else {}
    if not head: wrong.append("does not say what was run")
    if not tail or not t.endswith("\n" + LINE + "\n"): wrong.append("does not say how it ended")
    elif hashlib.sha256(t[:b + 1].encode()).hexdigest() != tail.get("sha256 of the lines above this block"): wrong.append("was changed after it was written")
    if tail and (tail.get("exit code"), tail.get("result")) != ("0", "passed"): wrong.append("did not pass: " + tail.get("result", "?"))
    if head and head.get("not committed") != "nothing": wrong.append("was made with changes that are not committed: " + head.get("not committed", "?"))
    if head and head.get("log") != os.path.basename(path): wrong.append("is the log of something else: " + head.get("log", "?"))
    if head: wrong += ["belongs to another %s than the one in the project" % ("page " + k if k.endswith("html") else k) for k, v in tested().items() if head.get(k) != v]
    if head and git("cat-file", "-t", "HEAD") == "commit" and git("cat-file", "-t", head["commit"]) == "commit" and git("merge-base", head["commit"], "HEAD")[:12] != head["commit"][:12]:
        wrong.append("was made with commit %s, which is not part of this version" % head["commit"])
    tail.pop("sha256 of the lines above this block", None)
    return {**head, **tail, "sha256": hashlib.sha256(raw).hexdigest()}, wrong

TABLE = "What was tested without a frame"
def claims(folder, here):
    """-> what is wrong with the numbers of the document that has this table, and what has to be said although nothing is wrong. It is known by the table and not by its name: it is in no public copy, and nobody shall be sent to it there"""
    wrong, found = [], 0
    for f in sorted(glob.glob(os.path.join(ROOT, "docs/*.md"))):
        with open(f, encoding="utf-8") as h: t = h.read()
        if re.search(r"(?m)^## %s" % TABLE, t): found += 1; wrong += compare(os.path.relpath(f, ROOT), t, folder, here)
    if found: return wrong, []
    if os.path.exists(os.path.join(ROOT, "tools/not_public.txt")): return ['no document in docs/ has the table "%s", so nobody knows whether its numbers are right' % TABLE], []        # (only the working repository has that list)
    return [], ['no numbers of a document were compared with the logs: there is none here with the table "%s". A public copy has none' % TABLE]

def compare(name, t, folder, here):
    """-> what this document says and these logs do not show"""
    whole = lambda s: re.sub(r"(?<=\d),(?=\d{3}(?!\d))", "", s); wrong = [name + " has an open place: " + x for x in dict.fromkeys(re.findall(r"\{\{.*?\}\}", t))]
    table = lambda title: [r.strip("| ").split(" | ") for r in re.findall(r"(?m)^\| .*\|$", (re.findall(r"(?ms)^## %s.*?$.*?(?=^## )" % title, t) or [""])[0])]
    def body(path):                                   # without head and end: a time of day proves nothing
        with open(path, encoding="utf-8", errors="replace") as h: s = whole(h.read())
        return s.partition("\n" + LINE + "\n")[2].rpartition("\n" + END + "\n")[0] + "\n" if s.startswith(BEGIN) else s
    there = lambda n, said: re.search(r"(?<![\d.])%s(?!\d|\.\d)" % re.escape(n), said)
    for cells in table(TABLE):
        names = [re.sub(r"-\d+\.txt$", "-*.txt", n) if " to `" in cells[-1] else n for n in re.findall(r"`([^` ]+\.txt)`", cells[-1])]
        logs = [f for f in here if any(fnmatch.fnmatch(f, n) for n in names)]; wrong += ["%s names %s, and there is no such log" % (name, n) for n in names if not fnmatch.filter(here, n)]
        said = "".join(body(os.path.join(folder, f)) for f in logs)
        # `names`, **words** and versions are no numbers of a test
        for n in dict.fromkeys(re.findall(r"(?<![\w.])\d+(?:\.\d+)?(?![\w.]*\d)", whole(re.sub(r"`[^`]*`|\b\d+\.\d+\.\d+\b", "", " | ".join(cells[2:-1]))))):
            if len(n) > 1 and not there(n, said): wrong.append("%s says %s, and none of the logs %s does: %s" % (name, n, ", ".join(names), cells[0][:60]))
    # The table of the battery: `story`, or a log by its name, in the last column; the times are in the two before it. A story begins with its name, alone on a line. No name at all: any story will do
    parts, told, story = os.path.join(folder, "firmware-parts.txt"), {}, None
    for line in body(parts).split("\n") if os.path.exists(parts) else []:
        if re.fullmatch(r"[a-z][a-z0-9_]*", line): story = line; told.setdefault(story, "")
        elif story and line.startswith("  "): told[story] += line + "\n"
        else: story = None
    for cells in table(r"Battery") if told else []:
        if len(cells) != 6 or cells[5] == "Shown by": continue
        names = re.findall(r"`([a-z][a-z0-9_]*)`(?! in `)", cells[5]); wrong += ["%s names the story %s, and there is none: %s" % (name, n, cells[0][:60]) for n in names if n not in told]
        said = "".join(told[n] for n in names if n in told) if names else "".join(told.values())
        for f in re.findall(r"`([^` ]+\.txt)`", cells[3] + cells[5]):
            f = next((g for g in (os.path.join(folder, f), os.path.join(ROOT, f), os.path.join(ROOT, "docs", f)) if os.path.exists(g)), f)
            if os.path.exists(f): said += body(f)
            else: wrong.append("%s names %s, and there is no such log: %s" % (name, f, cells[0][:60]))
        for n in dict.fromkeys(re.findall(r"(?<!under )(?<![\d.])\d+(?:\.\d+)?(?= s\b| to \d+(?:\.\d+)? s\b)", whole(cells[3] + " | " + cells[4]))):
            if not there(n, said): wrong.append("%s says %s s, and none of these does (%s): %s" % (name, n, cells[5][:80], cells[0][:60]))
    return wrong

def look(folder):
    """-> the logs, everything that is wrong, and what was left out, with the reason"""
    here = sorted(f for f in os.listdir(folder) if f.endswith(".txt")); logs, wrong, nobody = [], [], []
    for f in here: entry, w = read(os.path.join(folder, f)); logs.append({"log": f, **entry}); wrong += ["%s %s" % (f, x) for x in w]
    for script in ("tests/all.sh", "tests/frame_back.sh"):
        r = subprocess.run(["bash", os.path.join(ROOT, script), "--list"], capture_output=True, text=True); names = r.stdout.split()
        if r.returncode or not names: wrong.append("%s does not say which logs it writes" % script)
        wrong += ["%s is missing (%s)" % (f, script) for f in names if f[-1] != "*" and f not in here]
        nobody += ["%s was NOT RUN: it needs somebody at the frame (%s)" % (f[:-1], script) for f in names if f[-1] == "*" and f[:-1] not in here]
    if os.path.realpath(folder) == os.path.realpath(os.path.join(ROOT, FOLDER)): w, say = claims(folder, here); wrong += w; nobody += say
    return logs, wrong, nobody

def last(folder, log):
    """the last line that the program itself has written"""
    with open(os.path.join(folder, log), encoding="utf-8", errors="replace") as h: t = h.read()
    return (t[:max(t.rfind("\n" + END + "\n"), 0)].rstrip().split("\n") or [""])[-1]

def readable(folder, logs, wrong, nobody):
    cell = lambda s: str(s).replace("|", "\\|"); short = lambda s: re.sub(r"sha256 ([0-9a-f]{8})[0-9a-f]+", r"\1", s)
    real = sum(l.get("frame") == "real" for l in logs)
    out = ["# The logs of this version", "", "Written by `tools/evidence.py`; `tools/evidence.py check` compares it with the logs. `MANIFEST.json` has the same with all checksums in full.",
           "It says of each log that the command has passed with this program and these pages. What the command tests, and what not, stands at its beginning and in `README.md`.", "",
           "%d logs, %d of them from the real test frame. %s" % (len(logs), real, "Every one has passed." if not wrong else "**%d things are wrong:**" % len(wrong)), ""] + ["- " + w for w in wrong + nobody] + [""] * bool(wrong + nobody)
    for k, v in tested().items(): out.append("- %s: %s" % (k, v))
    out += ["", "| Log | Command | Frame | Result | Seconds | Began | Commit | SHA-256 of the log |", "|---|---|---|---|---|---|---|---|"]
    out += ["| [%s](%s) | `%s` | %s | %s | %s | %s | %s | %s |" % (l["log"], l["log"], cell(l.get("command", "?")), l.get("frame", "?"), cell(l.get("result", "?")), l.get("seconds", "?"), l.get("began", "?").replace(" UTC", ""),
            l.get("commit", "?")[:8], l["sha256"][:12]) for l in logs]
    theirs = [l["log"] for l in logs if l["log"].startswith("reviewer-")]          # not each of them is still the program that the reviewer has written, and their last line says which
    out += ["", "What the runs of the reviewers' programs say at the end:", ""] * bool(theirs) + ["- %s: %s" % (f, last(folder, f)) for f in theirs]
    return "\n".join(out) + "\n"

def main(args):
    if args[:1] == ["run"] and len(args) > 3: return run(args[1], args[2], args[3:])
    if args[:1] not in (["list"], ["check"]) or len(args) > 2: sys.exit(__doc__)
    folder = args[1] if len(args) > 1 else os.path.join(ROOT, FOLDER)
    if not os.path.isdir(folder): sys.exit("evidence: there is no folder " + folder)
    logs, wrong, nobody = look(folder); js, md = os.path.join(folder, "MANIFEST.json"), os.path.join(folder, "MANIFEST.md")
    as_json = json.dumps({"tested": tested(), "logs": logs}, indent=1, ensure_ascii=False) + "\n"
    if args[0] == "list":
        with open(js, "w", encoding="utf-8") as h: h.write(as_json)
        with open(md, "w", encoding="utf-8") as h: h.write(readable(folder, logs, wrong, nobody))
    else:
        try:
            with open(js, encoding="utf-8") as h: listed = {l["log"]: l["sha256"] for l in json.load(h)["logs"]}
        except (OSError, ValueError, KeyError): listed = {}; wrong.append("MANIFEST.json is missing or cannot be read: tools/evidence.py list")
        found = {l["log"]: l["sha256"] for l in logs}
        wrong += ["%s is in the list, but not in the folder" % f for f in listed if f not in found] + ["%s is not the one in the list" % f for f in found if listed and listed.get(f) != found[f]]
    print("\n".join("evidence: " + w for w in wrong + nobody) + "\n" * bool(wrong + nobody) + "evidence: %d logs, %s" % (len(logs), "%d things are wrong" % len(wrong) if wrong else "all there, unchanged and passed"))
    return 1 if wrong else 0

if __name__ == "__main__": sys.exit(main(sys.argv[1:]))
