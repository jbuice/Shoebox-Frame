// SPDX-License-Identifier: MIT
// Crop geometry. A crop is a centre (0..1 of the turned picture) and a zoom (1 = just fills the frame).
/** The case covers about this many screen pixels at every edge (8 to 11, measured on a photo of the test frame). */
export const EDGE = 10;

export function turnedSize(w, h, rot) { return rot & 1 ? [h, w] : [w, h]; }

/** Rectangle of the turned picture (iw x ih) that is visible in a frame with aspect tw:th. */
export function cropRect(iw, ih, tw, th, { cx = 0.5, cy = 0.5, zoom = 1, fit = false } = {}) {
  const s = fit ? Math.max(iw / (tw - 2 * EDGE), ih / (th - 2 * EDGE)) : Math.min(iw / tw, ih / th);   // picture pixels per frame pixel at zoom 1
  const w = tw * s / zoom, h = th * s / zoom;
  const clamp = (c, len, full) => (len >= full ? (full - len) / 2 : Math.min(Math.max(c * full - len / 2, 0), full - len));
  return { x: clamp(cx, w, iw), y: clamp(cy, h, ih), w, h };
}
/** The centre after limiting the crop to the picture, so that dragging back responds at once. */
export function settle(iw, ih, tw, th, crop) {
  const r = cropRect(iw, ih, tw, th, crop);
  return { ...crop, cx: (r.x + r.w / 2) / iw, cy: (r.y + r.h / 2) / ih };
}

/** Faces ({x,y,w,h,score}, pixels) from the original picture into the turned one. */
export function turnBox(b, w, h, rot) {
  switch (rot & 3) {
    case 0: return { ...b };
    case 1: return { ...b, x: h - b.y - b.h, y: b.x, w: b.h, h: b.w };
    case 2: return { ...b, x: w - b.x - b.w, y: h - b.y - b.h };
    default: return { ...b, x: b.y, y: w - b.x - b.w, w: b.h, h: b.w };
  }
}

/** Fill-the-frame crop. With faces: all of them in view if possible, otherwise the biggest ones; heads slightly above the middle. */
export function autoCrop(iw, ih, tw, th, faces = []) {
  const crop = { cx: 0.5, cy: 0.5, zoom: 1, fit: false };
  if (!faces.length) {
    // People and things mostly stand in the upper part of tall pictures.
    if (ih / iw > th / tw * 1.15) crop.cy = 0.42;
    return settle(iw, ih, tw, th, crop);
  }
  const { w, h } = cropRect(iw, ih, tw, th, crop);
  const big = Math.max(...faces.map(f => f.w * f.h));
  const list = faces.filter(f => f.w * f.h > big * 0.12).sort((a, b) => b.w * b.h - a.w * a.h);   // ignore people far behind
  const grow = f => ({ x0: f.x - f.w * 0.35, x1: f.x + f.w * 1.35, y0: f.y - f.h * 0.6, y1: f.y + f.h * 1.35 });   // hair and chin
  let box = null;
  for (const f of list) {
    const g = grow(f);
    const u = box ? { x0: Math.min(box.x0, g.x0), x1: Math.max(box.x1, g.x1), y0: Math.min(box.y0, g.y0), y1: Math.max(box.y1, g.y1) } : g;
    if (box && (u.x1 - u.x0 > w || u.y1 - u.y0 > h)) continue;
    box = u;
  }
  crop.cx = (box.x0 + box.x1) / 2 / iw;
  const mid = (box.y0 + box.y1) / 2, room = Math.max(0, h - (box.y1 - box.y0));
  crop.cy = (mid + room * 0.12) / ih;
  return settle(iw, ih, tw, th, crop);
}

/** Landscape or portrait frame for this picture? */
export function bestShape(iw, ih) { return ih > iw * 1.02 ? 'portrait' : 'landscape'; }
