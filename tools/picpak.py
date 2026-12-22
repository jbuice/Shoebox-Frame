#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""PICPAK family frame: USB protocol client (docs/PROTOCOL.md). Also a small command line tool.

  picpak.py info | list | next | prev | screen | clear
  picpak.py upload FRAME.bin [TITLE]     30,000-byte packed frame
  picpak.py show ID | delete ID | read ID OUT.bin | set KEY=VALUE.. | reboot
"""
import json, struct, sys, os, time, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

STATUS = {0: "ok", 1: "bad request", 2: "unknown command", 3: "not found", 4: "full", 5: "data check failed", 6: "flash error",
          7: "wrong state", 8: "safe mode", 9: "protocol version"}
FRAME = 30000


class FrameError(Exception):
    def __init__(self, status, text):
        super().__init__("%s: %s" % (STATUS.get(status, status), text))
        self.status = status


def build(typ, seq, payload=b""):
    body = struct.pack("<BBHH", 1, typ, seq, len(payload)) + payload
    return b"\xa5\x5a" + body + struct.pack("<I", zlib.crc32(body))


class Picpak:
    def __init__(self, port, log=None):
        import serial
        self.s = serial.Serial()
        self.s.port, self.s.baudrate, self.s.timeout = port, 115200, 0.05
        # Leave both lines on, as the system opens the port. Switching DTR off first would leave RTS alone, which the
        # chip's USB block takes as "reset".
        self.s.dtr = self.s.rts = True
        self.s.open()
        self.buf, self.seq, self.log = b"", int(time.time()) & 0x7FFF, log

    def close(self):
        self.s.close()

    def _frames(self):
        """yield complete valid frames from the buffer; other bytes are log text"""
        while True:
            i = self.buf.find(b"\xa5\x5a")
            if i < 0:
                keep = 1 if self.buf.endswith(b"\xa5") else 0
                self._text(self.buf[:len(self.buf) - keep])
                self.buf = self.buf[len(self.buf) - keep:]
                return
            self._text(self.buf[:i])
            self.buf = self.buf[i:]
            if len(self.buf) < 8:
                return
            n = struct.unpack("<H", self.buf[6:8])[0]
            if n > 4200:
                self.buf = self.buf[1:]
                continue
            if len(self.buf) < 12 + n:
                return
            if zlib.crc32(self.buf[2:8 + n]) != struct.unpack("<I", self.buf[8 + n:12 + n])[0]:
                self.buf = self.buf[1:]
                continue
            f = self.buf[:12 + n]
            self.buf = self.buf[12 + n:]
            yield f[3], struct.unpack("<H", f[4:6])[0], f[8:8 + n]

    def _text(self, b):
        if b and self.log:
            self.log(b.decode("utf8", "replace"))

    def request(self, typ, payload=b"", timeout=3.0):
        self.seq = (self.seq + 1) & 0xFFFF
        self.s.write(build(typ, self.seq, payload))
        end = time.time() + timeout
        while time.time() < end:
            self.buf += self.s.read(max(1, self.s.in_waiting))
            for t, q, p in self._frames():
                if t == typ | 0x80 and q == self.seq:
                    if p[0]:
                        raise FrameError(p[0], p[1:].decode("utf8", "replace"))
                    return p[1:]
        raise TimeoutError("no answer to command 0x%02x" % typ)

    def connect(self, timeout=8):
        end = time.time() + timeout
        while True:
            try:
                return self.info(timeout=0.5)
            except TimeoutError:
                if time.time() > end:
                    raise

    def info(self, timeout=3):
        return json.loads(self.request(0x01, timeout=timeout))

    def upload(self, frame, title="", taken=0, orientation=0, flags=0, chunk=4096):
        assert len(frame) == FRAME
        t = title.encode()[:200]
        crc = zlib.crc32(frame)
        self.request(0x10, struct.pack("<IIIIBBB", FRAME, crc, taken, int(time.time()), orientation, flags, len(t)) + t)
        for o in range(0, FRAME, chunk):
            self.request(0x11, struct.pack("<I", o) + frame[o:o + chunk])
        pid, back = struct.unpack("<II", self.request(0x12, timeout=10))
        assert back == crc
        return pid

    def list(self):
        out, total = [], 1
        while len(out) < total:
            r = self.request(0x20, struct.pack("<H", len(out)))
            total, start, n = struct.unpack("<HHB", r[:5])
            o = 5
            for _ in range(n):
                pid, crc, taken, added, ori, flags, tl = struct.unpack("<IIIIBBB", r[o:o + 19])
                out.append(dict(id=pid, crc=crc, taken=taken, added=added, orientation=ori, flags=flags,
                                title=r[o + 19:o + 19 + tl].decode("utf8", "replace")))
                o += 19 + tl
            if not n:
                break
        return out

    def read(self, pid):
        return b"".join(self.request(0x21, struct.pack("<IIH", pid, o, min(4096, FRAME - o))) for o in range(0, FRAME, 4096))

    def delete(self, pid): self.request(0x30, struct.pack("<I", pid))
    def reorder(self, ids): self.request(0x31, struct.pack("<%dI" % len(ids), *ids))
    def clear(self): self.request(0x32, b"ERASE-ALL-PHOTOS", timeout=10)
    def show(self, pid): self.request(0x40, struct.pack("<BI", 0, pid))
    def step(self, n): self.request(0x40, struct.pack("<BI", 1 if n > 0 else 2, 0))
    def info_screen(self): self.request(0x40, struct.pack("<BI", 3, 0))
    def settings(self, **kv): return json.loads(self.request(0x50, "\n".join("%s=%s" % i for i in kv.items()).encode()))
    def set_time(self, at=None, offset=None, change_at=0, offset_after=0):
        """returns how many seconds the frame's clock was off"""
        if offset is None: offset = time.localtime().tm_gmtoff // 60
        return struct.unpack("<i", self.request(0x51, struct.pack("<IhIh", int(at or time.time()), offset, change_at, offset_after)))[0]
    def pins(self): return json.loads(self.request(0x7E, b"PICPAK-TEST" + struct.pack("<BI", 6, 0)))
    def reboot(self): self.request(0x60, b"\0")
    def test(self, what, arg=0): self.request(0x7E, b"PICPAK-TEST" + struct.pack("<BI", what, arg))

    def wait_idle(self, timeout=60):
        end = time.time() + timeout
        while time.time() < end:
            i = self.info()
            if not i["busy"] and not i["pending"]:
                return i
            time.sleep(0.25)
        raise TimeoutError("panel still busy")


def main():
    import ttycheck
    port = ttycheck.find()
    a = sys.argv[1:]
    if not port or not a:
        sys.exit("test unit not connected" if a else __doc__)
    p = Picpak(port, log=lambda t: sys.stderr.write(t))
    p.connect()
    c = a[0]
    if c == "info": print(json.dumps(p.info(), indent=1))
    elif c == "list": [print(x) for x in p.list()]
    elif c == "next": p.step(1)
    elif c == "prev": p.step(-1)
    elif c == "screen": p.info_screen()
    elif c == "clear": p.clear()
    elif c == "upload": print(p.upload(open(a[1], "rb").read(), a[2] if len(a) > 2 else ""))
    elif c == "show": p.show(int(a[1]))
    elif c == "delete": p.delete(int(a[1]))
    elif c == "read": open(a[2], "wb").write(p.read(int(a[1])))
    elif c == "set": print(p.settings(**dict(x.split("=", 1) for x in a[1:])))
    elif c == "reboot": p.reboot()
    else: sys.exit(__doc__)


if __name__ == "__main__":
    main()
