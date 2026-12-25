// SPDX-License-Identifier: MIT
// The way to a frame and back, over a simulated cable, with the real esptool-js: a frame is only taken into its loader when it has said itself that it holds still, or somebody has seen that. What happens when answers are
// lost, late or damaged, when the cable comes out, and when another device is at the port. The jobs themselves: installer.test.mjs
import test from 'node:test';
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { deflateSync } from 'node:zlib';
import { DEAD, MAC, SLOTS, USUAL, outcome, program, says, stockImage } from './helpers/sim.mjs';
import { SimFrame, SimPort, installed, ourImage } from './helpers/frame.mjs';
import { timeless } from './helpers/clock.mjs';
import { Flasher } from '../src/flasher.js';
import { Installer, KNOWN_LOADERS } from '../src/installer.js';
import { became, comesBack, hold, release } from '../src/approach.js';
import { SerialLink } from '../src/link.js';

const IMAGE = stockImage({ size: 24000 }), OTHER = '02:00:00:00:00:02', quiet = () => {}, wait = ms => new Promise(r => setTimeout(r, ms)); KNOWN_LOADERS.add(createHash('sha256').update(IMAGE.subarray(0, 0x8000)).digest('hex'));
const pkg = (v, n) => ({ manifest: { version: v, app: { file: 'x' } }, files: { x: new Uint8Array(program('picpak_family', v, 20000, n)) } }), A = pkg('1.5.0', 1), B = pkg('1.5.1', 2);
const talk = async port => { const link = new SerialLink(port), c = await link.open(); await c.hello(3000); return { link, c }; }, held = async (port, how) => { const { link, c } = await talk(port); try { return await hold(c, how); } finally { await link.close(); } };
/** A frame with version `fw` of ours, at a port. lines: how often somebody has touched a line of it, or restarted it. */
function ours(fw, more = {}, mac = MAC) { const f = new SimFrame(mac, ourImage(mac, { fw, both: true, ...more })), port = new SimPort(f), { boots } = f, set = port.setSignals.bind(port); let n = 0; port.setSignals = s => { n++; return set(s); }; return { f, port, get lines() { return n + f.boots - boots; } }; }
const no = async (job, code, words = /./) => { let e; try { await job(); } catch (x) { e = x; } assert.ok(e, 'accepted, instead of ' + code); assert.equal(e.code, code, e.stack); assert.match(e.message, words); return e; };
const all = (name, cases) => test(name, async t => { for (const [what, f] of Object.entries(cases)) await t.test(what, () => timeless(f)); });

test('one frame through its whole life: saved, installed, the same version again, updated on the photo page, and back', () => timeless(async () => {
  const f = new SimFrame(MAC, IMAGE), port = new SimPort(f), ports = async () => [port], back = async want => { const r = await comesBack(ports, { mac: MAC, want, ms: 30000 }); await r.link?.close(); return r.how; };
  let x = new Installer(port, A); assert.deepEqual(await x.open({ still: true }), { mac: MAC }); assert.ok(f.quiet, 'its panel is held in the reset'); let s = await x.situation(); assert.deepEqual([s.state, s.loader.known], ['original', true]);
  const copy = await x.backup(); assert.ok(Buffer.from(copy).equals(IMAGE)); let want = await x.install(copy); s = await x.situation(); assert.deepEqual([s.state, s.actions[0]], ['silent', 'start'], 'nobody knows yet whether it works'); assert.equal(await x.finish(), true); assert.equal(await back(want), 'ok'); assert.deepEqual([f.app.info.fw, f.app.other()], ['1.5.0', 'original']);
  for (const [Class, P] of [[Installer, A], [Flasher, B]]) {
    const running = await held(port); x = new Class(port, P); await x.open({ expect: MAC, running }); assert.ok(f.quiet);
    if (Class === Installer) { s = await x.situation(); assert.deepEqual([s.state, s.newest, s.photoPage, s.other], ['shoebox', true, false, 'original']); await no(() => x.update(), 'other-half'); want = await x.update(quiet, copy); } else want = await x.update();
    await x.finish(); assert.equal(await back(want), 'ok'); assert.deepEqual([f.app.info.fw, f.app.other()], [P.manifest.version, 'shoebox']);
  }
  x = new Installer(port, B); await x.open({ running: await held(port) }); s = await x.situation(); assert.deepEqual([s.state, s.photoPage], ['shoebox', true]); await x.restore(copy); assert.ok(f.flash.b.equals(IMAGE)); await x.finish(); assert.equal(outcome(f.flash).at(-1).project, 'PicPak'); assert.equal(port.readable, null);
}));

test('bytes that mean something on the way (0xC0 and 0xDB to the loader in the chip, 0x11 and 0x13 to some drivers), in long runs and beside each other: they are read and written as they are. And the simulated loader refuses what the real one does', () => timeless(async () => {
  const some = [...[0xC0, 0xDB, 0xDC, 0xDD], ...[0x11, 0x13]], runs = Buffer.concat([...some.flatMap(b => [1, 2, 63, 64, 65, 5000].map(n => Buffer.alloc(n, b))), ...some.flatMap(a => some.map(b => Buffer.alloc(301, Buffer.of(a, b)))), program('', '', 9000, 5)]), AT = 0x3A0000, f = new SimFrame(MAC, IMAGE), port = new SimPort(f), x = new Installer(port, A);
  const says = port.says.bind(port), { handle } = f, now = n => f.flash.b.subarray(AT, AT + n), escaped = [0, 0]; let k = 0; f.handle = function (b) { const out = handle.call(this, b); [b, out].forEach((l, i) => l.forEach(v => { escaped[i] += v === 0xDB; })); return out; };
  port.says = (b, ctl = port.ctl) => { for (let o = 0, n; o < b.length; o += n) says(b.subarray(o, o + (n = 1 + k++ * 7 % 97)), ctl); };      // in pieces, as USB brings them: some begin between two bytes that belong together
  runs.copy(f.flash.b, AT); await x.open({ still: true }); assert.ok(Buffer.from(await x.read(AT, runs.length)).equals(runs), 'read'); now(runs.length).fill(0x5A); x.zones = [[AT, 0x10000]]; await x.write(AT, new Uint8Array(runs)); assert.ok(now(runs.length).equals(runs), 'written'); assert.ok(escaped.every(n => n > 50), escaped.join());
  // What the page asks for is never like this: write() refuses a place that is no sector, and esptool-js fills up to four bytes
  const how = { flashMode: 'keep', flashFreq: 'keep', flashSize: 'keep', eraseAll: false, compress: true }, was = Buffer.from(f.flash.b), { steps } = f.flash, n = steps.length, z = deflateSync(Buffer.alloc(5, 0x11));
  await assert.rejects(x.write(AT + 16, new Uint8Array(8)), /write refused/); await assert.rejects(x.loader.writeFlash({ ...how, fileArray: [{ data: new Uint8Array(4096), address: AT + 16 }] })); await x.loader.flashDeflBegin(5, z.length, AT); await assert.rejects(x.loader.flashDeflBlock(new Uint8Array(z), 0, 1000));
  assert.equal(steps.length, n); assert.ok(f.flash.b.equals(was), 'refused, and nothing was changed'); await x.loader.writeFlash({ ...how, fileArray: [{ data: new Uint8Array(5).fill(0x11), address: AT }] }); assert.equal(now(9).toString('hex'), '1111111111ffffffff'); assert.deepEqual(f.handle([0xC0, 0, 8, 0xDB, 0xDE, 0, 0, 0, 0, 0, 0, 0xC0]), []); await x.finish();
}));

// ---------- before a frame is taken into its loader ----------
const cases = {}; for (const fw of ['1.5.0', '1.4.0', '1.3.0', '1.2.0']) Object.assign(cases, {
  [`${fw}: what it says is what the tests of the installer take for it`]: async () => {
    const x = ours(fw), e = await held(x.port), s = says(x.f.flash); for (const k of ['mac', 'slot', 'build', 'version', 'release', 'confirmed', 'safe', 'records', 'photos', 'erasing', 'settings', 'settings_gen', 'store', 'lost', ...fw > '1.4' ? ['other'] : []]) assert.deepEqual(e[k], s[k], k);
    assert.equal(x.lines, 0); assert.ok(e.until > Date.now() + (fw > '1.4' ? 5000 : 1000)); if (fw > '1.4') assert.ok(e.info.held > 20 && e.until < Date.now() + 8000, 'it is held for longer, but not without its computer');
  },
  [`${fw}: it draws, and draws, and is not touched`]: async () => { const x = ours(fw), seen = []; x.f.app.holds = true; x.f.app.draw(7); const e = await no(() => held(x.port, { ms: 4000, busy: i => seen.push(i.busy) }), 'busy'); assert.ok(e.what && seen.length >= 2 && seen.every(Boolean)); assert.equal(x.lines, 0); assert.ok(x.f.app.info.busy); },
  [`${fw}: a drawing comes to its end first`]: async () => { const x = ours(fw); x.f.app.holds = true; x.f.app.draw(7); setTimeout(() => x.f.app.finish(), 1200); const from = Date.now(), e = await held(x.port); assert.ok(Date.now() - from > 1100 && !e.info.busy && !e.info.pending); assert.equal(x.lines, 0); },
  // the review's case: the answers to two questions get lost while it draws. No answer is not "it has nothing to do"
  [`${fw}: it draws, and its answers are lost`]: async () => { const x = ours(fw), { link, c } = await talk(x.port); x.f.app.holds = true; x.f.app.draw(7); let n = 0; x.f.app.lose = (q, w) => w === 'out' && ++n > 1; await no(() => hold(c), 'silent'); await link.close(); assert.equal(x.lines, 0); assert.ok(x.f.app.info.busy); },
  [`${fw}: it is still on trial`]: async () => { const x = ours(fw); x.f.app.info.update = 'trial'; await no(() => held(x.port, { ms: 1500 }), 'trial'); assert.equal(x.lines, 0); setTimeout(() => { x.f.app.info.update = 'confirmed'; }, 1000); assert.ok((await held(x.port)).confirmed); },
  [`${fw}: the cable comes out while it is asked`]: async () => { const x = ours(fw), { c } = await talk(x.port); x.f.app.holds = true; x.f.app.draw(7); setTimeout(() => x.port.unplug(), 500); await no(() => hold(c), 'gone'); },
});
Object.assign(cases, {
  'before 1.4: an answer that took long is an old one, and somebody may have pressed the button since': async () => { const x = ours('1.3.0'); x.f.app.slow = q => (q.type === 1 ? 650 : 0); await no(() => held(x.port, { ms: 3000 }), 'busy'); x.f.app.slow = () => 0; assert.ok((await held(x.port)).confirmed); assert.equal(x.lines, 0); },
  'before 1.4: idle has to be said twice in a row': async () => { const x = ours('1.3.0'), i = x.f.app.info; let n = 0; x.f.app.then = q => { if (q.type === 1 && ++n < 10) { if (n % 2) x.f.app.finish(); else { x.f.app.holds = true; x.f.app.draw(7); } } }; const e = await held(x.port); assert.ok(n > 9 && !e.info.busy, `${n} questions`); assert.ok(!i.busy); },
  ...Object.fromEntries(['1.3.0', '1.2.0'].map(fw => [`${fw}: a change that is due soon comes first, and only then is the frame taken`, async () => {
    // its own clock: the change comes 2 s after the first question. Before that it does nothing at all, and says when it will
    const x = ours(fw), { app } = x.f, i = app.info; let due = Infinity, drawn = 0; app.addPhoto(1); app.addPhoto(2); app.holds = true; i.next_change_s = 2;
    app.then = q => { if (q.type !== 1) return; if (due === Infinity) { due = Date.now() + 2000; setTimeout(() => { i.next_change_s = 86400; drawn++; app.draw(2); setTimeout(() => app.finish(), 900); }, 2000); } if (!drawn) i.next_change_s = Math.floor((due - Date.now()) / 1000); };
    const e = await held(x.port); assert.deepEqual([drawn, e.info.busy, e.info.next_change_s], [1, false, 86400]); assert.equal(x.lines, 0);
    for (const [secs, safe] of [[31, false], [-1, false], [0, true]]) { const y = ours(fw); y.f.app.info.next_change_s = secs; y.f.app.info.safe_mode = safe; const t = Date.now(); await held(y.port); assert.ok(Date.now() - t < 20000, `${secs} s: nothing to wait for`); }
    const z = ours(fw); z.f.app.info.next_change_s = 30; await no(() => held(z.port, { ms: 1500 }), 'busy');
  }])),
  'before 1.4: an upload whose end never came is dropped': async () => { const x = ours('1.3.0'); x.f.app.up = { got: 5 }; await held(x.port); assert.equal(x.f.app.up, null); },
  '1.4 is held, and let go': async () => { const x = ours('1.4.0'), { link, c } = await talk(x.port); await hold(c, { seconds: 9 }); await assert.rejects(c.show(1), { code: 'refused', status: 7 }); assert.ok((await c.info()).held > 5); await release(c); assert.equal((await c.info()).held, 0); await link.close(); },
  '1.4: held, and then it does not say so: nothing is done, and it is let go': async () => {
    const x = ours('1.4.0'), { link, c } = await talk(x.port), { app } = x.f; let asked = 0; app.lose = (q, w) => w === 'out' && asked > 0 && q.type === 1; app.then = q => { if (q.type === 0x61) asked++; }; await no(() => hold(c), 'silent'); assert.ok(app.held <= Date.now()); app.lose = () => false; assert.equal((await c.info()).held, 0); await link.close(); assert.equal(x.lines, 0);
  },
  'in its safe mode 1.4 can be held, and says that it is in it': async () => { const x = ours('1.4.0'); Object.assign(x.f.app.info, { safe_mode: true, crashes: 4 }); assert.equal((await held(x.port)).safe, true); },
  'a frame that does not know its settings: they are not made up': async () => { for (const fw of ['1.5.0', '1.4.0', '1.3.0']) { const x = ours(fw); x.f.app.info.settings_ok = false; const e = await held(x.port); assert.equal(e.settings, null); assert.equal(e.settings_gen, 0); } },
});
all('Q4 a frame is only taken when it has said itself that it holds still', cases);

all('Q4 the way into the loader', {
  'without evidence, and without somebody who has seen the picture stand still, no line is touched': async () => { const x = ours('1.4.0'); x.f.app.holds = true; x.f.app.draw(7); await no(() => new Flasher(x.port, A).open(), 'silent'); await no(() => new Installer(x.port, A).open({ expect: MAC }), 'silent'); assert.equal(x.lines, 0); assert.ok(x.f.app.info.busy && !x.f.loader); assert.equal(x.port.readable, null, 'the port is free again'); },
  'evidence that is too old': async () => { const x = ours('1.4.0'), running = await held(x.port, { seconds: 3 }); await wait(1100); await no(() => new Flasher(x.port, A).open({ running }), 'busy', /too long/); assert.equal(x.lines, 0); await no(() => new Flasher(x.port, A).open({ running: { ...running, until: undefined } }), 'busy'); assert.equal(x.lines, 0); },
  'the evidence is only good for one connection, and only for this frame': async () => {
    const x = ours('1.4.0'), running = await held(x.port), y = new Flasher(x.port, B); await y.open({ running }); await y.finish(); assert.equal(y.running, null); await x.port.open(); await x.port.close();
    const z = ours('1.4.0', {}, OTHER), e = await no(() => new Flasher(z.port, B).open({ running: { ...running, until: Infinity } }), 'wrong-frame', /another frame/); assert.equal(e.waiting, false); assert.ok(!z.f.touched && !z.f.loader && z.f.app);
  },
  'the panel is held in its reset before anything slow begins': async () => {
    const f = new SimFrame(MAC, IMAGE), port = new SimPort(f), command = f.command.bind(f), early = []; let read = 0; f.command = p => { if (!f.quiet && [0x0E, 0x13, 0x10].includes(p[1])) { const at = p.readUInt32LE(p[1] === 0x10 ? 20 : 8); early.push(at); read++; } return command(p); };
    const log = [], x = new Installer(port, A, l => log.push(l)); await x.open({ still: true }); assert.ok(early.every(at => at >= 0x8000 && at < 0x8C00) && read < 60, 'more than the table was read'); assert.ok(log.includes('The panel is held in its reset.')); await x.situation(); assert.ok(f.quiet); await x.finish(); assert.equal(f.regWrites, 1, 'one other register, before the start');
  },
  'a pin that cannot be held: nothing is written, and the frame starts again': async () => {
    const f = new SimFrame(MAC, IMAGE), log = [], { boots } = f; f.stuckPin = true; const x = new Installer(new SimPort(f), A, l => log.push(l)), e = await no(() => x.open({ still: true }), 'panel', /stays at rest/); assert.deepEqual([e.changed, e.waiting, f.loader, f.touched, f.boots - boots], [false, false, false, false, 1]); assert.ok(!log.includes('The panel is held in its reset.'));
  },
  'a frame that waits in its loader already is found there, and can be left there': async () => {
    const x = ours('1.4.0'); x.f.loader = true; const y = new Flasher(x.port, A), met = []; y.met = m => met.push(m); await y.open(); assert.equal(x.lines, 0); assert.deepEqual(met, [MAC]); assert.ok(x.f.quiet); await y.leave(); assert.ok(x.f.loader && x.f.quiet); assert.equal(x.lines, 0); assert.equal(x.port.readable, null);
    const z = new Flasher(x.port, A); await z.open(); assert.equal(await z.finish(), true); assert.ok(!x.f.loader && x.f.app); await y.leave(); assert.equal(await z.finish(), true, 'twice does no harm');
  },
  'another frame than the one chosen before is let go, untouched': async () => { const f = new SimFrame(OTHER, IMAGE), port = new SimPort(f), x = new Installer(port, A), met = []; x.met = m => met.push(m); const e = await no(() => x.open({ expect: MAC, still: true }), 'wrong-frame', new RegExp(`${OTHER}.*${MAC}`)); assert.deepEqual([e.changed, e.waiting, f.loader, f.touched], [false, false, false, false]); assert.deepEqual(met, [OTHER]); assert.equal(f.regWrites, 1, 'one other register, before the start'); },
  'another chip, and one with too little memory': async () => {
    const f = new SimFrame(MAC, IMAGE, { chip: 's2' }); await no(() => new Installer(new SimPort(f), A).open({ still: true }), 'not-a-frame'); assert.ok(!f.touched && !f.regWrites); const g = new SimFrame(MAC, IMAGE), { register } = g; g.register = a => (a === 0x60002058 ? 0x001620C2 : register.call(g, a)); await no(() => new Installer(new SimPort(g), A).open({ still: true }), 'not-a-frame', /memory is too small/);
  },
  'a memory that is divided in another way: its pins are left alone too, and nothing is offered': async () => { const b = Buffer.from(IMAGE); b[0x8010] ^= 1; const f = new SimFrame(MAC, IMAGE); f.flash.b = b; const x = new Installer(new SimPort(f), A); await x.open({ still: true }); assert.deepEqual(f.regs, {}); const s = await x.situation(); assert.deepEqual([s.state, s.actions], ['unknown', []]); await x.finish(); },
  'the port is in use, or gone': async () => { const x = ours('1.4.0'); await x.port.open(); await no(() => new Flasher(x.port, A).open({ still: true }), 'in-use'); await x.port.close(); x.port.unplug(); await no(() => new Flasher(x.port, A).open({ still: true }), 'in-use'); assert.equal(x.lines, 0); },
});

// ---------- the watchdog ----------
/** The memory of a frame whose original software divides it in another way: nobody knows it here. */
const strange = () => { const b = Buffer.from(IMAGE); b[0x8010] ^= 1; return b; };
const isRegister = p => p[1] === 0x09 || p[1] === 0x0A, isDog = p => isRegister(p) && [0x60008090, 0x60008094, 0x600080A4, 0x600080A8].includes(p.readUInt32LE(8));
/** These questions about registers of the chip get no answer. 'out': the chip has done what they say. 'in': it has never heard of them. -> what was asked */
function lossy(f, which, how, about = isRegister) { const { command } = f, seen = []; f.command = p => { if (!about(p)) return command.call(f, p); const lost = which.includes(seen.length); seen.push((p[1] === 9 ? 'write ' : 'read ') + p.readUInt32LE(8).toString(16)); const out = lost && how === 'in' ? [] : command.call(f, p); return lost ? [] : out; }; return seen; }
/** 12 minutes of the watchdog take `ms` here, of its own time, and the library feeds it accordingly more often. Only not while it opens the frame: on a real one that takes a few seconds, and the timer comes for the first time after 30. */
const hurry = (f, x, ms = 2400) => { const { open } = x; x.open = async how => { x.asks++; try { return await open.call(x, how); } finally { x.asks--; } }; f.dog.still(); f.dog.speed = 720000 / ms; x.pulse = ms / 24; return x; };
const fromHalf = async (f, x) => { await f.dog.pass(1300); assert.ok(f.loader && !f.bitten, 'it has left its loader too soon'); return x; };
/** So many ms later, by the clocks of the computer. */
const later = (x, ms) => { const { fed, last } = x; Object.assign(x, { fed: () => fed() + ms, last: () => last() + ms }); };
/** What gets no answer here never gets one, and the library need not wait 3 s for it. An answer that is only late, because the computer does other things too, is waited for as long as on a real frame. */
const deaf = (x, port) => { const t = x.loader.transport, { _data } = t; t._data = ms => _data.call(t, port.silent ? 20 : ms); };
all('no frame is restarted in the middle of a job, and none stays in its loader for good: the watchdog of the chip, which a reset over USB does not touch', {
  'version 1.4 has it running: the frame waits for its person for longer than 12 minutes, and then the job goes on': async () => {
    const x = ours('1.4.0'), y = hurry(x.f, new Installer(x.port, B)); await y.open({ running: await held(x.port) }); await x.f.dog.pass(4000); assert.equal(x.f.bitten, 0, 'restarted by itself'); assert.equal((await y.situation()).state, 'shoebox'); await y.update(); await y.finish(); assert.equal(x.f.app.info.fw, '1.5.1');
  },
  'version 1.4 has it running, and the job itself takes longer than 12 minutes': async () => {
    const x = ours('1.4.0'), y = hurry(x.f, new Installer(x.port, B)), { command } = x.f; let slow = 0; x.f.command = p => { slow = p[1] === 0x13 && p.readUInt32LE(12) > 1e6 ? 250 : 0; return command.call(x.f, p); }; x.port.pace = () => slow;
    await y.open({ running: await held(x.port) }); const from = x.f.dog.now; assert.ok(Buffer.from(await y.backup()).equals(x.f.flash.b)); assert.ok(x.f.dog.now - from > 3000, 'too quick to show anything'); assert.equal(x.f.bitten, 0, 'restarted in the middle of it'); await y.finish();
  },
  // The original software may never have switched it on. On battery nothing else would ever end this
  'the cable comes out, or the computer goes to sleep: 12 minutes later the frame starts by itself, whatever was on it': async () => {
    for (const f of [new SimFrame(MAC, IMAGE), new SimFrame(MAC, ourImage(MAC, { fw: '1.3.0', both: true })), new SimFrame(MAC, ourImage(MAC, { both: true }))]) {
      const port = new SimPort(f), y = hurry(f, new Installer(port, A)); await y.open({ still: true }); const { boots } = f; port.unplug(); await fromHalf(f); await f.dog.pass(1500); assert.deepEqual([f.loader, f.bitten, f.boots - boots], [false, 1, 1]); assert.equal(f.dog.seconds > 0, f.app?.version > 1003); await y.finish();
    }
  },
  'a frame that is left in its loader: the time counts from the last visit': async () => {
    const f = new SimFrame(MAC, IMAGE), port = new SimPort(f); for (let i = 0; i < 4; i++) { const y = hurry(f, new Flasher(port, A)); await y.open(i ? {} : { still: true }); if (i & 1) await y.records(); await y.leave(); await fromHalf(f); } await f.dog.pass(1500); assert.deepEqual([f.loader, f.bitten], [false, 1]);
  },
  'a frame that was told to start: it runs on with 5 s, and is never switched off. What starts sets it anew': async () => {
    for (const f of [new SimFrame(MAC, IMAGE), new SimFrame(MAC, ourImage(MAC, { both: true }))]) for (const how of [{ still: true }, {}]) {
      const y = hurry(f, new Installer(new SimPort(f), A)); if (!how.still) f.loader = true; await y.open(how); const { boot } = f; let left; f.boot = function () { left = this.dog.seconds; boot.call(this); }; assert.ok(await y.finish()); f.boot = boot; assert.equal(Math.round(left), 5, 'its time when it was told to start'); assert.deepEqual([f.loader, f.bitten, Math.round(f.dog.seconds)], [false, 0, f.app ? 720 : 0]);
    }
  },
  'it is 12 minutes with every clock that a program can have chosen, and whatever the fuses of the chip say': async () => {
    for (const clock of [0, 1, 2]) for (const delay of [0, 1, 2, 3]) { const f = new SimFrame(MAC, IMAGE), y = new Flasher(new SimPort(f), A); Object.assign(f.dog, { clock, delay }); await y.open({ still: true }); assert.ok(Math.abs(f.dog.seconds - 720) < 1, `clock ${clock}, delay ${delay}: ${f.dog.seconds} s`); assert.notEqual(f.dog.key, 0x50D83AA1, 'its registers are locked again'); await y.finish(); }
  },
  'it does not take what is written to it: then there is no job, and the frame is started': async () => {
    for (const fw of ['1.4.0', '1.3.0']) for (const takes of [(at, v) => (at === 0x60008094 ? v & 0xFFFF : v), (at, v) => (v ? v ^ 1 << 12 : v)]) {
      const { f, port } = ours(fw), { boots } = f, running = await held(port), y = new Flasher(port, B); f.dog.still(); f.dog.takes = takes; const e = await no(() => y.open({ running }), 'guard', /starts again by itself/); assert.deepEqual([e.changed, e.waiting, f.loader, f.touched, f.boots - boots], [false, false, false, false, 1]);
    }
  },
  'a short limit, as the bench sets it: a job that never pauses is in time, too': async () => {
    const f = new SimFrame(MAC, IMAGE), port = new SimPort(f), y = new Flasher(port, A); y.limit = 4; f.dog.still(); await y.open({ still: true }); port.pace = () => 60; for (const end = f.dog.now + 7000; f.dog.now < end;) await y.sum(0, 0x8000); assert.deepEqual([f.loader, f.bitten], [true, 0]); await y.finish();
  },
  'another chip is left alone. Every ESP32-C3 gets its 12 minutes, whatever is on it, and 5 s when it is told to start': async () => {
    const f = new SimFrame(MAC, IMAGE, { chip: 's2' }), was = [f.dog.set, f.dog.time]; await new Installer(new SimPort(f), A).open({ still: true }).catch(() => {}); assert.deepEqual([f.dog.set, f.dog.time, f.regWrites], [...was, 0]);
    const g = new SimFrame(MAC, IMAGE), x = new Installer(new SimPort(g), A), { boot } = g; let left; g.flash.b = strange(); await x.open({ still: true }); assert.ok(Math.abs(g.dog.seconds - 720) < 1 && !g.quiet, 'its pins are left alone'); g.boot = function () { left = this.dog.seconds; boot.call(this); }; await x.finish(); assert.equal(Math.round(left), 5);
  },
  // The page says to everybody who leaves a frame waiting that it starts again by itself. The person closes the page, or the cable stays out
  'the frame is left waiting before anybody knows what is on it: 12 minutes later it starts by itself': async () => {
    const blankOnce = f => { const { command } = f; let n = 0; f.command = p => { const at = p.length > 15 && p.readUInt32LE(8), table = [0x13, 0x0E].includes(p[1]) && at >= 0x8000 && at < 0x9000; if (!table || n++ > 48) return command.call(f, p); const keep = Buffer.from(f.flash.b.subarray(0x8000, 0x9000)); f.flash.b.fill(0xFF, 0x8000, 0x9000); try { return command.call(f, p); } finally { keep.copy(f.flash.b, 0x8000); } }; };
    const outAt = op => (f, port) => { const { command } = f; let done = false; f.command = p => { if (p[1] !== op || done) return command.call(f, p); done = true; setTimeout(() => port.unplug(), 0); return []; }; };
    const cases = { 'an unknown layout': f => { f.flash.b = strange(); }, 'its table reads blank for a while': blankOnce, 'the cable comes out before the memory is set up': outAt(0x0D), 'the same, a moment later': outAt(0x0B), 'the cable comes out while the table is read': outAt(0x13), 'its memory is too small': f => { const { register } = f; f.register = a => (a === 0x60002058 ? 0x001620C2 : register.call(f, a)); f.stuck = true; }, 'it is another frame': f => { f.other = f.stuck = true; } };
    await Promise.all(Object.entries(cases).map(async ([what, change]) => {
      const f = new SimFrame(MAC, IMAGE), port = new SimPort(f), y = hurry(f, new Installer(port, A)), { boots } = f, { setSignals } = port; change(f, port); y.met = () => { deaf(y, port); if (f.stuck) port.setSignals = async () => { throw new DOMException('gone', 'NetworkError'); }; };      // stuck: and it cannot be told to start
      await y.open({ still: true, ...(f.other && { expect: OTHER }) }).catch(() => {}); port.setSignals = setSignals; clearInterval(y.timer); await y.feeding; y.timer = undefined; await f.dog.pass(3800); assert.deepEqual([f.loader, f.bitten, f.boots - boots], [false, 1, 1], what);
    }));
  },
  'the lines of the port fail when it is told to start: 5 s later it does so by itself': async () => {
    const f = new SimFrame(MAC, IMAGE), port = new SimPort(f), y = hurry(f, new Installer(port, A)); await y.open({ still: true }); port.setSignals = async () => { throw new DOMException('gone', 'NetworkError'); }; assert.equal(await y.finish(), false); assert.deepEqual([f.loader, Math.round(f.dog.seconds), y.waiting, y.leash], [true, 5, false, 5]); await f.dog.pass(100); assert.deepEqual([f.loader, f.bitten], [false, 1]);
  },
  // The lid of the computer was closed, in the middle of a job or while the page waited for its person, and then everything goes on where it stood
  'the computer was asleep for longer than that: the frame runs, and draws, and no line of it is touched any more': async () => {
    const x = ours('1.3.0'), y = new Installer(x.port, B); y.limit = 2; x.f.dog.still(); await y.open({ still: true }); clearInterval(y.timer); await y.feeding; await x.f.dog.pass(2700); assert.deepEqual([x.f.loader, x.f.bitten], [false, 1]); x.f.app.holds = true; x.f.app.draw(7); const { lines } = x; deaf(y, x.port);
    const e = await no(() => y._job(() => y._ask(() => y.readMac())), 'gone', /asleep.*started by itself/); assert.equal(e.changed, false); assert.equal(await y.finish(), false, 'nobody has told it to start'); assert.equal(y.waiting, false); assert.equal(x.lines, lines, 'restarted while it draws'); assert.ok(x.f.app.info.busy && !x.port.readable);
  },
  // The slow clock of the chip is not exact: on the real frame 40 s were 38. lost: from now on no answer about its registers arrives, or only none about this one: then the loader says all the same that it is there
  'the computer was asleep for 500, 600 or 700 s, and the clock of the chip is 7 % fast: only an answer says that the frame is in its loader still': async () => {
    for (const [secs, lost] of [[300], [500], [600], [700], ...[500, 600].flatMap(s => [[s, isRegister], [s, p => isDog(p) && p.readUInt32LE(8) === 0x60008090]])]) {
      const x = ours('1.3.0'), { f } = x, y = new Installer(x.port, B), sleeps = s => { f.dog.own += s * 1000; later(y, s * 1000); return f.dog.pass(5); }, what = `${secs} s${lost ? ', and answers are lost' : ''}`; f.dog.still(); f.dog.speed = 1.07; await y.open({ still: true }); const { boots } = f;
      await sleeps(secs); const runs = secs > 673; assert.equal(f.loader, !runs, what); if (runs) { f.app.holds = true; f.app.draw(7); } if (lost) lossy(f, Array.from({ length: 1000 }, (_, i) => i), 'out', lost); const { lines } = x; deaf(y, x.port);
      assert.equal(await y.finish(), !runs, what); assert.deepEqual([y.waiting, y.leash], runs ? [true, 720] : [false, lost ? 720 : 5], what); if (!runs) { assert.deepEqual([f.loader, f.bitten, f.boots - boots], [false, 0, 1], what); continue; }
      assert.equal(x.lines, lines, what + ': a line was touched'); assert.ok(f.app.info.busy, 'restarted while it draws');
    }
  },
  'only the clock of the computer was put forward: the frame says that it is still there, and is told to start': async () => {
    const x = ours('1.3.0'), y = new Installer(x.port, B); await y.open({ still: true }); later(y, 800000); const { boots } = x.f; assert.equal(await y.finish(), true); assert.deepEqual([x.f.loader, x.f.boots - boots], [false, 1]);
  },
  'the timer never comes between a question and its answer': async () => {
    const f = new SimFrame(MAC, IMAGE), port = new SimPort(f), y = new Installer(port, A); let fed = 0, k = 0; const { feed } = f.dog; f.dog.feed = function () { fed++; feed.call(this); }; port.pace = () => (++k % 7 ? 0 : k % 5); y.pulse = 2; await y.open({ still: true });
    const copy = await y.backup(); assert.ok(Buffer.from(copy).equals(IMAGE)); const want = await y.install(copy); for (let i = 0; i < 40; i++) { await wait(i % 7); assert.equal(await y.sum(0, 0x8000), createHash('md5').update(IMAGE.subarray(0, 0x8000)).digest('hex')); } assert.ok(fed > 100, `fed ${fed} times`); await y.finish(); assert.equal(f.app.info.build, want.build);
  },
});
// An error while it is being set says nothing about the watchdog: the command may have arrived all the same, or the one of the program still runs
all('an answer is lost while the watchdog is set or fed: it is never forgotten', {
  'one answer, or one question, is lost while it is being set, or while the panel is held: it is set all the same and never restarts the frame, the panel is held, and the log says so': async () => {
    const shelf = { '': IMAGE, '1.4.0': ourImage(MAC, { fw: '1.4.0', both: true }) }, open = async (fw, k, how) => {
      const f = new SimFrame(MAC, shelf[fw]), p = new SimPort(f), log = [], y = hurry(f, new Installer(p, B, l => log.push(l))), running = fw ? await held(p) : null, seen = lossy(f, [k], how); y.met = () => deaf(y, p);
      const e = await y.open(fw ? { running } : { still: true }).then(() => null, e => e); return { f, y, log, seen, e, truth: () => log.includes('If nobody asks it anything for 720 seconds, the frame starts by itself.') && Math.abs(f.dog.seconds - 720) < 1 };
    };
    for (const fw of ['', '1.4.0']) {
      const whole = await open(fw, -1), n = whole.seen.length, mine = q => /60008070|60008834|600080a?|600040|6000902c|6000457c/.test(q); assert.ok(whole.seen.filter(mine).length >= 20 && whole.truth(), whole.seen.join()); await whole.y.finish();
      for (let at = 0; at < 2 * n; at += 24) await Promise.all(Array.from({ length: Math.min(24, 2 * n - at) }, async (_, k) => { const i = at + k, x = await open(fw, i >> 1, i & 1 ? 'in' : 'out'), say = `${fw || 'the original'}, ${i & 1 ? 'question' : 'answer'} ${i >> 1} lost (${x.seen[i >> 1]}): `; if (x.e) { assert.ok(!mine(x.seen[i >> 1]), say + x.e.stack); assert.deepEqual([x.e.code, x.e.waiting, x.f.loader], ['cable', false, false], say); return x.y.finish(); }      // what the page has to know about the frame: then it is let go
 assert.ok(x.truth(), say + x.log.at(-1) + ', and it is set to ' + x.f.dog.seconds); assert.ok(x.f.quiet, say + 'the panel is not held'); await x.f.dog.pass(3600); assert.deepEqual([x.f.loader, x.f.bitten], [true, 0], say + 'restarted by itself'); await x.y.finish(); }));
    }
  },
  'every answer to the setting is lost: then nobody knows whether it runs, so there is no job, and the frame is started': async () => {
    for (const fw of ['1.4.0', '1.3.0']) for (const how of ['in', 'out']) {
      const { f, port } = ours(fw), { boots } = f, y = new Installer(port, B), running = await held(port); y.met = () => deaf(y, port); lossy(f, Array.from({ length: 1000 }, (_, i) => i), how, p => isDog(p) && p.readUInt32LE(8) === 0x60008090);
      const e = await no(() => y.open({ running }), 'guard', /starts again by itself/); assert.deepEqual([e.changed, e.waiting, f.loader, f.touched, f.bitten, f.boots - boots], [false, false, false, false, 0, 1], `${fw} ${how}`);
    }
  },
  'answers to feedings are lost, now and then: nothing stops because of that': async () => {
    const x = ours('1.4.0'), y = hurry(x.f, new Installer(x.port, B)); y.met = () => deaf(y, x.port); await y.open({ running: await held(x.port) }); const seen = lossy(x.f, [1, 5, 9, 14, 19, 24, 33, 42, 51, 60, 80, 100], 'out', isDog), copy = await y.backup(); assert.ok(Buffer.from(copy).equals(x.f.flash.b)); await x.f.dog.pass(4000); assert.deepEqual([x.f.loader, x.f.bitten], [true, 0]); assert.ok(seen.length > 40, `${seen.length} registers written`); await y.finish();
  },
  'one answer is lost when it gets its short time at the end: it has it all the same when the program begins': async () => {
    const f = new SimFrame(MAC, IMAGE), port = new SimPort(f), { boot } = f; let left; for (let k = 0, n = 1; k < n; k++) for (const how of ['out', 'in']) {
      const y = new Installer(port, A); y.met = () => deaf(y, port); await y.open({ still: true }); f.boot = function () { left = this.dog.seconds; boot.call(this); }; const { command } = f, seen = lossy(f, [k], how); await y.finish(); Object.assign(f, { boot, command }); n = seen.length; assert.equal(Math.round(left), 5, `${how} ${k} (${seen[k]})`); assert.ok(!f.loader); } },
});

// ---------- the cable ----------
/** From the k-th command to the loader on something else happens. */
const from = (f, k, what) => { const { command } = f; let n = 0; f.command = p => (++n > k ? what(p, n, q => command.call(f, q)) : command.call(f, p)); return () => n; };
test('B2 the cable comes out at any moment, and another frame is plugged in: that one is never touched, and the first one can go on', async t => {
  const start = async (P = A) => { const f = new SimFrame(MAC, IMAGE), port = new SimPort(f), x = new Installer(port, P); return { f, port, x }; }; let changed = 0;
  const [opened, total] = await timeless(async () => { const { f, x } = await start(), count = from(f, 0, (p, n, go) => go(p)); await x.open({ still: true }); const n = count(); await x.install(IMAGE); return [n, count()]; });
  for (let i = 0; i < 24; i++) await t.test('moment ' + i, () => timeless(async () => {
    const { f, port, x } = await start(), other = new SimFrame(OTHER, stockImage({ mac: OTHER, size: 24000 })), k = i < 6 ? 1 + i * Math.floor(opened / 6) : opened + Math.floor((i - 6) * (total - opened) / 18); from(f, k, () => { port.unplug(); port.plug(other); return []; });
    const e = await no(async () => { await x.open({ still: true }); await x.install(IMAGE); }, 'gone', /unplugged.*Plug it in again/); assert.ok(!other.touched && !other.regWrites && !other.loader); assert.equal(e.changed, f.touched); changed += e.changed; await x.finish();
    await no(() => new Installer(port, A).open({ expect: MAC, still: true }), 'wrong-frame'); assert.ok(!other.touched && !other.loader); port.unplug(); delete f.command; f.signals({ dtr: true, rts: true }); port.plug(f); const y = new Installer(port, A); await y.open({ expect: MAC, still: true }); await y.install(IMAGE); await y.finish(); assert.equal(f.app.info.fw, '1.5.0');
  }));
  assert.ok(changed > 5);
});
all('a bad cable: what does not agree with the sum of the chip is read again, and never believed', {
  'one byte is wrong on the way, now and then': async () => { const f = new SimFrame(MAC, IMAGE), { command } = f; let n = 0, bad = 0; f.command = p => { const r = command.call(f, p); if (p[1] === 0x0E && ++n % 40000 === 77) { r[20] ^= 1; bad++; } return r; }; const x = new Installer(new SimPort(f), A); await x.open({ still: true }); let top = 0; const copy = await x.backup(p => { assert.ok(p >= top, `the progress goes back from ${top} to ${p}`); top = p; }); assert.ok(bad > 0 && Buffer.from(copy).equals(IMAGE)); await x.finish(); },
  'a sector that never arrives as it is': async () => { const f = new SimFrame(MAC, IMAGE), { command } = f; f.command = p => { const r = command.call(f, p); if (p[1] === 0x0E && p.readUInt32LE(8) === 0x9000) r[20] ^= 1; return r; }; const x = new Installer(new SimPort(f), A); await x.open({ still: true }); const e = await no(() => x.backup(), 'cable'); assert.deepEqual([e.changed, e.waiting], [false, true]); await x.finish(); },
  'the frame says nothing any more': async () => { const f = new SimFrame(MAC, IMAGE), x = new Installer(new SimPort(f), A); await x.open({ still: true }); f.command = () => []; await no(() => x.situation(), 'cable'); await x.finish(); },
  'what was written is not what was meant': async () => { const f = new SimFrame(MAC, IMAGE), x = new Installer(new SimPort(f), A); await x.open({ still: true }); const { write } = f.flash; f.flash.write = function (at, data) { write.call(this, at, data); if (at === 0x4F000) this.b[at + 40] ^= 1; }; const e = await no(() => x.install(IMAGE), 'write', /check after writing/); assert.ok(e.changed); await x.finish(); },
});

// ---------- after a job ----------
all('after a job: only the frame itself can say what has become of it', {
  'the new version works, or the one before runs again, or it has not decided, or it has given up': async () => {
    const x = ours('1.4.0'), i = x.f.app.info, want = { slot: 1, build: i.build }, ask = async (w = want, ms = 20000) => { const r = await comesBack(async () => [x.port], { mac: MAC, want: w, ms }); await r.link?.close(); return r.how; };
    assert.equal(await ask(), 'ok'); assert.equal(await ask({ ...want, build: '0123456789' }), 'back'); assert.equal(await ask({ ...want, slot: 0 }), 'back'); assert.equal(await ask(null), 'ok'); i.update = 'trial'; assert.equal(await ask(want, 4000), 'trial', 'it never came to a decision'); setTimeout(() => { i.update = 'confirmed'; }, 1200); assert.equal(await ask(), 'ok');
    i.safe_mode = true; assert.equal(await ask(), 'safe'); assert.equal(became({ ...i, safe_mode: false, update: 'trial' }, want), 'trial');
  },
  'the new version goes back: what it has said last on trial is not lost, for 1.4 does not know why': async () => {
    const x = ours('1.5.0'), i = x.f.app.info, want = { slot: 1, build: i.build }; Object.assign(i, { update: 'trial', settings_places: 3 }); setTimeout(() => { i.settings_places = 2; }, 1000); setTimeout(() => { Object.assign(i, { fw: '1.4.0', build: '0123456789', update: 'confirmed' }); delete i.settings_places; delete i.again_s; }, 3000);
    const r = await comesBack(async () => [x.port], { mac: MAC, want, ms: 20000 }); await r.link.close(); assert.deepEqual([r.how, r.info.fw, r.info.settings_places, r.tried.fw, r.tried.settings_places], ['back', '1.4.0', undefined, '1.5.0', 2]);
  },
  'it says nothing, or another frame does': async () => { const y = ours('1.4.0', {}, OTHER), f = new SimFrame(MAC, IMAGE), z = new SimPort(f); assert.deepEqual(await comesBack(async () => [y.port, z], { mac: MAC, ms: 3000 }), { how: 'silent' }); assert.equal(y.port.readable, null); assert.equal(z.readable, null); assert.equal(y.lines, 0); assert.deepEqual(await comesBack(async () => [], { mac: MAC, ms: 600 }), { how: 'silent' }); },
  'the one that was meant is found among others': async () => { const x = ours('1.4.0'), y = ours('1.4.0', {}, OTHER), r = await comesBack(async () => [y.port, x.port], { mac: MAC, ms: 20000 }); assert.equal(r.how, 'ok'); assert.equal(r.info.mac, MAC); assert.equal(y.port.readable, null); assert.equal((await r.client.info()).mac, MAC); await r.link.close(); },
  'a version that does not work: the one before runs again, with everything it had': async () => {
    const f = installed(MAC, IMAGE, 3, { both: true }), port = new SimPort(f), bad = pkg('1.5.9 ' + DEAD, 9), was = says(f.flash), x = new Flasher(port, bad); await x.open({ running: await held(port) }); const want = await x.update(); await x.finish(); const r = await comesBack(async () => [port], { mac: MAC, want, ms: 20000 }); assert.equal(r.how, 'back'); await r.link.close();
    assert.deepEqual({ ...says(f.flash), info: 0, until: 0 }, { ...was, info: 0, until: 0 }); assert.equal(f.app.photos.length, 3); assert.equal(outcome(f.flash).at(-1).slot, was.slot); assert.ok(f.flash.b.subarray(SLOTS[want.slot], SLOTS[want.slot] + 0x1000).equals(Buffer.from(bad.files.x.subarray(0, 0x1000)))); assert.ok(USUAL);
  },
});
