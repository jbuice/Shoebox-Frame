# SPDX-License-Identifier: MIT
"""check_no_radio.py must fail closed: missing, empty, damaged and foreign files, one match, very many matches."""
import os, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); TOOL = os.path.join(HERE, "../check_no_radio.py")
line = lambda lib, addr=0x42000000, size=0x2000: " .text.x        0x%016x %10s esp-idf/x/lib%s.a(file.c.obj)\n" % (addr, hex(size), lib)
HEAD = "Archive member included\n\nLinker script and memory map\n\n.flash.text     0x0000000042000000    0x30000\n"
CREF = "\nCross Reference Table\n\nSymbol          File\napp_main        esp-idf/main/libmain.a(main.c.obj)\n                esp-idf/x/libfreertos.a(app_startup.c.obj)\n" \
    + "".join("f%d      esp-idf/x/libx.a(file.c.obj)\n" % i for i in range(600))
GOOD = HEAD + line("main") + "".join(line("part%d" % i) for i in range(30)) + "OUTPUT(picpak_family.elf elf32-littleriscv)\n" + CREF
NM = "42000000 T app_main\n" + "".join("42000000 t f%d\n" % i for i in range(600))
with tempfile.TemporaryDirectory() as d:
    def run(m, n=NM):
        p = []
        for name, text in (("m", m), ("n", n)):
            p.append(os.path.join(d, name))
            if text is None:
                if os.path.exists(p[-1]): os.remove(p[-1])
            else: open(p[-1], "w").write(text)
        return subprocess.run([sys.executable, "-I", TOOL] + p, capture_output=True, text=True)
    def bad(what, m, n=NM):
        r = run(m, n); assert r.returncode and "FAILED" in r.stderr, (what, r)
    r = run(GOOD); assert r.returncode == 0, r.stderr
    bad("missing map", None); bad("empty map", ""); bad("map cut off", GOOD[:len(GOOD) - 9000]); bad("no reference table", GOOD.replace(CREF, "")); bad("map cut off before the table", GOOD[:GOOD.index("OUTPUT(")]); bad("some other text", "hello\n" * 1000)
    bad("missing symbols", GOOD, None); bad("empty symbols", GOOD, "")
    wifi = line("net80211")
    bad("one library", GOOD.replace("OUTPUT(", wifi + "OUTPUT("))
    bad("very many", GOOD.replace("OUTPUT(", wifi * 100000 + "OUTPUT("))
    assert run(GOOD.replace("OUTPUT(", line("net80211", 0) + line("lwip", 0x42000000, 0) + "OUTPUT(")).returncode == 0   # discarded by the linker
    bad("one function", GOOD, NM + "42000000 T esp_wifi_init\n")
    rom = NM + "400018b0 A coex_bt_release\n"                       # the chip's ROM contains it: fine, as long as nobody uses it
    r = run(GOOD, rom); assert r.returncode == 0, r.stderr
    bad("use of a ROM function", GOOD + "coex_bt_release     esp-idf/main/libmain.a(main.c.obj)\n", rom)
    assert run(GOOD + "phy_module_enable     esp-idf/esp_hw_support/libesp_hw_support.a(periph_ctrl.c.obj)\n").returncode == 0
    bad("clock switch used by somebody else", GOOD + "phy_module_enable     esp-idf/main/libmain.a(main.c.obj)\n")
print("radio check ok")
