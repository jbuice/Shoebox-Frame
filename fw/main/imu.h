// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stdint.h>
// The board carries an ST LSM6DS3TR-C motion sensor that stock may have left running. We do not use it: reset it, which
// puts it in power-down, and read back that both of its sensors are off.
typedef struct { uint8_t id; bool off; } imu_state_t;   // id: WHO_AM_I, 0x6A when present
imu_state_t imu_power_down(void);
