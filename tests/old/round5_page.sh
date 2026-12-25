# SPDX-License-Identifier: MIT
# Fifth review, the installer page and the photo page in a browser (what they say about F2 to F8; the repair without the owner's copy, and a double click, for which the review has no number); to be sourced by tests/on_old_code.sh.
# The tests in web/test/browser/FILE.mjs. The photo page of 1.4.0 takes the place of today's (PAGE). The tests of the installer page make that page themselves, of the sources beside them: they run in a folder of 1.4.0
# that has the tests of today. In each line of the table: the finding, FILE: the name of the test or its beginning, and what it has to say on 1.4.0.
# ("without, work, work ... starts" are the screens that were seen: after the yes 1.4.0 writes Shoebox over what is there at once, and again and again. Today it is only started once more: "without, work, starts". Which screen is there when the time is over differs from run to run.)
page5() {
  w4
  page_test() {
    local f=${2%%: *} dir=. page=; [ "$1" = now ] || { [[ $f = install* ]] && dir=$T/w4 || page=$T/r4/web/picpak.html; }
    (cd "$dir" && PAGE=$page timeout 300 node "web/test/browser/$f.mjs" "${2#*: }")
  }
  judged5 page_test <<'E'
F2|install_leash: F2 the page cannot let it go on, and no watchdog runs any more|it promises that waiting helps, .*The frame stops waiting by itself, in a quarter of an hour at the latest
F2|install_leash: F2 the page is closed before a watchdog runs|no way to stop\. .*This page lets your frame go now
F2|install_leash: F2 its watchdog, or its panel, cannot be made sure of|trouble not reached; .*installed, gift, ready
F2|update: F2 the cable comes out before a watchdog runs in the loader|1\.[345]\.0: .*It should go on by itself within a quarter of an hour
F3|install_leash: F3 a port that opens late|once the port took five seconds to open: .*: looking, still, once, looking, original
F4|update: one of the three places for the settings is out of order|said before: The frame has Shoebox [0-9.]+\. This page brings
F8|doubt: Q7 a frame of 1.5 does not confirm new settings|leave it alone until tomorrow, and try once more
F8|doubt: one of the three places for the settings is out of order|FAIL told on the page, and no complaint: *$
F7|doubt: after a row of crashes|then it tries again\. If safe mode comes back, open install\.html
repair|install_repair: the whole way|what is lost: Put Shoebox on the frame once more
repair|install_repair: a Shoebox that works, and nobody has heard or seen it so far|seen: .*, without, work, (work, )+starts
repair|install_repair: another frame is plugged in after the restart|seen: .*, without, work, (work, )+starts
repair|install_repair: the frame is not as it was when somebody agreed|seen: .*, without, work, (work, )+starts
click|install: a double click: the second click does not begin|FAILED a double click: .*: nothing begins before somebody has seen what it means
click|clicks: a double click on "Delete all"|FAILED a double click on .*: the question is still there, and so are the photos
E
}
