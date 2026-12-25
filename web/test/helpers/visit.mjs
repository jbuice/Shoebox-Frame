// SPDX-License-Identifier: MIT
// One visit of a page at a frame, from the first word to the end of finish(), in simulated time: whatever goes wrong meanwhile, an observer writes down what the frame would say about it. For the three leash*.test.mjs.
//   SRC=.../web/src/     the pages of another version. The way of 1.4.0 into the loader is until14()
import assert from 'node:assert/strict';
import { MAC, SLOTS, SimFlash, stockImage } from './sim.mjs';
import { SimFrame, ourImage } from './frame.mjs';
import { Clock, Wire } from './clock.mjs';

const SRC = process.env.SRC ? new URL(process.env.SRC.replace(/\/?$/, '/'), 'file://') : new URL('../../src/', import.meta.url);
export const { Flasher } = await import(SRC + 'flasher.js'), { SerialLink } = await import(SRC + 'link.js'), approach = await import(SRC + 'approach.js'), OLD = !approach.enter;
const { log } = console; console.log = (...a) => { if (!/^TRACE/.test(a[0])) log(...a); };      // esptool-js says there when a port is lost
/** The registers of the watchdog, and what is asked about them. */
export const SET = 0x60008090, TIME = 0x60008094, FEED = 0x600080A4, LOCK = 0x600080A8, CLOCK = 0x60008070, FUSES = 0x60008834, writes = p => p[1] === 0x09, isRegister = p => writes(p) || p[1] === 0x0A, about = p => (isRegister(p) ? p.readUInt32LE(8) : 0), isDog = p => [SET, TIME, FEED, LOCK, CLOCK, FUSES].includes(about(p));

/** The way of the pages until 1.4.0: the port was closed after the last answer of the frame, and opened again for the reset. */
export async function until14(port, make, { expect, still }) {
  const f = make(); if (still) { await f.open({ expect, still }); return f; } let running; const link = new SerialLink(port);
  try { const c = await link.open(); await c.hello(5000); running = await approach.hold(c); } finally { await link.close(); } await f.open({ expect, running }); return f;
}
export const enter = approach.enter || until14;

export const KINDS = ['original', '1.2.0', '1.3.0', '1.4.0', '1.5.0'], OWN = kind => kind > '1.4' && kind < '2'; const flashes = {};
/** A frame that runs. Its memory is shared by all of them: nothing in it matters here.
 *  marks: what has happened to it, [what, t in its time, so many ms were still allowed]. harm: what must never happen, and hurt: when that was. word: when somebody has said that its picture stands still. */
export function frame(clock, kind, { speed = 1, starts = () => {} } = {}) {
  if (!flashes[kind]) { flashes[kind] = new SimFlash(kind === 'original' ? stockImage({ size: 24000 }) : ourImage(MAC, { fw: kind, both: true })); flashes[kind].known = new Map(); }
  const f = new SimFrame(MAC, flashes[kind]), { signals, command, boot } = f, harm = why => { f.harm.push(`${kind}: ${why}`); f.hurt.push(clock.t); }; Object.assign(f, { kind, harm: [], hurt: [], marks: [], word: -Infinity }); f.dog.speed = speed; f.dog.count(); let calm = 0;
  const listens = () => { const { app } = f; f.quietAt = -Infinity; calm = 0; if (app) app.then = q => { if (q.type !== 1) return; calm = app.info.busy || app.info.pending ? 0 : calm + 1; if (calm > 1) f.quietAt = clock.t; }; };
  listens(); f.boot = function () { boot.call(f); f.marks.push(['starts', clock.t]); f.word = -Infinity; listens(); starts(f); };
  /** So many ms are left in which nothing begins on it: it is held (from 1.4 on), it has said twice that it has nothing to do (good for 4 s), or somebody has just looked at it (60 s). */
  Object.defineProperty(f, 'allows', { get: () => (!f.app ? f.word + 60000 : f.app.version > 1003 ? f.app.held : f.quietAt + 4000) - clock.t });
  f.signals = s => {
    const runs = !f.loader && !f.starts, left = f.allows, busy = f.app?.info.busy; signals.call(f, s); if (!f.loader && !f.starts) return; if (!runs) { if (!f.loader) f.marks.push(['told', clock.t]); return; }
    f.marks.push([f.loader ? 'loader' : 'restart', clock.t, left]); if (left < 0 || busy) harm(`restarted while it ${busy ? 'draws' : 'may draw'}${left < 0 ? `, ${left > -1e12 ? Math.round(-left) + ' ms after its time was over' : 'nobody has asked it'}` : ''}`);
  };
  f.command = p => {
    if (p.length > 7 && !p[0] && [0x02, 0x10].includes(p[1])) { f.marks.push(['written', clock.t]); if (!f.dog.seconds || !f.quiet) harm(`written to without ${f.dog.seconds ? 'a panel that is held' : 'a watchdog'}`); }
    const out = command.call(f, p); if (writes(p) && about(p) === SET && f.dog.seconds) f.marks.push(['set', clock.t]); return out;      // it runs: while its registers are locked such an order does nothing
  };
  f.plain = { signals: f.signals, command: f.command }; return f;
}
export const when = (f, what) => f.marks.find(m => m[0] === what)?.[1];
/** job(x, f, clock, port): what is done with the frame between the two ways. ends(x): the way out. prepare(f, port, clock): what is wrong this time. on: the visit before, at the same frame. The rest: see frame() and Wire.
 *  came: the port has only just appeared, after a press of the button
 *  -> { clock, f, port, x, told, e, closed }, x: the last flasher; told: what finish() has said; e: the error; closed: the page is gone. waiting, leash: what the page knows then */
export async function visit(kind, { on, job = () => {}, ends = x => x.finish(), enters = enter, takes, prepare = () => {}, counts, hidden, speed, starts, still, came, ...how } = {}) {
  const clock = on?.clock ?? new Clock({ counts, hidden }).install(), f = on ? Object.assign(on.f, on.f.plain, { harm: [], hurt: [], marks: [] }) : frame(clock, kind, { speed, starts }), port = new Wire(clock, f, how), notes = []; let x = null; if (takes) f.dog.takes = takes; prepare(f, port, clock); const make = () => (x = new Flasher(port, {}, t => notes.push(t)));
  const out = await clock.run(() => Promise.race([port.over.then(() => ({ closed: true })), (async () => {
    let said = !f.app; if (said) f.word = clock.t; const word = said && (still || approach.clock || (() => true))();
    try { await enters(port, make, { expect: MAC, still: word, came: came && word }); await job(x, f, clock, port); return { told: await ends(x) }; } catch (e) { const left = x?.transport ? (await x.finish(), x) : e; return { e, waiting: !!left.waiting, leash: left.leash }; }
  })()]));
  if (out.stuck) throw new Error(`${kind}: nothing goes on any more after ${port.log.length} steps: ${port.log.slice(-5)}`); return { clock, f, port, x, notes, waiting: !!x?.waiting, leash: x?.leash, ...out.value };
}
/** How long (s) does the frame stay in its loader if nobody comes back to it? */
export async function stays({ clock, f }) { const from = clock.t; return await clock.until(() => !f.loader, 3e6) ? (clock.t - from) / 1000 : Infinity; }
/** Somebody plugs it in again and opens the page: it finds the frame and starts it. -> is it out of its loader? */
export async function again({ clock, f }) { Object.assign(f, f.plain); const port = new Wire(clock, f), g = new Flasher(port, {}, () => {}), out = await clock.run(async () => { await g.open({}); return g.finish(); }); return out.value === true && !f.loader; }

// ---------- what can be wrong ----------
/** Like the installer page: somebody who has looked at the frame is asked again if that was used up, twice at most. And what an earlier round has left behind is not forgotten, as long as nobody has heard of the frame since. */
export async function asks(port, make, how) {
  let left = null; how = { ...how, met: () => { left = null; } };
  for (let more = 2; ; more--) try { return await enter(port, make, how); } catch (e) { if (e.waiting) left = { waiting: true, leash: e.leash }; if (!how.still || !e.again || !more) throw Object.assign(e, left); port.home.word = port.clock.t; how = { ...how, still: approach.clock() }; }
}
/** Like the photo page: it is connected already, and an update begins on that connection. */
export async function updates(port, make, how) { if (OLD) return until14(port, make, how); const link = new SerialLink(port); try { await (await link.open()).hello(5000); return await enter(port, make, { ...how, link }); } catch (e) { await link.close(); throw e; } }
/** The questions about the watchdog of the chip, one after the other: which(i, name) says what is wrong with number i. 'refused': the loader says so. 'lies': it says yes and does nothing, or it says something else than what is there. 'unheard': the question
 *  gets lost, 'unanswered': its answer does. seen: what was asked */
export function spoils(f, which, seen = []) {
  const { command } = f, says = (op, value, status = 0) => { const out = [0xC0]; for (const b of [1, op, 4, 0, ...[0, 8, 16, 24].map(n => value >>> n & 255), status, status && 5, 0, 0]) b === 0xC0 ? out.push(0xDB, 0xDC) : b === 0xDB ? out.push(0xDB, 0xDD) : out.push(b); out.push(0xC0); return out; };
  f.command = p => {
    if (!isDog(p)) return command.call(f, p); const name = `${writes(p) ? 'write' : 'read'} ${about(p).toString(16)}`, how = which(seen.length, name); seen.push(name); if (how === 'unheard') return []; if (how === 'refused') return says(p[1], 0, 1);
    if (how === 'lies') return says(p[1], writes(p) ? 0 : { [CLOCK]: 1 << 30, [FUSES]: 3 << 16 }[about(p)] ^ f.register(about(p)) ^ (about(p) === SET ? 1 << 31 : about(p) === TIME ? 0x1000 : 0)); const out = command.call(f, p); return how === 'unanswered' ? [] : out;
  };
}
/** The resets into the loader, one after the other: which(n) says what becomes of number n. 'nothing': the chip does not notice it. 'program': the program starts again instead. 'mute': it is in its loader, and does not say a word until the next reset, except for
 *  what the chip prints; 'mute and silent': not even that. f.tried: how many there were */
export function resets(f, clock, which) {
  const { signals, command } = f; let mute = false; f.tried = 0; f.command = p => (mute ? [] : command.call(f, p));
  f.signals = s => {
    const l = f.lines, will = (s.rts ?? l.rts) && !(s.dtr ?? l.dtr) && !(l.rts && !l.dtr); let how; if (will) { mute = false; if (f.wantLoader && !f.loader) how = which(f.tried++); }
    if (how === 'nothing') { l.dtr = s.dtr ?? l.dtr; l.rts = s.rts ?? l.rts; return; } if (how === 'program') f.wantLoader = false; const { tells } = f; if (how === 'mute and silent') f.tells = null; signals.call(f, s); f.tells = tells; if (/^mute/.test(how)) mute = true;
  };
}

/** Counts, and what was wrong: all of it is looked at before the test fails, so that it says how much of a version is wrong, and what. */
export class Book {
  runs = 0; wrong = []; all = {};
  count(k) { this.all[k] = (this.all[k] || 0) + 1; }
  ok(yes, what, where) { if (!yes) this.wrong.push([what, where]); return yes; }
  close() { const kinds = {}; for (const [what] of this.wrong) kinds[what] = (kinds[what] || 0) + 1; assert.ok(!this.wrong.length, `wrong in ${this.wrong.length} of ${this.runs}: ${JSON.stringify(kinds, null, 1)}\nfor example ${Object.keys(kinds).map(k => { const all = this.wrong.filter(w => w[0] === k).map(w => w[1]); return `${k}: ${all[0]}${all.slice(1, 9).map(w => `\n               also ${w.slice(0, 120)}`).join('')}`; }).join('\n            ')}`); }
}
/** One sector into a place where nothing is, so that something is written. It is another one each time. */
let sheet = 0; export const writesOne = async x => { x.zones = [[SLOTS[1] + 0x100000, 0x1000]]; const d = new Uint8Array(0x1000).fill(7); d[0] = ++sheet; d[1] = sheet >> 8; d[2] = sheet >> 16; await x.write(SLOTS[1] + 0x100000, d); };
