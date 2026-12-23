#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Print the port of the PICPAK test unit, identified by its USB serial (= eFuse MAC).

Exits 1 if the allowed unit is not connected. Never opens the port. open_port() does, for all programs here."""
import fcntl, glob, os, sys, termios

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

def hold(fd):
    """While this port is open nobody else can use it. The programs of this project all come through here, and the lock is for them; everybody else is refused by
    the system (except root). Both end with the port, also when a program is killed."""
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        fcntl.ioctl(fd, termios.TIOCEXCL)
    except OSError as e:
        raise OSError("another program is using the test unit") from e

def open_port(port, timeout=0.05):
    """The only way in which the programs here open the port. -> serial.Serial, open. That it is the allowed unit, and ours alone, is checked on the open port
    itself; if not, it is closed at once and nothing has been sent."""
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
    port = find()
    if not port:
        sys.exit("PICPAK %s is not connected" % ALLOWED_MAC)
    print(port)
