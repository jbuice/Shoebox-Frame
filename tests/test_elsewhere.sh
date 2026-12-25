#!/bin/bash
# SPDX-License-Identifier: MIT
# On a computer that does not have everything, a test that needs it has neither passed nor failed: it ends with exit code 2, says NOT RUN, and says what is missing. The fifth review ran on a computer without
# pyserial and without the licence texts of the compiler, and some tests of version 1.4.0 called that a failure. (Its folder for temporary files was in a git repository as well: tests/test_release.py always makes one.)
cd "$(dirname "$0")/.." || exit 1
. fw/test/limits.sh; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; bad=0 n=0
mkdir "$T/python" "$T/home"; echo "raise ModuleNotFoundError(\"No module named 'serial'\", name='serial')" > "$T/python/serial.py"; env -u GIT_DIR git init -q "$T/empty"
# VARIABLE=VALUE that takes something away; what has to be said about that; more for env(1), if it needs that. Then a command in each line
without() {
  local set=$1 words=$2 c rc; shift 2
  while read -r c; do
    n=$((n + 1)); timeout 100 env "$@" "$set" $c > "$T/said" 2>&1 < /dev/null; rc=$?
    if [ $rc = 2 ] && grep -q "NOT RUN" "$T/said" && grep -qE -- "$words" "$T/said" && ! grep -qE "^PASS|\bPASSED\b|^AS EXPECTED" "$T/said"; then echo "without ${set%%=*}, $c says so"          # not the words themselves: tools/evidence.py looks for them
    else echo "REASON ${set%%=*}: $c has ended with exit code $rc, and says:"; tail -n 6 "$T/said" | cut -c1-300; bad=1; fi
  done
}
without "PYTHONPATH=$T/python" "pyserial" <<'E1'
python3 tests/test_port.py
E1
without "IDF_PATH=$T/empty" "ESP-IDF" <<'E1'
bash fw/build.sh compare
bash tests/lives.sh
bash tests/whole_life.sh
bash tests/migration.sh
bash tests/on_old_code.sh settings3 board3 settings4 board4 board5
bash fw/test/board/observer.sh
bash fw/test/board/broken.sh
python3 tests/simulated.py -release rotation
python3 tests/test_owner.py
PY=tests/simulated_bridge.py node web/test/browser/device.mjs photos
node web/test/browser/board.mjs calm
E1
without "HOME=$T/home" "originals are not on this computer" -u IDF_PATH -u IDF_TOOLS_PATH -u RUSTUP_HOME -u CARGO_HOME <<< "python3 tools/make_notices.py check"
without "GIT_DIR=$T/empty/.git" "no history|has none" <<'E1'
bash tests/on_old_code.sh
bash tests/migration.sh
bash fw/test/board/observer.sh moves 13 1 1
python3 tests/test_owner.py
E1
without "PROBES4=$T/empty" "reviewer's programs are not here" <<< "bash tests/reviewer_probes5.sh"
without "PROBES=$T/empty" "reviewer's programs are not here" <<< "bash tests/reviewer_probes4.sh"
[ $bad = 0 ] && echo "PASS elsewhere: each of these $n says what is missing, and none calls it a failure or a success"; exit $bad
