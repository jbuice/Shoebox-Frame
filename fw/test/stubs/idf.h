// SPDX-License-Identifier: MIT
// Just enough of ESP-IDF to compile settings.c, note.c and guard.c on the computer, also those of the versions before. The tests supply the functions: ../simcfg.h, and for version 1.2
// the storage library of ESP-IDF itself (../nvs_lib.sh).
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
#define ESP_ERR_INVALID_STATE 0x103
#define ESP_ERR_INVALID_RESPONSE 0x108
#define ESP_ERR_NVS_NOT_FOUND 0x1102
#define ESP_ERR_NVS_INVALID_LENGTH 0x110c
#define RTC_DATA_ATTR   __attribute__((section("rtc_data")))
#define RTC_NOINIT_ATTR __attribute__((section("rtc_noinit")))
extern long sim_errors;                           // lines that the firmware has written as errors
#define ESP_LOGE(tag, ...) do { sim_errors++; if (0) printf(__VA_ARGS__); } while (0)
#define ESP_LOGW(tag, ...) do { if (0) printf(__VA_ARGS__); } while (0)
#define ESP_LOGI ESP_LOGW
static inline const char *esp_err_to_name(esp_err_t e) { (void)e; return "error"; }
// ---- partitions: the same structure as in ESP-IDF, whose own library also uses it (back.sh compares the two) ----
typedef struct { void *flash_chip; int type, subtype; uint32_t address, size, erase_size; char label[17]; bool encrypted, readonly; } esp_partition_t;
enum { ESP_PARTITION_TYPE_DATA = 1, ESP_PARTITION_TYPE_ANY = 0xFF, ESP_PARTITION_SUBTYPE_DATA_NVS = 2, ESP_PARTITION_SUBTYPE_ANY = 0xFF };
const esp_partition_t *esp_partition_find_first(int type, int sub, const char *label);
esp_err_t esp_partition_register_external(void *chip, size_t off, size_t size, const char *label, int type, int sub, const esp_partition_t **out);
esp_err_t esp_partition_read(const esp_partition_t *p, size_t off, void *buf, size_t len);
esp_err_t esp_partition_write(const esp_partition_t *p, size_t off, const void *buf, size_t len);
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t off, size_t len);
typedef uint32_t nvs_handle_t;
enum { NVS_READONLY, NVS_READWRITE };
esp_err_t nvs_flash_init_partition(const char *p);
esp_err_t nvs_flash_deinit_partition(const char *p);
esp_err_t nvs_flash_erase_partition(const char *p);
esp_err_t nvs_open_from_partition(const char *p, const char *ns, int mode, nvs_handle_t *h);
esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *out, size_t *len);
esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *v, size_t len);
esp_err_t nvs_commit(nvs_handle_t h);
void nvs_close(nvs_handle_t h);
typedef enum { ESP_OTA_IMG_NEW, ESP_OTA_IMG_PENDING_VERIFY, ESP_OTA_IMG_VALID, ESP_OTA_IMG_INVALID, ESP_OTA_IMG_ABORTED, ESP_OTA_IMG_UNDEFINED = -1 } esp_ota_img_states_t;
const esp_partition_t *esp_ota_get_running_partition(void);
const esp_partition_t *esp_ota_get_boot_partition(void);
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *st);
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void);
esp_err_t esp_ota_mark_app_invalid_rollback_and_reboot(void);
typedef struct { char version[32], project_name[32]; } esp_app_desc_t;
const esp_app_desc_t *esp_app_get_description(void);
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *from);
esp_err_t esp_ota_get_partition_description(const esp_partition_t *p, esp_app_desc_t *d);
int esp_app_get_elf_sha256(char *dst, size_t size);
uint32_t esp_random(void);
typedef enum { ESP_RST_UNKNOWN, ESP_RST_POWERON, ESP_RST_SW = 3, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_DEEPSLEEP, ESP_RST_BROWNOUT, ESP_RST_USB = 11, ESP_RST_CPU_LOCKUP = 15 } esp_reset_reason_t;
esp_reset_reason_t esp_reset_reason(void);
void esp_restart(void) __attribute__((noreturn));
uint32_t esp_get_minimum_free_heap_size(void);
esp_err_t esp_efuse_mac_get_default(uint8_t *mac);
esp_err_t esp_task_wdt_reset(void);
int64_t esp_timer_get_time(void);
typedef uint32_t TickType_t;
#define pdMS_TO_TICKS(ms) (ms)
void vTaskDelay(TickType_t t);
typedef int spi_host_device_t;
