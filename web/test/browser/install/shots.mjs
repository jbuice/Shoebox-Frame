// SPDX-License-Identifier: MIT
// A picture of every screen of the installer page, each as a person gets to it, with simulated frames and made-up addresses: node test/browser/install/shots.mjs OUTDIR
import { mkdirSync } from 'node:fs';
import { A, B, Unit, World, begun, fresh, nameOf, program, stockImage, withShoebox } from './world.mjs';
const dir = process.argv[2], view = { width: 1000, height: 760 }, copy = stockImage(), mine = { copy, view, files: [[nameOf(A, copy), copy]] }, OWNER = { welcome: 'Update it' }, sleep = ms => new Promise(r => setTimeout(r, ms)); mkdirSync(dir, { recursive: true });
/** The screens in the order in which a person can meet them; those of the usual way first. Trouble is one screen with many texts: here by its heading. */
const ALL = ['welcome', 'held', 'pick', 'looking', 'original', 'why', 'work', 'save', 'second', 'sure', 'installed', 'gift', 'ready', 'press-once', 'older', 'newest', 'need-copy', 'sure-back', 'restored', 'bye', 'browser', 'none', 'still', 'hold', 'once', 'two', 'again', 'waits', 'begun', 'going-back',
  'check', 'second-self', 'no-copy', 'vouch', 'unknown-start', 'starts', 'gave-up', 'twice', 'no-start', 'dead', 'torn', 'no-note', 'newer', 'unwell', 'unknown'];
const TROUBLE = { 'in-use': /Another window/, 'wrong-frame': /another frame/, 'not-a-frame': /not a PICPAK/, 'safe-mode': /stopped several/, back: /went back to the Shoebox/, cable: /connection to the frame/, write: /not written correctly/, waits: /still waiting/, old: /too old/, backup: /changed since/, useless: /cannot make a good copy/, unclear: /fit together/,
  trial: /still checking/, busy: /frame is busy/, note: /note on the frame is damaged/, silent: /cannot go on/, restore: /original software on the frame has changed/ };
const names = [...ALL, ...Object.keys(TROUBLE).map(k => 'trouble-' + k)], done = new Set();
/** Follows the page until this screen, and takes a picture of everything on the way that there is none of yet. */
async function way(frames, end, { other, before, ...more } = {}) {
  const w = await World.make([frames].flat(), { view, ...more }); try {
    w.event = async s => {
      const name = s.id === 'trouble' ? 'trouble-' + Object.keys(TROUBLE).find(k => TROUBLE[k].test(s.title)) : s.id; if (done.has(name) || !names.includes(name) || (name === 'work' && !/Reading/.test(s.title))) return; if (name === 'work') await sleep(2500);
      done.add(name); await w.page.evaluate(() => scrollTo(0, 0)); await w.page.screenshot({ path: `${dir}/install_${String(names.indexOf(name) + 1).padStart(2, '0')}_${name.replace(/-/g, '_')}.png`, fullPage: true }); console.log(name.padEnd(22), s.title);
    };
    if (before) await before(w); await w.follow(end, { other });
  } finally { await w.close(); }
}
const blankHalves = f => { for (const o of [0x50000, 0x1D0000]) f.flash.b.fill(0xFF, o, o + 4096); f.boot(); return f; }, strange = () => { const b = stockImage(); for (const o of [0x50000, 0x1D0000]) { b.fill(0xFF, o, o + 0x180000); program('SomethingElse', '7', 50000, 30).copy(b, o); } b.fill(0x11, 0x4C000, 0x4C040); return new Unit(A, b); };
const says = (f, more) => Object.assign(f, more), cut = w => { w.frame.flash.left = 20; w.frame.cut = () => w.reopens(); }, edited = (f, ...at) => { for (const o of at) f.flash.b[o] ^= 1; return f; }, updated = f => { for (const o of [0x50000, 0x1D0000]) { f.flash.b.fill(0xFF, o, o + 0x180000); program('PicPak', 'V9.9.9', 61000, 22).copy(f.flash.b, o); } f.boot(); return f; };
const noButton = w => { const { moves } = w; w.moves = s => (s.id === 'held' ? false : moves.call(w, s)); }, emptyList = w => { const { lists } = w; let n = 0; w.lists = function () { return n++ ? lists.call(this) : -1; }; };
const back = { ...OWNER, newest: 'Bring the original' }, two = async w => { w.granted.push(0, 1); await w.reopens(); }, S = (o = {}) => withShoebox(copy, o);

await way(fresh(), 'ready', { copy });
await way(S({ fw: '1.3.0' }), 'ready', { ...mine, other: OWNER });
await way(S(), 'bye', { ...mine, other: back });
await way([], 'browser', { deaf: true });
await way(fresh(), 'original', { before: async w => { noButton(w); emptyList(w); } });
await way(fresh(), 'original', { before: noButton, fast: 1 });
await way([S(), withShoebox(stockImage({ mac: B }), { mac: B })], 'newest', { ...mine, other: OWNER, before: async w => { await two(w); for (const f of w.frames) { f.plug(); f.press(); } } });
await way(fresh(), 'ready', { copy, before: async w => { await w.follow('sure'); w.frame.pull(); await w.follow('sure', { fresh: true }); cut(w); } });
await way(S(), 'restored', { ...mine, other: back, before: async w => { await w.follow('sure-back', { other: back }); w.frame.flash.left = 700; w.frame.cut = () => w.frame.pull(); } });
await way(fresh(), 'sure', { plain: true });
await way(begun(copy), 'no-copy', { copy });
await way(edited(S(), 0x4F000 + 30), 'vouch', { ...mine, other: back });
await way(edited(withShoebox(copy, { both: true }), 0x4F000 + 30), 'vouch', { ...mine, other: back });
await way(fresh(), 'unknown-start', { fw: { strange: true } });
await way(fresh(), 'bye', { fast: 8, fw: { fw: '1.4.0 dead' } });
await way(withShoebox(copy, { fw: '1.4.0 dead', both: 'dead' }), 'need-copy', { ...mine, other: OWNER, fast: 8 });
await way(blankHalves(begun(copy)), 'need-copy', mine);
{ const f = begun(copy); f.flash.b.fill(0xFF, 0x4F000 + 60, 0x50000); await way(f, 'original', mine); }
{ const f = edited(begun(copy), 0x4F000 + 30); f.flash.b.fill(0x11, 0x4C000, 0x4C040); await way(f, 'need-copy', mine); }
await way(S({ fw: '1.5.0' }), 'bye', { ...mine, other: OWNER });
await way(says(S({ fw: '1.3.0', both: true }), { after: a => { a.info.store = 'error'; } }), 'bye', { ...mine, other: OWNER });
await way(strange(), 'bye', mine);
await way(S(), 'trouble', { ...mine, other: OWNER, before: w => { w.taken = true; } });
await way([fresh(), fresh(B)], 'trouble', { before: async w => { await two(w); await w.follow('why'); w.frame.pull(); w.hand = 1; } });
await way(new Unit('02:00:00:00:00:09', copy, { chip: 's3' }), 'trouble');
await way(says(S(), { says: { safe_mode: true } }), 'trouble', { ...mine, other: OWNER });
await way(S({ fw: '1.3.0', both: true }), 'trouble', { ...mine, other: OWNER, fw: { fw: '1.4.0 dead' }, fast: 6 });
await way(begun(copy), 'trouble', { ...mine, before: async w => { await w.follow('begun'); w.frame.noise = 3; } });
await way(says(S({ fw: '1.3.0', both: true }), { worn: 0x52000 }), 'trouble', { ...mine, other: OWNER });
await way(fresh(), 'trouble', { before: async w => { await w.follow('why'); w.mute = true; await w.click('Stop here, and let'); } });
await way(S({ fw: '1.1.0' }), 'trouble', { ...mine, other: OWNER });
await way(fresh(), 'trouble', { before: async w => { await w.follow('sure'); w.frame.flash.b[0x3A0000] = 0; w.frame.pull(); w.frame.plug({ button: true }); } });
{ const f = fresh(); f.flash.b.writeUInt32LE(1, 0x4A018); f.flash.b.writeUInt32LE(1, 0x49018); await way(f, 'trouble'); }
await way(says(S(), { says: { build: '0123456ab' } }), 'trouble', { ...mine, other: OWNER });
await way(S({ fw: '1.3.0', both: true }), 'trouble', { ...mine, other: OWNER, fast: 6, before: async w => { await w.follow('older', { other: OWNER }); w.frame.says = { update: 'trial' }; } });
await way(says(S(), { slow: 1e8 }), 'trouble', { ...mine, other: OWNER, fast: 12 });
await way(edited(S({ fw: '1.3.0' }), 0x4F000 + 30), 'trouble', { ...mine, other: OWNER });
await way(updated(begun(copy)), 'bye', mine);
const missing = names.filter(n => !done.has(n)); console.log(missing.length ? 'NO PICTURE OF ' + missing.join(', ') : `a picture of each of the ${names.length} screens`); process.exit(missing.length ? 1 : 0);
