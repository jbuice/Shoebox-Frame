#!/bin/bash
# SPDX-License-Identifier: MIT
# Everything that can be tested without a frame:
#
#   tests/all.sh [FOLDER for the logs [PATTERN of names]]        docs/evidence/fix4 for the logs of a version; nothing: a new folder in /tmp
#   tests/all.sh --list                                          the names of all logs, for tools/evidence.py
#
# Each log is written by tools/evidence.py: what was run, with which program and pages, on what, and how it ended. True only if every part has passed. A part that cannot run here (the
# reviewer's programs and the history of the project are not in a public copy) says "NOT RUN", and that is no success either.
# It needs what the documents name in docs/DEVELOPER.md: ESP-IDF, Node.js with the packages of web/, Playwright. The pages have to be built: node web/build.mjs.
# PICPAK_JOBS: how many processors may be used, 12 at most. Each part keeps to the memory that fw/test/limits.sh allows.
# Three parts run at a time. Those that open browsers take one of the three places, one after the other, and none of them has more than three browsers at once: these tests run by the real
# clock, and a page that gets no processor looks like one that hangs.
cd "$(dirname "$0")/.." || exit 1
LIST=; [ "$1" != --list ] || LIST=1
if [ ! $LIST ]; then
  for f in web/picpak.html web/install.html; do [ -f "$f" ] || { echo "missing: $f (node web/build.mjs)"; exit 1; }; done
  . fw/test/limits.sh; ONLY=${2:-.}; OUT=${1:-$(mktemp -d)}; mkdir -p "$OUT" && OUT=$(cd "$OUT" && pwd) || exit 1
  T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; ALL=${PICPAK_JOBS:-$(nproc)}; ALL=$((ALL < 12 ? ALL : 12)); PLACES=$((ALL < 3 ? ALL : 3)); export PICPAK_JOBS=$((ALL / PLACES)) LIMIT=${LIMIT:-7200}
fi
one() {   # name of the log, what it ran on, command
  local log=$1 on=$2 t=$SECONDS rc s; shift 2; python3 tools/evidence.py run "$on" "$OUT/$log.txt" "$@"; rc=$?
  case $rc in 0) s=passed ;; 2) s="NOT RUN" ;; *) s=FAILED ;; esac; echo "$s" > "$T/$log"; printf '%-34s %-8s %5d s\n' "$log.txt" "$s" $((SECONDS - t))
}
names=() pages=() others=()
part() { local -n list=$1; shift; if [ $LIST ]; then echo "$1.txt"; elif [[ $1 =~ $ONLY ]]; then names+=("$1"); list+=("$(printf '%q ' one "$@")"); fi; }
go() { part others "$@"; }; page() { part pages "$@"; }       # page: it opens browsers
in_line() { local c; [ "$PICPAK_JOBS" -le 3 ] || PICPAK_JOBS=3; for c; do eval "$c"; done; }
SIM=simulated BOARD=tests/simulated_bridge.py

# The long ones first, so that nothing is left to wait for at the end
page page-browser         $SIM  bash web/test/browser/run.sh
go firmware-lives         $SIM  bash tests/lives.sh
go observer               $SIM  bash fw/test/board/observer.sh
go whole-life             $SIM  bash tests/whole_life.sh
page reviewer-probes      $SIM  bash tests/reviewer_probes4.sh
for p in $(bash tests/on_old_code.sh --list); do case $p in page*) how=page ;; *) how=go ;; esac; $how "old-code-$p" $SIM bash tests/on_old_code.sh "$p"; done
go firmware-build         none  bash fw/build.sh compare
go firmware-parts         $SIM  bash fw/test/run.sh
go page-parts             $SIM  bash web/test/run.sh
# On the simulated board: what tests/frame_back.sh does with the real frame, and everything that a real frame does not get (board_only there), in that order. This board has no loader and no real clock
program=-release
while read -r what name parts; do
  case "$what $name" in "flash to-bench") program= ;; "device page"*) program=-release ;; "device drift") ;; device*) go "board-$name" $SIM python3 tests/simulated.py $program $parts ;; esac
done < <(grep -E '^  (flash|device) ' tests/frame_back.sh)
for v in 4a006b4:1.2.0 cb4f887:1.3.0; do go "owner-from-${v#*:}" $SIM python3 tests/test_owner.py "${v%:*}"; page "migration-from-${v#*:}" $SIM bash tests/migration.sh "${v%:*}"; done
for p in updates original_0 original_1 left_alone; do go "interrupted-$p" $SIM python3 tests/test_interrupted.py $p; done
go interrupted-broken     $SIM  python3 tests/test_interrupted.py broken_updates_5:before broken_updates_9:after broken_original_3:before broken_original_8:after      # four of all commands that can fail
page page-photos          $SIM  env PY=$BOARD node web/test/browser/device.mjs photos
page page-photos-sides    $SIM  env PY=$BOARD UPRIGHT=1,3 node web/test/browser/device.mjs photos       # upright photos for both sides are there already: the page has a question
page page-update          $SIM  node web/test/browser/device.mjs rehearsal
page page-trouble-1       $SIM  node web/test/browser/board.mjs calm lost settings row
page page-trouble-2       $SIM  node web/test/browser/board.mjs picture cable erase unread
page page-trouble-3       $SIM  env SLOWFLASH=1 node web/test/browser/board.mjs lost
page page-served          none  node tests/served.mjs
# The tools, and what belongs to a public project
for t in port device evidence privacy release docs; do go "tools-$t" none python3 tests/test_$t.py; done
go tools-judge            none  bash tests/test_judge.sh
go tools-judge-lives      $SIM  bash fw/test/board/broken.sh
go tools-judge-store      $SIM  bash fw/test/mutants.sh
go privacy                none  python3 tools/privacy_check.py
go licences               none  python3 tools/make_notices.py check
[ ! $LIST ] || exit 0

[ ${#pages[@]} = 0 ] || job in_line "${pages[@]}"
for c in "${others[@]}"; do job eval "$c"; done
jobs_done; no=$(cd "$T" && grep -Lx passed "${names[@]}" | tr '\n' ' '); echo "logs: $OUT"
[ ${#names[@]} -gt 0 ] || { echo "no part is called like that"; exit 1; }
[ "$no" ] || { [ "$ONLY" = . ] && echo "EVERYTHING WITHOUT A FRAME PASSED (${#names[@]} logs)" || echo "these ${#names[@]} have passed, the others were not run"; exit 0; }
echo "NOT EVERYTHING HAS PASSED: $no"; (cd "$T" && grep -qx FAILED "${names[@]}") && exit 1 || exit 2
