// SPDX-License-Identifier: MIT
// Power cuts at every kind of moment while installing, updating and going back; wrong copies; wrong frames.
// SRC and FW select other sources: tests/on_old_code.sh runs this file on the version that was reviewed, where it must fail.
/* On the reviewed version these must fail (read by tests/on_old_code.sh):
SHOULD_FAIL: B3 first installation, cut at any moment \(original in half 0
SHOULD_FAIL: B3 first installation, cut at any moment \(original in half 1
SHOULD_FAIL: B3 first installation, cut at any moment: something
SHOULD_FAIL: B3 update that brings another loader
SHOULD_FAIL: B3 an update while the last version is still on trial
SHOULD_FAIL: B3 a version that does not prove itself
SHOULD_FAIL: B3 going back, cut at any moment: after an update
SHOULD_FAIL: B1 going back only with the right copy
SHOULD_FAIL: B1 no installation without a fitting copy
SHOULD_FAIL: B2 another frame on the same connection
*/
import nodetest from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { Cut, MAC, S, SLOTS, SLOT_SIZE, SimFlash, flasherOn, program, start, stockImage } from './helpers/sim.mjs';
const SRC = process.env.SRC || new URL('../src', import.meta.url).pathname, FW = process.env.FW || new URL('../../fw/prebuilt', import.meta.url).pathname;
const mod = await import(SRC + '/flasher.js'), OLD = !mod.WrongFrame, manifest = JSON.parse(readFileSync(FW + '/manifest.json'));
const files = Object.fromEntries(['bootloader', 'partition_table'].filter(k => manifest[k]).map(k => [manifest[k].file, new Uint8Array(readFileSync(FW + '/' + manifest[k].file))]));
const pkg = (version, fill) => ({ manifest, files: { ...files, [manifest.app.file]: new Uint8Array(program('picpak_family', version, 40000, fill)) } });
const A = pkg('1', 21), B = pkg('2', 22);
const install = (f, image) => (OLD ? f.install(() => {}) : f.install(image, () => {}));
const quiet = () => {};
// SHARD=2/6 runs every sixth test, starting with the second (test/run.sh runs all parts at the same time)
const [part, parts] = (process.env.SHARD || '0/1').split('/').map(Number); let count = 0;
const test = (name, f) => { if (count++ % parts === part) nodetest(name, f); };
/** A frame on which our software runs and has confirmed itself. */
async function ours(image, { updated = false } = {}) {
  const flash = new SimFlash(image); await install(await flasherOn(mod, flash, A), image); start(flash).confirm();
  if (updated) { await (await flasherOn(mod, flash, B)).update(quiet); start(flash).confirm(); }
  return flash;
}
/** Moments worth trying: everything small, and the beginning, middle and end of everything big. */
function moments(steps) {
  const pick = new Set(); let from = 0;
  for (let i = 1; i <= steps.length; i++) if (i === steps.length || steps[i][0] !== steps[i - 1][0] || steps[i][1] !== steps[i - 1][1] + S) { const n = i - from; for (const k of n <= 4 ? [0, 1, 2, 3] : [0, 1, n >> 1, n - 1]) if (k < n) pick.add(from + k); from = i; }
  return [...pick].sort((a, b) => a - b);
}
/** Run `job` with the power cut at every moment; `alive` looks at what is left, then the job is done again and must complete. */
async function cutEverywhere(before, job, alive, complete) {
  const whole = new SimFlash(before.b); await job(whole); complete(whole); const list = moments(whole.steps); assert.ok(list.length >= 8, 'only ' + list.length);
  for (const n of list) {
    const flash = new SimFlash(before.b); flash.left = n; let cut; await assert.rejects(job(flash), e => { cut = e; return e instanceof Cut; }); flash.left = Infinity;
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
  const n = await cutEverywhere(before, async f => (await flasherOn(mod, f, next)).update(quiet),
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
  await cutEverywhere(before, async f => (await flasherOn(mod, f, C)).update(quiet), (f, when) => { const p = start(f); assert.ok(p, when + ': nothing starts any more'); p.confirm(); bootArea(f, boot, when); }, () => {});
});
test('B3 a version that does not prove itself gives way to the one before', async () => {
  const image = stockImage(), first = new SimFlash(image); await install(await flasherOn(mod, first, A), image);
  assert.equal(start(first).project, 'picpak_family'); assert.equal(start(first)?.project, 'PicPak', 'failed first installation');
  const f = await ours(image); await (await flasherOn(mod, f, B)).update(quiet); assert.equal(start(f).version, '2'); assert.equal(start(f).version, '1', 'failed update');
});
test('B3 an update while the last version is still on trial never touches the good one', async () => {
  const image = stockImage(), f = await ours(image), good = start(new SimFlash(f.b)); await (await flasherOn(mod, f, B)).update(quiet); start(f);     // version 2 has started but not confirmed itself
  const keep = Buffer.from(f.b.subarray(SLOTS[good.slot], SLOTS[good.slot] + SLOT_SIZE));
  await cutEverywhere(f, async x => (await flasherOn(mod, x, pkg('3', 23))).update(quiet), (x, when) => { starts(x, ['picpak_family1', 'picpak_family2'], when, 'picpak_family3'); assert.ok(x.b.subarray(SLOTS[good.slot], SLOTS[good.slot] + SLOT_SIZE).equals(keep), when); }, x => assert.equal(start(x).version, '3'));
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
  await refuse(broken(5000), /start program/); await refuse(broken(0x8020), /layout/); await refuse(broken(SLOTS[0] + 9000), /missing or damaged/); await refuse(broken(0xF00100), /not the copy that was saved/);
});
test('B1 no installation without a fitting copy', async () => {
  const image = stockImage(), f = new SimFlash(image), x = await flasherOn(mod, f, A);
  for (const bad of [undefined, new Uint8Array(0), stockImage({ mac: '02:00:00:00:00:02' }), stockImage({ active: 1 })]) await assert.rejects(async () => install(x, bad));
  assert.ok(f.b.equals(image));
});
test('B2 another frame on the same connection is never written to', async () => {
  const image = stockImage(), f = new SimFlash(image), x = await flasherOn(mod, f, A); x.now = '02:00:00:00:00:02';
  await assert.rejects(install(x, image)); assert.ok(f.b.equals(image), 'the other frame was written to');
  const g = await ours(image), was = Buffer.from(g.b), y = await flasherOn(mod, g, B); y.now = '02:00:00:00:00:02'; await assert.rejects(y.update(quiet)); await assert.rejects(y.restore(image, quiet)); assert.ok(g.b.equals(was));
});
