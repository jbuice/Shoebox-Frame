# SPDX-License-Identifier: MIT
"""check_no_radio.py must fail closed: missing, empty, foreign and damaged files, files cut off anywhere, files that do not belong
together, a library nobody has reviewed, one match, very many matches."""
import hashlib, os, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); TOOL = os.path.join(HERE, "../check_no_radio.py")
BASE, SIZE, PARTS = 0x42000020, 0x2000, 30
line = lambda lib, addr=BASE, size=SIZE: " .text.x        0x%016x %10s esp-idf/x/lib%s.a(file.c.obj)\n" % (addr, hex(size), lib)
NAMES = ["app_main"] + ["f%d" % i for i in range(600)]
LIBS = "# reviewed\nlibmain.a   # ours\n" + "".join("libpart%d.a\n" % i for i in range(PARTS))

def elf(names=NAMES, size=SIZE * (PARTS + 1)):
    """names: (name, section number) or name"""
    strings, symbols = b"\0", bytes(16)
    for n in names:
        n, where = n if isinstance(n, tuple) else (n, 1)
        symbols += struct.pack("<IIIBBH", len(strings), BASE, 4, 0x12, 0, where); strings += n.encode() + b"\0"
    heads = b"\0.flash.text\0.symtab\0.strtab\0.shstrtab\0"; body, table = b"", [struct.pack("<10I", *[0] * 10)]
    for name, typ, flags, addr, data, link, entry in ((".flash.text", 8, 6, BASE, size, 0, 0), (".symtab", 2, 0, 0, symbols, 3, 16), (".strtab", 3, 0, 0, strings, 0, 0), (".shstrtab", 3, 0, 0, heads, 0, 0)):
        n = data if isinstance(data, int) else len(data)
        table.append(struct.pack("<10I", heads.index(name.encode() + b"\0"), typ, flags, addr, 52 + len(body), n, link, 0, 4, entry)); body += b"" if isinstance(data, int) else data
    return b"\x7fELF\x01\x01\x01" + bytes(9) + struct.pack("<HHIIIIIHHHHHH", 2, 243, 1, BASE, 0, 52 + len(body), 0, 52, 32, 0, 40, 5, 4) + body + b"".join(table)

def image(program): return b"\xe9" + bytes(0xAF) + hashlib.sha256(program).digest() + bytes(100)
HEAD = "Archive member included\n\nLinker script and memory map\n\n.flash.text     0x%016x    0x%x\n" % (BASE, SIZE * (PARTS + 1))
CREF = "\nCross Reference Table\n\nSymbol          File\napp_main        esp-idf/main/libmain.a(main.c.obj)\n                esp-idf/x/libfreertos.a(app_startup.c.obj)\n" \
    + "".join("f%d      esp-idf/x/libx.a(file.c.obj)\n" % i for i in range(600))
END = "OUTPUT(picpak_family.elf elf32-littleriscv)\n"
GOOD = HEAD + line("main") + "".join(line("part%d" % i) for i in range(PARTS)) + END + CREF
ELF = elf()

if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as d:
        def run(m=GOOD, e=ELF, b=None, libs=LIBS):
            p = []
            for name, data in (("m", m), ("e", e), ("b", image(e or b"") if b is None else b), ("l", libs)):
                p.append(os.path.join(d, name))
                if data is None:
                    if os.path.exists(p[-1]): os.remove(p[-1])
                else: open(p[-1], "wb").write(data.encode() if isinstance(data, str) else data)
            return subprocess.run([sys.executable, "-I", TOOL] + p, capture_output=True, text=True)
        def ok(what, *a, **k): r = run(*a, **k); assert r.returncode == 0, (what, r)
        def bad(what, why, *a, **k): r = run(*a, **k); assert r.returncode and "RADIO CHECK FAILED" in r.stderr and why in r.stderr and "Traceback" not in r.stderr, (what, r)
        ok("good")
        # files that are missing, empty, foreign or cut off, also very late
        bad("missing map", "", None); bad("empty map", "cut off", ""); bad("some other text", "map file", "hello\n" * 1000)
        bad("no reference table", "cross reference", GOOD.replace(CREF, "")); bad("map cut off before the table", "map file", GOOD[:GOOD.index(END)])
        for cut in (9000, 2000, 60, 40, 1): bad("map cut off %d bytes before its end" % cut, "cut off", GOOD[:-cut]); bad("whole lines lost", "cut off" if cut == 1 else "not complete", GOOD[:-cut] + "\n" * (cut > 1))
        bad("one library line lost", "what fills", GOOD.replace(line("part7"), ""))
        bad("missing program", "", e=None, b=b""); bad("empty program", "RISC-V", e=b""); bad("other program", "RISC-V", e=b"\x7fELF\x02" + ELF[5:])
        for cut in (1, 40, 200, 1000, len(ELF) // 10, len(ELF) // 2): bad("program cut off %d bytes before its end" % cut, "cut off", e=ELF[:-cut])
        bad("no symbols", "not our firmware", e=elf([])); bad("a tenth of the symbols lost", "not our firmware", e=elf(NAMES[:400]))
        # files that do not belong together
        bad("program for the frame from another build", "not made from", b=image(ELF + b"x")); bad("cut off", "not made from", b=image(ELF)[:100])
        bad("map of another build", "not the same", e=elf(size=SIZE * PARTS)); bad("a name the map does not know", "not complete", e=elf(NAMES + ["new_function"]))
        # radio and network code
        wifi = line("net80211")
        bad("one library", "radio or network libraries", GOOD.replace(END, wifi + END)); bad("very many", "radio or network libraries", GOOD.replace(END, wifi * 100000 + END))
        ok("discarded by the linker", GOOD.replace(END, line("net80211", 0) + line("lwip", BASE, 0) + END))
        bad("a library nobody has reviewed", "New: libharmless.a", GOOD.replace(END, line("harmless") + END)); bad("a reviewed one is gone", "Missing: libother.a", libs=LIBS + "libother.a\n"); bad("empty list", "New:", libs="")
        bad("one function", "functions linked", GOOD + "esp_wifi_init  esp-idf/main/libmain.a(main.c.obj)\n", elf(NAMES + ["esp_wifi_init"]))
        rom = elf(NAMES + [("coex_bt_release", 0xFFF1)])                     # the chip's ROM contains it: fine, as long as nobody uses it
        ok("only in the ROM", e=rom); bad("use of a ROM function", "uses of radio", GOOD + "coex_bt_release     esp-idf/main/libmain.a(main.c.obj)\n", rom)
        ok("clock switch", GOOD + "phy_module_enable     esp-idf/esp_hw_support/libesp_hw_support.a(periph_ctrl.c.obj)\n")
        bad("clock switch used by somebody else", "uses of radio", GOOD + "phy_module_enable     esp-idf/main/libmain.a(main.c.obj)\n")
    print("radio check ok")
