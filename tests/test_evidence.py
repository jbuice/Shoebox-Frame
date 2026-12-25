#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""tools/evidence.py in a small project of its own: a log says how the test ended, whatever has ended it, and nothing that is missing, changed, failed or out of date gets through.
And a test program that is asked for a test it does not have says so, also beside one that it has: a name with a mistake in it must never look like a test that has passed.
Nor must a test that nobody runs: tests/all.sh has to start every one that is in the project, by itself or through another script."""
import json, os, re, shutil, signal, subprocess, sys, tempfile, time
TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../tools")
P = tempfile.mkdtemp(prefix="picpak-evidence-"); E = P + "/docs/evidence/fix5"; ID = ["-c", "user.name=test", "-c", "user.email=test@localhost"]

def put(f, s): os.makedirs(os.path.dirname("%s/%s" % (P, f)), exist_ok=True); open("%s/%s" % (P, f), "w").write(s)
def git(*a): return subprocess.run(["git", "-C", P, *ID, *a], check=True, capture_output=True, text=True).stdout.strip()
def tool(*a, **env): r = subprocess.run([sys.executable, P + "/tools/evidence.py", *a], capture_output=True, text=True, env={**os.environ, **env}); assert "Traceback" not in r.stderr, r.stderr; return r.returncode, r.stdout + r.stderr
def log(name, *cmd, frame="none", **env): return tool("run", frame, "%s/%s" % (E, name), *(cmd or ["true"]), **env)[0]
def text(name): return open("%s/%s" % (E, name)).read()
def both(): log("one.txt", "echo", "hello"); log("device-two.txt", "echo", "hello", frame="real")

def says(what, *expected):
    """both ways of looking at the folder find it"""
    for how in ("list", "check"):
        code, out = tool(how); assert code == 1, "%s: '%s' lets it pass\n%s" % (what, how, out)
        for x in expected: assert x in out, "%s: '%s' does not say '%s'\n%s" % (what, how, x, out)

try:
    for f in ("evidence.py", "mask.py", "ttycheck.py"): os.makedirs(P + "/tools", exist_ok=True); shutil.copy("%s/%s" % (TOOLS, f), P + "/tools")
    put("fw/prebuilt/manifest.json", json.dumps({"version": "9.8.7", "app": {"file": "a.bin", "build": "abc123"}})); put("fw/prebuilt/a.bin", "program"); put("web/picpak.html", "page"); put("web/install.html", "installer")
    put("tests/all.sh", '[ "$1" = --list ] && echo one.txt\n'); put("tests/frame_back.sh", '[ "$1" = --list ] && echo device-two.txt\n'); os.makedirs(E)
    subprocess.run(["git", "init", "-q", P], check=True, stderr=subprocess.DEVNULL); put(".gitignore", "__pycache__/\n"); git("add", "-A"); git("commit", "-qm", "first")

    both(); code, out = tool("list"); assert code == 0 and "2 logs, all there, unchanged and passed" in out, out
    code, out = tool("check"); assert code == 0, out
    m = {l["log"]: l for l in json.load(open(E + "/MANIFEST.json"))["logs"]}; one = m["one.txt"]; t = text("one.txt")
    assert one["command"] == "echo hello" and one["frame"] == "none" and m["device-two.txt"]["frame"] == "real" and one["exit code"] == "0" and one["result"] == "passed" and one["commit"] == git("rev-parse", "--short=12", "HEAD")
    assert "9.8.7, build abc123, sha256 " in one["program"] and re.fullmatch("sha256 [0-9a-f]{64}", one["install.html"]) and "\nhello\n" in t
    assert one["sha256"] == subprocess.run(["sha256sum", E + "/one.txt"], capture_output=True, text=True).stdout[:64]
    md = open(E + "/MANIFEST.md").read(); assert "Every one has passed" in md and "| real | passed |" in md

    # however it ends, the log says so, and the code of the command comes through
    for name, cmd, code, say in (("a", ["sh", "-c", "echo x; exit 7"], 7, "FAILED"), ("b", ["sh", "-c", "kill -SEGV $$"], 139, "FAILED, ended by signal SIGSEGV"), ("c", ["/no/such/program"], 127, "FAILED, could not be started"),
                                 ("d", ["sh", "-c", "echo 'the whole firmware was NOT TESTED'; echo ALL PASSED"], 2, "FAILED, something was not tested"), ("e", ["sh", "-c", "echo NOT RUN; exit 1"], 1, "FAILED"),
                                 ("f", ["sh", "-c", "echo NOT RUN: there is no compiler; exit 2"], 2, "FAILED, something was not tested")):
        assert log("one.txt", *cmd) == code, name; assert "\nexit code: %d\nresult: %s" % (code, say) in text("one.txt"), text("one.txt"); says(name, "one.txt did not pass")
    t0 = time.time(); assert log("one.txt", "sh", "-c", "echo begin; sleep 60 & sleep 60", LIMIT="1") == 124 and time.time() - t0 < 20; assert "took too long" in text("one.txt") and "\nbegin\n" in text("one.txt"); says("a test that hangs", "took too long")
    t0 = time.time(); assert log("one.txt", "sh", "-c", "echo done; sleep 60 &") == 0 and time.time() - t0 < 20, "something left behind does not hold it up"
    p = subprocess.Popen([sys.executable, P + "/tools/evidence.py", "run", "none", E + "/one.txt", "sleep", "60"]); time.sleep(1); p.terminate(); assert p.wait(20) == 130 and "ended from outside" in text("one.txt"); says("ended from outside", "did not pass")
    p = subprocess.Popen([sys.executable, P + "/tools/evidence.py", "run", "none", E + "/one.txt", "sleep", "3"]); time.sleep(1); p.send_signal(signal.SIGKILL); p.wait(); says("the writer itself was killed", "one.txt does not say how it ended")
    print("a log says how it ended: normally, with an error, by a signal, too late, not started, stopped, or with something left out; if nobody could write that, it is noticed")

    both(); tool("list")
    for what, change, say in (("changed inside", lambda s: s.replace("hello", "hullo"), "was changed"), ("a line less", lambda s: s.replace("hello\n", ""), "was changed"), ("the result changed", lambda s: s.replace("exit code: 0", "exit code: 1"), "did not pass"),
                              ("cut off", lambda s: s[:s.index("===== how")], "does not say how it ended"), ("the beginning gone", lambda s: s[30:], "does not say what was run"), ("another name", lambda s: s.replace("log: one", "log: two"), "is the log of something else"), ("empty", lambda s: "", "does not say")):
        s = text("one.txt"); open(E + "/one.txt", "w").write(change(s)); says(what, "one.txt " + say); open(E + "/one.txt", "w").write(s)
    tool("list"); s = text("one.txt"); open(E + "/one.txt", "w").write(s.replace("seconds: 0", "seconds: 9")); code, out = tool("check"); assert code == 1 and "one.txt is not the one in the list" in out, out
    both(); tool("list"); shutil.copy(E + "/one.txt", P + "/keep"); os.unlink(E + "/one.txt"); code, out = tool("check"); assert "one.txt is in the list, but not in the folder" in out, out; says("a log is gone", "one.txt is missing (tests/all.sh)")
    os.rename(P + "/keep", E + "/one.txt"); os.unlink(E + "/device-two.txt"); says("nothing from the real frame", "device-two.txt is missing (tests/frame_back.sh)")
    both(); tool("list"); os.unlink(E + "/MANIFEST.json"); code, out = tool("check"); assert code == 1 and "MANIFEST.json is missing" in out, out
    print("a log that is missing, changed, cut off, empty or the log of something else is noticed, and a list that is missing")

    # a step that needs somebody at the frame may be missing, but never without a word. If its log is there it counts like all others
    put("tests/frame_back.sh", '[ "$1" = --list ] && echo device-two.txt && echo "device-three.txt*"\n'); git("commit", "-qam", "a step with a person"); both(); note = "device-three.txt was NOT RUN: it needs somebody at the frame (tests/frame_back.sh)"
    for how in ("list", "check"): code, out = tool(how); assert code == 0 and note in out and "2 logs, all there" in out, out
    assert note in open(E + "/MANIFEST.md").read(); log("device-three.txt", "echo", "hello", frame="real"); code, out = tool("list"); assert code == 0 and "NOT RUN" not in out and "3 logs" in out, out
    log("device-three.txt", "false", frame="real"); says("the step with a person has failed", "device-three.txt did not pass"); os.unlink(E + "/device-three.txt")
    log("reviewer-probes.txt", "echo", "27 of 31 were theirs"); assert tool("list")[0] == 0 and "- reviewer-probes.txt: 27 of 31 were theirs\n" in open(E + "/MANIFEST.md").read(); os.unlink(E + "/reviewer-probes.txt")
    print("the step that needs a person: the list says when nobody was there; and what the reviewers' programs say at the end stands in the list")

    # The document with the table of what was tested, whatever its name is: every number in it stands in a log that the row names, and nothing is left open
    row = "## What was tested without a frame\n| What | How | Result | Evidence |\n|---|---|---|---|\n| **%s** | with 77 things | %s | %s |\n\n## Else\n| 555 | 556 | 557 | `two.txt` |\n"
    log("one.txt", "echo", "hello 12,345 cuts, 7.5 s, 240 lives, lives 100 to 199")
    for result, logs, say in (("12,345 cuts in 1.2.0, 7.5 s with `x 999`, one of 240, 9 tries", "`one.txt`", None), ("12,346 cuts", "`one.txt`", "says 12346, and none of the logs one.txt does: **"), ("2,345 cuts", "`one.txt`", "says 2345,"), ("7.55 s", "`one.txt`", "says 7.55,"), ("24 lives", "`one.txt`", "says 24,"),
                              ("240 lives", "`o*.txt`, `three.txt`", "names three.txt, and there is no such log"), ("200 lives", "`one.txt` to `one.txt`", "says 200,"), ("{{240}} lives", "`one.txt`", "has an open place: {{240}}")):
        put("docs/NUMBERS.md", row % ("parts", result, logs)); code, out = tool("list"); assert (code == 0 and "all there" in out and "compared" not in out) if say is None else (code == 1 and "docs/NUMBERS.md " + say in out), (result, out)
    # ... and every time in its table of the battery was told by a story that the row names
    row = "## What was tested without a frame\n\n## Battery (amendment 2)\n| Awake because of | It ends after | By | Longest | 24 h | Shown by |\n|---|---|---|---|---|---|\n| press | 77 s | `X` | %s | %s | %s |\n\n## Else\n| a | b | c | 555 s | 556 s | `none` |\n"; put("tests/all.sh", "echo one.txt; echo firmware-parts.txt\n")
    git("commit", "-qam", "the stories"); log("one.txt", "echo", "awake for 31.5 s"); log("firmware-parts.txt", "printf", "press\\n  awake for 19.3 s, 8643 s in a day\\nhang\\n  awake for 76.3 s, 20 s, 300 s\\nboard: all passed\\n")
    for longest, day, by, say in (("19.3 s", "8,643 s (24 presses), under 9,000 s", "`press`", None), ("76.3 s", "20 to 300 s, 2 h", "`press`, `hang`", None), ("20 s", "19.3 s", "every one, `boot` in `one.txt`", None), ("31.5 s (`one.txt`)", "-", "`press`", None), ("76.3 s", "-", "`press`", "says 76.3 s, and none of these does"),
                                  ("19 s", "-", "`press`", "says 19 s,"), ("-", "21 to 300 s", "`hang`", "says 21 s,"), ("-", "20 s", "`hangs`", "names the story hangs, and there is none"), ("1 s (`two.txt`)", "-", "`press`", "names two.txt, and there is no such log: press")):
        put("docs/NUMBERS.md", row % (longest, day, by)); code, out = tool("list"); assert (code == 0 and "all there" in out) if say is None else (code == 1 and "docs/NUMBERS.md " + say in out), (longest, day, by, out)
    os.unlink(E + "/firmware-parts.txt"); git("revert", "--no-edit", "HEAD"); os.unlink(P + "/docs/NUMBERS.md"); both()
    # A public copy has no such document: that is said, and all the rest is looked at. In the working repository, which has the list of what is not public, it is a mistake
    for how in ("list", "check"): code, out = tool(how); assert code == 0 and "no numbers of a document were compared with the logs" in out and "2 logs, all there" in out, out
    put("docs/OTHER.md", "## Battery\n{{open}}\n"); assert tool("list")[0] == 0; put("tools/not_public.txt", "docs/NUMBERS.md\n"); says("the document is gone, or its table has another title", 'no document in docs/ has the table "What was tested without a frame"')
    for f in ("tools/not_public.txt", "docs/OTHER.md"): os.unlink("%s/%s" % (P, f))
    assert tool("list")[0] == 0; print("a number in the table of what was tested that stands in no log, a time in the table of the battery that no story has told, a log or a story that is not there and an open place are noticed; and where no document has such a table that is said, or is a mistake in the working repository")

    both(); assert tool("list")[0] == 0
    for f, say in (("fw/prebuilt/a.bin", "another program"), ("web/picpak.html", "another page picpak.html"), ("web/install.html", "another page install.html")):
        s = open("%s/%s" % (P, f)).read(); put(f, "new"); says("a new " + f, "belongs to " + say); put(f, s)
    assert tool("list")[0] == 0; put("tests/new.py", "x"); both(); says("not committed", "with changes that are not committed: tests/new.py"); os.unlink(P + "/tests/new.py")
    with open(P + "/.git/index", "rb") as h: index = h.read()
    open(P + "/.git/index", "wb").write(b"broken"); both(); says("git cannot say what was changed", "not committed: nobody knows: git status has ended with "); open(P + "/.git/index", "wb").write(index)
    git("checkout", "-q", "-b", "side"); git("commit", "-q", "--allow-empty", "-m", "side"); both(); git("checkout", "-q", "-"); says("made with another branch", "not part of this version")
    both(); put("tests/all.sh", "exit 1\n"); says("a script that does not know its logs", "tests/all.sh does not say which logs it writes")
    print("a log of another program, other pages, another branch or of changes that nobody has committed is noticed")
finally: shutil.rmtree(P)

BROWSER, NONE = "web/test/browser/", "no-such-test"
programs = [["node", BROWSER + "board.mjs", "calm"], ["node", BROWSER + "update.mjs", "Q4"], ["node", BROWSER + "install.mjs", ""], ["bash", BROWSER + "run.sh", "offline"], ["bash", "fw/test/board/broken.sh", "no-watchdog"],
            ["bash", "tests/reviewer_probes4.sh", "bits"], ["bash", "tests/reviewer_probes5.sh", "saving"], ["bash", "tests/on_old_code.sh", ""], ["bash", "tests/whole_life.sh", "plain"], ["bash", "tests/lives.sh", ""], ["bash", "fw/test/run.sh", "store"], [sys.executable, "tests/test_port.py", "lock"], [sys.executable, "tests/simulated.py", ""], [sys.executable, "tests/test_device.py", ""]]
for *cmd, there in programs:
    for names in [[NONE]] + [[there, NONE]] * bool(there):
        r = subprocess.run(cmd + names, cwd=TOOLS + "/..", capture_output=True, text=True, timeout=100); assert r.returncode, "%s %s: exit code 0\n%s" % (" ".join(cmd), names, (r.stdout + r.stderr)[-400:])
print("%d test programs: each says so when it is asked for a test that it does not have" % len(programs))

# What tests/all.sh runs in several parts: together they are all of these tests, each of them once. With a node that only writes down what it is asked for, and says which tests a file has
D = tempfile.mkdtemp(prefix="picpak-parts-"); asked, node = D + "/asked", shutil.which("node"); os.makedirs(D + "/bin")
with open(D + "/bin/node", "w") as h: h.write("""#!/bin/bash
if [[ " $* " == *" --list "* ]]; then k=%s/$(tr / _ <<< "$1"); [ -s "$k" ] || "%s" "$@" > "$k"; exec cat "$k"; fi
echo "$SHARD $*" >> "%s"
""" % (D + "/list", node, asked))
os.chmod(D + "/bin/node", 0o755); os.makedirs(D + "/list")
def run_with(script, part):
    open(asked, "w").close(); env = {**os.environ, "PATH": D + "/bin:" + os.environ["PATH"], "TMPDIR": D}; env.pop("PART", None)          # TMPDIR: the lock for the browsers is in there, too
    subprocess.run(["bash", script], cwd=TOOLS + "/..", env={**env, **({"PART": part} if part else {})}, capture_output=True, timeout=100); return sorted(open(asked).read().replace(D, "").split("\n")[:-1])
try:
    loops = re.findall(r"(?m)^for i in ([^;]+); do \w+ \S+-\$i\"? +\S+ +env PART=\$i/(\d+) bash (\S+); done$", open(TOOLS + "/../tests/all.sh").read()); assert len(loops) == 2, loops
    for i, n, script in loops:
        n = int(n); k = subprocess.run(["bash", "-c", "echo " + i], capture_output=True, text=True).stdout.split(); assert k == [str(x + 1) for x in range(n)], (script, i, n)
        every, parts = run_with(script, None), [run_with(script, "%s/%d" % (x, n)) for x in k]
        assert len(every) > 20 and len(set(every)) == len(every) and sorted(sum(parts, [])) == every, "%s: its %d parts are not all of its tests: %s" % (script, n, set(every) ^ set(sum(parts, []))); sizes = list(map(len, parts)); assert max(sizes) - min(sizes) < 2, sizes
        print("%s: %d tests in %d parts, each of them in one" % (script, len(every), n))
finally: shutil.rmtree(D)

# And no test is forgotten: tests/all.sh starts every one, or something that it starts does. What it starts is written down by a python3 that does nothing else. (It stands in the place of the one that runs tools/evidence.py)
os.chdir(TOOLS + "/.."); D = tempfile.mkdtemp(prefix="picpak-started-"); os.makedirs(D + "/bin")
with open(D + "/bin/python3", "w") as h: h.write("#!/bin/bash\n(IFS=$'\\t'; echo \"$*\") >> '%s/asked'\n" % D)
os.chmod(D + "/bin/python3", 0o755)
try:
    r = subprocess.run(["bash", "tests/all.sh", D + "/logs"], env={**os.environ, "PATH": D + "/bin:" + os.environ["PATH"]}, capture_output=True, text=True, timeout=200); assert r.returncode == 0, r.stdout + r.stderr
    asked = [l.split("\t")[4:] for l in open(D + "/asked").read().splitlines()]
finally: shutil.rmtree(D)
NOBODY = {"tests/all.sh": "", "tests/erases.py": "counts for docs/evidence/device-erases.md", "web/test/make_fixtures.py": "has made web/test/fixtures", "web/test/browser/shots.mjs": "makes pictures for the documents", "web/test/browser/install/shots.mjs": "the same",
          "tests/measure/loader_watchdog.mjs": "ran once, on the real frame: docs/evidence/measured", "tests/measure/panel_in_loader.mjs": "the same", "tests/measure/sleep_watchdog.py": "the same", "tests/measure/sleep_watchdog/main/probe.c": "the same"}
# What stands in these is not run by them, or only single parts of it, to see whether they notice a mistake or an old version
NOT_ALL = ("tests/frame_back.sh", "tests/test_evidence.py", "tests/test_elsewhere.sh", "tests/test_docs.py", "tests/test_release.py", "tests/on_old_code.sh", "tests/reviewer_probes4.sh", "tests/reviewer_probes5.sh", "fw/test/mutants.sh", "fw/test/settings_mutants.sh", "fw/test/board/broken.sh")
files = {os.path.join(d, f) for top in ("fw/test", "tests", "web/test") for d, _, fs in os.walk(top) for f in fs if re.search(r"\.(c|sh|py|mjs)$", f) and not re.search("stubs|node_modules|tests/old", d)}
near = lambda f: [os.path.normpath(os.path.join(os.path.dirname(f), up)) for up in (".", "..", "../..")] + ["."]
def code(f):
    s = open(f, encoding="utf-8").read(); s = re.sub(r'"""[\s\S]*?"""', "", s) if f.endswith(".py") else s
    return re.sub(r"(?m)(?<!\S)%s.*$" % ("//" if f.endswith((".c", ".mjs")) else "#"), "", s)
def starts(f, files):
    """what this file starts, includes or imports, by the names in it; not in a comment. A script may name a test in C without its ending, and many files with a pattern"""
    s, by_name = code(f), lambda n: [x for x in files if os.path.basename(x) == n]
    if f.endswith(".c"): return {os.path.normpath(os.path.join(os.path.dirname(f), x)) for x in re.findall(r'(?m)^#include "(.*\.c)"', s)} & files
    found = {os.path.normpath(os.path.join(d, t.strip("/"))) for t in re.findall(r"[\w./-]+\.(?:c|sh|py|mjs)\b", s) for d in near(f)}; found |= {x[0] for t in found for x in [by_name(os.path.basename(t))] if len(x) == 1}
    if f.endswith(".py"): found |= {"tests/%s.py" % m for l in re.findall(r"(?m)^\s*(?:import|from) ([\w, ]+)", s) for m in re.split(r"\W+", l)}
    if f.endswith(".sh"):
        found |= {x for x in files if x.endswith(".c") for n in [os.path.basename(x)[:-2]] if n.startswith("test_") and re.search(r"\b%s\b" % n, s)}
        for t in " ".join(re.findall(r"\bfor \w+ in ([^;]*);", s)).split():
            if re.search(r"[*{].*\.\w+$", t): every = re.compile(re.sub(r"\\\{(.*?)\\\}", lambda m: "(?:%s)" % m[1].replace(",", "|"), re.escape(t)).replace(r"\*", "[^/]*")); found |= {x for x in files for d in near(f) if every.fullmatch(os.path.relpath(x, d))}
    return found & files
def forgotten(files):
    seen, todo = set(), [os.path.normpath(w.split("=")[-1]) for c in asked for w in c]
    while todo:
        f = todo.pop()
        if f in files and f not in seen: seen.add(f); todo += starts(f, files) if f not in NOT_ALL else []
    return files - seen - set(NOBODY), set(NOBODY) & seen, seen
def parts(f): s = code(f); t = re.findall(r"PART\[\] = \{(.*?)\};", s, re.S); return re.findall(r'\{ "(\w+)",', t[0]) if t else re.findall(r'!strcmp\(argv\[1\], "(\w+)"\)', s) if f.endswith(".c") else re.findall(r"(?m)^  async (\w+)\(t\)", s) if f.endswith("board.mjs") else re.findall(r"[a-z]\w+", re.search(r"usage: \S+ \[([a-z]\w*(?:\|\w+)+)\]", open(f).read())[1].replace("PART_N", "0"))
def named(f):
    """the words with which something is started: in the scripts beside it (without what only "all" runs), or in tests/all.sh"""
    if not f.endswith(".c"): return {w for c in asked if f in c for w in c}
    return {w for x in files if x.endswith(".sh") and os.path.dirname(x) in near(f)[:2] and f in starts(x, files) for w in re.findall(r"\w+", re.sub(r'(?ms)^if \[ "\$1" = all \]; then$.*?^fi$', "", code(x)))}

lost, needless, seen = forgotten(files); assert not lost, "nobody starts %s: tests/all.sh does not, and nothing that it starts" % ", ".join(sorted(lost)); assert not needless, needless
assert forgotten(files | {"fw/test/test_new.c", "web/test/browser/new.mjs"})[0] == {"fw/test/test_new.c", "web/test/browser/new.mjs"}, "a new test that nobody starts was not noticed"
by_hand = [f for f in sorted(seen) if (f.endswith(".c") and re.search(r"PART\[\] = |!strcmp\(argv\[1\]", code(f))) or f in ("web/test/browser/board.mjs", "tests/test_interrupted.py")]
for f in by_hand: assert parts(f), f; left = sorted(set(parts(f)) - named(f) - {"broken_0"}); assert not left, "%s has tests that nobody starts: %s" % (f, ", ".join(left)); assert "no_such_part" not in named(f)
print("%d files with tests and what belongs to them: tests/all.sh starts each of them, and all %d parts of the %d programs whose parts are named by hand" % (len(files), sum(len(parts(f)) for f in by_hand), len(by_hand)))
print("PASS evidence")
