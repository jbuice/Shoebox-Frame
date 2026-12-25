#!/bin/bash
# Reproducible build: build.sh           host tests and clean release build -> prebuilt/ with manifest, link audit, SHA256SUMS
#                     build.sh bench     bench builds with fault injection   -> build-bench/, build-bad/ (never in prebuilt/ or the page)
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
one() {   # folder, extra options: clean build
  local d=$1; shift
  rm -rf "$d"; mkdir -p "$d"
  of ${HALF:-1 0} ./idf.sh -B "$d" -DSDKCONFIG="$d/sdkconfig" "$@" build > "$d.log" 2>&1 || { tail -40 "$d.log"; return 1; }
  if grep -E "main/.*warning:" "$d.log"; then echo "warnings in our own code"; return 1; fi
}
cc() { sed -n 's/^set(CMAKE_C_COMPILER "\(.*\)").*/\1/p' build/CMakeFiles/*/CMakeCCompiler.cmake; }
case "${1:-release}" in
bench)
  HALF="2 0" one build-bench -DPICPAK_BENCH=1 & a=$!; HALF="2 1" one build-bad -DPICPAK_BENCH=2 & b=$!; wait $a; wait $b
  grep -aq PICPAK-TEST build-bench/picpak_family.bin; sha256sum build-bench/picpak_family.bin build-bad/picpak_family.bin; exit ;;
compare)
  T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
  for n in one two; do mkdir -p "$T/$n"; cp -r main CMakeLists.txt idf.sh partitions.csv sdkconfig.defaults version.txt "$T/$n/"; done
  k=0; for n in one two; do ( cd "$T/$n" && of 2 $k ./idf.sh build > log 2>&1 ) & k=$((k + 1)); done; wait
  sha256sum "$T/one/build/picpak_family.bin" "$T/two/build/picpak_family.bin" prebuilt/picpak_family.bin | sed "s#$T/##"
  cmp "$T/one/build/picpak_family.bin" "$T/two/build/picpak_family.bin" && cmp "$T/one/build/picpak_family.bin" prebuilt/picpak_family.bin && echo "two independent clean builds are identical to prebuilt/"; exit ;;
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
if grep -aqE "PICPAK-TEST|bench:" build/picpak_family.bin || grep -qE " bench_" build/symbols.txt; then echo "bench commands found in the release"; exit 1; fi
rm -rf prebuilt && mkdir prebuilt
cp build/picpak_family.bin build/link-audit.json prebuilt/
python3 -I - <<'P'
import hashlib, json
app = open("prebuilt/picpak_family.bin", "rb").read()
json.dump({
    "name": "PICPAK family firmware", "version": open("version.txt").read().strip(), "chip": "esp32c3", "idf": "v5.5.7",
    # the only file that is ever written; offsets and limits are constants in web/src/flasher.js, not taken from here
    "app": {"file": "picpak_family.bin", "sha256": hashlib.sha256(app).hexdigest(), "size": len(app),
            "build": app[0x20 + 144:][:32].hex()[:9]},        # as reported by INFO: start of the ELF checksum
}, open("prebuilt/manifest.json", "w"), indent=2)
P
(cd prebuilt && sha256sum *.bin *.json > SHA256SUMS && cat SHA256SUMS)
