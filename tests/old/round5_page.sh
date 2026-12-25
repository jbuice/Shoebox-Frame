# SPDX-License-Identifier: MIT
# Fifth review, the installer page and the photo page (F6, and what they say about F2 to F8); to be sourced by tests/on_old_code.sh. The tests in web/test/browser/FILE.mjs, with the page of 1.4.0 in the place of today's
# (PAGE). In each line of the table: the finding, FILE: the name of the test, and what it has to say on 1.4.0.
page5() {
  page_test() {
    local f=${2%%: *} page=web/picpak.html; [[ $f != install* ]] || page=web/install.html; [ "$1" = now ] && page=$PWD/$page || page=$T/r4/$page
    PAGE=$page timeout 300 node "web/test/browser/$f.mjs" "${2#*: }"
  }
  judged5 page_test <<'E'
E
}
