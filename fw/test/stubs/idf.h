// SPDX-License-Identifier: MIT
// Just enough of ESP-IDF to compile the real settings.c and guard.c on the computer. test_health.c supplies the functions:
// a simulated settings storage, loader records and faults at every single access.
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
#define RTC_DATA_ATTR
#define RTC_NOINIT_ATTR
#define ESP_LOGE(tag, ...) do { if (0) printf(__VA_ARGS__); } while (0)
#define ESP_LOGW ESP_LOGE
#define ESP_LOGI ESP_LOGE
static inline const char *esp_err_to_name(esp_err_t e) { (void)e; return "error"; }
typedef struct { const char *label; } esp_partition_t;
enum { ESP_PARTITION_TYPE_DATA = 1, ESP_PARTITION_SUBTYPE_DATA_NVS = 2 };
const esp_partition_t *esp_partition_find_first(int type, int sub, const char *label);
esp_err_t esp_partition_register_external(void *chip, size_t off, size_t size, const char *label, int type, int sub, const esp_partition_t **out);
typedef int nvs_handle_t;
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
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *st);
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void);
esp_err_t esp_ota_mark_app_invalid_rollback_and_reboot(void);
int esp_app_get_elf_sha256(char *dst, size_t size);
uint32_t esp_random(void);
typedef enum { ESP_RST_POWERON = 1, ESP_RST_SW = 3, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_DEEPSLEEP, ESP_RST_BROWNOUT, ESP_RST_CPU_LOCKUP = 15 } esp_reset_reason_t;
esp_reset_reason_t esp_reset_reason(void);
