// SPDX-License-Identifier: MIT
// The long tests spent 99 % of their time in crc32_update(). This is the same function for them, eight bytes at a time. The one of the firmware is compiled beside it, as
// crc32_shipped() (gcc -Dcrc32_update=crc32_shipped ../main/proto_core.c); before every test begins the two are compared, and test_proto.c tests it with known values.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __SANITIZE_ADDRESS__
void *__asan_region_is_poisoned(void *from, size_t n);
#else
static void *__asan_region_is_poisoned(void *from, size_t n) { (void)from; (void)n; return NULL; }
#endif

uint32_t crc32_shipped(uint32_t crc, const void *data, size_t len);
uint32_t crc32_update(uint32_t crc, const void *data, size_t len);
static uint32_t T[8][256];
__attribute__((no_sanitize("address", "undefined"))) static uint32_t fast(uint32_t crc, const uint8_t *p, size_t len)
{
    for (; len >= 8; len -= 8, p += 8) {
        uint32_t a, b;
        memcpy(&a, p, 4);
        memcpy(&b, p + 4, 4);
        a ^= crc;
        crc = T[7][a & 255] ^ T[6][a >> 8 & 255] ^ T[5][a >> 16 & 255] ^ T[4][a >> 24] ^ T[3][b & 255] ^ T[2][b >> 8 & 255] ^ T[1][b >> 16 & 255] ^ T[0][b >> 24];
    }
    while (len--) crc = crc >> 8 ^ T[0][(crc ^ *p++) & 255];
    return crc;
}
uint32_t crc32_update(uint32_t crc, const void *data, size_t len)
{
    if (len && __asan_region_is_poisoned((void *)(uintptr_t)data, len)) return crc32_shipped(crc, data, len);        // which will be stopped by the sanitizer, with the right message
    return ~fast(~crc, data, len);
}
__attribute__((constructor)) static void compare(void)
{
    uint8_t b[1100];
    uint32_t x = 1;
    for (uint32_t i = 0; i < 256; i++) { x = i; for (int k = 0; k < 8; k++) x = x >> 1 ^ (x & 1 ? 0xEDB88320u : 0); T[0][i] = x; }
    for (int i = 0; i < 256; i++) for (int k = 1; k < 8; k++) T[k][i] = T[k - 1][i] >> 8 ^ T[0][T[k - 1][i] & 255];
    for (size_t i = 0; i < sizeof b; i++) b[i] = (uint8_t)((x = x * 1103515245u + 12345u) >> 16);
    for (size_t from = 0; from < 8; from++) for (size_t n = 0; n < sizeof b - 8; n += n < 40 ? 1 : 37)
        if (crc32_update((uint32_t)n * 2654435761u, b + from, n) != crc32_shipped((uint32_t)n * 2654435761u, b + from, n)) { fprintf(stderr, "fast_crc.c is not crc32_update()\n"); abort(); }
}
