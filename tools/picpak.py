#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""PICPAK family frame: USB protocol client (docs/PROTOCOL.md). Also a small command line tool.

  picpak.py info | list | next | prev | screen | clear
  picpak.py upload FRAME.bin [TITLE]     30,000-byte packed frame
  picpak.py show ID | delete ID | read ID OUT.bin | set KEY=VALUE.. | reboot
"""
import json, random, struct, sys, os, time, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

STATUS = {0: "ok", 1: "bad request", 2: "unknown command", 3: "not found", 4: "full", 5: "data check failed", 6: "flash error",
          7: "wrong state", 8: "safe mode", 9: "protocol version", 10: "photo memory"}
FRAME = 30000


class FrameError(Exception):
    def __init__(self, status, text):
        super().__init__("%s: %s" % (STATUS.get(status, status), text))
        self.status = status


def local_zone(now):
    """(minutes east of UTC now, [(UTC seconds, minutes from then on), ...]): the clock changes of the next four years, at most eight"""
    off = lambda s: time.localtime(s).tm_gmtoff // 60
    changes, last = [], off(now)
    for d in range(1, 4 * 366 + 1):
        hi = now + d * 86400; lo, new = hi - 86400, off(hi)
        if new == last: continue
        while hi - lo > 1:
            m = (lo + hi) // 2
            if off(m) == last: lo = m
            else: hi = m
        changes.append((hi, new)); last = new
        if len(changes) == 8: break
    return off(now), changes


def build(typ, seq, payload=b""):
    body = struct.pack("<BBHH", 1, typ, seq, len(payload)) + payload
    return b"\xa5\x5a" + body + struct.pack("<I", zlib.crc32(body))


class Picpak:
    def __init__(self, port, log=None):
        import ttycheck
        self.s = ttycheck.open_port(port)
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
                i = self.info(timeout=0.5)
                import ttycheck
                if i["mac"] != ttycheck.ALLOWED_MAC:
                    raise OSError("REFUSED: frame %s is not the test frame" % i["mac"])
                return i
            except TimeoutError:
                if time.time() > end:
                    raise

    def info(self, timeout=3):
        return json.loads(self.request(0x01, timeout=timeout))

    def upload(self, frame, title="", taken=0, orientation=0, flags=0, chunk=4096, tx=0, added=0):
        assert len(frame) == FRAME
        t = title.encode()[:200]
        crc = zlib.crc32(frame)
        tx, added = tx or random.randrange(1, 65536), added or int(time.time())
        self.request(0x10, struct.pack("<IIIIBBB", FRAME, crc, taken, added, orientation, flags, len(t)) + t + struct.pack("<H", tx))
        for o in range(0, FRAME, chunk):
            self.request(0x11, struct.pack("<I", o) + frame[o:o + chunk])
        pid, back = struct.unpack("<II", self.request(0x12, struct.pack("<HII", tx, crc, added), timeout=10))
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
    def set_time(self, at=None, offset=None, change_at=0, offset_after=0, more=(), zone=None):
        """returns how many seconds the frame's clock was off. Without a time zone: this computer's, with its clock changes of the next
        four years, as the page does. zone: as INFO gives it, [minutes, UTC seconds, minutes, ...]. more: further clock changes"""
        if zone is not None: offset, changes = zone[0], list(zip(zone[1::2], zone[2::2]))
        elif offset is None: offset, changes = local_zone(int(at or time.time()))
        else: changes = [(change_at, offset_after)] + list(more)
        p = struct.pack("<Ih", int(at or time.time()), offset) + b"".join(struct.pack("<Ih", *c) for c in changes or [(0, offset)])
        return struct.unpack("<i", self.request(0x51, p))[0]
    def reset_settings(self): return json.loads(self.request(0x52, b"RESET-SETTINGS", timeout=5))
    def reboot(self): self.request(0x60, b"\0")
    def hold(self, seconds, patience=100):
        """LOADER: the frame finishes what it is doing, and then begins nothing new for so many seconds; 0 = let go. It asks again until the frame is idle"""
        end = time.time() + patience
        while True:
            try: self.request(0x61, bytes([seconds]), timeout=12); return
            except FrameError as e:
                if e.status != 7 or time.time() > end: raise
            time.sleep(0.5)
    def test(self, what, *args, timeout=3):
        """bench builds only (fw/main/bench.c)"""
        r = self.request(0x7E, b"PICPAK-TEST" + struct.pack("<B", what) + b"".join(struct.pack("<I", a & 0xFFFFFFFF) for a in args or (0,)), timeout)
        return json.loads(r) if r else None

    def wait_idle(self, timeout=60):
        """nothing is being drawn or about to be. A photo that cannot be read may still be waiting (blocked): the frame tries again only after minutes"""
        end, since = time.time() + timeout, 0
        while time.time() < end:
            i, t = self.info(), time.time()
            if not i["busy"] and not i["pending"]: return i
            if i["busy"] or i["pending"] != i.get("blocked"): since = 0
            elif not since: since = t
            elif t - since > 2: return i
            time.sleep(0.25)
        raise TimeoutError("panel still busy")


def main():
    import ttycheck
    port = ttycheck.find()
    a = sys.argv[1:]
    if not port or not a:
        sys.exit(__doc__ if not a else "the test frame is not connected" if ttycheck.allowed() else ttycheck.NONE)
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
    elif c == "read":
        with os.fdopen(os.open(a[2], os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "wb") as f: f.write(p.read(int(a[1])))      # a private picture; never over another file
    elif c == "set": print(p.settings(**dict(x.split("=", 1) for x in a[1:])))
    elif c == "reboot": p.reboot()
    else: sys.exit(__doc__)


if __name__ == "__main__":
    main()
