/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "driver/spi_master.h"
#include "esp_err.h"

typedef struct {
    uint32_t power_on_ms, refresh_ms, total_ms;
    uint8_t rev[3];          // controller revision bytes, all zero or all 0xFF when the panel does not answer
    bool off;                // the panel reported "high voltage off" and took the deep sleep command
} epd_stats_t;

esp_err_t epd_bus_init(void);                 // pins and SPI bus; safe to call again
spi_host_device_t epd_spi_host(void);
// Full cycle: reset, init, write 30,000 bytes, refresh, power off, panel deep sleep. About 20 s, never more than EPD_MAX_MS.
// *low_power: light-sleep the CPU while the panel is busy (USB drops out meanwhile, so only on battery). May change meanwhile.
#define EPD_MAX_MS 66000
// complete (may be NULL) is called as soon as the picture is on the screen, before the panel is switched off. ESP_OK says the same; whether the panel is off, too, is in stats and epd_asleep.
esp_err_t epd_show(const uint8_t *frame, const volatile bool *low_power, void (*complete)(void), epd_stats_t *stats);
void epd_emergency_off(void);                 // from any task: holds the panel in reset, which switches its high voltage off
void epd_blind_off(void);                     // before epd_start, for sleep_blind: only the reset pin, unless the panel is known to sleep. Nothing is written down, and nothing asked
void epd_start(void);                         // first thing after the start: a panel that is not known to sleep is held in reset, whatever it was doing
bool epd_rest(void);                          // before deep sleep: puts the panel to sleep if it is not, at most 8 s. false = it does not answer: only reset. Or epd_waits
void epd_leave_alone(bool for_good);          // epd_rest does nothing any more but hold it in reset, until a picture change has succeeded; or only in this start, as after an
                                              // epd_rest that has failed: nobody looks at the button while it waits for an answer
bool epd_waits(void);                         // after a power failure epd_rest leaves it to the next start
bool epd_asleep(void);                        // it has confirmed that its high voltage is off, and has been sent to its own deep sleep
void epd_pins_sleep(void);                    // before deep sleep: let the chip isolate the panel's pins like all others
#ifdef PICPAK_BENCH
void epd_bench_sleep(bool *reacts_awake, bool *reacts_asleep);   // does the panel still react to "power on" in its deep sleep?
#endif
