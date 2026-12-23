#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Serial port of the test unit for ppflash.mjs and the browser tests: JSON lines on stdin and stdout. Only the unit with the
allowed MAC is ever opened, and that is checked on the open port itself."""
import base64, json, os, sys, threading, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import serial, ttycheck
out = threading.Lock(); port = None; hold = False
def say(**k):
    with out: sys.stdout.write(json.dumps(k) + "\n"); sys.stdout.flush()
def reader(s):
    while port is s:
        try: d = s.read(max(1, s.in_waiting))
        except Exception:
            if port is s: say(event="lost")
            return
        if d: say(event="data", data=base64.b64encode(d).decode())
for line in sys.stdin:
    m = json.loads(line); r = {"id": m["id"]}
    try:
        if m["op"] == "present": r["ok"] = bool(ttycheck.find())
        elif m["op"] == "open":
            path = ttycheck.find()
            if not path: raise OSError("Failed to open serial port: test unit not connected")
            s = serial.Serial(); s.port, s.baudrate, s.timeout = path, 115200, 0.02; s.dtr = s.rts = True; s.open()
            try: ttycheck.verify(s.fileno())
            except Exception: s.close(); raise
            port = s; threading.Thread(target=reader, args=(s,), daemon=True).start()
        elif m["op"] == "write": port.write(base64.b64decode(m["data"]))
        elif m["op"] == "hold": hold = m["on"]          # test only: ignore the reset lines, so that the factory software never starts and sleeps
        elif m["op"] == "signals" and not hold:
            if m.get("dtr") is not None: port.dtr = m["dtr"]
            if m.get("rts") is not None: port.rts = m["rts"]
        elif m["op"] == "cut":                          # test only: a hard reset right now, whatever the chip is doing
            port.dtr = False; port.rts = True; time.sleep(0.1); port.rts = False
        elif m["op"] == "close":
            s, port = port, None
            if s: time.sleep(0.03); s.close()
    except Exception as e: r["error"] = str(e)
    say(**r)
