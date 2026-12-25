# Licences

This project is MIT licensed (see LICENSE), except the files listed here. Full texts are in `licenses/` (of the GPL only the exception, which is what counts here).
`licenses/NOTICES.txt` is the complete set of notices for the program and the two pages and is contained in both. `tools/make_notices.py`
puts it together from the link audit of the shipped program, the Rust crates in `Cargo.lock` and the npm packages that are really
bundled; it stops if a component has no notice, and `check` fails if the file is out of date.

## Firmware
- `fw/main/epd.c`, `fw/main/epd.h`: Mozilla Public License 2.0. Derived from open-picpak, Copyright (c) 2026 Jan-Stefan
  Janetzky. Whoever receives the firmware gets it inside one of the two pages, and both contain exactly these two source files,
  as downloads: `picpak.html` under "Software" → "About this page", `install.html` under "About this page, licences".
  `web/build.mjs` copies them from `fw/main/`, and `web/test/build.test.mjs` compares them with the compiled files byte for byte.
  They may be used under the MPL.
- `fw/main/font8x8.h`: public domain (Daniel Hepper, after Marcel Sondaar / IBM).
- ESP-IDF v5.5.7, Copyright (c) Espressif Systems: Apache License 2.0. It contains FreeRTOS (MIT, Copyright (c) Amazon.com,
  Inc.), newlib (BSD style licences), TLSF (BSD, Copyright (c) 2006-2016 Matthew Conte) and Mbed TLS (SHA-256 only, Copyright
  The Mbed TLS Contributors, Apache License 2.0).
- libgcc, the runtime library of the compiler, Copyright (C) Free Software Foundation, Inc.: GNU General Public License 3 with the
  GCC Runtime Library Exception 3.1, which leaves the licence of the program to us.

## Web pages
In both pages:
- esptool-js 0.7.1, Copyright (c) Espressif Systems: Apache License 2.0. Our pages replace its packet reader and leave out
  its flash stubs.
- pako, Copyright (C) 2014-2017 Vitaly Puzrin and Andrei Tuputcyn: MIT; it contains zlib code, Copyright (C) 1995-2013
  Jean-loup Gailly and Mark Adler (zlib licence).
- atob-lite: MIT.

Only in the photo page:
- heifer 0.3.26 HEIC decoder (https://github.com/HarpeLm/Heifer) and its parts heifer-hevc-dec and heifer-isobmff: MIT OR
  Apache-2.0, used under MIT. Rust crate thiserror and the Rust standard library: MIT OR Apache-2.0; the Unicode tables of that library: Unicode License 3.0.
- YuNet face detector weights, Copyright (c) 2020 Shiqi Yu, from OpenCV Zoo: MIT.

## Test data
- `web/test/fixtures/face.*`: NASA portrait of astronaut Eileen Collins, public domain. NASA does not endorse this project.

## Only read for hardware facts, no code taken
- picpak-tesserae-client (AGPL-3.0) and picpak-ble (MIT). The register values in `fw/main/epd.c` are those of the original
  software of the frame (V1.1.21): all 21 stand there in the same order. They were looked up in the copy that was saved from the
  test frame; that copy is no part of this project. The same values stand in picpak-tesserae-client.
- open-picpak, besides the two files above: the wiring in `fw/main/board.h`, and the measured colours in `web/src/pixels.js`.

## Pictures in the documents (`docs/images`, `docs/screenshots`)
Made by programs, with a simulated frame. The photos in them come from scikit-image and are CC0: coffee (Rachel Michetti),
cat (Stefan van der Walt), rocket (SpaceX).
