#!/bin/bash
# The original settings storage of ESP-IDF (nvs), compiled for this computer. Prints where the library is. It is made once and kept in fw/build-host/.
# Exit 2: there are no sources of ESP-IDF here. The simulated board needs them as well, so whatever runs on it calls this first and ends with the same exit code: that has not failed, it was not run.
cd "$(dirname "$0")" || exit 1
. ./limits.sh
IDF=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.7}/components
[ -d "$IDF/nvs_flash/src" ] || { echo "NOT RUN: the sources of ESP-IDF are not here ($IDF). docs/DEVELOPER.md says what is needed" >&2; exit 2; }
KEY=$(cat nvs_lib.sh "$IDF"/nvs_flash/src/*.?pp "$IDF"/nvs_flash/include/*.h "$IDF"/nvs_flash/private_include/*.h "$IDF"/esp_partition/include/*.h | sha256sum | cut -c1-16)
mkdir -p ../build-host; DIR=$(cd ../build-host && pwd)/nvs-$KEY
alone nvs
[ -f "$DIR/libnvs.a" ] && { echo "$DIR/libnvs.a"; exit; }
rm -rf "$DIR"; mkdir -p "$DIR/inc"
# the few things it wants from the rest of ESP-IDF
printf '#pragma once\n#define FLAG_ATTR(t)\n#define IDF_DEPRECATED(r)\n' > "$DIR/inc/esp_attr.h"
printf '#pragma once\n#define ESP_LOGE(...)\n#define ESP_LOGW(...)\n#define ESP_LOGI(...)\n#define ESP_LOGD(...)\n#define ESP_LOGV(...)\n' > "$DIR/inc/esp_log.h"
printf '#pragma once\n#include <stdint.h>\nextern "C" uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t *b, uint32_t n);\n' > "$DIR/inc/esp_rom_crc.h"
printf '#pragma once\n#include "esp_err.h"\n#define SPI_FLASH_SEC_SIZE 4096\n#define ESP_ERR_FLASH_OP_FAIL (ESP_ERR_FLASH_BASE + 1)\n' > "$DIR/inc/spi_flash_mmap.h"
printf '#pragma once\n#include <stdlib.h>\n#define MALLOC_CAP_INTERNAL 0\n#define MALLOC_CAP_8BIT 0\n#define heap_caps_malloc(n, c) malloc(n)\n#define heap_caps_calloc(k, n, c) calloc(k, n)\n#define heap_caps_free free\n' > "$DIR/inc/esp_heap_caps.h"
touch "$DIR/inc/sdkconfig.h"
printf '#include "nvs_partition_lookup.hpp"\nnamespace nvs { namespace partition_lookup { esp_err_t lookup_nvs_encrypted_partition(const char *, nvs_sec_cfg_t *, NVSPartition **) { return ESP_ERR_NOT_SUPPORTED; } } }\n' > "$DIR/none.cpp"
for f in "$DIR/none.cpp" "$IDF"/nvs_flash/src/nvs_{api,cxx_api,item_hash_list,page,pagemanager,storage,handle_simple,handle_locked,partition,partition_lookup,partition_manager,types,platform}.cpp; do
  job limited g++ -std=gnu++20 -O1 -g -w -DLINUX_TARGET -DESP_PLATFORM -I"$DIR/inc" -I"$IDF/esp_common/include" -I"$IDF/esp_partition/include" -I"$IDF/nvs_flash/include" -I"$IDF/nvs_flash/private_include" \
    -I"$IDF/nvs_flash/src" -c "$f" -o "$DIR/$(basename "$f" .cpp).o" >&2
done
jobs_done && ar rcs "$DIR/new.a" "$DIR"/*.o && mv "$DIR/new.a" "$DIR/libnvs.a" && rm "$DIR"/*.o && echo "$DIR/libnvs.a"
