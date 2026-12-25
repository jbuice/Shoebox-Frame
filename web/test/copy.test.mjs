// SPDX-License-Identifier: MIT
// The file with the owner's copy of the original software can be the only one that there is, and nobody can make it again. So the installer page never deletes, empties or replaces a file; it counts one only after it has read all of it
// back; and it writes nothing on a frame before that. Here its own functions (web/src/install.js, cut out of it by their names) save on a simulated disk, with a person who does whatever people do in front of such windows.
//
// The disk behaves like that of Chrome and Edge (the standard "File System Access"): the window for saving makes the file, and when somebody agrees there to replace one it is empty at once, before the page hears of it. What a page writes goes into a file of the
// browser's own first; only close() puts it in the place of the chosen one. A handle keeps its place on the disk, and it can lose the permission. A file from the window for opening that was changed later cannot be read any more.
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { copyName } from '../src/installer.js';
import { sha256 } from '../src/stock.js';

const source = readFileSync(new URL('../src/install.js', import.meta.url), 'utf8'), A = '02:00:00:00:00:01', B = '02:00:00:00:00:02';
const part = (() => { const from = source.indexOf('// ---------- the copy of the original software ----------'), to = source.indexOf('/** job: [why the copy is needed'); assert.ok(from > 0 && to > from, 'the functions are not where they were'); return source.match(/^const (?:mac12|begins) = .*$/m)[0] + '\n' + source.slice(from, to); })();
const err = (name, text = name) => Object.assign(new Error(text), { name }), equal = (a, b) => a.length === b.length && a.every((x, i) => x === b[i]), clone = b => Uint8Array.from(b);

/** One computer: its files, the windows of its browser, and what can go wrong with them. */
class Computer {
  files = new Map(); harm = []; stick = true; full = false; denied = new Set(); locked = false; flip = false; short = false; keeps = false; stored = new Map(); saves = 0;
  put(path, bytes) { this.files.set(path, clone(bytes)); return path; }
  there(path) { return this.files.has(path) && (this.stick || !path.startsWith('stick/')); }
  /** The page wants this file to be gone, or to have less in it than before. */
  bad(what, path) { this.harm.push(`${what} “${path}”, with ${this.files.get(path)?.length ?? 'no'} bytes in it`); }
  read(path) { if (!this.there(path)) throw err('NotFoundError', 'A requested file or directory could not be found at the time an operation was processed.'); if (this.denied.has(path)) throw err('NotAllowedError', 'The request is not allowed.'); return this.files.get(path); }
  /** The page may not open any more what it could open so far. Whatever is chosen anew it may open again. */
  forbids() { this.denied = new Set(this.files.keys()); }
  /** What getFile() gives, and the window for opening: it stands for the file as it was at that moment. */
  file(path) { const was = this.read(path); return { name: path.split('/').pop(), size: was.length, arrayBuffer: async () => { if (!this.there(path)) throw err('NotFoundError'); if (this.locked || this.files.get(path) !== was) throw err('NotReadableError', 'The requested file could not be read.'); return clone(was).buffer; } }; }
  handle(path) {
    const t = this; return { kind: 'file', path, name: path.split('/').pop(), isSameEntry: async o => o.path === path, getFile: async () => t.file(path), async remove() { t.bad('deletes', path); t.files.delete(path); }, async move() { t.bad('moves', path); }, requestPermission: async () => { t.asked = true; if (t.agrees ?? true) t.denied.delete(path); return t.denied.has(path) ? 'denied' : 'granted'; },
      async createWritable({ keepExistingData = false } = {}) {
        t.read(path); let all = keepExistingData ? [...t.files.get(path)] : [], dead = false; const lives = () => { if (dead) throw err('TypeError', 'Cannot write to a closing writable stream'); };
        return { async write(b) { lives(); t.happens?.('while writing'); if (t.full || !t.there(path)) { dead = true; throw err(t.full ? 'QuotaExceededError' : 'NotFoundError'); } all = [...b]; }, async truncate(n) { lives(); all.length = n; }, async abort() { dead = true; },
          async close() { lives(); dead = true; t.happens?.('while closing'); if (!t.there(path)) throw err('NotFoundError'); if (t.files.get(path).length) t.bad('writes over', path); const b = Uint8Array.from(all); if (t.flip) b[b.length >> 1] ^= 1; t.files.set(path, t.short ? b.slice(0, b.length >> 1) : b); t.saves++; t.happens?.('after writing'); } };
      } };
  }
  /** The window for saving. where(name): what the person does there: a path, null = Cancel, 'forbidden' */
  async window(name) {
    this.proposed.push(name); const path = this.where(name); if (!path) throw err('AbortError', 'The user aborted a request.'); if (path === 'forbidden') throw err('NotAllowedError');
    if (!this.files.has(path) || !this.keeps) this.files.set(path, new Uint8Array()); this.denied.delete(path); return this.handle(path);
  }
  proposed = []; where = name => (this.seen.at(-1).id === 'second' ? 'stick/' : 'documents/') + name;
  download(name) { let path = 'downloads/' + name; for (let i = 1; this.files.has(path); i++) path = 'downloads/' + name.replace('.bin', ` (${i}).bin`); this.files.set(path, clone(this.image)); return path; }
  /** The file that is chosen has the name that is on the screen. */
  picks({ file }) { return this.file('downloads/' + file); }
  /** Somebody who does what is recommended. If the page does not take a file, it is saved once more, as the page says. */
  seen = []; answers = {}; does = { why: 'read', save: 'save', second: 'save', 'save-self': 'save', check: s => (s.note ? 'save' : this.picks(s)), 'second-self': 'done', doubt: 'first', replaced: 'go' };
  /** The page with the frame that has this in its memory. -> its functions */
  opens(image, { mac = A, picker = true } = {}) {
    const t = this; this.image = image; this.task = { mac, times: {}, copy: null }; this.wrote = 0; this.seen = [];
    const env = {
      sha256, copyName, task: this.task, note() {}, frame: { gone: false, backup: async () => clone(image), belongs: async () => {} }, onFrame: async (a, b, c, job) => job(() => {}), work: async (title, b, c, job) => { t.happens?.(title); return job(() => {}); },
      ask: async (id, fill = {}) => { t.seen.push({ id, ...fill }); t.unharmed(); if (t.seen.length > 200) throw new Error('it does not come to an end: ' + t.seen.slice(-12).map(s => s.id)); t.happens?.('screen ' + id); const how = t.answers[id]?.length ? t.answers[id].shift() : t.does[id]; if (how === undefined) throw new Error('an unknown screen: ' + id); return typeof how === 'function' ? how(fill) : how; },
      window: picker ? { showSaveFilePicker: true } : {}, showSaveFilePicker: async o => t.window(o.suggestedName), localStorage: { getItem: k => t.stored.get(k) ?? null, setItem: (k, v) => t.stored.set(k, String(v)) },
      document: { createElement: () => ({ click() { t.download(this.download); } }) }, URL: { createObjectURL: () => 'blob:', revokeObjectURL() {} }, Blob: class {}, setTimeout: () => 0,
    };
    this.page = new Function(...Object.keys(env), part + '\nreturn { same, makeCopy, keep, saveAs, download };')(...Object.values(env)); return this.page;
  }
  /** As a job does it: the copy is made and saved, and only then something may be written on the frame. What must be true in that moment */
  async copies() { await this.page.makeCopy(); this.ready(); }
  ready() { const [f] = [...this.files].filter(([path, b]) => this.there(path) && equal(b, this.image)); assert.ok(f, 'the frame would be written to now, and no file has the copy: ' + this.tells()); this.wrote++; }
  tells() { return this.seen.map(s => s.id).join(', '); }
  unharmed() { assert.deepEqual(this.harm, [], 'a file of the person was deleted, emptied or replaced by the page: ' + this.tells()); }
  says(id, re, n = 0) { const s = this.seen.filter(s => s.id === id)[n]; assert.ok(s, `there was no screen "${id}": ${this.tells()}`); const t = Object.values(s).join(' '); if (re) assert.match(t, re); return t; }
  has(image = this.image) { return [...this.files].filter(([, b]) => equal(b, image)).map(([path]) => path); }
}
const image = n => { const b = new Uint8Array(1024); for (let i = 0; i < b.length; i++) b[i] = i * n % 251; return b; }, ONE = image(7), TWO = image(11), nameOf = async (mac, b) => copyName({ mac, sha256: await sha256(b) }), HOLIDAY = Uint8Array.from('a letter to somebody', c => c.charCodeAt(0));

test('the copy goes to two places, under two names, and both are read back', async () => {
  const c = new Computer(); c.opens(ONE); await c.copies(); c.unharmed(); const name = await nameOf(A, ONE); assert.deepEqual(c.has(), ['documents/' + name, 'stick/' + name.replace('.bin', '-2.bin')]); assert.equal(c.tells(), 'why, save, second');
  // the page once more, on another day: what is on the frame has not changed, and nothing meets the files from the first time
  c.opens(ONE); await c.copies(); c.unharmed(); assert.equal(c.has().length, 4); assert.equal(new Set(c.proposed).size, 4, c.proposed.join());
});
// [what happens at which moment, what the person reads, what helps]. All of it once for the first copy and once for the second one
const TROUBLE = {
  'the browser does not allow to read it again': [c => c.forbids(), 'after writing', /does not let this page open it/, null],
  'the stick is unplugged before it is read back': [c => { c.stick = false; }, 'after writing', /not there now.*plug the stick in again/, c => { c.stick = true; }],
  'another program has the file': [c => { c.locked = true; }, 'after writing', /cannot be read just now/, c => { c.locked = false; }],
};
for (const [what, [breaks, when, re, helps]] of Object.entries(TROUBLE)) for (const which of ['first', 'second']) test(`${what} (${which} copy): it stays where it is, and counts as soon as it was read`, async () => {
  const c = new Computer(); c.opens(ONE); let n = which === 'first' ? 1 : 2; c.where = name => 'stick/' + name; c.happens = at => { if (at === when && c.saves === n) { breaks(c); n = 0; } if (at === 'screen doubt') helps?.(c); };
  await c.copies(); c.unharmed(); c.says('doubt', re); assert.ok(c.seen.find(s => s.id === 'doubt').first === 'Read it once more'); assert.equal(c.has().length, 2, 'no other file was needed'); if (/allow/.test(what)) assert.ok(c.asked, 'the browser was asked for the permission');
});
for (const [what, breaks] of Object.entries({ 'one byte of it is wrong': c => { c.flip = true; }, 'only half of it is there': c => { c.short = true; } })) test(`${what} after the writing: the file stays as it is, it does not count, and the copy goes into another one`, async () => {
  const c = new Computer(); c.opens(ONE); breaks(c); c.happens = at => { if (at === 'screen doubt') c.flip = c.short = false; }; await c.copies(); c.unharmed(); c.says('doubt', /not the same as the copy, or a part of it is missing/);
  assert.equal(c.seen.find(s => s.id === 'doubt').first, 'Save the copy once more…', 'to read it once more does not help'); assert.equal(c.files.size, 3); assert.equal(c.has().length, 2); c.says('save', /does not count, but this page has left it as it is/, 1);
});
for (const which of ['first', 'second']) test(`the disk is full, or the stick comes out while it is written (${which} copy): nothing is deleted, and it can go somewhere else`, async () => {
  for (const breaks of [c => { c.full = true; }, c => { c.stick = false; }]) {
    const c = new Computer(); c.opens(ONE); const n = which === 'first' ? 0 : 1; let done = false; c.where = name => 'stick/' + name; c.happens = at => { if (at === 'while writing' && c.saves === n && !done) { done = true; breaks(c); } else if (/^screen/.test(at)) { c.full = false; c.stick = true; } };
    await c.copies(); c.unharmed(); assert.equal(c.has().length, 2); c.says(which === 'first' ? 'save' : 'second', /could not be saved there.*empty file.*you can delete it: it is no copy.*choose another place/, 1); assert.equal([...c.files.values()].filter(b => !b.length).length, 1, 'what the browser has made is still there');
  }
});
test('the file with the first copy is chosen for the second one: the browser has emptied it, so it is written again at once', async () => {
  const c = new Computer(); c.opens(ONE); const own = c.where; c.where = name => (c.proposed.length === 2 ? c.has()[0] : own(name)); await c.copies(); c.unharmed(); c.says('second', /file that you had already.*saved the copy in it once more.*complete.*second one has to go to another place/, 1); assert.equal(c.has().length, 2);
});
test('the same, and writing it again fails: then it does not count any more, and the page still has all of it', async () => {
  const c = new Computer(); c.opens(ONE); const own = c.where; let first, done = false; c.where = name => (c.proposed.length === 2 ? first = c.has()[0] : own(name)); c.happens = at => { if (at === 'while writing' && c.proposed.length === 2 && !done) { done = c.full = true; } else if (/^screen/.test(at)) c.full = false; };
  await c.copies(); c.unharmed(); c.says('save', /file that you had already. Your browser has emptied it when you chose it, and now it does not count any more.*could not be saved/, 1); assert.equal(c.has().length, 2); assert.ok(c.files.has(first), 'and it is where it was');
});
for (const keeps of [false, true]) test(`a file with something else is chosen as the place, in a browser that ${keeps ? 'leaves it as it is' : 'empties it at once'}: nothing is written into it`, async () => {
  const c = new Computer(); c.opens(ONE); c.keeps = keeps; const theirs = [c.put('documents/letter.bin', HOLIDAY), c.put(`documents/${await nameOf(B, TWO)}`, TWO), c.put(`documents/${await nameOf(A, TWO)}`, TWO)], own = c.where, all = [...theirs]; c.where = name => all.shift() ?? own(name);
  await c.copies(); c.unharmed(); for (const [i, path] of theirs.entries()) assert.deepEqual(c.files.get(path), keeps ? [HOLIDAY, TWO, TWO][i] : new Uint8Array(), path + ' is as the browser has left it');
  if (keeps) c.says('save', /something in “letter\.bin” already.*written nothing there.*as it was/, 1); else { c.says('replaced', /leave the name of the file as it is.*empties it at once.*has not written anything into it/); c.says('replaced', /copy of another frame.*What was in it before is gone now.*look for its second copy/, 1); c.says('replaced', /earlier copy of this frame/, 2); }
  assert.equal(c.has().length, 2); assert.ok(c.has().every(f => f.includes(c.proposed[0].slice(0, 45))), 'the copy is under its own name: ' + c.has());
});
test('this very copy is in the chosen file already, from another day, and the browser does not empty it: it is read, and counts', async () => {
  const c = new Computer(); c.opens(ONE); c.keeps = true; const old = c.put(`documents/${await nameOf(A, ONE)}`, ONE); c.where = name => (c.proposed.length === 1 ? old : 'stick/' + name); await c.copies(); c.unharmed(); assert.equal(c.saves, 1); c.says('second', /This very copy was in .* already/);
});
test('the person cancels: the window for saving, the question of the browser about the file, and the choice of a file', async () => {
  let c = new Computer(); c.opens(ONE); const own = c.where; let n = 0; c.where = name => (n++ < 2 ? null : own(name)); await c.copies(); c.unharmed(); c.says('save', /Nothing was saved.*click the button again/, 1); assert.equal(new Set(c.proposed).size, 2, 'nothing was made, so the same name comes again: ' + c.proposed);
  // the browser asks whether the page may read the file, and the person says no, each time: then the copy goes into another file after all, and in the end by the downloads
  c = new Computer(); c.opens(ONE); c.agrees = false; c.happens = at => { if (at === 'after writing') c.forbids(); }; await c.copies(); c.unharmed(); assert.equal(c.files.size, 3); assert.ok(c.seen.some(s => s.id === 'check')); assert.equal(c.has().length, 3, 'all three are good, but only one of them could be read');
});
test('the browser cannot save: by the downloads. Another file, one that cannot be read and one with the name of another frame do not count, and each download has a name of its own', async () => {
  const c = new Computer(); c.opens(ONE, { picker: false }); const wrong = c.put('documents/other.bin', TWO), his = c.put(`documents/${await nameOf(B, TWO)}`, ONE);
  c.answers.check = [() => c.file(wrong), () => { const f = c.file(c.has()[0]); c.files.set(c.has()[0], clone(ONE)); return f; }, 'save', () => c.file(his)]; await c.copies(); c.unharmed();
  c.says('check', /not the copy, or not all of it is there/, 1); c.says('check', /cannot be read just now.*choose it once more, or save it again/, 2); c.says('replaced', /copy of another frame/); assert.equal(c.files.get(wrong), c.files.get(wrong)); const down = [...c.files.keys()].filter(f => /^downloads/.test(f)); assert.equal(new Set(down).size, 3); assert.ok(down.every(f => !/\(/.test(f)), down.join());
});
test('right before something is written on the frame: files that are gone or have changed are asked about, not written over', async () => {
  const start = async () => { const c = new Computer(); c.opens(ONE); await c.copies(); c.seen = []; return c; }; let c = await start(), [first, second] = c.has();
  c.stick = false; assert.match(await c.page.keep(), /Read just now, and complete: “[^”]+”\.$/); c.ready(); assert.equal(c.tells(), '', 'a stick that is out is no reason to ask');
  c = await start(); c.files.set(second, HOLIDAY); c.does.doubt = 'second'; c.happens = at => { if (at === 'screen doubt') c.files.set(second, clone(ONE)); }; await c.page.keep(); c.ready(); c.unharmed(); assert.equal(c.tells(), 'doubt', 'the person has put it right, and lets the page read it once more');
  c = await start(); c.files.delete(first); c.files.set(second, HOLIDAY); await c.page.keep(); c.ready(); c.unharmed(); assert.deepEqual(c.files.get(second), HOLIDAY, 'it is something else now, and stays'); assert.equal(c.tells(), 'doubt, doubt, save, second'); assert.equal(c.has().length, 2);
});

// ---- by chance ----
/** One life: everything of the above at any moment, and a person who clicks any button that is there. */
async function life(seed) {
  let x = Math.imul(seed + 1, 2654435761) >>> 0; const rnd = n => { x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x % n; }, one = l => l[rnd(l.length)], c = new Computer(), story = []; let calm = false;
  const [mac, b] = one([[A, ONE], [B, TWO]]), other = [mac === A ? B : A, mac === A ? TWO : ONE]; c.keeps = !rnd(4); c.put('documents/letter.bin', HOLIDAY); c.put('stick/' + await nameOf(...other), other[1]); c.put('documents/' + await nameOf(mac, other[1]), other[1]); c.opens(b, { mac, picker: rnd(5) > 0 });
  const tell = t => story.push(t), toggle = { stick: () => { c.stick = !c.stick; }, full: () => { c.full = !c.full; }, permission: () => (c.denied.size ? c.denied.clear() : c.forbids()), locked: () => { c.locked = !c.locked; }, flip: () => { c.flip = !c.flip; }, short: () => { c.short = !c.short; }, agrees: () => { c.agrees = !(c.agrees ?? true); },
    'somebody changes a file': () => { const f = one([...c.files.keys()]); if (c.files.get(f)?.length) c.files.set(f, Uint8Array.from(c.files.get(f), (v, i) => (i === 3 ? v ^ 1 : v))); }, 'somebody deletes a file': () => c.files.delete(one([...c.files.keys()])) };
  c.happens = at => { if (calm) return; if (!rnd(3)) { const t = one(Object.keys(toggle)); tell(`${t} (${at})`); toggle[t](); } if (c.seen.length > 25) { calm = true; c.denied.clear(); Object.assign(c, { stick: true, full: false, locked: false, flip: false, short: false, agrees: true }); } };      // in the end nothing goes wrong any more, and the person does what is recommended
  const own = c.where, does = c.does; c.where = name => { if (calm || rnd(3)) return own(name); const p = one([null, 'forbidden', ...c.files.keys()]); tell('chooses ' + p); return p; };
  const any = (id, l) => s => { const how = calm || rnd(3) ? does[id] : one(l); tell(`${id}: ${typeof how === 'function' ? 'a file' : how}`); if (typeof how !== 'function') return how; try { return how(s); } catch { return id === 'check' ? 'save' : 'first'; } }, file = () => c.file(one([...c.files.keys()]));
  c.does = { ...does, save: 'save', check: any('check', ['save', file, file]), doubt: any('doubt', ['first', 'second', file]), 'second-self': 'done', second: any('second', ['save', 'done']) };
  try { await c.page.makeCopy(); c.ready(); for (let i = 0; i < 2; i++) { c.happens('later'); await c.page.keep(); c.ready(); } c.unharmed(); } catch (e) { e.message = `life ${seed}: ${e.message} [${story.join(', ')}]`; throw e; }
  return c.seen.map(s => s.id);
}
const { LIVES = 3000, FROM = 1 } = process.env;
test(`${LIVES} lives in which everything goes wrong by chance, from ${FROM} on: no file is deleted, emptied or replaced by the page, and nothing is written on a frame before one with all of the copy was read`, async t => {
  const seen = {}; for (let i = +FROM; i < +FROM + +LIVES; i++) for (const id of await life(i)) seen[id] = (seen[id] || 0) + 1; for (const id of ['save', 'second', 'save-self', 'check', 'second-self', 'replaced', 'doubt']) assert.ok(seen[id] > LIVES / 60, `${id} was hardly ever there: ${JSON.stringify(seen)}`); t.diagnostic(JSON.stringify(seen));
});
