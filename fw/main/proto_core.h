// SPDX-License-Identifier: MIT
// USB frame format (docs/PROTOCOL.md). No hardware access: also compiled into the host tests.
//   A5 5A | version | type | seq (LE16) | len (LE16) | payload[len] | CRC32 (LE32) over version..payload
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PROTO_VERSION     1
#define PROTO_SYNC0       0xA5
#define PROTO_SYNC1       0x5A
#define PROTO_HEADER      8
#define PROTO_MAX_PAYLOAD 4200
#define PROTO_MAX_FRAME   (PROTO_HEADER + PROTO_MAX_PAYLOAD + 4)
#define PROTO_RESPONSE    0x80

typedef struct {
    uint8_t version, type;
    uint16_t seq, len;
    const uint8_t *payload;
} proto_frame_t;

typedef struct {
    uint8_t buf[PROTO_MAX_FRAME];
    size_t have;
    uint32_t bad_crc;   // frames dropped because of a CRC or length error
} proto_parser_t;

typedef void (*proto_handler_t)(void *ctx, const proto_frame_t *f);

uint32_t crc32_update(uint32_t crc, const void *data, size_t len);   // start with 0; same as zlib crc32
void proto_reset(proto_parser_t *p);
void proto_feed(proto_parser_t *p, const uint8_t *data, size_t len, proto_handler_t h, void *ctx);
// Writes a complete frame to out (at least PROTO_HEADER + len + 4 bytes). Returns its size, 0 if too long.
size_t proto_build(uint8_t *out, size_t cap, uint8_t type, uint16_t seq, const void *payload, size_t len);

static inline uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static inline uint32_t rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static inline void wr16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static inline void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
