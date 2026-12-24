// SPDX-License-Identifier: MIT
// The findings of the fourth review on version 1.3.0, as far as they concern the way onto a frame and back: Q3, and with it what was left of S1, R2, B3 and M1; Q4; Q9 with R6 and M5; and the installer's part of Q1 and Q5.
// Everything is told from outside, and only the simulation judges, which knows what works. So this file also runs on 1.3.0, where each test has to fail with the words of its finding: SRC=<1.3.0>/web/src (tests/on_old_code.sh).
import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { existsSync } from 'node:fs';
import { registerHooks } from 'node:module';
import { CFG, Cut, DEAD, MAC, S, SLOTS, SLOT_SIZE, SimFlash, USUAL, flasherOn, look, noteOf, outcome, program, run, says, settingsOf, stockImage, validProgram } from './helpers/sim.mjs';
import { FakeApp, SimFrame, SimPort, ourImage } from './helpers/frame.mjs';
// The page's own MD5 is tested in protocol.test.mjs. Here it would take most of the time
registerHooks({ load: (url, ctx, next) => (url.endsWith('/src/md5.js') ? { format: 'module', shortCircuit: true, source: "import { createHash } from 'node:crypto'; export const md5 = b => createHash('md5').update(b).digest('hex');" } : next(url, ctx)) });
const SRC = process.env.SRC || new URL('../src', import.meta.url).pathname, OLD = !existsSync(SRC + '/installer.js'), { Flasher } = await import(SRC + '/flasher.js'), { Installer = Flasher, KNOWN_LOADERS } = OLD ? {} : await import(SRC + '/installer.js'), { FrameClient } = await import(SRC + '/protocol.js');
const V = OLD ? '1.3.' : '1.4.', quiet = () => {}, pkg = (version, fill, size = 40000) => ({ manifest: { version, app: { file: 'app' } }, files: { app: new Uint8Array(program('picpak_family', version, size, fill)) } }), A = pkg(V + '1', 1), BAD = pkg(V + '2 ' + DEAD, 2, 16000), image = stockImage();
KNOWN_LOADERS?.add(createHash('sha256').update(image.subarray(0, 0x8000)).digest('hex'));

/** The page at a frame that has just started and is taken into its loader, with what it has said before that. */
async function page(f, p = A) { run(f); const running = says(f) ?? null, x = await flasherOn(Installer, f, p, { running }); if (OLD) x.kind = await x.identify(); return { x, running }; }
const install = async (f, p) => (await page(f, p)).x.install(image, quiet), update = async (f, p) => { const { x, running } = await page(f, p); return OLD ? x.update(quiet, running) : x.update(quiet, image); };
/** Somebody wants the original software back, and does what this version of the page offers for the frame as it is. */
async function back(f) { const { x } = await page(f); if (OLD) return x.restore(image, quiet); const { actions } = await x.situation(); return actions.includes('restore') ? x.restore(image, quiet) : x.rescue(image, quiet, { dead: true }); }
const healthy = f => SLOTS.some(o => { const p = validProgram(f.b.subarray(o, o + SLOT_SIZE)); return p && !p.version.includes(DEAD); });

// The review's proof.mjs, but with the power failing at every kind of moment. A works, in one half. A version that crashes at once was written into the other one. Then one bit of its start record is wrong. (Every
// other pair of records: installer.test.mjs)
test('Q3 S1 R2 B3 M1 going back when a version that does not work has a start record that says it does: wherever that is cut off, a program that works is left', async t => {
  const base = new SimFlash(image); await install(base, A); run(base); await update(base, BAD); const good = says(base).slot, at = 0x49000 + S * [0, 1].find(s => look(base.b, s).slot !== good) + 24; let n = 0; assert.equal(base.b.readUInt32LE(at), 0);
  for (const [what, state] of [['NEW or INVALID, one bit wrong: VALID', 2], ['as it should be: ABORTED', 4]]) {
    const f = new SimFlash(base.b); f.b.writeUInt32LE(state, at); const all = new SimFlash(f.b); await back(all); assert.ok(all.b.equals(image), `${what}: not the original memory`);
    for (const k of all.steps.map((s, i) => i).filter(i => !i || all.steps[i][0] !== all.steps[i - 1][0] || all.steps[i][1] !== all.steps[i - 1][1] + S).flatMap(i => [i, i + 1])) {
      const g = new SimFlash(f.b); g.left = k; let cut; try { await back(g); } catch (e) { cut = e.cause ?? e; } if (k >= all.steps.length) continue; assert.ok(cut instanceof Cut, cut?.stack || 'not cut off'); g.left = Infinity; n++;
      assert.ok(healthy(g), `${what}, ${cut.message}: no program that works is left on the frame`); for (let i = 0; i < 3 && !g.b.equals(image); i++) await back(g); assert.ok(g.b.equals(image), `${what}, ${cut.message}: no way back any more`); assert.ok(outcome(g).at(-1).works);
    }
  }
  t.diagnostic(`${n} cuts`);
});
test('Q4 M3 a frame that has not said that it holds still is not taken into its loader', async () => {
  const f = new SimFrame(MAC, ourImage(MAC, { fw: '1.3.0' })), x = new Installer(new SimPort(f), A); f.app.holds = true; f.app.draw(7); await x.open(OLD ? MAC : { expect: MAC }).catch(e => { if (OLD || e.code !== 'silent') throw e; }); assert.ok(!f.loader, 'restarted into its loader while it draws'); assert.ok(f.app.info.busy);
});
test('Q9 R6 M5 the answer that a photo has arrived gets lost, then the same dots are sent another way up: nothing is called stored that is not on the frame', async () => {
  const app = new FakeApp(MAC, { fw: '1.3.0' }), c = new FrameClient(async b => { const a = app.handle(b); if (a.length) c.receive(Uint8Array.from(a)); }), dots = new Uint8Array(30000).fill(0x1B), ticket = c.ticket(); await c.info(); const { request } = c; c.request = (type, p, ms) => request.call(c, type, p, ms && 50);      // nobody waits long here
  app.lose = (q, way) => q.type === 0x12 && way === 'out'; await assert.rejects(c.upload(dots, { ticket, turns: 0 })); app.lose = () => false; assert.ok(ticket.sent); assert.deepEqual(app.photos.map(p => p.turns), [0]);
  const id = await c.upload(dots, { ticket, turns: 1 }).catch(() => 0); assert.ok(!id || app.photos.find(p => p.id === id).turns === 1, `photo ${id} is reported as sent upright, and that one lies on its side`);
});
test('Q1 the installer says that a frame is new: nobody has to guess it from an area that looks blank', async () => {
  const f = new SimFlash(image); await install(f, A); assert.ok(!f.b.subarray(CFG, CFG + 3 * S).every(v => v === 0xFF), 'its settings look exactly like settings that cannot be read'); const now = settingsOf(f.b); assert.deepEqual([now.photos, now.settings], [1, USUAL]);
});
test('Q1 Q5 an update hands over what the version before has said last: its list of photos and its settings', async () => {
  const f = new SimFlash(image); await install(f, A); run(f); const was = says(f), { slot } = await update(f, pkg(V + '3', 3)), n = noteOf(f.b, slot); assert.ok(n, 'the new version is told nothing about them'); assert.deepEqual([n.records, n.settings], [was.records, was.settings]);
});
