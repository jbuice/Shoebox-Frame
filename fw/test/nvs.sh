#!/bin/bash
# A test of the settings on ESP-IDF's original storage library instead of the short one in stubs/simnvs.h: nvs.sh OUTPUT TEST.c [more gcc options]
# Needs the sources of ESP-IDF; without them it says so and builds nothing (exit 2).
cd "$(dirname "$0")" || exit 1
OUT=$1; TEST=$2; shift 2; IDF=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.7}/components
[ -d "$IDF/nvs_flash/src" ] || { echo "skipped, no ESP-IDF in $IDF: $TEST on the original storage library"; exit 2; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
# the few things it wants from the rest of ESP-IDF
printf '#define FLAG_ATTR(t)\n#define IDF_DEPRECATED(r)\n' > "$T/esp_attr.h"
printf '#define ESP_LOGE(...)\n#define ESP_LOGW(...)\n#define ESP_LOGI(...)\n#define ESP_LOGD(...)\n#define ESP_LOGV(...)\n' > "$T/esp_log.h"
printf '#include <stdint.h>\nextern "C" uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t *b, uint32_t n);\n' > "$T/esp_rom_crc.h"
printf '#include "esp_err.h"\n#define SPI_FLASH_SEC_SIZE 4096\n#define ESP_ERR_FLASH_OP_FAIL (ESP_ERR_FLASH_BASE + 1)\n' > "$T/spi_flash_mmap.h"
printf '#include <stdlib.h>\n#define MALLOC_CAP_INTERNAL 0\n#define MALLOC_CAP_8BIT 0\n#define heap_caps_malloc(n, c) malloc(n)\n#define heap_caps_calloc(k, n, c) calloc(k, n)\n#define heap_caps_free free\n' > "$T/esp_heap_caps.h"
touch "$T/sdkconfig.h"
cat > "$T/glue.cpp" <<'C'
#include "nvs_partition_lookup.hpp"
#include <cstddef>
static_assert(sizeof(void *) != 8 || (offsetof(esp_partition_t, address) == 16 && offsetof(esp_partition_t, label) == 28 && offsetof(esp_partition_t, readonly) == 46), "stubs/idf.h has another esp_partition_t");
namespace nvs { namespace partition_lookup { esp_err_t lookup_nvs_encrypted_partition(const char *, nvs_sec_cfg_t *, NVSPartition **) { return ESP_ERR_NOT_SUPPORTED; } } }
C
CXX="g++ -std=gnu++20 -O1 -g -w -DLINUX_TARGET -DESP_PLATFORM -I$T -I$IDF/esp_common/include -I$IDF/esp_partition/include -I$IDF/nvs_flash/include -I$IDF/nvs_flash/private_include -I$IDF/nvs_flash/src"
S="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"; pids=()
$CXX -c "$T/glue.cpp" -o "$T/glue.o" & pids+=($!)
for f in "$IDF"/nvs_flash/src/nvs_{api,item_hash_list,page,pagemanager,storage,handle_simple,handle_locked,partition,partition_lookup,partition_manager,types,platform}.cpp; do
  $CXX -c "$f" -o "$T/$(basename "$f" .cpp).o" & pids+=($!)
done
gcc -std=gnu11 $S -Wall -Wextra -Werror -Wno-unused-parameter -DREAL_NVS -Istubs "$@" -c "$TEST" -o "$T/test.o" & pids+=($!)
rc=0; for p in "${pids[@]}"; do wait "$p" || rc=1; done
[ $rc = 0 ] && g++ $S "$T"/*.o -o "$OUT"
