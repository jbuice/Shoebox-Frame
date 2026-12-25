#!/bin/bash
# SPDX-License-Identifier: MIT
# tests/old/judge.sh: what counts as "the test shows the finding on the old code"? Only that it has ended by itself, and has said the words of the finding.
# usage: tests/test_judge.sh [FILE with another expect()]        tests/on_old_code.sh gives it the one of 1.3.0
cd "$(dirname "$0")/.." || exit 1; ulimit -c 0
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; . "${1:-tests/old/judge.sh}"; WORDS=$T/words; wrong=0
cat > "$WORDS" <<'E'
the finding | REASON it is there
an assertion | Assertion .it is there
the end of the finding | REASON it is there
E
# judged GOOD|BAD, what this is called if it is not judged like that; the name in the table; the command for the old code; the one for the new code
judged() { bad=0; expect "$3" "$4" "${5:-true}" > "$T/said" 2>&1; [ $((bad == 0)) = $(($1 == 1)) ] || { echo "REASON $2: $(tr '\n' ' ' < "$T/said")"; wrong=1; }; }
S='echo "REASON it is there"'
judged 1 "the finding was not taken for the finding" "the finding" "$S; exit 1"
judged 1 "an assertion was not taken for the finding" "an assertion" 'echo "x.c:1: main: Assertion \`it is there == 1'"'"' failed."; exit 134'
judged 0 "an old version that passes was taken for one that fails" "the finding" "$S"
judged 0 "a crash was taken for the finding" "the finding" "$S; kill -SEGV \$BASHPID"
judged 0 "a time limit was taken for the finding" "the finding" "$S; timeout 0.1 sleep 5"
judged 0 "a program that is not there was taken for the finding" "the finding" "$S; $T/nothing"
judged 0 "another reason was taken for the finding" "the finding" 'echo "REASON something else"; exit 1'
judged 0 "a test without a word was taken for the finding" "the finding" "exit 1"
judged 0 "a finding that is not in the table was taken for shown" "something else" "$S; exit 1"
judged 0 "a new version that fails was taken for one that passes" "the finding" "$S; exit 1" "exit 1"
judged 0 "a new version that crashes was taken for one that passes" "the finding" "$S; exit 1" 'kill -SEGV $BASHPID'
# Without pyserial the tools do not start. Nobody has seen then what they do, neither the old ones nor the new ones
N="echo \"ModuleNotFoundError: No module named 'serial'\"; exit 1"; missing=
judged 1 "tools that cannot start here were taken for a fault" "the finding" "$N" "$N"; [ "$missing" ] || { echo "REASON tools that cannot start here were taken for the finding"; wrong=1; }
[ $wrong = 0 ] && echo "PASS judge: 2 that show a finding, 9 that do not, 1 that nobody can judge"; exit $wrong
