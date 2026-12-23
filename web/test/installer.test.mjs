// SPDX-License-Identifier: MIT
// Power cuts at every kind of moment while installing, updating and going back; wrong copies; wrong frames.
// SRC and FW select other sources: tests/on_old_code.sh runs this file on the version that was reviewed, where it must fail.
/* On the reviewed version these must fail (read by tests/on_old_code.sh):
SHOULD_FAIL: B3 first installation, cut at any moment \(original in half 0
SHOULD_FAIL: B3 first installation, cut at any moment \(original in half 1
SHOULD_FAIL: B3 first installation, cut at any moment: something
SHOULD_FAIL: B3 update that brings another loader
SHOULD_FAIL: B3 a version that does not prove itself
SHOULD_FAIL: B3 going back, cut at any moment: after an update
SHOULD_FAIL: B1 going back only with the right copy
SHOULD_FAIL: B1 no installation without a fitting copy
SHOULD_FAIL: B2 another frame on the same connection
*/
/* The same for the third review (commit 4a006b4), read by tests/on_old_code.sh:
SHOULD_FAIL_3: S1 going back: a program that never proved itself
SHOULD_FAIL_3: S1 an update with records that contradict each other
SHOULD_FAIL_3: S1 update, first record VALID
SHOULD_FAIL_3: S1 going back after an update, first record 5
SHOULD_FAIL_3: S1 going back, begun before, first record VALID
SHOULD_FAIL_3: S1 update after one that failed
SHOULD_FAIL_3: S6 the rest of a note
*/
import nodetest from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { registerHooks } from 'node:module';
import { Cut, DEAD, MAC, S, SLOTS, SLOT_SIZE, SimFlash, flasherOn, look, nvs, outcome, program, record, says, start, stockImage } from './helpers/sim.mjs';
// The page's own MD5 is tested in protocol.test.mjs. Here it would take most of the time. CONSTANT: a copy that is never changed, whose sums are kept.
registerHooks({ load: (url, ctx, next) => url.endsWith('/src/md5.js') ? { format: 'module', shortCircuit: true, source: `import { createHash } from 'node:crypto'; const kept = new Map(), sum = b => createHash('md5').update(b).digest('hex');
  export const md5 = b => { if (b.buffer !== globalThis.CONSTANT) return sum(b); const k = b.byteOffset + ' ' + b.length; if (!kept.has(k)) kept.set(k, sum(b)); return kept.get(k); };` } : next(url, ctx) });
const SRC = process.env.SRC || new URL('../src', import.meta.url).pathname, FW = process.env.FW || new URL('../../fw/prebuilt', import.meta.url).pathname;
const mod = await import(SRC + '/flasher.js'), OLD = !mod.WrongFrame, manifest = JSON.parse(readFileSync(FW + '/manifest.json'));
const files = Object.fromEntries(['bootloader', 'partition_table'].filter(k => manifest[k]).map(k => [manifest[k].file, new Uint8Array(readFileSync(FW + '/' + manifest[k].file))]));
const pkg = (version, fill) => ({ manifest, files: { ...files, [manifest.app.file]: new Uint8Array(program('picpak_family', version, 40000, fill)) } });
const A = pkg('1', 21), B = pkg('2', 22);
const install = (f, image) => (OLD ? f.install(() => {}) : f.install(image, () => {}));
const quiet = () => {};
/** Update as the page does it: the running software is asked first. The versions reviewed before do not need the answer. */
const update = async (flash, p, running = says(flash)) => { const f = await flasherOn(mod, flash, p); return f.update(quiet, STRICT ? running : running?.slot); }, STRICT = !OLD && !mod.Flasher.prototype.good;
// SHARD=2/6 runs every sixth test, starting with the second (test/run.sh runs all parts at the same time)
const [part, parts] = (process.env.SHARD || '0/1').split('/').map(Number); let count = 0;
const test = (name, f) => { if (count++ % parts === part) nodetest(name, f); };
/** A frame on which our software runs and has confirmed itself. */
async function ours(image, { updated = false } = {}) {
  const flash = new SimFlash(image); await install(await flasherOn(mod, flash, A), image); start(flash).confirm();
  if (updated) { await update(flash, B); start(flash).confirm(); }
  return flash;
}
/** Moments worth trying: everything small, and the beginning, middle and end of everything big. */
function moments(steps) {
  const pick = new Set(); let from = 0;
  for (let i = 1; i <= steps.length; i++) if (i === steps.length || steps[i][0] !== steps[i - 1][0] || steps[i][1] !== steps[i - 1][1] + S) { const n = i - from; for (const k of n <= 4 ? [0, 1, 2, 3] : [0, 1, n >> 1, n - 1]) if (k < n) pick.add(from + k); from = i; }
  return [...pick].sort((a, b) => a - b);
}
const RECORDS = [0x49000, 0x4A000];
/** Run `job` with the power cut at every moment; `alive` looks at what is left, then the job is done again and must complete. Where a start
 *  record, the beginning of a program or the receipt is written, everything that a cut can leave there is tried. */
async function cutEverywhere(before, job, alive, complete) {
  const whole = new SimFlash(before.b), kinds = []; whole.watch = (what, o, remains) => kinds.push([...RECORDS, ...SLOTS, 0x4F000].includes(o) ? remains().length : 1);
  await job(whole); complete(whole); const list = moments(whole.steps).flatMap(n => Array.from({ length: kinds[n] }, (_, torn) => [n, torn])); assert.ok(list.length >= 8, 'only ' + list.length);
  for (const [n, torn] of list) {
    const flash = new SimFlash(before.b); Object.assign(flash, { left: n, torn }); let cut; await assert.rejects(job(flash), e => { cut = e; return e instanceof Cut; }); flash.left = Infinity;
    alive(flash, cut.message); await job(flash).catch(e => { throw new Error(`${cut.message}, and then the second try: ${e.message}`); }); complete(flash);
  }
  return list.length;
}
/** Which program starts? The new one only if its record, the very last thing written, had already arrived. */
const starts = (flash, names, when, next) => { if (next && /write at 0x4[9a]000/.test(when)) names = [...names, next]; const p = start(flash); assert.ok(p, when + ': nothing starts any more'); assert.ok(names.includes(p.project + p.version), `${when}: ${p.project}${p.version} starts`); if (p.project + p.version === next) p.confirm(); };
const bootArea = (a, b, when) => assert.ok(a.b.subarray(0, 0x9000).equals(b.subarray(0, 0x9000)), when + ': loader or partition table touched');

for (const active of [0, 1]) test(`B3 first installation, cut at any moment (original in half ${active})`, async t => {
  const image = stockImage({ active }), orig = 'PicPakV9.9.' + active;
  // After a cut the original runs, unless the last step was already complete; then ours does, and "install" has nothing left to do.
  const n = await cutEverywhere({ b: image }, async f => { const x = await flasherOn(mod, f, A); if (x.kind !== 'ours') await install(x, image); },
    (f, when) => { starts(f, [orig], when, 'picpak_family1'); bootArea(f, image, when); assert.ok(f.b.subarray(SLOTS[active], SLOTS[active] + SLOT_SIZE).equals(image.subarray(SLOTS[active], SLOTS[active] + SLOT_SIZE)), when + ': original program touched'); },
    f => { const p = start(f); assert.equal(p.project + p.version, 'picpak_family1'); });
  t.diagnostic(`${n} moments`);
});
for (const updated of [false, true]) test(`B3 update, cut at any moment (${updated ? 'second' : 'first'} update)`, async t => {
  const image = stockImage(), before = await ours(image, { updated }), v = updated ? '2' : '1', next = updated ? pkg('3', 23) : B, boot = Buffer.from(before.b.subarray(0, 0x9000)), slot = start(new SimFlash(before.b)).slot, good = Buffer.from(before.b.subarray(SLOTS[slot], SLOTS[slot] + SLOT_SIZE));
  const n = await cutEverywhere(before, async f => update(f, next),
    (f, when) => { starts(f, ['picpak_family' + v], when, 'picpak_family' + (updated ? 3 : 2)); bootArea(f, boot, when); assert.ok(f.b.subarray(SLOTS[slot], SLOTS[slot] + SLOT_SIZE).equals(good), when + ': the working program was touched'); },
    f => { const p = start(f); assert.equal(p.version, updated ? '3' : '2'); });
  t.diagnostic(`${n} moments`);
});
test('B3 first installation, cut at any moment: something always starts', async () => {
  const image = stockImage(); await cutEverywhere({ b: image }, async f => { const x = await flasherOn(mod, f, A); if (x.kind !== 'ours') await install(x, image); }, (f, when) => { const p = start(f); assert.ok(p, when + ': nothing starts any more'); if (p.project === 'picpak_family') p.confirm(); }, () => {});
});
test('B3 update that brings another loader, cut at any moment: something always starts', async () => {
  // the reviewed version replaced the loader whenever a release contained a different one; now a release has none, and one that is offered is ignored
  const loader = { file: 'other-loader.bin', offset: 0 }, C = { manifest: { ...manifest, bootloader: loader }, files: { ...B.files, [loader.file]: new Uint8Array(program('', '', 18000, 8)) } };
  const before = await ours(stockImage()), boot = Buffer.from(before.b.subarray(0, 0x9000));
  await cutEverywhere(before, async f => update(f, C), (f, when) => { const p = start(f); assert.ok(p, when + ': nothing starts any more'); p.confirm(); bootArea(f, boot, when); }, () => {});
});
test('B3 a version that does not prove itself gives way to the one before', async () => {
  const image = stockImage(), first = new SimFlash(image); await install(await flasherOn(mod, first, A), image);
  assert.equal(start(first).project, 'picpak_family'); assert.equal(start(first)?.project, 'PicPak', 'failed first installation');
  const f = await ours(image); await update(f, B); assert.equal(start(f).version, '2'); assert.equal(start(f).version, '1', 'failed update');
});
const flip = (b, o) => { const c = Buffer.from(b); c[o] ^= 1; return c; };
const untouched = async (flash, job, why) => { const was = Buffer.from(flash.b); await assert.rejects(job, why); assert.ok(flash.b.equals(was), 'written although refused'); assert.equal(flash.steps.length, 0, 'something was erased'); };
test('B3 R2 no update while the last version is still on trial', async () => {
  const f = await ours(stockImage()); await update(f, B); const before = new SimFlash(f.b); await untouched(before, () => update(before, pkg('3', 23)), /not finished/); start(f);      // version 2 has started but not confirmed itself
  const g = new SimFlash(f.b); await untouched(g, () => update(g, pkg('3', 23)), /not finished/); await untouched(g, () => update(g, pkg('3', 23), { slot: 1, build: says(g).build, confirmed: true }), /not finished/);
  assert.equal(start(g).version, '1', 'the next start goes back'); await update(g, pkg('3', 23)); assert.equal(start(g).version, '3', 'and then an update is possible');
});
test('R2 records that leave a doubt: nothing is erased', async () => {
  const f = await ours(stockImage()), good = says(f); await update(f, B); start(f); const at = [0, 1].find(s => f.b.readUInt32LE(0x49000 + s * S + 24) === 1), other = 1 - at;      // B ran unconfirmed, its record is `at`
  const twist = (change, running = good) => { const x = new SimFlash(f.b); change(x.b); return untouched(x, () => update(x, pkg('3', 23), running), /Nothing was changed/); };
  for (const state of [0, 1, 5, 77, 0xFFFFFFFF]) await twist(b => b.writeUInt32LE(state, 0x49000 + at * S + 24));                    // the review's 5 and all ones
  await twist(b => b.fill(0xFF, 0x49000, 0x4B000)); await twist(b => b.fill(0, 0x49000, 0x4B000)); await twist(b => { b.fill(0xA5, 0x49000 + other * S, 0x49000 + other * S + 32); });    // no record at all; the good one damaged
  await twist(b => { record(good.slot + 1, 2).copy(b, 0x49000); record(good.slot + 1, 2).copy(b, 0x4A000); });                        // two that say the same
  // a clear record, but the running software says something else, or nothing
  const g = await ours(stockImage()), ok = says(g);
  for (const r of [undefined, { ...ok, slot: 1 - ok.slot }, { ...ok, build: '0123456789'.slice(0, 9) }, { ...ok, build: undefined }, { ...ok, confirmed: false }]) { const x = new SimFlash(g.b); await untouched(x, async () => (await flasherOn(mod, x, B)).update(quiet, r), /Nothing was changed/); }
  // a program that is whole but was never confirmed does not count as good
  const x = new SimFlash(g.b); for (const s of [0, 1]) x.b.fill(0xFF, 0x49000 + s * S, 0x49000 + (s + 1) * S); await untouched(x, () => update(x, B, ok), /./);
  // what a cut update or a failed trial leaves behind is no doubt
  const y = new SimFlash(g.b); y.b.fill(0xA5, 0x49000 + (1 - [0, 1].find(s => (y.b.readUInt32LE(0x49000 + s * S) - 1) % 2 === ok.slot)) * S, 0x49000 + (1 - [0, 1].find(s => (y.b.readUInt32LE(0x49000 + s * S) - 1) % 2 === ok.slot)) * S + 32); await update(y, B); assert.equal(start(y).version, '2');
});
test('R1 the saved copy must be the same as all 16 MiB of the frame, and the receipt stays', async () => {
  const image = stockImage();
  for (const o of [200, 0x8010, 0x9000 + 0x2200, 0x4B100, 0x4C000, 0x50000 + 70000, 0x1D0000 + 10, 0x1D0000 + 90000, 0x350000 + 200, 0x700000, 0xFFFFFF]) { const f = new SimFlash(image); await untouched(f, async () => install(await flasherOn(mod, f, A), flip(image, o)), /./); }     // one bit in every region
  const mixed = Buffer.from(image); program('picpak_family', 'stale', 40000, 9).copy(mixed, SLOTS[1]); const m = new SimFlash(mixed); await untouched(m, async () => install(await flasherOn(mod, m, A), mixed), /after our software/);
  // begun, then interrupted: only the first copy counts, and its receipt is not written again
  const f = new SimFlash(image); f.left = 10; await assert.rejects(async () => install(await flasherOn(mod, f, A), image), Cut); f.left = Infinity; const note = Buffer.from(f.b.subarray(0x4F000, 0x50000)); f.steps = [];
  assert.ok(note[0] === 0x50); await untouched(f, async () => install(await flasherOn(mod, f, A), flip(image, 0x350000 + 200)), /not the copy that was saved/);
  f.b[0x9000 + 0x3000] = 0; f.b[0x360000] = 7; await install(await flasherOn(mod, f, A), image); assert.ok(f.b.subarray(0x4F000, 0x50000).equals(note) && !f.steps.some(s => s[1] === 0x4F000), 'the original software ran in between: the copy stays valid, the receipt as it was');
  // the receipt itself was cut off
  const g = new SimFlash(image); g.left = 1; await assert.rejects(async () => install(await flasherOn(mod, g, A), image), Cut); g.left = Infinity; g.steps = []; g.b.fill(0xFF, 0x4F000 + 100, 0x50000); const h = new SimFlash(g.b);
  h.b[0x360000] ^= 1; await untouched(h, async () => install(await flasherOn(mod, h, A), image), /not the same as the memory/); await install(await flasherOn(mod, g, A), image); assert.equal(start(g).project, 'picpak_family');
  // a receipt of another frame
  const { makeReceipt } = await import(SRC + '/stock.js'), k = new SimFlash(image); Buffer.from(makeReceipt({ mac: '02:00:00:00:00:02', sha256: 'ab'.repeat(32) })).copy(k.b, 0x4F000); await untouched(k, async () => install(await flasherOn(mod, k, A), image), /not the copy that was saved/);
});
test('R1 the pristine original is accepted afterwards, a changed copy never got in', async () => {
  const image = stockImage(), f = new SimFlash(image), other = flip(flip(image, 0x350000 + 200), 0x9000 + 0x2200); await assert.rejects(async () => install(await flasherOn(mod, f, A), other)); assert.ok(f.b.equals(image));
  await install(await flasherOn(mod, f, A), image); start(f).confirm(); await (await flasherOn(mod, f, A)).restore(image, quiet); assert.ok(f.b.equals(image));
});
test('R1 going back never writes the loader or the table, and asks for the receipt', async () => {
  const image = stockImage(), f = new SimFlash(image), other = Buffer.from(image); program('', '', 16000, 8).copy(other);       // the review's case: no receipt, another sound loader
  await untouched(f, async () => (await flasherOn(mod, f, A)).restore(other, quiet), /nobody can say/); await (await flasherOn(mod, f, A)).restore(image, quiet); assert.equal(f.steps.length, 0, 'already the original');
  const g = await ours(image); g.b.fill(0xFF, 0x4F000, 0x50000); g.steps = []; await untouched(g, async () => (await flasherOn(mod, g, A)).restore(image, quiet), /nobody can say/);
  const h = await ours(image); program('', '', 16000, 8).copy(h.b); h.steps = []; await untouched(h, async () => (await flasherOn(mod, h, A)).restore(image, quiet), /start program/);
  const k = await ours(image, { updated: true }); k.steps = []; await (await flasherOn(mod, k, A)).restore(image, quiet); assert.ok(k.b.equals(image) && !k.steps.some(s => s[1] < 0x9000));
});
for (const [what, opts, updated] of [['after one installation', {}, false], ['after an update', {}, true], ['original ran from the second half', { active: 1 }, false], ['only one original program', { other: false }, true]])
  test(`B3 going back, cut at any moment: ${what}`, async t => {
    const image = stockImage(opts), before = await ours(image, { updated }); program('', '', 30000, 9).copy(before.b, 0x400000);     // a photo of ours
    const n = await cutEverywhere(before, async f => (await flasherOn(mod, f, B)).restore(image, quiet), (f, when) => { assert.ok(start(f), when + ': nothing starts any more'); bootArea(f, image, when); },
      f => assert.ok(f.b.equals(image), 'not byte for byte the copy'));
    t.diagnostic(`${n} moments`);
  });
test('B1 going back only with the right copy', async () => {
  const image = stockImage(), f = await ours(image), was = Buffer.from(f.b), refuse = async (img, why) => { await assert.rejects(async () => (await flasherOn(mod, f, A)).restore(img, quiet), why); assert.ok(f.b.equals(was), 'written although refused'); };
  await refuse(stockImage({ mac: '02:00:00:00:00:02' }), /another frame/); await refuse(image.subarray(0, 1 << 20), /not a complete/);
  const broken = o => { const b = Buffer.from(image); b[o] ^= 1; return b; };
  await refuse(broken(5000), /start program/); await refuse(broken(0x8020), /layout/); await refuse(broken(SLOTS[0] + 9000), /missing or damaged/); await refuse(broken(0xF00100), /not the copy that was saved/); await refuse(broken(0x9000 + 0x2200), /not the copy that was saved/);
});
test('B1 no installation without a fitting copy', async () => {
  const image = stockImage(), f = new SimFlash(image), x = await flasherOn(mod, f, A);
  for (const bad of [undefined, new Uint8Array(0), stockImage({ mac: '02:00:00:00:00:02' }), stockImage({ active: 1 })]) await assert.rejects(async () => install(x, bad));
  assert.ok(f.b.equals(image));
});
test('B2 another frame on the same connection is never written to', async () => {
  const image = stockImage(), f = new SimFlash(image), x = await flasherOn(mod, f, A); x.now = '02:00:00:00:00:02';
  await assert.rejects(install(x, image)); assert.ok(f.b.equals(image), 'the other frame was written to');
  const g = await ours(image), was = Buffer.from(g.b), y = await flasherOn(mod, g, B); y.now = '02:00:00:00:00:02'; await assert.rejects(y.update(quiet, says(g))); await assert.rejects(y.restore(image, quiet)); assert.ok(g.b.equals(was));
});

// ---------- which program would really run? ----------
const BAD = pkg(DEAD + '3', 24), name = p => (p ? p.project + p.version : 'nothing'), rec = (flash, sector, r) => { flash.b.fill(0xFF, RECORDS[sector], RECORDS[sector] + S); r.copy(flash.b, RECORDS[sector]); };
const whole = (flash, slot, p) => { flash.b.fill(0xFF, SLOTS[slot], SLOTS[slot] + SLOT_SIZE); Buffer.from(p).copy(flash.b, SLOTS[slot]); };
/** Do the job once and look at everything that a power cut could leave at each of its steps: check(programs that would start, one after the other, when). */
async function everyCut(flash, job, check) {
  let last = [], n = 0;
  flash.watch = (what, o, remains) => {
    const half = SLOTS.find(x => o >= x && o < x + SLOT_SIZE), k = (o - half) / S, goes_on = what === last[0] && o === last[1] + S; last = [what, o]; if (goes_on && !(k < 2 || k === 8 || (k > 9 && k < 17) || k % 128 === 0)) return;
    const was = Buffer.from(flash.b.subarray(o, o + S)); remains().forEach((r, i) => { r.copy(flash.b, o); n++; check(outcome(flash), `power lost: ${what} at 0x${o.toString(16)}, remains ${i}`); }); was.copy(flash.b, o);
  };
  try { await job(flash); } finally { flash.watch = null; } return n;
}
/** Only these programs may run, and one that does not work must never even be tried, except the new one while its record says NEW. */
const only = (flash, names, fresh = '') => (list, when) => {
  const end = list.at(-1); assert.ok(end?.works && names.includes(name(end)), `${when}: ${name(end)} ${end && !end.works ? 'starts and crashes for ever' : 'runs'}, not ${names.join(' or ')}`);
  for (const p of list) assert.ok(p.works || (name(p) === fresh && RECORDS.some((_, i) => { const r = look(flash.b, i); return r.sum && r.state === 0 && r.slot === p.slot; })), `${when}: ${name(p)} starts, which never proved itself`);
};
const KINDS = { blank: null, damaged: 2, NEW: 0, PENDING: 1, VALID: 2, INVALID: 3, ABORTED: 4, 5: 5, 'all ones': 0xFFFFFFFF };
const NUMBERS = [[7, 8], [8, 7], [7, 9], [8, 8], [0xFFFFFFFD, 0xFFFFFFFE], [0xFFFFFFFE, 0xFFFFFFFD], [1, 2], [2, 1], [2, 3], [0, 1]];
/** Every second record for this first one, with the numbers in both orders, naming the same half, equal, at their very end, and as low as the loader's own. */
function pairs(first) {
  const make = (kind, n) => (kind === 'blank' ? Buffer.alloc(32, 0xFF) : kind === 'damaged' ? flip(record(n, 2), 29) : record(n, KINDS[kind])), all = new Map();
  for (const second of Object.keys(KINDS)) for (const [m, n] of NUMBERS) { const a = make(first, m), b = make(second, n); all.set(a.toString('hex') + b.toString('hex'), { a, b, what: `${first} ${m}, ${second} ${n}` }); }
  return [...all.values()];
}
/** By the rules of the loader alone: the half that starts, if exactly one record names it and says "confirmed"; otherwise -1. */
const vouched = flash => { const p = outcome(flash)[0], mine = p ? [0, 1].map(i => look(flash.b, i)).filter(r => r.sum && r.seq !== 0xFFFFFFFF && r.slot === p.slot) : []; return mine.length === 1 && mine[0].state === 2 ? p.slot : -1; };
/** What the design allows: one confirmed program that the loader starts, a number that is not near its end, and nothing that contradicts it. */
const clear = (flash, half, { damaged, own }) => {
  const [mine, other] = [0, 1].map(i => look(flash.b, i)).sort((x, y) => (y.sum && y.slot === half) - (x.sum && x.slot === half)); if (half < 0 || mine.seq >= 0xFFFFFFE0) return false;
  if (other.sum && other.seq !== 0xFFFFFFFF) return [2, 3, 4].includes(other.state); const empty = flash.b.subarray(RECORDS[other.s], RECORDS[other.s] + 32).every(v => v === 0xFF);
  return (empty || damaged) && (own || mine.s !== 0 || mine.seq > 2);
};
const PRISTINE = stockImage({ other: DEAD + ' old original' }), digest = crypto.subtle.digest.bind(crypto.subtle); let digested; globalThis.CONSTANT = PRISTINE.buffer;
crypto.subtle.digest = (how, b) => (b.buffer === PRISTINE.buffer && b.length === PRISTINE.length ? digested ??= digest(how, b) : digest(how, b));
/** A Flasher for a frame whose photos are those of the copy: their sums need not be calculated again and again. */
const photos = new Map(), quick = async (flash, p) => { const f = await flasherOn(mod, flash, p), { sum } = f; f.sum = async (o, n) => { if (o < 4 << 20) return sum(o, n); const k = o + ' ' + n; if (!photos.has(k)) photos.set(k, sum(o, n)); return photos.get(k); }; return f; };
const receipt = async f => { const { makeReceipt } = await import(SRC + '/stock.js'), { createHash } = await import('node:crypto'); Buffer.from(makeReceipt({ mac: MAC, sha256: createHash('sha256').update(PRISTINE).digest('hex') })).copy(f.b, 0x4F000); };
const app = (v, ok) => A && program('picpak_family', ok ? 'works ' + v : DEAD + ' ' + v, 40000, 40 + v), original = PRISTINE.subarray(SLOTS[0], SLOTS[0] + 70000), ORIGINAL = 'PicPakV9.9.0';
/** The jobs, each on a frame whose halves hold what `put` puts there; `half`: the one that is vouched for, whose program works. No other does, except the original. */
const JOBS = {
  'first installation': { own: true, put: (f, half) => [0, 1].forEach(i => whole(f, i, program('PicPak', half === i ? 'works' : DEAD + i, 60000, 50 + i))), run: f => { const copy = Buffer.from(f.b); return async x => install(await quick(x, BAD), copy); }, may: half => ['PicPakworks'] },
  'first installation, begun before': { own: true, damaged: true, receipt: true, put: (f, half) => whole(f, 1, app(1, half === 1)), needs: 0, run: () => async x => install(await quick(x, BAD), PRISTINE), may: () => [ORIGINAL] },
  update: { own: true, damaged: true, receipt: true, put: (f, half) => [0, 1].forEach(i => whole(f, i, app(i, half === i))), run: (f, claim) => async x => update(x, BAD, claim), may: half => ['picpak_familyworks ' + half],
    claims: f => [0, 1].map(i => ({ slot: i, build: f.b.subarray(SLOTS[i] + 176, SLOTS[i] + 208).toString('hex').slice(0, 9), confirmed: true })) },
  'going back after an update': { receipt: true, put: (f, half) => [0, 1].forEach(i => whole(f, i, app(i, half === i))), back: true, may: half => ['picpak_familyworks ' + half, ORIGINAL] },
  'going back after an installation': { receipt: true, always: true, put: (f, half) => whole(f, 1, app(1, half === 1)), back: true, may: half => [ORIGINAL, ...half === 1 ? ['picpak_familyworks 1'] : []] },
  'going back, begun before': { receipt: true, always: true, put: (f, half) => { whole(f, 1, original); whole(f, 0, app(0, half === 0)); }, back: true, may: half => [ORIGINAL, ...half === 0 ? ['picpak_familyworks 0'] : []] },
};
for (const [what, job] of Object.entries(JOBS)) for (const first of Object.keys(KINDS)) test(`S1 ${what}, first record ${first} and any second one`, async t => {
  const base = new SimFlash(PRISTINE); if (job.receipt) await receipt(base); const bases = [-1, 0, 1].map(h => { const f = new SimFlash(base.b); job.put(f, h); return f; }), probe = new SimFlash(base.b); [0, 1].forEach(i => whole(probe, i, app(i, true)));
  let done = 0, refused = 0, moments = 0;
  for (const { a, b, what: records } of pairs(first)) {
    [a, b].forEach((r, i) => rec(probe, i, r)); const half = vouched(probe), from = bases[half + 1]; [a, b].forEach((r, i) => rec(from, i, r));
    for (const claim of job.claims?.(from) || [null]) {
      const flash = new SimFlash(from.b), was = outcome(flash).map(name).join(), can = job.always || (clear(flash, half, job) && (!claim?.build || claim.slot === half) && (job.needs ?? half) === half), run = job.back ? async x => (await quick(x, BAD)).restore(PRISTINE, quiet) : job.run(flash, claim);
      const same = () => RECORDS.concat(SLOTS).every((o, i) => flash.b.subarray(o, o + (i < 2 ? S : SLOT_SIZE)).equals(from.b.subarray(o, o + (i < 2 ? S : SLOT_SIZE)))), right = only(flash, job.may(half), 'picpak_family' + DEAD + '3');
      let no; try { moments += await everyCut(flash, run, (list, when) => { try { right(list, when); } catch (e) { if (list.map(name).join() !== was || !same()) throw new assert.AssertionError({ message: `${records}: ${e.message}` }); } }); } catch (e) { if (e instanceof assert.AssertionError) throw e; no = e; }
      if (!can) { refused++; assert.ok(no, `${records}: accepted, ${flash.steps.length} steps`); assert.match(no.message, /\. Nothing was changed\.$/, records); assert.equal(flash.steps.length, 0, `${records}: refused after ${flash.steps.length} steps`); continue; }
      assert.ok(!no, `${records}: ${no?.message}`); done++; if (job.back) assert.ok(flash.b.equals(PRISTINE), records + ': not byte for byte the copy'); else right(outcome(flash), records + ': afterwards');
    }
  }
  t.diagnostic(`${done} pairs done, ${refused} refused without a single write, ${moments} moments`);
});
