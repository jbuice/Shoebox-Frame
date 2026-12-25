// SPDX-License-Identifier: MIT
// The loader's part as it really is, instead of the simple form in board.c: -DBOARD_LOADER='"loader.h"'. The two start records and the two programs are those in the simulated flash, every start goes through
// the original functions of ESP-IDF, and so does everything that the firmware asks or changes there. The power can fail while they write. loader.py cuts them out of ESP-IDF's sources into idf.inc;
// web/test/loader.test.mjs compares what the pages believe about them with the same ones. For tests/whole_life.sh.
// This program plays every version of ours that the installer puts on the frame, as long as it is of the same kind: name, version and build are those in the flash.
#include <inttypes.h>
#include <math.h>
#include <sys/param.h>
#define CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE 1                                   // the loader of the frame has that: a new version gets one try
#define BOOTLOADER_BUILD 1
#define ESP_ERR_OTA_ROLLBACK_FAILED 0x1504
#define ESP_IMAGE_VERIFY_SILENT 0
enum { RECORDS = 0x49000, SPI_SEC_SIZE = 4096, FLASH_SECTOR_SIZE = 4096, FACTORY_INDEX = -1, TEST_APP_INDEX = -2, INVALID_INDEX = -99, MAX_OTA_SLOTS = 16 };
typedef struct { uint32_t ota_seq; uint8_t seq_label[20]; uint32_t ota_state, crc; } esp_ota_select_entry_t;
typedef struct { uint32_t offset, size; } esp_partition_pos_t;
typedef struct { esp_partition_pos_t ota_info, factory, test, ota[MAX_OTA_SLOTS]; uint32_t app_count; } bootloader_state_t;
typedef struct { int half; } esp_image_metadata_t;

static uint32_t turn(uint32_t x, int n) { return x >> n | x << (32 - n); }
static void sha256(const uint8_t *b, uint32_t n, uint8_t out[32])                  // of whole blocks of 64 bytes, and the rest
{
    static uint32_t K[64]; uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 }; uint8_t last[128] = { 0 };
    if (!K[0]) for (int i = 0, p = 2; i < 64; p++) { bool prime = true; for (int q = 2; q * q <= p; q++) prime &= p % q != 0; if (prime) { long double r = cbrtl(p); K[i++] = (uint32_t)((r - floorl(r)) * 4294967296.0L); } }
    const uint32_t whole = n & ~63u, all = whole + (n % 64 < 56 ? 64 : 128); memcpy(last, b + whole, n % 64); last[n % 64] = 0x80; for (int i = 0; i < 4; i++) last[all - whole - 1 - (uint32_t)i] = (uint8_t)(n * 8 >> 8 * i);
    for (uint32_t o = 0; o < all; o += 64) {
        const uint8_t *p = o < whole ? b + o : last + (o - whole); uint32_t w[64], v[8]; memcpy(v, h, sizeof v);
        for (int i = 0; i < 64; i++) w[i] = i < 16 ? (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3]
            : w[i - 16] + (turn(w[i - 15], 7) ^ turn(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (turn(w[i - 2], 17) ^ turn(w[i - 2], 19) ^ w[i - 2] >> 10);
        for (int i = 0; i < 64; i++) {
            const uint32_t a = v[7] + (turn(v[4], 6) ^ turn(v[4], 11) ^ turn(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i], c = (turn(v[0], 2) ^ turn(v[0], 13) ^ turn(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            memmove(v + 1, v, 28); v[4] += a; v[0] = a + c;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    for (int i = 0; i < 32; i++) out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
}
/** Is there a complete program? Like esp_image_verify(): the parts, the sum over them, SHA-256 over everything. */
static bool sound(uint32_t at)
{
    const uint8_t *b = W->flash + at; uint32_t o = 24; uint8_t x = 0xEF, sum[32];
    if (b[0] != 0xE9 || !b[1] || b[1] > 16 || b[12] != 5 || b[13] || b[23] != 1) return false;
    for (int i = 0; i < b[1]; i++) {
        const uint32_t n = rd32(b + o + 4); if (n % 4 || n > 0x180000 || o + 8 + n > 0x180000 - 64) return false;
        const uint32_t end = o + 8 + n; for (o += 8; o < end; o++) x ^= b[o];
    }
    const uint32_t end = (o + 16) & ~15u; sha256(b, end, sum); return b[end - 1] == x && !memcmp(b + end, sum, 32);
}

static const esp_partition_t *half(int h)
{
    static const esp_partition_t p[2] = { { .type = ESP_PARTITION_TYPE_APP, .subtype = ESP_PARTITION_SUBTYPE_APP_OTA_0, .address = HALF(0), .size = 0x180000, .erase_size = 4096, .label = "ota_0" },
                                          { .type = ESP_PARTITION_TYPE_APP, .subtype = ESP_PARTITION_SUBTYPE_APP_OTA_0 + 1, .address = HALF(1), .size = 0x180000, .erase_size = 4096, .label = "ota_1" } };
    return &p[h];
}
static const uint8_t *in_flash(uint32_t o) { return W->flash + HALF(W->half) + o; }
const esp_app_desc_t *esp_app_get_description(void) { static esp_app_desc_t d; memcpy(d.version, in_flash(48), 32); memcpy(d.project_name, in_flash(80), 32); return &d; }
int esp_app_get_elf_sha256(char *dst, size_t size) { char t[10]; for (int i = 0; i < 9; i++) t[i] = "0123456789abcdef"[in_flash(176)[i / 2] >> (i % 2 ? 0 : 4) & 15]; t[9] = 0; snprintf(dst, size, "%s", t); return (int)strlen(dst) + 1; }
const esp_partition_t *esp_ota_get_running_partition(void) { return half(W->half); }
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *from) { (void)from; return half(!W->half); }

// ---- what the functions of ESP-IDF need of the chip ----
static jmp_buf choice;
static bool esp_flash_encryption_enabled(void) { return false; }
static const void *bootloader_mmap(uint32_t at, uint32_t n) { static uint8_t b[2 * 4096]; return n <= sizeof b && fl_read(at, b, n) == ESP_OK ? b : NULL; }
#define bootloader_munmap(p) ((void)0)
static esp_err_t bootloader_flash_erase_sector(size_t n) { return fl_erase((uint32_t)n * 4096, 4096); }
static esp_err_t bootloader_flash_write(size_t at, const void *p, size_t n, bool encrypted) { (void)encrypted; return fl_write((uint32_t)at, p, (uint32_t)n); }
static esp_err_t bootloader_load_image(const esp_partition_pos_t *p, esp_image_metadata_t *d) { d->half = p->offset == HALF(1); return sound(p->offset) ? ESP_OK : ESP_FAIL; }
static void load_image(const esp_image_metadata_t *d) { W->half = d->half; _longjmp(choice, 1); }
static void bootloader_reset(void) { W->half = -1; _longjmp(choice, 1); }
static esp_err_t image_validate(const esp_partition_t *p, int mode) { (void)mode; return sound(p->address) ? ESP_OK : ESP_FAIL; }
static int esp_ota_get_app_partition_count(void) { return 2; }
static bool is_ota_partition(const esp_partition_t *p) { return p && p->type == ESP_PARTITION_TYPE_APP; }
static const esp_partition_t *read_otadata(esp_ota_select_entry_t *two)
{
    static const esp_partition_t records = { .type = ESP_PARTITION_TYPE_DATA, .subtype = ESP_PARTITION_SUBTYPE_DATA_OTA, .address = RECORDS, .size = 2 * 4096, .erase_size = 4096, .label = "otadata" };
    for (int i = 0; i < 2; i++) if (fl_read(RECORDS + 4096 * (uint32_t)i, (uint8_t *)&two[i], sizeof *two)) return NULL;
    return &records;
}
static const esp_partition_t *find_program(esp_partition_type_t type, esp_partition_subtype_t sub, const char *label)
{ (void)label; const int h = (int)sub - ESP_PARTITION_SUBTYPE_APP_OTA_0; return type == ESP_PARTITION_TYPE_APP && (h == 0 || h == 1) ? half(h) : NULL; }
#define esp_partition_find_first find_program
#define TAG "boot"
#define TRY_LOG_FORMAT "partition %d at 0x%" PRIx32 ", 0x%" PRIx32
#include "idf.inc"
#undef TAG
#undef esp_partition_find_first

// Before 1.4, 1.4, or from 1.5 on: each of these keeps its settings in a format of its own. (Before 1.4 it needs nothing of what the installer leaves there)
static int kind(const char *version) { return version[0] > '1' || version[2] > '4' ? 5 : version[2] == '4' ? 4 : 3; }
/** One start of the chip, up to the program. -> is it this one? If not, W->half says which one starts; -1: nothing does. */
static bool loader(void)
{
    static const bootloader_state_t two = { .ota_info = { RECORDS, 2 * 4096 }, .ota = { { HALF(0), 0x180000 }, { HALF(1), 0x180000 } }, .app_count = 2 };
    if (!W->chosen && !_setjmp(choice)) {                                          // like call_start_cpu0() in bootloader_start.c
        const int i = bootloader_utility_get_selected_boot_partition(&two); if (i == INVALID_INDEX) bootloader_reset();
        bootloader_utility_load_boot_image(&two, i);
    }
    const char *version = W->half < 0 ? "" : (const char *)in_flash(48);
    W->chosen = W->half < 0 || memcmp(in_flash(80), "picpak_family", 14) || kind(version) != kind(FW_VERSION);
    W->crash_after = strstr(version, "dead") ? 300000 : 0; W->crash_from = 0; W->crash_to = NEVER;      // a version that never works
    return !W->chosen;
}
