#!/usr/bin/env python3
"""ESP-IDF OTA selection records.  otadata.py SEQ new|valid FILE  writes the whole 8 KiB area with one record."""
import struct, sys, zlib

STATES = {"new": 0, "pending": 1, "valid": 2, "invalid": 3, "aborted": 4}

def record(seq, state):
    return struct.pack("<I20sII", seq, b"\xff" * 20, STATES[state], zlib.crc32(struct.pack("<I", seq), 0xFFFFFFFF))

def sector(seq, state):
    return record(seq, state).ljust(0x1000, b"\xff")

def parse(area):
    """-> (sector, seq) of the record the bootloader will use, or None"""
    best = None
    for i in (0, 1):
        seq, _, state, crc = struct.unpack("<I20sII", area[i * 0x1000:i * 0x1000 + 32])
        if seq in (0, 0xFFFFFFFF) or crc != zlib.crc32(struct.pack("<I", seq), 0xFFFFFFFF) or state in (3, 4):
            continue
        if best is None or seq > best[1]:
            best = (i, seq)
    return best

if __name__ == "__main__":
    open(sys.argv[3], "wb").write(sector(int(sys.argv[1]), sys.argv[2]) + b"\xff" * 0x1000)
