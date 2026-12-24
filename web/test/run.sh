#!/bin/bash
# All tests of the page that need no browser and no frame, several at the same time: test/run.sh
cd "$(dirname "$0")/.." || exit 1
. ../fw/test/limits.sh
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; names=()
into() { local f=$1; shift; "$@" > "$f" 2>&1; }
go() { local n=$1; shift; job into "$T/$n" "$@"; names+=("$n"); }
for f in test/*.test.mjs; do [ "$f" = test/installer.test.mjs ] || go "$(basename "$f")" node --test-reporter=spec "$f"; done
N=16; for ((i = 0; i < N; i++)); do go "installer-$i" env SHARD=$i/$N node --test-reporter=spec test/installer.test.mjs; done
rc=0; all=ALL; for i in "${!pids[@]}"; do if wait "${pids[$i]}"; then grep -hE "^\s*(✔|ℹ .*(moments|compared))" "$T/${names[$i]}"; grep -h "^ *﹣" "$T/${names[$i]}" && all="NOT TESTED: what begins with ﹣. ALL OTHER"; else rc=1; echo "FAILED: ${names[$i]}"; grep -vE "^ℹ (suites|cancelled|skipped|todo)" "$T/${names[$i]}" | head -40; fi; done
[ $rc = 0 ] && echo "$all PAGE UNIT TESTS PASSED"; exit $rc
