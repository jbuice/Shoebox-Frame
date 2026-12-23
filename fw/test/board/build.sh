#!/bin/bash
# The whole firmware as a program for this computer: build.sh OUTPUT [SOURCES of the firmware, default ../../main] [more gcc options]
# Everything in SOURCES is compiled as it is, with esp.h in the place of ESP-IDF's headers and board.c in the place of the chip.
cd "$(dirname "$0")" || exit 1
OUT=$1; MAIN=${2:-../../main}; shift; shift 2> /dev/null; IDF=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.7}/components
rm -f "$OUT"
[ -d "$IDF/nvs_flash/src" ] || { echo "ESP-IDF needed for the settings storage: $IDF"; exit 1; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; mkdir "$T/inc" "$T/nvs"
for h in $(grep -hoE '^#include [<"](esp_|driver/|freertos/|soc/|hal/|rom/|spi_)[^>"]*' "$MAIN"/*.[ch] | sed 's/^#include .//' | sort -u) esp_attr.h; do
  case $h in esp_err.h | esp_partition.h | esp_bit_defs.h) continue ;; esac                  # these are the original ones
  mkdir -p "$T/inc/$(dirname "$h")"; echo '#include "esp.h"' > "$T/inc/$h"
done
# the few things the settings storage wants besides
printf '#pragma once\n#define FLAG_ATTR(t)\n#define IDF_DEPRECATED(r)\n' > "$T/nvs/esp_attr.h"
printf '#pragma once\n#define ESP_LOGE(...)\n#define ESP_LOGW(...)\n#define ESP_LOGI(...)\n#define ESP_LOGD(...)\n#define ESP_LOGV(...)\n' > "$T/nvs/esp_log.h"
printf '#pragma once\n#include <stdint.h>\nextern "C" uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t *b, uint32_t n);\n' > "$T/nvs/esp_rom_crc.h"
printf '#pragma once\n#include "esp_err.h"\n#define SPI_FLASH_SEC_SIZE 4096\n#define ESP_ERR_FLASH_OP_FAIL (ESP_ERR_FLASH_BASE + 1)\n' > "$T/nvs/spi_flash_mmap.h"
printf '#pragma once\n#include <stdlib.h>\n#define MALLOC_CAP_INTERNAL 0\n#define MALLOC_CAP_8BIT 0\n#define heap_caps_malloc(n, c) malloc(n)\n#define heap_caps_calloc(k, n, c) calloc(k, n)\n#define heap_caps_free free\n' > "$T/nvs/esp_heap_caps.h"
touch "$T/nvs/sdkconfig.h" "$T/inc/sdkconfig.h"
C="-I$IDF/esp_common/include -I$IDF/esp_partition/include -I$IDF/nvs_flash/include"; I="-I$T/inc -I. $C"
S="-O1 -g -fsanitize=undefined -fno-sanitize-recover=all"
pids=()
printf '#include "nvs_partition_lookup.hpp"\nnamespace nvs { namespace partition_lookup { esp_err_t lookup_nvs_encrypted_partition(const char *, nvs_sec_cfg_t *, NVSPartition **) { return ESP_ERR_NOT_SUPPORTED; } } }\n' > "$T/none.cpp"
g++ -std=gnu++20 -w -DLINUX_TARGET -DESP_PLATFORM -I"$T/nvs" $C -I"$IDF/nvs_flash/private_include" -I"$IDF/nvs_flash/src" -c "$T/none.cpp" -o "$T/nvs_none.o" & pids+=($!)
for f in api cxx_api item_hash_list page pagemanager storage handle_simple handle_locked partition partition_lookup partition_manager types platform; do
  g++ -std=gnu++20 -O1 -g -w -DLINUX_TARGET -DESP_PLATFORM -I"$T/nvs" $C -I"$IDF/nvs_flash/private_include" -I"$IDF/nvs_flash/src" -c "$IDF/nvs_flash/src/nvs_$f.cpp" -o "$T/nvs_$f.o" & pids+=($!)
done
bench=; for o in "$@"; do case $o in -DPICPAK_BENCH*) bench=1 ;; esac; done
for f in "$MAIN"/*.c; do
  n=$(basename "$f" .c); [ "$n" = bench ] && [ -z "$bench" ] && continue
  gcc -std=gnu11 $S -Wall -Wno-unused-parameter -include "$T/inc/esp_attr.h" $I -I"$MAIN" "$@" -c "$f" -o "$T/fw_$n.o" & pids+=($!)
done
gcc -std=gnu11 $S -Wall -Wextra -Werror $I "$@" -c board.c -o "$T/board.o" & pids+=($!)
gcc -std=gnu11 $S -Wall -Wextra -Werror $I "$@" -c ${STORY:-test_board.c} -o "$T/story.o" & pids+=($!)
rc=0; for p in "${pids[@]}"; do wait "$p" || rc=1; done
[ $rc = 0 ] && g++ $S "$T"/*.o -o "$OUT"
