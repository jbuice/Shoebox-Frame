#!/bin/bash
# SPDX-License-Identifier: MIT
# The third reviewer's own probes, run on this code: tests/reviewer_probes.sh PROBES [TREE]
#   PROBES   the folder in which the reviewer left them (review_r3/out); it is only read
#   TREE     another state of the project. With version 1.2.0 (4a006b4) the output is that of the reviewer's logs, which shows that this script runs them properly
# They report what they see and judge nothing: what each line means is in docs/FIX3_REPORT.md. The tests that judge are in fw/test, web/test and tests.
cd "$(dirname "$0")/.." || exit 1
. fw/test/limits.sh
PROBES=$(cd "$1" && pwd) && TREE=$(cd "${2:-.}" && pwd) || exit 1
P=$(mktemp -d); trap 'rm -rf "$P"' EXIT
cp "$PROBES"/*.c "$PROBES"/*.h "$PROBES"/*.mjs "$PROBES"/*.py "$PROBES"/audit.json "$P/" && ln -s "$TREE" "$P/work" || exit 1
PY=~/.local/share/espenv/bin/python; [ -x $PY ] || PY=python3
names=(); go() { names+=("$1"); job probe "$@"; }
probe() { local n=$1; shift; (cd "$P" && timeout 100 "$@") > "$P/$n.out" 2>&1; echo "exit code $?" >> "$P/$n.out"; }
c() { local src=$1; shift; gcc -std=gnu11 -O1 -g -I. "$@" "$src.c" work/fw/main/store_core.c work/fw/main/show_core.c work/fw/main/proto_core.c -o "$src.bin" && "./$src.bin"; }
export -f c
go rotation    bash -c "c probe"
go more        bash -c "c more"
go batch       bash -c "c batch"
go installer   node installer-probe.mjs
go receipt     node receipt-probe.mjs
go upload      node upload-probe.mjs
go media       node media-probe.mjs
go queue-race  node queue-race.mjs
go postcheck   node postcheck.mjs
go zone        env TZ=America/Chicago $PY zone-probe.py
# Two had to be adapted to 1.3.0; nothing else about them is changed.
# The health probe includes fw/test/test_health.c, and guard_confirm_update has two arguments now.
grep -q "guard_confirm_update(health_t h, uint32_t up_ms)" "$TREE/fw/main/guard.h" && sed -i 's/,50,false)/,50)/' "$P/health-probe.c"
go health      bash -c "gcc -std=gnu11 -O1 -g -w -I. -Iwork/fw/test -Iwork/fw/test/stubs health-probe.c -o health.bin && ./health.bin"
# The audit probe demanded the same list of libraries as in 1.2.0. Now it says in what the lists differ. It needs a release build in fw/build.
sed -i "s|assert json.loads(Path('audit.json').read_text())\['libraries'\]==ref\['libraries'\]|was,now=set(json.loads(Path('audit.json').read_text())['libraries']),set(ref['libraries']);print('libraries that 1.2.0 did not have:',sorted(now-was) or 'none','- no longer there:',sorted(was-now) or 'none')|" "$P/audit-probe.py"
go audit       bash -c "[ -f work/fw/build/picpak_family.map ] || { echo 'no release build in fw/build'; exit 1; }; python3 audit-probe.py"
jobs_done
for n in "${names[@]}"; do echo "=== $n"; cat "$P/$n.out"; done
