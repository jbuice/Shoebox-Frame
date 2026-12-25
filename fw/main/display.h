// SPDX-License-Identifier: MIT
// Panel task: one refresh at a time, in the background, so that USB stays responsive. A refresh ends within EPD_MAX_MS, whatever the
// panel does (epd.h). An independent timer watches that: if the task has not come back by then, it holds the panel in reset and
// restarts the chip. The photo memory counts such ends: after SHOW_STUCK_MAX of them it draws once a day by itself, or when it is asked to (show_core.h).
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "epd.h"

typedef struct {
    bool ok, ever;          // result of the last refresh; ever = there was one since power-on
    uint32_t count;         // refreshes since power-on
    epd_stats_t stats;
} display_result_t;

#define DISPLAY_MAX_MS (EPD_MAX_MS + 10000)     // after this time a refresh is over, or the chip has restarted
bool display_init(void);                       // false = out of memory
bool display_busy(void);
uint8_t *display_buffer(void);                 // 30,000 bytes; fill it only while !display_busy()
void display_start(uint16_t no, bool low_power);       // refresh from the buffer. What it meant and what became of it is noted by show_core.c; no: its number there (st_glass_t)
bool display_complete(uint16_t no);            // the panel has finished this one, and no other has begun since. Known from that moment on, also after a crash or a reset
void display_low_power(bool on);               // from now on: a computer has gone away, or come, in the middle of a refresh
display_result_t display_result(void);         // valid once !display_busy()
