// SPDX-License-Identifier: MIT
#include "proto_core.h"
#include <string.h>

uint32_t crc32_update(uint32_t crc, const void *data, size_t len)
{
    static const uint32_t T[16] = {
        0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
        0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c };
    const uint8_t *p = data;
    crc = ~crc;
    while (len--) {
        crc ^= *p++;
        crc = (crc >> 4) ^ T[crc & 15];
        crc = (crc >> 4) ^ T[crc & 15];
    }
    return ~crc;
}

void proto_reset(proto_parser_t *p) { p->have = 0; }

// Drop the first byte and everything up to the next possible start of a frame.
static void resync(proto_parser_t *p)
{
    size_t i = 1;
    while (i < p->have && !(p->buf[i] == PROTO_SYNC0 && (i + 1 == p->have || p->buf[i + 1] == PROTO_SYNC1))) i++;
    memmove(p->buf, p->buf + i, p->have - i);
    p->have -= i;
}

static void drain(proto_parser_t *p, proto_handler_t h, void *ctx)
{
    while (p->have) {
        if (p->buf[0] != PROTO_SYNC0 || (p->have > 1 && p->buf[1] != PROTO_SYNC1)) { resync(p); continue; }
        if (p->have < PROTO_HEADER) return;
        size_t len = rd16(p->buf + 6), total = PROTO_HEADER + len + 4;
        if (len > PROTO_MAX_PAYLOAD) { p->bad_crc++; resync(p); continue; }
        if (p->have < total) return;
        if (crc32_update(0, p->buf + 2, PROTO_HEADER - 2 + len) != rd32(p->buf + PROTO_HEADER + len)) {
            p->bad_crc++;
            resync(p);
            continue;
        }
        proto_frame_t f = { .version = p->buf[2], .type = p->buf[3], .seq = rd16(p->buf + 4),
                            .len = (uint16_t)len, .payload = p->buf + PROTO_HEADER };
        h(ctx, &f);
        memmove(p->buf, p->buf + total, p->have - total);
        p->have -= total;
    }
}

void proto_feed(proto_parser_t *p, const uint8_t *data, size_t len, proto_handler_t h, void *ctx)
{
    while (len) {
        size_t n = sizeof p->buf - p->have;   // never 0: drain() always leaves less than one full frame
        if (n > len) n = len;
        memcpy(p->buf + p->have, data, n);
        p->have += n;
        data += n;
        len -= n;
        drain(p, h, ctx);
    }
}

size_t proto_build(uint8_t *out, size_t cap, uint8_t type, uint16_t seq, const void *payload, size_t len)
{
    if (len > PROTO_MAX_PAYLOAD || PROTO_HEADER + len + 4 > cap) return 0;
    out[0] = PROTO_SYNC0;
    out[1] = PROTO_SYNC1;
    out[2] = PROTO_VERSION;
    out[3] = type;
    wr16(out + 4, seq);
    wr16(out + 6, (uint16_t)len);
    if (len && payload != out + PROTO_HEADER) memmove(out + PROTO_HEADER, payload, len);
    wr32(out + PROTO_HEADER + len, crc32_update(0, out + 2, PROTO_HEADER - 2 + len));
    return PROTO_HEADER + len + 4;
}
