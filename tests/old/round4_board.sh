# SPDX-License-Identifier: MIT
# Fourth review, the whole firmware on the simulated board; to be sourced by tests/on_old_code.sh. Which stories have to fail on 1.3.0, and with which words, stands beside them: FAILS() in
# fw/test/board/test_promises.c. Their program itself looks at that when it is called with -old.
board4() {
  local v p s
  built() { STORY=$2 bash fw/test/board/build.sh "$T/$1" "${@:3}"; }
  job into "$T/cc1" built stories13 test_promises.c "$T/r3/fw/main"; job into "$T/cc2" built stories test_promises.c; mkdir -p "$T/r2" && git archive 4a006b4 fw/main fw/version.txt | tar -x -C "$T/r2" || exit 1
  job into "$T/cc3" built board12 test_board.c "$T/r2/fw/main"; job into "$T/cc4" built board13 test_board.c "$T/r3/fw/main"; job into "$T/cc5" built board test_board.c; jobs_done
  for p in 1 2 3 4 5; do [ "$(cat "$T/cc$p.rc")" = 0 ] || { cat "$T/cc$p.log"; bad=1; return; }; done
  echo "-- 1.3.0"; "$T/stories13" -old || bad=1
  echo "-- this version"; "$T/stories" > "$T/stories.log" 2>&1 || { cat "$T/stories.log"; bad=1; }; tail -n 1 "$T/stories.log"
  # An update while there is much to be erased, and the newest list of photos reads as blank (Q1). The first half of the story is told by the version before
  for v in 12 13; do
    WORLD="$T/frame$v" "$T/board$v" update > "$T/first$v.log" 2>&1 || { cat "$T/first$v.log"; bad=1; }
    for p in 0 1 2 3; do cp "$T/frame$v.$p" "$T/again$v.$p"; done
    [ $v = 13 ] || { WORLD="$T/frame$v" into "$T/a" "$T/board13" update; }
    WORLD="$T/again$v" into "$T/b" "$T/board" update; s="Q1 update from 1.${v#1}, the list reads as blank for a moment"
    if [ $v = 12 ]; then verdict "$s" "something that was deleted is back" "$(cat "$T/a.rc")" "$T/a.log" "$(cat "$T/b.rc")" "$T/b.log" "1.3.0   " "today   "; else [ "$(cat "$T/b.rc")" = 0 ] && echo "$s: this version passes" || { cat "$T/b.log"; bad=1; }; fi
  done
}
