# SPDX-License-Identifier: MIT
# Judges a test that was run on old code and on newer code. To be sourced; $T is a folder for temporary files.
# The test shows the finding only if on the old code it has ended by itself (exit code 1, or 134: an assertion) AND has said the words that belong to the finding. Everything
# else is a fault: the old code passes, it says something else, a crash, a time limit, a program that could not be built or started, no word at all. So is new code that fails.
# Only one thing is neither: the tools of all these versions open a port with pyserial, and on a computer without it they do not even start. That is NOT RUN, and $missing says so.
verdict() {   # what, words, exit code and output on the old code, exit code and output on the new code, how the two are called
  local what=$1 words=$2 rc=$3 out=$4 rc2=$5 out2=$6 a=${7:-old code} b=${8:-new code} line o n s=ok
  if grep -aqs "^ModuleNotFoundError: No module named 'serial'" "$out" "$out2"; then
    printf '%s\n   NOT RUN: Python has no pyserial on this computer (python3-serial)\n' "$what"; echo "missing $what" >> "${JUDGED:-/dev/null}"; missing=1; return
  fi
  case $rc in
    0) o="PASSES, and should fail"; s=bad ;;
    1|134) if line=$(grep -aEm1 -- "$words" "$out"); then o="fails: $(sed 's/^ *REASON //; s/^.*Assertion/Assertion/; s/^ *[0-9.]* FAIL //; s/^ *//' <<< "$line" | cut -c1-190)"
           else o="FAILS FOR ANOTHER REASON than /$words/: $(grep -av '^ *$' "$out" | tail -n 3 | cut -c1-200 | tr '\n' ' ')"; s=bad; fi ;;
    *) o="DID NOT END BY ITSELF (exit code $rc): $(tail -n 2 "$out" | cut -c1-200 | tr '\n' ' ')"; s=bad ;;
  esac
  [ -n "$words" ] || { o="nobody has written down what it has to say there"; s=bad; }
  case $words in "- "*) o="not counted: ${words#- }"; s=skipped ;; esac
  if [ "$rc2" = 0 ]; then n=passes; else n="FAILS (exit code $rc2): $(tail -n 3 "$out2" | cut -c1-200 | tr '\n' ' ')"; s=bad; fi
  printf '%s\n   %s %s\n   %s %s\n' "$what" "$a" "$o" "$b" "$n"
  printf '%s %s\n' $s "$what" >> "${JUDGED:-/dev/null}"; [ $s != bad ] || bad=1
}
# The same call as in the script of 1.3.0: what, "command for the old code", "command for the new code". The words are in the table $WORDS
expect() {
  local rc rc2; (eval "$2") > "$T/old.log" 2>&1; rc=$?; (eval "$3") > "$T/new.log" 2>&1; rc2=$?
  verdict "$1" "$(NAME="$1 | " awk 'index($0, ENVIRON["NAME"]) == 1 { print substr($0, length(ENVIRON["NAME"]) + 1) }' "$WORDS")" $rc "$T/old.log" $rc2 "$T/new.log" "${OLD_IS:-old code}" "${NEW_IS:-new code}"
}
