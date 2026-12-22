// SPDX-License-Identifier: MIT
#pragma once
#include <stdint.h>
// The board carries an ST LSM6DS3TR-C motion sensor that stock may have left running. We do not use it: reset it, which
// puts it in power-down. Returns its WHO_AM_I value (0x6A when present).
uint8_t imu_power_down(void);
