// SPDX-License-Identifier: MIT
// Installing, updating, going back and the rescue: the power fails at every kind of moment, start records are in every state, copies, frames and readings are wrong, and whole lives have bad luck.
// The simulation (helpers/sim.mjs) knows which programs work. The code under test does not, and nothing of it is used to judge it. The findings of the fourth review on version 1.3.0: review4.test.mjs
import nodetest from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { registerHooks } from 'node:module';
import { receipt } from './helpers/frame.mjs';
import { CFG, Cut, DEAD, LIST, LIST_SIZE, MAC, NOTE, S, SLOTS, SLOT_SIZE, SimFlash, USUAL, buildOf, entry, flasherOn as plain, inForce as known, listOf, look, noteOf, logOf, oldRecord, outcome, place, program, prove, record, renew, run, save, says, settingsRecord,
  start, stockImage, table, validProgram, writeList, writeNote } from './helpers/sim.mjs';
// The page's own MD5 is tested in protocol.test.mjs. Here it would take most of the time, like the sums of copies: those of a constant() one, which no test changes, are kept as long as it is.
registerHooks({ load: (url, ctx, next) => url.endsWith('/src/md5.js') ? { format: 'module', shortCircuit: true, source: `import { createHash } from 'node:crypto'; const sum = b => createHash('md5').update(b).digest('hex');
  export const md5 = b => { const kept = globalThis.CONSTANT.get(b.buffer), k = b.byteOffset + ' ' + b.length; if (!kept) return sum(b); if (!kept.has(k)) kept.set(k, sum(b)); return kept.get(k); };` } : next(url, ctx) });
globalThis.CONSTANT = new WeakMap(); let models = []; const constant = image => { globalThis.CONSTANT.set(image.buffer, new Map()); models = [image, ...models.slice(-1)]; return image; }, digest = crypto.subtle.digest.bind(crypto.subtle);      // the latest one, and PRISTINE
crypto.subtle.digest = (how, b) => { const kept = b.length === 1 << 24 && globalThis.CONSTANT.get(b.buffer); return kept ? kept.sha ??= digest(how, b) : digest(how, b); };
const { md5 } = await import('../src/md5.js'), { Stop } = await import('../src/protocol.js'), { Flasher } = await import('../src/flasher.js'), { Installer, KNOWN_LOADERS, copyName, makeReceipt, readReceipt } = await import('../src/installer.js'), { makeNote } = await import('../src/note.js');
// SHARD=2/6 runs every sixth test, starting with the second (test/run.sh runs all parts at the same time). LONG=1: also what usually is left out, see some()
const [part, parts] = (process.env.SHARD || '0/1').split('/').map(Number), LONG = !!process.env.LONG; let count = 0;
const test = (name, f) => { if (count++ % parts === part) nodetest(name, f); };
/** Random numbers from a seed, so that everything can be repeated. */
const dice = seed => { let x = Math.imul(seed + 1, 2654435761) >>> 0 || 1; return n => { x ^= x << 13; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x % n; }; };
/** Every n-th one, another one each time it is asked; with LONG all of them. */
const some = n => { let k = 0; return () => LONG || k++ % n === 0; };

const RECORDS = [0x49000, 0x4A000], RECEIPT = 0x4F000, LOW = LIST, ORIGINAL = 'PicPakV9.9.0', quiet = () => {}, name = p => (p ? p.project + p.version : 'nothing');
const pkg = (version, fill, size = 40000) => ({ manifest: { version, app: { file: 'app' } }, files: { app: new Uint8Array(program('picpak_family', version, size, fill)) } }), buildIn = p => Buffer.from(p.files.app.subarray(176, 208)).toString('hex').slice(0, 9);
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
/** 1.4.0 has come back after a trial of 1.5. The new program has erased one of the three places and written it itself, that is how it proves that it can save, and then it has given up. */
const TRACES = { 'written by the new one': () => {}, 'with an entry of the new format': f => place(0, entry(9, 2, MINE)).copy(f.b, CFG), 'cut off while it was being written': f => f.b.fill(0xFF, CFG, CFG + S) };
for (const [where, next] of [['installer', update], ['photo', page]]) test(`B3 version 1.4.0 has come back after a trial of 1.5, and one of its places is not its own any more. The next update on the ${where} page, cut at any moment: its settings stay in force, and also with the one after that`, async t => {
  for (const [what, trace] of Object.entries(TRACES)) {
    const image = constant(stockImage()), before = older(image, '1.4.0'); await update(before, BAD, image); assert.equal(start(before).version, BAD.manifest.version); prove(before.b); trace(before); stays(before, [OURS + '1.4.0'], what); assert.deepEqual(inForce(before), MINE, what);
    const n = await cutEverywhere(before, f => next(f, B, image), (f, when, last) => { stays(f, [OURS + '1.4.0', ...last ? [OURS + '1.5.2'] : []], when); assert.deepEqual(inForce(f), MINE, when); }, f => { stays(f, [OURS + '1.5.2'], what); assert.deepEqual(inForce(f), MINE); });
    await next(before, B, image); run(before); await next(before, C, image); stays(before, [OURS + '1.5.3'], what); assert.deepEqual(inForce(before), MINE); assert.equal(says(before).settings_gen, logOf(before.b).gen); t.diagnostic(`one place ${what}: ${n} moments`);
  }
});
test('B3 the places of 1.4 are renewed one after the other as soon as 1.5 has proven itself. An update at each of these moments brings along what the frame says', async () => {
  const f = older(PRISTINE, '1.4.0', { both: true }), gens = []; await page(f, B); start(f).confirm(); prove(f.b);
  for (const p of [1, 2, 0, null]) { const g = new SimFlash(f.b), e = says(g); assert.ok(e.confirmed && e.version === '1.5.2'); gens.push(e.settings_gen); await page(g, C); assert.equal(noteOf(g.b, 1 - e.slot).gen, e.settings_gen); stays(g, [OURS + '1.5.3'], `before place ${p}`); assert.deepEqual(inForce(g), MINE); if (p !== null) renew(f.b, p); }
  assert.ok(gens.every((n, i) => !i || n > gens[i - 1]), gens.join(' '));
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
for (const active of [0, 1]) test(`Shoebox does not start any more, and the copy is lost: it is written once more, cut at any moment, and the original beside it is not touched (in half ${active})`, async t => {
  const image = constant(stockImage({ active })), orig = 'PicPakV9.9.' + active, mine = 1 - active, its = image.subarray(SLOTS[active], SLOTS[active] + SLOT_SIZE), again = (f, p = B, how = { dead: true }) => told(async () => (await on(f, p)).repair(quiet, how)); let n = 0;
  const sick = { 'it crashes': f => whole(f, mine, BAD.files.app), 'its program is damaged': f => half(f, mine).fill(0xA5, 9000, 9100), 'its beginning is missing, and only its note says whose half it is': f => { half(f, mine).fill(0xFF, 0, S); Buffer.from(makeNote({ kind: 1, mac: MAC, build: buildIn(B), gen: 1 })).copy(f.b, SLOTS[mine] + NOTE); }, 'it crashes, and the note that names the copy is damaged': f => { whole(f, mine, BAD.files.app); f.b[RECEIPT + 40] ^= 1; } };
  for (const [what, change] of Object.entries(sick)) {
    const before = await ours(image); program('', '', 30000, 9).copy(before.b, 0x400000); writeList(before.b, 17); change(before); const was = Buffer.from(half(before, mine)), note = Buffer.from(before.b.subarray(RECEIPT, RECEIPT + S)); assert.ok(name(outcome(before).at(-1)) === orig || !outcome(before).at(-1).works, what);
    n += await cutEverywhere(before, async f => { if (name(outcome(f).at(-1)) !== OURS + '1.5.2') await again(f); }, async (f, when, last) => {
      assert.ok(half(f, active).equals(its) && f.b.subarray(RECEIPT, RECEIPT + S).equals(note), `${what}, ${when}: the original or the note was touched`); const p = run(f); if (last && p?.project === OURS) return; const now = half(f, mine); assert.ok(name(p) === orig || now.subarray(0, NOTE).equals(was.subarray(0, NOTE)), `${what}, ${when}: ${name(p)} starts`);       // or nothing has happened yet, but for the note
      if (n % 9 === 0 || /at 0x(49|4a|4c|4d|4e|35.)000/.test(when)) {
        let s = await (await quick(f, B)).situation(); if (s.state === 'silent') s = await (await quick(f, B)).situation({ tried: true }); assert.ok(s.actions.includes('repair'), `${what}, ${when}: ${s.state} offers ${s.actions}, and nothing that needs no copy`);
        assert.notEqual(s.state, 'going-back', `${what}, ${when}: nobody has begun to go back, and the page would say so`); assert.equal(s.beside, active, when);
      } n++;
    }, f => { stays(f, [OURS + '1.5.2'], what); assert.deepEqual(logOf(f.b), { gen: 2, photos: 2, settings: USUAL }); assert.ok(half(f, active).equals(its)); });
  }
  // a new version that does not work either: the original runs, and all of it is possible once more. And when the copy turns up again it is accepted, and everything goes back
  const f = await ours(image); sick['it crashes'](f); await again(f, BAD); stays(f, [orig], 'the new one crashes, too'); await again(f, B, {}); stays(f, [OURS + '1.5.2'], 'and then it works'); await back(f, image); assert.ok(f.b.equals(image)); t.diagnostic(`${n} moments`);
});
test('Shoebox once more without the copy: one that works is not written over because of a wrong reading, whatever that says', async t => {
  let n = 0; for (const active of [0, 1]) { const image = constant(stockImage({ active })), f = await ours(image); for (const kind of ODD) for (let k = 0, asked = 1; k < asked; k++, n++) {
    const x = await on(f, B, { running: null }), odd = slip(x, f, k, kind); await refused(f, () => told(() => x.repair(quiet)), /./).catch(e => { throw new Error(`${odd.hit}: ${e.message}`); }); asked = Math.max(asked, odd.asked); } }
  t.diagnostic(`${n} questions`); assert.ok(n > 40);
});
for (const [what, damage] of Object.entries({ 'the original has written over a part of it': f => program('', '', 9 * S, 77).copy(f.b, LIST), 'going back was cut off in its first sectors': f => f.b.fill(0xFF, LIST, LIST + 5 * S), 'going back was cut off in its last sector, which has two wrong bits in its first word': f => { f.b.fill(0xFF, LIST, LIST + 15 * S); f.b[LIST + 15 * S] |= 1; f.b[LIST + 15 * S + 2] |= 2; }, 'nothing is wrong with it': () => {} })) test(`the list of photos of a Shoebox from before, and ${what}: whatever puts Shoebox on the frame anew, cut at any moment, it begins with a new list, and keeps itself`, async t => {
  const image = constant(stockImage()), lost = async () => { const f = await ours(image); writeList(f.b, 17); damage(f); return f; }, broken = f => half(f, 1).fill(0xA5, 9000, 9100), again = f => told(async () => (await on(f, B)).repair(quiet, { dead: true })), anew = f => install(f, B, image), seen = [];
  for (const [from, change, job] of [['silent', f => whole(f, 1, BAD.files.app), again], ['begun', broken, anew], ['begun', broken, again], ['gave-up', f => { whole(f, 1, BAD.files.app); rec(f, 1, record(2, 3)); for (let i = 0; i < 3; i++) place(i, entry(1, 1)).copy(f.b, CFG + i * S); }, anew]]) {
    const f = await lost(); change(f); let s = await (await quick(f, B)).situation(); assert.equal(s.state, from);
    seen.push(await cutEverywhere(f, async x => { if (name(outcome(x).at(-1)) !== OURS + '1.5.2') await job(x); }, () => {}, (x, when = 'at once') => { stays(x, [OURS + '1.5.2'], `${from}, ${when}`); assert.equal(listOf(x.b), 1, 'its photos are gone, as the page says'); assert.deepEqual(logOf(x.b), { gen: 2, photos: 2, settings: USUAL }); }));
  }
  t.diagnostic(`${seen} moments`);
});
test('the photos of the original stay as they are until a program of ours has proven itself, also when an installation is begun again', async () => {
  const image = constant(stockImage()), touched = f => f.steps.some(([, o]) => o >= LIST), f = new SimFlash(image); await install(f, A, image); assert.ok(!touched(f)); const g = new SimFlash(image); g.left = 20; await assert.rejects(install(g, A, image), Cut); g.left = Infinity;
  for (const job of [x => install(x, B, image), x => told(async () => (await on(x, B)).repair(quiet))]) { const x = new SimFlash(g.b); await job(x); assert.ok(!touched(x) && x.b.subarray(LIST).equals(image.subarray(LIST))); stays(x, [OURS + '1.5.2'], 'begun again'); }
});
test('Shoebox once more without the copy: what is there was saved right before, and if the frame is not as in that file any more, nothing is written', async () => {
  const image = constant(stockImage()), f = await ours(image); writeList(f.b, 17); program('', '', 30000, 9).copy(f.b, 0x400000); whole(f, 1, BAD.files.app); const saved = Buffer.from(await (await on(f, B)).backup(quiet)); assert.ok(saved.equals(f.b)); const again = (x, how) => told(async () => (await on(x, B)).repair(quiet, { dead: true, image: saved, ...how }));
  for (const [what, at] of Object.entries({ 'the settings of the original': 0x9100, 'a start record': RECORDS[0] + 24, 'our settings': CFG + 40, 'the note that names the copy': RECEIPT + 700, 'the original program': SLOTS[0] + 9000, 'our program': SLOTS[1] + 9000, 'our note': SLOTS[1] + NOTE + 90, 'the list of photos': LIST + 60, 'a photo': 0x400100, 'the very last byte': (1 << 24) - 1 })) {
    const x = new SimFlash(f.b); x.b[at] ^= 1; const e = await refused(x, () => again(x), 'copy', /not as it was when this copy was made.*Save a new copy of what is on it now/).catch(e => { throw new Error(`${what}: ${e.message}`); }); assert.deepEqual([e.kind, e.first], ['changed', 'backup']);
  }
  await again(f); stays(f, [OURS + '1.5.2'], 'as it was'); assert.ok(half(f, 0).equals(image.subarray(SLOTS[0], SLOTS[0] + SLOT_SIZE)));
});
test('Shoebox once more without the copy: only where it cannot lose anything', async () => {
  const image = constant(stockImage()), again = (f, how, running) => async () => (await on(f, B, { running })).repair(quiet, how), dead = { dead: true }, make = async (change, how) => { const f = await ours(image, how); change(f); return f; }, crash = f => whole(f, 1, BAD.files.app);
  await refused(new SimFlash(image), again(new SimFlash(image), dead), 'no-repair', /does not have both.*With your copy/); const works = await ours(image); await refused(works, again(works, dead), 'not-now', /use the update/);
  const silent = await make(crash); for (const how of [undefined, {}, { dead: 'yes' }]) await refused(silent, again(silent, how), 'silent', /does not start any more/);        // the loader still starts it, and nobody has seen that it does nothing
  for (const [what, change, how] of [['after an update the original is gone', f => { whole(f, 0, BAD.files.app); whole(f, 1, BAD.files.app); }, { updated: true }], ['the original is damaged', f => { crash(f); half(f, 0).fill(0, 9000, 9001); }], ['nobody has given the other half up', f => { half(f, 1).fill(0xFF); }], ['another program is there', f => whole(f, 1, program('something', '7', 9000, 3))]]) { const f = await make(change, how); await refused(f, again(f, dead), 'no-repair', undefined, what); }
  const strange = await make(crash); program('', '', 15000, 77).copy(strange.b.fill(0xFF, 0, 0x8000)); await refused(strange, again(strange, dead), 'loader', /nobody has tried/); await again(strange, { dead: true, loader: true })(); stays(strange, [OURS + '1.5.2'], 'agreed');
  const safe = await make(crash), e = { ...says(works), safe: true }; assert.ok(await again(safe, dead, e)());      // in its safe mode it answers, and does not work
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
test('B3 R2 no update while the last version is still on trial', async () => {
  const image = constant(stockImage()), f = await ours(image, { updated: true }), good = says(f); await page(f, C); const trial = { ...good, slot: 1 - good.slot, build: buildIn(C), version: '1.5.3', confirmed: false }, by = (x, running) => async () => (await on(x, A, { Class: Flasher, running })).update(quiet);
  await refused(f, by(f, good), 'unclear');                                          // written, not started: what the version before has said does not count any more
  start(f); for (const e of [trial, { ...trial, confirmed: true }]) { const g = new SimFlash(f.b); await refused(g, by(g, e), e.confirmed ? 'unclear' : 'trial'); await refused(g, async () => (await on(g, A, { running: e })).restore(image, quiet), e.confirmed ? 'unclear' : 'silent'); }
  stays(f, [OURS + '1.5.2'], 'the next start goes back'); await page(f, C); stays(f, [OURS + '1.5.3'], 'and then an update is possible');
});
test('R2 what the running software says has to agree with everything that is found', async () => {
  const image = constant(stockImage()), f = await ours(image, { updated: true }), ok = says(f), by = e => async () => (await on(f, C, { Class: Flasher, running: e })).update(quiet);
  for (const [e, code] of [[null, 'silent'], [{ ...ok, slot: 1 - ok.slot }, 'unclear'], [{ ...ok, build: '012345678' }, 'unclear'], [{ ...ok, build: undefined }, 'unclear'], [{ ...ok, mac: '02:00:00:00:00:02' }, 'silent'], [{ ...ok, confirmed: false }, 'trial'], [{ ...ok, safe: true }, 'safe-mode'], [{ ...ok, settings: null }, 'settings'],
    [{ ...ok, settings_gen: ok.settings_gen + 1 }, 'settings'], [{ ...ok, store: 'error' }, 'store'], [{ ...ok, store: 'new' }, 'store'], [{ ...ok, records: 0 }, 'store']]) await refused(f, by(e), code);
  const g = await ours(image), told = says(g); await refused(g, () => page(g, C), 'other-half', /installer page/); await refused(g, () => update(g, C), 'other-half'); half(g, 0).fill(0xA5, 0, S); await refused(g, () => page(g, C), 'other-half'); assert.equal(told.other, 'original');
});
test('the same version again is an ordinary update: with the copy as long as the original is there, and from then on the photo page can do it alone', async () => {
  const image = constant(stockImage()), f = new SimFlash(image); await install(f, A, image); run(f); const own = buildOf(f.b, 1);
  let s = await (await on(f, A)).situation(); assert.deepEqual([s.state, s.actions[0], s.actions.includes('update'), s.newest, s.other, s.photoPage], ['shoebox', 'start', true, true, 'original', false]);      // possible, but nobody is told to: the original would be gone
  await refused(f, () => page(f, A), 'other-half', /installer page/); await refused(f, () => update(f, A), 'other-half'); await refused(f, () => update(f, A, flip(image, 0x700000)), 'copy', /not the copy that was saved/); await refused(f, () => update(f, A, stockImage({ mac: '02:00:00:00:00:02' })), 'copy', /another frame/);
  assert.ok(half(f, 0).equals(image.subarray(SLOTS[0], SLOTS[0] + SLOT_SIZE)));
  const n = await cutEverywhere(f, x => update(x, A, image), (x, when) => { stays(x, [OURS + '1.5.1'], when); }, x => { stays(x, [OURS + '1.5.1'], 'the same again'); assert.deepEqual([0, 1].map(i => buildOf(x.b, i)), [own, own]); }); assert.ok(n > 20);
  await update(f, A, image); stays(f, [OURS + '1.5.1'], 'the same again'); assert.equal(says(f).slot, 0); s = await (await on(f, A)).situation(); assert.deepEqual([s.newest, s.other, s.photoPage], [true, 'shoebox', true]);
  await page(f, B); stays(f, [OURS + '1.5.2'], 'the photo page, without a copy'); await page(f, B); stays(f, [OURS + '1.5.2'], 'again'); await update(f, A); stays(f, [OURS + '1.5.1'], 'an older one'); await back(f, image); assert.ok(f.b.equals(image));
});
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
test('R1 the pristine original is accepted afterwards, a changed copy never got in', async () => {
  const image = constant(stockImage()), f = new SimFlash(image); await refused(f, () => install(f, A, flip(flip(image, LOW + 200), 0x9000 + 0x2200)), 'copy'); await install(f, A, image); run(f); await back(f, image); assert.ok(f.b.equals(image));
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
test('a start program that nobody has tried is told before anything is written', async () => {
  const image = constant(Buffer.from(stockImage())); program('', '', 15000, 77).copy(image.fill(0xFF, 0, 0x8000)); const f = new SimFlash(image), s = await (await on(f)).situation(), sum = createHash('sha256').update(image.subarray(0, 0x8000)).digest('hex'); assert.deepEqual([s.state, s.loader], ['original', { known: false, sha256: sum }]);
  assert.equal((await refused(f, () => install(f, A, image), 'loader', /nobody has tried/)).sha256, sum); await told(async () => (await on(f)).install(image, quiet, { loader: true })); stays(f, [OURS + '1.5.1'], 'agreed'); await refused(f, () => update(f, B, image), 'loader'); await told(async () => (await on(f, B)).update(quiet, image, { loader: true })); stays(f, [OURS + '1.5.2'], 'agreed');
  await back(f, image); assert.ok(f.b.equals(image), 'going back needs no such answer');
});
test('a frame whose radio has never been on: its copy names no frame. A whole life, and the nameless copy of another frame is refused before the first write', async t => {
  const image = constant(stockImage({ mac: null })), empty = Buffer.from(image); empty.fill(0xFF, 0x9000, 0x49000); const other = flip(image, 0xF00100), f = new SimFlash(image), x = await on(f), copy = Buffer.from(await x.backup(quiet)); assert.ok(copy.equals(image));
  assert.deepEqual([(await x.belongs(copy)).mac, (await x.matches(copy)).mac], [MAC, MAC]); const e = await refused(f, () => install(f, A, other), 'copy', /does not say itself which frame.*Save a new copy of this frame now/); assert.deepEqual([e.kind, e.first], ['changed', 'backup']); await refused(f, async () => (await on(f)).belongs(other), 'vouch', /this copy does not say itself/);
  await refused(f, () => back(f, other), 'not-now'); await refused(f, () => install(f, A, stockImage({ mac: '02:00:00:00:00:02' })), 'copy', /another frame/);
  // the receipt was cut off: again only everything counts
  const c = new SimFlash(image); c.left = 1; await assert.rejects(install(c, A, image), Cut); c.left = Infinity; c.b.fill(0xFF, RECEIPT + 60, RECEIPT + S); await refused(c, () => install(c, A, other), 'copy', /Remove the damaged note/); await install(c, A, image); stays(c, [OURS + '1.5.1'], 'installed');
  await cutEverywhere(f, async g => { if (!says(g)) await install(g, A, image); }, (g, when, last) => stays(g, [ORIGINAL, ...last ? [OURS + '1.5.1'] : []], when), g => stays(g, [OURS + '1.5.1'], 'installed')); await install(f, A, image); run(f); const receiptOf = readReceipt(f.b.subarray(RECEIPT, RECEIPT + S)); assert.equal(receiptOf.mac, MAC); assert.equal(copyName(receiptOf), `picpak-original-020000000001-${receiptOf.sha256.slice(0, 16)}.bin`);
  await refused(f, () => update(f, B, other), 'copy', /not the copy that was saved/); await refused(f, () => back(f, other), 'copy'); await update(f, B, image); run(f); await refused(f, () => back(f, other), 'copy'); const lost = new SimFlash(f.b); LOST['nothing that works is left'](lost); await refused(lost, () => rescue(lost, other), 'copy'); await rescue(lost, image); assert.ok(lost.b.equals(image));
  // without the receipt nothing says that this copy belongs here, although its original program is the same as the one on the frame
  const n = await ours(image); n.b.fill(0xFF, RECEIPT, RECEIPT + S); for (const img of [image, other]) await refused(n, () => back(n, img), 'vouch', /this copy does not say itself/); await refused(n, () => update(n, B, other), 'note'); await back(n, image, { vouched: true }); assert.ok(n.b.equals(image));
  await back(f, image); assert.ok(f.b.equals(image)); const b = new SimFlash(empty); await install(b, A, empty); stays(b, [OURS + '1.5.1'], 'settings never used at all'); await back(b, empty); assert.ok(b.b.equals(empty));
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
/** What a job brings along, and how it is called on an Installer that is there already. */
const brings = what => (/photo page|from 1/.test(what) ? C : what.startsWith('an update') ? B : A), does = (what, x, progress = quiet) => told(() => (what.startsWith('a first') ? x.install(PRISTINE, progress) : what.startsWith('an update') ? x.update(progress, PRISTINE)
  : what === 'the rescue' ? x.rescue(PRISTINE, progress, { dead: true }) : what.startsWith('Shoebox once more') ? x.repair(progress, { dead: true, image: what.endsWith('saved') ? SICK : undefined }) : what.startsWith('taking') ? x.clearReceipt() : what.startsWith('saving') ? x.backup(progress) : x.restore(PRISTINE, progress)));
/** One spot of the memory reads wrong for a while, but both ways the same: in what the chip sends, and in the sum that it calculates. (If only one of them is wrong the reading is repeated: approach.test.mjs) */
function moody(x, flash, d, reads) {
  const from = d(reads.length), [o, n] = reads[from], at = o + d(Math.min(n, d(3) ? 200 : n)), size = [1, 4, S][d(3)], kind = d(4), bit = 1 << d(8), many = [1, 2, 6, Infinity][d(4)], { sum, read } = x; let k = 0, hits = 0;
  const wrong = (a, len) => { if (k++ < from || a + len <= at || a >= at + size || hits >= many) return null; hits++; const b = Buffer.from(flash.b.subarray(a, a + len)); for (let i = Math.max(a, at); i < Math.min(a + len, at + size); i++) b[i - a] = kind === 0 ? 0xFF : kind === 1 ? 0 : kind === 2 && i < at + 4 ? d(6) * !(i - at) : b[i - a] ^ bit; return b; };
  x.sum = async (a, len) => { const b = wrong(a, len); return b ? createHash('md5').update(b).digest('hex') : sum(a, len); }; x.read = async (a, len) => { const b = wrong(a, len); return b ? new Uint8Array(b) : read(a, len); };
  return () => `0x${at.toString(16)}+${size} ${['blank', 'zeros', 'a small number', 'one bit'][kind]}, ${hits} times from question ${from} on`;
}
/** One single wrong answer: a chip that does not answer for a moment reads as blank, without any error (docs/DEVELOPER.md), or one bit is wrong. It is the same in its sum and in what it sends. `many`: so many in a row from question k on.
 *  -> asked: how many questions there were; hit: where an answer was wrong */
function slip(x, flash, k, kind, many = 1) {
  const { sum, read } = x, seen = { asked: 0, hit: '' }, wrong = (o, n) => {
    const i = seen.asked++; if (i < k || i >= k + many) return null; const was = flash.b.subarray(o, o + n), b = Buffer.from(was); if (kind === 'blank') b.fill(0xFF); else b[n >> 1] ^= 4; if (b.equals(was)) return null; seen.hit ||= `${kind}, question ${k}: 0x${o.toString(16)}+0x${n.toString(16)}`; return b; };
  x.sum = async (o, n) => { const b = wrong(o, n); return b ? createHash('md5').update(b).digest('hex') : sum(o, n); }; x.read = async (o, n) => { const b = wrong(o, n); return b ? new Uint8Array(b) : read(o, n); }; return seen;
}
const ODD = ['blank', 'bit'];
test('wrong answers of the memory while the copy is made: they never get into the copy. One that reads as blank is noticed and read again, and otherwise the next try has a right copy', async t => {
  const image = constant(stockImage()), flash = new SimFlash(image), seen = { 'at once': 0, 'with the next try': 0 };
  for (const many of LONG ? [1, 2, 3, 4, 7] : [1, 3]) for (const kind of ODD) for (let k = 0, all = 1; k < all; k++) {
    const x = await on(flash), odd = slip(x, flash, k, kind, many); let copy = null, tries = 0; while (!copy && tries++ < 3) try { copy = Buffer.from(await x.backup(quiet)); } catch (e) { assert.ok(e instanceof Stop && e.code === 'cable' && !e.changed, e.stack); }
    const say = `${many} in a row, ${odd.hit}: `; assert.ok(copy, say + 'three tries, and no copy'); assert.ok(copy.equals(image), say + 'the copy is not what is on the frame'); assert.ok(tries < (many === 1 && kind === 'blank' ? 2 : 3), say + tries + ' tries'); if (odd.hit) seen[tries === 1 ? 'at once' : 'with the next try']++; if (tries === 1) all = Math.max(all, odd.asked);
  }
  t.diagnostic(JSON.stringify(seen)); assert.ok(seen['with the next try'] > 5);
});
test('one MiB reads as blank as long as the copy is made: the comparison before the installation finds it, and nothing is written', async () => {
  const image = constant(stockImage()), AT = SLOTS[0] & -0x100000, flash = new SimFlash(image), x = await on(flash), { sum, read } = x, gone = (o, n) => o < AT + 0x100000 && o + n > AT; x.sum = async (o, n) => (gone(o, n) ? createHash('md5').update(Buffer.alloc(n, 0xFF)).digest('hex') : sum(o, n)); x.read = async (o, n) => (gone(o, n) ? new Uint8Array(n).fill(0xFF) : read(o, n));
  const copy = Buffer.from(await x.backup(quiet)); assert.ok(!copy.equals(image)); Object.assign(x, { sum, read }); assert.equal((await refused(flash, () => told(() => x.install(copy, quiet)), 'copy')).kind, 'damaged');       // its loader is not there: such a copy is none
  const y = await on(flash), late = { sum: y.sum, read: y.read }, FAR = 0xF00000; y.sum = async (o, n) => (o === FAR ? createHash('md5').update(Buffer.alloc(n, 0xFF)).digest('hex') : late.sum(o, n)); const other = Buffer.from(await y.backup(quiet)); assert.ok(!other.equals(image)); Object.assign(y, late);
  const e = await refused(flash, () => told(() => y.install(other, quiet)), 'copy', /not as it was when this copy was made/); assert.deepEqual([e.kind, e.first], ['changed', 'backup']);
});
/** For a while the chip does not answer at all: whatever is asked reads as blank, and whatever it is told to erase or to write is lost, all without any error. Every question and every sector counts as one moment. -> how many there were */
function gap(x, flash, from, many) {
  const { sum, read } = x, seen = { moments: 0, lost: 0 }, off = () => { const n = seen.moments++; return n >= from && n < from + many; }, none = n => new Uint8Array(n).fill(0xFF);
  x.sum = async (o, n) => (off() ? createHash('md5').update(none(n)).digest('hex') : sum(o, n)); x.read = async (o, n, p) => (off() ? none(n) : read(o, n, p));
  x.loader.writeFlash = async ({ fileArray: [{ data, address }] }) => { flash.steps.push(['write', address]); for (const erase of [true, false]) for (let i = 0; i < data.length; i += S) { if (off()) { seen.lost++; continue; } for (let k = i; k < Math.min(data.length, i + S); k++) flash.b[address + k] = erase ? 0xFF : flash.b[address + k] & data[k]; } }; return seen;
}
for (const what of ['going back after an installation', 'taking a damaged note away', 'Shoebox once more']) test(`the chip does not answer for a while at the end of ${what}, or before: what was to be erased is still there, and reads as blank. It is never said to be done`, async t => {
  const [prepare, job, , complete] = WAYS[what], before = await prepare(), seen = { done: 0, stopped: 0 }, begin = async (from, many) => { const f = new SimFlash(before.b), x = await on(f, brings(what), { running: says(before) }); return { f, x, odd: gap(x, f, from, many) }; };
  if (what === 'Shoebox once more') { writeList(before.b, 17); before.b.fill(0xFF, LIST, LIST + 5 * S); } const all = await begin(Infinity, 0); await does(what, all.x); const from = what === 'Shoebox once more' ? 0 : Math.max(0, all.odd.moments - 16);
  // Before that, too, and for longer: what the pictures of the original did not get in that time is not worn out
  const when = [2, 3, 4, 5, 6, 8, 11, 16, 24, 40].flatMap(many => { const l = []; for (let k = from; k < Math.min(all.odd.moments, from + 100); k++) l.push([many, k]); return l; }).concat([9, 150, 700].flatMap(many => { const l = []; for (let k = 0; k < from; k += 97) l.push([many, k]); return l; }));
  for (const [many, k] of when) {
    const { f, x, odd } = await begin(k, many); let e = null; try { await does(what, x); } catch (x) { e = x; } if (!odd.lost) continue; seen[e ? 'stopped' : 'done']++; if (e) { assert.ok(e instanceof Stop && e.code !== 'internal', e.stack); continue; }
    run(f); try { complete(f); } catch (e) { assert.fail(`${many} moments from ${k} of ${all.odd.moments} on: it says that it is done. ${e.message}`); }
  }
  t.diagnostic(JSON.stringify(seen)); assert.ok(seen.stopped > 10);
});
const FALSE = +process.env.FALSE || (LONG ? 1000 : 100);
for (const [what, [prepare, job, names, complete]] of Object.entries(WAYS)) test(`false readings for a while, during ${what}: a program that works can always start, and a second try completes`, async t => {
  const before = await prepare(), evidence = says(before), P = brings(what), reads = [], seen = { done: 0, stopped: 0 }, go = x => does(what, x);
  { const f = new SimFlash(before.b), x = await on(f, P, { running: evidence }), { sum, read } = x; x.sum = (o, n) => { reads.push([o, n]); return sum(o, n); }; x.read = (o, n) => { reads.push([o, n]); return read(o, n); }; await go(x); }
  for (let seed = 0; seed < FALSE; seed++) {
    const f = new SimFlash(before.b), x = await on(f, P, { running: evidence }), said = moody(x, f, dice(seed), reads); let end = 'done';
    try { await everyCut(f, () => go(x), (list, when) => only(f, names, OURS + P.manifest.version)(list, `seed ${seed}, ${said()}, ${when}`)); } catch (e) { if (e instanceof assert.AssertionError) throw e; end = 'stopped'; assert.ok(e instanceof Stop && e.code !== 'internal' && e.changed === f.steps.length > 0, `seed ${seed}, ${said()}: ${e.stack}`); } seen[end]++;
    stays(f, names, `seed ${seed}, ${said()}`); if (end === 'done' && what.startsWith('going back')) complete(f); await job(f).catch(e => { throw new Error(`seed ${seed}, ${said()}, ${end}, and then the second try: ${e.message}`); }); run(f); complete(f);
  }
  t.diagnostic(JSON.stringify(seen)); assert.ok(seen.stopped);
});

// ---------- which program would really run? ----------
/** Do the job once and look at everything that a power cut could leave at each of its steps: check(programs that would start, one after the other, when). */
async function everyCut(flash, job, check) {
  let last = [], n = 0; const known = flash.known = new Map();       // the programs in the areas that are not being written need not be checked again
  flash.watch = (what, o, remains) => {
    const mine = SLOTS.find(x => o >= x && o < x + SLOT_SIZE), k = (o - mine) / S, goes_on = what === last[0] && o === last[1] + S; last = [what, o]; known.delete(mine ?? 0); if (goes_on && !(k < 2 || k === 8 || (k > 9 && k < 17) || k % 128 === 0)) return;
    const was = Buffer.from(flash.b.subarray(o, o + S)); remains().forEach((r, i) => { r.copy(flash.b, o); n++; known.delete(mine ?? 0); check(outcome(flash), `power lost: ${what} at 0x${o.toString(16)}, remains ${i}`); }); was.copy(flash.b, o); known.delete(mine ?? 0);
  };
  try { await job(flash); } finally { flash.watch = flash.known = null; } return n;
}
/** Only these programs may run, and one that does not work must never even be tried, except while its record says NEW: the new one, and what was there like this before (tries). */
const only = (flash, names, fresh = '', tries = []) => (list, when) => {
  const end = list.at(-1); assert.ok(end?.works && names.includes(name(end)), `${when}: ${name(end)} ${end && !end.works ? 'starts and crashes for ever' : 'runs'}, not ${names.join(' or ')}`);
  for (const p of list) assert.ok(p.works || (p.gave && names.includes(name(p))) || ([fresh, ...tries].includes(name(p)) && RECORDS.some((_, i) => { const r = look(flash.b, i); return r.sum && r.state === 0 && r.slot === p.slot; })), `${when}: ${name(p)} starts, which never proved itself`);
};
/** The same for a job that may also be refused, or that begins where nothing that works starts. Then a cut may leave what was there before, untouched. In a rescue it is enough that a program that works is not lost before the original can start,
 *  unless one runs and everything about it is in order: then it is an ordinary way back. -> the refusal */
async function judge(flash, job, names, { say = '', fresh = OURS + BAD.manifest.version, dead = false } = {}) {
  const was = outcome(flash), sick = !was.at(-1)?.works || (dead && !vouched(flash)), one = sick && healthy(flash), right = only(flash, names, fresh, was.map(name)); let no, parts;
  Object.assign(flash, { steps: [], moments: 0, alarm: 1, ring: () => { parts = [...RECORDS, ...SLOTS].map((o, i) => [o, Buffer.from(flash.b.subarray(o, o + (i < 2 ? S : SLOT_SIZE)))]); } });      // before the first step
  const check = (list, when) => { try { right(list, when); } catch (e) { if (!sick || !(dead ? !one || healthy(flash) : parts.every(([o, b]) => b.equals(flash.b.subarray(o, o + b.length))))) throw new assert.AssertionError({ message: say + e.message }); } };
  try { flash.moments = await everyCut(flash, job, check); } catch (e) { if (e instanceof assert.AssertionError) throw e; no = e; } flash.alarm = 0;
  if (no) assert.equal(flash.steps.length, 0, `${say}refused after ${flash.steps.length} steps: ${no.message}`); return no;
}
const KINDS = { blank: null, damaged: 2, NEW: 0, PENDING: 1, VALID: 2, INVALID: 3, ABORTED: 4, 5: 5, 'all ones': 0xFFFFFFFF }, NUMBERS = [[7, 8], [8, 7], [7, 9], [8, 8], [0xFFFFFFFD, 0xFFFFFFFE], [0xFFFFFFFE, 0xFFFFFFFD], [1, 2], [2, 1], [2, 3], [0, 1]];
/** Every second record for this first one, with the numbers in both orders, naming the same half, equal, at their very end, and as low as the loader's own. So every state of either record is there with every state of the other. */
function pairs(first, numbers) {
  const make = (kind, n) => (kind === 'blank' ? Buffer.alloc(32, 0xFF) : kind === 'damaged' ? flip(record(n, 2), 29) : record(n, KINDS[kind])), all = new Map();
  for (const second of Object.keys(KINDS)) for (const [m, n] of numbers) { const a = make(first, m), b = make(second, n); all.set(a.toString('hex') + b.toString('hex'), { a, b, what: `${first} ${m}, ${second} ${n}` }); }
  return [...all.values()];
}
/** Has the program that runs said so itself, will the loader start it again at once, and is it "confirmed" too in the record by which it does that, the only one for this half, with a number that leaves room for others? */
const vouched = flash => { const s = says(flash), mine = [0, 1].map(i => look(flash.b, i)).filter(r => r.sum && r.seq !== 0xFFFFFFFF && r.slot === s?.slot); return !!s?.confirmed && outcome(flash)[0].slot === s.slot && mine.length === 1 && mine[0].state === 2 && mine[0].seq < 0xFFFFFFE0; };
/** An Installer for a frame whose photos nobody touches: their sums need not even be compared again and again. */
const photos = new Map(), quick = async (flash, p, how) => { const f = await on(flash, p, how), { sum } = f; f.sum = async (o, n) => { if (o < 4 << 20) return sum(o, n); const k = o + ' ' + n; if (!photos.has(k)) photos.set(k, sum(o, n)); return photos.get(k); }; return f; };
/** What a half can hold: a program that works or one that does not, both look the same; the original of the copy, which works. And what is left of it. */
const stock = i => ok => program('PicPak', ok ? 'works' : DEAD + i, 24000, 50 + i), our = i => ok => program(OURS, '1.5.' + i + (ok ? '' : ' ' + DEAD), 16000, 40 + i), orig = () => PRISTINE.subarray(SLOTS[0], SLOTS[0] + 30000);
const LEFT = { whole: p => p, 'without its beginning': p => Buffer.concat([Buffer.alloc(S, 0xFF), p.subarray(S)]), 'without its end': p => p.subarray(0, 2 * S) }, PIECES = Object.keys(LEFT).flatMap(a => Object.keys(LEFT).map(b => [a, b]));
/** The jobs. Which of the programs in `halves` work does not depend on what the records say: that is the point. can: does this job have to be possible? (left: what is there of each program) */
const JOBS = {
  'first installation': { halves: [stock(0), stock(1)], bare: true, run: f => { const copy = Buffer.from(f.b); return x => x.install(copy, quiet); }, may: () => ['PicPakworks'], sane: f => outcome(f)[0]?.works,
    can: f => ![0, 1].some(i => { const o = look(f.b, i); return o.sum && o.seq !== 0xFFFFFFFF && o.state < 2; }) },      // it works, so it can be copied, unless one of the two is on trial. What else its records say does not matter
  'first installation, begun before': { halves: [orig, our(1)], run: () => x => x.install(PRISTINE, quiet), may: works => [ORIGINAL, ...works === 1 ? [OURS + '1.5.1'] : []], can: (f, left) => left[0] === 'whole' && !says(f) },
  'update on the photo page': { halves: [our(0), our(1)], Class: Flasher, run: () => x => x.update(quiet), may: works => [OURS + '1.5.' + works], can: (f, left) => vouched(f) && left[1 - says(f).slot] !== 'without its beginning' },
  'update with the copy': { halves: [our(0), our(1)], run: () => x => x.update(quiet, PRISTINE), may: works => [OURS + '1.5.' + works], can: vouched },
  'going back after an update': { halves: [our(0), our(1)], back: true, run: () => x => x.restore(PRISTINE, quiet), may: works => [OURS + '1.5.' + works, ORIGINAL], can: vouched },
  'going back after an installation': { halves: [orig, our(1)], back: true, run: () => x => x.restore(PRISTINE, quiet), may: works => [OURS + '1.5.' + works, ORIGINAL], can: (f, left) => left[0] === 'whole' || vouched(f) },
  'going back, begun before': { halves: [our(0), orig], back: true, run: () => x => x.restore(PRISTINE, quiet), may: works => [OURS + '1.5.' + works, ORIGINAL], can: (f, left) => left[1] === 'whole' || vouched(f) },
  'the rescue': { halves: [our(0), our(1)], back: true, dead: true, run: () => x => x.rescue(PRISTINE, quiet, { dead: true }), may: works => [OURS + '1.5.' + works, ORIGINAL], can: () => true },
};
for (const [what, job] of Object.entries(JOBS)) for (const torn of [false, true]) for (const first of Object.keys(KINDS)) test(`Q3 S1 ${what}, ${torn ? 'programs cut off, ' : ''}first record ${first} and any second one`, async t => {
  const flash = new SimFlash(PRISTINE), numbers = torn ? NUMBERS.filter((_, i) => i < 4 || i === 7) : NUMBERS, all = pairs(first, numbers), turn = some(torn ? 9 : 2); let done = 0, no = 0, moments = 0;
  const base = () => { if (job.bare) return; receipt(MAC, PRISTINE).copy(flash.b, RECEIPT); writeList(flash.b, 5); for (let k = 0; k < 3; k++) place(k, entry(6, 2), entry(7, 2, MINE)).copy(flash.b, CFG + k * S); };
  for (const left of PIECES) {
    const two = left.every(l => l === 'whole'); if (two === torn) continue;
    for (const works of [-1, 0, 1]) {
      const image = (base(), [0, 1].forEach(i => { whole(flash, i, LEFT[left[i]](job.halves[i](i === works))); if (job.halves[i] !== orig && !job.bare && left[i] === 'whole') writeNote(flash.b, i, { records: 3, gen: 5 }); }), Buffer.from(flash.b.subarray(0, LOW + LIST_SIZE))), again = () => { image.copy(flash.b); if (!job.bare) PRISTINE.copy(flash.b, LOW + LIST_SIZE, LOW + LIST_SIZE, 4 << 20); };
      for (const x of all) {
        if (!turn()) continue; const put = () => { [x.a, x.b].forEach((r, i) => rec(flash, i, r)); if (job.dead) run(flash); }; put(); if (job.sane && !job.sane(flash)) continue;      // a rescue comes after somebody has started the frame and seen what it does
        // What the frame has said now; and what a program that works has said once, although by now the loader starts another one
        const said = says(flash), before = !said && works >= 0 && left[works] === 'whole' && job.halves[works] !== orig && !job.bare && { mac: MAC, slot: works, build: buildOf(flash.b, works), version: '1.5.' + works, release: 1005, confirmed: true, safe: false, records: 5, photos: 0, erasing: 0, settings: MINE, settings_gen: 7, store: 'ok', lost: false, until: Infinity };
        for (const running of [said, ...before ? [before] : []]) {
          put(); const say = `${two ? '' : left.join(' and ') + ', '}${x.what}, ${works < 0 ? 'none' : 'the one in half ' + works} works${running === before ? ', which has said so before' : ''}: `, can = job.can(flash, left), run = job.run(flash);
          const e = await judge(flash, () => told(async () => run(await quick(flash, BAD, { Class: job.Class, running }))), job.may(works), { say, dead: job.dead }); moments += flash.moments;
          if (e) { assert.ok(!can || running === before, `${say}refused: ${e.message}`); assert.ok(e instanceof Stop && e.code !== 'internal', say + e.stack); no++; continue; }
          assert.ok(can || (before && running === before), `${say}accepted, ${flash.steps.length} steps`); done++; if (job.back) assert.ok(flash.b.equals(PRISTINE), say + 'not byte for byte the copy'); else only(flash, job.may(works), OURS + BAD.manifest.version)(outcome(flash), say + 'afterwards'); again();
        }
      }
      flash.b.set(PRISTINE);
    }
  }
  t.diagnostic(`${done} pairs done, ${no} refused without a single write, ${moments} moments`); if (!torn) assert.ok(done + no > 20);
});

// ---------- situation(): where the frame stands, and the way on ----------
const keptCopy = b => { const image = constant(Buffer.from(b)); return { image, get sha() { return this.sum ??= createHash('sha256').update(image).digest('hex'); } }; }, KEPT = { image: PRISTINE, sha: createHash('sha256').update(PRISTINE).digest('hex') };
const LATEST = pkg('1.5.50', 60, 12000), WANT = { newest: ['update', 'backup', 'install'], original: ['restore'] };
/** Somebody chooses the settings of the version that runs, on the photo page. */
const saves = (f, values = {}) => save(f.b, outcome(f).at(-1).version, { settings: { ...USUAL, ...says(f).settings, ...values } });
/** The power will fail somewhere in the next job, now and then. */
const badLuck = (f, d) => { f.watch = (kind, o, remains) => { if (d(TELLS.includes(o) ? 5 : 300)) return; f.left = 0; f.torn = d(remains().length); }; };
/** Somebody who has kept every copy, and only does what situation() offers: always the first thing, or whatever leads to `goal`, until the frame works as it should. Between two steps the frame starts. When an update is refused because of
 *  the settings or the list of photos, somebody does what the photo page offers then: chooses the settings, or clicks "Delete all" and begins with an empty list. luck: the power fails in the first job. -> what they have seen.
 *  When it is still 'unclear' after a start, the frame works and nothing has to be done; whoever wants something else takes the way that comes last.
 *  Only one end is not the goal: the original has replaced itself twice since an installation was begun, so it is not in any copy, and it cannot say that it works. Then it stays. */
async function follow(f, copies, goal, { p = LATEST, luck = null, open = quick } = {}) {
  const did = []; let tried = false;
  for (let i = 0; i < 12; i++) {
    run(f); const x = await open(f, p), s = await x.situation({ tried }), up = outcome(f).at(-1); did.push(s.state); tried = false; if (up?.project === OURS && up.works && vouched(f)) assert.ok(s.running, 'it has said that it works: ' + s.state);
    if (goal === 'newest' ? x.running?.build === buildIn(p) : goal === 'original' ? s.state === 'original' : up?.works && (s.state === 'original' || (s.state === 'shoebox' && s.actions[0] === 'start'))) return did;
    const still = s.state === 'unclear' && did.filter(d => d === 'unclear').length > 1; if (still && !goal && up?.works) return did;
    const act = WANT[goal]?.find(a => s.actions.includes(a)) ?? (still ? s.actions.at(-1) : s.actions[0]), copy = copies.find(c => c.sha === s.receipt?.sha256) ?? copies.at(-1); did.push(act); assert.ok(act, 'a dead end: ' + did.join(', ')); f.steps = []; if (luck && i === 0) badLuck(f, luck);
    try {
      if (act === 'start') { tried = true; if (s.refused?.code === 'settings') saves(f); if (s.refused?.code === 'store' && s.running.lost) writeList(f.b, 1); } else if (act === 'backup') { const c = keptCopy(await x.backup(quiet)); await x.belongs(c.image); copies.push(c); await x.install(c.image, quiet); } else if (act === 'install') await x.install(copy.image, quiet); else if (act === 'update') await x.update(quiet, copy.image);
      else if (act === 'restore') await x.restore(copy.image, quiet); else if (act === 'rescue') await x.rescue(copy.image, quiet, { dead: true }); else if (act === 'clearReceipt') await x.clearReceipt(); else assert.fail('unknown: ' + act);
    } catch (e) { const c = real(e); if (c.code === 'copy' && c.first === 'restore' && goal !== 'original') { goal = 'original'; continue; } if (c.code === 'not-now' && /it has updated itself since/.test(c.message)) { did.push('updated since'); return did; } if (!(c instanceof Cut)) throw new assert.AssertionError({ message: `${did.join(', ')}: ${c.message}` }); did.push('cut'); } finally { f.watch = null; f.left = Infinity; f.torn = 0; }
  }
  assert.fail('no end in sight: ' + did.join(', '));
}
WAYS['the rescue'] = [async () => { const f = await ours(PRISTINE, { updated: true }); LOST['the start record names a version that never worked'](f); return f; }, f => rescue(f, PRISTINE), null, asWas];
WAYS['Shoebox once more'] = [async () => { const f = await ours(PRISTINE); whole(f, 1, BAD.files.app); return f; }, async f => { if (name(outcome(f).at(-1)) !== OURS + '1.5.1') await told(async () => (await on(f)).repair(quiet, { dead: true })); }, null, f => now('1.5.1', f)];
let SICK; WAYS['Shoebox once more, after all that is there was saved'] = [async () => { const f = await WAYS['Shoebox once more'][0](); SICK = constant(Buffer.from(f.b)); return f; }, ...WAYS['Shoebox once more'].slice(1)];
WAYS['taking a damaged note away'] = [async () => { const f = new SimFlash(PRISTINE); receipt(MAC, PRISTINE).copy(f.b, RECEIPT, 0, 50); return f; }, async f => (await on(f)).clearReceipt().catch(e => { throw real(e); }), null, asWas];
for (const [what, [prepare, job, names, complete]] of Object.entries(WAYS)) test(`one wrong answer of the memory, at any question of ${what}: when it says that it is done, it is done, and otherwise the next try does it`, async t => {
  // Of a new version nobody but the frame can say that it stays: if a wrong bit got into its note it gives itself up, and the one before runs on
  const before = await prepare(), evidence = says(before), seen = { done: 0, stopped: 0 }, tries = /^a first|^an update/.test(what), begin = async (k, kind) => { const f = new SimFlash(before.b), x = await on(f, brings(what), { running: evidence }); return { f, x, odd: slip(x, f, k, kind) }; }, right = await begin(-1); await does(what, right.x);
  for (const kind of ODD) for (let k = 0; k < right.odd.asked; k++) {
    const { f, x, odd } = await begin(k, kind); let e = null; try { await does(what, x); } catch (x) { e = x; } if (!odd.hit) continue;
    if (e) assert.ok(e instanceof Stop && e.code !== 'internal' && e.changed === f.steps.length > 0, `${odd.hit}: ${e.stack}`); seen[e ? 'stopped' : 'done']++;
    if (names) stays(f, names, odd.hit); else run(f); let good = true; try { complete(f); } catch (x) { good = false; assert.ok(e || tries, `${odd.hit}: it says that it is done. ${x.message}`); }
    if (!good) { await job(f).catch(e => { throw new Error(`${odd.hit}, and then the second try: ${e.message}`); }); run(f); complete(f); }
  }
  t.diagnostic(`${right.odd.asked} questions: ${JSON.stringify(seen)}`); assert.ok(seen.done > 5);
});
test('the progress of every job never goes back, and only the end is 100 %', async t => {
  for (const [what, [prepare]] of Object.entries({ 'saving the original software': [() => new SimFlash(PRISTINE)], ...WAYS })) {
    if (what.startsWith('taking')) continue; const f = await prepare(), x = await on(f, brings(what)), seen = []; await does(what, x, (p, how) => { const [last] = seen.at(-1) ?? [0]; assert.ok(p >= last && p <= 1 && last < 1 + (p === 1), `${what}: from ${last} to ${p} (${how})`); seen.push([p, how]); });
    assert.ok(seen.length > 3 && seen.at(-1)[0] === 1 && seen.at(-1)[1] === 'check', what); if (/^saving|^going|^the rescue/.test(what)) assert.ok(seen.filter(s => s[1] === 'check').length > 15, what + ': the last comparison takes a while, and it can be seen'); t.diagnostic(`${what}: ${[...new Set(seen.map(s => s[1]))]}`);
  }
});
test('installing takes minutes on a frame: the bar never stands still for long, and it goes on as the time does', async t => {
  // As it was measured: a sum of 1 MiB takes 3.8 s, reading 20 kB/s, erasing and writing 60 kB/s. The original program has 1.4 MB
  const image = constant(stockImage({ size: 1400000 })), broken = await (async () => { const f = await ours(image); whole(f, 1, BAD.files.app); return f; })(), sick = Buffer.from(broken.b);
  for (const [what, f, go] of [['install', new SimFlash(image), (x, p) => x.install(image, p)], ['repair', broken, (x, p) => x.repair(p, { dead: true })], ['repair, with what was saved of it', new SimFlash(sick), (x, p) => x.repair(p, { dead: true, image: sick })]]) {
    const x = await on(f, B, { running: null }), { sum, read } = x, { writeFlash } = x.loader, seen = [[0, 0]]; let now = 0; x.anew = async () => { now += 3; }; x.sum = async (o, n) => { now += n / 275e3; return sum(o, n); };
    x.read = async (o, n, p) => { for (let k = 0; k < n; k += S) { now += Math.min(S, n - k) / 20e3; p?.(Math.min(1, (k + S) / n)); } return read(o, n); }; x.loader.writeFlash = async o => { now += o.fileArray[0].data.length / 60e3; return writeFlash(o); };
    await told(() => go(x, p => { if (p > seen.at(-1)[1]) seen.push([now, p]); else assert.equal(p, seen.at(-1)[1], `${what}: it goes back`); })); const still = Math.max(...seen.map(([at], i) => at - (seen[i - 1]?.[0] ?? 0))), off = Math.max(...seen.map(([at, p]) => Math.abs(p - at / now)));
    t.diagnostic(`${what}: ${now.toFixed(0)} s, never longer than ${still.toFixed(1)} s without a step, at most ${(100 * off).toFixed(0)} % beside the time`); assert.ok(now > 60 && still < 20 && off < 0.2, `${what}: it stands still for ${still.toFixed(0)} s, and is ${(100 * off).toFixed(0)} % beside the time`);
  }
});
for (const [what, [prepare, job]] of Object.entries(WAYS)) test(`S1 the power fails at any moment of ${what}, and once more later: what situation() recommends leads to a frame that works, to our newest version, and back to the original`, async t => {
  const before = await prepare(), seen = {}, turn = some(3); let k = 0;
  const n = await everyCutOf(before, job, async (f, when) => { for (const goal of [undefined, 'newest', 'original']) { if (!LONG && k++ % 3) continue; const x = new SimFlash(f.b); try {
    const did = await follow(x, [KEPT], goal, { luck: turn() ? dice(k) : null }); seen[did[0]] = (seen[did[0]] || 0) + 1; if (goal === 'original') asWas(x); } catch (e) { throw new assert.AssertionError({ message: `${when}, then ${goal || 'what is recommended'}: ${e.message}` }); } } });
  t.diagnostic(`${n} moments: ${JSON.stringify(seen)}`);
});
/** Every action that situation() names has to be possible at once, not only the first one. */
async function allWork(f, s, open = quick) {
  for (const act of s.actions.filter(a => a !== 'start')) { const x = new SimFlash(f.b), i = await open(x, LATEST); await i[act](...{ backup: [quiet], install: [PRISTINE, quiet], update: [quiet, PRISTINE], restore: [PRISTINE, quiet], rescue: [PRISTINE, quiet, { dead: true, vouched: !s.receipt }], repair: [quiet, { dead: true }], clearReceipt: [] }[act]).catch(e => { throw new Error(`${s.state} offers ${act}: ${e.message}`); }); if (!['backup', 'clearReceipt'].includes(act)) assert.ok(outcome(x).at(-1).works); }
}
test('the memory does not answer for a while when it is looked at: nothing that takes anything away is recommended because of that, and never after a frame has said that it works', async t => {
  const image = PRISTINE, up = async (how, v) => { const f = v ? older(image, v, how) : await ours(image, how); program('', '', 30000, 9).copy(f.b, 0x400000); return f; }, half1 = async share => { const f = await ours(image), all = new SimFlash(f.b); await back(all, image); f.left = Math.floor(all.steps.length * share); await assert.rejects(back(f, image), Cut); f.left = Infinity; run(f); return f; };
  const frames = { 'installed': await up(), 'updated': await up({ updated: true }), 'from 1.3': await up({ both: true }, '1.3.0'), 'untouched': new SimFlash(image), 'begun': await (async () => { const f = new SimFlash(image); f.left = 30; await assert.rejects(install(f, A, image), Cut); f.left = Infinity; return f; })(), 'going back was begun, and Shoebox still runs': await half1(0.2), 'going back was begun, and the original runs': await half1(0.97),
    'a version that did not work': await (async () => { const f = new SimFlash(image); await install(f, BAD, image); run(f); return f; })(), 'silent': await (async () => { const f = await ours(image, { updated: true }); LOST['nothing that works is left'](f); return f; })(), 'dead': await (async () => { const f = await ours(image); half(f, 0).fill(0xFF); half(f, 1).fill(0xFF, 0, S); return f; })() }, seen = {};
  for (const [what, f] of Object.entries(frames)) for (const tried of [false, true]) {
    const evidence = says(f) ?? null, begin = async (k, many) => { const x = await on(f, LATEST, { running: evidence }); return { x, odd: slip(x, f, k, 'blank', many) }; }, right = await begin(-1, 0), facts = await right.x.situation({ tried }), { state, actions } = facts, works = state === 'shoebox'; assert.equal(works, !!evidence && !evidence.lost, what); assert.equal(state === 'going-back', what.startsWith('going back'), what);
    for (const many of [1, 2, 3, 5, 8, 13, 21]) for (let k = 0; k < right.odd.asked; k++) {
      const { x, odd } = await begin(k, many), s = await x.situation({ tried }), say = `${what}${tried ? ', seen to do nothing' : ''}, ${many} in a row, ${odd.hit}: ${s.state} instead of ${state}, `; if (!odd.hit) continue; seen[s.state === state ? 'right' : s.state] = (seen[s.state === state ? 'right' : s.state] || 0) + 1;
      if (many < 3 || s.state === 'shoebox') assert.ok(s.loader.known, say + 'and nobody knows its start program');
      if (works) { assert.ok(['shoebox', 'unclear'].includes(s.state) && ['start', 'update'].includes(s.actions[0]) && s.running, say + s.actions); if (many < 3 && s.state === state) assert.deepEqual([s.actions, s.other, s.refused, s.photoPage], [actions, facts.other, null, facts.photoPage], say); } else if (s.state === state) assert.deepEqual(s.actions, actions, say); else { assert.equal(s.state, 'unclear', say); assert.equal(s.actions[0], 'start', say); assert.ok(!s.fixable); }
    }
  }
  t.diagnostic(JSON.stringify(seen)); assert.ok(seen.unclear > 50);
});
// ---------- a copy from before the last installation ----------
/** Copies of the same frame, older than PRISTINE, which the note names. The original has changed its settings and pictures since; or it was another version, and ran from this half. */
const ELDER = { 'the same original, other settings and pictures': () => { const b = Buffer.from(PRISTINE); b[0x9000 + 0x3000] = 1; program('', '', 9000, 55).copy(b, 0x500000); return b; }, ...Object.fromEntries([0, 1].map(k => [`an older original, in half ${k}`, () => { const b = stockImage({ active: k, other: false }); b.fill(0xFF, SLOTS[k], SLOTS[k] + SLOT_SIZE); program('PicPak', 'V9.8.0', 27000, 41).copy(b, SLOTS[k]); return b; }])) };
const BASES = { 'after one installation': [back, () => ours(PRISTINE)], 'after an update': [back, () => ours(PRISTINE, { updated: true })], 'nothing starts any more': [rescue, async () => { const f = await ours(PRISTINE, { updated: true }); LOST['nothing that works is left'](f); return f; }], 'both halves are damaged': [rescue, async () => { const f = await ours(PRISTINE, { updated: true }); LOST['no program is complete'](f); return f; }] };
test('B1 the note names the copy that was saved last. An older one of this very frame will do for going back and for the rescue, if a person agrees, and for nothing else', async () => {
  const named = copyName({ mac: MAC, sha256: createHash('sha256').update(PRISTINE).digest('hex') }), nameless = stockImage({ mac: null });
  for (const make of Object.values(ELDER)) for (const [what, [job, lay]] of Object.entries(BASES)) {
    const old = constant(make()), sum = createHash('sha256').update(old).digest('hex'), f = await lay(), ask = how => (async () => (await on(f)).belongs(old, how));
    for (const no of [() => job(f, old), ask({ back: true })]) assert.equal((await refused(f, no, 'vouch', new RegExp(`complete copy of this very frame, but not the one that was saved last.* names ${named}\\. Choose that one if you have it.*will do for going back`))).named, named, what);
    // an update makes the copy the only original there is, and an installation begins from what is on the frame: there it stays with the one that the note names
    for (const no of [ask(), ask({ vouched: true }), async () => (await on(f, A, { running: null })).matches(old), ...what === 'after one installation' ? [() => update(f, C, old)] : []]) assert.equal((await refused(f, no, 'copy', /not the copy that was saved/)).kind, 'other-copy', what);
    for (const how of [{}, { vouched: true }]) { assert.equal((await refused(f, () => job(f, nameless, how), 'copy', /not the copy that was saved/)).kind, 'other-copy'); assert.equal((await refused(f, () => job(f, stockImage({ mac: '02:00:00:00:00:02' }), how), 'copy')).kind, 'other-frame'); assert.equal((await refused(f, () => job(f, flip(old, 5000), how), 'copy')).kind, 'damaged'); }
    const loader = Buffer.from(old); program('', '', 16000, 8).copy(loader); await refused(f, () => job(f, loader, { vouched: true }), 'loader');
    assert.equal((await (await on(f)).belongs(old, { back: true, vouched: true })).sha256, sum); f.steps = []; await job(f, old, { vouched: true }); assert.ok(f.b.equals(old), `${what}: not byte for byte the older copy`); assert.ok(!f.steps.some(s => s[1] < 0x9000));
    const c = Buffer.from(await (await on(f)).backup(quiet)); await install(f, B, c); stays(f, [OURS + '1.5.2'], 'and everything begins anew'); assert.equal(readReceipt(f.b.subarray(RECEIPT, RECEIPT + S)).sha256, sum);
  }
  // without a note it is as before: that question has no `named`
  const f = await ours(PRISTINE, { updated: true }); f.b.fill(0xFF, RECEIPT, RECEIPT + S); assert.equal((await refused(f, () => back(f, PRISTINE), 'vouch', /which copy belongs/)).named, undefined);
});
for (const [older, make] of Object.entries(ELDER)) for (const [what, [job, lay]] of Object.entries(BASES)) test(`B1 a way back with an older copy (${older}; ${what}), cut at any moment: the same copy finishes it, and so does the one that the note names`, async t => {
  const old = constant(make()), base = await lay(), may = ['PicPakV9.8.0', ORIGINAL, OURS + '1.5.1', OURS + '1.5.2'], turn = some(3), did = { all: 0, named: 0, rest: 0 }; program('', '', 30000, 9).copy(base.b, 0x400000);
  await everyCutOf(base, f => job(f, old, { vouched: true }), async (f, when) => {
    if (!turn() && !/0x4[c-f]000/.test(when)) return; did.all++;
    const left = job === back ? stays(f, may, when) : run(f), noted = !!readReceipt(f.b.subarray(RECEIPT, RECEIPT + S)), g = new SimFlash(f.b); assert.ok(f.b.subarray(0, 0x9000).equals(old.subarray(0, 0x9000)), when);
    // it is asked about once more, as long as the note names the other one
    if (noted) await refused(f, () => job(f, old), 'vouch', /not the one that was saved last/); await job(f, old, { vouched: true }); assert.ok(f.b.equals(old), `${when}: not byte for byte the older copy`);
    // the named one has been found after all. Only at the very end, when all of the older one is back and nothing is left but the note and a rest of our settings, nobody can tell this from an original that has updated itself
    const e = await job(g, PRISTINE, noted ? {} : { vouched: true }).then(() => null, e => e); if (!e) { assert.ok(g.b.equals(PRISTINE), `${when}: not byte for byte the named copy`); did.named++; return; }
    const rest = Buffer.from(old); g.b.copy(rest, CFG, CFG, RECEIPT + S); assert.ok(e.code === 'not-now' && job === back && !logOf(g.b) && g.b.equals(rest), `${when}, then the named one: ${e.message} ${left && name(left)}`); did.rest++;
  }); t.diagnostic(JSON.stringify(did)); assert.ok(did.named > 50 && did.rest < 30);
});
test('every state has its name, and everything that is offered with it is possible', async () => {
  const image = PRISTINE, lay = async (base, change = () => {}) => { const f = await base; f.steps = []; change(f); return f; }, plainFrame = () => new SimFlash(image), at = o => async (job, base) => { const f = new SimFlash(base.b); f.left = o; await assert.rejects(job(f), Cut); f.left = Infinity; f.steps = []; return f; };
  const failedOne = async () => { const f = new SimFlash(image); await install(f, BAD, image); run(f); return f; }, dead = async () => { const f = await ours(image, { updated: true }); LOST['nothing that works is left'](f); return f; };
  const cases = [
    ['original', ['backup', 'install'], plainFrame()], ['begun', ['install', 'restore', 'repair'], await at(30)(f => install(f, A, image), plainFrame())], ['gave-up', ['restore', 'install', 'repair'], await failedOne()], ['shoebox', ['update', 'restore'], await ours(image)], ['shoebox', ['start', 'update', 'restore'], await (async () => { const f = await ours(image, { updated: true }); await page(f, LATEST); run(f); return f; })()],
    ['silent', ['start', 'rescue'], await dead()], ['silent', ['rescue'], await dead(), { tried: true }], ['dead', ['rescue'], await lay(ours(image), f => { half(f, 0).fill(0xFF); half(f, 1).fill(0xFF, 0, S); })], ['damaged-note', ['clearReceipt'], await lay(plainFrame(), f => f.b.fill(0x33, RECEIPT, RECEIPT + 40))],
    ['silent', ['start', 'rescue'], await lay(ours(image), f => whole(f, 1, BAD.files.app))], ['silent', ['rescue', 'repair'], await lay(ours(image), f => whole(f, 1, BAD.files.app)), { tried: true }], ['going-back', ['restore', 'install', 'repair'], await lay(ours(image), f => { half(f, 1).fill(0xA5, 9000, 9100); f.b.fill(0xFF, LIST, LIST + LIST_SIZE); })], ['begun', ['install', 'restore', 'repair'], await lay(ours(image), f => half(f, 1).fill(0xA5, 9000, 9100))],
    ['damaged-note', ['restore', 'repair'], await lay(failedOne(), f => f.b.fill(0x33, RECEIPT, RECEIPT + 40))], ['unknown', [], await lay(plainFrame(), f => { half(f, 0).fill(0xFF, 0, S); half(f, 1).fill(0xFF, 0, S); program('something', '7', 9000, 3).copy(f.b, SLOTS[0]); })],
  ];
  // it says that it works, and its start records are not in order, for good: both name its half
  const twice = f => { const { slot } = says(f), at = [0, 1].find(s => look(f.b, s).slot === slot); rec(f, 1 - at, record(look(f.b, at).seq + 2, 2)); }; for (const updated of [false, true]) cases.push(['unclear', updated ? ['start'] : ['start', 'restore'], await lay(ours(image, { updated }), twice)], ['unclear', ['start', 'rescue'], await lay(ours(image, { updated }), twice), { tried: true }]);
  // somebody has seen that the frame does nothing: then the rescue is offered too, last, whatever is on the frame, and it leads out. Only not where nothing is understood, or a program of ours has just said that it works
  for (const [state, actions, f, how] of [...cases]) if (!how && !actions.includes('start') && state !== 'shoebox') cases.push([state, [...actions.filter(a => !['rescue', 'repair'].includes(a)), 'rescue', ...actions.filter(a => a === 'repair')], f, { tried: true }]);
  for (const [state, actions, f, how] of cases) { f.steps = []; const s = await (await quick(f, LATEST)).situation(how); assert.deepEqual([s.state, s.actions], [state, actions], state); assert.equal(f.steps.length, 0); assert.equal(s.mac, MAC); if (actions.includes('repair')) assert.equal(s.beside, 0, state); else if (state !== 'silent') assert.equal(s.beside, null, state); await allWork(f, s); }
  // going back was begun: our list of photos goes first, and as long as ours runs it can say that
  for (const [up, by] of [[await ours(image, { updated: true }), 97], ...['1.2.0', '1.3.0', '1.4.0'].map(v => [older(image, v, { both: true }), 397])]) {
    program('', '', 30000, 9).copy(up.b, 0x400000); const steps = new SimFlash(up.b); await back(steps, image); const seen = new Set();
    for (let n = 1; n < steps.steps.length; n += by) { const f = await at(n)(x => back(x, image), up); run(f); const s = await (await quick(f, LATEST)).situation(); seen.add(s.state + ' ' + s.actions); assert.ok(['going-back', 'shoebox', 'original'].includes(s.state), `${n}: ${s.state}`); await allWork(f, s); } assert.ok(seen.has('going-back restore,start') && seen.has('going-back restore,install'), [...seen].join(' | '));
  }
  const no = new SimFlash(image), x = await on(no); x.layout = false; assert.deepEqual([(await x.situation()).state, (await x.situation()).actions], ['unknown', []]);
});
test('an original that does not work any more, or that has replaced itself twice since: with the owner\'s copy there is a way out', async () => {
  const image = PRISTINE, broken = slot => program('PicPak', DEAD, 24000, 77 + slot), both = (f, make) => { whole(f, 0, make(0)); whole(f, 1, make(1)); rec(f, 0, record(3, 2)); rec(f, 1, record(4, 2)); return f; }, note = f => { receipt(MAC, image).copy(f.b, RECEIPT); return f; }, later = slot => program('PicPak', 'V10.' + slot, 24000, 80 + slot);
  for (const [what, f, state, refusals] of [['an installation was begun', note(both(new SimFlash(image), later)), 'begun', { install: 'copy', restore: 'not-now' }], ['its note is damaged', both((x => { note(x); x.b[RECEIPT + 40] ^= 1; x.b[CFG] = 0; return x; })(new SimFlash(image)), later), 'damaged-note', { restore: 'vouch' }], ['the same, broken', note(both(new SimFlash(image), broken)), 'begun', {}], ['nobody was there', both(new SimFlash(image), broken), 'original', {}]]) {
    const s = await (await on(f)).situation(); assert.equal(s.state, state, what); assert.ok(!s.actions.includes('rescue'), 'nobody has said that it does nothing'); for (const [act, code] of Object.entries(refusals)) await refused(f, async () => (await on(f))[act](image, quiet), code);
    const t = await (await on(f)).situation({ tried: true }); assert.deepEqual([t.state, t.actions], [state, [...s.actions, 'rescue']], what); const named = !!s.receipt; if (!named) await refused(f, () => rescue(f, image), 'vouch'); await rescue(f, image, { vouched: !named }); assert.ok(f.b.equals(image), what); stays(f, [ORIGINAL], what);
  }
});
test('photoPage says whether the photo page alone can update this frame', async () => {
  const image = PRISTINE, frames = [new SimFlash(image), await ours(image), await ours(image, { updated: true }), ...['1.2.0', '1.3.0', '1.4.0'].flatMap(v => [older(image, v), older(image, v, { both: true })])], lost = await ours(image, { updated: true }); lost.b.fill(0xFF, LIST, LIST + 16 * S); const torn = await ours(image, { updated: true }); torn.b.fill(0xFF, CFG, CFG + 3 * S);
  const said = []; for (const f of [...frames, lost, torn]) { const s = await (await quick(f, LATEST)).situation(), g = new SimFlash(f.b), ok = await page(g, LATEST).then(() => true, () => false); assert.equal(s.photoPage, ok, `${s.state}, ${says(f)?.version}`); if (ok) assert.equal(name(outcome(g).at(-1)), OURS + '1.5.50'); said.push(ok); if (s.refused) assert.ok(s.refused.why && ['store', 'settings'].includes(s.refused.code)); }
  assert.deepEqual(said, [false, false, true, false, true, false, true, false, true, false, false]);
});

// ---------- the counterexamples of the third review, and what they have in common ----------
/** Ours works in one half and is confirmed; a new version that crashes is on trial in the other one. -> the frame, what the good one has said, the sector of the trial's record */
async function onTrial(image) { const f = await ours(image), good = says(f); await update(f, BAD, image); assert.equal(start(f).version, BAD.manifest.version); f.steps = []; return { f, good, at: [0, 1].find(s => look(f.b, s).state === 1) }; }
/** Everything that leaves nobody knowing which of two programs works, although the frame has a complete one in each half. */
const DOUBTS = { 'the trial has not ended': () => {}, 'state 5': (f, at) => state(f, at, 5), 'state VALID': (f, at) => state(f, at, 2), 'state all ones': (f, at) => state(f, at, 0xFFFFFFFF), 'state 77': (f, at) => state(f, at, 77), 'not started yet': (f, at) => state(f, at, 0), 'state ABORTED': (f, at) => state(f, at, 4),
  'both records missing': f => f.b.fill(0xFF, 0x49000, 0x4B000), 'both records damaged': f => f.b.fill(0xA5, 0x49000, 0x4B000), 'only the one of the trial is left': (f, at) => rec(f, 1 - at, Buffer.alloc(32, 0xFF)), 'only the one of the trial is left, VALID': (f, at) => { rec(f, 1 - at, Buffer.alloc(32, 0xFF)); state(f, at, 2); },
  'the same half named twice': (f, at) => { const r = look(f.b, 1 - at); rec(f, at, record(r.seq + 2, 2)); }, 'equal numbers, confirmed and given up': (f, at) => { const r = look(f.b, 1 - at); rec(f, at, record(r.seq, 4)); }, 'numbers used up': (f, at) => { rec(f, 1 - at, record(0xFFFFFFFE - (look(f.b, 1 - at).seq & 1), 2)); rec(f, at, record(3, 4)); } };
for (const [what, change] of Object.entries(DOUBTS)) test(`S1 the reviews' cases, ${what}: a program that works is never lost, and there is a way out`, async t => {
  const image = constant(stockImage()), { f: base, good, at } = await onTrial(image), mine = OURS + '1.5.1', did = []; change(base, at);
  for (const [job, may] of [[(x, r) => x.restore(image, quiet), [mine, ORIGINAL]], [x => x.update(quiet, image), [mine]], [x => x.install(image, quiet), [mine]]]) for (const running of [says(base), good, null]) {      // what it says now, what it has said before the update, and nothing
    const f = new SimFlash(base.b), e = await judge(f, () => told(async () => job(await on(f, BAD, { running }))), may); did.push(e ? e.code : 'done'); if (e) assert.ok(f.b.equals(base.b) && e instanceof Stop && e.code !== 'internal', e.stack);
  }
  for (const goal of [undefined, 'newest', 'original']) for (const luck of [null, dice(1), dice(2), dice(3)]) { const f = new SimFlash(base.b), way = await follow(f, [{ image, sha: createHash('sha256').update(image).digest('hex') }], goal, { luck, open: on }); if (!luck && !goal) t.diagnostic(`${did.join(' ')}; then ${way.join(', ')}`); if (goal === 'original') assert.ok(f.b.equals(image)); }
});
test('M1 the rescue: what it asks for, and what it accepts', async () => {
  const image = constant(stockImage()), { f: base, at } = await onTrial(image); state(base, at, 2);                                    // the version that crashes counts as confirmed
  await refused(base, async () => (await on(base)).rescue(image, quiet), 'silent', /does not start any more/); await refused(base, async () => (await on(base)).rescue(image, quiet, { dead: 'yes' }), 'silent');
  // the note is lost or damaged: the person answers for the copy. A complete note that names another frame, or that nobody here understands, still counts, whatever the person says
  for (const note of [Buffer.alloc(S, 0xFF), Buffer.alloc(S, 0x33)]) { const f = new SimFlash(base.b); note.copy(f.b, RECEIPT); await refused(f, () => rescue(f, image), 'vouch', /Go on only if you are sure/); assert.ifError(await judge(f, () => rescue(f, image, { vouched: true }), [OURS + '1.5.1', ORIGINAL], { dead: true })); assert.ok(f.b.equals(image)); }
  for (const other of [{ mac: '02:00:00:00:00:02', sha256: 'ab'.repeat(32) }, { something: 'new' }]) { const f = new SimFlash(base.b); Buffer.from(makeReceipt(other)).copy(f.b, RECEIPT); for (const vouched of [false, true]) await refused(f, () => rescue(f, image, { vouched }), 'copy', /not the copy that was saved/); }
  const f = new SimFlash(base.b); program('', '', 16000, 8).copy(f.b); await refused(f, () => rescue(f, image, { vouched: true }), 'loader');
  // the frame says that it works after all: then it is an ordinary way back, and what works is not touched before the original is there
  const g = await ours(image, { updated: true }); assert.ifError(await judge(g, () => rescue(g, image), [OURS + '1.5.2', ORIGINAL])); assert.ok(g.b.equals(image));
});
test('S1 start records were lost while ours works: it goes on, and everything stays possible', async () => {
  const image = constant(stockImage()), lost = { 'both missing': f => f.b.fill(0xFF, 0x49000, 0x4B000), 'the other one damaged': (f, mine) => f.b.fill(0xA5, RECORDS[1 - mine], RECORDS[1 - mine] + 32), 'its own damaged': (f, mine) => f.b.fill(0xA5, RECORDS[mine], RECORDS[mine] + 32) };
  for (const [what, change] of Object.entries(lost)) for (const updated of [false, true]) {
    const f = await ours(image, { updated }); change(f, [0, 1].find(s => look(f.b, s).slot === says(f).slot)); for (const goal of [undefined, 'newest', 'original']) { const x = new SimFlash(f.b); await follow(x, [{ image, sha: createHash('sha256').update(image).digest('hex') }], goal, { open: on }).catch(e => { throw new Error(`${what}, ${updated}, ${goal}: ${e.message}`); }); if (goal === 'original') assert.ok(x.b.equals(image)); }
  }
});
test('S9 "The new software was tried on it and did not work" is only said where that is so', async () => {
  const image = constant(stockImage()), told = async (f, when) => { const s = await (await on(f)).situation(); assert.ok(['original', 'damaged-note', 'begun', 'gave-up'].includes(s.state), when + ': ' + s.state); return s.state === 'gave-up'; }, at = f => [0, 1].find(s => look(f.b, s).slot === 1);
  for (const [n, who] of [[4, 'the loader'], [3, 'ours itself']]) { const f = new SimFlash(image); await install(f, BAD, image); start(f); state(f, at(f), n); assert.equal(await told(f, who), true, who + ' has given it up'); }
  // the manufacturer's own update did not work once; then an installation is begun, and cut off
  for (const n of [3, 4]) { const own = new SimFlash(image); state(own, at(own), n); let begun = 0; await everyCutOf(own, f => install(f, A, own.b), async (f, when, last) => { begun += !!readReceipt(f.b.subarray(RECEIPT, RECEIPT + S)); if (!last) assert.equal(await told(f, when), false, `ours was never started, ${when}, state ${n}`); }); assert.ok(begun > 5, 'a note was there after ' + begun + ' cuts'); }
});
test('S1 the one moment that no installer can protect: the loader, or a new version, is cut off while it rewrites the record of the trial. There is always a way out', async t => {
  const image = constant(stockImage()), kept = [{ image, sha: createHash('sha256').update(image).digest('hex') }], seen = {};
  for (const [v, works] of [[C, true], [BAD, false]]) for (const [who, from, to] of [['the loader notes the try', 0, 1], ...works ? [['the new version confirms itself', 1, 2]] : []]) {
    const f = await ours(image, { updated: true }), old = says(f); await page(f, v); const at = [0, 1].find(s => look(f.b, s).state === 0), mine = Buffer.from(half(f, old.slot)), its = Buffer.from(f.b.subarray(RECORDS[1 - at], RECORDS[1 - at] + S)); state(f, at, from);
    const { seq } = look(f.b, at); for (const r of [...f.remains('erase', RECORDS[at]), ...f.remains('write', RECORDS[at], record(seq, to))]) {
      const x = new SimFlash(f.b); r.copy(x.b, RECORDS[at]); const left = look(x.b, at), end = outcome(x).at(-1), what = left.sum && !left.bad ? 'state ' + (left.state >>> 0) : 'no record', key = `${who}, ${works ? 'it works' : 'it crashes'}, ${what} is left: ${end.works ? end.version + ' runs' : end.version + ' crashes for ever'}`; seen[key] = (seen[key] || 0) + 1;
      // Without a trial it starts only if exactly the state is damaged and nothing else. The version before and its record are untouched
      if (end.version !== '1.5.2') assert.ok(![1, 3, 4].includes(left.state) && left.sum, key); assert.ok(half(x, old.slot).equals(mine) && x.b.subarray(RECORDS[1 - at], RECORDS[1 - at] + S).equals(its));
      for (const goal of [undefined, 'newest', 'original']) { const y = new SimFlash(x.b), way = await follow(y, [...kept], goal, { open: on }); if (!end.works && !goal) assert.deepEqual(way.slice(0, 4), ['silent', 'start', 'silent', 'rescue'], key); }
    }
  }
  for (const k of Object.keys(seen)) t.diagnostic(k);
});

// ---------- the note on the frame was cut off ----------
const note = f => f.b.subarray(RECEIPT, RECEIPT + S), hint = async f => { const s = await (await on(f)).situation(); return { what: s.receipt ? 'complete' : s.receiptDamaged ? 'torn' : 'none', s }; };
/** The original software goes on: it proves itself if it has to, changes its settings and stores a photo. */
const lives = (f, n = 1) => { const p = run(f); assert.equal(p?.project, 'PicPak'); f.b.fill(n, 0x9000 + 0x3000, 0x9000 + 0x3040); program('', '', 9000, 60 + n).copy(f.b, 0x700000); f.steps = []; };
/** What the page offers from there on: remove the rest of a note, save a new copy, install, and one day go back, byte for byte to that new copy. The old one is asked about: the note names the new one. */
async function anew(f, old) {
  if ((await hint(f)).what === 'torn') { const x = await on(f); assert.deepEqual((await x.situation()).actions, ['clearReceipt']); await x.clearReceipt(); assert.ok(!x.receiptDamaged); assert.ok(f.steps.length && f.steps.every(s => s[1] === RECEIPT), 'more than the note was written'); }
  const x = await on(f); assert.equal((await x.situation()).state, 'original'); const copy = Buffer.from(await x.backup(quiet)); assert.ok(copy.equals(f.b)); await x.install(copy, quiet); stays(f, [OURS + '1.5.1'], 'installed'); await refused(f, () => update(f, B, old), 'copy', /not the copy that was saved/); assert.equal((await refused(f, () => back(f, old), 'vouch', /not the one that was saved last/)).named, copyName({ mac: MAC, sha256: createHash('sha256').update(copy).digest('hex') })); await back(f, copy); assert.ok(f.b.equals(copy)); stays(f, [ORIGINAL], 'back');
}
/** Cut `job` at its step n (counted from the end if negative) with everything that this can leave: f(frame, what). */
async function remainsOf(before, job, n, f) {
  const all = new SimFlash(before.b); let kinds = 0; if (n < 0) { await job(all); n += all.steps.length; } const one = new SimFlash(before.b); one.left = n; one.watch = (what, o, remains) => { if (one.steps.length === n + 1) kinds = remains().length; }; await assert.rejects(job(one), Cut);
  for (let torn = 0; torn < kinds; torn++) { const x = new SimFlash(before.b); Object.assign(x, { left: n, torn }); let cut; await assert.rejects(job(x), e => { cut = e; return e instanceof Cut; }); Object.assign(x, { left: Infinity, steps: [] }); await f(x, cut.message); }
}
test('S6 the rest of a note, cut before, while and after an installation writes it: the original software goes on, and everything is possible again', async t => {
  const image = constant(stockImage()), seen = {};
  for (const n of [0, 1, 2]) await remainsOf({ b: image }, f => install(f, A, image), n, async (f, when) => {
    assert.match(when, n < 2 ? /at 0x4f000/ : /at 0x4c000/); lives(f); const { what } = await hint(f); seen[what] = (seen[what] || 0) + 1;
    if (what === 'complete') {                                        // nothing is lost: the first copy stays the only one, although the original has changed its data since
      await refused(f, async () => (await on(f)).clearReceipt(), 'note', /complete/); const other = Buffer.from(f.b); await refused(f, () => install(f, A, other), 'copy', /when Shoebox was on the frame/); await install(f, A, image); run(f); await back(f, image); assert.ok(f.b.equals(image)); return;
    }
    const e = await refused(f, () => install(f, A, image), 'copy', what === 'torn' ? /Remove the damaged note.*save a new copy/ : /Save a new copy/); assert.equal(e.first, what === 'torn' ? 'clearReceipt' : 'backup');
    if (what === 'torn') { const other = Buffer.from(f.b); await refused(f, () => install(f, A, other), 'copy', /when Shoebox was on the frame/); }       // a copy with the rest of a note in it is none
    await anew(f, image);
  });
  t.diagnostic(JSON.stringify(seen)); assert.ok(seen.none && seen.torn && seen.complete);
});
test('S6 the rest of a note, cut while going back takes it away as its very last step', async t => {
  const image = constant(stockImage()), base = await ours(image), seen = {};
  for (const n of [-3, -2, -1]) await remainsOf(base, f => back(f, image), n, async (f, when) => {
    lives(f); const { what } = await hint(f); seen[what] = (seen[what] || 0) + 1; if (n > -3) assert.match(when, /at 0x4f000/);
    if (what === 'complete') { const other = Buffer.from(f.b); await refused(f, () => install(f, A, other), 'copy'); await back(f, image); assert.ok(f.b.equals(image)); lives(f, 2); }
    else if (what === 'none') await refused(f, () => back(f, image), 'not-now', /Nothing has to be taken back/);
    await anew(f, image);
  });
  t.diagnostic(JSON.stringify(seen)); assert.ok(seen.torn && seen.complete);
});
test('S6 the note is only taken away where nothing else can have been begun, and never a complete one', async () => {
  const image = constant(stockImage()), b = Buffer.from(A.files.app), torn = receipt(MAC, image).subarray(0, 60), lay = change => { const f = new SimFlash(image); torn.copy(f.b, RECEIPT); change(f); return f; }, no = (why, change) => { const f = lay(change); return refused(f, async () => (await on(f)).clearReceipt(), 'note', why); };
  const yes = async change => { const f = lay(change), was = Buffer.from(f.b); await everyCut(f, () => told(async () => (await on(f)).clearReceipt()), only(f, [ORIGINAL])); was.fill(0xFF, RECEIPT, RECEIPT + S); assert.ok(f.b.equals(was)); assert.deepEqual([...new Set(f.steps.map(s => s[1]))], [RECEIPT]); };
  await yes(() => {}); await yes(f => half(f, 1).fill(0xFF)); await yes(f => { rec(f, 0, record(1, 2)); rec(f, 1, Buffer.alloc(32, 0xFF)); });       // two original programs; only one; a new frame, whose record the loader has made
  await no(/There is no damaged note/, f => f.b.fill(0xFF, RECEIPT, RECEIPT + S)); await no(/complete/, f => receipt(MAC, image).copy(f.b, RECEIPT)); await no(/complete/, f => Buffer.from(makeReceipt({ something: 'newer than this page' })).copy(f.b, RECEIPT));
  // traces of ours, at every stage of an installation and after it
  const more = /more of Shoebox on this frame/; await no(more, f => whole(f, 1, b)); await no(more, f => whole(f, 1, LEFT['without its beginning'](b))); await no(more, f => whole(f, 1, b.subarray(0, 9000))); await no(more, f => { half(f, 1).fill(0xFF); half(f, 1)[SLOT_SIZE - 1] = 0; }); await no(more, f => { f.b[CFG + 0x2FFF] = 0xFE; }); await no(more, f => { whole(f, 1, b); rec(f, 0, record(3, 4)); rec(f, 1, record(4, 2)); });
});

// ---------- whole lives with bad luck ----------
const newest = (n, ok) => pkg(`1.5.${100 + n}${ok ? '' : ' ' + DEAD}`, 100 + n, 12000 + 512 * (n % 9));
/** A frame, and people who install, update, go back, take the wrong copy or an old answer, or call for what is not offered, while the power fails at any moment and now and then a start record reads as something else. */
async function life(seed, did = []) { try { return await live(seed, did); } catch (e) { throw new assert.AssertionError({ message: `life ${seed}: ${e.message}. Before that: ${did.join('; ')}` }); } }
async function live(seed, did) {
  const d = dice(seed), old = d(3) === 0, f = old ? older(PRISTINE, ['1.2.0', '1.3.0', '1.4.0'][d(3)], { both: d(2) === 0 }) : new SimFlash(PRISTINE), copies = [KEPT], proven = new Set([ORIGINAL, ...old ? [name(run(f))] : []]); let n = 0, before; if (!old && d(3) === 0) half(f, 1).fill(0xFF);
  for (let day = 0; day < 14; day++) {
    const works = d(3) > 0, p = newest(++n, works), v = OURS + p.manifest.version, x = await on(f, p), s = await x.situation(), copy = d(4) ? copies.find(c => c.sha === s.receipt?.sha256) || copies.at(-1) : copies[d(copies.length)], up = outcome(f).at(-1), was = Buffer.from(f.b.subarray(0, LOW)); assert.ok(up?.works, 'nothing works any more');
    assert.ok({ original: 1, begun: 1, 'gave-up': 1, 'going-back': 1, 'damaged-note': 1 }[s.state] ? up.project === 'PicPak' || s.state === 'going-back' : s.state === 'shoebox' && up.project === OURS, `${name(up)} is taken for ${s.state}`);
    const all = { install: () => x.install(copy.image, quiet), 'a new copy, install': async () => { const c = keptCopy(await x.backup(quiet)); await x.belongs(c.image); copies.push(c); await x.install(c.image, quiet); }, update: () => x.update(quiet, copy.image), 'update on the photo page': async () => (await on(f, p, { Class: Flasher })).update(quiet), 'update, old answer': async () => (await on(f, p, { running: before })).update(quiet, copy.image),
      'go back': () => x.restore(copy.image, quiet), 'go back, sure of the copy': () => x.restore(copy.image, quiet, { vouched: true }), 'the rescue': () => x.rescue(copy.image, quiet, { dead: true }), 'remove the note': () => x.clearReceipt() };
    // mostly what is sensible here, sometimes anything. Nobody says that a frame is dead when it is not, and a copy is vouched for only if it is one of this frame, as here all are
    const usual = { original: ['a new copy, install'], begun: ['install', 'go back'], 'gave-up': ['install', 'go back'], 'going-back': ['install', 'go back'], 'damaged-note': ['remove the note', 'go back'], shoebox: ['update', 'update on the photo page', 'update, old answer', 'go back'] }[s.state], keys = Object.keys(all).filter(k => k !== 'the rescue' || x.running), what = d(5) ? usual[d(usual.length)] : keys[d(keys.length)];
    before = says(f); let cut = '', no; f.steps = []; if (d(2)) badLuck(f, d); try { await told(all[what]); } catch (e) { if (e instanceof Cut) cut = e.message; else no = e; } f.watch = null; f.left = Infinity; f.torn = 0; did.push(`${what} (${p.manifest.version})${cut && ', ' + cut}${no ? ', refused: ' + no.code : ''}`);
    if (no) { assert.ok(no instanceof Stop && no.code !== 'internal', no.stack); assert.equal(f.steps.length, 0, no.message); assert.ok(f.b.subarray(0, LOW).equals(was)); }
    only(f, works ? [...proven, v] : [...proven], v)(outcome(f), cut || 'after the job');
    while (d(8) === 0) did.push('start of ' + start(f).version); const q = stays(f, works ? [...proven, v] : [...proven], 'started'); proven.add(name(q)); did.push(q.version + ' runs');                         // sometimes the power fails before a program has proved itself
    if (q.project === 'PicPak') {
      if (d(2)) { f.b.fill(d(255), 0x9000 + 0x3000, 0x9000 + 0x3040); program('', '', 9000, d(99)).copy(f.b, 0x500000); }      // the original changes its settings and photos
      if (d(8) === 0) { const r = [0, 1].map(s => look(f.b, s)).find(r => r.slot === q.slot && r.sum && r.state === 2), v = 'V10.' + n; if (r) { whole(f, 1 - q.slot, program('PicPak', v, 24000, 60 + n)); rec(f, 1 - r.s, record(r.seq + 1, 2)); proven.add('PicPak' + v); did.push('updates itself to ' + v); } }
    } else if (d(2)) {                                                                                                          // ours is used: its settings, its photos
      saves(f, { interval: [3600, 7200, 86400][d(3)], daily_at: d(1440) });
      writeList(f.b, listOf(f.b) + 1 + d(5)); program('', '', 9000, d(99)).copy(f.b, 0x500000 + (d(40) << 16)); did.push('is used');
    }
    if (d(12) === 0) {                                                                                                         // a start record reads as something else from now on. The loader may take a program for good that never worked
      const k = d(2), r = look(f.b, k); if (!r.sum) continue; const to = [1, 2, 3, 4, 5, 0xFFFFFFFF][d(6)]; state(f, k, to); const end = outcome(f).at(-1);
      if (!end?.works && end?.project === 'PicPak' && !readReceipt(note(f))) { state(f, k, r.state); continue; }                 // an original that was broken before anybody of us came: that is not ours to mend
      did.push(`record ${k} (half ${r.slot}) says ${to}`); did.push('way out: ' + (await follow(f, copies, undefined, { p: newest(++n, true), open: on })).join(', ')); proven.add(name(run(f)));
    }
  }
  const a = await follow(f, copies, 'newest', { p: newest(++n, true), open: on }), b = await follow(f, copies, 'original', { open: on }); assert.equal(outcome(f)[0].project, 'PicPak'); return { a: a.length, b: b.length, did };
}
const LIVES = process.env.LIFE ? [[+process.env.LIFE]] : Array.from({ length: +process.env.LIVES || 8 }, (_, i) => Array.from({ length: 10 }, (_, k) => 10 * i + k));      // LIFE=17 runs only that one, LIVES=100 a hundred times ten
for (const seeds of LIVES) test(`S1 S6 lives ${seeds[0]} to ${seeds.at(-1)} with bad luck: always something that has proved itself, and never a dead end`, async t => {
  const all = []; for (const s of seeds) all.push(await life(s)); const count = re => all.flatMap(l => l.did).filter(x => re.test(x)).length; if (process.env.LIFE) t.diagnostic(all[0].did.join('\n'));
  t.diagnostic(`${count(/\(1\./)} jobs, ${count(/power lost/)} cut off, ${count(/refused/)} refused, ${count(/^start of/)} starts that were cut off, ${count(/^way out: silent/)} frames that needed the rescue; at the end ${all.map(l => l.a + '+' + l.b).join(' ')} steps`);
});
