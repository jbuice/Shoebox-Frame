#!/usr/bin/env python3
"""Print the port of the PICPAK test unit, identified by its USB serial (= eFuse MAC).

Exits 1 if the allowed unit is not connected. Never opens the port."""
import glob, os, sys

ALLOWED_MAC = "AA:BB:CC:DD:EE:FF"

def find(mac=ALLOWED_MAC):
    for p in sorted(glob.glob("/sys/class/tty/ttyACM*")):
        d = os.path.realpath(p + "/device/..")
        try:
            if (open(d + "/idVendor").read().strip() == "303a"
                    and open(d + "/serial").read().strip().upper() == mac):
                return "/dev/" + os.path.basename(p)
        except OSError:
            pass
    return None

def verify(fd, mac=ALLOWED_MAC):
    """The port that was really opened belongs to the allowed unit? The name could have moved on since find()."""
    d = os.path.realpath("/sys/dev/char/%d:%d/device/.." % (os.major(os.fstat(fd).st_rdev), os.minor(os.fstat(fd).st_rdev)))
    if open(d + "/idVendor").read().strip() != "303a" or open(d + "/serial").read().strip().upper() != mac:
        raise OSError("REFUSED: the opened port is not the allowed unit " + mac)

if __name__ == "__main__":
    port = find()
    if not port:
        sys.exit("PICPAK %s is not connected" % ALLOWED_MAC)
    print(port)
