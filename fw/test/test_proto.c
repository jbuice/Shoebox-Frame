// SPDX-License-Identifier: MIT
#include "../main/proto_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int seen;
static uint8_t last[PROTO_MAX_PAYLOAD];
static proto_frame_t lf;
static void on(void *c, const proto_frame_t *f) { (void)c; seen++; lf = *f; memcpy(last, f->payload, f->len); }

int main(void)
{
    assert(crc32_update(0, "123456789", 9) == 0xCBF43926u);
    static proto_parser_t p;
    static uint8_t f[PROTO_MAX_FRAME], pay[PROTO_MAX_PAYLOAD];
    for (size_t i = 0; i < sizeof pay; i++) pay[i] = (uint8_t)(i % 7 ? rand() : 0xA5);   // full of false starts
    size_t n = proto_build(f, sizeof f, 0x11, 0x1234, pay, sizeof pay);
    assert(n == PROTO_MAX_FRAME && proto_build(f, sizeof f, 1, 1, pay, sizeof pay + 1) == 0);
    n = proto_build(f, sizeof f, 0x11, 0x1234, pay, sizeof pay);

    proto_feed(&p, f, n, on, NULL);
    assert(seen == 1 && lf.type == 0x11 && lf.seq == 0x1234 && lf.len == sizeof pay && !memcmp(last, pay, sizeof pay));
    for (size_t i = 0; i < n; i++) proto_feed(&p, f + i, 1, on, NULL);                   // byte by byte
    assert(seen == 2);
    proto_feed(&p, (const uint8_t *)"ESP-ROM:boot text\xA5\r\n\xA5", 21, on, NULL);       // text and a stray sync byte before a frame
    proto_feed(&p, f, n, on, NULL);
    assert(seen == 3);
    for (int k = 0; k < 2000; k++) {                                                     // any damaged byte: dropped, next frame arrives
        size_t m = proto_build(f, sizeof f, 1, (uint16_t)k, pay, (size_t)(k % 40));
        size_t bad = (size_t)rand() % m;
        uint8_t keep = f[bad];
        f[bad] ^= (uint8_t)(1 + rand() % 255);
        int before = seen;
        proto_feed(&p, f, m, on, NULL);
        assert(seen == before);
        f[bad] = keep;
        proto_reset(&p);                                                                 // what the firmware does after a pause
        proto_feed(&p, f, m, on, NULL);
        assert(seen == before + 1 && lf.seq == (uint16_t)k);
    }
    proto_reset(&p);
    int before = seen;
    for (int k = 0; k < 20000; k++) {                                                    // garbage must not crash or overflow
        uint8_t g[300];
        size_t m = (size_t)rand() % sizeof g;
        for (size_t i = 0; i < m; i++) g[i] = rand() % 4 ? (uint8_t)rand() : (rand() % 2 ? 0xA5 : 0x5A);
        proto_feed(&p, g, m, on, NULL);
        assert(p.have < sizeof p.buf);
    }
    assert(seen == before);
    puts("proto ok");
}
