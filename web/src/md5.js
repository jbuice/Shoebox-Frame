// SPDX-License-Identifier: MIT
// MD5 (RFC 1321), needed because the chip's ROM reports MD5 sums of flash areas.
const S = [7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21], K = Int32Array.from({ length: 64 }, (_, i) => Math.floor(Math.abs(Math.sin(i + 1)) * 2 ** 32));
export function md5(bytes) {
  const n = bytes.length, len = ((n + 8 >> 6) + 1) << 6, m = new Uint8Array(len), v = new DataView(m.buffer);
  m.set(bytes); m[n] = 0x80; v.setUint32(len - 8, n * 8 >>> 0, true); v.setUint32(len - 4, Math.floor(n / 2 ** 29), true);
  let a0 = 0x67452301, b0 = 0xefcdab89 | 0, c0 = 0x98badcfe | 0, d0 = 0x10325476;
  const w = new Int32Array(m.buffer);
  for (let o = 0; o < w.length; o += 16) {
    let a = a0, b = b0, c = c0, d = d0;
    for (let i = 0; i < 64; i++) {
      const r = i >> 4;
      const f = r === 0 ? (b & c) | (~b & d) : r === 1 ? (d & b) | (~d & c) : r === 2 ? b ^ c ^ d : c ^ (b | ~d);
      const g = r === 0 ? i : r === 1 ? (5 * i + 1) & 15 : r === 2 ? (3 * i + 5) & 15 : (7 * i) & 15;
      const t = (a + f + K[i] + w[o + g]) | 0, s = S[r * 4 + (i & 3)];
      a = d; d = c; c = b; b = (b + (t << s | t >>> 32 - s)) | 0;
    }
    a0 = (a0 + a) | 0; b0 = (b0 + b) | 0; c0 = (c0 + c) | 0; d0 = (d0 + d) | 0;
  }
  return [a0, b0, c0, d0].map(x => [0, 8, 16, 24].map(s => (x >>> s & 255).toString(16).padStart(2, '0')).join('')).join('');
}
