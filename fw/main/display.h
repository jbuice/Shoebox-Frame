// SPDX-License-Identifier: MIT
// Panel task: one refresh at a time, in the background, so that USB stays responsive. A refresh ends within EPD_MAX_MS, whatever the
// panel does (epd.h). An independent timer watches that: if the task has not come back by then, it holds the panel in reset and
// restarts the chip. That counts as a crash, so a panel that always does this leads to safe mode.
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
void display_start(bool low_power);            // refresh from the buffer. What it meant and what became of it is noted by show_core.c
void display_low_power(void);                  // from now on: the computer has gone away in the middle of a refresh
display_result_t display_result(void);         // valid once !display_busy()
