# SPDX-License-Identifier: MIT
# Third review, the photo store and the rounds: every counterexample as a part of fw/test/test_store_review3.c, with the code of version 1.2.0 and with the present one.
# Part of on_old_code.sh. The old code has to fail with the REASON that the part names, not in any other way.
store3() {
  local PARTS=("cleared|S2 everything deleted, then the newest record damaged" "erasing|S2 everything deleted and partly erased, then the newest record damaged" "deleted|S2 one photo deleted, then the newest record damaged"
    "stored|S2 a photo stored, its record damaged and its header read wrong once" "gone|S2 the whole index gone, although there was one" "drawn|S2 a photo drawn, then the newest record damaged"
    "in_order_timer|S4 A3 the last photo is read wrong, in order, by the timer" "in_order_button|S4 A3 the last photo is read wrong, in order, by the button"
    "mixed_timer|S4 A3 the last photo is read wrong, mixed, by the timer" "mixed_button|S4 A3 the last photo is read wrong, mixed, by the button" "presses|S4 two quick presses, and one photo cannot be read"
    "progress|S7 404 photos erased in short waking periods" "visible|S7 a drawing fails, then the photo of before is deleted" "question|S8 is this photo stored already? Its header is read wrong"
    "crashes|S3 every drawing ends with a crash") M="$T/s2/fw" s n x v
  # the old main program with the present test and its simulated flash, in a directory of its own
  mkdir -p "$M/test" && ln -sfn "$T/r2/fw/main" "$M/main" && cp fw/test/simflash.h fw/test/test_store_review3.c "$M/test/" || exit 1
  for x in "" 404; do for v in old new; do
    set -- fw; [ $v = old ] && set -- "$M" -DV12
    job into "$T/s_$v$x.cc" limited gcc $CF "${@:2}" ${x:+-DSLOTS=$x} "$1/test/test_store_review3.c" "$1/main/show_core.c" "$1/main/store_core.c" "$1/main/proto_core.c" -o "$T/s_$v$x"
  done; done; jobs_done
  for x in "" 404; do for v in old new; do [ "$(cat "$T/s_$v$x.cc.rc")" = 0 ] || { cat "$T/s_$v$x.cc.log"; exit 1; }; done; done
  for s in "${PARTS[@]}"; do n=${s%%|*}; x=; [ $n = progress ] && x=404
    job into "$T/s_$n.old" timeout 100 "$T/s_old$x" "$n"; job into "$T/s_$n.new" timeout 100 "$T/s_new$x" "$n"; done; jobs_done
  for s in "${PARTS[@]}"; do n=${s%%|*}
    expect "${s#*|}" "grep -a '^REASON' $T/s_$n.old.log || exit 0; exit \$(cat $T/s_$n.old.rc)" "cat $T/s_$n.new.log; exit \$(cat $T/s_$n.new.rc)"; done
}
