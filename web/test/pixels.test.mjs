// SPDX-License-Identifier: MIT
import test from 'node:test';
import assert from 'node:assert/strict';
import { W, H, FRAME_BYTES, INK, METHODS, BLACK, WHITE, YELLOW, RED, adjust, dither, pack, unpack, render, uprightSize, toGamut } from '../src/pixels.js';

const flat = (w, h, c) => { const a = new Uint8ClampedArray(w * h * 4); for (let i = 0; i < w * h; i++) a.set([...c, 255], 4 * i); return a; };
const share = codes => { const n = [0, 0, 0, 0]; for (const c of codes) n[c]++; return n.map(v => v / codes.length); };

test('frame format: 2 bits per pixel, left pixel in the top bits, bottom row first', () => {
  const c = new Uint8Array(W * H).fill(WHITE);
  c[0] = RED; c[1] = YELLOW; c[2] = BLACK;              // top left corner
  c[W * H - 1] = BLACK;                                 // bottom right corner
  const f = pack(c);
  assert.equal(f.length, FRAME_BYTES);
  assert.equal(f[(H - 1) * 100], 0b11100001);           // top row is stored last
  assert.equal(f[99], 0b01010100);
  assert.equal(f[0], 0x55);
});

test('turned pictures land where a turned frame shows them', () => {
  // reference: turn the upright picture clockwise by hand, then pack it unturned
  for (const turns of [0, 1, 2, 3]) {
    let [w, h] = uprightSize(turns), c = Uint8Array.from({ length: w * h }, (_, i) => (i * 7 + (i >> 5)) & 3);
    const f = pack(c, turns);
    assert.deepEqual(unpack(f, turns), c);
    for (let t = 0; t < turns; t++) {
      const n = new Uint8Array(w * h);
      for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) n[x * h + (h - 1 - y)] = c[y * w + x];
      c = n; [w, h] = [h, w];
    }
    assert.deepEqual([w, h], [W, H]);
    assert.deepEqual(pack(c, 0), f);
  }
  assert.throws(() => pack(new Uint8Array(10)));
});

test('pure ink colours stay pure with every method', () => {
  for (const m of Object.keys(METHODS)) INK.forEach((c, k) => {
    const s = share(dither(flat(64, 64, k === BLACK ? [0, 0, 0] : k === WHITE ? [255, 255, 255] : c), 64, 64, m));
    if (k === BLACK || k === WHITE) assert.equal(s[k], 1, `${m} ink ${k}`);
    else assert.ok(s[k] > 0.5, `${m} ink ${k}: ${s}`);
  });
});

test('average brightness is kept for greys', () => {
  const lin = v => (v / 255 <= 0.04045 ? v / 255 / 12.92 : ((v / 255 + 0.055) / 1.055) ** 2.4);
  for (const m of ['floyd', 'ordered']) for (const v of [60, 128, 200]) {
    const s = share(dither(flat(128, 128, [v, v, v]), 128, 128, m));
    // light of the inks relative to the panel's black and white
    const L = INK.map(c => 0.2126 * lin(c[0]) + 0.7152 * lin(c[1]) + 0.0722 * lin(c[2])), y = s.reduce((a, p, i) => a + p * (L[i] - L[0]) / (L[1] - L[0]), 0);
    assert.ok(Math.abs(y - lin(v)) < 0.03, `${m} ${v}: ${y.toFixed(3)} instead of ${lin(v).toFixed(3)}`);
  }
});

test('impossible colours (blue, green) do not leave streaks', () => {
  for (const c of [[0, 0, 255], [0, 255, 0], [0, 255, 255], [255, 0, 255]]) {
    const w = 120, h = 120, codes = dither(flat(w, h, c), w, h, 'floyd');
    const half = r => share(codes.subarray(r * w * 40, (r + 1) * w * 40)), a = half(0), b = half(2);
    a.forEach((v, k) => assert.ok(Math.abs(v - b[k]) < 0.05, `${c}: top ${a} bottom ${b}`));
  }
  const p = [0.5, 0, 0]; assert.deepEqual(toGamut(p), p);
});

test('no line of another colour along the edges', () => {
  for (const m of ['floyd', 'atkinson']) {
    const w = 200, h = 150, c = dither(flat(w, h, [120, 120, 120]), w, h, m), col = (x0, x1, y0, y1) => { let n = 0; for (let y = y0; y < y1; y++) for (let x = x0; x < x1; x++) n += c[y * w + x] >= YELLOW; return n / ((x1 - x0) * (y1 - y0)); };
    for (const [n, v] of Object.entries({ top: col(0, w, 0, 2), bottom: col(0, w, h - 2, h), left: col(0, 2, 0, h), right: col(w - 2, w, 0, h) })) assert.ok(v < col(20, w - 20, 20, h - 20) + 0.12, `${m} ${n}: ${v}`);
  }
});

test('sliders', () => {
  const g = [100, 120, 140], one = o => [...adjust(flat(1, 1, g), o).subarray(0, 3)], sum = a => a[0] + a[1] + a[2];
  assert.deepEqual(one({}), g);
  assert.ok(sum(one({ bright: 50 })) > sum(g) && sum(one({ bright: -50 })) < sum(g));
  const grey = one({ sat: -100 }); assert.ok(Math.max(...grey) - Math.min(...grey) <= 1);
  assert.ok(one({ sat: 60 })[2] - one({ sat: 60 })[0] > 40);
  const c = [...adjust(Uint8ClampedArray.of(40, 40, 40, 255, 220, 220, 220, 255), { contrast: 50 })]; assert.ok(c[0] < 40 && c[4] > 220);
});

test('the preview is drawn from the packed bytes', () => {
  const c = Uint8Array.from({ length: W * H }, (_, i) => i & 3), rgba = render(pack(c, 1), 1);
  for (const i of [0, 1, 2, 3, 5000, W * H - 1]) assert.deepEqual([...rgba.subarray(4 * i, 4 * i + 4)], [...INK[c[i]], 255]);
});
