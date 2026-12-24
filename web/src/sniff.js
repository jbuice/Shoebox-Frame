// SPDX-License-Identifier: MIT
// What kind of picture is it, and how big, before anything is decoded: a small file can unpack to gigabytes.
// Only the four formats the page promises; everything is read within bounds.
export const LIMITS = { bytes: 150e6, side: 20000, pixels: 64e6, heicPixels: 50e6 };
const tag = (b, o, n = 4) => String.fromCharCode(...b.subarray(o, o + n)), view = b => new DataView(b.buffer, b.byteOffset, b.byteLength);

function* boxes(b, from, to) {   // the box structure of HEIC files
  const v = view(b); let count = 0;
  for (let o = from; o + 8 <= to && count++ < 5000;) {
    let n = v.getUint32(o), h = 8; if (n === 1 && o + 16 <= to) { n = v.getUint32(o + 8) * 2 ** 32 + v.getUint32(o + 12); h = 16; } else if (n === 0) n = to - o;
    if (n < h || o + n > to) return;
    yield { type: tag(b, o + 4), from: o + h, to: o + n }; o += n;
  }
}
const inside = (b, box, type, skip = 0) => [...boxes(b, box.from + skip, box.to)].filter(x => x.type === type);
function heicSize(b) {
  let best = null; const v = view(b);
  for (const meta of inside(b, { from: 0, to: b.length }, 'meta')) for (const iprp of inside(b, meta, 'iprp', 4)) for (const ipco of inside(b, iprp, 'ipco')) for (const p of inside(b, ipco, 'ispe'))
    if (p.to - p.from >= 12) { const w = v.getUint32(p.from + 4), h = v.getUint32(p.from + 8); if (!best || w * h > best.w * best.h) best = { w, h }; }
  return best;
}
/** JPEG segments before the picture data: [marker, from, to] */
function* segments(b) {
  for (let o = 2, count = 0; o + 4 <= b.length && count++ < 2000;) {
    if (b[o] !== 0xFF) return; const m = b[o + 1]; if (m === 0xFF) { o++; continue; } if (m === 0xD9 || m === 0xDA) return;
    if (m === 1 || (m >= 0xD0 && m <= 0xD8)) { o += 2; continue; }
    const n = b[o + 2] << 8 | b[o + 3]; if (n < 2 || o + 2 + n > b.length) return; yield [m, o + 4, o + 2 + n]; o += 2 + n;
  }
}
/** { type, w, h, exif: position of the camera's notes or -1 }, or null for anything else */
export function sniff(b) {
  if (b.length < 30) return null; const v = view(b);
  if (b[0] === 0xFF && b[1] === 0xD8) {
    let size = null, exif = -1;
    for (const [m, from, to] of segments(b)) {
      if (m >= 0xC0 && m <= 0xCF && m !== 0xC4 && m !== 0xC8 && m !== 0xCC && to - from >= 6) size ??= { h: v.getUint16(from + 1), w: v.getUint16(from + 3) };
      if (m === 0xE1 && exif < 0 && tag(b, from, 6) === 'Exif\0\0') exif = from + 6;
    }
    return size && { type: 'jpeg', ...size, exif };
  }
  if (tag(b, 0, 8) === '\x89PNG\r\n\x1a\n' && tag(b, 12) === 'IHDR') {
    let exif = -1; for (let o = 8, count = 0; o + 12 <= b.length && count++ < 10000;) { const n = v.getUint32(o); if (o + 12 + n > b.length) break; if (tag(b, o + 4) === 'eXIf') { exif = o + 8; break; } o += 12 + n; }
    return { type: 'png', w: v.getUint32(16), h: v.getUint32(20), exif };
  }
  if (tag(b, 0) === 'RIFF' && tag(b, 8) === 'WEBP') {
    // Two places can give the size: the header of an extended file and the picture itself. Both are read, whatever comes first or last,
    // and they have to agree. A second header, or one that is not at the beginning, is an error.
    let sheet = null, size = null, exif = -1, animated = false; const end = Math.min(b.length, 8 + v.getUint32(4, true));
    for (let o = 12, count = 0; o + 8 <= end && count++ < 1000;) {
      const t = tag(b, o), n = v.getUint32(o + 4, true), d = o + 8; if (d + n > end) return null; let now = null;
      if (t === 'VP8X') { if (o !== 12 || n < 10) return null; animated = !!(b[d] & 2); sheet = { w: 1 + (b[d + 4] | b[d + 5] << 8 | b[d + 6] << 16), h: 1 + (b[d + 7] | b[d + 8] << 8 | b[d + 9] << 16) }; }
      if (t === 'VP8 ' && n >= 10) now = { w: v.getUint16(d + 6, true) & 0x3FFF, h: v.getUint16(d + 8, true) & 0x3FFF };
      if (t === 'VP8L' && n >= 5) { const x = v.getUint32(d + 1, true); now = { w: 1 + (x & 0x3FFF), h: 1 + (x >>> 14 & 0x3FFF) }; }
      if (now) { if (size || animated) return null; size = now; }
      if (t === 'EXIF' && exif < 0) exif = tag(b, d, 6) === 'Exif\0\0' ? d + 6 : d;
      o = d + n + (n & 1);
    }
    if (sheet && size && (sheet.w !== size.w || sheet.h !== size.h)) return null;
    size = animated ? sheet : size; return size && { type: 'webp', ...size, exif };
  }
  if (tag(b, 4) === 'ftyp') {
    // AVIF comes in the same boxes, with a kind of picture in them that cannot be opened here, and most of those files say mif1 as well
    const n = Math.min(b.length, v.getUint32(0), 128), brands = []; for (let o = 8; o + 4 <= n; o += 4) if (o !== 12) brands.push(tag(b, o));
    const is = re => brands.some(t => re.test(t)), avif = /^avi[fs]$/, ok = !avif.test(brands[0]) && (is(/^(hei|hev)[cxms]$/) || (is(/^m[is]f1$/) && !is(avif)));
    const size = ok && heicSize(b); if (!size) return null;
    let exif = -1;                                        // the notes are stored somewhere in the file; look for their beginning, once
    for (let o = b.indexOf(0x45, 16); o >= 0 && o + 16 < b.length; o = b.indexOf(0x45, o + 1)) if (b[o + 1] === 0x78 && b[o + 2] === 0x69 && b[o + 3] === 0x66 && !b[o + 4] && !b[o + 5] && (b[o + 6] === 0x49 && b[o + 8] === 42 || b[o + 6] === 0x4D && b[o + 9] === 42)) { exif = o + 6; break; }
    return { type: 'heic', ...size, exif };
  }
  return null;
}
/** Throws a readable message if this must not be decoded. */
export function checkPicture(b) {
  const p = sniff(b); if (!p) throw new Error('This file is not a photo that can be opened here (JPEG, PNG, WebP or HEIC).');
  if (!p.w || !p.h) throw new Error('This photo is damaged.');
  // The numbers say why: which of the two limits it is, and a photo just above one is not called as big as the limit.
  const max = p.type === 'heic' ? LIMITS.heicPixels : LIMITS.pixels, long = Math.max(p.w, p.h) > LIMITS.side, why = long ? ['', `${LIMITS.side} pixels on each side`] : [`, ${Math.ceil(p.w * p.h / 1e5) / 10} megapixels`, `${max / 1e6} megapixels`];
  if (long || p.w * p.h > max) throw new Error(`This photo is too big (${p.w} × ${p.h}${why[0]}). Up to ${why[1]} are possible; please make it smaller first.`);
  return p;
}
