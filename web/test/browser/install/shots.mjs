// SPDX-License-Identifier: MIT
// The pictures of the installer page in the documents, each screen as a person gets to it, with simulated frames: node web/test/browser/install/shots.mjs docs/screenshots [name...]
import { writeFileSync } from 'node:fs';
import { crc32, deflateSync, inflateSync } from 'node:zlib';
import { A, World, fresh, nameOf, stockImage, withShoebox } from './world.mjs';
const [, , dir, ...some] = process.argv, copy = stockImage(), mine = { copy, files: [[nameOf(A, copy), copy]] }, sleep = ms => new Promise(r => setTimeout(r, ms));
const FILES = { welcome: '01_welcome', work: '07_work', save: '08_save', sure: '10_sure', done: '11_done', ready: '13_ready', 'sure-back': '18_sure_back', trouble: '51_trouble_back' };
const left = new Set(some.length ? some : Object.keys(FILES)); let failed = 0;
/** The same picture with 256 colours, as a PNG again: a third of the size. Rare shades at the edges of letters become the nearest one of the frequent shades. */
function small(png) {
  let w, h, n, o = 8; const parts = []; while (o < png.length) { const len = png.readUInt32BE(o), d = png.subarray(o + 8, o + 8 + len), t = png.toString('latin1', o + 4, o + 8); if (t === 'IHDR') [w, h, n] = [d.readUInt32BE(0), d.readUInt32BE(4), d[9] === 6 ? 4 : 3]; if (t === 'IDAT') parts.push(d); o += 12 + len; }
  const raw = inflateSync(Buffer.concat(parts)), row = w * n, px = Buffer.alloc(row * h), count = new Map(), key = i => px.readUIntBE(i, 3);
  for (let y = 0; y < h; y++) for (let x = 0, f = raw[y * (row + 1)]; x < row; x++) {
    const i = y * row + x, a = x < n ? 0 : px[i - n], b = y ? px[i - row] : 0, c = x < n || !y ? 0 : px[i - row - n], p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c);
    px[i] = raw[i + y + 1] + [0, a, b, (a + b) >> 1, pa <= pb && pa <= pc ? a : pb <= pc ? b : c][f];
  }
  for (let i = 0; i < px.length; i += n) count.set(key(i), (count.get(key(i)) || 0) + 1);
  const colours = [...count].sort((a, b) => b[1] - a[1]).slice(0, 256).map(c => c[0]), far = (a, b) => ((a >> 16) - (b >> 16)) ** 2 + ((a >> 8 & 255) - (b >> 8 & 255)) ** 2 + ((a & 255) - (b & 255)) ** 2;
  const near = new Map([...count.keys()].map(k => { let best = 0; colours.forEach((c, i) => { if (far(k, c) < far(k, colours[best])) best = i; }); return [k, best]; })), out = Buffer.alloc((w + 1) * h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) out[y * (w + 1) + 1 + x] = near.get(key(y * row + x * n));
  const chunk = (type, data) => { const b = Buffer.concat([Buffer.alloc(4), Buffer.from(type, 'latin1'), data, Buffer.alloc(4)]); b.writeUInt32BE(data.length, 0); b.writeUInt32BE(crc32(b.subarray(4, -4)), b.length - 4); return b; }, head = Buffer.alloc(13); head.writeUInt32BE(w, 0); head.writeUInt32BE(h, 4); head.set([8, 3], 8);
  const palette = Buffer.alloc(3 * colours.length); colours.forEach((c, i) => palette.writeUIntBE(c, 3 * i, 3)); return Buffer.concat([png.subarray(0, 8), chunk('IHDR', head), chunk('PLTE', palette), chunk('IDAT', deflateSync(out, { level: 9 })), chunk('IEND', Buffer.alloc(0))]);
}
/** Follows the page until this screen, and takes a picture of each screen on the way that there is none of yet. */
async function way(frame, end, { other, ...more }) {
  const w = await World.make([frame], { view: { width: 1000, height: 760 }, ...more }); try {
    w.event = async ({ id, title }) => {
      if (!left.has(id) || (id === 'work' && !/Reading/.test(title))) return; if (id === 'work') await sleep(2500);
      left.delete(id); await w.page.evaluate(() => scrollTo(0, 0)); writeFileSync(`${dir}/install_${FILES[id]}.png`, small(await w.page.screenshot({ fullPage: true }))); console.log(id.padEnd(12), title);
    };
    await w.follow(end, { other });
  } catch (e) { failed++; console.log(`FAILED on the way to ${end}: ${e.message.slice(0, 500)}`); } finally { await w.close(); }
}
await way(fresh(), 'done', { copy, fw: { fw: '1.7.0' } });
await way(fresh(), 'ready', { copy, fw: { fw: '1.7.0' }, other: { done: 'One more step', gift: 'It is for someone else: do this step now' } });
await way(withShoebox(copy, { fw: '1.7.0' }), 'bye', { ...mine, fw: { fw: '1.7.0' }, other: { newest: 'Bring the original' } });
await way(withShoebox(copy, { fw: '1.3.0', both: true }), 'trouble', { ...mine, fw: { fw: '1.7.0 dead' }, fast: 6 });
if (left.size) console.log('NO PICTURE OF ' + [...left].join(', ')); process.exit(failed || left.size ? 1 : 0);
