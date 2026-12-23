# SPDX-License-Identifier: MIT
# Third review, S5: the settings storage and the confirmation of a new version. Part of on_old_code.sh.
# The same tests (fw/test/test_health.c, and round3_settings.c with the real command dispatcher) are built with the firmware of version 1.2.0 and with the present
# one, both with ESP-IDF's original storage library, which version 1.2.0 used. The old code has to fail with the REASON that the part names, not in any other way.
settings3() {
  local PARTS=("silent|S5 one reading during a trial is wrong, and nobody says so" "gate|S5 the start of a version that is not confirmed" "values|S5 saved settings that make no sense"
    "absent|S5 version 1.2 has read one bit wrong, once" "library|S5 the power fails while version 1.2 saves something"
    "stuck|S5 one sector of the settings storage fails for good") M="$T/s5/fw" LIB s n v w f
  LIB=$(bash fw/test/nvs_lib.sh) || exit 1
  # the old firmware with the present test, in a directory of its own
  mkdir -p "$M/test" && ln -sfn "$T/r2/fw/main" "$M/main" && ln -sfn "$PWD/fw/build-host" "$M/build-host" && cp -r fw/test/{stubs,limits.sh,nvs.sh,nvs_lib.sh,test_health.c} "$M/test/" || exit 1
  for v in old new; do
    set -- fw; [ $v = old ] && set -- "$M" -DFIX2
    job into "$T/h_$v.cc" bash "$1/test/nvs.sh" "$T/h_$v" -O2 "${@:2}"
    job into "$T/c_$v.cc" limited gcc -std=gnu11 -O1 -g "${@:2}" -DREAL_NVS -I"$1/test/stubs" -I"$1/test" -I"$1/main" -c tests/old/round3_settings.c -o "$T/c_$v.o"
    for f in commands store_core show_core; do job into "$T/c_$v.$f.cc" limited gcc -std=gnu11 -O1 -g -I"$1/test/stubs" -I"$1/main" -c "$1/main/$f.c" -o "$T/c_$v.$f.o"; done
  done; jobs_done
  for v in old new; do for w in h_$v c_$v c_$v.commands c_$v.store_core c_$v.show_core; do [ "$(cat "$T/$w.cc.rc")" = 0 ] || { cat "$T/$w.cc.log"; exit 1; }; done
    g++ -g "$T/c_$v.o" "$T"/c_$v.{commands,store_core,show_core}.o "$LIB" -o "$T/c_$v" || exit 1; done
  for s in "${PARTS[@]}"; do n=${s%%|*}; for v in old new; do job into "$T/h_$n.$v" timeout 300 "$T/h_$v" "$n" 2> /dev/null; done; done      # (a failing assert is expected here)
  for v in old new; do job into "$T/commands.$v" timeout 100 "$T/c_$v"; done; jobs_done
  for s in "${PARTS[@]}"; do n=${s%%|*}
    expect "${s#*|}" "sed -n 's/^  \([A-Z]\{4,\}[ :].*\)/REASON \1/p' $T/h_$n.old.log | grep . || exit 0; exit \$(cat $T/h_$n.old.rc)" "cat $T/h_$n.new.log; exit \$(cat $T/h_$n.new.rc)"; done
  expect "S5 commands to a version that is not confirmed: reset, settings, time" "grep -a '^REASON' $T/commands.old.log || exit 0; exit \$(cat $T/commands.old.rc)" "cat $T/commands.new.log; exit \$(cat $T/commands.new.rc)"
}
