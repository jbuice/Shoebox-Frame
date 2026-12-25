#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Serial port of the test frame for ppflash.mjs and the browser tests: JSON lines on stdin and stdout. Only the frame that test-frame.local
names is ever opened, and only while no other program has it: ttycheck.open_port()."""
import base64, json, os, sys, threading, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ttycheck
out = threading.Lock(); port = None; hold = False; ears = None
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
            if not path: raise OSError("Failed to open serial port: " + ("the test frame is not connected" if ttycheck.allowed() else ttycheck.NONE))
            if port: s, port = port, None; s.close()        # the device went away and nobody has closed it
            port = s = ttycheck.open_port(path, 0.02); ears = threading.Thread(target=reader, args=(s,), daemon=True); ears.start()
            r["mac"] = ttycheck.allowed()               # whose port that is: open_port has compared it. Whoever talks to the chip compares this with what the chip says
        elif m["op"] == "write": port.write(base64.b64decode(m["data"]))
        elif m["op"] == "hold": hold = m["on"]          # test only: ignore the reset lines, so that the factory software never starts and sleeps
        elif m["op"] == "signals" and not hold:
            if m.get("dtr") is not None: port.dtr = m["dtr"]
            if m.get("rts") is not None: port.rts = m["rts"]
        elif m["op"] == "cut":                          # test only: a hard reset right now, whatever the chip is doing
            port.dtr = False; port.rts = True; time.sleep(0.1); port.rts = False
        elif m["op"] == "close":
            s, port = port, None
            if s: ears.join(2); s.close()                   # as long as the thread is in a read, the system keeps the port and its lock
    except Exception as e: r["error"] = str(e)
    say(**r)
