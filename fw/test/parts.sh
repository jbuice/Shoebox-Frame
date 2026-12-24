# SPDX-License-Identifier: MIT
# To be sourced, after limits.sh.
#   parts OUT.o MAIN PREFIX [gcc options]    settings.c, note.c, guard.c and three_core.c of the firmware in MAIN (what there is of them) as one object that a test can link
#   version COMMIT DIR                       the firmware of an earlier version, from git: DIR/fw/main
# Everything the firmware keeps in memory is put into one section, fw_ram, so that a restart in simcfg.h can make it forget all of it. PREFIX: put before all its names, so that two
# versions fit into one program; "" = none.
parts() {
  local out=$1 main=$2 prefix=$3 f s o=() ram=(); shift 3
  for s in .bss .data .data.rel.local .data.rel; do ram+=(--rename-section "$s=fw_ram,alloc,load,contents,data"); done
  for f in settings note guard three_core; do
    [ -f "$main/$f.c" ] || continue
    limited gcc -std=gnu11 -g -Wall -Wextra -Werror -Wno-unused-parameter -Istubs "$@" -Dabort=sim_abort -c "$main/$f.c" -o "$out.$f" && objcopy "${ram[@]}" "$out.$f" || return 1
    o+=("$out.$f")
  done
  ld -r "${o[@]}" -o "$out" && rm "${o[@]}" || return 1
  [ -z "$prefix" ] || { nm -g --defined-only "$out" | awk -v p="$prefix" 'NF == 3 { print $3, p $3 }' > "$out.names" && objcopy --redefine-syms="$out.names" "$out" && rm "$out.names"; }
}
version() { mkdir -p "$2" && git -C ../.. archive "$1" fw/main | tar -x -C "$2"; }
