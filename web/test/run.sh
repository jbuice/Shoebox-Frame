#!/bin/bash
# All tests of the pages that need no browser and no frame, several at the same time: web/test/run.sh
cd "$(dirname "$0")/.." || exit 1
. ../fw/test/limits.sh
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
one() { local f="$T/$1"; shift; "$@" > "$f" 2>&1 || { echo "FAILED: ${f##*/}"; grep -vE '^ℹ' "$f" | head -40; return 1; }; }
for f in test/*.test.mjs; do [ "$f" = test/installer.test.mjs ] || job one "$(basename "$f")" node --test-reporter=spec "$f"; done
for i in 0 1 2 3; do job one "installer $i" env SHARD=$i/4 node --test-reporter=spec test/installer.test.mjs; done
jobs_done && echo "PAGE TESTS WITHOUT A BROWSER PASSED"
