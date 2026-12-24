// SPDX-License-Identifier: MIT
// Command layer: takes one request, answers through the given send function. See docs/PROTOCOL.md.
#pragma once
#include "proto_core.h"

enum {
    CMD_INFO = 0x01,
    CMD_UPLOAD_BEGIN = 0x10, CMD_UPLOAD_DATA = 0x11, CMD_UPLOAD_END = 0x12, CMD_UPLOAD_ABORT = 0x13,
    CMD_LIST = 0x20, CMD_READ = 0x21,
    CMD_DELETE = 0x30, CMD_REORDER = 0x31, CMD_CLEAR = 0x32,
    CMD_SHOW = 0x40,
    CMD_SETTINGS = 0x50, CMD_TIME = 0x51, CMD_SETTINGS_RESET = 0x52,
    CMD_REBOOT = 0x60, CMD_LOADER = 0x61,
    CMD_BENCH = 0x7E,        // exists only in the bench build
};
enum { RSP_OK = 0, RSP_BAD_REQUEST = 1, RSP_UNKNOWN = 2, RSP_NOT_FOUND = 3, RSP_FULL = 4, RSP_CRC = 5, RSP_FLASH = 6,
       RSP_STATE = 7, RSP_SAFE_MODE = 8, RSP_VERSION = 9, RSP_STORE = 10 };

typedef bool (*cmd_send_t)(uint8_t type, uint16_t seq, const void *payload, size_t len);
void commands_handle(void *send, const proto_frame_t *f);   // send is a cmd_send_t
