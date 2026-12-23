#!/bin/bash
# Reproducible build of ../assets/heic.wasm (compiler: rust-toolchain.toml, crates: Cargo.lock). build.sh check: compare only.
set -euo pipefail
cd "$(dirname "$0")"
export CARGO_HOME=${CARGO_HOME:-$HOME/esp/cargo} RUSTUP_HOME=${RUSTUP_HOME:-$HOME/esp/rustup}; PATH=$CARGO_HOME/bin:$PATH
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
# 1 GiB is enough for the largest allowed photo and far from exhausting a computer; paths of this machine stay out of the file
export RUSTFLAGS="-C link-arg=--max-memory=1073741824 --remap-path-prefix=$CARGO_HOME=/cargo --remap-path-prefix=$PWD=/src"
cargo build --release --locked --offline --target wasm32-unknown-unknown --target-dir "$T"
W=$T/wasm32-unknown-unknown/release/picpak_heic.wasm
if [ "${1:-}" = check ]; then cmp "$W" ../assets/heic.wasm && echo "identical to assets/heic.wasm"; else cp "$W" ../assets/heic.wasm; fi
sha256sum "$W" | sed "s#$T/.*#heic.wasm#"
