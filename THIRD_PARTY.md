# Licences

This project is MIT licensed (see LICENSE), except the files listed here. Full texts are in `licenses/`.

## Firmware
- `fw/main/epd.c`, `fw/main/epd.h`: Mozilla Public License 2.0. Derived from open-picpak, Copyright (c) 2026 Jan-Stefan
  Janetzky. The source is in this repository; anyone who receives the firmware may have these files under the MPL.
- `fw/main/font8x8.h`: public domain (Daniel Hepper, after Marcel Sondaar / IBM).
- ESP-IDF v5.5.7, Copyright (c) Espressif Systems: Apache License 2.0. It contains FreeRTOS (MIT, Copyright (c) Amazon.com,
  Inc.), newlib (BSD style licences) and TLSF (BSD, Copyright (c) 2006-2016 Matthew Conte).

## Web page
- esptool-js 0.7.1, Copyright (c) Espressif Systems: Apache License 2.0. The installer replaces its packet reader and
  leaves out its flash stubs.
- pako, Copyright (C) 2014-2017 Vitaly Puzrin and Andrei Tuputcyn: MIT; it contains zlib code, Copyright (C) 1995-2013
  Jean-loup Gailly and Mark Adler (zlib licence).
- atob-lite: MIT.
- heifer 0.3.26 HEIC decoder (https://github.com/HarpeLm/Heifer) and its parts heifer-hevc-dec and heifer-isobmff: MIT OR
  Apache-2.0, used under MIT. Rust crate thiserror and the Rust standard library: MIT OR Apache-2.0.
- YuNet face detector weights, Copyright (c) 2020 Shiqi Yu, from OpenCV Zoo: MIT.

## Test data
- `web/test/fixtures/face.*`: NASA portrait of astronaut Eileen Collins, public domain. NASA does not endorse this project.

## Only read for hardware facts, no code taken
- picpak-tesserae-client (AGPL-3.0) and picpak-ble (MIT).

## Pictures in the user guide
Astronaut: NASA, public domain. Coffee (Rachel Michetti), cat (Stefan van der Walt) and rocket (SpaceX): CC0. All from scikit-image.
