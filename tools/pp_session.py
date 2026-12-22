"""helper for bench scripts: connect to the test unit, wait for it if it sleeps"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import picpak, ttycheck

def connect(timeout=30, log=None):
    end = time.time() + timeout
    while time.time() < end:
        port = ttycheck.find()
        if port:
            try:
                p = picpak.Picpak(port, log=log)
                p.connect(5)
                return p
            except (OSError, TimeoutError):
                pass
        time.sleep(0.2)
    raise TimeoutError("test unit did not answer within %d s" % timeout)
