// SPDX-License-Identifier: MIT
// From a cropped RGBA picture to the 30,000 bytes the frame shows, and back. The preview is always drawn from the packed
// bytes, so what you see is what is sent.
export const W = 400, H = 300, FRAME_BYTES = 30000;
export const BLACK = 0, WHITE = 1, YELLOW = 2, RED = 3;
// How the four inks look on this kind of panel (camera measurements published by open-picpak).
export const INK = [[18, 20, 18], [205, 206, 198], [202, 174, 62], [164, 63, 55]];

const LIN = new Float32Array(256);
for (let i = 0; i < 256; i++) { const v = i / 255; LIN[i] = v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4; }

// Light values of the inks, stretched so that the panel's black is 0 and its white is 1: the picture uses the full range
// the panel has.
const INK_LIN = INK.map(c => c.map((v, k) => (LIN[v] - LIN[INK[0][k]]) / (LIN[INK[1][k]] - LIN[INK[0][k]])));

// Work in brightness + two colour differences, so that brightness errors count more than colour errors.
const CW = 0.55;
const toOpp = (r, g, b) => { const y = 0.2126 * r + 0.7152 * g + 0.0722 * b; return [y, (r - y) * CW, (b - y) * CW * 0.5]; };
const P = INK_LIN.map(c => toOpp(...c));

// ---- nearest point inside the space of colours the four inks can mix ----
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const FACES = [[0, 1, 2, 3], [0, 1, 3, 2], [0, 2, 3, 1], [1, 2, 3, 0]].map(([a, b, c, d]) => {
  let n = cross(sub(P[b], P[a]), sub(P[c], P[a]));
  if (dot(n, sub(P[d], P[a])) > 0) n = n.map(v => -v);   // outward
  return { a: P[a], b: P[b], c: P[c], n };
});
function nearestOnTriangle(p, a, b, c) {   // Ericson, Real-Time Collision Detection
  const ab = sub(b, a), ac = sub(c, a), ap = sub(p, a), d1 = dot(ab, ap), d2 = dot(ac, ap);
  if (d1 <= 0 && d2 <= 0) return a;
  const bp = sub(p, b), d3 = dot(ab, bp), d4 = dot(ac, bp);
  if (d3 >= 0 && d4 <= d3) return b;
  const at = (o, v, t) => [o[0] + v[0] * t, o[1] + v[1] * t, o[2] + v[2] * t];
  const vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) return at(a, ab, d1 / (d1 - d3));
  const cp = sub(p, c), d5 = dot(ab, cp), d6 = dot(ac, cp);
  if (d6 >= 0 && d5 <= d6) return c;
  const vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) return at(a, ac, d2 / (d2 - d6));
  const va = d3 * d6 - d5 * d4;
  if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return at(b, sub(c, b), (d4 - d3) / (d4 - d3 + (d5 - d6)));
  const k = 1 / (va + vb + vc);
  return at(at(a, ab, vb * k), ac, vc * k);
}
export function toGamut(p) {
  let best = null, bd = Infinity;
  for (const f of FACES) {
    if (dot(f.n, sub(p, f.a)) <= 1e-9) continue;   // inside of this face
    const q = nearestOnTriangle(p, f.a, f.b, f.c), e = sub(p, q), d = dot(e, e);
    if (d < bd) { bd = d; best = q; }
  }
  return best || p;
}
// 6 bits per channel lookup table of gamut-mapped colours, filled as needed
const cache = new Map();

export const METHODS = { floyd: 'Natural', atkinson: 'Crisp', ordered: 'Fine pattern', none: 'Flat colours' };
const KERNELS = {
  floyd: [[1, 0, 7 / 16], [-1, 1, 3 / 16], [0, 1, 5 / 16], [1, 1, 1 / 16]],
  atkinson: [[1, 0, 1 / 8], [2, 0, 1 / 8], [-1, 1, 1 / 8], [0, 1, 1 / 8], [1, 1, 1 / 8], [0, 2, 1 / 8]],
};
const BAYER = (() => { let m = [[0]]; while (m.length < 8) { const n = m.length, o = [];
  for (let y = 0; y < 2 * n; y++) { o.push([]); for (let x = 0; x < 2 * n; x++) o[y].push(4 * m[y % n][x % n] + [[0, 2], [3, 1]][+(y >= n)][+(x >= n)]); } m = o; }
  return m.map(r => r.map(v => (v + 0.5) / 64)); })();

// Mixing weights of the four inks for a colour inside the gamut
const M = (() => { const a = sub(P[1], P[0]), b = sub(P[2], P[0]), c = sub(P[3], P[0]), d = dot(a, cross(b, c));
  return [cross(b, c), cross(c, a), cross(a, b)].map(r => r.map(v => v / d)); })();
function weights(q) { const v = sub(q, P[0]), w = M.map(r => Math.max(0, dot(r, v))); return [Math.max(0, 1 - w[0] - w[1] - w[2]), ...w]; }

/** Brightness, contrast, saturation: -100..100, 0 = unchanged. Changes rgba in place. */
export function adjust(rgba, { bright = 0, contrast = 0, sat = 0 } = {}) {
  if (!bright && !contrast && !sat) return rgba;
  const gamma = 2 ** (-bright / 60), k = contrast >= 0 ? 1 + contrast / 50 : 1 + contrast / 130, s = sat >= 0 ? 1 + sat / 50 : 1 + sat / 100;
  const lut = new Float32Array(256);
  for (let i = 0; i < 256; i++) lut[i] = ((i / 255) ** gamma - 0.5) * k * 255 + 127.5;
  for (let i = 0; i < rgba.length; i += 4) {
    const r = lut[rgba[i]], g = lut[rgba[i + 1]], b = lut[rgba[i + 2]], y = 0.299 * r + 0.587 * g + 0.114 * b;
    rgba[i] = y + (r - y) * s; rgba[i + 1] = y + (g - y) * s; rgba[i + 2] = y + (b - y) * s;   // Uint8ClampedArray rounds and clamps
  }
  return rgba;
}

/** RGBA (w*h) to one ink number (0..3) per pixel. */
export function dither(rgba, w, h, method = 'floyd') {
  const n = w * h, out = new Uint8Array(n), a = new Float32Array(n), b = new Float32Array(n), c = new Float32Array(n);
  for (let i = 0; i < n; i++) {
    const r = rgba[4 * i], g = rgba[4 * i + 1], bl = rgba[4 * i + 2], key = (r >> 2) << 12 | (g >> 2) << 6 | bl >> 2;
    let q = cache.get(key);
    if (!q) {
      const v = k => LIN[Math.min(255, Math.round(k * 255 / 63))];
      q = toGamut(toOpp(v(r >> 2), v(g >> 2), v(bl >> 2)));
      cache.set(key, q);
    }
    a[i] = q[0]; b[i] = q[1]; c[i] = q[2];
  }
  const nearest = (y, u, v) => {
    let best = 0, bd = Infinity;
    for (let k = 0; k < 4; k++) { const d0 = y - P[k][0], d1 = u - P[k][1], d2 = v - P[k][2], d = d0 * d0 + d1 * d1 + d2 * d2; if (d < bd) { bd = d; best = k; } }
    return best;
  };
  const kernel = KERNELS[method];
  if (method === 'ordered') {
    const order = [BLACK, RED, YELLOW, WHITE];   // dark to light
    for (let i = 0; i < n; i++) {
      const wt = weights([a[i], b[i], c[i]]), t = BAYER[(i / w | 0) & 7][i % w & 7] * (wt[0] + wt[1] + wt[2] + wt[3]);
      let sum = 0; out[i] = WHITE;
      for (const k of order) { sum += wt[k]; if (t < sum) { out[i] = k; break; } }
    }
    return out;
  }
  if (!kernel) { for (let i = 0; i < n; i++) out[i] = nearest(a[i], b[i], c[i]); return out; }
  // Error diffusion needs a run-up: with no errors carried over yet, greys would fall to the nearest ink, yellow, and leave
  // a yellow line along the edges. So it starts outside the picture, on mirrored pixels.
  const B = Math.min(12, w - 1, h - 1), pw = w + 2 * B, ph = h + B, mirror = (v, m) => (v < 0 ? -v : v >= m ? 2 * m - 2 - v : v);
  const pa = new Float32Array(pw * ph), pb = new Float32Array(pw * ph), pc = new Float32Array(pw * ph);
  for (let y = 0, m = 0; y < ph; y++) for (let x = 0; x < pw; x++, m++) { const i = mirror(y - B, h) * w + mirror(x - B, w); pa[m] = a[i]; pb[m] = b[i]; pc[m] = c[i]; }
  for (let y = 0; y < ph; y++) {
    const back = y & 1;   // every second row runs right to left, which avoids worm patterns
    for (let j = 0; j < pw; j++) {
      const x = back ? pw - 1 - j : j, i = y * pw + x, k = nearest(pa[i], pb[i], pc[i]);
      if (y >= B && x >= B && x < w + B) out[(y - B) * w + x - B] = k;
      const e0 = pa[i] - P[k][0], e1 = pb[i] - P[k][1], e2 = pc[i] - P[k][2];
      for (const [dx, dy, f] of kernel) {
        const nx = back ? x - dx : x + dx, ny = y + dy;
        if (nx < 0 || nx >= pw || ny >= ph) continue;
        const m = ny * pw + nx;
        pa[m] += e0 * f; pb[m] += e1 * f; pc[m] += e2 * f;
      }
    }
  }
  return out;
}

/** Upright size of a picture that is turned clockwise by `turns` quarter turns to fit the 400x300 panel. */
export const uprightSize = turns => (turns & 1 ? [H, W] : [W, H]);
// panel position (seen from the front, origin top left) of upright pixel x, y
function place(x, y, turns) {
  switch (turns & 3) {
    case 0: return [x, y];
    case 1: return [W - 1 - y, x];
    case 2: return [W - 1 - x, H - 1 - y];
    default: return [y, H - 1 - x];
  }
}
/** Ink numbers of the upright picture to the frame's format: 2 bits per pixel, left pixel in the top bits, bottom row first. */
export function pack(codes, turns = 0) {
  const [w, h] = uprightSize(turns), out = new Uint8Array(FRAME_BYTES);
  if (codes.length !== w * h) throw new Error('wrong picture size');
  for (let y = 0, i = 0; y < h; y++) for (let x = 0; x < w; x++, i++) {
    const [px, py] = place(x, y, turns);
    out[(H - 1 - py) * (W / 4) + (px >> 2)] |= codes[i] << (6 - 2 * (px & 3));
  }
  return out;
}
export function unpack(frame, turns = 0) {
  const [w, h] = uprightSize(turns), codes = new Uint8Array(w * h);
  for (let y = 0, i = 0; y < h; y++) for (let x = 0; x < w; x++, i++) {
    const [px, py] = place(x, y, turns);
    codes[i] = frame[(H - 1 - py) * (W / 4) + (px >> 2)] >> (6 - 2 * (px & 3)) & 3;
  }
  return codes;
}
/** Packed frame to RGBA as it looks on the panel, upright. */
export function render(frame, turns = 0) {
  const codes = unpack(frame, turns), rgba = new Uint8ClampedArray(codes.length * 4);
  for (let i = 0; i < codes.length; i++) { const c = INK[codes[i]]; rgba[4 * i] = c[0]; rgba[4 * i + 1] = c[1]; rgba[4 * i + 2] = c[2]; rgba[4 * i + 3] = 255; }
  return rgba;
}
