#!/bin/bash
# The whole firmware as a program for this computer: build.sh OUTPUT [SOURCES of the firmware, default ../../main] [more gcc options]
# Everything in SOURCES is compiled as it is, with esp.h in the place of ESP-IDF's headers and board.c in the place of the chip.
# STORY=file with main(), which can say in a line "// link with: ..." what the linker needs for it; BOARD=this folder of another version (then SOURCES are relative to that one); LINK=more options for the linker
HERE=$(cd "$(dirname "$0")" && pwd); cd "${BOARD:-$HERE}" || exit 1
. "$HERE/../limits.sh"
OUT=$1; MAIN=${2:-../../main}; shift; shift 2> /dev/null; IDF=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.7}/components
rm -f "$OUT"
NVS=$(bash "$HERE/../nvs_lib.sh") || exit
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; mkdir "$T/inc"
for h in $(grep -hoE '^#include [<"](esp_|driver/|freertos/|soc/|hal/|rom/|spi_)[^>"]*' "$MAIN"/*.[ch] | sed 's/^#include .//' | sort -u) esp_attr.h; do
  case $h in esp_err.h | esp_partition.h | esp_bit_defs.h) continue ;; esac                  # these are the original ones
  mkdir -p "$T/inc/$(dirname "$h")"; echo '#include "esp.h"' > "$T/inc/$h"
done
touch "$T/inc/sdkconfig.h"
log=; grep -qs 0x32535050 "$MAIN/three_core.c" && log=-DSETTINGS_LOG                       # this program keeps its settings as the log of version 1.5, so its installer begins it as that
other=; [ -z "$STORY" ] || [ -e "$HERE/$(basename "$STORY")" ] || other=-Wno-error=unused-result       # somebody else's program may overlook an answer (MUST in world.h), and hears of it. Ours may not
C="-I$IDF/esp_common/include -I$IDF/esp_partition/include -I$IDF/nvs_flash/include"; I="-I$T/inc -I. $C"
S="-O2 -g -fsanitize=undefined -fno-sanitize-recover=all"
bench=; for o in "$@"; do case $o in -DPICPAK_BENCH*) bench=1 ;; -DBOARD_LOADER=*) python3 -I loader.py "$IDF" > "$T/inc/idf.inc" || exit 1 ;; esac; done
for f in "$MAIN"/*.c; do
  n=$(basename "$f" .c); [ "$n" = bench ] && [ -z "$bench" ] && continue
  as=; [ "$n" = proto_core ] && as=-Dcrc32_update=crc32_shipped                               # ../fast_crc.c takes its place
  job limited gcc -std=gnu11 $S -Wall -Werror=implicit-function-declaration -Wno-unused-parameter -include "$T/inc/esp_attr.h" $I -I"$MAIN" "$@" $as -c "$f" -o "$T/fw_$n.o"
done
job limited gcc -std=gnu11 $S -Wall -Wextra -Werror -c ../fast_crc.c -o "$T/fast_crc.o"
job limited gcc -std=gnu11 $S -Wall -Wextra -Werror $I $log "$@" -DFW_VERSION="\"$(cat "$MAIN/../version.txt")\"" -c board.c -o "$T/board.o"
job limited gcc -std=gnu11 $S -Wall -Wextra -Werror $I $log $other "$@" -c ${STORY:-test_board.c} -o "$T/story.o"
jobs_done && limited g++ $S $LINK $(sed -n 's|^// link with: ||p' "${STORY:-test_board.c}") "$T"/*.o "$NVS" -o "$OUT"
