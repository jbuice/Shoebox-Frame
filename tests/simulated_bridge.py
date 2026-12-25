#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""tools/bridge.py with the simulated board in the place of the frame: the page in a real browser talks to the whole firmware, no hardware needed. No port is opened.

  PY=tests/simulated_bridge.py node web/test/browser/device.mjs photos        (tools/serialport.mjs starts $PY)

The board's time runs SPEED times as fast as the real one (default 1; then the frame's clock is wrong, of course). Its chip has no loader, so nothing can be installed. More than bridge.py can:
{"op": "world", "what": LETTER, "a": .., "b": ..} is a request to fw/test/board/serve.c, for example k = the button, c = the cable.
UPRIGHT=1,3: photos are on the frame already, made for one with its right side (1) or its left side (3) up. The first one is on its screen, as on a frame that somebody uses."""
import base64, json, os, sys, threading, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import simboard
SPEED = float(os.environ.get("SPEED", 1))
simboard.start("BENCH" not in os.environ)
if os.environ.get("UPRIGHT"):
    sys.path.insert(0, os.path.join(simboard.ROOT, "tools")); simboard.pretend(); import pp_session
    p = pp_session.connect(); [p.upload(os.urandom(30000), "for side " + n, orientation=int(n)) for n in os.environ["UPRIGHT"].split(",")]; p.show(p.list()[0]["id"]); p.wait_idle(120); p.close(); time.time, time.sleep = simboard._real
s = simboard.Serial(); s.timeout = 0; out = threading.Lock()
simboard.pause(40)                                       # it was plugged in a while ago: its welcome page is on the screen
simboard.count()
def say(**k):
    with out: sys.stdout.write(json.dumps(k) + "\n"); sys.stdout.flush()
def clock():
    """time passes for the board, and what the frame says is passed on"""
    last = time.monotonic()
    while True:
        time.sleep(0.004); t = time.monotonic(); us = int((t - last) * 1e6 * SPEED); last = t; number = s._number
        if not number: simboard.ask("s", us); continue
        end = simboard.now + us
        while s._number == number and simboard.now < end:
            ok, d = simboard.ask("r", end - simboard.now, number)
            if d: say(event="data", data=base64.b64encode(d).decode())
            if not ok:
                if s._number == number: s._number = 0; say(event="lost")
                break
threading.Thread(target=clock, daemon=True).start()
for line in sys.stdin:
    m = json.loads(line); r = {"id": m["id"]}
    try:
        if m["op"] == "present": r["ok"] = bool(simboard.ask("p")[0])
        elif m["op"] == "open": s.open()
        elif m["op"] == "write": s.write(base64.b64decode(m["data"]))
        elif m["op"] == "signals":
            if m.get("dtr") is not None: s.dtr = m["dtr"]
            if m.get("rts") is not None: s.rts = m["rts"]
        elif m["op"] == "close": s.close()
        elif m["op"] == "world": r["ok"] = simboard.ask(m["what"], m.get("a", 0), m.get("b", 0))[0]
        else: raise OSError("not possible with the simulated board: " + m["op"])
    except Exception as e: r["error"] = str(e)
    say(**r)
