// SPDX-License-Identifier: MIT
// The original functions of ESP-IDF that decide which program starts, on simulated start records: the loader's, and those with which a program looks at its
// own record, confirms itself, or gives itself up. They are not in this file: loader.test.mjs cuts them out of the sources into idf.inc. What they need of the chip is here.
// Input, many times: two records of 32 bytes; 2 bytes: is there a sound program in half 0, in half 1?
// Output for each: the half that starts, or NOTHING; the state that this program finds in its record; the records; the records after it has confirmed itself; and after it has given itself up instead.
#include <setjmp.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/param.h>
#define ESP_LOGE(tag, ...) ((void)0)
#define ESP_LOGW(tag, ...) ((void)0)
#define ESP_LOGI(tag, ...) ((void)0)
#define ESP_LOGD(tag, ...) ((void)0)
#define CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE 1
#define BOOTLOADER_BUILD 1
enum { ESP_OK, ESP_FAIL = -1, ESP_ERR_INVALID_ARG = 0x102, ESP_ERR_NOT_FOUND = 0x105, ESP_ERR_NOT_SUPPORTED, ESP_ERR_OTA_ROLLBACK_FAILED = 0x1504 };
enum { FACTORY_INDEX = -1, TEST_APP_INDEX = -2, INVALID_INDEX = -99, MAX_OTA_SLOTS = 16, SPI_SEC_SIZE = 4096, FLASH_SECTOR_SIZE = 4096, ESP_PARTITION_SUBTYPE_APP_OTA_MIN = 0x10 };
enum { AT = 0x49000, HALF = 0x180000, NOTHING = 255, NO_RECORD = 254 };
typedef int esp_err_t;
typedef enum { ESP_OTA_IMG_NEW, ESP_OTA_IMG_PENDING_VERIFY, ESP_OTA_IMG_VALID, ESP_OTA_IMG_INVALID, ESP_OTA_IMG_ABORTED, ESP_OTA_IMG_UNDEFINED = -1 } esp_ota_img_states_t;
typedef struct { uint32_t ota_seq; uint8_t seq_label[20]; uint32_t ota_state, crc; } esp_ota_select_entry_t;
typedef struct { uint32_t offset, size; } esp_partition_pos_t;
typedef struct { esp_partition_pos_t ota_info, factory, test, ota[MAX_OTA_SLOTS]; uint32_t app_count; } bootloader_state_t;
typedef struct { int half; } esp_image_metadata_t;
typedef struct { uint8_t subtype; uint32_t erase_size; } esp_partition_t;
enum { ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY = 0, ESP_IMAGE_VERIFY_SILENT };

static const bootloader_state_t BS = { .ota_info = { AT, 2 * SPI_SEC_SIZE }, .ota = { { 0x50000, HALF }, { 0x1D0000, HALF } }, .app_count = 2 };
static const esp_partition_t DATA = { 0, SPI_SEC_SIZE };
static uint8_t F[2 * SPI_SEC_SIZE], sound[2], started;
static jmp_buf over;
static void finish(int what) { started = (uint8_t)what; longjmp(over, 1); }
static esp_err_t erase(size_t o) { memset(F + o, 0xFF, SPI_SEC_SIZE); return ESP_OK; }
static esp_err_t program(size_t o, const uint8_t *p, size_t n) { while (n--) F[o++] &= *p++; return ESP_OK; }      // flash: only from 1 to 0

static uint32_t esp_rom_crc32_le(uint32_t c, const uint8_t *b, uint32_t n) { for (c = ~c; n--;) { c ^= *b++; for (int i = 0; i < 8; i++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); } return ~c; }
static bool esp_flash_encryption_enabled(void) { return false; }
static const void *bootloader_mmap(uint32_t at, uint32_t n) { return n ? F + at - AT : NULL; }
#define bootloader_munmap(p) ((void)0)
static esp_err_t bootloader_flash_erase_sector(size_t sector) { return erase(sector * SPI_SEC_SIZE - AT); }
static esp_err_t bootloader_flash_write(size_t at, const void *p, size_t n, bool encrypted) { return encrypted ? ESP_FAIL : program(at - AT, p, n); }
static esp_err_t bootloader_load_image(const esp_partition_pos_t *p, esp_image_metadata_t *d) { d->half = p->offset == BS.ota[1].offset; return sound[d->half] ? ESP_OK : ESP_FAIL; }
static void load_image(const esp_image_metadata_t *d) { finish(d->half); }
static void bootloader_reset(void) { finish(NOTHING); }
static const esp_partition_t *read_otadata(esp_ota_select_entry_t *two) { memcpy(two, F, 32); memcpy(two + 1, F + SPI_SEC_SIZE, 32); return &DATA; }
static int esp_ota_get_app_partition_count(void) { return (int)BS.app_count; }
static bool is_ota_partition(const esp_partition_t *p) { return p->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MIN; }
static const esp_partition_t *esp_partition_find_first(int type, int subtype, const char *label)       // there is no factory program on this frame
{
    static const esp_partition_t OTA[2] = { { ESP_PARTITION_SUBTYPE_APP_OTA_MIN, 0 }, { ESP_PARTITION_SUBTYPE_APP_OTA_MIN + 1, 0 } };
    return subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MIN ? &OTA[subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN] : NULL;
}
static esp_err_t image_validate(const esp_partition_t *p, int how) { return sound[p->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN] ? ESP_OK : ESP_FAIL; }
static esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t at, size_t n) { return n == p->erase_size ? erase(at) : ESP_FAIL; }
static esp_err_t esp_partition_write(const esp_partition_t *p, size_t at, const void *s, size_t n) { return n <= p->erase_size ? program(at, s, n) : ESP_FAIL; }
#include "idf.inc"

static void records(void) { fwrite(F, 32, 1, stdout); fwrite(F + SPI_SEC_SIZE, 32, 1, stdout); }
int main(void)
{
    uint8_t in[66];
    while (fread(in, sizeof in, 1, stdin)) {
        erase(0); erase(SPI_SEC_SIZE); program(0, in, 32); program(SPI_SEC_SIZE, in + 32, 32); memcpy(sound, in + 64, 2);
        if (!setjmp(over)) {                             // like call_start_cpu0() in bootloader_start.c
            int index = bootloader_utility_get_selected_boot_partition(&BS);
            if (index == INVALID_INDEX) bootloader_reset();
            bootloader_utility_load_boot_image(&BS, index);
        }
        esp_partition_t me = { (uint8_t)(ESP_PARTITION_SUBTYPE_APP_OTA_MIN + started), 0 };
        esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
        esp_err_t e = started == NOTHING ? ESP_FAIL : esp_ota_get_state_partition(&me, &st);
        putchar(started); putchar(e ? NO_RECORD : (uint8_t)st); records();
        uint8_t was[sizeof F]; memcpy(was, F, sizeof F);
        if (started != NOTHING) esp_ota_mark_app_valid_cancel_rollback();
        records(); memcpy(F, was, sizeof F);
        if (started != NOTHING) esp_ota_mark_app_invalid_rollback();
        records();
    }
    return 0;
}
