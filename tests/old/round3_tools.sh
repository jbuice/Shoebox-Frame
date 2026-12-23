# SPDX-License-Identifier: MIT
# Third review, the programs of the workshop: the scripts for the real frame and the check of what is linked into the firmware. Part of on_old_code.sh.
tools3() {
  local PORT=("lock|S10 two programs on the port of the test unit" "foreign|S10 a program that knows nothing of the others" "verified|S10 the wrong device is closed again at once" "silent|S10 a frame that does not answer")
  local PARTS=("only the first 208 bytes|S11 208 bytes instead of the program for the frame" "the last byte|S11 the last byte of the program for the frame is missing" "the last lines of the map lost: 1|S11 the last line of the linker's list is missing" "one other byte|S11 another program than the one that was checked") s n i=0
  for s in "${PORT[@]}"; do n=${s%%|*}; job into "$T/port_$n.old" env TOOLS="$T/r2/tools" timeout 60 python3 tests/test_port.py "$n"; job into "$T/port_$n.new" timeout 60 python3 tests/test_port.py "$n"; done
  job into "$T/port_zone.old" env TESTS="$T/r2/tests" python3 tests/test_device.py zone; job into "$T/port_zone.new" python3 tests/test_device.py zone
  for s in "${PARTS[@]}"; do job into "$T/parts_$i.old" env ONLY="${s%%|*}" CHECK="$T/r2/fw/check_no_radio.py" python3 -I fw/test/test_radio_check.py; job into "$T/parts_$i.new" env ONLY="${s%%|*}" python3 -I fw/test/test_radio_check.py; i=$((i + 1)); done; jobs_done
  for s in "${PORT[@]}" "zone|S10 a time zone without clock changes is put back"; do n=${s%%|*}; expect "${s#*|}" "sed 's/^AssertionError/Error/' $T/port_$n.old.log; exit \$(cat $T/port_$n.old.rc)" "cat $T/port_$n.new.log; exit \$(cat $T/port_$n.new.rc)"; done
  i=0; for s in "${PARTS[@]}"; do expect "${s#*|}" "sed 's/^AssertionError/Error/' $T/parts_$i.old.log; exit \$(cat $T/parts_$i.old.rc)" "cat $T/parts_$i.new.log; exit \$(cat $T/parts_$i.new.rc)"; i=$((i + 1)); done
}
