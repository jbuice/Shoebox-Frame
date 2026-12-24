#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The one real frame that the programs here may open, and its port.

  ttycheck.py          print the port of the test frame, identified by its USB serial number (= its address, MAC). Exits 1 if it is not
                       connected, 2 if none is named. Never opens the port; open_port() does, for all programs here
  ttycheck.py copy     print where the owner's copy of its original software is

Which frame that is stands in the file test-frame.local in the project folder, in two lines:

  mac = XX:XX:XX:XX:XX:XX
  copy = backups/FOLDER/stock_backup_1.bin

That file is never in git: the address belongs to somebody's frame. Without it there is no test frame, and every program refuses to open a port.
Nothing else can name one, no option and no variable, and the open port itself is looked at before anything is sent."""
import fcntl, glob, os, re, sys, termios

LOCAL = os.path.join(os.path.dirname(os.path.dirname(os.path.realpath(__file__))), "test-frame.local")
NONE = "test-frame.local names no test frame (docs/DEVELOPER.md, \"The test frame\")"
MADE_UP = "02:00:00:00:00:01"       # the simulated frame. No real one can have this address: the 2 in the first byte says that no maker has given it

def named(what):
    """the value of the one line in test-frame.local that says it, or None"""
    try:
        with open(LOCAL, encoding="utf-8") as f: found = [m[1] for m in (re.match(what + r"\s*=\s*(\S.*?)\s*$", l) for l in f) if m]
    except (OSError, UnicodeError): return None
    return found[0] if len(found) == 1 else None

def allowed():
    """the address of the test frame, or None. Read anew each time: whatever a simulation has put into ALLOWED_MAC, a real port is compared with the file"""
    mac = named("mac") or ""
    return mac if re.fullmatch(r"([0-9A-F]{2}:){5}[0-9A-F]{2}", mac) and not int(mac[:2], 16) & 3 else None

ALLOWED_MAC = allowed()             # what a frame has to say about itself in INFO. In a simulation: MADE_UP

def only_simulated(what):
    """What wears a frame, breaks something on purpose, cuts writes off or repeats itself is for the simulated board. The test frame is somebody's present: docs/DEVELOPER.md, "The test frame\""""
    if ALLOWED_MAC != MADE_UP: sys.exit("REFUSED: %s is for the simulated board only, never for a real frame (docs/DEVELOPER.md, \"The test frame\")" % what)

def serial_number(device):
    """of the USB device behind this port, if it is one of the chip's own ports"""
    d = os.path.realpath(device + "/device/..")
    if open(d + "/idVendor").read().strip() != "303a": raise OSError("not a frame")
    return open(d + "/serial").read().strip().upper()

def find():
    mac = allowed()
    for p in sorted(glob.glob("/sys/class/tty/ttyACM*")) if mac else []:
        try:
            if serial_number(p) == mac: return "/dev/" + os.path.basename(p)
        except OSError: pass
    return None

def verify(fd):
    """The port that was really opened belongs to the test frame? The name could have moved on since find()."""
    mac, st = allowed(), os.fstat(fd)
    if not mac: raise OSError("REFUSED: " + NONE)
    try: here = serial_number("/sys/dev/char/%d:%d" % (os.major(st.st_rdev), os.minor(st.st_rdev)))
    except OSError as e: here = e
    if here != mac: raise OSError("REFUSED: the opened port is not the test frame %s" % mac)

def hold(fd):
    """While this port is open nobody else can use it. The programs of this project all come through here, and the lock is for them; everybody else is refused by
    the system (except root). Both end with the port, also when a program is killed."""
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        fcntl.ioctl(fd, termios.TIOCEXCL)
    except OSError as e:
        raise OSError("another program is using the test frame") from e

def open_port(port, timeout=0.05):
    """The only way in which the programs here open the port. -> serial.Serial, open. That it is the test frame, and ours alone, is checked on the open port
    itself; if not, it is closed at once and nothing has been sent. If no test frame is named, nothing is opened at all."""
    if not allowed(): raise OSError("REFUSED: " + NONE)
    import serial
    class Port(serial.Serial):
        def close(self):
            try: fcntl.ioctl(self.fileno(), termios.TIOCNXCL)      # a real port forgets it when it is closed, a pseudo terminal (tests/test_port.py) does not
            except (OSError, ValueError): pass                     # closed already, or the device has gone
            super().close()
    s = Port()
    s.port, s.baudrate, s.timeout = port, 115200, timeout
    # Leave both lines on, as the system opens the port. Switching DTR off first would leave RTS alone, which the chip's USB block takes as "reset".
    s.dtr = s.rts = True
    s.exclusive = True                                  # the library takes the lock before it changes anything on the port
    s.open()
    try:
        hold(s.fileno())
        verify(s.fileno())
    except BaseException:
        s.close()
        raise
    return s

if __name__ == "__main__":
    if sys.argv[1:] == ["copy"]: print(named("copy") or sys.exit(NONE))
    elif sys.argv[1:]: sys.exit(__doc__)
    elif not allowed(): print(NONE, file=sys.stderr); sys.exit(2)
    else: print(find() or sys.exit("the test frame is not connected"))
