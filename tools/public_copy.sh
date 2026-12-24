#!/bin/bash
# SPDX-License-Identifier: MIT
# A clean copy of the project, to be published: tools/public_copy.sh TARGET      (a folder that does not exist yet, outside the project)
#
# It holds the files of the last commit without the ones listed here, as one commit without any history. It appears only when the privacy check has passed in it,
# without exceptions, and when nothing in it points to a file that was left out. Never pushes, knows no address on the internet, and only reads from this repository.
# How to go on: docs/RELEASE.md. By whom the commit is: GIT_AUTHOR_NAME and GIT_AUTHOR_EMAIL, or else a name that says nothing about anybody.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=(BRIEF.md 'FIX*_BRIEF.md' docs/NEEDS_JT.md                                                      # the owner's documents
     docs/PROGRESS.md docs/REPORT.md 'docs/FIX*_REPORT.md' 'chain*' 'review*/**' 'docs/jt_photo*'       # notes of the work, reviews of versions that nobody should use any more
     'docs/evidence/*.txt' 'docs/evidence/fix[1-3]/**')                                               # and the logs of those versions
[ $# = 1 ] && [[ $1 != -* ]] || { sed -n '3,8s/^# \{0,1\}//p' "$0"; exit 1; }
stop() { echo "public copy: $*" >&2; exit 1; }
[ ! -e "$1" ] || stop "$1 is there already"
PARENT=$(cd "$(dirname "$1")" 2> /dev/null && pwd -P) || stop "there is no folder $(dirname "$1")"
TARGET=$PARENT/$(basename "$1"); HERE=$(pwd -P)
[[ $PARENT/ != "$HERE"/* ]] && ! git -C "$PARENT" rev-parse --git-dir > /dev/null 2>&1 || stop "$PARENT is part of a repository. Choose a folder outside"
[ -z "$(git status --porcelain --untracked-files=no)" ] || stop "there are changes that are not committed. The copy is made from the last commit"

T=$(mktemp -d "$PARENT/.shoebox-XXXXXX"); trap 'rm -rf "$T"' EXIT; C=$T/copy; mkdir "$C"
git archive HEAD -- . "${OUT[@]/#/:(exclude,glob)}" | tar x -C "$C"
git ls-tree -r --name-only HEAD | sort > "$T/all"; (cd "$C" && find . -type f -o -type l) | sed 's#^\./##' | sort > "$T/copy.txt"; comm -23 "$T/all" "$T/copy.txt" > "$T/left"
python3 -I - "$C" "$T/left" <<'P' || stop "nothing was made"
import os, re, sys
copy, left = sys.argv[1], open(sys.argv[2]).read().split("\n")[:-1]; bad = []
files = {os.path.relpath(os.path.join(d, n), copy) for d, _, names in os.walk(copy) for n in names}
gone = {os.path.basename(f) for f in left if f.endswith(".md")} | {re.sub("^docs/", "", os.path.dirname(f)) for f in left if f.startswith("docs/evidence/fix")}
gone = re.compile(r"(?<![A-Za-z0-9_-])(%s)(?![A-Za-z0-9_])" % "|".join(map(re.escape, sorted(gone)))) if gone else None
for f in sorted(files):
    try: text = open(os.path.join(copy, f), encoding="utf-8").read()
    except UnicodeDecodeError: continue
    for n, line in enumerate(text.split("\n"), 1):
        if gone and gone.search(line) and f not in ("tools/public_copy.sh", "tools/privacy_check.py", "tests/test_privacy.py", "tests/test_release.py"): bad.append("%s:%d speaks of %s, which is not in the copy" % (f, n, gone.search(line)[1]))
        for link in re.findall(r"\]\(<?([^)>#\s]+)", line) + re.findall(r"(?:src|href)=\"([^\"#]+)\"", line) if f.endswith(".md") else []:
            to = os.path.normpath(os.path.join(os.path.dirname(f), link))
            if not re.match(r"[a-z]+:", link) and to not in files and not os.path.isdir(os.path.join(copy, to)) and not re.match(r"\.\./\.\./releases(/|$)", to): bad.append("%s:%d: the link to %s leads nowhere" % (f, n, link))
print("\n".join(bad)); sys.exit(1 if bad else 0)
P
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null GIT_AUTHOR_NAME="${GIT_AUTHOR_NAME:-Shoebox}" GIT_AUTHOR_EMAIL="${GIT_AUTHOR_EMAIL:-shoebox@localhost}"
export GIT_COMMITTER_NAME="$GIT_AUTHOR_NAME" GIT_COMMITTER_EMAIL="$GIT_AUTHOR_EMAIL"
git init -q -b main "$C"; git -C "$C" add -A -f
python3 tools/privacy_check.py --no-exceptions "$C" || stop "nothing was made"
git -C "$C" commit -q -m "Shoebox $(cat fw/version.txt)"
[ -z "$(git -C "$C" status --porcelain --ignored)" ] && [ "$(git -C "$C" rev-list --all --count)" = 1 ] || stop "the copy is not what it should be"
mv "$C" "$TARGET"
echo "left out: $(wc -l < "$T/left") files: $(sed 's#^\(docs/evidence/fix.\)/.*#\1/#' "$T/left" | sort -u | grep -v '^docs/evidence/[^/]*\.txt$' | tr '\n' ' ')and the oldest logs"
echo "$TARGET: $(wc -l < "$T/copy.txt") files, one commit by $GIT_AUTHOR_NAME <$GIT_AUTHOR_EMAIL>. Nothing has been sent anywhere. How to go on: docs/RELEASE.md"
