// SPDX-License-Identifier: MIT
// Going back and the rescue on a memory with worn-out places: what the original can start without must not hold it up, and nothing is called worn out that is not (installer.js, spread).
// The judge knows which places are bad and what the copy has there. The simulated flash is that of installer.test.mjs, with places that take nothing, that cannot be erased, or that fail for a while (sim.mjs, wear).
import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { registerHooks } from 'node:module';
import { receipt } from './helpers/frame.mjs';
import { CFG, Cut, LIST, S, SLOTS, SLOT_SIZE, SimFlash, USUAL, entry, flasherOn, outcome, place, program, record, run, says, stockImage, wear, writeList } from './helpers/sim.mjs';
// As in installer.test.mjs: the sums of the copy, which nothing here changes, are kept, and where the flash is the same as the copy its sum is, too. isBlank() says the same as in the page, but some ten times as fast: it would take half of the time
const quick = r => ({ ...r, source: String(r.source).replace('isBlank = b => b.every(v => v === 0xFF)', 'isBlank = b => { for (let i = 0; i < b.length; i++) if (b[i] !== 0xFF) return false; return true; }') });
registerHooks({ load: (url, ctx, next) => url.endsWith('/src/stock.js') ? quick(next(url, ctx)) : url.endsWith('/src/md5.js') ? { format: 'module', shortCircuit: true, source: `import { createHash } from 'node:crypto'; const sum = b => createHash('md5').update(b).digest('hex');
  export const md5 = b => { if (b.buffer !== globalThis.COPY.buffer) return sum(b); const k = b.byteOffset + ' ' + b.length, kept = globalThis.SUMS; if (!kept.has(k)) kept.set(k, sum(b)); return kept.get(k); };` } : next(url, ctx) });
const image = globalThis.COPY = stockImage(), digest = crypto.subtle.digest.bind(crypto.subtle); globalThis.SUMS = new Map(); let whole; crypto.subtle.digest = (how, b) => (b.buffer === image.buffer && b.length === image.length ? whole ??= digest(how, b) : digest(how, b));
const { md5 } = await import('../src/md5.js'), { Stop } = await import('../src/protocol.js'), { Installer, KNOWN_LOADERS } = await import('../src/installer.js');
KNOWN_LOADERS.add(createHash('sha256').update(image.subarray(0, 0x8000)).digest('hex'));
const RECEIPT = 0x4F000, END = 0x1000000, WORN = 64, OURS = 'picpak_family', app = v => new Uint8Array(program(OURS, v, 40000, 21)), pkg = { manifest: { version: '1.5.1', app: { file: 'app' } }, files: { app: app('1.5.1') } };
const dice = seed => { let x = Math.imul(seed + 1, 2654435761) >>> 0 || 1; return n => { x ^= x << 13; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x % n; }; };

/** A memory with worn-out places: bad says which (sim.mjs, wear) */
const tired = (b, bad = []) => { const f = new SimFlash(b); f.bad = new Map(bad); return wear(f, f.bad); };
const same = (f, o, n) => !f.b.compare(image, o, o + n, o, o + n);
/** A frame with Shoebox beside the original, and photos of it in the memory. dead: nothing starts any more */
function frame({ dead = false } = {}) {
  const f = tired(image), b = f.b; b.fill(0xFF, SLOTS[1], SLOTS[1] + SLOT_SIZE); Buffer.from(app('1.5.0')).copy(b, SLOTS[1]); record(4, 2).copy(b, 0x4A000); receipt('02:00:00:00:00:01', image).copy(b, RECEIPT);
  for (let k = 0; k < 3; k++) place(k, entry(1, 1), entry(2, 2, { ...USUAL, name: 'Oma' })).copy(b, CFG + k * S); writeList(b, 5); const r = dice(7); for (let o = LIST + 0x10000; o < LIST + 0xD0000; o += 512) b.writeUInt32LE(r(4294967295), o);
  if (dead) for (const o of SLOTS) b.fill(0xFF, o, o + SLOT_SIZE); return f;
}
const on = async f => { const i = await flasherOn(Installer, f, pkg, { running: says(f) ?? null }), { sum } = i; i.sum = async (o, n) => (same(f, o, n) ? md5(image.subarray(o, o + n)) : sum(o, n)); return i; };
const goes = async (f, { dead = false, progress = () => {}, ...how } = {}) => { const i = await on(f); try { return dead ? await i.rescue(image, progress, { dead: true, ...how }) : await i.restore(image, progress, how); } catch (e) { throw e.cause instanceof Cut ? e.cause : e; } finally { f.noted = i.worn; } };
/** Where the frame is not as in the copy */
const differs = f => { const l = []; for (let o = 0; o < END; o += S) if (!same(f, o, S)) l.push(o); return l; }, hex = l => l.map(o => o.toString(16)).join(' ');
/** It is over: exactly these places are named, everything else is as in the copy, and the original starts. */
async function back(f, end, worn, what, left = []) {
  assert.deepEqual([hex(end.worn), hex(end.left)], [hex(worn), hex(left)], `${what}: what is said`); assert.deepEqual(hex(differs(f)), hex([...left, ...worn].sort((a, b) => a - b)), `${what}: what is so`);
  const p = outcome(f).at(-1); assert.ok(p?.works && p.project === 'PicPak' && p.slot === 0, `${what}: the original does not start`); if (!left.length) assert.equal((await (await on(f)).situation()).state, 'original', what);
}
/** So many places at random, where the copy has something else than what is there, or where it cannot be erased */
function spots(f, n, r, kinds = ['nothing', 'erase']) {
  const l = new Set(); while (l.size < n) { const o = LIST + S * r((END - LIST) / S); if (!f.bad.has(o)) { f.bad.set(o, kinds[r(kinds.length)]); if (same(f, o, S)) f.b.fill(0x5A, o + 8 * r(500), o + S); l.add(o); } } return [...l].sort((a, b) => a - b);
}

for (const dead of [true, false]) test(`one place among the pictures takes nothing, ${dead ? 'and nothing starts on the frame: the rescue gets to its end all the same' : 'and Shoebox runs: going back gets to its end all the same'}`, async t => {
  for (const how of ['nothing', 'erase']) for (const o of [0x3A0000, LIST, END - S]) {
    const f = frame({ dead }), sound = frame({ dead }); f.b.fill(0x5A, o + 16, o + 200); f.bad.set(o, how); const end = await goes(f, { dead }); await back(f, end, [o], `${how} at ${o.toString(16)}`);
    await back(sound, await goes(sound, { dead }), [], 'and without it'); assert.ok(f.steps.length < 3 * sound.steps.length + 6 * 256 * 2, `${f.steps.length} steps, ${sound.steps.length} without it`); if (o === 0x3A0000) t.diagnostic(`${how}: ${f.steps.length} steps, without it ${sound.steps.length}`);
    // Once more on a frame that is through: only somebody who knows of that place hears that all is well
    await back(f, await goes(f, { worn: end.worn }), [o], 'asked once more'); const n = f.steps.length; await assert.rejects(goes(f), e => e instanceof Stop && e.code === 'not-now'); assert.equal(f.steps.length, n);
  }
});
for (const n of [1, 5, WORN, WORN + 1]) test(`${n} worn-out place${n > 1 ? 's' : ''} at random among the pictures: ${n > WORN ? 'that is no wear any more, and it stops as with any other mistake' : 'all are named, and no other one'}`, async () => {
  for (let seed = 1; seed <= (n > 5 ? 3 : 12); seed++) {
    const r = dice(100 * n + seed), dead = !!(seed & 1), f = frame({ dead }), l = spots(f, n, r), what = `seed ${seed}`;
    if (n > WORN) { await assert.rejects(goes(f, { dead }), e => e instanceof Stop && e.code === 'write' && e.changed, what); assert.equal(outcome(f).at(-1)?.project, dead ? undefined : OURS, what); continue; }
    const seen = []; await back(f, await goes(f, { dead, progress: p => seen.push(p) }), l, what); assert.ok(seen.every((p, i) => !i || p >= seen[i - 1]) && seen.at(-1) === 1 && seen.at(-2) < 1, `${what}: the bar`);
  }
});
for (const dead of [true, false]) test(`the cable comes out at every tenth step of ${dead ? 'the rescue' : 'going back'}, on a memory with three worn-out places: the next try gets to the end, also with a new page, and names the same ones`, async t => {
  const f = frame({ dead }), l = [LIST + S, 0x3A0000, 0x3B7000]; l.forEach((o, i) => { f.b.fill(0x5A, o + 16, o + 200); f.bad.set(o, i ? 'nothing' : 'erase'); }); const first = Buffer.from(f.b), bad = [...f.bad], once = tired(first, bad); await goes(once, { dead }); let n = 0;
  // On another day, with a new page: what the first one had noted is forgotten. Only if everything was done, and just the last word was missing, there is nothing to go on with. Then the page that is still open knows better
  const all = once.steps.length, cuts = [...Array(Math.ceil(all / 10)).keys()].map((i, n) => [10 * i, n % 7]).concat([8, 7, 6, 5, 4, 3, 2, 1].flatMap(k => [0, 1, 2].map(torn => [all - k, torn]))); let over = 0;
  for (const [at, torn] of cuts) {
    const c = tired(first, bad); Object.assign(c, { left: at, torn }); await assert.rejects(goes(c, { dead }), Cut); c.left = Infinity; n++; const { noted } = c, p = run(c), what = `cut at step ${at}, remains ${torn}`; if (!dead) assert.ok(p?.works, `${what}: nothing starts any more`);
    if ((await (await on(c)).situation()).state !== 'original') { await back(c, await goes(c, { dead: !p?.works }), l, what); continue; }
    over++; const steps = c.steps.length; await assert.rejects(goes(c), e => e instanceof Stop && e.code === 'not-now' && /has its original software already/.test(e.why), what); assert.equal(c.steps.length, steps); await back(c, await goes(c, { worn: noted }), l, what);
  }
  assert.ok(over > 0 && over < 20, `${over} of them after everything was done`);
  t.diagnostic(`${n} cuts in ${once.steps.length} steps`);
});
test('a place that fails only for a while is not called worn out, and in the end it has what the copy has', async () => {
  for (const dead of [true, false]) for (const times of [1, 2, 3]) for (const o of [LIST, 0x3A0000, 0xF00000]) { const f = frame({ dead }); f.b.fill(0x5A, o + 16, o + 200); f.bad.set(o, times); await back(f, await goes(f, { dead }), [], `${times} times at ${o.toString(16)}`); }
});
test('what the original needs to start is as strict as before: one place there that takes nothing, and it is not done', async () => {
  for (const o of [0x9000, 0x48000, 0x49000, 0x4B000, SLOTS[0] + 3 * S, SLOTS[1] + 2 * S]) for (const how of ['nothing', 'erase']) {
    const f = frame({ dead: true }); f.b.fill(0x5A, o + 16, o + 200); f.bad.set(o, how); await assert.rejects(goes(f, { dead: true }), e => e instanceof Stop && e.code === 'write', `${how} at ${o.toString(16)}`);
  }
});
test('one of our own places cannot be erased in the end: the original is back, that is said, and no visit after it calls the way back unfinished', async () => {
  for (const how of ['nothing', 'erase']) for (const left of [[CFG], [CFG + S], [CFG + 2 * S], [CFG, CFG + 2 * S], [RECEIPT], [CFG, CFG + S, CFG + 2 * S, RECEIPT]]) for (const worn of [[], [0x3A0000]]) for (const dead of [false, true]) {
    const f = frame({ dead }), what = `${how} at ${hex([...left, ...worn])}`; for (const o of [...left, ...worn]) f.bad.set(o, how); for (const o of worn) f.b.fill(0x5A, o + 16, o + 200);
    await back(f, await goes(f, { dead }), worn, what, left); const s = await (await on(f)).situation(); assert.ok(s.state !== 'going-back' || left.length === 4, `${what}: ${s.state}`); assert.ok(s.actions.includes('restore') || s.fixable, `${what}: ${s.state}, ${s.actions}`);
    await back(f, await goes(f, { dead: false }), worn, `${what}, once more`, left);
  }
});
// What docs/RESTORE.md says about such a frame: an installation is as strict as ever. `old`: the copy that the note names, and the original has been used since. `now`: a new one of what is on the frame
test('Shoebox on a frame where something of ours could not be erased: only the note may stay, and then only with the copy that it names. Otherwise it is not offered, or it stops, and the original goes on working', async () => {
  for (const how of ['nothing', 'erase']) for (const [left, state, old, now] of [[[CFG], 'damaged-note', 'copy', 'copy'], [[CFG + 2 * S], 'damaged-note', 'copy', 'copy'], [[RECEIPT], 'begun', 'installed', 'copy'], [[CFG + S, RECEIPT], 'going-back', 'write', 'copy'], [[LIST + 5 * S], 'original', 'copy', 'write']]) for (const [with_, end] of [['old', old], ['now', now]]) {
    const f = frame(), what = `${how} at ${hex(left)}, the copy: ${with_}`; for (const o of left) f.bad.set(o, how); await goes(f); f.b[0x900000] ^= 1; const copy = with_ === 'old' ? image : new Uint8Array(f.b), i = await on(f), s = await i.situation();
    assert.equal(s.state, state, what); assert.equal(s.actions.includes('install'), state !== 'damaged-note', what); const got = await i.install(copy).then(() => 'installed', e => { if (!(e instanceof Stop)) throw e; return e.code; }), p = run(f);
    assert.equal(got, end, what); assert.ok(p.works && p.project === (end === 'installed' ? OURS : 'PicPak'), `${what}: ${p.project} starts`); assert.equal(f.b[0x900000], image[0x900000] ^ 1, `${what}: a picture of the original has changed`);
    if (end === 'write' && with_ === 'now') { await (await on(f)).restore(copy); assert.equal(Buffer.compare(f.b, copy), 0, `${what}: and back again`); }
  }
});
