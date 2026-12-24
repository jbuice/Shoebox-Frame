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
import nodetest from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { registerHooks } from 'node:module';
import { Cut, DEAD, MAC, S, SLOTS, SLOT_SIZE, SimFlash, flasherOn as plain, look, outcome, program, record, says, start, stockImage, table } from './helpers/sim.mjs';
// The page's own MD5 is tested in protocol.test.mjs. Here it would take most of the time, like the sums of copies: those of a constant() one, which no test changes, are kept as long as it is.
registerHooks({ load: (url, ctx, next) => url.endsWith('/src/md5.js') ? { format: 'module', shortCircuit: true, source: `import { createHash } from 'node:crypto'; const sum = b => createHash('md5').update(b).digest('hex');
  export const md5 = b => { const kept = globalThis.CONSTANT.get(b.buffer), k = b.byteOffset + ' ' + b.length; if (!kept) return sum(b); if (!kept.has(k)) kept.set(k, sum(b)); return kept.get(k); };` } : next(url, ctx) });
globalThis.CONSTANT = new WeakMap(); let models = []; const constant = image => { globalThis.CONSTANT.set(image.buffer, new Map()); models = [image, ...models.slice(-1)]; return image; }, digest = crypto.subtle.digest.bind(crypto.subtle);      // the latest one, and PRISTINE
crypto.subtle.digest = (how, b) => { const kept = b.length === 1 << 24 && globalThis.CONSTANT.get(b.buffer); return kept ? kept.sha ??= digest(how, b) : digest(how, b); };
/** A Flasher on simulated flash. Where the flash is the same as a constant copy, byte for byte, its sum is the same too: comparing is ten times as fast as calculating. */
async function flasherOn(mod, flash, p, mac) {
  const f = await plain(mod, flash, p, mac), { sum } = f, md5 = (await import(SRC + '/md5.js')).md5;
  f.sum = async (o, n) => { const c = n >= S && models.find(c => c.subarray(o, o + n).equals(flash.b.subarray(o, o + n))); return c ? md5(c.subarray(o, o + n)) : sum(o, n); }; return f;
}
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
    await alive(flash, cut.message, n === whole.steps.length - 1); await job(flash).catch(e => { throw new Error(`${cut.message}, and then the second try: ${e.message}`); }); complete(flash);
  }
  return list.length;
}
/** Which program starts? The new one only if the very last thing written had already arrived: its first sector (in older versions its start record). */
const starts = (flash, names, when, next) => { if (next) names = [...names, next]; const p = start(flash); assert.ok(p, when + ': nothing starts any more'); assert.ok(names.includes(p.project + p.version), `${when}: ${p.project}${p.version} starts`); if (p.project + p.version === next) p.confirm(); };
/** What the page takes for the program on the frame is the one that starts next, however often the frame has been started since the cut. */
const KIND = { picpak_family: 'ours', PicPak: 'stock' }, kinds = async (flash, when) => { for (let i = 0; i < 3; i++) { const { kind } = await flasherOn(mod, flash, A), p = start(flash); assert.equal(kind, KIND[p?.project], `${when}, start ${i + 1}: ${name(p)}`); } };
const bootArea = (a, b, when) => assert.ok(a.b.subarray(0, 0x9000).equals(b.subarray(0, 0x9000)), when + ': loader or partition table touched');

for (const active of [0, 1]) test(`B3 first installation, cut at any moment (original in half ${active})`, async t => {
  const image = constant(stockImage({ active })), orig = 'PicPakV9.9.' + active;
  // After a cut the original runs, unless the last step was already complete; then ours does, and "install" has nothing left to do.
  const n = await cutEverywhere({ b: image }, async f => { const x = await flasherOn(mod, f, A); if (x.kind !== 'ours') await install(x, image); },
    async (f, when, last) => { if (!OLD) await kinds(new SimFlash(f.b), when); starts(f, [orig], when, last && 'picpak_family1'); bootArea(f, image, when); assert.ok(f.b.subarray(SLOTS[active], SLOTS[active] + SLOT_SIZE).equals(image.subarray(SLOTS[active], SLOTS[active] + SLOT_SIZE)), when + ': original program touched'); },
    f => { const p = start(f); assert.equal(p.project + p.version, 'picpak_family1'); });
  t.diagnostic(`${n} moments`);
});
for (const updated of [false, true]) test(`B3 update, cut at any moment (${updated ? 'second' : 'first'} update)`, async t => {
  const image = stockImage(), before = await ours(image, { updated }), v = updated ? '2' : '1', next = updated ? pkg('3', 23) : B, boot = Buffer.from(before.b.subarray(0, 0x9000)), slot = start(new SimFlash(before.b)).slot, good = Buffer.from(before.b.subarray(SLOTS[slot], SLOTS[slot] + SLOT_SIZE));
  const n = await cutEverywhere(before, async f => update(f, next),
    async (f, when, last) => { if (!OLD) await kinds(new SimFlash(f.b), when); starts(f, ['picpak_family' + v], when, last && 'picpak_family' + (updated ? 3 : 2)); bootArea(f, boot, when); assert.ok(f.b.subarray(SLOTS[slot], SLOTS[slot] + SLOT_SIZE).equals(good), when + ': the working program was touched'); },
    f => { const p = start(f); assert.equal(p.version, updated ? '3' : '2'); });
  t.diagnostic(`${n} moments`);
});
test('B3 first installation, cut at any moment: something always starts', async () => {
  const image = constant(stockImage()); await cutEverywhere({ b: image }, async f => { const x = await flasherOn(mod, f, A); if (x.kind !== 'ours') await install(x, image); }, (f, when) => { const p = start(f); assert.ok(p, when + ': nothing starts any more'); if (p.project === 'picpak_family') p.confirm(); }, () => {});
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
    const image = constant(stockImage(opts)), before = await ours(image, { updated }); program('', '', 30000, 9).copy(before.b, 0x400000);     // a photo of ours
    const n = await cutEverywhere(before, async f => (await flasherOn(mod, f, B)).restore(image, quiet), async (f, when) => { if (!OLD) await kinds(new SimFlash(f.b), when); starts(f, ['picpak_family' + (updated ? 2 : 1), 'PicPakV9.9.' + (opts.active || 0)], when); bootArea(f, image, when); },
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
const BAD = pkg(DEAD + '3', 24), C4 = pkg('4', 25), ORIGINAL = 'PicPakV9.9.0', LOW = 0x350000, name = p => (p ? p.project + p.version : 'nothing');
const rec = (flash, sector, r) => { flash.b.fill(0xFF, RECORDS[sector], RECORDS[sector] + S); r.copy(flash.b, RECORDS[sector]); }, whole = (flash, slot, p) => { flash.b.fill(0xFF, SLOTS[slot], SLOTS[slot] + SLOT_SIZE); Buffer.from(p).copy(flash.b, SLOTS[slot]); };
/** Do the job once and look at everything that a power cut could leave at each of its steps: check(programs that would start, one after the other, when). */
async function everyCut(flash, job, check) {
  let last = [], n = 0; const known = flash.known = new Map();       // the programs in the areas that are not being written need not be checked again
  flash.watch = (what, o, remains) => {
    const half = SLOTS.find(x => o >= x && o < x + SLOT_SIZE), k = (o - half) / S, goes_on = what === last[0] && o === last[1] + S; last = [what, o]; known.delete(half ?? 0); if (goes_on && !(k < 2 || k === 8 || (k > 9 && k < 17) || k % 128 === 0)) return;
    const was = Buffer.from(flash.b.subarray(o, o + S)); remains().forEach((r, i) => { r.copy(flash.b, o); n++; known.delete(half ?? 0); check(outcome(flash), `power lost: ${what} at 0x${o.toString(16)}, remains ${i}`); }); was.copy(flash.b, o); known.delete(half ?? 0);
  };
  try { await job(flash); } finally { flash.watch = flash.known = null; } return n;
}
/** Only these programs may run, and one that does not work must never even be tried, except the new one while its record says NEW. */
const only = (flash, names, fresh = '') => (list, when) => {
  const end = list.at(-1); assert.ok(end?.works && names.includes(name(end)), `${when}: ${name(end)} ${end && !end.works ? 'starts and crashes for ever' : 'runs'}, not ${names.join(' or ')}`);
  for (const p of list) assert.ok(p.works || (name(p) === fresh && RECORDS.some((_, i) => { const r = look(flash.b, i); return r.sum && r.state === 0 && r.slot === p.slot; })), `${when}: ${name(p)} starts, which never proved itself`);
};
/** The same for a job that may also be refused, or that starts where nothing works any more: then a cut may leave what was there before, untouched. -> the refusal */
async function judge(flash, job, names, say = '', fresh = 'picpak_family' + DEAD + '3') {
  const was = outcome(flash).map(name).join(), right = only(flash, names, fresh); let no, parts;
  Object.assign(flash, { steps: [], moments: 0, alarm: 1, ring: () => { parts = [...RECORDS, ...SLOTS].map((o, i) => [o, Buffer.from(flash.b.subarray(o, o + (i < 2 ? S : SLOT_SIZE)))]); } });      // before the first step
  try { flash.moments = await everyCut(flash, job, (list, when) => { try { right(list, when); } catch (e) { if (list.map(name).join() !== was || !parts.every(([o, b]) => b.equals(flash.b.subarray(o, o + b.length)))) throw new assert.AssertionError({ message: say + e.message }); } }); } catch (e) { if (e instanceof assert.AssertionError) throw e; no = e; }
  if (no) assert.equal(flash.steps.length, 0, `${say}refused after ${flash.steps.length} steps: ${no.message}`); return no;
}
const REFUSED = /\. Nothing was changed\.$/, KINDS = { blank: null, damaged: 2, NEW: 0, PENDING: 1, VALID: 2, INVALID: 3, ABORTED: 4, 5: 5, 'all ones': 0xFFFFFFFF };
const NUMBERS = [[7, 8], [8, 7], [7, 9], [8, 8], [0xFFFFFFFD, 0xFFFFFFFE], [0xFFFFFFFE, 0xFFFFFFFD], [1, 2], [2, 1], [2, 3], [0, 1]];
/** Every second record for this first one, with the numbers in both orders, naming the same half, equal, at their very end, and as low as the loader's own. */
function pairs(first, numbers) {
  const make = (kind, n) => (kind === 'blank' ? Buffer.alloc(32, 0xFF) : kind === 'damaged' ? flip(record(n, 2), 29) : record(n, KINDS[kind])), all = new Map();
  for (const second of Object.keys(KINDS)) for (const [m, n] of numbers) { const a = make(first, m), b = make(second, n); all.set(a.toString('hex') + b.toString('hex'), { a, b, what: `${first} ${m}, ${second} ${n}` }); }
  return [...all.values()];
}
/** By the rules of the loader alone: the half that starts, if exactly one record names it and says "confirmed"; otherwise -1. */
const vouched = flash => { const p = outcome(flash)[0], mine = p ? [0, 1].map(i => look(flash.b, i)).filter(r => r.sum && r.seq !== 0xFFFFFFFF && r.slot === p.slot) : []; return mine.length === 1 && mine[0].state === 2 ? p.slot : -1; };
/** What the design allows: one confirmed program that the loader starts, a number that is not near its end, and nothing that contradicts it. What a record says
 *  about a half without a complete program does not matter (`two`: both have one): the loader passes over that half. Only in a copy it has to be in order too. */
const clear = (flash, half, two, { damaged, own, copy }) => {
  const [mine, other] = [0, 1].map(i => look(flash.b, i)).sort((x, y) => (y.sum && y.slot === half) - (x.sum && x.slot === half)); if (half < 0 || mine.seq >= 0xFFFFFFE0 || (copy && other.sum && !other.bad && other.seq > mine.seq)) return false;
  if (other.sum && other.seq !== 0xFFFFFFFF) return (!two && !copy) || [2, 3, 4].includes(other.state); const empty = flash.b.subarray(RECORDS[other.s], RECORDS[other.s] + 32).every(v => v === 0xFF);
  return (empty || damaged || !two) && (own || mine.s !== 0 || mine.seq > 2);
};
const PRISTINE = constant(stockImage({ other: DEAD + ' old original', size: 24000 }));
/** A Flasher for a frame whose photos nobody touches: their sums need not even be compared again and again. */
const photos = new Map(), quick = async (flash, p) => { const f = await flasherOn(mod, flash, p), { sum } = f; f.sum = async (o, n) => { if (o < 4 << 20) return sum(o, n); const k = o + ' ' + n; if (!photos.has(k)) photos.set(k, sum(o, n)); return photos.get(k); }; return f; };
const receipt = async f => { const { makeReceipt } = await import(SRC + '/stock.js'); Buffer.from(makeReceipt({ mac: MAC, sha256: createHash('sha256').update(PRISTINE).digest('hex') })).copy(f.b, 0x4F000); };
/** What a half can hold: a program that works or one that does not, both look the same; the original of the copy, which works. And what is left of it. */
const stock = i => ok => program('PicPak', ok ? 'works' : DEAD + i, 24000, 50 + i), our = i => ok => program('picpak_family', (ok ? 'works ' : DEAD + ' ') + i, 16000, 40 + i), orig = () => PRISTINE.subarray(SLOTS[0], SLOTS[0] + 30000);
const LEFT = { whole: p => p, 'without its beginning': p => Buffer.concat([Buffer.alloc(S, 0xFF), p.subarray(S)]), 'without its end': p => p.subarray(0, 2 * S) }, PIECES = Object.keys(LEFT).flatMap(a => Object.keys(LEFT).map(b => [a, b]));
/** The jobs. Of the two programs in `halves` only the one that is vouched for works, and the original. */
const JOBS = {
  'first installation': { own: true, copy: true, halves: [stock(0), stock(1)], run: f => { const copy = Buffer.from(f.b); return async x => install(await quick(x, BAD), copy); }, may: () => ['PicPakworks'] },
  'first installation, begun before': { own: true, damaged: true, receipt: true, halves: [orig, our(1)], needs: 0, run: () => async x => install(await quick(x, BAD), PRISTINE), may: () => [ORIGINAL] },
  update: { own: true, damaged: true, receipt: true, halves: [our(0), our(1)], run: (f, claim) => async x => update(x, BAD, claim), may: half => ['picpak_familyworks ' + half],
    claims: f => [0, 1].map(i => ({ slot: i, build: f.b.subarray(SLOTS[i] + 176, SLOTS[i] + 208).toString('hex').slice(0, 9), confirmed: true })) },
  'going back after an update': { receipt: true, halves: [our(0), our(1)], back: true, may: half => ['picpak_familyworks ' + half, ORIGINAL] },
  'going back after an installation': { receipt: true, halves: [orig, our(1)], back: true, may: half => [ORIGINAL, ...half === 1 ? ['picpak_familyworks 1'] : []] },
  'going back, begun before': { receipt: true, halves: [our(0), orig], back: true, may: half => [ORIGINAL, ...half === 0 ? ['picpak_familyworks 0'] : []] },
};
for (const [what, job] of Object.entries(JOBS)) for (const torn of [false, true]) for (const first of Object.keys(KINDS)) test(`S1 ${what}, ${torn ? 'programs cut off, ' : ''}first record ${first} and any second one`, async t => {
  const flash = new SimFlash(PRISTINE), numbers = torn ? NUMBERS.filter((_, i) => i < 4 || i === 7) : NUMBERS; if (job.receipt) await receipt(flash); let done = 0, refused = 0, moments = 0;
  for (const left of PIECES) {
    const two = left.every(l => l === 'whole'); if (two === torn) continue; const lay = ok => { [0, 1].forEach(i => whole(flash, i, LEFT[left[i]](job.halves[i](ok(i))))); return Buffer.from(flash.b.subarray(0, LOW)); }, put = x => [x.a, x.b].forEach((r, i) => rec(flash, i, r));
    lay(() => true); const all = pairs(first, numbers); for (const x of all) { put(x); x.half = vouched(flash); x.sound = clear(flash, x.half, two, job); }
    for (const half of [-1, 0, 1]) {
      const state = lay(i => i === half), home = job.back && [0, 1].some(i => job.halves[i] === orig && left[i] === 'whole');
      for (const x of all.filter(x => x.half === half)) for (const claim of job.claims?.(flash) || [null]) {
        put(x); const say = `${two ? '' : left.join(' and ') + ', '}${x.what}: `, can = home || (x.sound && (!claim || claim.slot === half) && (job.needs ?? half) === half && left[half] === 'whole');
        const no = await judge(flash, job.back ? async x => (await quick(x, BAD)).restore(PRISTINE, quiet) : job.run(flash, claim), job.may(half), say); moments += flash.moments;
        if (!can) { refused++; assert.ok(no, `${say}accepted, ${flash.steps.length} steps`); assert.match(no.message, two ? REFUSED : /./, say); continue; }
        assert.ok(!no, say + no?.message); done++; if (job.back) assert.ok(flash.b.equals(PRISTINE), say + 'not byte for byte the copy'); else only(flash, job.may(half), 'picpak_family' + DEAD + '3')(outcome(flash), say + 'afterwards');
        assert.ok(flash.steps.every(s => s[1] < LOW)); flash.b.set(state);
      }
    }
  }
  t.diagnostic(`${done} pairs done, ${refused} refused without a single write, ${moments} moments`);
});

// ---------- the counterexamples of the third review, and what they have in common ----------
const back = async (flash, image, how) => (await flasherOn(mod, flash, A)).restore(image, quiet, how), state = (flash, sector, n) => flash.b.writeUInt32LE(n, RECORDS[sector] + 24);
/** Ours works in one half and is confirmed; a new version that crashes is on trial in the other one. -> the frame, the half that works, the sector of the trial's record */
async function onTrial(image) { const f = await ours(image), good = says(f); await update(f, BAD); assert.equal(start(f).version, DEAD + '3'); f.steps = []; return { f, good, at: [0, 1].find(s => look(f.b, s).state === 1) }; }
/** Everything that leaves nobody knowing which of two programs works, although the frame has a complete one in each half. */
const DOUBTS = { 'the trial has not ended': () => {}, 'state 5': (f, at) => state(f, at, 5), 'state all ones': (f, at) => state(f, at, 0xFFFFFFFF), 'state 77': (f, at) => state(f, at, 77), 'not started yet': (f, at) => state(f, at, 0),
  'both records missing': f => f.b.fill(0xFF, 0x49000, 0x4B000), 'both records damaged': f => f.b.fill(0xA5, 0x49000, 0x4B000), 'only the one of the trial is left': (f, at) => rec(f, 1 - at, Buffer.alloc(32, 0xFF)),
  'the same half named twice': (f, at) => { const r = look(f.b, 1 - at); rec(f, at, record(r.seq + 2, 2)); }, 'equal numbers, confirmed and given up': (f, at) => { const r = look(f.b, 1 - at); rec(f, at, record(r.seq, 4)); }, 'numbers used up': (f, at) => { rec(f, 1 - at, record(0xFFFFFFFE - (look(f.b, 1 - at).seq & 1), 2)); rec(f, at, record(3, 4)); } };
for (const [what, change] of Object.entries(DOUBTS)) test(`S1 the review's cases, ${what}: refused before the first erase, also for going back`, async () => {
  const image = constant(stockImage()), { f: base, good, at } = await onTrial(image), mine = 'picpak_family1'; change(base, at);
  for (const [job, may] of [[x => back(x, image), [mine, ORIGINAL]], [x => update(x, C4, good), [mine]], [async x => install(await flasherOn(mod, x, A), image), [mine]]]) {
    const f = new SimFlash(base.b), no = await judge(f, job, may); assert.ok(no, `accepted, ${f.steps.length} steps`); assert.match(no.message, REFUSED); assert.ok(f.b.equals(base.b));
  }
});
test('S1 the way out of every doubt: wait for the end of the trial, or a supervised rescue', async () => {
  const image = constant(stockImage());
  for (const [what, change] of Object.entries(DOUBTS)) {
    const { f, good, at } = await onTrial(image); change(f, at); const wait = ['the trial has not ended', 'not started yet'].includes(what); if (wait) assert.equal(name(outcome(f).at(-1)), 'picpak_family1');
    if (wait) while (start(f).version !== '1');                                                                       // "Let the frame start, wait a minute, then try again."
    const no = await judge(f, x => back(x, image, wait ? undefined : { keep: good.slot }), ['picpak_family1', ORIGINAL], what + ': '); assert.ifError(no); assert.ok(f.b.equals(image), what);
  }
});
test('S1 supervised rescue: what it asks for, and what it accepts', async () => {
  const image = constant(stockImage()), { f: base, good, at } = await onTrial(image), alive = good.slot; base.b.fill(0xFF, 0x49000, 0x4B000); const { makeReceipt } = await import(SRC + '/stock.js');
  // the note is lost or damaged: the person who looks after the rescue answers for the copy. A complete note that names another one still counts.
  for (const note of [Buffer.alloc(S, 0xFF), Buffer.alloc(S, 0x33)]) { const f = new SimFlash(base.b); note.copy(f.b, 0x4F000); await untouched(f, () => back(f, image), /nobody can say/); assert.ifError(await judge(f, x => back(x, image, { keep: alive }), ['picpak_family1', ORIGINAL])); assert.ok(f.b.equals(image)); }
  for (const other of [{ mac: MAC, sha256: 'ab'.repeat(32) }, { mac: '02:00:00:00:00:02', sha256: 'ab'.repeat(32) }, { something: 'new' }]) { const f = new SimFlash(base.b); Buffer.from(makeReceipt(other)).copy(f.b, 0x4F000); for (const keep of [alive, 'none']) await untouched(f, () => back(f, image, { keep }), /not the copy that was saved/); }
  const f = new SimFlash(base.b); f.b.fill(0xFF, SLOTS[alive], SLOTS[alive] + S); await untouched(f, () => back(f, image, { keep: alive }), /no complete program in half 1/);
  // no program works at all: nothing can be kept. A second try after a cut goes on from the original, once that is there.
  let there = 0; const g = new SimFlash(base.b); whole(g, alive, BAD.files[manifest.app.file]); const all = new SimFlash(g.b); await back(all, image, { keep: 'none' }); assert.ok(all.b.equals(image));
  for (const n of moments(all.steps).filter((_, i) => i % 5 === 0)) {
    const x = new SimFlash(g.b); x.left = n; await assert.rejects(back(x, image, { keep: 'none' }), Cut); x.left = Infinity; const first = name(outcome(x)[0]) === ORIGINAL; there += first;
    if (first) assert.ifError(await judge(x, y => back(y, image, { keep: 'none' }), [ORIGINAL], `after ${n} steps: `)); else await back(x, image, { keep: 'none' }); assert.ok(x.b.equals(image), 'cut after ' + n);
  }
  assert.ok(there > 2, 'the original was there after ' + there + ' cuts');
  // and with a program to keep the same command can be given again too, whatever is left of that program by then
  const h = new SimFlash(base.b); await back(h, image, { keep: alive }); let gone = 0;
  for (const n of moments(h.steps).filter((_, i) => i % 5 === 0)) {
    const x = new SimFlash(base.b); x.left = n; await assert.rejects(back(x, image, { keep: alive }), Cut); x.left = Infinity; gone += x.b[SLOTS[alive]] !== 0xE9;
    assert.ifError(await judge(x, y => back(y, image, { keep: alive }), ['picpak_family1', ORIGINAL], `after ${n} steps: `)); assert.ok(x.b.equals(image), 'cut after ' + n);
  }
  assert.ok(gone, 'the program to keep was never gone');
});
// (If both are damaged and not blank, the loader does not make a new one: DOUBTS and the rescue.)
test('S1 a start record was lost while ours works: going back says what helps, an update writes a new one, and then everything is possible again', async () => {
  const image = constant(stockImage()), lost = { 'both missing': f => f.b.fill(0xFF, 0x49000, 0x4B000), 'the other one damaged': (f, mine) => f.b.fill(0xA5, RECORDS[1 - mine], RECORDS[1 - mine] + 32) };
  for (const [what, change] of Object.entries(lost)) {
    const f = await ours(image, { updated: true }), run = says(f); change(f, [0, 1].find(s => look(f.b, s).slot === run.slot)); start(f).confirm(); f.steps = []; assert.deepEqual(says(f), run, what);
    await untouched(f, () => back(f, image), e => { assert.match(e.message, /"Update now", which repairs this\. Then go back\./); assert.match(e.message, REFUSED); return true; });
    assert.ifError(await judge(new SimFlash(f.b), x => update(x, BAD), ['picpak_family2'], what + ': ')); await update(f, C4); assert.equal(start(f).version, '4'); start(f); await update(f, C4); start(f).confirm(); assert.equal(says(f).confirmed, true); await back(f, image); assert.ok(f.b.equals(image), what);
  }
});
test('S9 "The new software was tried on it and did not work" is only said where that is so', async () => {
  const image = constant(stockImage()), told = async (f, when) => { const x = await flasherOn(mod, f, A); assert.equal(x.kind, 'stock', when); return !!x.receipt && x.gaveUp; }, at = f => [0, 1].find(s => look(f.b, s).slot === 1);
  for (const [n, who] of [[4, 'the loader'], [3, 'ours itself']]) { const f = new SimFlash(image); await install(await flasherOn(mod, f, A), image); start(f); state(f, at(f), n); assert.equal(await told(f, who), true, who + ' has given it up'); }
  // the manufacturer's own update did not work once; then an installation is begun, and cut off
  for (const n of [3, 4]) {
    const own = new SimFlash(image); state(own, at(own), n); const f = new SimFlash(own.b); await install(await flasherOn(mod, f, A), own.b); let begun = 0;
    for (const left of moments(f.steps)) { const x = new SimFlash(own.b); x.left = left; await assert.rejects(async () => install(await flasherOn(mod, x, A), own.b), Cut); x.left = Infinity; begun += !!(await flasherOn(mod, x, A)).receipt; assert.equal(await told(x, 'cut after ' + left), false, `ours was never started, cut after ${left} steps, state ${n}`); }
    assert.ok(begun > 5, 'a note was there after ' + begun + ' cuts');
  }
});
test('S1 the one moment that no installer can protect: the loader, or a new version, is cut off while it rewrites the record of the trial', async t => {
  const image = constant(stockImage()), seen = {};
  for (const [v, works] of [[C4, true], [BAD, false]]) for (const [who, from, to] of [['the loader notes the try', 0, 1], ...works ? [['the new version confirms itself', 1, 2]] : []]) {
    const f = await ours(image, { updated: true }), old = says(f); await update(f, v); const at = [0, 1].find(s => look(f.b, s).state === 0), half = Buffer.from(f.b.subarray(SLOTS[old.slot], SLOTS[old.slot] + SLOT_SIZE)), mine = Buffer.from(f.b.subarray(RECORDS[1 - at], RECORDS[1 - at] + S)); state(f, at, from);
    const { seq } = look(f.b, at); for (const r of [...f.remains('erase', RECORDS[at]), ...f.remains('write', RECORDS[at], record(seq, to))]) {
      const x = new SimFlash(f.b); r.copy(x.b, RECORDS[at]); const left = look(x.b, at), end = outcome(x).at(-1), what = left.sum && !left.bad ? 'state ' + (left.state >>> 0) : 'no record', key = `${who}, ${works ? 'it works' : 'it crashes'}, ${what} is left: ${end.works ? end.version + ' runs' : end.version + ' crashes for ever'}`; seen[key] = (seen[key] || 0) + 1;
      // Without a trial it starts only if exactly the state is damaged and nothing else. The version before and its record are untouched, so the supervised rescue always works.
      if (end.version !== '2') assert.ok(![1, 3, 4].includes(left.state) && left.sum, key); assert.ok(x.b.subarray(SLOTS[old.slot], SLOTS[old.slot] + SLOT_SIZE).equals(half) && x.b.subarray(RECORDS[1 - at], RECORDS[1 - at] + S).equals(mine)); x.steps = [];
      if ([5, 0xFFFFFFFF].includes(left.state) && left.sum) for (const job of [() => back(x, image), () => update(x, B, old)]) await untouched(x, job, /unknown state.*Does that change nothing\? Please ask for help/);
      if (!end.works || left.state > 4) { const no = await judge(x, y => back(y, image, { keep: old.slot }), ['picpak_family2', ORIGINAL], key + ': '); assert.ifError(no); assert.ok(x.b.equals(image)); }
    }
  }
  for (const k of Object.keys(seen)) t.diagnostic(k);
});

// ---------- the note on the frame was cut off ----------
const NOTE = 0x4F000, note = f => f.b.subarray(NOTE, NOTE + S), isEmpty = b => b.every(v => v === 0xFF), CLEARS = !!mod.Flasher.prototype.clearReceipt;
/** The original software goes on: it proves itself if it has to, changes its settings and stores a photo. */
const lives = (f, n = 1) => { const p = start(f); assert.equal(p?.project, 'PicPak'); p.confirm(); f.b.fill(n, 0x9000 + 0x3000, 0x9000 + 0x3040); program('', '', 9000, 60 + n).copy(f.b, 0x700000); f.steps = []; };
/** What the page offers from there on: remove the rest of a note, save a new copy, install, and one day go back, byte for byte to that new copy. */
async function anew(f, old) {
  const x = await flasherOn(mod, f, A); if (CLEARS && x.receiptDamaged) { assert.ok(x.canClearReceipt); await x.clearReceipt(); assert.ok(!x.receiptDamaged && !x.canClearReceipt && !x.changed && x.kind === 'stock'); assert.ok(f.steps.length && f.steps.every(s => s[1] === NOTE), 'more than the note was written'); }
  const copy = Buffer.from(await x.backup(quiet)); assert.ok(copy.equals(f.b)); await install(x, copy); start(f).confirm(); assert.equal(says(f)?.confirmed, true); f.steps = [];
  await untouched(f, () => back(f, old), /not the copy that was saved/); await back(f, copy); assert.ok(f.b.equals(copy)); assert.equal(name(start(f)), ORIGINAL);
}
/** Cut `job` at its step n (counted from the end if negative) with everything that this can leave: f(frame, what). */
async function remainsOf(before, job, n, f) {
  const all = new SimFlash(before.b); let kinds = 0; if (n < 0) { await job(all); n += all.steps.length; } const one = new SimFlash(before.b); one.left = n; one.watch = (what, o, remains) => { if (one.steps.length === n + 1) kinds = remains().length; }; await assert.rejects(job(one), Cut);
  for (let torn = 0; torn < kinds; torn++) { const x = new SimFlash(before.b); Object.assign(x, { left: n, torn }); let cut; await assert.rejects(job(x), e => { cut = e; return e instanceof Cut; }); Object.assign(x, { left: Infinity, steps: [] }); await f(x, cut.message); }
}
test('S6 the rest of a note, cut before, while and after an installation writes it: the original software goes on, and everything is possible again', async t => {
  const image = constant(stockImage()), seen = {};
  for (const n of [0, 1, 2]) await remainsOf({ b: image }, async f => install(await flasherOn(mod, f, A), image), n, async (f, when) => {
    assert.match(when, n < 2 ? /at 0x4f000/ : /at 0x1d0000/); lives(f); const x = await flasherOn(mod, f, A), what = x.receipt ? 'complete' : x.receiptDamaged ? 'torn' : 'none'; seen[what] = (seen[what] || 0) + 1;
    if (what === 'complete') {                                        // nothing is lost: the first copy stays the only one, although the original has changed its data since
      if (CLEARS) await untouched(f, () => x.clearReceipt(), /complete.*Nothing was changed/); const other = Buffer.from(f.b); await untouched(f, async () => install(x, other), /made after our software/); await install(x, image); start(f).confirm(); await back(f, image); assert.ok(f.b.equals(image)); return;
    }
    await untouched(f, async () => install(await flasherOn(mod, f, A), image), what === 'torn' && CLEARS ? /First remove the damaged note.*save a new copy/ : /not the same as the memory/);
    if (what === 'torn') { const other = Buffer.from(f.b); await untouched(f, async () => install(await flasherOn(mod, f, A), other), /made after our software/); }       // a copy with the rest of a note in it is none
    await anew(f, image);
  });
  t.diagnostic(JSON.stringify(seen)); assert.ok(seen.none && seen.torn && seen.complete);
});
test('S6 the rest of a note, cut while going back takes it away as its very last step', async t => {
  const image = constant(stockImage()), base = await ours(image), seen = {};
  for (const n of [-3, -2, -1]) await remainsOf(base, f => back(f, image), n, async (f, when) => {
    lives(f); const x = await flasherOn(mod, f, A), what = x.receipt ? 'complete' : x.receiptDamaged ? 'torn' : 'none'; seen[what] = (seen[what] || 0) + 1; if (n > -3) assert.match(when, /at 0x4f000/);
    if (what === 'complete') { if (CLEARS) await untouched(f, () => x.clearReceipt(), /complete/); const other = Buffer.from(f.b); await untouched(f, async () => install(x, other), /made after our software/); await back(f, image); assert.ok(f.b.equals(image)); lives(f, 2); }
    else await untouched(f, () => back(f, image), CLEARS ? /nothing has to be taken back.*nobody can say/ : /nobody can say/);
    await anew(f, image);
  });
  t.diagnostic(JSON.stringify(seen)); assert.ok(seen.torn && seen.complete);
});
test('S6 the note is only taken away where nothing else can have been begun, and never a complete one', async () => {
  const image = constant(stockImage()), { makeReceipt } = await import(SRC + '/stock.js'), b = A.files[manifest.app.file], old = table([['stocknvs', 0x40, 0, 0x9000, 0x40000], ['otadata', 1, 0, 0x49000, 0x2000], ['stockphy', 0x40, 1, 0x4B000, 0x1000], ['cfg', 1, 2, 0x4C000, 0x4000], ['ota_0', 0, 0x10, SLOTS[0], SLOT_SIZE], ['ota_1', 0, 0x11, SLOTS[1], SLOT_SIZE], ['photos', 0x41, 0, LOW, 0xCB0000]]);
  const torn = Buffer.from(makeReceipt({ mac: MAC, sha256: 'ab'.repeat(32) })).subarray(0, 60), lay = change => { const f = new SimFlash(image); torn.copy(f.b, NOTE); change(f); return f; }, no = async (why, change) => { const f = lay(change); await untouched(f, async () => (await flasherOn(mod, f, A)).clearReceipt(), e => { assert.match(e.message, why); assert.match(e.message, REFUSED); return true; }); };
  const yes = async change => { const f = lay(change), was = Buffer.from(f.b); await everyCut(f, async () => (await flasherOn(mod, f, A)).clearReceipt(), only(f, [ORIGINAL])); was.fill(0xFF, NOTE, NOTE + S); assert.ok(f.b.equals(was)); assert.deepEqual([...new Set(f.steps.map(s => s[1]))], [NOTE]); };
  await yes(() => {}); await yes(f => f.b.fill(0xFF, SLOTS[1], SLOTS[1] + SLOT_SIZE)); await yes(f => { rec(f, 0, record(1, 2)); rec(f, 1, Buffer.alloc(32, 0xFF)); });       // two original programs; only one; a new frame, whose record the loader has made
  await no(/there is none/, f => f.b.fill(0xFF, NOTE, NOTE + S)); await no(/complete/, f => Buffer.from(makeReceipt({ mac: MAC, sha256: 'ab'.repeat(32) })).copy(f.b, NOTE)); await no(/complete/, f => Buffer.from(makeReceipt({ something: 'newer than this page' })).copy(f.b, NOTE));
  // traces of ours, at every stage of an installation and after it
  await no(/holds our program/, f => whole(f, 1, b)); await no(/rest of a program/, f => whole(f, 1, LEFT['without its beginning'](Buffer.from(b)))); await no(/rest of a program/, f => whole(f, 1, b.subarray(0, 9000))); await no(/rest of a program/, f => { f.b.fill(0xFF, SLOTS[1], SLOTS[1] + SLOT_SIZE); f.b[SLOTS[1] + SLOT_SIZE - 1] = 0; });
  await no(/settings of our software/, f => { f.b[0x4C000 + 0x2FFF] = 0xFE; }); await no(/not the original/, f => { whole(f, 1, b); rec(f, 0, record(3, 4)); rec(f, 1, record(4, 2)); }); await no(/not divided like the original/, f => old.copy(f.b, 0x8000));
  // records that leave a doubt are none for this either
  await no(/not finished/, f => state(f, 0, 1)); await no(/unknown state 5/, f => state(f, 0, 5)); await no(/both start records are lost/, f => f.b.fill(0xFF, 0x49000, 0x4B000)); await no(/same number/, f => rec(f, 1, record(3, 2))); await no(/damaged/, f => f.b.fill(0, 0x4A000, 0x4A010));
});

// ---------- whole lives with bad luck ----------
/** Random numbers from a seed, so that every life can be repeated: LIFE=17 runs only that one, LIVES=100 a hundred times ten. */
const dice = seed => { let x = Math.imul(seed + 1, 2654435761) >>> 0 || 1; return n => { x ^= x << 13; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x % n; }; };
const newest = (n, ok) => ({ manifest, files: { ...files, [manifest.app.file]: new Uint8Array(program('picpak_family', (ok ? 'v' : DEAD + ' v') + n, 12000 + 512 * (n % 9), 100 + n)) } });
/** Somebody who has kept every copy and only does what the page says, without bad luck, until the newest version runs (`p`) or the original is back (no `p`). -> tries */
async function follow(f, copies, p, open = (f, p) => flasherOn(mod, f, p)) {
  const all = []; for (let i = 1, said = ''; i < 8; i++) {
    for (let q = start(f); q; q = q.works ? q.confirm() : start(f)); const x = await open(f, p || A), run = says(f); f.steps = []; assert.equal(x.kind, KIND[outcome(f)[0].project], 'taken for something else');
    if (p ? run?.build === Buffer.from(p.files[manifest.app.file].subarray(176, 208)).toString('hex').slice(0, 9) : x.kind === 'stock' && !x.receipt && !x.receiptDamaged) return i;
    try {
      const mine = copies.find(c => x.receipt?.sha256 === c.sha); if (x.receipt) assert.ok(mine, 'the note names a copy that nobody has');
      if (CLEARS && x.receiptDamaged && x.kind === 'stock') await x.clearReceipt(); else if (!p || /go back to the original software with this copy first/.test(said)) { said = ''; await x.restore((mine || copies.at(-1)).image, quiet); } else if (x.kind === 'ours') await x.update(quiet, run); else { if (!mine) copies.push(copyOf(await x.backup(quiet))); await x.install((mine || copies.at(-1)).image, quiet); }
    } catch (e) { if (e instanceof assert.AssertionError) throw e; said = e.message; all.push(said); assert.match(said, /Let the frame start|go back to the original software with this copy first/, 'a dead end: ' + said); assert.match(said, REFUSED); assert.equal(f.steps.length, 0, said); }
  }
  assert.fail('no end in sight: ' + all.join(' | '));
}
const copyOf = b => { const image = constant(Buffer.from(b)); return { image, get sha() { return this.kept ??= createHash('sha256').update(image).digest('hex'); } }; }, KEPT = copyOf(PRISTINE);
/** After a cut at any moment, with everything that it can leave, both ways have to be open. A job that works again when it is repeated is not enough. */
const WAYS = { 'a first installation': [() => new SimFlash(PRISTINE), async f => (await quick(f, A)).install(PRISTINE, quiet)], 'an update': [() => ours(PRISTINE), f => update(f, B)],
  'going back after an installation': [() => ours(PRISTINE), async f => (await quick(f, A)).restore(PRISTINE, quiet)], 'going back after an update': [() => ours(PRISTINE, { updated: true }), async f => (await quick(f, A)).restore(PRISTINE, quiet)] };
for (const [what, [prepare, job]] of Object.entries(WAYS)) test(`S1 the power fails at any moment of ${what}: what the page says leads to our newest version, and also back to the original`, async t => {
  const before = await prepare(), all = new SimFlash(before.b); await job(all); let n = 0;
  for (const step of moments(all.steps)) await remainsOf(before, job, step, async (f, when) => { n++; for (const to of [newest(50, true), undefined]) {
    const x = new SimFlash(f.b); try { await follow(x, [{ image: PRISTINE, sha: KEPT.sha }], to, quick); if (!to) assert.ok(x.b.equals(PRISTINE), 'not byte for byte the copy'); } catch (e) { throw new assert.AssertionError({ message: `${when}, then ${to ? 'the newest version' : 'the original'}: ${e.message}` }); } } });
  t.diagnostic(`${n} moments`);
});
/** A frame with its original software, and people who install, update, go back, take the wrong copy or an old answer, while the power fails at any moment. */
async function life(seed, did = []) { try { return await live(seed, did); } catch (e) { throw new assert.AssertionError({ message: `life ${seed}: ${e.message}. Before that: ${did.join('; ')}` }); } }
async function live(seed, did) {
  const d = dice(seed), f = new SimFlash(PRISTINE), copies = [KEPT], proven = new Set([ORIGINAL]); let n = 0, old; if (d(3) === 0) f.b.fill(0xFF, SLOTS[1], SLOTS[1] + SLOT_SIZE);
  for (let day = 0; day < 14; day++) {
    const works = d(3) > 0, p = newest(++n, works), v = 'picpak_family' + (works ? 'v' : DEAD + ' v') + n, x = await flasherOn(mod, f, p), copy = d(4) ? copies.find(c => c.sha === x.receipt?.sha256) || copies.at(-1) : copies[d(copies.length)]; let what, job, cut = '', no; assert.equal(x.kind, KIND[outcome(f)[0].project], 'taken for something else');
    if (x.kind === 'stock') [what, job] = [['install', () => x.install(copy.image, quiet)], ['a new copy, install', async () => { copies.push(copyOf(await x.backup(quiet))); await x.install(copies.at(-1).image, quiet); }], ['go back', () => x.restore(copy.image, quiet)], ['remove the note', () => x.clearReceipt()]][(x.receipt ? [0, 0, 0, 0, 1, 2, 2, 3] : x.receiptDamaged ? [0, 1, 2, 3, 3, 3, 3, 3] : [0, 1, 1, 1, 1, 1, 2, 3])[d(8)]];
    else [what, job] = [['update', () => x.update(quiet, says(f))], ['update, old answer', () => x.update(quiet, old)], ['go back', () => x.restore(copy.image, quiet)], ['install', () => x.install(copy.image, quiet)], ['remove the note', () => x.clearReceipt()]][[0, 0, 0, 0, 1, 2, 2, 2, 3, 4][d(10)]];
    old = says(f); const luck = d(2), was = Buffer.from(f.b.subarray(0, LOW)); f.steps = [];
    if (luck) f.watch = (kind, o, remains) => { const all = [...RECORDS, ...SLOTS, NOTE].includes(o); if (d(all ? 5 : 300)) return; f.left = 0; f.torn = d(remains().length); };
    try { await job(); } catch (e) { if (e instanceof Cut) cut = e.message; else no = e; } f.watch = null; f.left = Infinity; did.push(`${what} (${v.slice(13)})${cut && ', ' + cut}${no ? ', refused' : ''}`);
    if (no) { assert.equal(f.steps.length, 0, no.message); assert.ok(f.b.subarray(0, LOW).equals(was)); }
    only(f, works ? [...proven, v] : [...proven], v)(outcome(f), cut || 'after the job');
    for (let q = start(f), crashes = 0; ; q = start(f)) {                   // the frame starts. Sometimes the power fails before a program has proved itself
      assert.ok(q && crashes < 3, 'nothing works any more'); if (!q.works) crashes++; if (!q.works || d(8) === 0) { did.push('start of ' + q.version); continue; } q.confirm(); proven.add(name(q)); did.push(q.version + ' runs');
      if (q.project !== 'PicPak') break; if (d(2)) { f.b.fill(d(255), 0x9000 + 0x3000, 0x9000 + 0x3040); program('', '', 9000, d(99)).copy(f.b, 0x500000); }      // the original changes its settings and photos
      if (d(8) === 0) { const r = [0, 1].map(s => look(f.b, s)).find(r => r.slot === q.slot && r.sum && r.state === 2), v = 'V10.' + n; if (!r) break; whole(f, 1 - q.slot, program('PicPak', v, 24000, 60 + n)); rec(f, 1 - r.s, record(r.seq + 1, 2)); proven.add('PicPak' + v); did.push('updates itself to ' + v); } break;
    }
  }
  const a = await follow(f, copies, newest(++n, true)), b = await follow(f, copies); assert.equal(outcome(f)[0].project, 'PicPak'); return { a, b, did };
}
const LIVES = process.env.LIFE ? [[+process.env.LIFE]] : Array.from({ length: +process.env.LIVES || 8 }, (_, i) => Array.from({ length: 10 }, (_, k) => 10 * i + k));
for (const seeds of LIVES) test(`S1 S6 lives ${seeds[0]} to ${seeds.at(-1)} with bad luck: always something that has proved itself, and never a dead end`, async t => {
  const all = []; for (const s of seeds) all.push(await life(s)); const count = re => all.flatMap(l => l.did).filter(x => re.test(x)).length; if (process.env.LIFE) t.diagnostic(all[0].did.join('\n'));
  t.diagnostic(`${count(/\(/)} jobs, ${count(/power lost/)} cut off, ${count(/refused/)} refused, ${count(/^start of/)} starts that failed; at the end ${all.map(l => l.a + '+' + l.b).join(' ')} tries`);
});
