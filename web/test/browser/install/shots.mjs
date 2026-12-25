// SPDX-License-Identifier: MIT
// A picture of every screen of the installer page, each as a person gets to it, with simulated frames and made-up addresses: node test/browser/install/shots.mjs OUTDIR [1/3 | name...]
// 1/3: only every third way through the page, for three of them side by side. Names: only these. Those that the guides show are in docs/screenshots, install_*.png:
// shots.mjs docs/screenshots welcome held why work save second sure installed ready sure-back trouble-back
import { mkdirSync, readdirSync, writeFileSync } from 'node:fs';
import { crc32, deflateSync, inflateSync } from 'node:zlib';
import { A, B, Unit, World, begun, fresh, gap, nameOf, pressesLate, program, restless, stockImage, withShoebox } from './world.mjs';
const [, , dir, ...more] = process.argv, part = /^\d+\/\d+$/.test(more[0]) ? more.shift() : '1/1', [turn, of] = part.split('/').map(Number), view = { width: 1000, height: 760 }, copy = stockImage(), mine = { copy, view, files: [[nameOf(A, copy), copy]] }, OWNER = { welcome: 'Update it' }, sleep = ms => new Promise(r => setTimeout(r, ms)); mkdirSync(dir, { recursive: true });
/** The screens in the order in which a person can meet them; those of the usual way first. Trouble is one screen with many texts: here by its heading. */
const ALL = ['welcome', 'held', 'pick', 'looking', 'original', 'why', 'work', 'save', 'second', 'sure', 'installed', 'gift', 'ready', 'press-once', 'older', 'newest', 'need-copy', 'sure-back', 'restored', 'bye', 'browser', 'none', 'still', 'hold', 'once', 'two', 'again', 'save-self', 'begun', 'going-back',
  'check', 'second-self', 'no-copy', 'vouch', 'unknown-start', 'starts', 'gave-up', 'twice', 'no-start', 'dead', 'torn', 'no-note', 'newer', 'unwell', 'unknown', 'nothing'];
const TROUBLE = { 'in-use': /Another window/, 'wrong-frame': /another frame/, 'not-a-frame': /not a PICPAK/, 'safe-mode': /stopped several/, back: /went back to the Shoebox/, cable: /connection to the frame is not good/, write: /not written correctly/, mute: /does not answer/, old: /too old/, backup: /changed since/, useless: /cannot make a good copy/, unclear: /fit together/,
  trial: /still checking/, busy: /frame is busy/, note: /note on the frame is damaged/, silent: /cannot go on/, 'not-now': /has updated itself/, restore: /original software on the frame has changed/, unsure: /not sure how/, works: /does something after all/, loose: /breaks off again/ };
const names = [...ALL, ...Object.keys(TROUBLE).map(k => 'trouble-' + k), 'replaced', 'unclear', 'without', 'older-copy', 'doubt', 'unsaved', 'unread', 'changed'], wanted = more.length ? more : names, file = n => `install_${String(names.indexOf(n) + 1).padStart(2, '0')}_${n.replace(/-/g, '_')}.png`; let count = 0, failed = 0;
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
const done = new Set(), left = () => wanted.filter(n => !done.has(n)); for (const n of wanted) if (!names.includes(n)) throw new Error('there is no screen ' + n);
/** Follows the page until this screen, and takes a picture of everything on the way that there is none of yet. */
async function way(frames, end, { other, before, ...more } = {}) {
  if (count++ % of !== turn - 1 || !left().length) return; const w = await World.make([frames].flat(), { view, ...more }); try {
    w.event = async s => {
      const name = s.id === 'trouble' ? 'trouble-' + Object.keys(TROUBLE).find(k => TROUBLE[k].test(s.title)) : s.id; if (!left().includes(name) || (name === 'work' && !/Reading/.test(s.title))) return; if (name === 'work') await sleep(2500);
      done.add(name); await w.page.evaluate(() => scrollTo(0, 0)); writeFileSync(`${dir}/${file(name)}`, small(await w.page.screenshot({ fullPage: true }))); console.log(name.padEnd(22), s.title);
    };
    if (before) await before(w); await w.follow(end, { other });
  } catch (e) { failed++; console.log(`FAILED on the way to ${end}: ${e.message.slice(0, 500)}`); } finally { await w.close(); }
}
const blankHalves = f => { for (const o of [0x50000, 0x1D0000]) f.flash.b.fill(0xFF, o, o + 4096); f.boot(); return f; }, strange = () => { const b = stockImage(); for (const o of [0x50000, 0x1D0000]) { b.fill(0xFF, o, o + 0x180000); program('SomethingElse', '7', 50000, 30).copy(b, o); } b.fill(0x11, 0x4C000, 0x4C040); return new Unit(A, b); };
const says = (f, more) => Object.assign(f, more), cut = w => { w.frame.flash.left = 20; w.frame.cut = () => w.reopens(); }, edited = (f, ...at) => { for (const o of at) f.flash.b[o] ^= 1; return f; }, updated = f => { for (const o of [0x50000, 0x1D0000]) { f.flash.b.fill(0xFF, o, o + 0x180000); program('PicPak', 'V9.9.9', 61000, 22).copy(f.flash.b, o); } f.boot(); return f; };
const noButton = w => { const { moves } = w; w.moves = s => (s.id === 'held' ? false : moves.call(w, s)); }, emptyList = w => { const { lists } = w; let n = 0; w.lists = function () { return n++ ? lists.call(this) : -1; }; };
const unheard = w => { const f = w.frame, { boot } = f; w.misses = true; f.boot = function () { boot.call(this); if (this.app) this.app.lose = () => !w.path.includes('without'); }; f.boot(); }, AGREES = { welcome: 'Repair it', without: 'I agree' };
const older = stockImage({ size: 50000 }), back = { ...OWNER, newest: 'Bring the original' }, two = async w => { w.granted.push(0, 1); await w.reopens(); }, S = (o = {}) => withShoebox(copy, o);

await way(fresh(), 'ready', { copy });
await way(S({ fw: '1.3.0' }), 'ready', { ...mine, other: OWNER });
await way(S(), 'bye', { ...mine, other: back });
await way([], 'browser', { deaf: true });
await way(fresh(), 'original', { before: async w => { noButton(w); emptyList(w); } });
await way(fresh(), 'original', { before: w => pressesLate(w) });
await way([S(), withShoebox(stockImage({ mac: B }), { mac: B })], 'newest', { ...mine, other: OWNER, before: async w => { await two(w); for (const f of w.frames) { f.plug(); f.press(); } } });
await way(fresh(), 'ready', { copy, before: async w => { await w.follow('sure'); w.frame.pull(); await w.follow('sure', { fresh: true }); cut(w); } });
{ const f = begun(copy); S().flash.b.copy(f.flash.b, 0x4C000, 0x4C000, 0x4F000); await way(f, 'need-copy', mine); }        // the original is back, but not our last settings
await way(fresh(), 'sure', { before: w => { w.disk.forbidden = true; } });
await way(fresh(B), 'replaced', { files: [[nameOf(A, copy), copy]], before: async w => { const [his] = w.files(); await w.follow('save'); w.saves = () => his; } });
await way(begun(copy), 'no-copy', { copy });
await way(edited(withShoebox(copy, { both: true }), 0x4F000 + 30), 'vouch', { ...mine, other: back });
await way(S(), 'older-copy', { copy, view, files: [[nameOf(A, older), older]], other: back, before: w => { w.picks.push(w.finds(nameOf(A, older))); } });
await way(fresh(), 'unknown-start', { fw: { strange: true } });
await way(fresh(), 'bye', { fast: 8, fw: { fw: '1.5.0 dead' } });
await way(withShoebox(copy, { fw: '1.5.0 dead', both: 'dead' }), 'need-copy', { ...mine, other: OWNER, fast: 8 });
await way(blankHalves(begun(copy)), 'need-copy', mine);
{ const f = begun(copy); f.flash.b.fill(0xFF, 0x4F000 + 60, 0x50000); await way(f, 'original', mine); }
{ const f = edited(begun(copy), 0x4F000 + 30); f.flash.b.fill(0x11, 0x4C000, 0x4C040); await way(f, 'need-copy', mine); }
await way(S({ fw: '1.5.0' }), 'bye', { ...mine, other: OWNER });
await way(says(S({ fw: '1.3.0', both: true }), { after: a => { a.info.store = 'error'; } }), 'bye', { ...mine, other: OWNER });
await way(strange(), 'bye', mine);
await way(strange(), 'trouble', { ...mine, other: { unknown: 'It does not work' }, before: w => { program('PicPak', 'V9.9.9', 61000, 22).copy(w.frame.flash.b, 0x1D0000); } });
await way(fresh(), 'nothing', { other: { welcome: 'Repair it' } });
await way(S(), 'trouble', { ...mine, other: OWNER, before: w => { w.taken = true; } });
await way([fresh(), fresh(B)], 'trouble', { before: async w => { await two(w); await w.follow('why'); w.frame.pull(); w.hand = 1; } });
await way(new Unit('02:00:00:00:00:09', copy, { chip: 's3' }), 'trouble');
await way(says(S(), { says: { safe_mode: true } }), 'trouble', { ...mine, other: OWNER });
await way(S({ fw: '1.3.0', both: true }), 'trouble', { ...mine, other: OWNER, fw: { fw: '1.5.0 dead' }, fast: 6 });
await way(begun(copy), 'trouble', { ...mine, before: async w => { await w.follow('begun'); w.frame.noise = 3; } });
await way(says(S({ fw: '1.3.0', both: true }), { worn: 0x52000 }), 'trouble', { ...mine, other: OWNER });
await way(S({ fw: '1.1.0' }), 'trouble', { ...mine, other: OWNER });
await way(fresh(), 'trouble', { before: async w => { await w.follow('sure'); w.frame.flash.b[0x3A0000] = 0; w.frame.pull(); w.frame.plug({ button: true }); } });
{ const f = fresh(); f.flash.b.writeUInt32LE(1, 0x4A018); f.flash.b.writeUInt32LE(1, 0x49018); await way(f, 'trouble'); }
await way(says(S(), { says: { build: '0123456ab' } }), 'unclear', { ...mine, other: OWNER });
await way(S({ fw: '1.3.0', both: true }), 'bye', { ...mine, other: OWNER, before: w => gap(w, w.frame, 0x50000, 0x1D0000, /^Updating/, 99) });
await way(S({ image: copy, fw: '1.5.0 dead', photos: 0 }), 'without', { copy, other: OWNER, fast: 8 });
await way(S({ fw: '1.3.0', both: true }), 'trouble', { ...mine, other: OWNER, fast: 6, before: async w => { await w.follow('older', { other: OWNER }); w.frame.says = { update: 'trial' }; } });
await way(says(S(), { slow: 1e8 }), 'trouble', { ...mine, other: OWNER, fast: 12 });
await way(edited(S({ fw: '1.3.0' }), 0x4F000 + 30), 'trouble', { ...mine, other: OWNER });
await way(updated(begun(copy)), 'bye', mine);
await way(fresh(), 'doubt', { before: w => { w.disk.bad = true; } });
await way(S(), 'changed', { copy, files: [[nameOf(A, copy), edited({ flash: { b: Buffer.from(copy) } }, 0x3A0000).flash.b]], other: back });
await way(fresh(), 'trouble', { copy, before: w => { let n = 0; w.heads = t => { if (/^Reading the frame/.test(t) && n < 3) { n++; setTimeout(() => { w.frame.pull(); setTimeout(() => w.frame.plug(), 300); }, 500); } }; } });
await way(fresh(), 'unsaved', { other: { save: 'Stop here, and let' } });
await way(S({ photos: 1 }), 'trouble', { copy, other: AGREES, before: unheard, fast: 8 });
await way(S({ image: copy, fw: '1.5.0 dead', photos: 0 }), 'unread', { copy, other: AGREES, before: w => restless(w.frame, 0x700000), fast: 8 });
const there = readdirSync(dir), missing = wanted.filter(n => !there.includes(file(n))); console.log(missing.length ? 'NO PICTURE OF ' + missing.join(', ') : `a picture of each of the ${wanted.length} screens`); process.exit(failed || (of === 1 && missing.length) ? 1 : 0);
