#!/bin/bash
# Everything that can be tested without a frame, three scripts at a time: tests/all.sh [FOLDER for the logs [PATTERN of names]]
# Each log begins with the commit, the time and the command, and ends with the exit code. True only if every one of them has passed.
cd "$(dirname "$0")/.." || exit 1
. fw/test/limits.sh
OUT=${1:-$(mktemp -d)}; ONLY=${2:-.}; mkdir -p "$OUT" && OUT=$(cd "$OUT" && pwd) || exit 1
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
commit=$(git rev-parse --short HEAD); changed=$(git status --porcelain --untracked-files=no | awk '{print $2}' | grep -v '^docs/' | tr '\n' ' ')
PLACES=3; export PICPAK_JOBS=4
one() {   # name of the log, command
  local f="$OUT/$1" t=$SECONDS rc; shift
  { echo "commit $commit${changed:+ with changes in $changed}, $(date -u '+%Y-%m-%d %H:%M UTC'), no hardware"; echo "\$ $*"; } > "$f"
  "$@" >> "$f" 2>&1; rc=$?; sed -i "s#$PWD/##g; s#$HOME#~#g" "$f"        # where this computer keeps the project is nobody's business
  echo "exit code $rc" >> "$f"; printf '%-34s %s  %4d s\n' "$(basename "$f")" "$([ $rc = 0 ] && echo passed || echo FAILED)" $((SECONDS - t))
  return $rc
}
names=(); go() { [[ $1 =~ $ONLY ]] || return 0; names+=("$1"); job one "$@"; }

# The random lives of a frame: twelve ranges of seeds, four at a time, with every kind of trouble
chance() {
  STORY=test_chance.c bash fw/test/board/build.sh "$T/chance" || return 1
  PLACES=4; pids=(); local i n=${SEEDS:-240}
  for ((i = 0; i < 12; i++)); do job sh -c "'$T/chance' $((i * n / 12 + 1)) $(((i + 1) * n / 12)) > '$T/chance_$(printf %02d $i)' 2>&1"; done
  jobs_done; local rc=$?; cat "$T"/chance_*; return $rc
}
# One command to the chip fails, before or after it has done its work; what the script says then has to help. Four of the 64 cases
broken() { local p; for p in updates_5:before updates_9:after original_3:before original_8:after; do python3 tests/test_interrupted.py "broken_$p" || return 1; done; }
stories() { bash fw/test/board/build.sh "$T/board" && "$T/board"; }

# the long ones first
go page-browser-tests.txt     bash web/test/browser/run.sh
go board-chance.txt           chance
for part in firmware installer page firmware2 tests2 page2 $(sed -n 's/^\([a-z0-9]*3\)() {.*/\1/p' tests/old/round3_*.sh); do go "old-code-$part.txt" bash tests/on_old_code.sh "$part"; done
go page-unit-tests.txt        bash web/test/run.sh
go simulated-device-1.txt     python3 tests/simulated.py storage schedule panel offscreen failures doubts
go simulated-device-2.txt     python3 tests/simulated.py wake cable lowbatt stuck crash sleep full erased
go simulated-device-3.txt     python3 tests/simulated.py rounds
go simulated-device-4.txt     python3 tests/simulated.py -release release storage schedule panel offscreen rounds
go simulated-device-5.txt     python3 tests/simulated.py gate miss arming hangs damaged
go simulated-device-6.txt     python3 tests/simulated.py endless shortwakes
go page-on-board-1.txt        env PY="$PWD/tests/simulated_bridge.py" node web/test/browser/device.mjs photos
go page-on-chip.txt           tests/simulated_cycle.sh
go owner-on-board.txt         python3 tests/test_owner.py
for p in updates original_0 original_1; do go "interrupted-on-chip-$p.txt" python3 tests/test_interrupted.py $p; done
go interrupted-on-chip-broken.txt broken
go page-on-board-2.txt        node web/test/browser/board.mjs calm lost settings
go page-on-board-3.txt        node web/test/browser/board.mjs picture cable erase
go page-on-board-4.txt        env SLOWFLASH=1 node web/test/browser/board.mjs lost
go migration.txt              tests/migration.sh
go board-stories.txt          stories
go host-tests.txt             bash fw/test/run.sh
jobs_done; rc=$?
echo "logs: $OUT"; [ $rc = 0 ] && echo "EVERYTHING WITHOUT A FRAME PASSED (${#names[@]} logs)" || echo "NOT EVERYTHING HAS PASSED"
exit $rc
