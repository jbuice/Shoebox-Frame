#!/bin/bash
# SPDX-License-Identifier: MIT
# The files of a release, in dist/: tools/release.sh [--no-test-frame]       (everything else that belongs to a release: docs/RELEASE.md)
#
#   picpak.html, install.html   the two pages, byte for byte as in web/
#   SHA256SUMS                  their checksums
#   RELEASE_NOTES.md            the text for the release: what README.md says about this version, which file is for what, how to compare the checksums
#
# It stops if anything is not what was built and tested: changes that are not committed, different version numbers, pages or a program that do not come from these
# sources, a test that is missing or has failed (tools/evidence.py), something private in the project (tools/privacy_check.py). That check wants to know the address of the test frame
# (test-frame.local); on a computer that has none say --no-test-frame. Uploads nothing.
set -euo pipefail
cd "$(dirname "$0")/.."
KNOWN=--known-frame; [ "${1:-}" != --no-test-frame ] || { KNOWN=; shift; }
[ $# = 0 ] || { sed -n '3,11s/^# \{0,1\}//p' "$0"; exit 1; }
stop() { echo "release: $*" >&2; exit 1; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; mkdir "$T/dist"
v=$(cat fw/version.txt); [[ $v =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || stop "fw/version.txt does not hold a version number"
[ -z "$(git status --porcelain)" ] || stop "there are changes that are not committed"
[ -z "$(git tag -l "v$v")" ] || [ "$(git rev-parse "v$v^{commit}")" = "$(git rev-parse HEAD)" ] || stop "v$v is another commit already. A release never changes: this one needs a new number"
grep -qF "\"version\": \"$v\"" fw/prebuilt/manifest.json || stop "the program in fw/prebuilt is not version $v: fw/build.sh"
(cd fw/prebuilt && sha256sum --quiet --strict -c SHA256SUMS) || stop "the program in fw/prebuilt is not the one that was built: fw/build.sh"
awk -v v="- \`v$v\`:" 'index($0, v) == 1 { on = 1; sub(/^- /, "") } on && !/^`v|^  / { exit } on { sub(/^  /, ""); print }' README.md > "$T/new"
[ -s "$T/new" ] || stop "README.md, \"Versions\", says nothing about v$v"
node web/build.mjs "$T/dist" > "$T/log" 2>&1 || { cat "$T/log"; stop "the pages cannot be built"; }
for f in picpak.html install.html; do cmp "$T/dist/$f" "web/$f" || stop "web/$f is not what the sources give: node web/build.mjs"; done
[ "$(ls "$T/dist" | tr '\n' ' ')" = "install.html picpak.html " ] || stop "web/build.mjs has made something else than the two pages"
python3 tools/privacy_check.py $KNOWN || stop "nothing private may be in a release"
python3 tools/evidence.py check || stop "the tests of this version are not complete: docs/RELEASE.md"
(cd "$T/dist" && sha256sum install.html picpak.html > SHA256SUMS)
READY=1; grep -q '^> .*Not ready to install yet' README.md && READY=
{
  [ $READY ] || printf '**This is a version for testing, not ready to be installed by everybody yet.** See the note at the top of the README.\n\n'
  cat "$T/new"
  cat <<N

**Which file?** Save them in the same folder and open them from there, in Chrome or Edge on a computer. Neither of them loads anything from the internet or sends anything there.
- \`install.html\`: puts Shoebox on a frame, after saving a full copy of its original software; updates it; goes back to the original software. The guide: \`docs/INSTALL.md\`.
- \`picpak.html\`: the photo page for every day. This file is all that somebody needs who has got a frame with Shoebox on it. The guide: \`docs/USER_GUIDE.md\`.

**Is the file complete?** Its SHA-256 has to be the one here (Windows: \`certutil -hashfile install.html SHA256\`, Mac: \`shasum -a 256 install.html\`, Linux: \`sha256sum install.html\`):

\`\`\`
$(cat "$T/dist/SHA256SUMS")
\`\`\`

Both contain the program for the frame, version $v, build $(sed -n 's/.*"build": "\([0-9a-f]*\)".*/\1/p' fw/prebuilt/manifest.json). Not affiliated with PICPAK.
N
} > "$T/dist/RELEASE_NOTES.md"
rm -rf dist; mv "$T/dist" dist; ls -l dist | tail -n +2
[ $READY ] && echo "release $v: ready in dist/. Nothing was uploaded. How to go on: docs/RELEASE.md" ||
  echo "release $v: in dist/, as a version for testing (pre-release): README.md still says \"Not ready to install yet\". Nothing was uploaded. How to go on: docs/RELEASE.md"
