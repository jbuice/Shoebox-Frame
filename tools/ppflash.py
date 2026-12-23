#!/usr/bin/env python3
"""Guarded esptool front end for the PICPAK test unit. All flash access from this machine goes through here.

  ppflash.py info                          read chip and flash ids
  ppflash.py read  ADDR SIZE FILE          read flash
  ppflash.py write ADDR FILE [ADDR FILE..] write regions (each verified by MD5 on the chip)
  ppflash.py restore-stock BACKUP.bin      write a 16 MiB stock backup back, 1 MiB region at a time
  ppflash.py bootlog [SECONDS]             reset the unit, print its boot log, then park it in the bootloader
  ppflash.py run                           reset the unit into its firmware
  ppflash.py install [DIR]                 first install of our firmware from fw/prebuilt (needs a stock backup on disk)
  ppflash.py update [DIR]                  update: new app into the unused slot, then switch; photos and settings stay

Rules enforced here:
  * the USB serial number AND the MAC read from the chip must equal the allowed unit, before every write;
  * there is no erase command, and nothing at or above 16 MiB can be written (the top half mirrors the bottom);
  * everything uses the ROM loader (--no-stub), because the stub corrupts large transfers on this flash.
"""
import os, re, subprocess, sys, tempfile, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import json
import ttycheck
import otadata

ESPTOOL = os.environ.get("ESPTOOL", os.path.expanduser("~/.local/share/espenv/bin/esptool"))
LIMIT = 0x1000000
SECTOR = 0x1000


def port():
    p = ttycheck.find()
    if not p:
        sys.exit("REFUSED: test unit %s is not on USB" % ttycheck.ALLOWED_MAC)
    return p


def esptool(args, after="no-reset", capture=False, before="default-reset"):
    cmd = [ESPTOOL, "--chip", "esp32c3", "-p", port(), "-b", "921600", "--no-stub", "--before", before, "--after", after] + args
    if capture:
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stdout + r.stderr)
        return r.stdout
    r = subprocess.run(cmd)
    if r.returncode:
        sys.exit(r.returncode)


def check_mac():
    out = esptool(["read-mac"], capture=True)
    macs = {m.upper() for m in re.findall(r"MAC:\s+([0-9a-fA-F:]{17})", out)}
    if macs != {ttycheck.ALLOWED_MAC}:
        sys.exit("REFUSED: chip MAC %s is not the allowed unit %s" % (macs, ttycheck.ALLOWED_MAC))
    print("MAC checked:", ttycheck.ALLOWED_MAC)


def write(pairs):
    for addr, path in pairs:
        size = os.path.getsize(path)
        if addr % SECTOR or size == 0 or addr + size > LIMIT:
            sys.exit("REFUSED: %s (%d bytes at 0x%x) is unaligned, empty or beyond 16 MiB" % (path, size, addr))
    check_mac()
    args = ["write-flash", "--flash-mode", "keep", "--flash-freq", "keep", "--flash-size", "keep"]
    for addr, path in pairs:
        args += ["0x%x" % addr, path]
    esptool(args)


def restore(path):
    data = open(path, "rb").read()
    if bytes.fromhex(ttycheck.ALLOWED_MAC.replace(":", "")) not in data[0x9000:0x49000]:
        sys.exit("REFUSED: %s is a backup of another frame" % path)      # stock keeps the frame's own address there
    if len(data) != LIMIT or data[0] != 0xE9 or data[0x8000:0x8002] != b"\xaa\x50":
        sys.exit("REFUSED: %s is not a 16 MiB PICPAK flash backup" % path)
    # Bootloader region last, so that an interrupted restore stays in the ROM download mode or is simply rerun.
    order = list(range(1, 16)) + [0]
    with tempfile.TemporaryDirectory() as d:
        for i in order:
            f = os.path.join(d, "r%02d.bin" % i)
            open(f, "wb").write(data[i << 20:(i + 1) << 20])
        t = time.time()
        for i in order:
            print("== region 0x%06x" % (i << 20), flush=True)
            write([(i << 20, os.path.join(d, "r%02d.bin" % i))])
        print("RESTORE DONE in %.0f s" % (time.time() - t))


def package(d):
    d = d or os.path.join(os.path.dirname(os.path.abspath(__file__)), "../fw/prebuilt")
    m = json.load(open(os.path.join(d, "manifest.json")))
    import hashlib
    for k in ("bootloader", "partition_table", "app"):
        m[k]["path"] = os.path.join(d, m[k]["file"])
        if hashlib.sha256(open(m[k]["path"], "rb").read()).hexdigest() != m[k]["sha256"]:
            sys.exit("REFUSED: %s does not match the manifest" % m[k]["file"])
    return m


def read_region(addr, size):
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, "r.bin")
        esptool(["read-flash", hex(addr), hex(size), f], capture=True)
        return open(f, "rb").read()


def install(m):
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../backups", ttycheck.ALLOWED_MAC.replace(":", ""))
    if not os.path.exists(os.path.join(root, "stock_backup_1.bin")):
        sys.exit("REFUSED: no stock backup of this unit in %s" % root)
    with tempfile.TemporaryDirectory() as d:
        ota, cfg = os.path.join(d, "ota"), os.path.join(d, "cfg")
        open(ota, "wb").write(otadata.sector(1, "valid") + b"\xff" * 0x1000)
        open(cfg, "wb").write(b"\xff" * m["settings"]["size"])
        # Boot files last: until then the old firmware still starts.
        write([(m["app"]["slots"][0], m["app"]["path"]), (m["app"]["slots"][1], m["app"]["path"]),
               (m["settings"]["offset"], cfg)])
        write([(m["otadata"]["offset"], ota), (m["partition_table"]["offset"], m["partition_table"]["path"]),
               (m["bootloader"]["offset"], m["bootloader"]["path"])])


def update(m):
    check_mac()
    pt = open(m["partition_table"]["path"], "rb").read()
    if read_region(m["partition_table"]["offset"], len(pt)) != pt:
        sys.exit("REFUSED: our firmware is not on this unit (other partition table); use install")
    sec, seq = otadata.parse(read_region(m["otadata"]["offset"], 0x2000)) or (1, 1)
    slot = seq % 2                      # record n selects slot (n - 1) % 2, so the next one is n % 2
    print("active record %d, writing slot %d" % (seq, slot))
    write([(m["app"]["slots"][slot], m["app"]["path"])])
    boot = open(m["bootloader"]["path"], "rb").read()
    if read_region(m["bootloader"]["offset"], len(boot)) != boot:
        write([(m["bootloader"]["offset"], m["bootloader"]["path"])])
    with tempfile.TemporaryDirectory() as d:
        f = os.path.join(d, "ota")
        open(f, "wb").write(otadata.sector(seq + 1, "new"))
        write([(m["otadata"]["offset"] + (1 - sec) * 0x1000, f)])


def reset_run(p):
    import serial
    s = serial.Serial(p, 115200, timeout=0.05)
    s.dtr = False
    s.rts = True
    time.sleep(0.1)
    s.rts = False
    return s


def bootlog(seconds):
    s = reset_run(port())
    t, buf = time.time(), b""
    while time.time() - t < seconds:
        try:
            buf += s.read(4096)
        except Exception as e:  # port vanished (re-enumeration)
            buf += b"\n[port: %s]\n" % type(e).__name__.encode()
            break
    try:
        s.close()
    except Exception:
        pass
    print(buf.decode("utf8", "replace"))


def run_firmware():
    """leave the ROM loader; also clears the chip's "always start the loader" flag, which survives a reset.
    Exactly one reset: the bootloader takes a second one, before a new program has confirmed itself, for a failed update."""
    try:
        esptool(["write-mem", "0x600080F4", "0x0", "0x1"], capture=True, before="no-reset")
    except SystemExit:
        print("the chip has already left the loader")
        return
    reset_run(port()).close()


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    if a[0] == "info":
        check_mac(); esptool(["flash-id"])
    elif a[0] == "read" and len(a) == 4:
        check_mac(); esptool(["read-flash", a[1], a[2], a[3]])
    elif a[0] == "write" and len(a) >= 3 and len(a) % 2:
        write([(int(a[i], 0), a[i + 1]) for i in range(1, len(a), 2)])
    elif a[0] == "restore-stock" and len(a) == 2:
        restore(a[1])
    elif a[0] == "bootlog":
        bootlog(float(a[1]) if len(a) > 1 else 3)
        esptool(["read-mac"])  # parks it in the bootloader
    elif a[0] in ("install", "update"):
        (install if a[0] == "install" else update)(package(a[1] if len(a) > 1 else None))
        run_firmware()
    elif a[0] == "run":
        run_firmware()
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
