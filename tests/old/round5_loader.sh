# SPDX-License-Identifier: MIT
# Fifth review, the way into the loader of the chip and out of it again (F2, F3); to be sourced by tests/on_old_code.sh. The tests in web/test/FILE.test.mjs, with the library of 1.4.0 in the place of today's (SRC).
# In each line of the table: the finding, FILE: how the name of the test begins, and what it has to say on 1.4.0.
loader5() {
  loader_test() {     # a name that fits no test would pass, so one has to have run
    local rc src=$PWD/web/src; [ "$1" = now ] || src=$T/r4/web/src
    SRC=$src timeout 600 node --test-reporter=tap --test-name-pattern="^${2#*: }" "web/test/${2%%: *}.test.mjs" > "$T/$BASHPID.tap" 2>&1; rc=$?; cat "$T/$BASHPID.tap"; [ $rc != 0 ] || grep -q '^# pass [1-9]' "$T/$BASHPID.tap" || return 3; return $rc
  }
  judged5 loader_test <<'E'
E
}
