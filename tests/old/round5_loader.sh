# SPDX-License-Identifier: MIT
# Fifth review, what the pages do without a browser: the way into the loader of the chip and out of it again (F2, F3), and the files of the owner (F6); to be sourced by tests/on_old_code.sh. The tests in
# web/test/FILE.test.mjs, with the library of 1.4.0 in the place of today's: by SRC, if the test says at its top that it knows that, else in a folder of 1.4.0 that has the tests of today.
# In each line of the table: the finding, FILE: how the name of the test begins (a regular expression), and what it has to say on 1.4.0.
loader5() {
  w4
  loader_test() {     # a name that fits no test would pass, so one has to have run
    local rc f=web/test/${2%%: *}.test.mjs dir=. src= said=$T/$BASHPID.tap
    if [ "$1" = then ]; then if grep -q '^//.* SRC=' "$f"; then src=$T/r4/web/src/; else dir=$T/w4; fi; fi
    (cd "$dir" && SRC=$src timeout 600 node --test-reporter=tap --test-name-pattern="^${2#*: }" "$f") > "$said" 2>&1; rc=$?; cat "$said"; [ $rc != 0 ] || grep -q '^# pass [1-9]' "$said" || return 3; return $rc
  }
  judged5 loader_test <<'E'
F6|copy: the browser does not allow to read it again|a file of the person was deleted, emptied or replaced by the page
F6|copy: the stick is unplugged before it is read back|a file of the person was deleted, emptied or replaced by the page
F6|copy: another program has the file|a file of the person was deleted, emptied or replaced by the page
F6|copy: one byte of it is wrong|a file of the person was deleted, emptied or replaced by the page
F6|copy: the disk is full|a file of the person was deleted, emptied or replaced by the page
F6|copy: a file with something else is chosen as the place, in a browser that leaves it|a file of the person was deleted, emptied or replaced by the page
F6|copy: right before something is written on the frame|lets the page read it once more
F6|copy: [0-9]+ lives in which everything goes wrong|life [0-9]+: a file of the person was deleted, emptied or replaced by the page
E
}
