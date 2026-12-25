// SPDX-License-Identifier: MIT
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { inflateSync } from 'node:zlib';
import { decodeHeic } from '../src/heic.js';
import { sniff, checkPicture, LIMITS } from '../src/sniff.js';
import { Jobs } from '../src/jobs.js';
import { takenDate } from '../src/exif.js';
import { findFaces, loadWeights } from '../src/faces.js';
import { cropRect, settle, autoCrop, turnBox, bestShape, turnedSize } from '../src/crop.js';
import { timeless } from './helpers/clock.mjs';
const F = f => new Uint8Array(readFileSync(new URL('fixtures/' + f, import.meta.url)));
const wasm = await WebAssembly.compile(readFileSync(new URL('../assets/heic.wasm', import.meta.url)));
const ref = JSON.parse(new TextDecoder().decode(F('heic_ref.json')));

test('HEIC equals the libheif result, rotation property included', async () => {
  for (const n of ['plain', 'turned']) {
    assert.equal(sniff(F(n + '.heic')).type, 'heic');
    const p = await decodeHeic(F(n + '.heic'), wasm), r = ref[n];
    assert.deepEqual([p.width, p.height], [r.w, r.h]);
    const sw = r.w / 20; let worst = 0, total = 0;
    for (let i = 0; i < r.small.length / 3; i++) for (let c = 0; c < 3; c++) {
      let s = 0; for (let y = 0; y < 20; y++) for (let x = 0; x < 20; x++) s += p.data[4 * (((i / sw | 0) * 20 + y) * p.width + (i % sw) * 20 + x) + c];
      const d = Math.abs(s / 400 - r.small[3 * i + c]); worst = Math.max(worst, d); total += d;
    }
    assert.ok(worst < 8 && total / r.small.length < 1.5, `${n}: differs by up to ${worst}`);   // edges differ a little: colour upsampling
  }
});
test('damaged HEIC files give an error, not a crash', async () => {
  const f = F('plain.heic'); let failed = 0;
  for (let k = 0; k < 60; k++) {
    const b = Uint8Array.from(k % 3 ? f : f.subarray(0, 200 + k * 180)); for (let i = 0; i < 12; i++) b[(k * 7919 + i * 104729) % b.length] ^= 1 << (i & 7);
    let r = null; try { r = await decodeHeic(b, wasm); } catch (e) { failed++; assert.ok(e instanceof Error); }
    if (r) assert.equal(r.data.length, r.width * r.height * 4);
  }
  assert.ok(failed > 5);
  assert.equal((await decodeHeic(f, wasm)).width, 320);
});
const u16 = n => [n >> 8 & 255, n & 255], u32 = n => [n >>> 24, n >> 16 & 255, n >> 8 & 255, n & 255], pad = a => Uint8Array.from([...a, ...new Array(40).fill(0)]), T = s => [...s].map(c => c.charCodeAt(0));
const png = (w, h) => pad([0x89, 0x50, 0x4E, 0x47, 13, 10, 26, 10, ...u32(13), ...T('IHDR'), ...u32(w), ...u32(h), 8, 6]);
const jpeg = (w, h) => pad([0xFF, 0xD8, 0xFF, 0xE0, ...u16(4), 0, 0, 0xFF, 0xC2, ...u16(11), 8, ...u16(h), ...u16(w), 1, 0, 0, 0]);
const webp = (w, h) => pad([...T('RIFF'), 0xFF, 0xFF, 0, 0, ...T('WEBPVP8X'), 10, 0, 0, 0, 2, 0, 0, 0, (w - 1) & 255, (w - 1) >> 8 & 255, (w - 1) >> 16, (h - 1) & 255, (h - 1) >> 8 & 255, (h - 1) >> 16]);
const heic = (w, h) => { const box = (t, ...b) => [...u32(b.length + 8), ...T(t), ...b]; return pad([...box('ftyp', ...T('heic'), 0, 0, 0, 0, ...T('mif1')), ...box('meta', 0, 0, 0, 0, ...box('iprp', ...box('ipco', ...box('ispe', 0, 0, 0, 0, ...u32(512), ...u32(512)), ...box('ispe', 0, 0, 0, 0, ...u32(w), ...u32(h)))))]); };
test('M7 the size is known before anything is decoded, and too big is refused', () => {
  for (const [n, w, h] of [['plain.png'], ['plain.webp'], ['plain.heic', 320, 200], ['dated.jpg'], ['turned.jpg'], ['face.png']]) { const p = checkPicture(F(n)); assert.ok(p.w > 50 && p.h > 50); if (w) assert.deepEqual([p.w, p.h], [w, h], n + ` ${p.w}x${p.h}`); }
  for (const make of [png, jpeg, webp, heic]) {
    const p = sniff(make(8064, 6048)); assert.deepEqual([p.w, p.h], [8064, 6048], p.type); assert.ok(checkPicture(make(8064, 6048)));      // the largest iPhone photo
    assert.throws(() => checkPicture(make(16000, 12000)), /192 megapixels/); assert.throws(() => checkPicture(make(65000, 10)), /too big/); if (make === png || make === jpeg) assert.throws(() => checkPicture(make(0, 100)), /damaged/);
  }
  assert.throws(() => checkPicture(png(0xFFFFFFFF, 0xFFFFFFFF)), /too big/); assert.ok(LIMITS.pixels * 4 <= 256e6);
  for (const t of ['GIF89a', 'BM', '<svg xmlns="http://www.w3.org/2000/svg" width="9" height="9"/>', '\x00\x00\x01\x00']) assert.throws(() => checkPicture(pad(T(t))), /cannot|can be opened here/);
  assert.throws(() => checkPicture(new Uint8Array(3)), /can be opened here/);
});
test('M7 damaged files: bounded work, never an unexpected error', () => {
  const used = () => { const { user, system } = process.cpuUsage(); return (user + system) / 1000; }, t = used(), big = new Uint8Array(20 << 20);      // the work of this process, not the time that goes by: the computer may have more to do
  for (const n of ['plain.png', 'plain.webp', 'plain.heic', 'turned.heic', 'dated.jpg']) for (let k = 0; k < 400; k++) { const b = F(n).slice(0, k % 2 ? undefined : 30 + k * 9); for (let i = 0; i < 6; i++) b[(k * 7919 + i * 131) % Math.min(b.length, 600)] ^= 1 << (k + i & 7); sniff(b); takenDate(b); }
  // 20 MB full of false beginnings of camera notes: the reviewed version tried to read a list at each of a million places
  for (let i = 0; i < big.length; i++) big[i] = [0x49, 0x49, 42, 0, 8, 0, 0, 0, 0xFF, 0xFF][i % 10]; big.set(png(300, 300)); assert.equal(takenDate(big), 0); big.set(heic(300, 300)); takenDate(big); big.set(jpeg(300, 300)); assert.equal(takenDate(big), 0);
  assert.ok(used() - t < 3000, `${used() - t} ms`);
});
test('M7 a wrong size in the header does not reach the page, and the decoder can never take more than 1 GiB', async () => {
  const f = F('plain.heic').slice(), v = new DataView(f.buffer); let n = 0; for (let i = 0; i + 16 < f.length; i++) if (String.fromCharCode(...f.subarray(i, i + 4)) === 'ispe') { v.setUint32(i + 8, 9000); v.setUint32(i + 12, 9000); n++; }
  assert.ok(n); const r = await decodeHeic(f, wasm).catch(() => null); if (r) assert.deepEqual([r.width, r.height, r.data.length], [320, 200, 256000]); assert.equal(WebAssembly.Module.imports(wasm).length, 0);
  const { exports: x } = await WebAssembly.instantiate(wasm, {}); assert.throws(() => x.memory.grow(16384), RangeError);
});
test('M7 slow jobs: ready first, one at a time, stopped when they hang, then a new worker', () => timeless(async () => {
  let made = 0, killed = 0, early = 0;
  const start = () => { made++; const w = { up: false, terminate() { killed++; w.gone = true; }, postMessage(m) { if (!w.up) early++; if (w.busy) early++; w.busy = true; if (m.rgba === 'hang') return; if (m.rgba === 'crash') { setTimeout(() => w.onerror({})); return; } setTimeout(() => { w.busy = false; w.gone || w.onmessage({ data: m.rgba === 'bad' ? { id: m.id, error: 'broken' } : { id: m.id, ok: m.rgba } }); }, 5); } };
    setTimeout(() => { w.up = true; w.onmessage({ data: { id: 0, ok: true } }); }, 20); return w; };
  const j = new Jobs(start, { ready: 200, faces: 60 }), r = await Promise.allSettled(['a', 'b', 'bad', 'hang', 'c', 'crash', 'd'].map(x => j.faces(x, 1, 1)));
  assert.deepEqual(r.map(x => x.value ?? x.reason.message), ['a', 'b', 'broken', 'This took too long and was stopped.', 'c', 'The photo could not be processed.', 'd']);
  assert.equal(early, 0, 'a job was sent before the worker was ready, or two at once'); assert.equal(made, 3); assert.equal(killed, 2);
  const never = new Jobs(() => ({ terminate() {}, postMessage() {} }), { ready: 30 }); await assert.rejects(never.faces('x', 1, 1), /too long/);
}));
test('an iPhone photo that cannot be opened: plain words on the page, and what the decoder says goes to the console', () => timeless(async () => {
  const says = error => new Jobs(() => { const w = { terminate() {}, postMessage(m) { if (error) setTimeout(() => w.onmessage({ data: { id: m.id, error } })); } }; setTimeout(() => w.onmessage({ data: { id: 0, ok: true } })); return w; }, { heic: 40 }), technical = 'HEVC: invalid bitstream: end_of_subset_one_bit must be 1';
  const warn = console.warn, heard = []; console.warn = e => heard.push(e.message);
  try {
    await assert.rejects(says(technical).heic(new Uint8Array(4)), { message: 'This iPhone photo is damaged, or of a kind that cannot be opened here.' });
    await assert.rejects(says().heic(new Uint8Array(4)), { message: 'This iPhone photo could not be opened. This took too long and was stopped.' });
  } finally { console.warn = warn; }
  assert.deepEqual(heard, [technical]);
}));
test('R7 WebP: the two places that give the size must agree', () => {
  const u32 = n => [n & 255, n >> 8 & 255, n >> 16 & 255, n >>> 24], chunk = (t, d) => [...Buffer.from(t), ...u32(d.length), ...d, ...(d.length & 1 ? [0] : [])], file = (...c) => { const b = [...Buffer.from('WEBP'), ...c.flat()]; return Uint8Array.from([...Buffer.from('RIFF'), ...u32(b.length), ...b]); };
  const x = (w, h, flags = 0) => chunk('VP8X', [flags, 0, 0, 0, ...u32(w - 1).slice(0, 3), ...u32(h - 1).slice(0, 3)]), l = (w, h) => chunk('VP8L', [0x2F, ...u32((w - 1 | h - 1 << 14) >>> 0), 0, 0, 0, 0, 0]), p = (w, h) => chunk('VP8 ', [0, 0, 0, 0x9D, 1, 0x2A, w & 255, w >> 8, h & 255, h >> 8]);
  const size = b => { const s = sniff(b); return s && [s.w, s.h]; };
  assert.deepEqual(size(file(l(48, 32))), [48, 32]); assert.deepEqual(size(file(p(48, 32), l(1, 1).slice(0, 0))), [48, 32]); assert.deepEqual(size(file(x(48, 32), p(48, 32))), [48, 32]); assert.deepEqual(size(file(x(48, 32, 2), chunk('ANIM', [0, 0, 0, 0, 0, 0]))), [48, 32]);
  for (const bad of [file(p(48, 32), x(1, 1)), file(l(48, 32), x(48, 32)), file(x(1, 1), p(16000, 16000)), file(x(48, 32), x(1, 1), p(1, 1)), file(p(4, 4), p(9000, 9000)), file(x(48, 32)), file(x(48, 32, 2), l(48, 32)), file(p(48, 32)).slice(0, -3)]) assert.equal(sniff(bad), null);      // the first is the review's file
});
test('date taken', () => {
  const want = new Date(2024, 11, 24, 18, 30, 15) / 1000;
  assert.equal(takenDate(F('plain.heic')), want); assert.equal(takenDate(F('dated.jpg')), want);
  assert.equal(takenDate(F('plain.png')), 0); assert.equal(takenDate(new Uint8Array(5)), 0);
});
test('faces: same place as the reference run of the network', () => {
  const w = loadWeights(readFileSync(new URL('../assets/yunet.bin', import.meta.url))), rgba = inflateSync(F('face.rgba.z'));
  const [f, ...more] = findFaces(rgba, 320, 320, w);
  assert.equal(more.length, 0);
  // onnxruntime with the original weights: score .938, box 112.1 39.2 55.9 70.0
  for (const [k, v, d] of [['score', 0.938, 0.02], ['x', 112.1, 2], ['y', 39.2, 2], ['w', 55.9, 2], ['h', 70, 2]]) assert.ok(Math.abs(f[k] - v) < d, `${k} ${f[k]}`);
  assert.equal(findFaces(new Uint8Array(64 * 64 * 4).fill(127), 64, 64, w).length, 0);
});
test('crop: always inside the picture, right shape', () => {
  for (const [iw, ih] of [[4000, 3000], [3000, 4000], [1000, 200], [77, 900]]) for (const [tw, th] of [[400, 300], [300, 400]]) for (const zoom of [1, 1.7, 6]) for (const cx of [-1, 0, 0.5, 2]) {
    const r = cropRect(iw, ih, tw, th, { cx, cy: cx, zoom });
    assert.ok(r.x >= -1e-6 && r.y >= -1e-6 && r.x + r.w <= iw + 1e-6 && r.y + r.h <= ih + 1e-6);
    assert.ok(Math.abs(r.w / r.h - tw / th) < 1e-9);
    const s = settle(iw, ih, tw, th, { cx, cy: cx, zoom }), q = cropRect(iw, ih, tw, th, s); assert.ok(Math.abs(q.x - r.x) < 1e-6 && Math.abs(q.y - r.y) < 1e-6);
  }
  const fit = cropRect(1000, 200, 400, 300, { fit: true }); const k = 400 / fit.w; assert.ok(Math.abs(-fit.x * k - 10) < 1e-9 && Math.abs((1000 - fit.x) * k - 390) < 1e-9 && fit.y < 0 && Math.abs(fit.w / fit.h - 4 / 3) < 1e-9);   // whole photo inside the part that the case leaves free
});
test('N1 without faces the crop is in the middle', () => { for (const [w, h] of [[1000, 4000], [3000, 4000], [4000, 1000]]) for (const f of [[400, 300], [300, 400]]) { const c = autoCrop(w, h, ...f); assert.equal(c.cx, 0.5); assert.equal(c.cy, 0.5); } });
test('automatic crop keeps faces in view', () => {
  const inView = (r, f) => f.x >= r.x && f.y >= r.y && f.x + f.w <= r.x + r.w && f.y + f.h <= r.y + r.h;
  const one = [{ x: 300, y: 200, w: 400, h: 500 }], r = cropRect(3000, 4000, 400, 300, autoCrop(3000, 4000, 400, 300, one)); assert.ok(inView(r, one[0]));
  const two = [{ x: 100, y: 900, w: 200, h: 250 }, { x: 2500, y: 1000, w: 200, h: 250 }], q = cropRect(4000, 3000, 300, 400, autoCrop(4000, 3000, 300, 400, two)); assert.ok(inView(q, two[0]) || inView(q, two[1]));
  const crowd = [{ x: 1000, y: 800, w: 300, h: 300 }, { x: 1500, y: 850, w: 300, h: 300 }], c = cropRect(4000, 3000, 300, 400, autoCrop(4000, 3000, 300, 400, crowd)); assert.ok(crowd.every(f => inView(c, f)));
  assert.equal(bestShape(4000, 3000), 'landscape'); assert.equal(bestShape(3000, 4000), 'portrait'); assert.equal(bestShape(1000, 1000), 'landscape');
});
test('face boxes turn with the picture', () => {
  const b = { x: 10, y: 20, w: 30, h: 40 };
  assert.deepEqual(turnBox(b, 100, 200, 1), { x: 140, y: 10, w: 40, h: 30 });
  let t = b, w = 100, h = 200; for (let i = 0; i < 4; i++) { t = turnBox(t, w, h, 1); [w, h] = turnedSize(w, h, 1); if (i === 1) assert.deepEqual(t, turnBox(b, 100, 200, 2)); if (i === 2) assert.deepEqual(t, turnBox(b, 100, 200, 3)); }
  assert.deepEqual(t, b);
});
