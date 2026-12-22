#!/bin/bash
# Reproducible build: host tests, clean build with the pinned ESP-IDF, then fw/prebuilt/ with manifest and SHA256SUMS.
# --quick: incremental build without the host tests, for development only.
set -euo pipefail
cd "$(dirname "$0")"
PIN=v5.5.7
export IDF_PATH=${IDF_PATH:-$HOME/esp/esp-idf-$PIN}
have=$(git -C "$IDF_PATH" describe --tags --exact-match 2>/dev/null || true)
[ "$have" = "$PIN" ] || { echo "ESP-IDF $PIN required, found '$have' in $IDF_PATH"; exit 1; }
if [ "${1:-}" != --quick ]; then ./test/run.sh; rm -rf build sdkconfig; fi
./idf.sh build > build.log 2>&1 || { tail -40 build.log; exit 1; }
if grep -E "esp_wifi|libbt|esp_netif|lwip|nimble|libphy|libpp\.a|libnet80211" build/picpak_family.map | grep -E "^ +0x[0-9a-f]+ " | grep -v "0x0 " | head -3 | grep .; then
  echo "radio or network code found in the image"; exit 1
fi
rm -rf prebuilt && mkdir prebuilt
cp build/bootloader/bootloader.bin build/partition_table/partition-table.bin build/picpak_family.bin prebuilt/
python3 - <<'P'
import hashlib, json
ver = open("version.txt").read().strip()
sha = lambda f: hashlib.sha256(open("prebuilt/" + f, "rb").read()).hexdigest()
m = {
    "name": "PICPAK family firmware", "version": ver, "chip": "esp32c3", "idf": "v5.5.7",
    "flash_limit": 0x1000000,
    "bootloader": {"file": "bootloader.bin", "offset": 0x0, "sha256": sha("bootloader.bin")},
    "partition_table": {"file": "partition-table.bin", "offset": 0x8000, "sha256": sha("partition-table.bin")},
    "app": {"file": "picpak_family.bin", "slots": [0x50000, 0x1d0000], "slot_size": 0x180000, "sha256": sha("picpak_family.bin"),
            # as reported by INFO: start of the ELF checksum in the app description
            "build": open("prebuilt/picpak_family.bin", "rb").read()[0x20 + 144:][:32].hex()[:9]},
    "otadata": {"offset": 0x49000, "size": 0x2000},
    "settings": {"offset": 0x4c000, "size": 0x4000},
    "photos": {"offset": 0x350000, "size": 0xcb0000},
    "keep_stock_settings": {"offset": 0x9000, "size": 0x40000},
}
json.dump(m, open("prebuilt/manifest.json", "w"), indent=2)
P
# One merged file for a first install. It is a sparse .hex on purpose: a flat .bin would fill the gaps with 0xFF and wipe
# the frame's factory settings at 0x9000.
python3 ../tools/otadata.py 1 valid prebuilt/otadata-slot0.bin
ESPTOOL=${ESPTOOL:-$HOME/.local/share/espenv/bin/esptool}
"$ESPTOOL" --chip esp32c3 merge-bin --format hex -o prebuilt/picpak_family_first_install.hex \
  0x0 prebuilt/bootloader.bin 0x8000 prebuilt/partition-table.bin 0x49000 prebuilt/otadata-slot0.bin \
  0x50000 prebuilt/picpak_family.bin 0x1d0000 prebuilt/picpak_family.bin > /dev/null
(cd prebuilt && sha256sum *.bin *.hex manifest.json > SHA256SUMS && cat SHA256SUMS)
