// SPDX-License-Identifier: MIT
#include "note.h"
#include "proto_core.h"
#include <string.h>
#include "esp_app_desc.h"
#include "esp_mac.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"

enum { AT = 0x17F000, MAGIC = 0x31555050, SUM = 160 };       // the last sector of a half; "PPU1"; where the checksum is. The other places: DESIGN.md
_Static_assert(56 + sizeof(settings_t) == SUM, "the settings are the last thing in it");

// It is for this frame and this program, and it does not contradict itself
static bool ours(const uint8_t *b, const note_t *n)
{
    uint8_t mac[6];
    char build[17] = "";
    esp_app_get_elf_sha256(build, sizeof build);             // as INFO gives it, the rest zeros
    if (esp_efuse_mac_get_default(mac) != ESP_OK || memcmp(b + 8, mac, 6) || memcmp(b + 16, build, 16) || !settings_usable(&n->settings)) return false;
    const bool present = n->spare == NOTE_NOWHERE && n->witness == NOTE_NOWHERE;
    return present ? (n->kind == NOTE_FIRST || n->kind == NOTE_UPDATE) && n->settings_gen
                   : n->kind == NOTE_UPDATE && n->spare < 3 && n->witness < 3 && n->spare != n->witness;
}

const note_t *note_get(void)
{
    static note_t n;
    const esp_partition_t *me = esp_ota_get_running_partition();
    uint32_t last = 0;
    bool known = false;
    for (int i = 0; me && i < 5; i++) {                      // until it proves itself, or two readings in a row say the same
        uint8_t b[SUM + 4];
        const bool ok = esp_partition_read(me, AT, b, sizeof b) == ESP_OK;
        const uint32_t sum = crc32_update(0, b, SUM), all = crc32_update(sum, b + SUM, 4);
        if (ok && rd32(b) == MAGIC && rd16(b + 4) == SUM && rd32(b + SUM) == sum) {
            n = (note_t){ .kind = rd16(b + 6), .records = rd32(b + 32), .photos = rd32(b + 36), .erasing = rd32(b + 40), .spare = b[44], .witness = b[45],
                          .witness_crc = rd32(b + 48), .settings_gen = rd32(b + 52), .sum = sum };
            memcpy(&n.settings, b + 56, sizeof n.settings);
            return ours(b, &n) ? &n : NULL;
        }
        if (ok && known && all == last) break;
        known = ok;
        last = all;
    }
    return NULL;
}
