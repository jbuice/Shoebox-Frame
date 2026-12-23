# SPDX-License-Identifier: MIT
"""check_no_radio.py must fail closed: missing, empty, foreign and damaged files, files cut off anywhere, files that do not belong
together, a library nobody has reviewed, one match, very many matches.
CHECK=FILE: another version of the check, ONLY=TEXT: only the cases with this in their name (tests/on_old_code.sh)"""
import hashlib, os, random, struct, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); TOOL = os.environ.get("CHECK", os.path.join(HERE, "../check_no_radio.py"))
ONLY = os.environ.get("ONLY", ""); cases = []
BASE, SIZE, PARTS = 0x42000020, 0x2000, 30
line = lambda lib, addr=BASE, size=SIZE: " .text.x        0x%016x %10s esp-idf/x/lib%s.a(file.c.obj)\n" % (addr, hex(size), lib)
NAMES = ["app_main"] + ["f%d" % i for i in range(600)]
LIBS = "# reviewed\nlibmain.a   # ours\n" + "".join("libpart%d.a\n" % i for i in range(PARTS))

CODE = bytes(0xB0) + random.Random(1).randbytes(SIZE * (PARTS + 1) - 0xB0)      # the program begins with its description: room for a checksum at 0x90

def elf(names=NAMES, code=CODE):
    """names: (name, section number) or name"""
    strings, symbols = b"\0", bytes(16)
    for n in names:
        n, where = n if isinstance(n, tuple) else (n, 1)
        symbols += struct.pack("<IIIBBH", len(strings), BASE, 4, 0x12, 0, where); strings += n.encode() + b"\0"
    heads = b"\0.flash.text\0.symtab\0.strtab\0.shstrtab\0"; body, table = b"", [struct.pack("<10I", *[0] * 10)]
    for name, typ, flags, addr, data, link, entry in ((".flash.text", 1, 6, BASE, code, 0, 0), (".symtab", 2, 0, 0, symbols, 3, 16), (".strtab", 3, 0, 0, strings, 0, 0), (".shstrtab", 3, 0, 0, heads, 0, 0)):
        table.append(struct.pack("<10I", heads.index(name.encode() + b"\0"), typ, flags, addr, 52 + len(body), len(data), link, 0, 4, entry)); body += data
    return b"\x7fELF\x01\x01\x01" + bytes(9) + struct.pack("<HHIIIIIHHHHHH", 2, 243, 1, BASE, 0, 52 + len(body), 0, 52, 32, 0, 40, 5, 4) + body + b"".join(table)

def image(program, code=CODE, more=(), change=None):
    """a program for the frame with correct checksums; more: other parts, change(code): what differs from the ELF file"""
    code = code[:0x90] + hashlib.sha256(program).digest() + code[0xB0:]; parts = [(BASE, change(code) if change else code), *more]
    b = b"\xe9" + bytes([len(parts)]) + bytes(10) + b"\5" + bytes(10) + b"\1"; x = 0xEF
    for at, data in parts:
        b += struct.pack("<II", at, len(data)) + data
        for v in data: x ^= v
    b += bytes(15 - len(b) % 16) + bytes([x]); return b + hashlib.sha256(b).digest()
HEAD = "Archive member included\n\nLinker script and memory map\n\n.flash.text     0x%016x    0x%x\n" % (BASE, SIZE * (PARTS + 1))
CREF = "\nCross Reference Table\n\nSymbol          File\napp_main        esp-idf/main/libmain.a(main.c.obj)\n                esp-idf/x/libfreertos.a(app_startup.c.obj)\n" \
    + "".join("f%d      esp-idf/x/libx.a(file.c.obj)\n" % i for i in range(600)) + "%szzzz_end_of_the_map      esp-idf/main/libmain.a(main.c.obj)\n"
END = "OUTPUT(picpak_family.elf elf32-littleriscv)\n"
MAP = HEAD + line("main") + "".join(line("part%d" % i) for i in range(PARTS)) + END + CREF
GOOD = MAP % ""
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
        def ok(what, *a, **k):
            if ONLY not in what: return
            r = run(*a, **k); cases.append(what); assert r.returncode == 0, (what, r.stderr)
        def bad(what, why, *a, **k):
            if ONLY not in what: return
            r = run(*a, **k); cases.append(what); assert r.returncode, "accepted: " + what
            assert "RADIO CHECK FAILED" in r.stderr and why in r.stderr and "Traceback" not in r.stderr, (what, r)
        ok("good")
        # files that are missing, empty, foreign or cut off, also very late
        bad("missing map", "", None); bad("empty map", "cut off", ""); bad("some other text", "map file", "hello\n" * 1000)
        bad("no reference table", "cross reference", GOOD.replace(CREF % "", "")); bad("map cut off before the table", "map file", GOOD[:GOOD.index(END)])
        for cut in (9000, 2000, 61, 60, 40, 1): bad("map cut off %d bytes before its end" % cut, "end of the map" if GOOD[-cut - 1] == "\n" else "cut off", GOOD[:-cut]); bad("cut off, with a new end of the line", "cut off" if cut == 1 else "end of the map", GOOD[:-cut] + "\n" * (cut > 1))
        for n in (1, 2, 3, 50): bad("the last lines of the map lost: %d" % n, "end of the map", "".join(GOOD.splitlines(True)[:-n]))
        bad("another file at the end", "end of the map", GOOD[:-len("main.c.obj)\n")] + "bench.c.obj)\n"); bad("a file after the end", "end of the map", GOOD + "      esp-idf/main/libmain.a(main.c.obj)\n")
        bad("a line in the middle of the table lost", "not complete", GOOD.replace("f300      esp-idf/x/libx.a(file.c.obj)\n", ""))
        bad("one library line lost", "what fills", GOOD.replace(line("part7"), ""))
        bad("missing program", "", e=None, b=b""); bad("empty program", "RISC-V", e=b""); bad("other program", "RISC-V", e=b"\x7fELF\x02" + ELF[5:])
        for cut in (1, 40, 200, 1000, len(ELF) // 10, len(ELF) // 2): bad("program cut off %d bytes before its end" % cut, "cut off", e=ELF[:-cut])
        bad("no symbols", "not our firmware", e=elf([])); bad("a tenth of the symbols lost", "not our firmware", e=elf(NAMES[:400]))
        # the program for the frame: complete, and nothing in it that is not in the ELF file
        whole = image(ELF); flip = lambda at: lambda c: c[:at] + bytes([c[at] ^ 1]) + c[at + 1:]
        for n in (0, 1, 23, 208, 4096, len(whole) // 2, len(whole) - 33, len(whole) - 32): bad("only the first %d bytes of the program for the frame" % n, "damaged" if n > 23 else "beginning", b=whole[:n])
        bad("the last byte of the program for the frame missing", "damaged", b=whole[:-1])
        bad("one byte too many", "damaged", b=whole + b"\0"); bad("one wrong bit", "damaged", b=flip(100000)(whole)); bad("for another chip", "not a program for the frame", b=flip(12)(whole))
        for at in (0x20, 0x8F, 0xB0, 100000, len(CODE) - 1): bad("one other byte, checksums right", "not the same in the program for the frame", b=image(ELF, change=flip(at)))
        bad("the end left out, checksums right", "not in the program for the frame: .flash.text", b=image(ELF, change=lambda c: c[:-4])); bad("something more", "something in the program", b=image(ELF, more=[(0x40380000, b"wifi")]))
        ok("zeros between the parts", b=image(ELF, more=[(0, bytes(64))]))
        # files that do not belong together
        bad("program for the frame from another build", "not made from", b=image(ELF + b"x"))
        bad("map of another build", "not the same", e=elf(code=CODE[:-SIZE]), b=image(elf(code=CODE[:-SIZE]), CODE[:-SIZE])); bad("a name the map does not know", "not complete", e=elf(NAMES + ["new_function"]))
        # radio and network code
        wifi = line("net80211")
        bad("one library", "radio or network libraries", GOOD.replace(END, wifi + END)); bad("very many", "radio or network libraries", GOOD.replace(END, wifi * 100000 + END))
        ok("discarded by the linker", GOOD.replace(END, line("net80211", 0) + line("lwip", BASE, 0) + END))
        bad("a library nobody has reviewed", "New: libharmless.a", GOOD.replace(END, line("harmless") + END)); bad("a reviewed one is gone", "Missing: libother.a", libs=LIBS + "libother.a\n"); bad("empty list", "New:", libs="")
        bad("one function", "functions linked", MAP % "esp_wifi_init  esp-idf/main/libmain.a(main.c.obj)\n", elf(NAMES + ["esp_wifi_init"]))
        rom = elf(NAMES + [("coex_bt_release", 0xFFF1)])                     # the chip's ROM contains it: fine, as long as nobody uses it
        ok("only in the ROM", e=rom); bad("use of a ROM function", "uses of radio", MAP % "coex_bt_release     esp-idf/main/libmain.a(main.c.obj)\n", rom)
        ok("clock switch", MAP % "phy_module_enable     esp-idf/esp_hw_support/libesp_hw_support.a(periph_ctrl.c.obj)\n")
        bad("clock switch used by somebody else", "uses of radio", MAP % "phy_module_enable     esp-idf/main/libmain.a(main.c.obj)\n")
    assert cases, "no such case: " + ONLY
    print("radio check ok: %d cases" % len(cases))
