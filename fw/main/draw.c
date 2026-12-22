// SPDX-License-Identifier: MIT
#include "draw.h"
#include "board.h"
#include "font8x8.h"
#include <string.h>

void draw_clear(uint8_t *f, uint8_t c) { memset(f, c * 0x55, FRAME_BYTES); }

static inline void px(uint8_t *f, int x, int y, uint8_t c)
{
    if (x < 0 || y < 0 || x >= EPD_W || y >= EPD_H) return;
    uint8_t *b = &f[(EPD_H - 1 - y) * (EPD_W / 4) + x / 4];   // rows are stored bottom first
    int sh = 6 - 2 * (x & 3);
    *b = (uint8_t)((*b & ~(3 << sh)) | c << sh);
}

void draw_rect(uint8_t *f, int x, int y, int w, int h, uint8_t c)
{
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) px(f, x + i, y + j, c);
}

void draw_text(uint8_t *f, int x, int y, int scale, uint8_t c, const char *t)
{
    for (; *t; t++, x += 8 * scale) {
        unsigned ch = (unsigned char)*t;
        if (ch >= 0x80) ch = '?';
        for (int r = 0; r < 8; r++)
            for (int b = 0; b < 8; b++)
                if (font8x8_basic[ch][r] >> b & 1) draw_rect(f, x + b * scale, y + r * scale, scale, scale, c);
    }
}

int draw_text_width(int scale, const char *t) { return (int)strlen(t) * 8 * scale; }

void draw_text_center(uint8_t *f, int y, int scale, uint8_t c, const char *t)
{
    draw_text(f, (EPD_W - draw_text_width(scale, t)) / 2, y, scale, c, t);
}

void draw_battery_mark(uint8_t *f, uint8_t o)
{
    enum { W = 30, H = 16, M = 14 };                                  // the case covers about 10 pixels at every edge
    int pw = (o & 1) ? EPD_H : EPD_W, ph = (o & 1) ? EPD_W : EPD_H;   // size of the upright picture
    for (int j = 0; j < H; j++) for (int i = 0; i < W; i++) {
        uint8_t c = COL_WHITE;
        bool body = i >= 2 && i < 25 && j >= 2 && j < 14, inner = i >= 4 && i < 23 && j >= 4 && j < 12;
        bool tip = i >= 25 && i < 28 && j >= 6 && j < 10;
        if ((body && !inner) || tip) c = COL_BLACK;
        if (i >= 5 && i < 9 && j >= 5 && j < 11) c = COL_RED;
        int x = pw - M - W + i, y = ph - M - H + j;
        switch (o & 3) {                       // same turn as the web page applies to the picture
        case 0: px(f, x, y, c); break;
        case 1: px(f, EPD_W - 1 - y, x, c); break;
        case 2: px(f, EPD_W - 1 - x, EPD_H - 1 - y, c); break;
        case 3: px(f, y, EPD_H - 1 - x, c); break;
        }
    }
}
