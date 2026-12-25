#!/bin/bash
# SPDX-License-Identifier: MIT
# A clean copy of the project, to be published: tools/public_copy.sh [--no-test-frame] TARGET      (a folder that does not exist yet, outside the project)
#
# It holds files of the last commit, as one commit without any history: those that are in the list here. What stays private is in tools/not_public.txt. A file that is in neither list, or
# in both, stops everything: then somebody has to decide. The copy appears only when the privacy check has passed in it, without exceptions, and when nothing in it points to a file that
# was left out. That check wants to know the address of the test frame (test-frame.local); on a computer that has none say --no-test-frame.
# Never pushes, knows no address on the internet, and only reads from this repository. How to go on: docs/RELEASE.md.
# By whom the commit is: GIT_AUTHOR_NAME and GIT_AUTHOR_EMAIL, or else a name that says nothing about anybody.
set -euo pipefail
cd "$(dirname "$0")/.."
IN=(README.md LICENSE THIRD_PARTY.md .gitignore .nojekyll 'licenses/*.txt'
    docs/{DESIGN,DEVELOPER,INSTALL,PROTOCOL,RELEASE,RESTORE,USER_GUIDE}.md 'docs/images/*.png' 'docs/screenshots/*.png' docs/evidence/{README,device-erases}.md docs/evidence/fix5/{MANIFEST.json,MANIFEST.md,'*.txt'} docs/evidence/measured/{README.md,'*.txt'}
    fw/{build.sh,idf.sh,check_no_radio.py,CMakeLists.txt,libraries.txt,partitions.csv,sdkconfig.defaults,version.txt} fw/main/{'*.c','*.h',CMakeLists.txt}
    fw/prebuilt/{SHA256SUMS,manifest.json,link-audit.json,picpak_family.bin} 'fw/test/**/*.'{c,h,py,sh} fw/test/{formats,old_settings}.txt
    web/{build.mjs,picpak.html,install.html,package.json,package-lock.json} web/assets/{heic.wasm,yunet.bin} web/heic-wasm/{Cargo.toml,Cargo.lock,rust-toolchain.toml,build.sh,'src/*.rs'}
    'web/src/*.'{js,html,css} 'web/test/**/*.'{mjs,c,py,sh} 'web/test/fixtures/*' 'web/tools/*.py' 'tests/**/*.'{py,sh,mjs} tests/old/earlier.txt
    tests/measure/sleep_watchdog/{CMakeLists.txt,sdkconfig.defaults,main/CMakeLists.txt,main/probe.c} 'tools/*.'{py,sh,mjs})
OUT=(); [ ! -f tools/not_public.txt ] || mapfile -t OUT < <(sed -n 's/^!//; /^[^#]/p' tools/not_public.txt)
KNOWN=--known-frame; [ "${1:-}" != --no-test-frame ] || { KNOWN=; shift; }
[ $# = 1 ] && [[ $1 != -* ]] || { sed -n '3,10s/^# \{0,1\}//p' "$0"; exit 1; }
stop() { echo "public copy: $*" >&2; exit 1; }
[ ! -e "$1" ] || stop "$1 is there already"
PARENT=$(cd "$(dirname "$1")" 2> /dev/null && pwd -P) || stop "there is no folder $(dirname "$1")"
TARGET=$PARENT/$(basename "$1"); HERE=$(pwd -P)
[[ $PARENT/ != "$HERE"/* ]] && ! git -C "$PARENT" rev-parse --git-dir > /dev/null 2>&1 || stop "$PARENT is part of a repository. Choose a folder outside"
[ -z "$(git status --porcelain --untracked-files=no)" ] || stop "there are changes that are not committed. The copy is made from the last commit"

T=$(mktemp -d "$PARENT/.shoebox-XXXXXX"); trap 'rm -rf "$T"' EXIT; C=$T/copy; mkdir "$C"
listed() { [ $# = 0 ] || git ls-files -- "${@/#/:(glob)}" | sort; }          # nothing is changed here, so what git has now is the last commit
git ls-files | sort > "$T/all"; listed "${IN[@]}" > "$T/copy.txt"; listed "${OUT[@]}" > "$T/left"
none=$(sort -u "$T/copy.txt" "$T/left" | comm -23 "$T/all" -) both=$(comm -12 "$T/copy.txt" "$T/left")
[ -z "$none$both" ] || stop "it has to be decided first what may be published. In neither list: $(echo ${none:-none}). In both: $(echo ${both:-none}). The lists: IN in this script, and tools/not_public.txt"
git archive HEAD | tar x -C "$C" --verbatim-files-from -T "$T/copy.txt"
python3 -I - "$C" "$T/left" <<'P' || stop "nothing was made"
import os, re, sys
copy, left = sys.argv[1], open(sys.argv[2]).read().split("\n")[:-1]; bad = []
files = {os.path.relpath(os.path.join(d, n), copy) for d, _, names in os.walk(copy) for n in names}
gone = {os.path.basename(f) for f in left if f.endswith(".md")} - {os.path.basename(f) for f in files} | {re.sub("^docs/", "", os.path.dirname(f)) for f in left if f.startswith("docs/evidence/fix")}
gone = re.compile(r"(?<![A-Za-z0-9_-])(%s)(?![A-Za-z0-9_])" % "|".join(map(re.escape, sorted(gone)))) if gone else None
for f in sorted(files):
    try: text = open(os.path.join(copy, f), encoding="utf-8").read()
    except UnicodeDecodeError: continue
    for n, line in enumerate(text.split("\n"), 1):
        if gone and gone.search(line): bad.append("%s:%d speaks of %s, which is not in the copy" % (f, n, gone.search(line)[1]))
        for link in re.findall(r"\]\(<?([^)>#\s]+)", line) + re.findall(r"(?:src|href)=\"([^\"#]+)\"", line) if f.endswith(".md") else []:
            to = os.path.normpath(os.path.join(os.path.dirname(f), link))
            if not re.match(r"[a-z]+:", link) and to not in files and not os.path.isdir(os.path.join(copy, to)) and not re.match(r"\.\./\.\./releases(/|$)", to): bad.append("%s:%d: the link to %s leads nowhere" % (f, n, link))
print("\n".join(bad)); sys.exit(1 if bad else 0)
P
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_SYSTEM=/dev/null GIT_AUTHOR_NAME="${GIT_AUTHOR_NAME:-Shoebox}" GIT_AUTHOR_EMAIL="${GIT_AUTHOR_EMAIL:-shoebox@localhost}"
export GIT_COMMITTER_NAME="$GIT_AUTHOR_NAME" GIT_COMMITTER_EMAIL="$GIT_AUTHOR_EMAIL"
git init -q -b main "$C"; git -C "$C" add -A -f
python3 tools/privacy_check.py --no-exceptions $KNOWN "$C" || stop "nothing was made"
git -C "$C" commit -q -m "Shoebox $(cat fw/version.txt)"
[ -z "$(git -C "$C" status --porcelain --ignored)" ] && [ "$(git -C "$C" rev-list --all --count)" = 1 ] || stop "the copy is not what it should be"
mv "$C" "$TARGET"
echo "left out: $(wc -l < "$T/left") files: $(sed 's#^\(docs/evidence/\).*#\1#' "$T/left" | sort | uniq -c | sed 's/^ *1 //; s/^ *\([0-9]*\) \(.*\)/\2 (\1)/' | tr '\n' ' ')"
echo "$TARGET: $(wc -l < "$T/copy.txt") files, one commit by $GIT_AUTHOR_NAME <$GIT_AUTHOR_EMAIL>. Nothing has been sent anywhere. How to go on: docs/RELEASE.md"
