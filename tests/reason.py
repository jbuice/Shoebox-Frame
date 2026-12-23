"""The first error message in a TAP report, on one line. Used by on_old_code.sh."""
import re, sys
t = open(sys.argv[1]).read(); m = re.search(r"^ +error: (\|-\n(?:(?: {4,}.*)?\n)+|.*\n)", t, re.M)
print("REASON " + re.sub(r"\s+", " ", m[1].replace("|-", "")).strip(" '\"") if m else "REASON ?")
