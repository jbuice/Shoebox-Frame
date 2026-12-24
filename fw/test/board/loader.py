# SPDX-License-Identifier: MIT
"""Cuts the functions that choose a program, give a new one its one try and let it confirm itself out of the sources of ESP-IDF, for loader.h: loader.py COMPONENTS > idf.inc"""
import re, sys
PARTS = {
    "bootloader_support/src/bootloader_common_loader.c": "bootloader_common_ota_select_crc bootloader_common_ota_select_invalid bootloader_common_ota_select_valid bootloader_common_select_otadata bootloader_common_get_active_otadata",
    "bootloader_support/src/bootloader_utility.c": "bootloader_common_read_otadata index_to_partition log_invalid_app_partition write_otadata check_anti_rollback bootloader_utility_get_selected_boot_partition try_load_partition "
                                                   "set_actual_ota_seq bootloader_utility_load_boot_image",
    "app_update/esp_ota_ops.c": "rewrite_ota_seq find_default_boot_partition esp_ota_get_boot_partition esp_ota_check_rollback_is_possible esp_ota_current_ota_is_workable esp_ota_mark_app_valid_cancel_rollback "
                                "esp_ota_mark_app_invalid_rollback esp_ota_mark_app_invalid_rollback_and_reboot esp_ota_get_state_partition"}
print("#pragma GCC system_header\nstatic bool ota_has_initial_contents;")
for file, names in PARTS.items():
    text = open(f"{sys.argv[1]}/{file}", encoding="utf-8").read()
    for name in names.split():
        m = re.search(r"^(?:static |const )*\w+[ *]+" + name + r"\([^;{]*\)\s*\{.*?^\}", text, re.M | re.S)
        if not m: sys.exit(f"{name} is not in {file}")
        print(m[0])
