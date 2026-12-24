# SPDX-License-Identifier: MIT
"""Does the RTC watchdog of the ESP32-C3 go on while the chip sleeps, and does it restart a chip in deep sleep? docs/DESIGN.md, section 8, depends on it.

  sleep_watchdog.py LETTER PROGRAM.bin PROJECT     LETTER: sleep_watchdog/main/probe.c. PROGRAM.bin: what "idf.py build" makes of sleep_watchdog/. PROJECT: a checkout with tools/

Loads the probe into the RAM of the test frame, which must have our software on it, and measures when the sleeping chip comes back. Writes nothing to the flash.
Log: docs/evidence/measured/watchdog-in-sleep.txt"""
import struct, sys, time
letter, program, project = sys.argv[1:]
sys.path.insert(0, project + "/tools")
import ttycheck, pp_session
from esptool.bin_image import LoadFirmwareImage
from esptool.targets import ESP32C3ROM

def loader():
    port = ttycheck.find() or sys.exit("no test frame")
    s = ttycheck.open_port(port); s.write_timeout = 5                       # looks at the address of the opened port
    esp = ESP32C3ROM(s)
    esp.connect("usb_reset")
    mac = ":".join("%02X" % b for b in esp.read_mac())
    if mac != ttycheck.ALLOWED_MAC: sys.exit("REFUSED: another frame")
    return s, esp
def ticks(esp):                                        # the slow clock's counter
    esp.write_reg(0x6000800C, 1 << 31); return esp.read_reg(0x60008010) | (esp.read_reg(0x60008014) & 0xFFFF) << 32
def mark(esp): return [esp.read_reg(0x50001800 + 4 * i) for i in range(6)]

image = LoadFirmwareImage("esp32c3", program)
for g in image.segments:                               # RAM and nothing else
    if not any(lo <= g.addr and g.addr + len(g.data) <= hi for lo, hi in ((0x3FC80000, 0x3FCE0000), (0x4037C000, 0x403E0000), (0x50000000, 0x50001800))): sys.exit("a segment is not in RAM: %#x" % g.addr)
p = pp_session.connect(30); i = p.info(); p.close()
print("before: version %s, reset %s, crashes %s, photos %s, screen %s" % tuple(i.get(k) for k in ("fw", "reset", "crashes", "photos", "shown")))
s, esp = loader()
for seg in image.segments:
    data = seg.data; n = (len(data) + esp.ESP_RAM_BLOCK - 1) // esp.ESP_RAM_BLOCK
    esp.mem_begin(len(data), n, esp.ESP_RAM_BLOCK, seg.addr)
    for k in range(n): esp.mem_block(data[k * esp.ESP_RAM_BLOCK:(k + 1) * esp.ESP_RAM_BLOCK], k)
esp.mem_finish(image.entrypoint)
s.timeout = 0.05
text, end = b"", time.time() + 10
while b"ready" not in text and time.time() < end: text += s.read(400)
if b"ready" not in text: sys.exit("the probe does not run: %r" % text[-300:])
s.write(letter.encode()); text = b""; t0 = None; end = time.time() + 5
while time.time() < end:
    try: text += s.read(400)
    except Exception: break
    if b"ticks" in text and t0 is None: t0 = time.time()
    if t0 and time.time() - t0 > 0.6: break
print("probe says:", [l for l in text.decode("ascii", "replace").splitlines() if "mode" in l])
try: s.close()
except Exception: pass
gone, back = None, None
while time.time() < t0 + 50:
    here = ttycheck.find()
    if gone is None and not here: gone = time.time()
    if gone and here: back = time.time(); break
    time.sleep(0.005)
print("the port went away %.2f s after the letter, and was back %s" % ((gone or 0) - t0, "%.2f s after it" % (back - t0) if back else "NOT within 50 s"))
time.sleep(4)
try:
    p = pp_session.connect(8); i = p.info(); p.close()
    print("after: version %s, reset %s, crashes %s, photos %s, screen %s, up for %s s" % tuple(i.get(k) for k in ("fw", "reset", "crashes", "photos", "shown", "uptime_s")))
except TimeoutError: print("after: our software does not answer: the probe is still running")
time.sleep(1)
s, esp = loader()
m, t = mark(esp), ticks(esp)
print("mark %s, letter %s, count %d; slow clock then %d, now %d: %s" % ("kept" if m[0] == 0x4B52414D else "GONE", chr(m[4] & 127) if m[0] == 0x4B52414D else "?", m[5], m[1] | m[2] << 32, t,
      "it went on" if t > (m[1] | m[2] << 32) else "it began anew"))
esp.hard_reset(); s.close()
time.sleep(3)
p = pp_session.connect(30); i = p.info(); p.close()
print("end: version %s, reset %s, crashes %s, photos %s, settings_ok %s" % tuple(i.get(k) for k in ("fw", "reset", "crashes", "photos", "settings_ok")))
