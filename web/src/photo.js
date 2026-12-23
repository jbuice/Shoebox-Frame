// SPDX-License-Identifier: MIT
// One photo in the queue: loading, cropping, and turning it into the frame's 30,000 bytes.
import { INK, adjust, dither, pack, uprightSize, BLACK, WHITE, YELLOW, RED } from './pixels.js';
import { autoCrop, bestShape, cropRect, turnBox, turnedSize } from './crop.js';
import { checkPicture, LIMITS } from './sniff.js';
import { takenDate } from './exif.js';

export const BORDERS = [['White', WHITE], ['Black', BLACK], ['Yellow', YELLOW], ['Red', RED]];
export const LOOK = { bright: 0, contrast: 0, sat: 0, method: 'floyd' };
const KEEP = 2400;           // longest side kept in memory; enough for a 5x zoom

const canvas = (w, h) => { const c = document.createElement('canvas'); c.width = w; c.height = h; return c; };

/** The browser's own decoder cannot be stopped, but waiting for it can. What nobody waits for any more still takes memory, so nothing
 *  else is decoded before it has ended. */
let running = null; const LATE = { late: true };
const within = (p, ms, e) => { let t; return Promise.race([p, new Promise((_, no) => { t = setTimeout(() => no(e()), ms); })]).finally(() => clearTimeout(t)); };
async function decode(blob, options, ms = 30000) {
  if (running) await within(running, ms, () => new Error('The browser is still busy with an earlier photo. Reload this page and try again without that one.'));
  const p = createImageBitmap(blob, options), end = running = p.then(b => { if (end.late) b.close(); }, () => {}).finally(() => { if (running === end) running = null; });
  return within(p, ms, () => { end.late = true; return Object.assign(new Error('Opening this photo took too long.'), LATE); });
}

/** Reads an image file. `jobs` runs slow work: jobs.heic(bytes), jobs.faces(rgba, w, h). */
export async function loadPhoto(file, jobs) {
  if (file.size > LIMITS.bytes) throw new Error('This file is too big to be a photo.');
  const bytes = new Uint8Array(await file.arrayBuffer()), kind = checkPicture(bytes);
  let src;
  if (kind.type === 'heic') {
    const p = await jobs.heic(bytes.slice());
    src = await createImageBitmap(new ImageData(p.data, p.width, p.height));
  } else {
    try { src = await decode(new Blob([bytes], { type: 'image/' + kind.type }), { imageOrientation: 'from-image' }); }
    catch (e) { throw e.late || /still busy/.test(e.message) ? e : new Error('This photo is damaged and cannot be opened.'); }
    // The size that was checked before is the size that came out, perhaps turned; anything else is not what it claims to be.
    if (!(src.width === kind.w && src.height === kind.h) && !(src.width === kind.h && src.height === kind.w)) { src.close(); throw new Error('This photo is damaged and cannot be opened.'); }
  }
  const k = Math.min(1, KEEP / Math.max(src.width, src.height)), w = Math.max(1, Math.round(src.width * k)), h = Math.max(1, Math.round(src.height * k));
  const c = canvas(w, h), g = c.getContext('2d');
  g.fillStyle = '#fff'; g.fillRect(0, 0, w, h);             // transparent pictures get a white background
  g.imageSmoothingQuality = 'high'; g.drawImage(src, 0, 0, w, h); src.close();
  const blob = await new Promise(r => c.toBlob(r, 'image/jpeg', 0.95)); if (!blob) throw new Error('There is not enough memory for this photo.');
  const p = { name: file.name.replace(/\.[^.]*$/, ''), taken: takenDate(bytes, kind.exif) || Math.floor((file.lastModified || 0) / 1000), src: null, blob, w, h, faces: [], rot: 0, border: WHITE, look: { ...LOOK } };
  try { p.faces = await findFacesIn(c, jobs); } catch { /* cropping works without faces */ }
  p.shape = bestShape(w, h);
  recrop(p);
  return p;
}
/** Decoded photos need up to 20 MB each, so only those being worked on stay decoded. */
export async function thaw(p) { if (!p.src) { const b = await createImageBitmap(p.blob); if (p.src) b.close(); else p.src = b; } }
export function freeze(p) { p.src?.close(); p.src = null; }

async function findFacesIn(c, jobs) {
  const k = 640 / Math.max(c.width, c.height), w = Math.round(c.width * k), h = Math.round(c.height * k), W = Math.ceil(w / 32) * 32, H = Math.ceil(h / 32) * 32;
  const s = canvas(W, H), g = s.getContext('2d', { willReadFrequently: true });
  g.imageSmoothingQuality = 'high'; g.drawImage(c, 0, 0, w, h);
  return (await jobs.faces(g.getImageData(0, 0, W, H).data, W, H)).map(f => ({ x: f.x / k, y: f.y / k, w: f.w / k, h: f.h / k, score: f.score }));
}

export const photoSize = p => turnedSize(p.w, p.h, p.rot);
export const frameSize = p => (p.shape === 'portrait' ? [300, 400] : [400, 300]);
/** Back to the automatic crop. */
export function recrop(p) { p.crop = autoCrop(...photoSize(p), ...frameSize(p), p.faces.map(f => turnBox(f, p.w, p.h, p.rot))); }
export function rotate(p) { p.rot = (p.rot + 1) & 3; p.shape = bestShape(...photoSize(p)); const fit = p.crop.fit; recrop(p); p.crop.fit = fit; }

let work;
/** The exact bytes for the frame. `portraitTurns`: 1 or 3, which side of a standing frame is up. */
export function compose(p, portraitTurns = 1) {
  const turns = p.shape === 'portrait' ? portraitTurns : 0, [w, h] = uprightSize(turns), [iw, ih] = photoSize(p), r = cropRect(iw, ih, w, h, p.crop), s = w / r.w;
  work ??= canvas(1, 1); work.width = w; work.height = h;
  const g = work.getContext('2d', { willReadFrequently: true });
  g.fillStyle = `rgb(${INK[p.border]})`; g.fillRect(0, 0, w, h);
  g.imageSmoothingQuality = 'high';
  // Twice: resizing mixes the outermost pixels with whatever lies behind, and that should be the photo itself.
  for (const more of [3, 0]) {
    const kx = 1 + 2 * more / (iw * s), ky = 1 + 2 * more / (ih * s);
    g.setTransform(s * kx, 0, 0, s * ky, -r.x * s - more, -r.y * s - more);
    if (p.rot === 1) g.transform(0, 1, -1, 0, iw, 0);
    if (p.rot === 2) g.transform(-1, 0, 0, -1, iw, ih);
    if (p.rot === 3) g.transform(0, -1, 1, 0, 0, ih);
    g.drawImage(p.src, 0, 0);
  }
  const codes = dither(adjust(g.getImageData(0, 0, w, h).data, p.look), w, h, p.look.method);
  if (p.crop.fit) {                                          // the border is one solid colour
    const x0 = Math.round(-r.x * s), x1 = Math.round((iw - r.x) * s), y0 = Math.round(-r.y * s), y1 = Math.round((ih - r.y) * s);
    for (let y = 0, i = 0; y < h; y++) for (let x = 0; x < w; x++, i++) if (x < x0 || x >= x1 || y < y0 || y >= y1) codes[i] = p.border;
  }
  return { frame: pack(codes, turns), turns };
}
