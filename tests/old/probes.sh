# SPDX-License-Identifier: MIT
# What tests/reviewer_probes4.sh and tests/reviewer_probes5.sh have in common: the reviewer's programs run on the version that was reviewed and on this one, and both results are judged. To be sourced.
#   $TABLE   NAME | the reviewer's files that belong to it | what it is about      $WAS   the version that was reviewed      $name   the one that runs now
#   $T       two folders like the reviewer's, "then" and "now": copies of the programs, and beside them "work", the project
change() {   # FILE of the copy that runs on this version, SED command, why
  local f="$T/now/$1"; cp "$f" "$f.was"; sed -i -E "$2" "$f"; cmp -s "$f" "$f.was" && { echo "FAULT IN THIS SCRIPT: nothing to change in $1 ($3)"; exit 1; }; printf '%s\n' "$3" >> "$T/now/$name.why"
}
into() { local f=$1; shift; "$@" > "$f.log" 2>&1; echo $? > "$f.rc"; }
pair() { local how=$1; shift; job into "$T/then/$name" "$how" then "$@"; job into "$T/now/$name" "$how" now "$@"; jobs_done; }      # the same in both folders
in_place() { echo "NOT THE REVIEWER'S PROGRAM: $1. In its place:"; shift; local c; for c; do echo "\$ $c"; (eval "$c") || return 1; done; }

# What the review found: words that show it on the version that was reviewed, each in a line of its own. Then words of one of the last lines on this version; the exit code on the old one, and on this one, if not 0.
# $SAME is set: this version shows them too, and that is meant to be so. The reason is what is in it
shows() {
  local a="$T/then/$name" b="$T/now/$name" w l
  echo; echo "== $name: $(sed -n "s/^$name *|[^|]*| *//p" <<< "$TABLE")"
  if [ "$(wc -l < "$a.log")" = "$(wc -l < "$b.log")" ]; then paste -d '\n' <(sed "s/^/$WAS | /" "$a.log") <(sed 's/^/now   | /' "$b.log"); else sed "s/^/$WAS | /" "$a.log"; sed 's/^/now   | /' "$b.log"; fi | cut -c1-250
  [ -f "$b.why" ] && sed 's/^/changed for the run on this version: /' "$b.why"
  if [ "$(cat "$a.rc")" != "${3:-0}" ]; then echo "-> FAILED: on $WAS it ended with exit code $(cat "$a.rc") and not ${3:-0}"; bad=1; fi
  if [ "$(cat "$b.rc")" != "${4:-0}" ]; then echo "-> FAILED: on this version it ended with exit code $(cat "$b.rc")${4:+ and not $4}"; bad=1
  elif ! tail -n 3 "$b.log" | grep -aqE -- "$2"; then echo "-> FAILED: on this version it did not come to its end (/$2/)"; bad=1; else echo "-> on this version it has come to its end"; fi
  [ -z "$1" ] || while IFS= read -r w; do
    if ! l=$(grep -aEm1 -- "$w" "$a.log"); then echo "-> FAILED: on $WAS it does not show what the review found (/$w/)"; bad=1; continue; fi; echo "-> $WAS shows it: $(cut -c1-200 <<< "$l")"
    if ! l=$(grep -aEm1 -- "$w" "$b.log"); then [ -z "$SAME" ] && echo "   this version does not" || { echo "-> FAILED: this version does not show it any more, and it should ($SAME)"; bad=1; }
    elif [ "$SAME" ]; then echo "   this version shows it, too, and is meant to: $SAME"; [[ " $both " == *" $name "* ]] || both+=" $name"; else echo "-> FAILED: this version shows it, too: $(cut -c1-200 <<< "$l")"; bad=1; fi
  done <<< "$1"
}
# What this version has to say: words, in how many lines, what that means
demand() { local n; n=$(grep -acE -- "$1" "$T/now/$name.log"); if [ "$n" = "$2" ]; then echo "   $3"; else echo "-> FAILED: it is not so that $3: $n lines and not $2 (/$1/)"; bad=1; fi; }

# To be called with what the script was called with: --list, or names. Every name of the table needs a function that runs it
names() { sed -n 's/^\([a-z0-9-]*\) *|.*/\1/p' <<< "$TABLE"; }
asked_for() {
  local n; for n in $(names); do declare -F "$n" > /dev/null || { echo "FAULT IN THIS SCRIPT: nothing runs $n"; exit 1; }; done
  [ "$1" = --list ] && { sed -n 's/^\([a-z0-9-]* *|[^|]*[^| ]\) *|.*/\1/p' <<< "$TABLE"; exit; }
  for n; do grep -qx -- "$n" <<< "$(names)" || { echo "no such program: $n"; exit 1; }; done
}
# The last word about these names. What was not the reviewer's own program on this version is named here, too: a test of ours in its place is not the same. So is what both versions show ($SAME)
the_end() {
  local ours; ours=$(cd "$T/now" && for n; do grep -q "^NOT THE REVIEWER'S PROGRAM" "$n.log" && echo "$n"; done)
  echo; [ $bad = 0 ] || { echo "NOT AS EXPECTED"; exit 1; }
  echo "AS EXPECTED: $WAS shows each of the findings, this version none of them${both:+ except for$both, which is meant to be so}. On this version $(($# - $(wc -w <<< "$ours"))) of $# were the reviewer's own programs${ours:+; tests of ours have taken the place of: ${ours//$'\n'/ }}"
  exit 0
}
