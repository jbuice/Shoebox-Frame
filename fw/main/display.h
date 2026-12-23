// SPDX-License-Identifier: MIT
// Panel task: one refresh at a time, in the background, so that USB stays responsive.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "epd.h"

typedef struct {
    bool ok, ever;          // result of the last refresh; ever = there was one since power-on
    uint32_t count;         // refreshes since power-on
    epd_stats_t stats;
} display_result_t;

bool display_init(void);                       // false = out of memory
bool display_busy(void);
uint8_t *display_buffer(void);                 // 30,000 bytes; fill it only while !display_busy()
void display_start(uint32_t shown_id, bool low_power);   // refresh from the buffer; records shown_id when it worked
display_result_t display_result(void);
