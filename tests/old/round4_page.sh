# SPDX-License-Identifier: MIT
# Fourth review, the photo page; to be sourced by tests/on_old_code.sh. web/test/browser/update.mjs and doubt.mjs, with the page of 1.3.0 in the place of today's (PAGE).
# In each line: the file, the name of the test, and what it has to say there.
page4() {
  local f n words i=0 list=()
  one() { into "$T/$1.a" env PAGE="$T/r3/web/picpak.html" timeout 240 node "web/test/browser/$2.mjs" "$3"; into "$T/$1.b" timeout 240 node "web/test/browser/$2.mjs" "$3"; }
  while IFS='|' read -r f n words; do i=$((i + 1)); list+=("$n|$words"); job one p$i "$f" "$n"; done <<'E'
update|Q4 a frame that draws, or does not say that it has finished, is not reset|FAIL .*, (its answers get lost|it says nothing at all|it goes on drawing): it is not reset while it draws \(reset 1 times\)
update|Q4 a drawing that begins right after an idle answer|FAIL .*its button is pressed after answer 1: it is not reset while it draws
update|Q4 an answer that comes late is an old one|FAIL .*answer 1 takes 1.4 s, and its button is pressed meanwhile: it is not reset while it draws
doubt|Q9 nobody has heard that a photo arrived, then the same picture is sent upright|FAIL the first answer got lost: the upright one is called "✓ Sent to the frame"\. On the frame, by the side that is up: 0
doubt|Q9 what is marked as sent is looked at on the frame itself when it is connected again|FAIL .*the same picture upright, and it has the same number\. Marked as sent: wide,tree
doubt|Q9 nobody can say whether a photo that was sent is still there|FAIL the photo cannot be read, and the page does not call it sent: ✓ Sent
doubt|Q9 deleted on the page "On the frame", and quickly back to the list|FAIL one is on the frame, and that one is marked as sent: tree ✓ Sent to the frame; house ✓ Sent
doubt|Q7 the frame does not confirm new settings|FAIL the frame reports an error, and the change has not happened: the form shows what the frame has now
doubt|Q7 the frame does not confirm a new order|FAIL and the message is: The frame could not write to its memory
doubt|Q7 the frame does not confirm the time|FAIL nobody knows whether it was set: The clock of the frame could not be set
doubt|Q7 settings that nobody knows are not shown as the usual ones|FAIL .*the form shows none: \{"name":"","interval":86400
E
  jobs_done
  for ((f = 1; f <= i; f++)); do verdict "${list[f - 1]%%|*}" "${list[f - 1]#*|}" "$(cat "$T/p$f.a.rc")" "$T/p$f.a.log" "$(cat "$T/p$f.b.rc")" "$T/p$f.b.log" "1.3.0   " "today   "; done
}
