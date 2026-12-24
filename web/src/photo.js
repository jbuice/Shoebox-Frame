// SPDX-License-Identifier: MIT
// One photo in the queue: loading, cropping, and turning it into the frame's 30,000 bytes.
import { INK, adjust, dither, pack, uprightSize, FRAME_BYTES, BLACK, WHITE, YELLOW, RED } from './pixels.js';
import { autoCrop, bestShape, cropRect, turnBox, turnedSize } from './crop.js';
import { checkPicture, LIMITS } from './sniff.js';
import { takenDate } from './exif.js';

export const BORDERS = [['White', WHITE], ['Black', BLACK], ['Yellow', YELLOW], ['Red', RED]];
export const LOOK = { bright: 0, contrast: 0, sat: 0, method: 'floyd' };
const KEEP = 2400;           // longest side kept in memory; enough for a 5x zoom

// Memory, in bytes. A photo in the list is kept as a reduced JPEG file (1 to 3 MB), with the picture on its card and, while it is worked on, unpacked.
// Opening one takes much more for a moment: the file up to three times, and so many bytes for every pixel, measured with all processes of the browser together,
// with several of the largest photos one after the other: 12 for the worst JPEG and PNG files (progressive, 16 bit), 17 for iPhone photos, whose decoder
// alone takes 11. `kept` is enough for a full frame of 404 photos, `all` for the largest iPhone photo beside them.
export const ROOM = { photos: 404, kept: 1.2e9, all: 2.2e9 };
export class NoRoom extends Error { constructor() { super('There is no room for more photos in this list.'); } }
const held = p => p.blob.size + 4 * 400 * 300 + FRAME_BYTES + (p.src ? 4 * p.w * p.h : 0), effort = (file, k) => 3 * file.size + (k ? k.w * k.h * (k.type === 'heic' ? 17 : 12) + 4 * KEEP * KEEP : 0);
/** Throws unless one more photo to keep, and so many bytes of work for a moment, fit beside the photos in the list. */
export function checkRoom(list, more, work = 0) { const kept = list.reduce((n, p) => n + held(p), more ? held(more) : 0); if (!(kept <= ROOM.kept && kept + work <= ROOM.all)) throw new NoRoom(); }

const canvas = (w, h) => { const c = document.createElement('canvas'); c.width = w; c.height = h; return c; };

/** What the browser does by itself, reading a file and unpacking a picture, cannot be stopped, but waiting for it can. What nobody waits for any more still
 *  takes memory, so nothing else is begun before it has ended. */
let running = null; const LATE = { late: true };
const within = (p, ms, e) => { let t; return Promise.race([p, new Promise((_, no) => { t = setTimeout(() => no(e()), ms); })]).finally(() => clearTimeout(t)); };
async function alone(begin, ms, late, drop = () => {}) {
  if (running) await within(running, ms, () => Object.assign(new Error('The browser is still busy with an earlier photo. Please try again in a minute.'), LATE));
  const p = begin(), end = running = p.then(v => { if (end.late) drop(v); }, () => {}).finally(() => { if (running === end) running = null; });
  return within(p, ms, () => { end.late = true; return Object.assign(new Error(late), LATE); });
}
const decode = (blob, options) => alone(() => createImageBitmap(blob, options), 30000, 'Opening this photo took too long.', b => b.close());
/** Memory that is not used any more is given back whenever the browser gets round to it, perhaps after the next photo has taken its own. Big pieces go at once. */
const release = a => { try { a.buffer.transfer(0); } catch { /* older browsers cannot do that */ } };

const UNREAD = 'This cannot be read. If it is a folder, open it and add the photos in it. If it is a photo in your cloud, let it be downloaded first.';
/** Reads an image file. `jobs` runs slow work: jobs.heic(bytes), jobs.faces(rgba, w, h). `list`: the photos it has to find room beside. */
export async function loadPhoto(file, jobs, list) {
  if (file.size > LIMITS.bytes) throw new Error('This file is too big to be a photo.'); checkRoom(list, null, effort(file));
  const bytes = new Uint8Array(await alone(() => file.arrayBuffer().catch(e => { console.warn(e); throw new Error(UNREAD); }), 60000, 'Reading this file took too long.')), kind = checkPicture(bytes); checkRoom(list, null, effort(file, kind));
  const taken = takenDate(bytes, kind.exif) || Math.floor((file.lastModified || 0) / 1000); let src;
  if (kind.type === 'heic') {
    const p = await jobs.heic(bytes);
    src = await createImageBitmap(new ImageData(p.data, p.width, p.height)); release(p.data);
  } else {
    const blob = new Blob([bytes], { type: 'image/' + kind.type }); release(bytes);
    try { src = await decode(blob, { imageOrientation: 'from-image' }); }
    catch (e) { throw e.late ? e : new Error('This photo is damaged and cannot be opened.'); }
    // The size that was checked before is the size that came out, perhaps turned; anything else is not what it claims to be.
    if (!(src.width === kind.w && src.height === kind.h) && !(src.width === kind.h && src.height === kind.w)) { src.close(); throw new Error('This photo is damaged and cannot be opened.'); }
  }
  const k = Math.min(1, KEEP / Math.max(src.width, src.height)), w = Math.max(1, Math.round(src.width * k)), h = Math.max(1, Math.round(src.height * k));
  const c = canvas(w, h), g = c.getContext('2d');
  g.fillStyle = '#fff'; g.fillRect(0, 0, w, h);             // transparent pictures get a white background
  g.imageSmoothingQuality = 'high'; g.drawImage(src, 0, 0, w, h); src.close();
  const blob = await new Promise(r => c.toBlob(r, 'image/jpeg', 0.95)); if (!blob) throw new Error('There is not enough memory for this photo.');
  const p = { name: file.name.replace(/\.[^.]*$/, ''), taken, src: null, blob, w, h, faces: [], rot: 0, border: WHITE, look: { ...LOOK } };
  try { checkRoom(list, p); p.faces = await findFacesIn(c, jobs).catch(() => []); /* cropping works without faces */ } finally { c.width = c.height = 0; }
  p.shape = bestShape(w, h);
  recrop(p);
  return p;
}
/** Decoded photos need up to 23 MB each, so only the one being worked on stays decoded. */
export async function thaw(p) { p.src ??= await decode(p.blob); }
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
/** The same upright picture, made for the other side of the frame: every dot goes to the opposite place. Four of them are in a byte, the first one in its top bits. */
export const turnOver = frame => frame.map((_, i) => { const b = frame[frame.length - 1 - i]; return b << 6 & 192 | b << 2 & 48 | b >> 2 & 12 | b >> 6; });
