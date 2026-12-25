#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""tools/public_copy.sh and tools/release.sh on clones of this project: what they make, what they refuse, and that they send nothing and change nothing. The commands in
docs/RELEASE.md, section 3, are run exactly as they stand there, twice, with a folder in place of GitHub. Tests the last commit, with the tools as they are now."""
import os, re, shutil, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.realpath(__file__))); n = 0
ID = {"GIT_CONFIG_GLOBAL": "/dev/null", "GIT_AUTHOR_NAME": "test", "GIT_AUTHOR_EMAIL": "test@localhost", "GIT_COMMITTER_NAME": "test", "GIT_COMMITTER_EMAIL": "test@localhost"}
# Somebody's folder for temporary files may lie in a repository. So this one always does. The clones in it are not part of that one: git is told not to look for a repository above them
TOP = os.path.realpath(tempfile.mkdtemp(prefix="picpak-release-")); subprocess.run(["git", "init", "-q", TOP], check=True); T = TOP + "/tmp"; os.mkdir(T)
CLEAN = {**{k: v for k, v in os.environ.items() if not k.startswith("GIT_")}, "GIT_CEILING_DIRECTORIES": TOP}
NOTE = "NOTE%d.md" % os.getpid()          # a file that this test has made up, so that no file of the project speaks of it
MAC = ":".join("%02X" % ((b | 4) & 0xFC if i == 0 else b) for i, b in enumerate(os.urandom(6)))          # as a maker gives it: the test frame of these clones

def sh(cmd, cwd, env=None, ok=True):
    r = subprocess.run(cmd, cwd=cwd, shell=isinstance(cmd, str), executable="/bin/bash" if isinstance(cmd, str) else None, capture_output=True, text=True, env={**CLEAN, **(env or {})})
    assert not ok or r.returncode == 0, "%s\n%s" % (cmd, r.stdout + r.stderr); return r.returncode, r.stdout + r.stderr
def git(d, *a): return sh(["git", *a], d, ID)[1].strip()
def put(d, f, s, commit=True):
    with open("%s/%s" % (d, f), "w", encoding="utf-8") as h: h.write(s)
    if commit: git(d, "add", "-A", "-f", f); git(d, "commit", "-q", "-m", "change")
def text(d, f): return open("%s/%s" % (d, f), encoding="utf-8").read()
def project():
    """a clone of this project, with the tools and the documents of the working folder; with a test frame; and with a list of the logs, which is made when all tests have been run"""
    global n; n += 1; d = "%s/project%d" % (T, n)
    sh(["git", "clone", "-q", "--shared", "--no-checkout", ROOT, d], T); git(d, "checkout", "-q", "--detach", git(ROOT, "rev-parse", "HEAD"))
    for f in ("tools/public_copy.sh", "tools/release.sh", "tools/privacy_check.py", "tools/evidence.py", "tools/not_public.txt", "docs/RELEASE.md", "README.md", ".gitignore"):
        if os.path.exists("%s/%s" % (ROOT, f)): shutil.copy("%s/%s" % (ROOT, f), "%s/%s" % (d, f))
    os.makedirs(d + "/docs/evidence/fix5", exist_ok=True)
    for f in ("MANIFEST.md", "MANIFEST.json"):
        if not os.path.exists("%s/docs/evidence/fix5/%s" % (d, f)): put(d, "docs/evidence/fix5/" + f, "{}\n")
    put(d, "test-frame.local", "mac = %s\ncopy = none\n" % MAC, commit=False)
    if git(d, "tag", "-l", "v" + text(d, "fw/version.txt").strip()): git(d, "tag", "-d", "v" + text(d, "fw/version.txt").strip())       # after the release this test has to go on working
    git(d, "remote", "remove", "origin"); git(d, "add", "-A"); git(d, "commit", "-q", "--allow-empty", "-m", "as it is now")
    if os.path.exists(ROOT + "/web/node_modules"): os.symlink(os.path.realpath(ROOT + "/web/node_modules"), d + "/web/node_modules")
    return d
def state(d): return [git(d, *a) for a in (["for-each-ref"], ["status", "--porcelain"], ["config", "--local", "--list"], ["rev-parse", "HEAD"], ["stash", "list"])]

# a git that writes down what it is asked for, so that "never pushes" is seen from outside
os.makedirs(T + "/bin"); REAL = shutil.which("git")
with open(T + "/bin/git", "w") as h: h.write('#!/bin/bash\necho "$*" >> %s/asked\nexec %s "$@"\n' % (T, REAL))
for name in ("curl", "wget", "gh", "ssh"):
    with open(T + "/bin/" + name, "w") as h: h.write('#!/bin/bash\necho "%s $*" >> %s/asked\nexit 1\n' % (name, T))
for f in os.listdir(T + "/bin"): os.chmod(T + "/bin/" + f, 0o755)
SPY = {"PATH": T + "/bin:" + os.environ["PATH"]}
def sent_nothing(any=True):
    asked = open(T + "/asked").read() if os.path.exists(T + "/asked") else ""; open(T + "/asked", "w").close()
    bad = [l for l in asked.split("\n") if re.search(r"(^|\s)(push|fetch|pull|clone|remote|ls-remote|submodule|send-email|curl|wget|gh|ssh)(\s|$)", l)]; assert (asked or not any) and not bad, bad
def refuses(d, cmd, say, left):
    before = state(d); code, out = sh(cmd, d, SPY, ok=False); assert code != 0 and say in out, "exit %d, not '%s':\n%s" % (code, say, out)
    assert not os.path.exists(left), left; assert not [f for f in os.listdir(T) if f.startswith(".shoebox")]; assert state(d) == before; sent_nothing(any=False)      # some refusals come before git is asked at all

try:
    # ------------------------------------------------------------------ the public copy
    P = project(); before = state(P); C = T + "/copy"; code, out = sh(["tools/public_copy.sh", C], P, SPY); sent_nothing(); assert state(P) == before
    files = git(C, "ls-files").split("\n"); have = set(files)
    assert git(C, "rev-list", "--all", "--count") == "1" and git(C, "remote") == "" and git(C, "status", "--porcelain") == "" and git(C, "log", "-1", "--format=%an <%ae> %cn <%ce>") == "Shoebox <shoebox@localhost> Shoebox <shoebox@localhost>"
    assert git(C, "branch", "--show-current") == "main" and git(C, "count-objects") and not os.path.exists(C + "/.git/objects/info/alternates"), "it is on its own"
    for f in ("web/picpak.html", "fw/prebuilt/picpak_family.bin", "fw/main/main.c", "README.md", "LICENSE", "docs/USER_GUIDE.md", "docs/evidence/README.md", "tests/all.sh"): assert f in have, f
    private = [l.strip().lstrip("!") for l in text(P, "tools/not_public.txt").split("\n") if l and l[0] != "#"] if os.path.exists(P + "/tools/not_public.txt") else []
    left = set(git(P, "ls-files", "--", *(":(glob)" + p for p in private)).split("\n")) if private else set(); every = set(git(P, "ls-files").split("\n"))
    assert have | left == every and not have & left, "what is not in the copy is on the list: %s" % ((every - have) ^ left); bad = [f for f in files if re.search(r"^docs/.*\.jpe?g$|\.local$|(^|/)(backups|owner-photos[^/]*)/", f)]; assert not bad, bad
    for f in files: assert open("%s/%s" % (C, f), "rb").read() == open("%s/%s" % (P, f), "rb").read(), f
    sh([sys.executable, "tests/test_docs.py"], C)                              # and its documents name nothing that is not in it
    print("a copy: %d of %d files, one commit by nobody, no remote; the project is as it was, and nothing was sent" % (len(files), len(git(P, "ls-files").split("\n"))))

    X = T + "/none"; go = ["tools/public_copy.sh", X]
    log = "docs/evidence/fix5/a.txt"; d = project(); put(d, log, "opened %s\n" % MAC); refuses(d, go, log + ":1: the address of a device", X)
    d = project(); put(d, log, "half of it: %s\n" % MAC[9:]); refuses(d, go, log + ":1: the second half of the test frame's address", X)
    os.unlink(d + "/test-frame.local"); refuses(d, go, "no test-frame.local", X); refuses(d, ["tools/release.sh"], "", d + "/dist")
    d = project(); os.unlink(d + "/test-frame.local"); sh(["tools/public_copy.sh", "--no-test-frame", X], d, SPY); sent_nothing(); shutil.rmtree(X)
    for f in (NOTE, "docs/" + NOTE, "docs/evidence/fix6/a.txt", "tests/results.txt", "fw/main/notes.md"):
        d = project(); os.makedirs(os.path.dirname("%s/%s" % (d, f)), exist_ok=True); put(d, f, "nothing\n"); refuses(d, go, "In neither list: %s. In both: none" % f, X)
    d = project(); put(d, "docs/" + NOTE, "nothing\n"); put(d, "tools/not_public.txt", "".join(p + "\n" for p in ["docs/" + NOTE, "README.md", "tools/not_public.txt"] + private)); refuses(d, go, "In neither list: none. In both: README.md", X)
    put(d, "tools/not_public.txt", text(d, "tools/not_public.txt").replace("README.md\n", "", 1)); sh(go, d, SPY); assert not os.path.exists(X + "/docs/" + NOTE) and not os.path.exists(X + "/tools/not_public.txt"); sent_nothing(); shutil.rmtree(X)
    put(d, "docs/USER_GUIDE.md", text(d, "docs/USER_GUIDE.md") + "\nMore in %s.\n" % NOTE); refuses(d, go, "speaks of %s, which is not in the copy" % NOTE, X)
    d = project(); put(d, "README.md", text(d, "README.md") + "\nSee [this](docs/NOTHING.md).\n"); refuses(d, go, "the link to docs/NOTHING.md leads nowhere", X)
    d = project(); put(d, "README.md", text(d, "README.md") + "\nmore\n", commit=False); refuses(d, go, "not committed", X)
    os.makedirs(T + "/full"); code, out = sh(["tools/public_copy.sh", T + "/full"], P, SPY, ok=False); assert code and "there already" in out; sent_nothing(any=False)
    refuses(P, ["tools/public_copy.sh", P + "/docs/copy"], "part of a repository", P + "/docs/copy"); refuses(P, ["tools/public_copy.sh", C + "/copy"], "part of a repository", C + "/copy")
    print("refused, and nothing left behind: an address, one that nobody can look for, a new file that is in neither list, or in both, a dead link, a file that is left out, changes that are not committed, a folder that is there, a folder in a repository")

    # ------------------------------------------------------------------ the commands of docs/RELEASE.md that send something, as they stand there
    doc = text(P, "docs/RELEASE.md"); block = re.search(r"## 3\..*?\n```\n(.*?)\n```", doc, re.S)[1]; version = text(P, "fw/version.txt").strip(); hub = T + "/hub.git"; sh(["git", "init", "-q", "--bare", "-b", "main", hub], T)
    documented = re.search(r"tag -a v([\d.]+)", block)[1]; assert block.count(documented) >= 5 and "git@github.com:ACCOUNT/REPOSITORY.git" in block, block
    said = set(re.findall(r"(?:shoebox-|\bv|Shoebox )(\d+\.\d+\.\d+)", doc)); assert said == {version}, "docs/RELEASE.md is about version %s, fw/version.txt about %s: whoever pastes its commands gives the release a wrong number" % (" and ".join(sorted(said)), version)
    for c in re.findall(r"\bgit [^\n`]*", doc):          # whoever stands in the working repository sends nothing of it
        assert c.startswith("git -C ~/shoebox") or not re.search(r" (push|remote|fetch|reset|commit|tag|merge|pull)\b", c), "a command that works in any folder: " + c
    def publish(d, v, first=False, commands=block, stop="set -e\n"):
        lines = [l for l in commands.replace(documented, v).replace("git@github.com:ACCOUNT/REPOSITORY.git", hub).replace("~/", T + "/").split("\n") if not first or not re.search(" (fetch|reset|commit) ", l)]
        return sh(stop + "\n".join(lines), d, {"GIT_CONFIG_GLOBAL": "/dev/null"}, ok=bool(stop))[1]
    d = project(); put(d, "docs/" + NOTE, "nothing\n"); before = state(d)          # typed or pasted to the end, although the copy was refused
    out = publish(d, version, stop=""); assert "In neither list" in out and git(hub, "for-each-ref") == "" and state(d) == before and git(d, "remote") == "", out
    publish(P, version, True); assert git(hub, "log", "--format=%s %an", "main") == "Shoebox %s Shoebox" % version and git(hub, "tag") == "v" + version
    new = "docs/evidence/fix5/new.txt"; d = project(); put(d, "fw/version.txt", "9.8.7\n"); put(d, new, "new\n"); publish(d, "9.8.7")
    assert git(hub, "log", "--format=%s", "main") == "Shoebox 9.8.7\nShoebox " + version and git(hub, "tag") == "v%s\nv9.8.7" % version and git(hub, "show", "main:" + new) == "new", git(hub, "log", "--stat", "main")
    now = sorted(git(hub, "diff", "--name-only", "main~1", "main").split("\n")); assert now == [new, "fw/version.txt"], "the second commit holds what has changed, and nothing else: %s" % now
    publish(d, "9.8.7", commands=re.search(r"`(git [^`]*push origin [^`]*refs/heads/release)`", doc)[1]); assert git(hub, "rev-parse", "release") == git(hub, "rev-parse", "main")
    print("the commands in docs/RELEASE.md, as they stand there: a first release, a second one on top of it, the branch for GitHub Pages; and when the copy is refused nothing is sent, whoever goes on")

    # ------------------------------------------------------------------ the files of a release
    if not os.path.exists(ROOT + "/web/node_modules"): sys.exit("web/node_modules is needed for the rest")
    def ready():
        d = project(); put(d, "tools/evidence.py", 'import sys; print("evidence: a stand-in, %s" % sys.argv[1:]); sys.exit(sys.argv[1:] != ["check"])\n'); return d
    P = ready(); before = state(P); code, out = sh(["tools/release.sh"], P, SPY); sent_nothing(); assert state(P) == before
    assert sorted(os.listdir(P + "/dist")) == ["RELEASE_NOTES.md", "SHA256SUMS", "install.html", "picpak.html"]; sh(["sha256sum", "-c", "--strict", "SHA256SUMS"], P + "/dist")
    for f in ("install.html", "picpak.html"): assert open("%s/dist/%s" % (P, f), "rb").read() == open("%s/web/%s" % (P, f), "rb").read(), f
    notes = text(P, "dist/RELEASE_NOTES.md"); assert "`v%s`:" % version in notes and text(P, "dist/SHA256SUMS").strip() in notes and "`v1.3.0`" not in notes and "docs/INSTALL.md" in notes, notes
    warns = "Not ready to install yet" in text(P, "README.md"); assert warns == ("version for testing" in notes) == ("pre-release" in out), out
    if warns:
        d = ready(); put(d, "README.md", re.sub(r"(?m)^> .*\n", "", text(d, "README.md"))); code, out = sh(["tools/release.sh"], d, SPY); sent_nothing(); assert "ready in dist/" in out and "for testing" not in text(d, "dist/RELEASE_NOTES.md"), out
    git(P, "tag", "v" + version); sh(["tools/release.sh"], P, SPY); sent_nothing()
    print("the files of a release: both pages as in web/, their checksums, the notes; a version for testing is called so")
    for what, change, say in (("a page that nobody has built", lambda d: put(d, "web/picpak.html", text(d, "web/picpak.html") + " "), "is not what the sources give"), ("a changed source", lambda d: put(d, "web/src/style.css", text(d, "web/src/style.css") + "\nb{color:red}\n"), "is not what the sources give"),
                              ("another number", lambda d: put(d, "fw/version.txt", "9.8.7\n"), "is not version 9.8.7"), ("another program", lambda d: put(d, "fw/prebuilt/link-audit.json", "{}"), "not the one that was built"),
                              ("a version without a text", lambda d: put(d, "README.md", text(d, "README.md").replace("- `v%s`:" % version, "- something:")), "says nothing about v" + version), ("something private", lambda d: put(d, "docs/log.txt", MAC + "\n"), "nothing private"),
                              ("tests that are not complete", lambda d: put(d, "tools/evidence.py", "import sys; sys.exit(1)\n"), "tests of this version are not complete"), ("not committed", lambda d: put(d, "docs/new.md", "new\n", commit=False), "not committed"),
                              ("a number that was used", lambda d: (git(d, "tag", "v" + version), put(d, "docs/new.md", "new\n")), "is another commit already")):
        d = ready(); change(d); refuses(d, ["tools/release.sh"], say, d + "/dist"); shutil.rmtree(d)
    print("refused: pages or a program that do not come from the sources, a number that does not fit or was used, no text, something private, tests that are missing, changes that are not committed")
finally: shutil.rmtree(TOP)
print("PASS release")
