// SPDX-License-Identifier: MIT
// The rotation of fix round 1, as the second review tried it: its own app_step() and app_photos_changed(), cut out of its main.c by
// tests/on_old_code.sh, on its own store. Every case has to go wrong here; the same cases on the present code: fw/test/test_round.c probes.
#include "simflash.h"
#include "../main/settings.h"
store_t g_store; shown_t g_shown; settings_t g_settings;
static uint32_t s_pending, dice; static uint16_t s_pos; static bool s_force;
static bool display_busy(void) { return false; }
static uint32_t esp_random(void) { return dice; }
static bool is_photo(uint32_t id) { return id && id < SHOWN_WELCOME; }
#include "old_step.inc"
static void fresh(int n, bool shuffle)
{
    heal(); memset(mem, 0xFF, sizeof mem); assert(!st_mount(&g_store, &FL));
    for (int i = 1; i <= n; i++) { st_meta_t m = meta(i); assert(!st_add(&g_store, &m, frame(i), NULL)); }
    g_settings.shuffle = shuffle; g_shown.shown_id = g_shown.last_photo = 1; s_pending = 0;
}
static uint32_t drawn(void) { uint32_t id = s_pending; g_shown.shown_id = g_shown.last_photo = id; s_pending = 0; return id; }
int main(int c, char **v)
{
    switch (c > 1 ? v[1][0] : 0) {
    case 'a': fresh(3, true); dice = 0; app_step(1); assert(drawn() == 2); dice = 1; app_step(1); { uint32_t third = drawn(); printf("REASON mixed: 1, 2, %u\n", third); return third != 3; }
    case 'b': fresh(3, false); app_step(1); app_step(1); assert(drawn() == 3); app_step(1); { uint32_t next = drawn(); printf("REASON two quick presses: 1, 3, %u; 2 was never shown\n", next); return next != 2; }
    case 'c': fresh(3, false); app_show(3, false); drawn(); app_step(1); { uint32_t next = drawn(); printf("REASON show now: 1, 3, %u; 2 was never shown\n", next); return next != 2; }
    case 'd': fresh(3, false); assert(!st_reorder(&g_store, (uint32_t[]){ 3, 1, 2 }, 3)); app_step(1); { uint32_t next = drawn(); printf("REASON new order 3, 1, 2: %u comes next\n", next); return next != 3; }
    }
    return 2;
}
