// SPDX-License-Identifier: MIT
// When was the photo taken? Reads the camera's notes (EXIF) at the place sniff.js found. Returns unix seconds (local time) or 0.
import { sniff } from './sniff.js';
export function takenDate(bytes, at = sniff(bytes)?.exif ?? -1) {
  if (at < 0 || at + 20 > bytes.length) return 0;
  const b = bytes.subarray(at, at + 65536), le = b[0] === 0x49 && b[1] === 0x49 && b[2] === 42 && b[3] === 0;
  return le || (b[0] === 0x4D && b[1] === 0x4D && b[2] === 0 && b[3] === 42) ? readTiff(b, le) : 0;
}
function readTiff(b, le) {
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength);
  const dir = (off, want) => {
    if (off + 2 > b.length) return {};
    const out = {}, n = Math.min(500, v.getUint16(off, le));
    for (let i = 0, e = off + 2; i < n && e + 12 <= b.length; i++, e += 12) { const tag = v.getUint16(e, le); if (want.includes(tag)) out[tag] = v.getUint32(e + 8, le); }
    return out;
  };
  const text = off => (off && off + 19 <= b.length ? String.fromCharCode(...b.subarray(off, off + 19)) : '');
  const d0 = dir(v.getUint32(4, le), [0x8769, 0x0132]), d1 = d0[0x8769] ? dir(d0[0x8769], [0x9003, 0x9004]) : {};
  for (const o of [d1[0x9003], d1[0x9004], d0[0x0132]]) {
    const m = /^(\d{4}):(\d\d):(\d\d) (\d\d):(\d\d):(\d\d)$/.exec(text(o));
    if (m && +m[1] > 1980) return Math.floor(new Date(+m[1], m[2] - 1, +m[3], +m[4], +m[5], +m[6]).getTime() / 1000);
  }
  return 0;
}
