// SPDX-License-Identifier: MIT
// Drawing into a panel-ready frame. Coordinates are those of the viewer (origin top left, landscape).
#pragma once
#include <stdbool.h>
#include <stdint.h>

void draw_clear(uint8_t *f, uint8_t color);
void draw_rect(uint8_t *f, int x, int y, int w, int h, uint8_t color);
void draw_text(uint8_t *f, int x, int y, int scale, uint8_t color, const char *text);   // 8x8 font, ASCII, scaled
int  draw_text_width(int scale, const char *text);
void draw_text_center(uint8_t *f, int y, int scale, uint8_t color, const char *text);
// Low-battery mark in the picture's own bottom right corner. orientation: clockwise quarter turns of the stored picture.
void draw_battery_mark(uint8_t *f, uint8_t orientation);
