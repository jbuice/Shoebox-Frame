# SPDX-License-Identifier: MIT
"""helper for bench scripts: connect to the test frame, wait for it if it sleeps or if another program is still using it"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import picpak, ttycheck

def connect(timeout=30, log=None):
    if not ttycheck.allowed(): raise TimeoutError(ttycheck.NONE)
    end, why = time.time() + timeout, "not connected"
    while time.time() < end:
        port, p = ttycheck.find(), None
        if port:
            try:
                p = picpak.Picpak(port, log=log)
                p.connect(5)
                return p
            except (OSError, TimeoutError) as e:
                why = e
                if p: p.close()
        time.sleep(0.2)
    raise TimeoutError("the test frame did not answer within %d s: %s" % (timeout, why))
