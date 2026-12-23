#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Is there radio or network code in the firmware? check_no_radio.py MAP SYMBOLS [AUDIT.json KEY=VALUE..]

MAP: the linker's map file. SYMBOLS: output of "nm" on the same ELF file. Anything unexpected is a failure: a missing,
empty, cut off or unknown file never counts as "nothing found". With AUDIT.json, what was linked is written there."""
import collections, json, re, sys

LIBS = re.compile(r"(^|/)(lib)?(esp_wifi|esp_netif|lwip|esp_eth|wpa_supplicant|esp_phy|esp_coex|openthread|ieee802154|bt|bt_controller|btdm_app|"
                  r"btbb|ble_app|nimble|phy|pp|net80211|core|coexist|espnow|mesh|smartconfig|wapi|esp_http_client|esp-tls|tcp_transport|mqtt)\.a$")
NAMES = re.compile(r"^(esp_wifi_|wifi_|esp_bt_|ble_|nimble_|r_ble|r_llc_|r_llm_|esp_netif_|lwip_|tcpip_|ieee80211_|ppTask|phy_|esp_phy_|register_chipv7_phy|coex_|esp_coex_)")
# Belongs to the chip support library, contains no radio code: reads factory calibration data, clocks, sleep registers.
HARMLESS = re.compile(r"^(phy_ll_|wifi_bt_common_module_|coex_pti_)")

def fail(why):
    sys.exit("RADIO CHECK FAILED: " + why)

def linked(text):
    """{archive: bytes} of everything that got an address in the image"""
    i = text.find("Linker script and memory map")
    if i < 0 or "OUTPUT(" not in text[i:]:
        fail("this is not a complete map file")
    sizes, out = collections.Counter(), ""
    section = re.compile(r"^ ?(\.?[\w.$*-]+)?\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$")
    for line in text[i:].splitlines():
        if line and not line[0].isspace():
            out = line.split()[0]
        m = section.match(line)
        if not m or not int(m[2], 16) or not int(m[3], 16) or out.startswith((".debug", ".comment", ".riscv", ".stab", "/DISCARD/")):
            continue
        a = re.match(r"(.*\.a)\((.*)\)$", m[4].strip())
        if a:
            sizes[a[1]] += int(m[3], 16)
    return sizes

# IDF's clock switches for all peripherals define these themselves; they only set clock gates.
CLOCKS = re.compile(r"^(phy|coex|wifi_bt_common)_module_\w+$"), re.compile(r"libesp_hw_support\.a\(periph_ctrl\.c\.obj\)$")

def references(text):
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
    return out

def check(map_text, nm_text):
    sizes = linked(map_text)
    if not any(re.search(r"(^|/)libmain\.a$", a) for a in sizes) or sum(sizes.values()) < 50000 or len(sizes) < 10:
        fail("the map does not describe our firmware (%d libraries, %d bytes)" % (len(sizes), sum(sizes.values())))
    rows = [l.split() for l in nm_text.splitlines() if len(l.split()) >= 3]
    names = [r[-1] for r in rows]
    if len(names) < 500 or "app_main" not in names:
        fail("the symbol list does not describe our firmware (%d names)" % len(names))
    bad = sorted(a for a in sizes if LIBS.search(a))
    if bad:
        fail("%d radio or network libraries linked: %s" % (len(bad), ", ".join(bad[:5])))
    radio = lambda n: NAMES.search(n) and not HARMLESS.search(n)
    # "A": not code of ours but a fixed address. The list of functions in the chip's own ROM always names its radio functions;
    # they matter only if something in the program refers to them, which the next test finds.
    bad = sorted({r[-1] for r in rows if r[1] != "A" and radio(r[-1])})
    if bad:
        fail("%d radio or network functions linked: %s" % (len(bad), ", ".join(bad[:5])))
    refs = references(map_text)
    if len(refs) < 500 or "app_main" not in refs:
        fail("the cross reference table does not describe our firmware (%d names)" % len(refs))
    bad = sorted("%s (%s)" % (n, f) for n, files in refs.items() if radio(n) for f in files if not (CLOCKS[0].search(n) and CLOCKS[1].search(f)))
    if bad:
        fail("%d uses of radio or network functions: %s" % (len(bad), ", ".join(bad[:5])))
    return sizes, names

def main(a):
    if len(a) < 2:
        sys.exit(__doc__)
    try:
        sizes, names = check(open(a[0]).read(), open(a[1]).read())
    except (OSError, UnicodeDecodeError) as e:
        fail(str(e))
    print("no radio or network code: %d libraries, %d bytes, %d symbols looked at" % (len(sizes), sum(sizes.values()), len(names)))
    if len(a) > 2:
        audit = dict(x.split("=", 1) for x in a[3:])
        audit["radio_or_network_libraries"] = []
        audit["libraries"] = {k.split("/")[-1]: v for k, v in sorted(sizes.items())}
        json.dump(audit, open(a[2], "w"), indent=1)

if __name__ == "__main__":
    main(sys.argv[1:])
