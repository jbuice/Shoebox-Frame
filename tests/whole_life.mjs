// SPDX-License-Identifier: MIT
// The whole life of a frame in one flash image, with the real parts. The installer's library (web/src) works on the simulated chip in its loader; ESP-IDF's own functions choose the program that starts
// (fw/test/board/loader.h); the whole firmware runs on the simulated board with that very flash, so its trial, its first list and what it finds of the installer's note are real; the page's client sends
// photos and settings; then come an update, a version that does not work, and the way back to the original software. Between these parts nothing is handed over but the flash itself.
//   whole_life.mjs plain        one life without any accident, step by step
//   whole_life.mjs old13        the same for a frame that has version 1.3.0, installed by the library of 1.3.0; and at the end both programs are damaged
//   whole_life.mjs old14        ... version 1.4.0, installed by the library of 1.4.0
//   whole_life.mjs damage       would it be noticed? Each time something else is damaged on the way, and the life has to fail there
//   whole_life.mjs FROM-TO      lives by chance, one for each number: the owner does something, and in the middle of it the battery is taken out, the cable comes off, or the frame is reset
// NEW_BOARD, APP: the simulated board and the program for the frame. OLD13_BOARD, OLD13_APP, OLD13_SRC: the same of 1.3.0, and OLD14_... of 1.4.0. See whole_life.sh. LOG=1: everything that the frame says.
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { closeSync, existsSync, mkdtempSync, openSync, readFileSync, readSync, rmSync, statSync, writeFileSync, writeSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { SimFrame } from '../web/test/helpers/frame.mjs';
import { CFG, MAC, S, SLOTS, entry, place, stockImage, validProgram } from '../web/test/helpers/sim.mjs';

// ---- one clock for both worlds: the time of this program is the time of the simulated frame. Nobody waits for real ----
const timers = new Map(); let now = Date.UTC(2027, 0, 4, 9), ids = 0, busy = 0;
globalThis.setTimeout = (f, ms = 0, ...a) => { timers.set(++ids, { at: now + Math.max(0, +ms || 0), f, a }); return ids; };
globalThis.clearTimeout = id => { timers.delete(id); }; Date.now = () => now;
crypto.subtle.digest = async (_, b) => { const h = createHash('sha256').update(b).digest(); return h.buffer.slice(h.byteOffset, h.byteOffset + 32); };      // the original one is done by another thread, in real time
const sleep = ms => new Promise(r => setTimeout(r, ms));
/** Something that another program does: the simulated time waits for it. */
const real = async p => { busy++; try { return await p; } finally { busy--; } };
/** Everything that can go on without time passing has gone on. */
const settle = async () => { do for (let i = 0; i < 3; i++) await new Promise(r => setImmediate(r)); while (busy); };
async function live(job) {
  let end; job.then(v => { end = { v }; }, e => { end = { e }; });
  for (;;) {
    await settle(); if (end) break; let next = null; for (const [id, t] of timers) if (!next || t.at < next.at) next = { id, ...t };
    if (!next) throw new Error('nobody waits for anything any more'); if (next.at > now) await frame.pass(next.at - now); else { timers.delete(next.id); next.f(...next.a); }
  }
  if (end.e) throw end.e; return end.v;
}
let dice = 1; Math.random = () => { dice = dice + 0x6D2B79F5 | 0; let x = Math.imul(dice ^ dice >>> 15, 1 | dice); x = x + Math.imul(x ^ x >>> 7, 61 | x) ^ x; return ((x ^ x >>> 14) >>> 0) / 2 ** 32; };      // the same life again for the same number
const chance = p => Math.random() < p, soon = () => (chance(0.6) ? below(1500) : below(12000)),      // a new version decides within the first second
  below = n => Math.floor(Math.random() * n), one = list => list[below(list.length)];

const { SerialLink } = await import('../web/src/link.js'), { crc32 } = await import('../web/src/protocol.js'), { comesBack, enter: intoLoader } = await import('../web/src/approach.js');
const { Flasher } = await import('../web/src/flasher.js'), { Installer } = await import('../web/src/installer.js');

// ---- the programs ----
/** The program for the frame with another version number: another build, still a sound image. */
function renamed(app, version) {
  const b = Buffer.from(app); b.fill(0, 48, 80); b.write(version, 48); createHash('sha256').update(version).digest().copy(b, 176);
  let o = 24, x = 0xEF; for (let i = 0; i < b[1]; i++) { const n = b.readUInt32LE(o + 4); for (o += 8; n && o < b.length;) { for (let k = 0; k < n; k++) x ^= b[o + k]; o += n; break; } }
  const end = (o + 16) & ~15; b[end - 1] = x; createHash('sha256').update(b.subarray(0, end)).digest().copy(b, end); return b;
}
const versionOf = b => validProgram(Buffer.concat([b, Buffer.alloc(96, 0xFF)]))?.version, pack = b => ({ manifest: { version: versionOf(b), app: { file: 'app' } }, files: { app: new Uint8Array(b) } });
const { NEW_BOARD: BOARD, APP } = process.env, app = readFileSync(APP), OURS = process.env.VERSION, NEXT = OURS.replace(/\d+$/, n => +n + 1), DEAD = NEXT + '-dead';
const PROGRAM = Object.fromEntries([OURS, NEXT, DEAD].map(v => [v, v === versionOf(app) ? app : renamed(app, v)]));
/** The older versions that this frame can have, and the board that plays each of them. */
const OLD = Object.fromEntries(['13', '14'].filter(k => process.env[`OLD${k}_BOARD`]).map(k => { const [board, file, src] = ['BOARD', 'APP', 'SRC'].map(x => process.env[`OLD${k}_${x}`]), app = readFileSync(file); return [k, { board, app, src, version: versionOf(app) }]; }));
const player = v => (v in PROGRAM ? BOARD : Object.values(OLD).find(o => o.version === v)?.board);

// ---- the frame ----
const dir = mkdtempSync(tmpdir() + '/picpak-'); process.on('exit', () => rmSync(dir, { recursive: true, force: true }));
const FLASH = 0x1000000, log = []; let quiet = false; const say = s => { log.push(s); if (!quiet) console.log('  ' + s); };
class Chip extends SimFrame { boot() { this.loader = false; this.regs = {}; this.starts = false; this.app = null; this.go = true; } }      // what starts then is decided elsewhere
const lostPort = () => new DOMException('The device has been lost.', 'NetworkError');
/** A frame at a USB port, as Web Serial sees it. who: 'loader' (the one in the chip), 'original', 'shoebox', 'nothing' (no program can start), 'off'. */
class Frame extends EventTarget {
  constructor(image) { super(); this.chip = new Chip(MAC, image); this.world = `${dir}/world`; rmSync(this.world, { force: true }); this.who = 'off'; this.readable = this.writable = null; this.text = ''; this.seen = 0; }
  get flash() { return this.chip.flash; }
  _file(write) { const fd = openSync(this.world, write ? 'r+' : 'r'), at = statSync(this.world).size - FLASH; try { assert.equal((write ? writeSync : readSync)(fd, this.flash.b, 0, FLASH, at), FLASH); } finally { closeSync(fd); } }
  /** The program for this computer that plays the one on the frame. The first request that it answers, or null: the loader has chosen another one. */
  async _run(file, start) {
    const p = this.p = spawn(file, process.env.LOG ? ['-v'] : [], { env: { ...process.env, WORLD: this.world, START: start }, stdio: ['pipe', 'pipe', 'pipe'] }); this.in = Buffer.alloc(0); this.waits = null; this.said = '';
    p.stdin.on('error', () => {}); p.stderr.on('data', t => { this.said = (this.said + t).slice(-20000); if (process.env.LOG) process.stdout.write(t); });
    p.stdout.on('data', d => { this.in = Buffer.concat([this.in, d]); const n = this.in.length >= 16 ? 16 + this.in.readUInt32LE(12) : Infinity; if (this.in.length >= n) { const a = { time: Number(this.in.readBigUInt64LE(0)), value: this.in.readUInt32LE(8), bytes: this.in.subarray(16, n) }; this.in = this.in.subarray(n); this.waits(a); } });
    this.over = new Promise(r => p.on('close', code => { this.p = null; this.waits?.(null); r(code); })); return this.ask('s');
  }
  async ask(op, a = 0, b = 0, data) {
    if (!this.p) return null; const h = Buffer.alloc(9); h.write(op); h.writeUInt32LE(Math.min(a, 0xFFFFFFFF), 1); h.writeUInt32LE(b, 5);
    return real(new Promise(r => { this.waits = a => { this.waits = null; r(a); }; this.p.stdin.write(data ? Buffer.concat([h, data]) : h); }));
  }
  /** The chip starts: 'power', 'reset', or 'chosen': the loader has just made its choice, and this file can play it. */
  async start(how = 'reset', file = BOARD) {
    if (!existsSync(this.world)) { await this._run(BOARD, ''); await real(this.over); }
    if (how !== 'chosen') { this._file(true); const { steps } = this.flash; writeFileSync(this.world + '.erased', new Uint32Array(steps.slice(this.seen).filter(x => x[0] === 'erase').map(x => x[1] / S))); this.seen = steps.length; }
    this.chip.loader = this.chip.go = false; const a = await this._run(file, how);
    if (a) { this.who = 'shoebox'; this.zero = now - a.time / 1000; this.no = 0; return; } await this._ended();
  }
  /** The board's program has ended by itself: another one starts, or something has happened that must never happen. */
  async _ended() {
    const code = await real(this.over); this._gone(); if (code !== 3) throw new Error('the simulated board: ' + (this.said.match(/THE SIMULATED BOARD.*/)?.[0] || `exit code ${code}: ${this.said.slice(-300)}`)); this._file(false);
    const half = +this.said.match(/has chosen half (-?\d+) at \d+\n$/)[1], p = half < 0 ? null : validProgram(this.flash.b.subarray(SLOTS[half], SLOTS[half] + 0x180000));
    if (p?.project === 'picpak_family') { const file = player(p.version); assert.ok(file, `version ${p.version} starts, and nobody can play it`); return this.start('chosen', file); } this.who = p ? 'original' : 'nothing';
  }
  /** Into the loader in the chip: whatever the program is doing ends now. */
  async _stop() { if (!this.p) return; this.p.stdin.end(); const code = await real(this.over); if (code) throw new Error('the simulated board: ' + this.said.slice(-300)); this._file(false); }
  _gone() { if (!this.readable) return; this.readable = this.writable = null; try { this.ctl.error(lostPort()); } catch { /* closed */ } }
  /** At most so many ms pass, or until the frame says something. */
  async pass(ms) {
    if (!this.p) { now += ms; return; } const listens = this.readable && this.no, a = await this.ask(listens ? 'r' : 's', Math.ceil(ms * 1000), this.no); if (!a) return this._ended();
    now = Math.max(now, this.zero + a.time / 1000); if (listens && !a.value) this._gone(); else if (a.bytes.length) { this.text += a.bytes.toString('latin1'); this.ctl.enqueue(Uint8Array.from(a.bytes)); }
  }
  // Web Serial
  getInfo() { return { usbVendorId: 0x303A, usbProductId: 0x1001 }; }
  async open() {
    if (this.readable) throw new DOMException('The port is already open.', 'InvalidStateError'); if (this.who === 'shoebox') { this.no = (await this.ask('p'))?.value; if (!this.no) throw new DOMException('Failed to open serial port.', 'NetworkError'); }
    if (this.who === 'off' || this.out) throw new DOMException('Failed to open serial port.', 'NetworkError'); this.readable = new ReadableStream({ start: c => { this.ctl = c; } });
    const mine = this.writable = new WritableStream({ write: async b => {
      if (this.writable !== mine) throw lostPort(); if (['original', 'nothing'].includes(this.who)) return; if (this.who === 'shoebox') { if (!(await this.ask('w', b.length, this.no, Buffer.from(b)))?.value) this._gone(); return; }
      const out = this.chip.handle(b); if (this.flash.left < 0) { this.who = 'off'; this._gone(); throw lostPort(); } if (out.length) this.ctl.enqueue(Uint8Array.from(out)); } });
  }
  async close() { this.readable = this.writable = null; }
  async setSignals({ dataTerminalReady: dtr, requestToSend: rts }) {
    if (this.who === 'off') throw lostPort(); const was = this.chip.loader; this.chip.signals({ dtr, rts }); if (this.chip.loader && !was) { await this._stop(); this.who = 'loader'; } else if (this.chip.go) await this.start();
  }
  // What people do with it
  /** The battery is taken out and put in again, whatever is going on. */
  async cut() { this._gone(); if (this.p) await this._stop(); this.flash.left = Infinity; await this.start('power'); }
  /** What the simulated board is told, and always answers at once. False: nothing of ours runs there, so nobody has heard it */
  async tell(op, a, b) { if (!this.p) return false; if (!await this.ask(op, a, b)) throw new Error(`the simulated board does not answer "${op}"`); return true; }
  /** ... or in so many ms, while the program runs. what: 5 = the battery, 6 = a reset by the USB lines */
  async later(ms, what = 5) { return this.tell('x', ms * 1000, what); }
  async press() { await this.tell('k', 50000, 200000); await sleep(1500); }
  /** The cable. Without it time passes in large steps */
  async cable(there) { this.out = !there; this._gone(); await this.tell('c', there ? 1 : 0); if (there) { await sleep(500); await this.press(); } }
}
let frame;

// ---- what the owner knows, and so what has to be true ----
const life = {};      // photos: number -> { crc, title, taken, turns, id, there: true | false | undefined = nobody knows }; settings: all that may be in force
const FIRST = { interval: 86400, shuffle: 0, battery_mark: 1, name: '', daily_at: 480 };
function picture(n) { const b = new Uint8Array(30000); let x = n * 2654435761 >>> 0; for (let i = 0; i < b.length; i++) { x = Math.imul(x, 1664525) + 1013904223 >>> 0; b[i] = x >>> 24; } return b; }
const gone = e => ['gone', 'silent'].includes(e.code) || e.name === 'NetworkError';
/** The page, connected. Looks at everything that the frame says, and compares it with what was agreed. */
async function page(what) {
  const link = new SerialLink(frame); let c; for (let i = 0; ; i++) try { c = await link.open(); break; } catch (e) { if (i > 40) throw e; await sleep(500); }
  try {
    let i = await c.hello(8000); for (let k = 0; i.update === 'trial' || i.store === 'new'; k++) { assert.ok(k < 60, 'the trial has no end'); await sleep(500); i = await c.info(); } await looks(c, i); return await what(c, i);
  } finally { await link.close(); }
}
async function looks(c, i) {
  assert.deepEqual([i.safe_mode, i.store, i.settings_ok, i.update, i.lost], [false, 'ok', true, 'confirmed', false], 'the frame is not well: ' + JSON.stringify(i)); await c.setTime(new Date(now));
  for (const p of life.photos) if (p.there === undefined && p.ticket?.sent) { p.id = await c.arrived(p.ticket); p.there = !!p.id; p.ticket = null; }
  const list = await c.list(), all = life.photos.filter(p => p.there !== false);
  for (const p of all) { const on = list.filter(x => x.crc === p.crc); if (p.there === undefined) p.there = on.length > 0; assert.equal(on.length, p.there ? 1 : 0, `photo ${p.n} is on the frame ${on.length} times`); if (on[0]) assert.deepEqual([on[0].id, on[0].title, on[0].taken, on[0].turns], [p.id, p.title, p.taken, p.turns]); }
  const extra = list.filter(x => !life.photos.some(p => p.there && p.crc === x.crc)); assert.deepEqual(extra.map(x => x.title), [], 'photos that were deleted, or never sent, are in the list');
  const now_ = Object.fromEntries(Object.keys(FIRST).map(k => [k, i[k]])); assert.ok(life.settings.some(s => JSON.stringify(s) === JSON.stringify(now_)), `settings ${JSON.stringify(now_)} instead of ${JSON.stringify(life.settings)}`); life.settings = [now_];
  const p = one(all.filter(p => p.there)); if (p && chance(0.3)) assert.equal(crc32(await c.read(p.id)), p.crc, `photo ${p.n} has other dots than it was sent with`);
}
const DO = {
  async send(c) { const n = life.next++, data = picture(n), p = { n, crc: crc32(data), title: 'photo ' + n, taken: 1700000000 + n, turns: n % 4, there: undefined, ticket: c.ticket() }; life.photos.push(p); try { p.id = await c.upload(data, p); p.there = true; p.ticket = null; } catch (e) { if (!p.ticket.sent) p.there = false; throw e; } },
  async remove(c) { const p = one(life.photos.filter(p => p.there)); if (!p) return; p.there = undefined; await c.remove(p.id); p.there = false; },
  async clear(c) { for (const p of life.photos) if (p.there) p.there = undefined; await c.clear(); for (const p of life.photos) p.there = false; },
  async settings(c) { const s = { interval: one([3600, 7200, 86400]), shuffle: below(2), battery_mark: below(2), name: one(['Oma', 'Küche', 'Opa']), daily_at: below(1440) }; life.settings.push(s); await c.settings(s); life.settings = [s]; },
  async order(c) { const l = await c.list(); if (l.length > 1) await c.reorder(l.map(x => x.id).reverse()); },
  async show(c) { const p = one(life.photos.filter(p => p.there)); if (p) await c.show(p.id); else await c.showNext(); },
  async wait() { await sleep(1000 * below(40)); },
};

// ---- the installer page, and a person in front of it who does what it says ----
const pkg = v => pack(PROGRAM[v]);
/** Takes the frame into its loader, the way of both pages. It may be asleep for a moment. If it says nothing somebody has just looked at it, and its picture stands still. */
async function enter(Class, version) {
  const how = { expect: MAC, hello: 6000 }; for (let i = 0; ; i++) try { return await intoLoader(frame, () => new Class(frame, pkg(version)), how); } catch (e) { if (e.code === 'silent' && !how.still) how.still = true; else if (!['gone', 'in-use'].includes(e.code) || i > 40) throw e; else await sleep(500); }
}
/** Something goes wrong while the memory is being written: after so many steps, or at a certain place. Any of the remains is possible. */
function trouble() {
  const f = frame.flash, at = one([null, null, [0x49000, 0x2000], [CFG, 0x4000], [SLOTS[0], S], [SLOTS[1], S], [SLOTS[0] + 0x17F000, S], [SLOTS[1] + 0x17F000, S]]); f.torn = below(14); f.watch = null;
  if (!at) f.left = Math.floor(2 ** (Math.random() * 11)); else { let n = below(4); f.watch = (what, o) => { if (o >= at[0] && o < at[0] + at[1] && n-- === 0) f.left = 0; }; }
}
const calm = () => { frame.flash.left = Infinity; frame.flash.watch = null; }, PLACES = [['a start record', 0x49000, 0x4B000], ['the settings', CFG, 0x4F000], ['the receipt', 0x4F000, SLOTS[0]], ['the first sector of a program', SLOTS[0], SLOTS[0] + S], ['the first sector of a program', SLOTS[1], SLOTS[1] + S],
  ['a note', SLOTS[0] + 0x17F000, SLOTS[1]], ['a note', SLOTS[1] + 0x17F000, 0x350000], ['a program', SLOTS[0], 0x350000], ['photos', 0x350000, FLASH], ['the original settings', 0, 0x4C000]];
const often = {}, count = what => { often[what] = (often[what] || 0) + 1; }, cutAt = () => { const [what, at] = frame.flash.steps.at(-1), p = PLACES.find(([, a, b]) => at >= a && at < b)[0]; count(`cut while ${what === 'erase' ? 'erasing' : 'writing'} ${p}`); return `cut off at 0x${at.toString(16)}`; };
/** want: 'shoebox' (with this version) or 'original'. risk: how likely each try is cut off. */
async function installer(want, version = OURS, risk = 0) {
  for (let tries = 0; ; tries++) {
    assert.ok(tries < 40, `no end in sight: ${want}`); let f, s, act = '-'; const cut = chance(risk);
    try {
      f = await enter(Installer, version); s = await f.situation({ tried: life.silent }); const done = want === 'original' ? s.state === 'original' : s.state === 'shoebox' && s.running.version === version; if (done) { await f.finish(); await sleep(3000); return s; }
      const fits = s.actions.filter(a => (want === 'shoebox' && s.state === 'shoebox' ? a === 'update' : want === 'original' ? /^(restore|rescue|clearReceipt)$/.test(a) : !life.lost || !/^(install|restore|rescue)$/.test(a))); act = s.state === 'original' ? 'backup' : fits.length > 1 && chance(0.3) ? one(fits) : fits[0]; assert.ok(act, `${s.state}: nothing can be done (${s.actions})`);
      const image = life.copy; let made; if (cut) trouble();
      if (act === 'backup') { made = await f.backup(); assert.ok(Buffer.from(made).equals(frame.flash.b), 'the copy is not what is on the frame'); life.copy = made; made = await f.install(made, undefined, { loader: true }); act = 'backup, install'; }
      else if (act === 'install') made = await f.install(image, undefined, { loader: true }); else if (act === 'update') made = await f.update(undefined, image, { loader: true });
      else if (act === 'repair') made = await f.repair(undefined, { dead: !!life.silent, loader: true });
      else if (act === 'restore') await f.restore(image); else if (act === 'rescue') await f.rescue(image, undefined, { dead: true }); else if (act === 'clearReceipt') await f.clearReceipt(); else assert.equal(act, 'start');
      calm(); await f.finish(); say(`${s.state}: ${act}`); check();
      if (made && risk && chance(risk)) { const ms = soon(), cut = one([5, 5, 6]); if (await frame.later(ms, cut)) say(`... and ${ms} ms after the start the ${frame.who} software is cut off`); }
      if (made) { const r = await comesBack(async () => [frame], { mac: MAC, want: made, ms: 90000 }); if (r.link) await r.link.close(); say(`it comes back: ${r.how}`); count(`${act}: ${r.how}`); if (!risk) assert.equal(r.how, 'ok'); fresh(r.how, act, made); if (r.how === 'back' && risk) await sleep(5000); }
      else if (act === 'restore' || act === 'rescue') { assert.equal(frame.who, 'original'); assert.ok(frame.flash.b.equals(Buffer.from(image)), 'the frame is not as it was before the installation'); forget(); }
    } catch (e) {
      if (!cut && !(risk && gone(e)) && !['busy', 'trial', 'settings', 'store'].includes(e.code)) throw e; calm();
      if (frame.who === 'off') { say(`${s?.state}: ${act}, ${cutAt()}`); await frame.cut(); check(); } else { say(`${s?.state}: ${act}, ${e.message}`); try { await f?.finish(); } catch { /* gone */ } await sleep(60000); }
    }
    life.silent = frame.who === 'nothing';
  }
}
/** A new program is on the frame, so what does it know? After a first installation nothing. */
function fresh(how, act) { if (how !== 'back' && how !== 'silent' && /install|repair/.test(act)) forget(); }
function forget() { life.photos = []; life.settings = [FIRST]; }
/** Whatever happened: the loader and the table are untouched, and something that works has started. */
function check() {
  assert.ok(frame.flash.b.subarray(0, 0x9000).equals(life.start), 'the loader or the partition table is not the original one'); assert.ok(['original', 'shoebox'].includes(frame.who), `after that the frame runs: ${frame.who}`);
}
/** The photo page brings a new version. */
async function update(version, risk = 0) {
  const cut = chance(risk); let f; try {
    f = await enter(Flasher, version); if (cut) trouble(); const want = await f.update(); calm(); await f.finish(); check(); if (chance(risk)) await frame.later(soon(), one([5, 5, 6]));
    const r = await comesBack(async () => [frame], { mac: MAC, want, ms: 90000 }); if (r.link) await r.link.close(); say(`update to ${version} on the photo page: ${r.how}`); count(`photo page, update: ${r.how}`); return r.how;
  } catch (e) { if (!cut && !(risk && gone(e))) { await f?.finish(); throw e; } calm(); say(`update to ${version}, ${frame.who === 'off' ? cutAt() : e.message}`); if (frame.who === 'off') await frame.cut(); else await f?.finish(); check(); return 'cut'; }
}
/** Weeks on a shelf, without a cable. */
async function shelf(days, risk = 0) {
  await frame.cable(false); for (let d = 0; d < days; d++) { if (chance(risk)) await frame.later(below(3600000), 5); if (chance(0.3)) await frame.press(); await sleep(86400000 / 2); await sleep(86400000 / 2); if (frame.who !== 'shoebox') break; } say(`${days} days on battery`); await frame.cable(true);
}
/** A bit of our program is wrong, and the original starts. If the copy is lost as well, ours can only be written once more beside it. The list of photos from before is still in the memory then. */
async function broken(lost, version = OURS, risk = 0) {
  await frame._stop(); frame.flash.b[SLOTS[1 - SLOTS.findIndex(o => validProgram(frame.flash.b.subarray(o, o + 0x180000))?.project !== 'picpak_family')] + 0x9000] ^= 1; await frame.start('power'); assert.equal(frame.who, 'original', 'after that the original has to start');
  say(`Shoebox is damaged${lost ? ', and the copy is lost' : ''}`); count(lost ? 'damaged, the copy is lost' : 'damaged'); life.lost = lost; await installer('shoebox', version, risk); life.lost = false;
}
async function begin(image = stockImage({ size: 40000 })) { frame = new Frame(image); life.start = Buffer.from(frame.flash.b.subarray(0, 0x9000)); life.next = 1; life.copy = null; forget(); await frame.start('power'); }

// ---- the lives ----
/** The frame gets an older version by the library of that time; it still has the original in its other half, or, if `twice`, that version in both. */
const LIBRARY = {
  async 13({ src, app }) {
    const { Flasher } = await import(src + '/flasher.js'), bring = async run => { const f = new Flasher(frame, pack(app)); await f.open(MAC); try { return await run(f); } finally { await f.finish(); } };
    return { backup: () => bring(f => f.backup(() => {})), install: copy => bring(f => f.install(copy)),
      again: async () => { const running = await page(async (c, i) => ({ slot: +i.partition.slice(-1), build: i.build, confirmed: i.update === 'confirmed' })); await bring(f => f.update(undefined, running)); } };
  },
  async 14({ src, app }) {
    const { Installer } = await import(src + '/installer.js'), { hold } = await import(src + '/approach.js');
    const bring = async (run, running) => { const f = new Installer(frame, pack(app)); await f.open(running ? { expect: MAC, running } : { expect: MAC, still: true }); try { return await run(f); } finally { await f.finish(); } };
    return { backup: () => bring(f => f.backup()), install: copy => bring(f => f.install(copy, undefined, { loader: true })),
      again: async copy => { await sleep(60000); const running = await page(c => hold(c)); await bring(f => f.update(undefined, copy, { loader: true }), running); } };
  },
};
async function beginWith(k, twice) {
  const { backup, install, again } = await LIBRARY[k](OLD[k]);
  await begin(); life.copy = await backup(); await install(life.copy); await sleep(5000); assert.equal(frame.who, 'shoebox'); if (twice) { await again(life.copy); await sleep(5000); }
  await page(async (c, i) => { assert.equal(i.fw, OLD[k].version); if (k !== '13') assert.equal(i.other, twice ? 'shoebox' : 'original'); for (let k = 0; k < 5; k++) await DO.send(c); await DO.settings(c); await DO.remove(c); await DO.order(c); });
}
async function old(k) {
  const { version } = OLD[k]; await beginWith(k, false); say(`version ${version} is on the frame, with 4 photos and settings`); await shelf(2); await installer('shoebox'); await page(async (c, i) => { assert.deepEqual([i.fw, i.photos, i.other], [OURS, 4, 'shoebox']); await DO.send(c); await DO.settings(c); say(`version ${OURS} has the photos and the settings`); });
  await shelf(2); await page(async (c, i) => assert.equal(i.photos, 5)); await installer('original'); assert.ok(frame.flash.b.equals(Buffer.from(life.copy)), 'the original software is back, byte for byte'); say('the original software is back, byte for byte');
  await beginWith(k, true); say(`version ${version} is in both halves`); assert.equal(await update(OURS), 'ok'); await page(async (c, i) => { assert.deepEqual([i.fw, i.photos], [OURS, 4]); say('the photo page has brought the new version, the photos and the settings are there'); });
  // Both programs damaged: nothing starts any more. The loader in the chip is still there, and the owner's copy
  await frame.cut(); await frame.p.stdin.end(); await real(frame.over); frame._file(false); for (const o of SLOTS) frame.flash.b[o + 0x9000] ^= 1; await frame.start('power'); assert.equal(frame.who, 'nothing'); life.silent = true; say('both programs are damaged, nothing starts any more');
  await installer('original'); assert.ok(frame.flash.b.equals(Buffer.from(life.copy)), 'the original software is back, byte for byte'); say('the original software is back, byte for byte');
}
/** Would it be noticed? What is damaged after the update, and the words with which the life has to end. */
const DAMAGE = {
  'the start program': [f => { f[0x2345] ^= 1; }, /the loader or the partition table is not the original one/],
  'the notes of a photo': [f => { f.fill(0, 0x360000 + 30000, 0x368000); }, /photo \d+ is on the frame 0 times/],
  'the settings, by others that look right': [f => { for (let k = 0; k < 3; k++) place(k, entry(99, 2)).copy(f, CFG + k * S); }, /settings .* instead of/],
  'a photo that nobody has sent': [() => { life.photos.find(p => p.there).there = false; }, /photos that were deleted, or never sent, are in the list/],
  'the program itself': [f => { f[SLOTS[0] + 0x9000] ^= 1; f[SLOTS[1] + 0x9000] ^= 1; }, /after that the frame runs: nothing/],
};
async function damage() {
  for (const [what, [does, words]] of Object.entries(DAMAGE)) {
    await begin(); await installer('shoebox'); await page(async c => { for (let k = 0; k < 3; k++) await DO.send(c); await DO.settings(c); }); let e; try { const f = await enter(Installer, OURS); does(frame.flash.b); await f.finish(); check(); await sleep(3000); await page(async () => {}); } catch (x) { e = x; }
    assert.match(e?.message ?? 'nobody has noticed anything', words, what); say(`${what}: ${e.message.split('\n')[0]}`); if (frame.p) { frame.p.kill(); await real(frame.over); }
  }
}
async function plain() {
  await begin(); assert.equal(frame.who, 'original'); say('the original software starts'); const first = Buffer.from(frame.flash.b);
  await installer('shoebox'); assert.equal(frame.who, 'shoebox'); await page(async (c, i) => { assert.deepEqual([i.fw, i.photos, i.other, i.partition], [OURS, 0, 'original', 'ota_1']); for (let k = 0; k < 4; k++) await DO.send(c); await DO.settings(c); say('4 photos and the settings are on the frame'); });
  await page(async (c, i) => { assert.equal(i.photos, 4); await DO.remove(c); await DO.order(c); }); await shelf(5); await page(async (c, i) => { assert.equal(i.photos, 3); assert.ok(life.photos.some(p => p.id === i.shown), 'one of the photos is on the screen'); say('the photos have changed by themselves'); });
  await broken(true); await page(async (c, i) => { assert.deepEqual([i.fw, i.photos, i.other], [OURS, 0, 'original']); for (let k = 0; k < 3; k++) await DO.send(c); await DO.settings(c); say('Shoebox is there again without the copy, and it takes photos'); });
  let e = await update(NEXT).catch(e => e); assert.equal(e.code, 'other-half', 'the photo page must not replace the original'); say('the photo page leaves the update to the installer: ' + e.message); assert.equal(frame.who, 'shoebox', 'the frame has started again');
  await sleep(5000); await installer('shoebox', NEXT); await page(async (c, i) => { assert.deepEqual([i.fw, i.photos, i.other], [NEXT, 3, 'shoebox']); await DO.send(c); say(`version ${NEXT} has the photos and the settings`); });
  assert.equal(await update(DEAD), 'back'); await page(async (c, i) => { assert.deepEqual([i.fw, i.photos], [NEXT, 4]); say('a version that does not work: the one before is back, with everything'); });
  assert.equal(await update(OURS), 'ok'); await page(async (c, i) => { assert.equal(i.fw, OURS); await DO.clear(c); await DO.send(c); }); await shelf(2); await page(async (c, i) => assert.equal(i.photos, 1));
  await installer('original'); assert.equal(frame.who, 'original'); assert.ok(frame.flash.b.equals(first), 'the original software is back, byte for byte'); say('the original software is back, byte for byte');
}

/** What the original software does with its memory while it runs: its own settings, its own photos. */
function original() { const f = frame.flash.b; for (let i = 0; i < 3; i++) f[0xA000 + below(0x3F000)] = below(256); f.fill(below(256), 0x360000 + S * below(500), 0x360000 + S * 500); }
async function byChance(seed) {
  dice = Math.imul(seed, 2654435761); if (Object.keys(OLD).length && chance(0.4)) { const k = one(Object.keys(OLD)), what = `begins with ${OLD[k].version}`; await beginWith(k, chance(0.4)); say(what); count(what); } else await begin(); const risk = one([0.2, 0.4, 0.6]);
  for (let k = 0; k < 9; k++) {
    if (frame.who === 'original') { original(); await frame.start('power'); assert.equal(frame.who, 'original'); await installer('shoebox', one([OURS, OURS, NEXT]), risk); continue; }
    const what = one(['page', 'page', 'page', 'shelf', 'update', 'update', 'installer', 'restore', ...(SLOTS.some(o => validProgram(frame.flash.b.subarray(o, o + 0x180000))?.project === 'PicPak') ? ['broken'] : [])]);
    if (what === 'page') {
      const cut = chance(risk) ? below(one([300, 3000, 30000])) : 0; const did = []; try { await page(async c => { if (cut) await frame.later(cut, one([5, 5, 6])); for (let n = 1 + below(7); n--;) { const d = one(['send', 'send', 'send', 'remove', 'settings', 'order', 'show', 'wait', ...(chance(0.1) ? ['clear'] : [])]); did.push(d); await DO[d](c); } }); } catch (e) { if (!cut || !gone(e)) throw e; did.push('CUT OFF'); count('the page cut off'); }
      say('on the photo page: ' + did.join(', ')); await frame.later(0, 0); await sleep(3000);
    } else if (what === 'shelf') await shelf(1 + below(6), risk);
    else if (what === 'update') { let v = one([OURS, NEXT, DEAD]), r; try { r = await update(v, risk); } catch (e) { if (e.code !== 'other-half') throw e; await sleep(3000); r = 'not here'; if (v !== DEAD) await installer('shoebox', v, risk); } if (r === 'ok') assert.notEqual(v, DEAD); if (!risk && r !== 'not here') assert.equal(r, v === DEAD ? 'back' : 'ok'); await sleep(3000); }
    else if (what === 'broken') await broken(chance(0.6), one([OURS, NEXT]), risk);
    else if (what === 'installer') await installer('shoebox', one([OURS, NEXT]), risk); else await installer('original', OURS, risk);
    if (frame.who === 'shoebox') await page(async () => {});
  }
  await installer('original', OURS, risk); assert.equal(frame.who, 'original');
}

// ---- which of them ----
const [what = 'plain'] = process.argv.slice(2), began = performance.now(), m = /^(\d+)-(\d+)$/.exec(what); let bad = 0;
const job = async (name, run) => { log.length = 0; try { await live(run()); console.log(`${name}: ${(performance.now() - began) / 1000 | 0} s, ${frame.flash.steps.length} sectors erased or written in the loader`); } catch (e) { bad++; console.log(`FAIL ${name}: ${e.message}\n${m ? log.map(s => '  ' + s).join('\n') + '\n' : ''}${e.stack.split('\n').slice(1, 8).join('\n')}\n  ${frame?.said?.slice(-600)}`); } if (frame?.p) frame.p.kill(); timers.clear(); };
if (m) { quiet = !process.env.LOG && !process.env.SAY; for (let s = +m[1]; s <= +m[2]; s++) await job('life ' + s, () => byChance(s)); } else await job({ plain: 'one life without accidents', old13: 'a life that begins with version 1.3.0', old14: 'a life that begins with version 1.4.0', damage: 'what is damaged on the way is noticed' }[what], { plain, old13: () => old('13'), old14: () => old('14'), damage }[what]);
if (m) for (const k of Object.keys(often).sort()) console.log(`  ${k}: ${often[k]}`);
console.log(bad ? `NOT OK: ${bad}` : 'OK'); process.exitCode = bad ? 1 : 0;
