#!/bin/bash
# SPDX-License-Identifier: MIT
# The parts of the hardware tests that write programs, on a simulated chip (tests/simulated_loader.mjs, web/test/helpers/simport.mjs): the page in a real browser checks the
# frame, updates it, writes the original software back, makes a copy and installs ours again. It shows that the script works and fits the page, nothing about the hardware.
# The original software is a made-up one with the address of the test frame. PAGE: another built page.
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; export SIM_FLASH="$T/flash" PY="$PWD/tests/simulated_loader.mjs"
node --input-type=module -e '
  import { writeFileSync } from "node:fs"; import { stockImage } from "./web/test/helpers/sim.mjs";
  const b = stockImage({ mac: "AA:BB:CC:DD:EE:FF", size: 120000 }); for (const f of process.argv.slice(1)) writeFileSync(f, b);' "$T/original.bin" "$SIM_FLASH" || exit 1
tool() { node --import ./web/test/helpers/simport.mjs tools/ppflash.mjs "$@"; }
tool install "$T/original.bin" || exit 1
for part in read update; do node web/test/browser/device.mjs $part || exit 1; done
node web/test/browser/device.mjs cycle "$T/original.bin" --erase-everything-on-the-frame || exit 1
tool info
