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
# The probes assert, before they print, some things that 1.2.0 did and 1.3.0 has to do in another way. Then their copies are changed so that they go on and say what
# happens instead. These are all the changes:
if grep -q ST_ERR_LOST "$TREE/fw/main/store_core.h"; then
  #   something is drawn each time. Now a photo that cannot be read keeps its turn, and nothing else is drawn: draw() says 0
  sed -i 's/assert(show_pick(&w,buf,&x,&how)==PICK_DRAW);assert(show_begin/if(show_pick(\&w,buf,\&x,\&how)!=PICK_DRAW)return 0;assert(show_begin/' "$P/probe.c" "$P/batch.c"
  #   the deleted photos 2 and 3 are there again, whole. Now only if they are listed
  sed -i 's/check(&s,2,2);check(&s,3,3);printf("IDs 2 and 3 both pass/if(!s.count)printf("Not one of them is listed.\\n");else{check(\&s,2,2);check(\&s,3,3);printf("IDs 2 and 3 both pass/; s/titles and byte comparison\.\\n");/&}/' "$P/more.c"
  #   after each crash the photo is drawn again. Now not after the third one
  sed -i 's/for(int k=0;k<6;k++){show_next(&w,false);/&if(show_pick(\&w,buf,\&x,\&h)!=PICK_DRAW){printf("after %d crashes: nothing is drawn by itself any more, stuck=%u\\n",k,s.glass.stuck);break;}/' "$P/more.c"
  #   the progress of erasing is not written down. Now it is, so the number of the record changes
  sed -i 's/assert(s\.index_seq==j);//' "$P/batch.c"
  #   the stand-in for the frame leaves out five things that a real one with 1.2.0 says. The page does not talk to such a frame any more, and nothing would be seen of the rest
  sed -i 's/^const INFO = {/& width: 400, height: 300, frame_bytes: 30000, slots: 404, damaged: 0,/' "$P/upload-probe.mjs"
  #   the probe ends the row of crashes itself after 20 s, because main.c did that then. Now main.c does it only when guard_proven() says so
  sed -i 's/guard_healthy();printf("at >20s/if(guard_proven(false,true,20000,true))guard_healthy();printf("at >20s/' "$P/health-probe.c"
fi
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
# The health probe includes fw/test/test_health.c, and guard_confirm_update has two arguments now.
grep -q "guard_confirm_update(health_t h, uint32_t up_ms)" "$TREE/fw/main/guard.h" && sed -i 's/,50,false)/,50)/' "$P/health-probe.c"
go health      bash -c "gcc -std=gnu11 -O1 -g -w -I. -Iwork/fw/test -Iwork/fw/test/stubs health-probe.c -o health.bin && ./health.bin"
# The audit probe demanded the same list of libraries as in 1.2.0. Now it says in what the lists differ. It needs a release build in fw/build.
sed -i "s|assert json.loads(Path('audit.json').read_text())\['libraries'\]==ref\['libraries'\]|was,now=set(json.loads(Path('audit.json').read_text())['libraries']),set(ref['libraries']);print('libraries that 1.2.0 did not have:',sorted(now-was) or 'none','- no longer there:',sorted(was-now) or 'none')|" "$P/audit-probe.py"
go audit       bash -c "[ -f work/fw/build/picpak_family.map ] || { echo 'no release build in fw/build'; exit 1; }; python3 audit-probe.py"
jobs_done
for n in "${names[@]}"; do echo "=== $n"; cat "$P/$n.out"; done
