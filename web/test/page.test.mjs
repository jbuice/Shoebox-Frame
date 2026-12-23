// SPDX-License-Identifier: MIT
// The parts of the page that need no browser: what it says about a frame, uploads without an answer, the waiting line, room for photos.
import test from 'node:test';
import assert from 'node:assert/strict';
import { troubles, leftover, ghost, low, works, settled, clean, everything, LOST, UNREADABLE, CHECKING } from '../src/health.js';
import { Line } from '../src/jobs.js';
import { checkRoom, NoRoom, ROOM } from '../src/photo.js';
import { LIMITS } from '../src/sniff.js';
import { Tickets } from '../src/tickets.js';
import { infoOf } from './helpers/frame.mjs';
const MAC = '02:00:00:00:00:01', OTHER = '02:00:00:00:00:02', FW = ['1.0.0', '1.1.0', '1.2.0', '1.3.0'];

test('S9 a healthy frame of any version has nothing to complain about', () => {
  for (const fw of FW) assert.deepEqual(troubles(infoOf(fw, MAC)), [], fw);
  for (const more of [{ photos: 404, free: 0 }, { panel: { ever: true, ok: true } }, { panel: { ever: false, ok: false } }, { battery_mv: -1, battery_pct: -1 }, { crashes: 0 }, { busy: true, pending: 5 }, { foreign: 300 }, { erasing: 9, replacing: true }]) assert.deepEqual(troubles({ ...infoOf('1.3.0', MAC), ...more }), [], JSON.stringify(more));
});
test('S9 every problem that a frame can report is told, and together with the others', () => {
  const all = [[{ store: 'error' }, /photo memory .* cannot be read/], [{ store: 'error', lost: true }, /list of photos .* damaged.*Delete all/], [{ update: 'trial' }, /not finished checking/], [{ update: 'unknown' }, /not finished checking/], [{ settings_ok: false }, /settings .* cannot be read/],
    [{ unreadable: 1 }, /cannot read 1 photo .*leaves it out/], [{ unreadable: 3 }, /cannot read 3 photos .*leaves them out/], [{ damaged: 2 }, /cannot read 2 photos/], [{ stuck: 1 }, /screen .* again by itself/], [{ stuck: 3 }, /screen .* only when you ask/], [{ panel: { ever: true, ok: false } }, /screen .* again by itself/],
    [{ crashes: 1 }, /started again by itself/], [{ sleep: { arm_fails: 1 } }, /button or its alarm clock/], [{ battery_locked: true }, /battery .* nearly empty/]];
  for (const [say, re] of all) { const t = troubles({ ...infoOf('1.3.0', MAC), ...say }); assert.equal(t.length, 1, JSON.stringify(say)); assert.match(t[0], re); }
  const t = troubles({ ...infoOf('1.3.0', MAC), store: 'error', settings_ok: false, stuck: 5, crashes: 2, sleep: { arm_fails: 4 }, battery_locked: true, update: 'trial' }); assert.equal(t.length, 7); assert.equal(t[0], UNREADABLE, 'the worst first');
  assert.equal(troubles({ ...infoOf('1.3.0', MAC), store: 'error', lost: true })[0], LOST); assert.ok(troubles({ ...infoOf('1.1.0', MAC), update: 'trial' }).includes(CHECKING));
  // in safe mode nothing else that it says means anything
  assert.equal(troubles({ ...infoOf('1.3.0', MAC), safe_mode: true, store: 'error', settings_ok: false, crashes: 4 }).length, 1); assert.match(troubles({ ...infoOf('1.0.0', MAC), safe_mode: true })[0], /safe mode/);
});
test('S7 nothing is called erased before the frame says that nothing is left', () => {
  const i = infoOf('1.3.0', MAC); assert.equal(leftover(i), ''); assert.match(leftover({ ...i, erasing: 7 }), /still erasing .*7 to go/); assert.match(leftover({ ...i, foreign: 7 }), /old data .*Delete all/); assert.match(leftover({ ...i, foreign: 7, erasing: 2 }), /still erasing/);
  for (const fw of ['1.0.0', '1.1.0', '1.2.0']) assert.match(leftover(infoOf(fw, MAC)), /cannot say/, fw + ' does not know about old data');
  assert.equal(ghost(i), ''); assert.match(ghost({ ...i, replacing: true }), /may still be on the screen/); assert.match(ghost({ ...i, replacing: true, busy: true }), /being replaced/); assert.match(ghost({ ...i, replacing: true, stuck: 3 }), /Show next photo/);
  assert.equal(low(i), ''); assert.match(low({ ...i, battery_low: true }), /low/); assert.ok(works(i) && !works({ ...i, store: 'error' }) && !works({ ...i, safe_mode: true })); assert.ok(settled(i) && settled(infoOf('1.0.0', MAC)) && !settled({ ...i, update: 'unknown' }));
});
test('S7 "Delete all": the question says what will be erased, and only a frame that says so is empty', () => {
  const i = infoOf('1.3.0', MAC), ask = more => { const q = everything({ ...i, ...more }, '"Anna" (' + MAC + ')'); assert.match(q.text, /"Anna" \(.*This cannot be undone\. The picture on the screen stays until/); return q; };
  assert.match(ask({ photos: 1 }).text, /^The photo on .* will be deleted\./); assert.match(ask({ photos: 5, foreign: 3 }).text, /^All 5 photos on .* together with the old data .*original software/); assert.match(ask({ foreign: 3 }).text, /list .* is empty, but its memory still holds old data/);
  assert.match(ask({ erasing: 3 }).text, /Whatever is left/); assert.match(ask({ foreign: undefined }).text, /Whatever is left/, 'version 1.2.0 does not say'); assert.match(ask({}).text, /says that no picture is left/); const lost = ask({ store: 'error', lost: true }); assert.match(lost.text, /damaged .*Everything .* erased/); assert.match(lost.title, /Start over/);
  assert.ok(clean(i)); for (const more of [{ photos: 1 }, { erasing: 1 }, { foreign: 1 }, { damaged: 1 }, { store: 'error' }, { safe_mode: true }, { foreign: undefined }]) assert.ok(!clean({ ...i, ...more }), JSON.stringify(more)); for (const fw of ['1.0.0', '1.1.0', '1.2.0']) assert.ok(!clean(infoOf(fw, MAC)), fw + ' cannot promise that');
});

test('R7 S9 one piece of work at a time, in order; the photo that somebody looks at comes next; one that fails stops nobody', async () => {
  const line = new Line(), done = []; let now = 0, most = 0; const work = (name, ms = 2) => async () => { most = Math.max(most, ++now); await new Promise(r => setTimeout(r, ms)); now--; done.push(name); if (name === 'bad') throw new Error('bad'); return name; };
  const all = [line.run(work('a', 10)), line.run(work('bad')).catch(e => 'error: ' + e.message), line.run(work('c')), line.run(work('looked at'), true)]; assert.deepEqual(await Promise.all(all), ['a', 'error: bad', 'c', 'looked at']);
  assert.equal(most, 1); assert.deepEqual(done, ['a', 'looked at', 'bad', 'c']); assert.equal(await line.run(work('later')), 'later', 'and it goes on afterwards');
});
test('S9 room for photos: what is in the list, what comes in, and the work on it count together, before it is begun', () => {
  const photo = (size, more) => ({ blob: { size }, src: null, w: 2400, h: 1800, ...more }), fits = (...a) => { try { checkRoom(...a); return true; } catch (e) { assert.ok(e instanceof NoRoom); return false; } };
  assert.ok(fits([], photo(600e6)) && !fits([photo(600e6)], photo(600e6)), 'the second one of 600 MB is not let in: with it that would be more than ' + ROOM.kept); assert.ok(!fits([photo(1e9), photo(1e9)], null), 'nothing goes on when the limit is passed already');
  const full = Array.from({ length: ROOM.photos }, () => photo(2.4e6)); assert.ok(fits(full.slice(1), photo(2.4e6)), 'a whole frame full of photos of the usual size');
  assert.ok(fits(full, null, 17 * LIMITS.heicPixels + 4 * 2400 * 2400), 'the largest iPhone photo beside them'); assert.ok(!fits(full, null, 1.3e9), 'but not anything'); assert.ok(!fits([], null, NaN) && !fits([photo(undefined)], null), 'nor what cannot be counted');
  const open = photo(2.4e6, { src: {} }), room = ROOM.all - [...full.slice(1), open].reduce((n, p) => n + p.blob.size + 510000 + (p.src ? 4 * p.w * p.h : 0), 0); assert.ok(fits([...full.slice(1), open], null, room) && !fits([...full.slice(1), open], null, room + 1), 'the photo that is open in the editor counts with every pixel');
});

/** The browser's storage, as far as it is used here. */
const shelf = () => { const m = new Map(); return { get length() { return m.size; }, key: i => [...m.keys()][i], getItem: k => m.get(k) ?? null, setItem: (k, v) => { m.set(k, String(v)); }, removeItem: k => { m.delete(k); }, m }; };
test('S8 an upload without an answer is remembered until the frame has said what became of it', () => {
  const s = shelf(), a = new Tickets(() => s), t = { tx: 77, crc: 0xFFFFFFF0, added: 1800000000, sent: false }, u = { tx: 5, crc: 9, added: 1700000000, sent: false }; s.setItem('picpak.frames', MAC); s.setItem('picpak.sent.' + MAC + '.x.y', 'junk');
  a.keep(MAC, t); a.keep(MAC, u); a.keep(OTHER, t); assert.ok(!a.loose, 'closing the page loses nothing');
  const b = new Tickets(() => s), all = b.of(MAC); assert.deepEqual(all, [{ ...u, sent: true }, { ...t, sent: true }], 'the page was opened again: the oldest first, as something that may have arrived');
  b.drop(MAC, all[1]); assert.deepEqual(b.of(MAC).map(x => x.tx), [5]); assert.deepEqual(b.of(OTHER).map(x => x.tx), [77], 'the same picture on another frame is another matter'); b.drop(MAC, all[0]); assert.deepEqual(new Tickets(() => s).of(MAC), []); assert.equal(s.getItem('picpak.frames'), MAC, 'nothing else is touched');
  // version 1.0 is sent no number; the ticket is found again nevertheless
  b.keep(MAC, t); t.tx = 0; b.drop(MAC, t); assert.deepEqual(b.of(MAC), []);
});
test('S8 a browser that keeps nothing: the open page remembers, and warns before it is closed', () => {
  for (const storage of [() => { throw new Error('SecurityError'); }, () => { const s = shelf(); return { ...s, length: 0, setItem() { throw new Error('QuotaExceededError'); }, getItem: () => null }; }, () => ({ length: 0, setItem() {}, getItem: () => null, removeItem() {} })]) {
    const a = new Tickets(storage), t = { tx: 7, crc: 8, added: 9 }; assert.ok(!a.loose); a.keep(MAC, t); assert.deepEqual(a.of(MAC), [{ ...t, sent: true }]); assert.ok(a.loose); a.drop(MAC, t); assert.deepEqual(a.of(MAC), []); assert.ok(!a.loose);
  }
});
