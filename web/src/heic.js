// SPDX-License-Identifier: MIT
// iPhone HEIC photos: the heifer decoder (MIT OR Apache-2.0) compiled to WebAssembly.
export async function decodeHeic(bytes, wasm) {
  // A fresh instance per photo: its memory is given back afterwards, and a damaged file cannot affect the next one.
  const { exports: x } = await WebAssembly.instantiate(wasm, {});   // wasm is a compiled module
  const p = x.heic_input(bytes.length);
  new Uint8Array(x.memory.buffer, p, bytes.length).set(bytes);
  if (!x.heic_decode()) throw new Error(new TextDecoder().decode(new Uint8Array(x.memory.buffer, x.heic_err(), x.heic_err_len()).slice()));
  const width = x.heic_width(), height = x.heic_height(); if (!width || !height || width * height > 50e6) throw new Error('unexpected size');
  return { width, height, data: new Uint8ClampedArray(x.memory.buffer, x.heic_rgba(), width * height * 4).slice() };
}
