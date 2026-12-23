// SPDX-License-Identifier: MIT
// Slow work off the main thread: HEIC decoding and face finding.
import { decodeHeic } from './heic.js';
import { findFaces, loadWeights } from './faces.js';
let wasm, weights;
self.onmessage = async ({ data: m }) => {
  try {
    if (m.type === 'init') { wasm = await WebAssembly.compile(m.wasm); weights = loadWeights(new Uint8Array(m.weights)); self.postMessage({ id: 0, ok: true }); return; }
    if (m.type === 'heic') { const r = await decodeHeic(new Uint8Array(m.file), wasm); self.postMessage({ id: m.id, ok: r }, [r.data.buffer]); }
    if (m.type === 'faces') self.postMessage({ id: m.id, ok: findFaces(m.rgba, m.w, m.h, weights) });
  } catch (e) { self.postMessage({ id: m.id, error: String(e?.message || e) }); }
};
