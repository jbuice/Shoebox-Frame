#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""licenses/NOTICES.txt: the original notices of everything that is really in the firmware and the page.

Run it after fw/build.sh. It fails if the firmware contains a library, the page a package or the HEIC decoder a crate that is
not assigned to a component below, or if a licence text is missing. make_notices.py check: compare only.

The texts come from ESP-IDF, its compiler, Rust and the crates, where docs/OWNER_GUIDE.md says that they are: ~/esp, or IDF_PATH, IDF_TOOLS_PATH, RUSTUP_HOME and
CARGO_HOME. A computer that does not have all of them can still check everything else. What nobody could compare is then named, as NOT RUN, and the exit code is 2."""
import glob, json, os, re, sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
ESP = os.path.expanduser("~/esp")
IDF = os.environ.get("IDF_PATH") or ESP + "/esp-idf-v5.5.7"
GCC = (os.environ.get("IDF_TOOLS_PATH") or ESP + "/tools") + "/tools/riscv32-esp-elf/esp-14.4.0_20261030/riscv32-esp-elf/share/licenses"
RUST = (os.environ.get("RUSTUP_HOME") or ESP + "/rustup") + "/toolchains/1.100.1-x86_64-unknown-linux-gnu/share/doc/rust/licenses"
CARGO = (os.environ.get("CARGO_HOME") or ESP + "/cargo") + "/registry/src"
NOT_HERE, not_here = "\0not on this computer\0", []       # takes the place of a text that is not here


def whole(p):
    try: return open(p, encoding="utf8", errors="replace").read()
    except OSError: not_here.append(p); return NOT_HERE


def read(p):
    t = whole(p if p.startswith("/") else os.path.join(ROOT, p)).strip()
    if len(t) < 100 and t != NOT_HERE:
        sys.exit("licence text missing: " + p)
    return t


def crate(name):
    return (glob.glob("%s/*/%s" % (CARGO, name)) or ["%s/*/%s" % (CARGO, name)])[0]


def head(path):   # the notice at the start of a source file
    t = whole(path)
    if t == NOT_HERE:
        return t
    m = re.match(r"\s*(/\*.*?\*/)", t, re.S)
    if not m or "opyright" not in m[1]:
        sys.exit("no notice in " + path)
    return m[1]


BSD3 = """Redistribution and use in source and binary forms, with or without modification, are permitted provided that the following
conditions are met:
1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following
   disclaimer in the documentation and/or other materials provided with the distribution.
3. Neither the name of the copyright holder nor the names of its contributors may be used to endorse or promote products
   derived from this software without specific prior written permission.
THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING,
BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT
SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE."""

IDF_LIBS = """app_update bootloader_support cxx efuse esp_adc esp_app_format esp_common esp_driver_gpio esp_driver_spi
esp_driver_usb_serial_jtag esp_hw_support esp_mm esp_partition esp_ringbuf esp_security esp_system esp_timer hal log newlib
pthread riscv soc spi_flash""".split()
FIRMWARE = [   # name, libraries in the link audit, texts
    ("ESP-IDF v5.5.7, Copyright (c) 2015-2026 Espressif Systems (Shanghai) CO LTD. Apache License 2.0, full text at the end.", IDF_LIBS, []),
    ("FreeRTOS kernel V10.5.1 (ESP-IDF version), Copyright (C) 2021 Amazon.com, Inc. or its affiliates. All Rights Reserved.", ["freertos"],
     [read(IDF + "/components/freertos/FreeRTOS-Kernel/LICENSE.md")]),
    ("TLSF memory allocator", ["heap"], [head(IDF + "/components/heap/tlsf/tlsf.c"), BSD3]),
    ("Mbed TLS (SHA-256 only), Copyright The Mbed TLS Contributors. Used under the Apache License 2.0, full text at the end.", ["mbedcrypto"], []),
    ("newlib C library", ["c"], [read(GCC + "/newlib/COPYING.NEWLIB")]),
    ("GCC runtime library (libgcc), Copyright (C) Free Software Foundation, Inc. GNU General Public License version 3 with the "
     "GCC Runtime Library Exception 3.1, which allows programs compiled with GCC to be distributed under any terms. The exception:", ["gcc"],
     [read(RUST + "/GCC-exception-3.1.txt")]),
    ("PICPAK family firmware: MIT, except epd.c and epd.h (Mozilla Public License 2.0; their source text is in the page).", ["main"], []),
]
PACKAGES = {"esptool-js": "Copyright (c) Espressif Systems. Apache License 2.0, full text at the end.", "pako": None, "atob-lite": None}
HEIFER = "https://github.com/HarpeLm/Heifer. The packages declare \"MIT OR Apache-2.0\" and contain no copyright line; used under the MIT licence:"
CRATES = {"heifer": None, "heifer-hevc-dec": None, "heifer-isobmff": None, "thiserror": "LICENSE-MIT", "picpak-heic": ""}
NOT_LINKED = {"heifer-hevc-enc": "encoder, not reachable from our wrapper and removed by the linker; listed for completeness"}
BUILD_ONLY = {"thiserror-impl", "proc-macro2", "quote", "syn", "unicode-ident"}    # run inside the compiler only
# What may be linked in the second-stage start program (fw/loader-libraries.txt): ESP-IDF only, its bootloader "main" included
LOADER_IDF = {"bootloader_support", "esp_bootloader_format", "esp_hw_support", "esp_rom", "hal", "log", "main", "riscv", "soc"}


def main():
    audit = json.load(open(ROOT + "/fw/prebuilt/link-audit.json"))
    libs = {re.sub(r"^lib|\.a$", "", k) for k in audit["libraries"]}
    known = {l for _, ls, _ in FIRMWARE for l in ls}
    if libs - known:
        sys.exit("libraries without a component: %s" % sorted(libs - known))
    # The second-stage start program that a first installation writes (since 1.6.0) has its own link audit; everything in it is ESP-IDF
    # (its "main" is ESP-IDF's bootloader subproject, not fw/main), so it falls under the Apache License 2.0 text at the end
    loader = json.load(open(ROOT + "/fw/prebuilt/loader-link-audit.json"))
    loader_libs = {re.sub(r"^lib|\.a$", "", k) for k in loader["libraries"]}
    if loader_libs - LOADER_IDF:
        sys.exit("loader libraries without a component: %s" % sorted(loader_libs - LOADER_IDF))
    out = ["THIRD PARTY NOTICES\nMade by tools/make_notices.py from the linked parts of firmware %s..., of its start program %s... and the contents of the page."
           % (audit["app_sha256"][:16], loader["loader_sha256"][:16])]
    out.append("== PART 1: FIRMWARE ==")
    for name, ls, texts in FIRMWARE:
        out.append("\n\n".join([name + "\n(linked: " + ", ".join(l for l in ls if l in libs) + ")"] + texts))
    out.append("Second-stage start program (ESP-IDF v5.5.7 bootloader, written to a frame by a first installation), Copyright (c) 2015-2026 "
               "Espressif Systems (Shanghai) CO LTD. Apache License 2.0, full text at the end.\n(linked: " + ", ".join(sorted(loader_libs)) + ")")
    out.append("== PART 2: PAGE ==")
    lock = json.load(open(ROOT + "/web/package-lock.json"))["packages"]
    inside = {k.split("node_modules/")[-1]: v["version"] for k, v in lock.items() if k and not re.search(r"esbuild", k)}
    if set(inside) != set(PACKAGES):
        sys.exit("page packages changed: %s" % sorted(set(inside) ^ set(PACKAGES)))
    for n, v in sorted(inside.items()):
        text = read((glob.glob("%s/web/node_modules/%s/LICENSE*" % (ROOT, n)) or ["web/node_modules/%s/LICENSE" % n])[0])
        out.append("%s %s\n%s" % (n, v, PACKAGES[n]) if PACKAGES[n] else "%s %s\n\n%s" % (n, v, text))
    zlib = whole(ROOT + "/web/node_modules/pako/lib/zlib/deflate.js")
    out.append("zlib, contained in pako\n\n" + (zlib if zlib == NOT_HERE else re.search(r"((?:^//.*\n)+)", zlib, re.M)[1].strip()))
    out.append("== PART 3: HEIC DECODER IN THE PAGE (WebAssembly) ==")
    crates = dict(re.findall(r'name = "([^"]+)"\nversion = "([^"]+)"', open(ROOT + "/web/heic-wasm/Cargo.lock").read()))
    rest = set(crates) - set(CRATES) - set(NOT_LINKED) - BUILD_ONLY
    if rest:
        sys.exit("crates without a component: %s" % sorted(rest))
    names = [n for n in CRATES if CRATES[n] is None]
    out.append(", ".join("%s %s" % (n, crates[n]) for n in names) + "\n" + HEIFER + "\n\n" + read(RUST + "/MIT.txt")
               + "\n\n" + "; ".join("%s %s: %s" % (n, crates[n], w) for n, w in NOT_LINKED.items()))
    out.append("thiserror %s\n\n%s" % (crates["thiserror"], read(crate("thiserror-" + crates["thiserror"]) + "/LICENSE-MIT")))
    out.append("Rust standard library 1.100.1, Copyright The Rust Project Developers (https://thanks.rust-lang.org). Used under the MIT licence above.\n"
               "Its Unicode tables: Unicode-3.0, Copyright 1991-2026 Unicode, Inc.\n\n" + read(crate("unicode-ident-" + crates["unicode-ident"]) + "/LICENSE-UNICODE"))
    out.append("== PART 4: FACE FINDER WEIGHTS IN THE PAGE ==")
    out.append("YuNet, face_detection_yunet_2023mar.onnx from OpenCV Zoo, SHA-256 8f2383e4dd3cfbb4553ea8718107fc0423210dc964f9f4280604804ed2552fa4,\n"
               "converted to 16 bit by web/tools/convert_yunet.py\n\n" + read(ESP + "/dl/yunet/LICENSE"))
    text = ("\n\n" + "-" * 60 + "\n\n").join(out) + "\n"
    f = ROOT + "/licenses/NOTICES.txt"
    if sys.argv[1:] == ["check"]:
        # every piece between two texts that are not here has to be there, in this order; with all texts here that is the whole file
        have, at = open(f, encoding="utf8").read(), 0
        for k, piece in enumerate(pieces := text.split(NOT_HERE)):
            at = have.find(piece, at) + len(piece) if have.find(piece, at) >= 0 and (k or have.startswith(piece)) else -1
            if at < 0:
                break
        if at < 0 or not have.endswith(pieces[-1]) or (len(pieces) == 1 and have != text):
            sys.exit("licenses/NOTICES.txt is out of date: run tools/make_notices.py")
        if not_here:
            print("NOT RUN: %d of the texts in licenses/NOTICES.txt could not be compared, their originals are not on this computer (docs/OWNER_GUIDE.md says where they come from):" % len(not_here))
            print("\n".join("  " + p for p in not_here) + "\nEverything else in it is as it should be")
            sys.exit(2)
        print("licenses/NOTICES.txt is complete and up to date")
    elif not_here:
        sys.exit("licenses/NOTICES.txt cannot be written, these texts are not on this computer:\n  " + "\n  ".join(not_here))
    else:
        open(f, "w", encoding="utf8").write(text)
        print(f, len(text), "bytes,", len(libs), "firmware libraries,", len(inside), "packages,", len(crates), "crates")


main()
