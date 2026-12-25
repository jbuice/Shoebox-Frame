// SPDX-License-Identifier: MIT
// Installing, updating, going back and the rescue: the power fails at every kind of moment, start records are in every state, copies, frames and readings are wrong, and whole lives have bad luck.
// The simulation (helpers/sim.mjs) knows which programs work. The code under test does not, and nothing of it is used to judge it. The findings of the fourth review on version 1.3.0: review4.test.mjs
import nodetest from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { registerHooks } from 'node:module';
import { receipt } from './helpers/frame.mjs';
import { CFG, Cut, DEAD, LIST, MAC, NOTE, S, SLOTS, SLOT_SIZE, SimFlash, USUAL, flasherOn as plain, inForce as known, listOf, noteOf, logOf, oldRecord, outcome, program, prove, record, run, says, settingsRecord, start, stockImage, table, validProgram, writeList } from './helpers/sim.mjs';
// The page's own MD5 is tested in protocol.test.mjs. Here it would take most of the time, like the sums of copies: those of a constant() one, which no test changes, are kept as long as it is.
registerHooks({ load: (url, ctx, next) => url.endsWith('/src/md5.js') ? { format: 'module', shortCircuit: true, source: `import { createHash } from 'node:crypto'; const sum = b => createHash('md5').update(b).digest('hex');
  export const md5 = b => { const kept = globalThis.CONSTANT.get(b.buffer), k = b.byteOffset + ' ' + b.length; if (!kept) return sum(b); if (!kept.has(k)) kept.set(k, sum(b)); return kept.get(k); };` } : next(url, ctx) });
globalThis.CONSTANT = new WeakMap(); let models = []; const constant = image => { globalThis.CONSTANT.set(image.buffer, new Map()); models = [image, ...models.slice(-1)]; return image; }, digest = crypto.subtle.digest.bind(crypto.subtle);      // the latest one, and PRISTINE
crypto.subtle.digest = (how, b) => { const kept = b.length === 1 << 24 && globalThis.CONSTANT.get(b.buffer); return kept ? kept.sha ??= digest(how, b) : digest(how, b); };
const { md5 } = await import('../src/md5.js'), { Stop } = await import('../src/protocol.js'), { Flasher } = await import('../src/flasher.js'), { Installer, KNOWN_LOADERS, copyName, makeReceipt, readReceipt } = await import('../src/installer.js'), { makeNote } = await import('../src/note.js');
// SHARD=2/6 runs every sixth test, starting with the second (test/run.sh runs all parts at the same time).
const [part, parts] = (process.env.SHARD || '0/1').split('/').map(Number); let count = 0;
const test = (name, f) => { if (count++ % parts === part) nodetest(name, f); };

const RECORDS = [0x49000, 0x4A000], RECEIPT = 0x4F000, LOW = LIST, ORIGINAL = 'PicPakV9.9.0', quiet = () => {}, name = p => (p ? p.project + p.version : 'nothing');
const pkg = (version, fill, size = 40000) => ({ manifest: { version, app: { file: 'app' } }, files: { app: new Uint8Array(program('picpak_family', version, size, fill)) } });
const A = pkg('1.5.1', 21), B = pkg('1.5.2', 22), C = pkg('1.5.3', 23), BAD = pkg('1.5.9 ' + DEAD, 24, 16000), OURS = 'picpak_family';
KNOWN_LOADERS.add(createHash('sha256').update(stockImage().subarray(0, 0x8000)).digest('hex'));

// ---------- the jobs, as the pages do them ----------
/** Where the flash is the same as a constant copy, byte for byte, its sum is the same too: comparing is ten times as fast as calculating. */
async function on(flash, p = A, { Class = Installer, running = says(flash) } = {}) {
  const f = await plain(Class, flash, p, { running: running ?? null }), { sum } = f;
  f.sum = async (o, n) => { const c = n >= S && models.find(c => c.subarray(o, o + n).equals(flash.b.subarray(o, o + n))); return c ? md5(c.subarray(o, o + n)) : sum(o, n); }; return f;
}
/** A cut, and what a check inside a job has found, come out of it as the cause of a Stop. */
const real = e => (e.cause instanceof Cut || e.cause instanceof assert.AssertionError ? e.cause : e), told = async job => { try { return await job(); } catch (e) { throw real(e); } };
const install = (f, p, image) => told(async () => (await on(f, p)).install(image, quiet)), update = (f, p, image) => told(async () => (await on(f, p)).update(quiet, image)), page = (f, p) => told(async () => (await on(f, p, { Class: Flasher })).update(quiet));
const back = (f, image, how) => told(async () => (await on(f)).restore(image, quiet, how)), rescue = (f, image, how) => told(async () => (await on(f)).rescue(image, quiet, { dead: true, ...how }));
/** Refused for this reason, and nothing was written. */
async function refused(flash, job, code, words = /./) {
  const was = Buffer.from(flash.b); flash.steps = []; let e; try { await job(); } catch (x) { e = x; } assert.ok(e, `accepted, ${flash.steps.length} steps, instead of ${code}`); if (e instanceof assert.AssertionError) throw e;
  assert.ok(e instanceof Stop && e.why, e.stack); if (code instanceof RegExp) assert.match(e.code, code); else assert.equal(e.code, code, e.message); assert.match(e.message, words); assert.equal(e.changed, false); assert.equal(flash.steps.length, 0, 'something was erased'); assert.ok(flash.b.equals(was), 'written although refused'); return e;
}
/** A frame on which our software was installed and works. updated: the original is not on it any more. */
async function ours(image, { updated = false } = {}) { const f = new SimFlash(image); await install(f, A, image); run(f); if (updated) { await update(f, B, image); run(f); } f.steps = []; return f; }
const whole = (flash, slot, p) => { flash.b.fill(0xFF, SLOTS[slot], SLOTS[slot] + SLOT_SIZE); Buffer.from(p).copy(flash.b, SLOTS[slot]); }, rec = (flash, sector, r) => { flash.b.fill(0xFF, RECORDS[sector], RECORDS[sector] + S); r.copy(flash.b, RECORDS[sector]); };
const state = (flash, sector, n) => flash.b.writeUInt32LE(n, RECORDS[sector] + 24), half = (flash, slot) => flash.b.subarray(SLOTS[slot], SLOTS[slot] + SLOT_SIZE), flip = (b, o) => { const c = Buffer.from(b); c[o] ^= 1; return c; };
const MINE = { interval: 7200, shuffle: 1, battery_mark: 0, name: 'Küche', daily_at: 1200, zone: [60, 1800000000, 120, 1810000000, 60] };
/** A frame as version 1.2, 1.3 or 1.4 has left it, in use for a while. both: also in the other half, so the original is gone. */
function older(image, version, { both = false } = {}) {
  const f = new SimFlash(image); whole(f, 1, program(OURS, version, 30000, 31)); rec(f, 1, record(4, 2)); if (both) whole(f, 0, program(OURS, '1.2.0', 28000, 32)); receipt(MAC, image).copy(f.b, RECEIPT); writeList(f.b, 17);
  if (version > '1.4') for (let k = 0; k < 3; k++) settingsRecord(9, 2, MINE).copy(f.b, CFG + k * S); else { oldRecord(9, MINE, { version }).copy(f.b, CFG + S); if (version > '1.3') f.b.write('PAST', CFG); } return f;
}
/** The settings that are in force, whatever version runs. */
const inForce = f => known(f.b, outcome(f).at(-1).version)?.settings;

// ---------- the power fails ----------
/** Where everything counts that a cut can leave there. */
const TELLS = [...RECORDS, ...SLOTS, ...SLOTS.map(o => o + NOTE), RECEIPT, CFG, CFG + S, CFG + 2 * S];
/** Moments worth trying: everything small, and the beginning, middle and end of everything big. And the sixth sector: then a part of the list of photos is gone, so much that the rest proves nothing any more. */
function moments(steps) {
  const pick = new Set(); let from = 0;
  for (let i = 1; i <= steps.length; i++) if (i === steps.length || steps[i][0] !== steps[i - 1][0] || steps[i][1] !== steps[i - 1][1] + S) { const n = i - from; for (const k of n <= 4 ? [0, 1, 2, 3] : [0, 1, 5, n >> 1, n - 1]) if (k < n) pick.add(from + k); from = i; }
  return [...pick].sort((a, b) => a - b);
}
/** Runs `job` once to its end, and then with the power cut at every moment, with everything that this can leave: each(flash, what, whether nothing at all was missing any more). -> how many */
async function everyCutOf(before, job, each) {
  const all = new SimFlash(before.b), kinds = []; all.watch = (what, o, remains) => kinds.push(TELLS.includes(o) ? remains().length : 1); await job(all); let n = 0;
  for (const at of moments(all.steps)) for (let torn = 0; torn < kinds[at]; torn++) {
    const f = new SimFlash(before.b); Object.assign(f, { left: at, torn }); let cut; await assert.rejects(job(f), e => { cut = e; return e instanceof Cut; }); Object.assign(f, { left: Infinity, steps: [] }); await each(f, cut.message, at === all.steps.length - 1 && torn === kinds[at] - 1); n++;
  }
  return n;
}
/** After a cut the frame is started: `alive` says what may run then. The job is done again and must complete. */
async function cutEverywhere(before, job, alive, complete) {
  const once = new SimFlash(before.b); await job(once); await complete(once); const boot = Buffer.from(before.b.subarray(0, 0x9000));
  return everyCutOf(before, job, async (f, when, last) => { await alive(f, when, last); assert.ok(f.b.subarray(0, 0x9000).equals(boot), when + ': loader or partition table touched'); await job(f).catch(e => { throw new Error(`${when}, and then the second try: ${e.message}`); }); await complete(f, when); });
}
/** The frame is started, and one of these has to stay. */
const stays = (f, names, when) => { const p = run(f); assert.ok(p?.works, when + ': nothing that works starts any more'); assert.ok(names.includes(name(p)), `${when}: ${name(p)} runs, not ${names.join(' or ')}`); return p; };

for (const active of [0, 1]) test(`B3 first installation, cut at any moment (original in half ${active})`, async t => {
  const image = constant(stockImage({ active })), orig = 'PicPakV9.9.' + active, its = image.subarray(SLOTS[active], SLOTS[active] + SLOT_SIZE);
  const n = await cutEverywhere({ b: image }, async f => { if (!says(f)) await install(f, A, image); }, (f, when, last) => { stays(f, [orig, ...last ? [OURS + '1.5.1'] : []], when); assert.ok(half(f, active).equals(its), when + ': original program touched'); },
    f => { stays(f, [OURS + '1.5.1'], 'installed'); assert.deepEqual(logOf(f.b), { gen: 2, photos: 2, settings: USUAL }); assert.ok(half(f, active).equals(its)); }); t.diagnostic(`${n} moments`);
});
for (const updated of [false, true]) test(`B3 update, cut at any moment (${updated ? 'the second one, on the photo page' : 'the first one, which replaces the original'})`, async t => {
  const image = constant(stockImage()), before = await ours(image, { updated }), v = updated ? B : A, next = updated ? C : B, old = OURS + v.manifest.version, slot = says(before).slot, good = Buffer.from(half(before, slot)), now = logOf(before.b);
  const n = await cutEverywhere(before, f => (updated ? page(f, next) : update(f, next, image)), (f, when, last) => { stays(f, [old, ...last ? [OURS + next.manifest.version] : []], when); assert.ok(half(f, slot).equals(good), when + ': the working program was touched'); assert.deepEqual(logOf(f.b), now, when); },
    f => { stays(f, [OURS + next.manifest.version], 'updated'); assert.deepEqual(logOf(f.b), now); }); t.diagnostic(`${n} moments`);
});
for (const [version, both] of ['1.2.0', '1.3.0', '1.4.0'].flatMap(v => [[v, false], [v, true]])) test(`B3 update from ${version}, ${both ? 'on the photo page' : 'with the original still there'}, cut at any moment: its settings stay in force`, async t => {
  const image = constant(stockImage()), before = older(image, version, { both }), good = Buffer.from(half(before, 1)); assert.deepEqual(inForce(before), MINE);
  const n = await cutEverywhere(before, f => (both ? page(f, B) : update(f, B, image)), (f, when, last) => { stays(f, [OURS + version, ...last ? [OURS + '1.5.2'] : []], when); assert.deepEqual(inForce(f), MINE, when); assert.ok(half(f, 1).equals(good) || last, when); assert.ok(listOf(f.b) >= 17); },
    f => { stays(f, [OURS + '1.5.2'], 'updated'); assert.deepEqual(inForce(f), MINE); assert.equal(says(f).settings_gen, logOf(f.b).gen); }); t.diagnostic(`${n} moments`);
});
for (const [what, opts, updated] of [['after one installation', {}, false], ['after an update', {}, true], ['original ran from the second half', { active: 1 }, false], ['original ran from the second half, after an update', { active: 1 }, true], ['only one original program', { other: false }, true]])
  test(`B3 going back, cut at any moment: ${what}`, async t => {
    const image = constant(stockImage(opts)), before = await ours(image, { updated }); program('', '', 30000, 9).copy(before.b, 0x400000);     // a photo of ours
    const n = await cutEverywhere(before, f => back(f, image), (f, when) => stays(f, [OURS + (updated ? '1.5.2' : '1.5.1'), 'PicPakV9.9.' + (opts.active || 0)], when), (f, when) => assert.ok(f.b.equals(image), `${when}: not byte for byte the copy`)); t.diagnostic(`${n} moments`);
  });
/** Is there a complete program that works, in one of the halves? The loader need not start it. */
const healthy = f => SLOTS.some(o => { const p = validProgram(f.b.subarray(o, o + SLOT_SIZE)); return p && !p.version.includes(DEAD); });
/** Frames on which nothing that works starts, made from one that was installed and updated: B, which works, is in half 0 then, and A in half 1. */
const LOST = { 'the start record names a version that never worked': f => { whole(f, 1, BAD.files.app); rec(f, 0, record(5, 2)); rec(f, 1, record(6, 2)); }, 'the other way round': f => { whole(f, 0, BAD.files.app); rec(f, 0, record(7, 2)); rec(f, 1, record(6, 2)); },
  'nothing that works is left': f => { whole(f, 0, BAD.files.app); whole(f, 1, pkg('1.5.8 ' + DEAD, 25).files.app); }, 'no program is complete': f => { half(f, 0).fill(0xFF, 0, S); half(f, 1).fill(0xA5, 9000, 9100); }, 'nothing at all is left': f => f.b.fill(0xFF, 0x49000, 0x4B000).fill(0xFF, SLOTS[0], LOW),
  'both start records are damaged, and the version that starts does not work': f => { whole(f, 0, BAD.files.app); f.b.fill(0xA5, 0x49000, 0x4B000); } };
for (const [what, change] of Object.entries(LOST)) for (const opts of [{}, { active: 1 }]) test(`M1 rescue, cut at any moment: ${what} (original in half ${opts.active || 0})`, async t => {
  const image = constant(stockImage(opts)), before = await ours(image, { updated: true }), orig = 'PicPakV9.9.' + (opts.active || 0); change(before); assert.ok(!outcome(before).at(-1)?.works); const one = healthy(before);
  assert.equal((await refused(before, () => back(before, image), 'silent')).why, 'Nobody can say whether the program on this frame works: it has not said so itself.'); await refused(before, async () => (await on(before)).rescue(image, quiet), 'silent'); await refused(before, () => page(before, C), 'silent');
  let came = 0; const n = await cutEverywhere(before, f => rescue(f, image), (f, when) => { assert.ok(!one || healthy(f), when + ': no program that works is left'); const p = run(f); if (p) { assert.ok((p.works || p.safe) && [orig, OURS + '1.5.1', OURS + '1.5.2'].includes(name(p)), `${when}: ${name(p)}`); came += p.project === OURS; } }, (f, when) => assert.ok(f.b.equals(image), `${when}: not byte for byte the copy`));
  t.diagnostic(`${n} moments, after ${came} of them an older version ran again`); assert.equal(came > 0, one);
});
test('B3 a version that does not prove itself gives way to the one before, also one of ours that is sound but finds no complete note', async () => {
  const image = constant(stockImage()), first = new SimFlash(image); await install(first, BAD, image); assert.equal(name(start(first)), OURS + BAD.manifest.version); stays(first, [ORIGINAL], 'failed first installation');
  const f = await ours(image); await update(f, BAD, image); stays(f, [OURS + '1.5.1'], 'failed update'); await page(f, B); const g = new SimFlash(f.b); g.b[SLOTS[0] + NOTE + 40] ^= 1; stays(g, [OURS + '1.5.1'], 'one bit of its note is wrong'); stays(f, [OURS + '1.5.2'], 'the same with its note');
});
test('B3 only the program of a release is used: a loader and a table that come with it are ignored', async () => {
  const image = constant(stockImage()), more = { bootloader: { file: 'other', offset: 0 }, partition_table: { file: 'other', offset: 0x8000 } }, P = { manifest: { ...A.manifest, ...more }, files: { ...A.files, other: new Uint8Array(program('', '', 18000, 8)) } };
  const f = new SimFlash(image); await install(f, P, image); stays(f, [OURS + '1.5.1'], 'installed'); assert.ok(f.b.subarray(0, 0x9000).equals(image.subarray(0, 0x9000)) && !f.steps.some(s => s[1] < 0x9000));
});
test('the note of a new version is complete before the version can start, and says what the one before has said', async () => {
  const image = constant(stockImage()), jobs = [[new SimFlash(image), (f, p) => install(f, p, image)], [await ours(image), (f, p) => update(f, p, image)], [await ours(image, { updated: true }), page], [older(image, '1.3.0', { both: true }), page], [older(image, '1.2.0'), (f, p) => update(f, p, image)]];
  for (const [f, job] of jobs) {
    const was = says(f), slot = was ? 1 - was.slot : 1; let seen = 0; f.steps = [];
    f.watch = (what, o, remains) => { const kept = Buffer.from(f.b.subarray(o, o + S)); for (const r of TELLS.includes(o) ? remains() : []) { r.copy(f.b, o); if (validProgram(half(f, slot))?.version === '1.5.3') { seen++; assert.ok(noteOf(f.b, slot), 'it could start, without its note'); } } kept.copy(f.b, o); }; await job(f, C); f.watch = null; assert.ok(seen);
    const n = noteOf(f.b, slot), old = was && was.release < 1004; assert.deepEqual([n.kind, n.records, n.settings, n.gen], was ? [2, was.records, was.settings, was.settings_gen] : [1, 0, USUAL, 1]); assert.equal(n.witness !== 255, !!old); stays(f, [OURS + '1.5.3'], 'started');
  }
});

// ---------- who may do what, and with which copy ----------
test('R1 the saved copy must be the same as all 16 MiB of the frame, and the receipt stays', async () => {
  const image = constant(stockImage());
  for (const [o, kind, first] of [[200, 'damaged'], [0x8010, 'damaged'], [0x9000 + 0x2200, 'changed', 'backup'], [0x4B100, 'changed', 'backup'], [CFG, 'damaged'], [SLOTS[0] + 700000, 'changed', 'backup'], [SLOTS[0] + 30000, 'changed', 'backup'], [SLOTS[1] + 10, 'changed', 'backup'], [SLOTS[1] + 900000, 'changed', 'backup'], [LOW + 200, 'changed', 'backup'], [0x700000, 'changed', 'backup'], [0xFFFFFF, 'changed', 'backup']])
    { const f = new SimFlash(image), e = await refused(f, () => install(f, A, flip(image, o)), 'copy'); assert.deepEqual([e.kind, e.first], [kind, first], o.toString(16)); }     // one bit in every region
  const mixed = Buffer.from(image); program(OURS, 'stale', 40000, 9).copy(mixed, SLOTS[1]); const m = new SimFlash(mixed); await refused(m, () => install(m, A, mixed), 'copy', /when Shoebox was on the frame/);
  // begun, then interrupted: only the first copy counts, and its receipt is not written again
  const f = new SimFlash(image); f.left = 10; await assert.rejects(install(f, A, image), Cut); f.left = Infinity; const note = Buffer.from(f.b.subarray(RECEIPT, RECEIPT + S)); assert.equal(readReceipt(note).sha256, createHash('sha256').update(image).digest('hex'));
  assert.equal((await refused(f, () => install(f, A, flip(image, LOW + 200)), 'copy', new RegExp(copyName(readReceipt(note)).replace('.', '\\.')))).kind, 'other-copy');
  f.steps = []; f.b[0x9000 + 0x3000] = 0; f.b[0x360000] = 7; await install(f, A, image); assert.ok(f.b.subarray(RECEIPT, RECEIPT + S).equals(note) && !f.steps.some(s => s[1] === RECEIPT), 'the original software ran in between: the copy stays valid, the receipt as it was');
  // the receipt itself was cut off
  const g = new SimFlash(image); g.left = 1; await assert.rejects(install(g, A, image), Cut); g.left = Infinity; g.b.fill(0xFF, RECEIPT + 100, RECEIPT + S); const h = new SimFlash(g.b);
  h.b[0x360000] ^= 1; assert.equal((await refused(h, () => install(h, A, image), 'copy', /Remove the damaged note/)).first, 'clearReceipt'); await install(g, A, image); stays(g, [OURS + '1.5.1'], 'installed');
  for (const other of [makeReceipt({ mac: '02:00:00:00:00:02', sha256: 'ab'.repeat(32) }), receipt('02:00:00:00:00:02', image), makeReceipt({ something: 'newer than this page' })]) { const k = new SimFlash(image); Buffer.from(other).copy(k.b, RECEIPT); assert.equal((await refused(k, () => install(k, A, image), 'copy')).kind, 'other-copy'); }
  // Shoebox runs already, and has said so
  const o = await ours(image); await refused(o, () => install(o, A, image), 'not-now', /update/);
});
test('R1 going back never writes the loader or the table, and asks for the receipt', async () => {
  const image = constant(stockImage()), f = new SimFlash(image), other = Buffer.from(image); program('', '', 16000, 8).copy(other);       // the review's case: no receipt, another sound loader
  await refused(f, () => back(f, other), 'loader', /start program/); await back(f, image); assert.equal(f.steps.length, 0, 'already the original'); f.b[LOW + 200] ^= 1; await refused(f, () => back(f, image), 'not-now', /original software already/);
  // no receipt any more. The original is still there, and the copy names this frame: that is enough. After an update a person has to answer for the copy
  const g = await ours(image); g.b.fill(0xFF, RECEIPT, RECEIPT + S); await back(g, image); assert.ok(g.b.equals(image)); const u = await ours(image, { updated: true }); u.b.fill(0xFF, RECEIPT, RECEIPT + S); await refused(u, () => back(u, image), 'vouch', /which copy belongs/);
  const v = await ours(image, { updated: true }); v.b.fill(0xFF, RECEIPT, RECEIPT + S); await back(v, image, { vouched: true }); assert.ok(v.b.equals(image));
  const h = await ours(image); program('', '', 16000, 8).copy(h.b); for (const how of [undefined, { vouched: true }]) await refused(h, () => back(h, image, how), 'loader', /start program/); const t = await ours(image); table([['nvs', 1, 2, 0x9000, 0x40000]]).copy(t.b, 0x8000); await refused(t, () => back(t, image), 'loader');
  const k = await ours(image, { updated: true }); await back(k, image); assert.ok(k.b.equals(image) && !k.steps.some(s => s[1] < 0x9000));
});
test('B1 going back and the rescue only with the right copy', async () => {
  const image = constant(stockImage()), f = await ours(image), d = await ours(image, { updated: true }); LOST['nothing that works is left'](d);
  for (const [g, job] of [[f, back], [d, rescue]]) for (const [img, kind, how] of [[stockImage({ mac: '02:00:00:00:00:02' }), 'other-frame'], [image.subarray(0, 1 << 20), 'damaged'], [flip(image, 5000), 'damaged'], [flip(image, 0x8020), 'damaged'], [flip(flip(image, SLOTS[0] + 9000), SLOTS[1] + 9000), 'damaged'], [stockImage({ mac: null }), 'other-copy'], [stockImage({ mac: null }), 'other-copy', { vouched: true }]])
    assert.equal((await refused(g, () => job(g, img, how), 'copy')).kind, kind);
  await refused(f, () => update(f, B, flip(image, 0xF00100)), 'copy');
});
test('B1 no installation without a fitting copy', async () => {
  const image = constant(stockImage()), f = new SimFlash(image); for (const bad of [new Uint8Array(0), stockImage({ mac: '02:00:00:00:00:02' }), stockImage({ active: 1 })]) await refused(f, () => install(f, A, bad), 'copy'); await assert.rejects(install(f, A, undefined)); assert.ok(f.b.equals(image));
});

// ---------- another frame at the port, and wrong readings ----------
const PRISTINE = constant(stockImage({ other: '0.1 ' + DEAD, size: 24000 }));
/** Everything that can be done, each with the frame that it begins with: [frame, job, what may run, what it has to come to]. fresh: the version that is brought, it may be tried. */
const now = (v, f) => assert.equal(name(outcome(f).at(-1)), OURS + v), asWas = f => assert.ok(f.b.equals(PRISTINE), 'not byte for byte the copy');
const WAYS = { 'a first installation': [() => new SimFlash(PRISTINE), async f => { if (!says(f)) await install(f, A, PRISTINE); }, [ORIGINAL, OURS + '1.5.1'], f => now('1.5.1', f)], 'an update that replaces the original': [() => ours(PRISTINE), f => update(f, B, PRISTINE), [OURS + '1.5.1', OURS + '1.5.2'], f => now('1.5.2', f)],
  'an update on the photo page': [() => ours(PRISTINE, { updated: true }), f => page(f, C), [OURS + '1.5.2', OURS + '1.5.3'], f => now('1.5.3', f)], ...Object.fromEntries(['1.3', '1.4'].map(v => ['an update from ' + v, [() => older(PRISTINE, v + '.0', { both: true }), f => page(f, C), [OURS + v + '.0', OURS + '1.5.3'], f => now('1.5.3', f)]])),
  'going back after an installation': [() => ours(PRISTINE), f => back(f, PRISTINE), [OURS + '1.5.1', ORIGINAL], asWas], 'going back after an update': [() => ours(PRISTINE, { updated: true }), f => back(f, PRISTINE), [OURS + '1.5.2', ORIGINAL], asWas] };
for (const [what, [prepare, , , complete]] of Object.entries(WAYS)) test(`B2 another frame at the port, from any moment of ${what} on, is never written to`, async t => {
  const before = await prepare(), other = new SimFlash(stockImage({ mac: '02:00:00:00:00:02', active: 1 })), was = Buffer.from(other.b), P = /photo page|from 1/.test(what) ? C : B, evidence = says(before); let n = 0;
  /** The socket: whatever is plugged in answers. With the k-th question it is the other one. */
  const go = async k => {
    const mine = new SimFlash(before.b), socket = { at: mine, get b() { return this.at.b; }, write(...a) { return this.at.write(...a); } }, x = await on(socket, P, { running: evidence }); let asked = 0;
    for (const q of ['sum', 'read', 'readMac']) { const f = x[q]; x[q] = (...a) => { if (asked++ === k) socket.at = other; return q === 'readMac' ? (socket.at === mine ? MAC : '02:00:00:00:00:02') : f(...a); }; }
    const job = what.startsWith('a first') ? x.install(PRISTINE, quiet) : what.startsWith('an update') ? x.update(quiet, PRISTINE) : x.restore(PRISTINE, quiet); if (k < 0) { await job; return asked; }
    const e = await job.then(() => null, real); assert.equal(other.steps.length, 0, `question ${k}: the other frame was written to`); n++; if (!e) return complete(mine); assert.equal(e.changed, mine.steps.length > 0); if (e.code === 'wrong-frame') return 1;
  };
  const all = await go(-1); let noticed = 0; for (let k = 0; k < all; k++) noticed += (await go(k)) ?? 0; assert.ok(other.b.equals(was)); assert.ok(noticed); t.diagnostic(`${n} moments, ${noticed} times by its address`);
});
test('one MiB reads as blank as long as the copy is made: the comparison before the installation finds it, and nothing is written', async () => {
  const image = constant(stockImage()), AT = SLOTS[0] & -0x100000, flash = new SimFlash(image), x = await on(flash), { sum, read } = x, gone = (o, n) => o < AT + 0x100000 && o + n > AT; x.sum = async (o, n) => (gone(o, n) ? createHash('md5').update(Buffer.alloc(n, 0xFF)).digest('hex') : sum(o, n)); x.read = async (o, n) => (gone(o, n) ? new Uint8Array(n).fill(0xFF) : read(o, n));
  const copy = Buffer.from(await x.backup(quiet)); assert.ok(!copy.equals(image)); Object.assign(x, { sum, read }); assert.equal((await refused(flash, () => told(() => x.install(copy, quiet)), 'copy')).kind, 'damaged');       // its loader is not there: such a copy is none
  const y = await on(flash), late = { sum: y.sum, read: y.read }, FAR = 0xF00000; y.sum = async (o, n) => (o === FAR ? createHash('md5').update(Buffer.alloc(n, 0xFF)).digest('hex') : late.sum(o, n)); const other = Buffer.from(await y.backup(quiet)); assert.ok(!other.equals(image)); Object.assign(y, late);
  const e = await refused(flash, () => told(() => y.install(other, quiet)), 'copy', /not as it was when this copy was made/); assert.deepEqual([e.kind, e.first], ['changed', 'backup']);
});
