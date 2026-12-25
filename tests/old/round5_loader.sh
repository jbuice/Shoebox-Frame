# SPDX-License-Identifier: MIT
# Fifth review, what the pages do without a browser: the way into the loader of the chip and out of it again (F2, F3), and the files of the owner (F6); to be sourced by tests/on_old_code.sh. The tests in
# web/test/FILE.test.mjs, with the library of 1.4.0 in the place of today's: by SRC, if the test says at its top that it knows that, else in a folder of 1.4.0 that has the tests of today.
# In each line of the table: the finding, FILE: how the name of the test begins (a regular expression), and what it has to say on 1.4.0.
# own: in no review, found by ourselves in this round. A frame that is held lets go when its computer sleeps; a late answer is taken for the next one; the watchdog is fed in the middle of a question; the clock of
# the computer is set while the page waits; an error is told in the words of the browser; an answer that cannot be right, after a person has said that the picture stands still.
# And on the photo page: it was closed in the middle of a block of a photo, is open again at once, and the frame does not hear it; about a photo that is damaged it says what its decoder says.
loader5() {
  w4
  loader_test() {     # a name that fits no test would pass, so one has to have run
    local rc f=web/test/${2%%: *}.test.mjs dir=. src= said=$T/$BASHPID.tap
    if [ "$1" = then ]; then if grep -q '^//.* SRC=' "$f"; then src=$T/r4/web/src/; else dir=$T/w4; fi; fi
    (cd "$dir" && SRC=$src timeout 600 node --test-reporter=tap --test-name-pattern="^${2#*: }" "$f") > "$said" 2>&1; rc=$?; cat "$said"; [ $rc != 0 ] || grep -q '^# pass [1-9]' "$said" || return 3; return $rc
  }
  judged5 loader_test <<'E'
F2|leash: F2 F3 every step, from the first change of a line to the end of finish|the watchdog is off, though it has run before
F2|leash_wrong: F2 its registers are refused, or lie, or do not answer|written to without a watchdog
F2|leash_wrong: F2 silence is no sign that it has started|the page says nothing about it
F2|leash_wrong: F2 a panel that cannot be held, by its pin|^ *- 'panel'
F2|leash_wrong: F2 somebody has held its button|original: Infinity s
F3|leash_random: random mixtures|restarted while it draws or may draw
F3|leash_wrong: F3 a port that takes long to open|restarted while it may draw, [0-9]+ ms after its time was over
F3|leash_wrong: F3 a reset that leads nowhere|restarted while it may draw, nobody has asked it
F3|enter: the port stays open from the last answer to the reset|program,close,open,signals
own|approach: Q4 a frame is only taken when it has said itself|it is held for longer, but not without its computer
own|leash_wrong: F2 one answer comes so late|its time is not the one that was meant
own|enter: the computer sleeps for a minute|internal Invalid state: WritableStream is locked
own|enter: how long somebody waits for a frame|draws for good: busy after [0-9]+ s, not 100
own|enter: the cable comes out, and who writes hears of it|NetworkError 19 (Failed to open serial port|The device has been lost)
own|enter: a frame that says something that cannot be right|accepted, instead of bad-answer
own|protocol: a page that was closed in the middle of a block|The frame does not answer
own|pictures: an iPhone photo that cannot be opened|This iPhone photo could not be opened .HEVC: invalid bitstream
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
