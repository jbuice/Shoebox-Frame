#!/bin/bash
# Reproducible build: build.sh           host tests and clean release build -> prebuilt/ with manifest, link audit, SHA256SUMS
#                     build.sh compare   two more independent clean builds in other folders must give the same program
set -euo pipefail
cd "$(dirname "$0")"
. ./test/limits.sh; alone idf      # one build script at a time, and not more than $PLACES compilers
PIN=v5.5.7; PIN_COMMIT=90072eb93770b5edeea9fe97456a240fc71645fd; GCC="esp-14.4.0_20261030"
export IDF_PATH=${IDF_PATH:-$HOME/esp/esp-idf-$PIN}
have=$(git -C "$IDF_PATH" rev-parse HEAD 2>/dev/null || true)
[ "$have" = "$PIN_COMMIT" ] || { echo "NOT RUN: ESP-IDF $PIN ($PIN_COMMIT) is needed, and in $IDF_PATH there is '$have'"; exit 2; }
# Ninja starts as many compilers as it sees processors, and two more. of 2 0 CMD: CMD sees the first half of $PLACES processors, of 2 1 CMD the second one
of() { local n=$((PLACES / $1 > 0 ? PLACES / $1 : 1)) k=$2; shift 2; taskset -c $((k * n % $(nproc)))-$(((k * n + n - 1) % $(nproc))) "$@"; }
one() {   # clean build in this folder
  local d=$1
  rm -rf "$d"; mkdir -p "$d"
  of ${HALF:-1 0} ./idf.sh -B "$d" -DSDKCONFIG="$d/sdkconfig" build > "$d.log" 2>&1 || { tail -40 "$d.log"; return 1; }
  if grep -E "main/.*warning:" "$d.log"; then echo "warnings in our own code"; return 1; fi
}
cc() { sed -n 's/^set(CMAKE_C_COMPILER "\(.*\)").*/\1/p' build/CMakeFiles/*/CMakeCCompiler.cmake; }
case "${1:-release}" in
compare)
  T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
  for n in one two; do mkdir -p "$T/$n"; cp -r main CMakeLists.txt idf.sh partitions.csv sdkconfig.defaults version.txt "$T/$n/"; done
  k=0; for n in one two; do ( cd "$T/$n" && of 2 $k ./idf.sh build > log 2>&1 ) & k=$((k + 1)); done; wait
  # since 1.6.0 prebuilt/ ships the boot chain too, so all three programs must reproduce
  for f in picpak_family.bin bootloader/bootloader.bin partition_table/partition-table.bin; do
    sha256sum "$T/one/build/$f" "$T/two/build/$f" "prebuilt/${f##*/}" | sed "s#$T/##"
    cmp "$T/one/build/$f" "$T/two/build/$f" && cmp "$T/one/build/$f" "prebuilt/${f##*/}" || exit 1
  done
  echo "two independent clean builds are identical to prebuilt/"; exit ;;
release) ;;
*) echo "unknown: $1"; exit 1 ;;
esac
PICPAK_JOBS=$(((PLACES + 1) / 2)) ./test/run.sh & t=$!
HALF="2 1" one build
wait $t
CC=$(cc); "$CC" --version | head -1 | grep -q "$GCC" || { echo "compiler $GCC required, found: $("$CC" --version | head -1)"; exit 1; }
sha() { sha256sum "$1" | cut -d' ' -f1; }
"${CC%gcc}nm" build/picpak_family.elf > build/symbols.txt
python3 -I check_no_radio.py build/picpak_family.map build/picpak_family.elf build/picpak_family.bin libraries.txt build/link-audit.json app_sha256="$(sha build/picpak_family.bin)" \
  elf_sha256="$(sha build/picpak_family.elf)" map_sha256="$(sha build/picpak_family.map)" idf="$PIN $PIN_COMMIT" compiler="$("$CC" --version | head -1)"
# Since 1.6.0 a first installation also writes the second-stage loader, so it gets the same audit, against its own reviewed list
python3 -I check_no_radio.py --loader build/bootloader/bootloader.map build/bootloader/bootloader.elf build/bootloader/bootloader.bin loader-libraries.txt build/loader-link-audit.json \
  loader_sha256="$(sha build/bootloader/bootloader.bin)" elf_sha256="$(sha build/bootloader/bootloader.elf)" map_sha256="$(sha build/bootloader/bootloader.map)" idf="$PIN $PIN_COMMIT" compiler="$("$CC" --version | head -1)"
rm -rf prebuilt && mkdir prebuilt
cp build/picpak_family.bin build/link-audit.json build/loader-link-audit.json prebuilt/
# Since 1.6.0 a first installation writes these two to the frame as well (bootloader at 0x0, table at 0x8000); updates never do.
cp build/bootloader/bootloader.bin build/partition_table/partition-table.bin prebuilt/
python3 -I - <<'P'
import hashlib, json
app = open("prebuilt/picpak_family.bin", "rb").read()
boot = open("prebuilt/bootloader.bin", "rb").read()
table = open("prebuilt/partition-table.bin", "rb").read()
json.dump({
    "name": "PICPAK family firmware", "version": open("version.txt").read().strip(), "chip": "esp32c3", "idf": "v5.5.7",
    # the only file an update ever writes; its offsets and limits are constants in web/src/flasher.js, not taken from here
    "app": {"file": "picpak_family.bin", "sha256": hashlib.sha256(app).hexdigest(), "size": len(app),
            "build": app[0x20 + 144:][:32].hex()[:9]},        # as reported by INFO: start of the ELF checksum
    # a first installation (since 1.6.0) also writes the boot chain; the page takes these offsets from here
    "bootloader": {"file": "bootloader.bin", "sha256": hashlib.sha256(boot).hexdigest(), "size": len(boot), "offset": 0},
    "partition_table": {"file": "partition-table.bin", "sha256": hashlib.sha256(table).hexdigest(), "size": len(table), "offset": 32768},
}, open("prebuilt/manifest.json", "w"), indent=2)
P
(cd prebuilt && sha256sum *.bin *.json > SHA256SUMS && cat SHA256SUMS)
