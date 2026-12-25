// SPDX-License-Identifier: MIT
// The parts of the page that need no browser: what it says about a frame, uploads without an answer, the waiting line, room for photos. And its guide, docs/USER_GUIDE.md.
import test from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readFileSync } from 'node:fs';
import { troubles, leftover, ghost, low, places, works, settled, knows, takes, clears, clean, everything, INSTALLER, LOST, SAFE, UNREADABLE, CHECKING } from '../src/health.js';
import { Line } from '../src/jobs.js';
import { checkRoom, NoRoom, ROOM, turnOver } from '../src/photo.js';
import { pack } from '../src/pixels.js';
import { LIMITS, checkPicture } from '../src/sniff.js';
import { Tickets } from '../src/tickets.js';
import { infoOf } from './helpers/frame.mjs';
const MAC = '02:00:00:00:00:01', OTHER = '02:00:00:00:00:02', FW = ['1.2.0', '1.3.0', '1.4.0', '1.5.0'];

test('S9 a healthy frame of any version has nothing to complain about', () => {
  for (const fw of FW) assert.deepEqual(troubles(infoOf(fw, MAC)), [], fw);
  for (const more of [{ photos: 404, free: 0 }, { panel: { ever: true, ok: true } }, { panel: { ever: false, ok: false } }, { battery_mv: -1, battery_pct: -1 }, { crashes: 0 }, { busy: true, pending: 5 }, { foreign: 300 }, { erasing: 9, replacing: true }, { held: 30 }, { other: 'original' }, { shown: 0xFFFFFFFB, pending: 0xFFFFFFFB }]) assert.deepEqual(troubles({ ...infoOf('1.4.0', MAC), ...more }), [], JSON.stringify(more));
});
test('S9 every problem that a frame can report is told, and together with the others', () => {
  const all = [[{ store: 'error' }, /photo memory .* cannot be read/], [{ store: 'error', lost: true }, /list of photos .* damaged.*Delete all/], [{ store: 'new' }, /getting ready for its first photos/], [{ update: 'trial' }, /not finished checking/], [{ update: 'unknown' }, /not finished checking/], [{ settings_ok: false }, /settings .* cannot be read/],
    [{ unreadable: 1 }, /cannot read 1 photo /], [{ unreadable: 3 }, /cannot read 3 photos /], [{ damaged: 2 }, /cannot read 2 photos/], [{ blocked: 7, unreadable: 1 }, /waits with the next photo because of it.*marked there.*Delete it/], [{ stuck: 1 }, /screen .* again by itself/], [{ stuck: 3 }, /screen .* only when you ask for it: press its button once, or click "Show next photo"/], [{ panel: { ever: true, ok: false } }, /screen .* again by itself/],
    [{ crashes: 1 }, /started again by itself/], [{ sleep: { arm_fails: 1 } }, /button or its alarm clock/], [{ battery_locked: true }, /battery .* nearly empty/]];
  for (const fw of ['1.3.0', '1.4.0', '1.5.0']) for (const [say, re] of all) { const t = troubles({ ...infoOf(fw, MAC), ...say }); assert.equal(t.length, 1, JSON.stringify(say)); assert.match(t[0], re); assert.doesNotMatch(t[0], /leaves (it|them) out/, 'no version is said to pass over a photo'); }
  for (const [fw, alone] of [['1.3.0', false], ['1.4.0', false], ['1.5.0', true]]) assert.equal(/Without a computer it also tries that by itself, but only once a day\./.test(troubles({ ...infoOf(fw, MAC), stuck: 3 })[0]), alone, fw + ': whether a frame whose screen does not answer still draws by itself');
  assert.equal(troubles({ ...infoOf('1.4.0', MAC), blocked: 7, unreadable: 3 }).length, 2, 'one of three keeps the round waiting: the others are told as well');
  const t = troubles({ ...infoOf('1.4.0', MAC), store: 'error', settings_ok: false, stuck: 5, crashes: 2, sleep: { arm_fails: 4 }, battery_locked: true, update: 'trial' }); assert.equal(t.length, 7); assert.equal(t[0], UNREADABLE, 'the worst first');
  assert.equal(troubles({ ...infoOf('1.3.0', MAC), store: 'error', lost: true })[0], LOST); assert.ok(troubles({ ...infoOf('1.2.0', MAC), update: 'trial' }).includes(CHECKING));
  // in safe mode nothing else that it says means anything
  assert.deepEqual(troubles({ ...infoOf('1.4.0', MAC), safe_mode: true, store: 'error', settings_ok: false, crashes: 4 }), [SAFE]); assert.match(SAFE, /tries again\. If safe mode comes back, open install\.html\./); assert.match(INSTALLER, /^install\.html\. That file lies in the same place where you got this page\.$/);
});
test('a frame that has crashed again and again: since 1.5 it tries a normal start by itself, but not at a computer, and it answers its button in another way until then', () => {
  const i = infoOf('1.5.0', MAC), safe = s => { const t = troubles({ ...i, safe_mode: true, crashes: 4, settings_ok: false, again_s: s }); assert.equal(t.length, 1); return t[0]; };
  for (const [s, when] of [[0, ''], [50, ', in about a minute'], [890, ', in about 15 minutes'], [3600, ', in about 60 minutes'], [21000, ', in about 6 hours'], [86000, ', in about 24 hours']]) assert.match(safe(s), new RegExp(`safe mode\\. .*press its button once: then it tries again\\. If its light flashes five times after that press, that is how it should be\\. As long as the frame is plugged into a computer, it does not try that by itself\\. Without a computer it does${when}\\. If safe mode comes back, open install\\.html`));
  assert.equal(safe(-1), SAFE); assert.doesNotMatch(SAFE, /five times|by itself/, 'an older frame does neither');
  // It has started normally, and nobody knows yet whether that works: one message, and not the one for a single crash. This is what the program says then (guard_core.h, app_again_s): a press leaves 3 of them on the count, a start by the timer all of them, and there is no
  // next try to come. The page and the program on the simulated board: board.mjs, row
  for (const crashes of [3, 4, 9]) for (const fw of FW) { const t = troubles({ ...infoOf(fw, MAC), crashes }); assert.equal(t.length, 1); assert.match(t[0], /^The frame had a problem several times in a row\. Now it has started normally and tries whether that works\. Leave it plugged in for a few minutes\./); }
  for (const crashes of [1, 2]) assert.match(troubles({ ...i, crashes })[0], /^The frame had a problem a short while ago and started again by itself\./);
});
test('the settings lie in three places, and since 1.5 the frame says how many of them are in order: with two everything works, and that is no complaint', () => {
  const i = infoOf('1.5.0', MAC); for (const fw of FW) assert.equal(places(infoOf(fw, MAC)), '', fw + ': nothing to say'); for (const n of [2, 1, 0]) assert.deepEqual(troubles({ ...i, settings_places: n }), [], `${n}: no complaint`);
  assert.match(places({ ...i, settings_places: 2 }), /three places, and one of them is out of order just now\. Everything works all the same, and you do not have to do anything: the frame puts that right by itself if it can\. Until then an update may fail\. Then the frame goes back by itself to the version that it has now\.$/);
  assert.match(places({ ...i, settings_places: 1 }), /two of them are out of order just now\. It still knows its settings, but perhaps it cannot take new ones now: /); assert.match(places({ ...i, settings_places: 0 }), /all of them are out of order/);
  assert.equal(places({ ...i, settings_places: 1, settings_ok: false }), '', 'nobody knows them: that is a complaint of its own'); assert.match(troubles({ ...i, settings_places: 1, settings_ok: false })[0], /nobody knows them/);
});
test('Q1 a list that cannot be read may only be damaged for the moment: what helps comes first, and "Delete all" last, with what it costs', () => {
  const at = ['Nothing is deleted', 'Unplug it, wait a minute, plug it in again, press its button once and connect it again', 'Only if this message is still there after that: "Delete all"', 'Everything in its photo memory is erased then, and you have to send your photos again'].map(x => LOST.indexOf(x)); assert.ok(at.every((n, k) => n > (at[k - 1] ?? 0)), at.join());
  assert.match(everything({ ...infoOf('1.4.0', MAC), store: 'error', lost: true }, 'it').text, /Have you unplugged the frame, waited a minute.*If it can read the list then, all photos are there again\./);
});
test('a photo memory that cannot be read, and no word of a lost list: the last way out is "Delete all" there, too, but the fault may pass, and that is said first', () => {
  const inOrder = (s, list) => { const at = list.map(x => s.indexOf(x)); assert.ok(at.every((n, k) => n > (at[k - 1] ?? -1)), at.join() + ': ' + s); }, last = '"Delete all" on the page "On the frame"', TRY = 'nplug the frame, wait a minute, plug it in again and press its button';
  for (const fw of FW) {
    const i = infoOf(fw, MAC), bad = { ...i, store: 'error' }, [says] = troubles(bad); assert.ok(clears(i) && clears({ ...i, busy: true }), 'a list that can be read');
    // 1.2 refuses it (cmd_clear there), so nobody is sent there
    if (fw === '1.2.0') { assert.ok(!clears(bad)); assert.equal(says, UNREADABLE); continue; } assert.ok(clears(bad), fw); assert.ok(says.startsWith(UNREADABLE + ' ')); inOrder(says, ['Nothing is deleted', TRY, 'try it once more on another day', 'Only if that does not help either', last, 'Everything in its photo memory is erased then, and you have to send your photos again']);
    // Not while it draws, but it is said all the same: that is over in a minute. Where the frame refuses it, or the settings come first, it is neither offered nor said
    assert.ok(!clears({ ...bad, busy: true })); assert.equal(troubles({ ...bad, busy: true })[0], says); assert.ok(clears({ ...bad, pending: 5 }), 'what it cannot draw may wait for good');
    for (const more of [{ update: 'trial' }, { update: 'unknown' }, { settings_ok: false }]) { assert.ok(!clears({ ...bad, ...more }), JSON.stringify(more)); assert.equal(troubles({ ...bad, ...more })[0], UNREADABLE); } assert.ok(!clears({ ...bad, safe_mode: true })); if (fw !== '1.3.0') assert.ok(!clears({ ...i, store: 'new' }));
    for (const more of [{}, { busy: true }]) assert.ok(clears({ ...bad, lost: true, ...more }), 'a lost list, as before'); assert.equal(troubles({ ...bad, lost: true })[0], LOST);
    // After a write that has failed it still counts its photos. All the same this is not the question for a list that can be read, nor the one for an empty one
    for (const photos of [0, 5]) { const q = everything({ ...bad, photos }, 'it'); assert.equal(q.title, 'Start over with an empty frame?'); assert.equal(q.yes, 'Delete all'); assert.doesNotMatch(q.text, /is empty|All 5/); inOrder(q.text, ['cannot be read at the moment', 'That may pass, and then all photos are there again', TRY, 'once more on another day', 'everything in its photo memory is erased', 'you have to send your photos again', 'This cannot be undone']); }
  }
});
test('Q5 Q7 what nobody knows is not known, and no photo goes to a frame that takes none', () => {
  const [old, now] = ['1.3.0', '1.4.0'].map(fw => infoOf(fw, MAC)); assert.ok(knows(now) && !knows({ ...now, settings_ok: false })); assert.ok(takes(old) && takes(now)); assert.ok(takes({ ...old, settings_ok: false }), 'before 1.4 the settings had nothing to do with it'); assert.ok(!takes({ ...now, settings_ok: false, settings_gen: 0 }));
  for (const more of [{ store: 'new' }, { store: 'error' }, { safe_mode: true }, { update: 'trial' }]) assert.ok(!takes({ ...now, ...more }), JSON.stringify(more)); assert.match(troubles({ ...now, settings_ok: false, settings_gen: 0 })[0], /the frame takes no new photos/); assert.doesNotMatch(troubles({ ...old, settings_ok: false })[0], /no new photos/);
});
test('S7 nothing is called erased before the frame says that nothing is left', () => {
  const i = infoOf('1.3.0', MAC); assert.equal(leftover(i), ''); assert.match(leftover({ ...i, erasing: 7 }), /still erasing .*7 to go/); assert.match(leftover({ ...i, foreign: 7 }), /old data .*Delete all/); assert.match(leftover({ ...i, foreign: 7, erasing: 2 }), /still erasing/);
  assert.match(leftover(infoOf('1.2.0', MAC)), /cannot say/, 'version 1.2 does not know about old data');
  assert.equal(ghost(i), ''); assert.match(ghost({ ...i, replacing: true }), /may still be on the screen/); assert.match(ghost({ ...i, replacing: true, busy: true }), /being replaced/); assert.match(ghost({ ...i, replacing: true, stuck: 3 }), /Show next photo/);
  assert.equal(low(i), ''); assert.match(low({ ...i, battery_low: true }), /low/); assert.ok(works(i) && !works({ ...i, store: 'error' }) && !works({ ...i, safe_mode: true })); assert.ok(settled(i) && !settled({ ...i, update: 'unknown' }));
});
test('S7 "Delete all": the question says what will be erased, and only a frame that says so is empty', () => {
  const i = infoOf('1.3.0', MAC), ask = more => { const q = everything({ ...i, ...more }, '"Anna" (' + MAC + ')'); assert.match(q.text, /"Anna" \(.*This cannot be undone\. The picture on the screen stays until/); return q; };
  assert.match(ask({ photos: 1 }).text, /^The photo on .* will be deleted\./); assert.match(ask({ photos: 5, foreign: 3 }).text, /^All 5 photos on .* together with the old data .*original software/); assert.match(ask({ foreign: 3 }).text, /list .* is empty, but the part of its memory that Shoebox uses still holds old data/);
  assert.match(ask({ erasing: 3 }).text, /Whatever is left/); assert.match(ask({ foreign: undefined }).text, /Whatever is left/, 'version 1.2.0 does not say'); assert.match(ask({}).text, /says that no picture is left in the part of its memory that Shoebox uses/); const lost = ask({ store: 'error', lost: true }); assert.match(lost.text, /damaged .*everything .* erased/); assert.match(lost.title, /Start over/);
  assert.ok(clean(i)); for (const more of [{ photos: 1 }, { erasing: 1 }, { foreign: 1 }, { damaged: 1 }, { store: 'error' }, { safe_mode: true }, { foreign: undefined }]) assert.ok(!clean({ ...i, ...more }), JSON.stringify(more)); assert.ok(!clean(infoOf('1.2.0', MAC)), 'version 1.2 cannot promise that');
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
  const s = shelf(), a = new Tickets(() => s), t = { tx: 77, crc: 0xFFFFFFF0, added: 1800000000, turns: 3, sent: false }, u = { tx: 5, crc: 9, added: 1700000000, turns: 0, sent: false }; s.setItem('picpak.frames', MAC); s.setItem('picpak.sent.' + MAC + '.x.y', 'junk');
  a.keep(MAC, t); a.keep(MAC, u); a.keep(OTHER, t); assert.ok(!a.loose, 'closing the page loses nothing');
  const b = new Tickets(() => s), all = b.of(MAC); assert.deepEqual(all, [{ ...u, sent: true }, { ...t, sent: true }], 'the page was opened again: the oldest first, as something that may have arrived');
  b.drop(MAC, all[1]); assert.deepEqual(b.of(MAC).map(x => x.tx), [5]); assert.deepEqual(b.of(OTHER).map(x => x.tx), [77], 'the same picture on another frame is another matter'); b.drop(MAC, all[0]); assert.deepEqual(new Tickets(() => s).of(MAC), []); assert.equal(s.getItem('picpak.frames'), MAC, 'nothing else is touched');
  // one that version 1.3 of this page has kept: it did not write down which side is up. So nobody knows, and it is not taken for "wide"
  s.setItem(`picpak.sent.${MAC}.12.1700000001`, '34'); assert.deepEqual(b.of(MAC), [{ tx: 34, crc: 12, added: 1700000001, turns: undefined, sent: true }]); b.drop(MAC, b.of(MAC)[0]); assert.deepEqual(b.of(MAC), []);
});
test('S8 a browser that keeps nothing: the open page remembers, and warns before it is closed', () => {
  for (const storage of [() => { throw new Error('SecurityError'); }, () => { const s = shelf(); return { ...s, length: 0, setItem() { throw new Error('QuotaExceededError'); }, getItem: () => null }; }, () => ({ length: 0, setItem() {}, getItem: () => null, removeItem() {} })]) {
    const a = new Tickets(storage), t = { tx: 7, crc: 8, added: 9, turns: 1 }; assert.ok(!a.loose); a.keep(MAC, t); assert.deepEqual(a.of(MAC), [{ ...t, sent: true }]); assert.ok(a.loose); a.drop(MAC, t); assert.deepEqual(a.of(MAC), []); assert.ok(!a.loose);
  }
});
test('an upright photo for the other side of the frame: the same dots, each in the opposite place, as if it had been made for that side', () => {
  let x = 1; const codes = Uint8Array.from({ length: 120000 }, () => (x = Math.imul(x, 1103515245) + 12345 >>> 0) >>> 16 & 3), [right, left] = [1, 3].map(turns => pack(codes, turns));
  assert.deepEqual(turnOver(right), left); assert.deepEqual(turnOver(left), right); assert.notDeepEqual(right, left);
});

// ---- docs/USER_GUIDE.md. Somebody looks for a message in it word by word, and for a button by its name. So what stands in quotation marks there is on the page, and it is the whole name or
// sentence: where the guide leaves something out, or the page puts something in, there is "…" (or "3 photos"). What is slanted is on the screen of the frame, or belongs to the browser ----
const ROOT = new URL('../../', import.meta.url), read = f => readFileSync(new URL(f, ROOT), 'utf8'), flat = s => s.replace(/\s+/g, ' ').trim(), bare = s => s.replace(/[.,:;]$/, '');
const GUIDE = flat(read('docs/USER_GUIDE.md').replace(/```[^]*?```|`[^`\n]*`/g, ' ')), quoted = [...new Set([...GUIDE.matchAll(/"([^"]+)"/g)].map(m => bare(m[1])))], SLANTED = /(?<!\*)\*([^*]+)\*(?!\*)/g;
/** Everything that this page can say, and nothing of the installer page: names of buttons, sentences. What it puts in itself is "…". */
const PIECES = (() => {
  const all = new Set(), add = t => { t = flat(t.replace(/<[^>]*>/g, '').replace(/&amp;/g, '&')); for (const x of [t, ...t.split(/(?<=[.?!:])\s+/)]) all.add(bare(x)); }, html = read('web/src/index.html');
  for (const tag of ['button', 'h2', 'p', 'b', 'li', 'label', 'legend', 'span', 'strong', 'small', 'summary']) for (const [, t] of html.matchAll(new RegExp(`<${tag}\\b[^>]*>([^]*?)</${tag}>`, 'g'))) add(t);
  for (const f of ['ui', 'health', 'photo', 'jobs', 'link', 'tickets', 'protocol', 'approach', 'flasher']) for (const [, x, y] of read(`web/src/${f}.js`).matchAll(/'((?:[^'\\\n]|\\.)*)'|`((?:[^`\\]|\\.)*)`/g)) add((x ?? y).replace(/\$\{(?:[^{}]|\{[^{}]*\})*\}/g, '…'));
  return [...all];
})();
const put = s => s.replace(/\b\d+ photos?\b/g, '…'), like = q => new RegExp('^' + q.split('…').map(x => put(x.trim()).replace(/[.*+?^${}()|[\]\\]/g, '\\$&')).join('.*') + '$'), says = q => PIECES.some(x => like(q).test(x));
test('the guide: every message and every button that it names is on this page, whole and word for word', () => {
  assert.deepEqual(quoted.filter(q => !says(q)), []); assert.ok(quoted.length > 40, `only ${quoted.length} names found`);
  for (const q of ['Send', 'Delete', 'Show now', 'Delete 3 photos', 'Check the frame', 'The frame does not reply', 'The settings of the frame cannot be read']) assert.equal(says(q), ['Delete', 'Show now'].includes(q), `"${q}"`);
});
test('the guide: what is slanted is on the screen of the frame, or it is a name in the browser', () => {
  const screen = flat([...read('fw/main/main.c').matchAll(/"((?:[^"\\\n]|\\.)*)"/g)].map(m => m[1]).join(' ')), names = [...GUIDE.matchAll(SLANTED)].map(m => bare(m[1]));
  assert.deepEqual(names.filter(n => !screen.includes(n)).sort(), ['Connect', 'Open with → Chrome', 'Slanted']); assert.ok(names.length > 5);
});
test('the guide knows every message after which the owner has to decide something, and its links and pictures are there', () => {
  const first = m => bare(m.split(/(?<=\.)\s/)[0]), all = [LOST, UNREADABLE, SAFE, CHECKING, ...FW.flatMap(fw => [{ settings_ok: false }, { blocked: 7, unreadable: 1 }, { unreadable: 1 }, { stuck: 3 }].flatMap(x => troubles({ ...infoOf(fw, MAC), ...x })))].map(first);
  assert.deepEqual([...new Set(all)].filter(m => !quoted.some(q => like(q).test(put(m)))), []);
  const anchors = f => [...read(f).matchAll(/^#+ (.*)$/gm)].map(m => m[1].toLowerCase().replace(/[^\w -]/g, '').replace(/ /g, '-')), links = [...GUIDE.matchAll(/\]\(([^)]+)\)/g)].map(m => m[1].split('#')); assert.ok(links.length > 10);
  for (const [file, at] of links) { assert.ok(!file || existsSync(new URL('docs/' + file, ROOT)), file); if (at) assert.ok(anchors('docs/' + (file || 'USER_GUIDE.md')).includes(at), `${file}#${at}`); }
});
test('a photo that is too big: the numbers in the message say why', () => {
  const says = (w, h) => { const b = new Uint8Array(40); b.set([0x89, 0x50, 0x4E, 0x47, 13, 10, 26, 10, 0, 0, 0, 13, 0x49, 0x48, 0x44, 0x52]); const v = new DataView(b.buffer); v.setUint32(16, w); v.setUint32(20, h); try { checkPicture(b); return ''; } catch (e) { return e.message; } };
  assert.equal(says(8000, 8000), ''); assert.match(says(8001, 8000), /8001 × 8000, 64\.1 megapixels\)\. Up to 64 megapixels are possible/); assert.match(says(16000, 12000), /, 192 megapixels\)/);
  assert.equal(says(20000, 100), ''); assert.match(says(20001, 100), /\(20001 × 100\)\. Up to 20000 pixels on each side are possible/);
});
test('a picture from a web page (AVIF) is no iPhone photo, although it comes in the same boxes', () => {
  const u32 = n => [n >>> 24, n >> 16 & 255, n >> 8 & 255, n & 255], T = s => [...s].map(c => c.charCodeAt(0)), box = (t, ...b) => [...u32(b.length + 8), ...T(t), ...b];
  const file = (...brands) => new Uint8Array([...box('ftyp', ...T(brands[0]), 0, 0, 0, 0, ...brands.slice(1).flatMap(T)), ...box('meta', 0, 0, 0, 0, ...box('iprp', ...box('ipco', ...box('ispe', 0, 0, 0, 0, ...u32(640), ...u32(480))))), ...Array(40).fill(0)]);
  for (const l of [['avif', 'avif', 'mif1', 'miaf'], ['avis', 'msf1', 'mif1'], ['avif', 'heic', 'mif1'], ['mif1', 'avif', 'miaf']]) assert.throws(() => checkPicture(file(...l)), /^Error: This file is not a photo that can be opened here \(JPEG, PNG, WebP or HEIC\)\.$/, l.join());
  for (const l of [['heic', 'mif1', 'heic'], ['mif1', 'heic', 'miaf'], ['mif1', 'miaf'], ['msf1', 'hevc']]) assert.deepEqual([checkPicture(file(...l)).type, checkPicture(file(...l)).w], ['heic', 640], l.join());
});
