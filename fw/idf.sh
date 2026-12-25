#!/bin/bash
# Run idf.py from the pinned ESP-IDF (docs/OWNER_GUIDE.md explains how it is installed).
cd "$(dirname "$0")" || exit 1
export IDF_TOOLS_PATH=${IDF_TOOLS_PATH:-$HOME/esp/tools} IDF_PATH=${IDF_PATH:-$HOME/esp/esp-idf-v5.5.7}
export PATH=${PICPAK_PY:-$HOME/esp/pybin}:$PATH
. "$IDF_PATH/export.sh" > /dev/null || exit 1
exec idf.py "$@"
