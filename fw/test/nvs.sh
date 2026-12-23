#!/bin/bash
# SPDX-License-Identifier: MIT
# Builds test_health.c with ESP-IDF's original storage library in the place of the versions before, instead of the short one in stubs/simnvs.h:
#   nvs.sh PROGRAM [gcc options]          PROGRAM with its whole path
# Needs the sources of ESP-IDF; without them it says so and builds nothing (exit 2).
cd "$(dirname "$0")" || exit 1
. ./limits.sh
LIB=$(bash nvs_lib.sh) || exit $?
IDF=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.7}/components OUT=$1; shift
# The library works on our partition, so both must mean the same structure.
echo '#include "esp_partition.h"
#include <cstddef>
static_assert(sizeof(void *) != 8 || (offsetof(esp_partition_t, address) == 16 && offsetof(esp_partition_t, size) == 20 && offsetof(esp_partition_t, erase_size) == 24 &&
  offsetof(esp_partition_t, label) == 28 && offsetof(esp_partition_t, readonly) == 46), "stubs/idf.h has another esp_partition_t");' |
  limited g++ -std=gnu++20 -fsyntax-only -w -DLINUX_TARGET -DESP_PLATFORM -I"$(dirname "$LIB")/inc" -I"$IDF/esp_common/include" -I"$IDF/esp_partition/include" -x c++ - || exit 1
limited gcc -std=gnu11 -g -Wall -Wextra -Werror -Wno-unused-parameter -DREAL_NVS -Istubs "$@" -c test_health.c -o "$OUT.o" && limited g++ -g "$@" "$OUT.o" "$LIB" -o "$OUT"; rc=$?
rm -f "$OUT.o"
exit $rc
