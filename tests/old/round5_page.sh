# SPDX-License-Identifier: MIT
# Fifth review, the installer page and the photo page in a browser (what they say about F2 to F8, and the repair without the owner's copy, for which the review has no number); to be sourced by tests/on_old_code.sh.
# The tests in web/test/browser/FILE.mjs. The photo page of 1.4.0 takes the place of today's (PAGE). The tests of the installer page make that page themselves, of the sources beside them: they run in a folder of 1.4.0
# that has the tests of today. In each line of the table: the finding, FILE: the name of the test or its beginning, and what it has to say on 1.4.0.
page5() {
  w4
  page_test() {
    local f=${2%%: *} dir=. page=; [ "$1" = now ] || { [[ $f = install* ]] && dir=$T/w4 || page=$T/r4/web/picpak.html; }
    (cd "$dir" && PAGE=$page timeout 300 node "web/test/browser/$f.mjs" "${2#*: }")
  }
  judged5 page_test <<'E'
F4|update: one of the three places for the settings is out of order|said before: The frame has Shoebox [0-9.]+\. This page brings
F7|doubt: after a row of crashes|then it tries again\. If safe mode comes back, open install\.html
repair|install_repair: the whole way|what is lost: Put Shoebox on the frame once more
repair|install_repair: a Shoebox that works, and nobody has heard or seen it so far|it is not written over
repair|install_repair: another frame is plugged in after the restart|it is started once more before anything is written
repair|install_repair: the frame is not as it was when somebody agreed|it is started once more before anything is written
E
}
