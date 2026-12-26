#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Is there radio or network code in the firmware? check_no_radio.py [--loader] MAP ELF BIN LIBRARIES.txt [AUDIT.json KEY=VALUE..]

MAP: the linker's map file, ELF: the linked program, BIN: the program for the frame, LIBRARIES.txt: the reviewed list of libraries.
--loader: the three files are the second-stage start program that a first installation writes (since 1.6.0), not the application. Same
  checks against its own reviewed list (loader-libraries.txt), with three differences owed to its build: its image description carries
  no checksum of the ELF file (the byte comparison of every segment still ties BIN to ELF); its anchor is the ROM's entry call_start_cpu0,
  not app_main; and its map has no end marker of ours, so completeness of the reference table is only checked against the ELF's symbols.
 - BIN is complete: read as the chip's loader does it, with its checksum and its SHA-256, and not one byte more or less
 - the three files belong together: every byte of BIN is the byte at the same address of ELF, or a zero between two parts, and nothing of ELF is missing;
   every section of ELF is in MAP with the same address and size and is filled by the parts listed there; every global symbol of ELF is in MAP's table of
   references, and that table ends with the name that main.c has for this purpose
 - exactly the libraries on the reviewed list have code or data in the program, no other and none less
 - no library, function or reference with the name of radio or network code
Anything unexpected is a failure: a missing, empty, cut off or unknown file never counts as "nothing found". With AUDIT.json, what
was linked is written there."""
import collections, hashlib, json, re, struct, sys

LIBS = re.compile(r"(^|/)(lib)?(esp_wifi|esp_netif|lwip|esp_eth|wpa_supplicant|esp_phy|esp_coex|openthread|ieee802154|bt|bt_controller|btdm_app|"
                  r"btbb|ble_app|nimble|phy|pp|net80211|core|coexist|espnow|mesh|smartconfig|wapi|esp_http_client|esp-tls|tcp_transport|mqtt)\.a$")
NAMES = re.compile(r"^(esp_wifi_|wifi_|esp_bt_|ble_|nimble_|r_ble|r_llc_|r_llm_|esp_netif_|lwip_|tcpip_|ieee80211_|ppTask|phy_|esp_phy_|register_chipv7_phy|coex_|esp_coex_)")
# Belongs to the chip support library, contains no radio code: reads factory calibration data, clocks, sleep registers.
HARMLESS = re.compile(r"^(phy_ll_|wifi_bt_common_module_|coex_pti_)")

END = "zzzz_end_of_the_map", re.compile(r"/libmain\.a\(main\.c\.obj\)$")      # the linker sorts the table by name

def fail(why):
    sys.exit("RADIO CHECK FAILED: " + why)

def segments(b):
    """[(address, bytes)] of a program for the frame"""
    if len(b) < 24 or b[0] != 0xE9 or not 0 < b[1] <= 16 or b[12:14] != b"\5\0" or b[23] != 1:
        fail("this is not a program for the frame, or its beginning is damaged")
    out, o, x = [], 24, 0xEF
    for _ in range(b[1]):
        at, n = struct.unpack_from("<II", b, o) if o + 8 <= len(b) else (0, len(b))
        if n % 4 or o + 8 + n > len(b):
            fail("the program for the frame is cut off or damaged")
        out.append((at, b[o + 8:o + 8 + n])); o += 8 + n
        for v in out[-1][1]: x ^= v
    end = o + 16 & ~15
    if len(b) != end + 32 or b[end - 1] != x or any(b[o:end - 1]) or hashlib.sha256(b[:end]).digest() != b[end:]:
        fail("the program for the frame is cut off or damaged")
    return out

def same_bytes(image, program, contents, loader=False):
    """image is made from this ELF file, and from nothing else"""
    parts, missing = segments(image), {name: len(b) for name, (_, b) in contents.items()}
    if not loader:                                                       # the app begins with the description of the program, which carries the checksum of the ELF file; the loader's description has none
        first = parts[0][1]
        if first[0x90:0xB0] != hashlib.sha256(program).digest():
            fail("the program for the frame was not made from this ELF file")
        parts[0] = parts[0][0], first[:0x90] + bytes(32) + first[0xB0:]
    for at, data in parts:
        rest = bytearray(data)
        for name, (a, b) in contents.items():
            lo, hi = max(a, at), min(a + len(b), at + len(data))
            if lo >= hi: continue
            if data[lo - at:hi - at] != b[lo - a:hi - a]: fail("section %s is not the same in the program for the frame and in the ELF file" % name)
            rest[lo - at:hi - at] = bytes(hi - lo); missing[name] -= hi - lo
        if any(rest): fail("there is something in the program for the frame that the ELF file does not have, at 0x%x" % at)
    lost = [name for name, n in missing.items() if n]
    if lost: fail("not in the program for the frame: " + ", ".join(lost))

def elf(b):
    """({section: (address, size)} of what is loaded, {section: (address, bytes)} of what has contents, [(name, global function or variable, section index)] of all
    symbols); every offset is checked"""
    if len(b) < 52 or b[:7] != b"\x7fELF\x01\x01\x01" or struct.unpack_from("<HH", b, 16) != (2, 243):
        fail("this is not a linked RISC-V program")
    shoff, = struct.unpack_from("<I", b, 32); entry, n, names = struct.unpack_from("<HHH", b, 46)
    if entry != 40 or not n or names >= n or shoff + 40 * n > len(b):
        fail("the ELF file is cut off or damaged")
    heads = [struct.unpack_from("<10I", b, shoff + 40 * i) for i in range(n)]
    if any(h[1] not in (0, 8) and h[4] + h[5] > len(b) for h in heads):
        fail("the ELF file is cut off or damaged")
    def text(table, o):
        end = table.find(b"\0", o) if o < len(table) else -1
        if end < 0: fail("the ELF file has a damaged list of names")
        return table[o:end].decode()
    part = lambda h: b[h[4]:h[4] + h[5]]
    there = [(text(part(heads[names]), h[0]), h) for h in heads if h[2] & 2 and h[5]]
    loaded, contents = {n: (h[3], h[5]) for n, h in there}, {n: (h[3], part(h)) for n, h in there if h[1] != 8}
    tables = [h for h in heads if h[1] == 2]
    if len(tables) != 1 or tables[0][9] != 16 or tables[0][5] % 16 or tables[0][6] >= n:
        fail("the ELF file has no symbol table, or a damaged one")
    strings, symbols = part(heads[tables[0][6]]), []
    for name, _, _, info, _, where in struct.iter_unpack("<IIIBBH", part(tables[0])):
        if name: symbols.append((text(strings, name), info >> 4 != 0 and info & 15 in (1, 2), where))
    return loaded, contents, symbols

def linked(text, loaded):
    """{archive: bytes} of everything that got an address in the image; the parts must fill the sections of the ELF file"""
    i = text.find("Linker script and memory map")
    if not text.endswith("\n"):
        fail("the map file is cut off")
    if i < 0 or "OUTPUT(" not in text[i:]:
        fail("this is not a complete map file")
    sizes, out, seen, filled = collections.Counter(), "", {}, collections.Counter()
    section = re.compile(r"^ ?(\.?[\w.$*-]+)?\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)(?:\s+(\S.*))?$")
    for line in re.sub(r"\n(\.[\w.]+)\n +0x", r"\n\1 0x", text[i:text.find("OUTPUT(", i)]).splitlines():     # long names stand on a line of their own
        m = section.match(line.rstrip())
        if line and not line[0].isspace():
            out = line.split()[0]
            if m and m[4] is None or m and m[4].startswith("load address"): seen[out] = (int(m[2], 16), int(m[3], 16))
            continue
        if not m or not int(m[2], 16) or not int(m[3], 16) or out not in loaded:
            continue
        filled[out] += int(m[3], 16)
        a = re.match(r"(.*\.a)\((.*)\)$", (m[4] or "").strip())
        if a:
            sizes[a[1].split("/")[-1]] += int(m[3], 16)
    for name, where in loaded.items():
        if seen.get(name) != where: fail("section %s is not the same in the map and in the program" % name)
        if where[1] - filled[name] > max(32, where[1] // 50):          # a little is lost between the parts to alignment
            fail("the map does not say what fills section %s (%d of %d bytes)" % (name, filled[name], where[1]))
    return sizes

# IDF's clock switches for all peripherals define these themselves; they only set clock gates.
CLOCKS = re.compile(r"^(phy|coex|wifi_bt_common)_module_\w+$"), re.compile(r"libesp_hw_support\.a\(periph_ctrl\.c\.obj\)$")

def references(text, loader=False):
    """{symbol: [files]} from the cross reference table"""
    i = text.find("\nCross Reference Table\n")
    if i < 0:
        fail("the map has no cross reference table")
    out, name = {}, None
    for line in text[i:].splitlines()[4:]:
        p = line.split()
        if p and not line[0].isspace():
            name = p.pop(0)
        if name and p:
            out.setdefault(name, []).append(p[-1])
    if not loader and (name != END[0] or len(out.get(name, [])) != 1 or not END[1].search(out[name][0])):
        fail("the end of the map is missing")
    if loader and not out:
        fail("the cross reference table is empty")
    return out

def check(map_text, program, image, reviewed, loader=False):
    loaded, contents, symbols = elf(program)
    same_bytes(image, program, contents, loader)
    sizes = linked(map_text, loaded)
    names = {s[0] for s in symbols}
    if loader:
        if "libbootloader_support.a" not in sizes or sum(sizes.values()) < 8000 or len(names) < 100 or "call_start_cpu0" not in names:
            fail("this is not the second-stage loader (%d libraries, %d bytes, %d names)" % (len(sizes), sum(sizes.values()), len(names)))
    elif "libmain.a" not in sizes or sum(sizes.values()) < 50000 or len(names) < 500 or "app_main" not in names:
        fail("this is not our firmware (%d libraries, %d bytes, %d names)" % (len(sizes), sum(sizes.values()), len(names)))
    bad = sorted(a for a in sizes if LIBS.search(a))
    if bad:
        fail("%d radio or network libraries linked: %s" % (len(bad), ", ".join(bad[:5])))
    want = [l.split("#")[0].strip() for l in reviewed.splitlines()]; want = {l for l in want if l}
    if set(sizes) != want:
        fail("not the reviewed libraries. New: %s. Missing: %s" % (", ".join(sorted(set(sizes) - want)) or "none", ", ".join(sorted(want - set(sizes))) or "none"))
    radio = lambda n: NAMES.search(n) and not HARMLESS.search(n)
    # 0xFFF1: not code of ours but a fixed address. The list of functions in the chip's own ROM always names its radio functions;
    # they matter only if something in the program refers to them, which the next test finds.
    bad = sorted({n for n, _, where in symbols if where != 0xFFF1 and radio(n)})
    if bad:
        fail("%d radio or network functions linked: %s" % (len(bad), ", ".join(bad[:5])))
    refs = references(map_text, loader)
    lost = sorted({n for n, outside, where in symbols if outside and 0 < where < 0xFF00 and not n.startswith("_Z")} - set(refs))     # the map writes C++ names out in full
    if lost:
        fail("the table of references is not complete: %d names are missing, for example %s" % (len(lost), ", ".join(lost[:3])))
    bad = sorted("%s (%s)" % (n, f) for n, files in refs.items() if radio(n) for f in files if not (CLOCKS[0].search(n) and CLOCKS[1].search(f)))
    if bad:
        fail("%d uses of radio or network functions: %s" % (len(bad), ", ".join(bad[:5])))
    return sizes, names

def main(a):
    loader = bool(a) and a[0] == "--loader"
    if loader:
        a = a[1:]
    if len(a) < 4:
        sys.exit(__doc__)
    try:
        sizes, names = check(open(a[0]).read(), open(a[1], "rb").read(), open(a[2], "rb").read(), open(a[3]).read(), loader)
    except (OSError, UnicodeDecodeError) as e:
        fail(str(e))
    print("no radio or network code in the %s: exactly the %d reviewed libraries, %d bytes, %d symbols looked at"
          % ("loader" if loader else "app", len(sizes), sum(sizes.values()), len(names)))
    if len(a) > 4:
        audit = dict(x.split("=", 1) for x in a[5:])
        audit["radio_or_network_libraries"] = []
        audit["libraries"] = dict(sorted(sizes.items()))
        json.dump(audit, open(a[4], "w"), indent=1)

if __name__ == "__main__":
    main(sys.argv[1:])
