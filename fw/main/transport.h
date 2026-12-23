// SPDX-License-Identifier: MIT
// USB serial port: protocol frames in both directions, with log text between frames. A future WiFi transport would feed
// the same command layer (commands.h) and does not need any of this.
#pragma once
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "proto_core.h"

bool transport_init(void);                                            // false = USB cannot be used
void transport_poll(proto_handler_t h, void *ctx, TickType_t wait);   // handle what has arrived; returns after 0.3 s at the latest + one command
bool transport_send(uint8_t type, uint16_t seq, const void *payload, size_t len);
bool transport_host_present(void);   // a USB host is sending frame markers right now
uint32_t transport_bad_frames(void);
void transport_flush(void);
