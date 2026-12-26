// SPDX-License-Identifier: MIT
// PICPAK 4.2" (ESP32-C3) wiring. Source: open-picpak documentation, checked against the test unit.
#pragma once

#define PIN_EPD_SCLK 6
#define PIN_EPD_MOSI 3
#define PIN_EPD_MISO 4
#define PIN_EPD_CS   9
#define PIN_EPD_DC   8
#define PIN_EPD_RST  10
#define PIN_EPD_BUSY 20   // low = busy
#define PIN_IMU_CS   7    // motion sensor on the same SPI bus; we only switch it off
#define PIN_BUTTON   2    // low = pressed; the same pin carries the battery divider (ADC1 channel 2)
#define PIN_LED      21   // high = on
#define PIN_USB_DM   18
#define PIN_USB_DP   19

#define EPD_W 400
#define EPD_H 300
#define FRAME_BYTES (EPD_W * EPD_H / 4)   // 2 bits per pixel = 30,000

// Flash. The app itself never writes the partition table or the loader; since 1.6.0 the installer page does, on a first
// installation (Shoebox's own chain) and on the way back (the copy's). The original software leaves a gap
// at 0x4C000; its photo area begins where ours does and is limited here to the part of the chip that really exists.
#define CFG_OFFSET    0x4C000u
#define CFG_SIZE      0x3000u            // settings. The sector after it holds the installer's receipt
#define PHOTOS_OFFSET 0x350000u
#define PHOTOS_SIZE   0xCB0000u

// 2-bit colour codes, leftmost pixel in the top bits, rows stored bottom row first (panel scan order)
enum { COL_BLACK = 0, COL_WHITE = 1, COL_YELLOW = 2, COL_RED = 3 };
