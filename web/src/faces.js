// SPDX-License-Identifier: MIT
// Face finder: the YuNet network (weights: MIT, Copyright (c) 2020 Shiqi Yu, from OpenCV Zoo) run in plain JavaScript.
const f16 = h => { const s = h & 0x8000 ? -1 : 1, e = h >> 10 & 31, m = h & 1023; return e === 0 ? s * m * 2 ** -24 : s * (1024 + m) * 2 ** (e - 25); };
export function loadWeights(bytes) {
  const v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength), w = new Float32Array(bytes.byteLength / 2);
  for (let i = 0; i < w.length; i++) w[i] = f16(v.getUint16(2 * i, true));
  return w;
}
const T = (c, h, w) => ({ c, h, w, d: new Float32Array(c * h * w) });
const relu = t => { const d = t.d; for (let i = 0; i < d.length; i++) if (d[i] < 0) d[i] = 0; return t; };

function net(input, weights) {
  let p = 0;
  const take = n => weights.subarray(p, p += n);
  function first(x, oc) {                                   // 3x3, stride 2, padding 1
    const k = take(oc * x.c * 9), b = take(oc), o = T(oc, x.h >> 1, x.w >> 1);
    for (let c = 0; c < oc; c++) for (let y = 0; y < o.h; y++) for (let i = 0; i < o.w; i++) {
      let s = b[c];
      for (let ic = 0; ic < x.c; ic++) for (let dy = 0; dy < 3; dy++) {
        const sy = 2 * y - 1 + dy; if (sy < 0 || sy >= x.h) continue;
        for (let dx = 0; dx < 3; dx++) { const sx = 2 * i - 1 + dx; if (sx >= 0 && sx < x.w) s += k[((c * x.c + ic) * 3 + dy) * 3 + dx] * x.d[(ic * x.h + sy) * x.w + sx]; }
      }
      o.d[(c * o.h + y) * o.w + i] = s;
    }
    return o;
  }
  function point(x, oc) {                                   // 1x1
    const k = take(oc * x.c), b = take(oc), n = x.h * x.w, o = T(oc, x.h, x.w);
    for (let c = 0; c < oc; c++) {
      const od = o.d.subarray(c * n, c * n + n).fill(b[c]);
      for (let ic = 0; ic < x.c; ic++) { const f = k[c * x.c + ic], id = x.d.subarray(ic * n, ic * n + n); for (let i = 0; i < n; i++) od[i] += f * id[i]; }
    }
    return o;
  }
  function depth(x) {                                       // 3x3, one filter per channel, padding 1
    const k = take(x.c * 9), b = take(x.c), { h, w } = x, o = T(x.c, h, w);
    for (let c = 0; c < x.c; c++) {
      const [a0, a1, a2, a3, a4, a5, a6, a7, a8] = k.subarray(c * 9, c * 9 + 9), id = x.d.subarray(c * h * w, (c + 1) * h * w), od = o.d.subarray(c * h * w, (c + 1) * h * w);
      for (let y = 0; y < h; y++) for (let i = 0; i < w; i++) {
        const q = y * w + i, u = y > 0, l = i > 0, r = i < w - 1, dn = y < h - 1;
        od[q] = b[c] + a4 * id[q] + (l ? a3 * id[q - 1] : 0) + (r ? a5 * id[q + 1] : 0)
          + (u ? a1 * id[q - w] + (l ? a0 * id[q - w - 1] : 0) + (r ? a2 * id[q - w + 1] : 0) : 0)
          + (dn ? a7 * id[q + w] + (l ? a6 * id[q + w - 1] : 0) + (r ? a8 * id[q + w + 1] : 0) : 0);
      }
    }
    return o;
  }
  function pool(x) {
    const o = T(x.c, x.h >> 1, x.w >> 1);
    for (let c = 0; c < x.c; c++) for (let y = 0; y < o.h; y++) for (let i = 0; i < o.w; i++) {
      const q = (c * x.h + 2 * y) * x.w + 2 * i, d = x.d;
      o.d[(c * o.h + y) * o.w + i] = Math.max(d[q], d[q + 1], d[q + x.w], d[q + x.w + 1]);
    }
    return o;
  }
  function addUp(x, small) {                                // x + small enlarged twice
    const o = T(x.c, x.h, x.w);
    for (let c = 0; c < x.c; c++) for (let y = 0; y < x.h; y++) for (let i = 0; i < x.w; i++) {
      const q = (c * x.h + y) * x.w + i; o.d[q] = x.d[q] + small.d[(c * small.h + (y >> 1)) * small.w + (i >> 1)];
    }
    return o;
  }
  const unit = (x, oc) => relu(depth(point(x, oc))), head = (x, oc) => depth(point(x, oc));
  let x = relu(first(input, 16));
  x = pool(unit(x, 16));
  x = unit(unit(x, 16), 32);
  x = pool(unit(unit(x, 32), 64));
  const c3 = unit(unit(x, 64), 64), c4 = unit(unit(pool(c3), 64), 64), c5 = unit(unit(pool(c4), 64), 64);
  const p5 = unit(c5, 64), p4 = unit(addUp(c4, p5), 64), p3 = unit(addUp(c3, p4), 64), P = [p3, p4, p5];
  const cls = P.map(t => head(t, 1)), box = P.map(t => head(t, 4)), obj = P.map(t => head(t, 1));
  return { cls, box, obj };
}
const sig = v => 1 / (1 + Math.exp(-v));

/** rgba: w x h pixels, both multiples of 32. Returns faces as {x, y, w, h, score}, best first. */
export function findFaces(rgba, w, h, weights, minScore = 0.7) {
  const inp = T(3, h, w), n = w * h;
  for (let i = 0; i < n; i++) { inp.d[i] = rgba[4 * i + 2]; inp.d[n + i] = rgba[4 * i + 1]; inp.d[2 * n + i] = rgba[4 * i]; }   // blue, green, red
  const { cls, box, obj } = net(inp, weights), found = [];
  [8, 16, 32].forEach((s, l) => {
    const m = cls[l].w * cls[l].h, b = box[l].d;
    for (let i = 0; i < m; i++) {
      const score = Math.sqrt(sig(cls[l].d[i]) * sig(obj[l].d[i]));
      if (score < minScore) continue;
      const c = i % cls[l].w, r = i / cls[l].w | 0, bw = Math.exp(b[2 * m + i]) * s, bh = Math.exp(b[3 * m + i]) * s;
      found.push({ x: (c + b[i]) * s - bw / 2, y: (r + b[m + i]) * s - bh / 2, w: bw, h: bh, score });
    }
  });
  found.sort((a, b) => b.score - a.score);
  const keep = [];
  for (const f of found) {
    const overlaps = keep.some(k => {
      const ix = Math.min(f.x + f.w, k.x + k.w) - Math.max(f.x, k.x), iy = Math.min(f.y + f.h, k.y + k.h) - Math.max(f.y, k.y);
      return ix > 0 && iy > 0 && ix * iy > 0.3 * (f.w * f.h + k.w * k.h - ix * iy);
    });
    if (!overlaps) keep.push(f);
  }
  return keep;
}
