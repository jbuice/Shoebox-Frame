// SPDX-License-Identifier: MIT
// Time for tests in which minutes and hours have to pass, thousands of times: it only goes on when nothing else is left to do. There is the true one, in which the frames live, and that of the computer, whose timers stand still
// while it sleeps. And a port at which every single step can be the last one: the cable comes out, the page is closed, or the computer falls asleep.
import { createHash } from 'node:crypto';
import { SimPort, world } from './frame.mjs';

const real = { setTimeout: globalThis.setTimeout, clearTimeout: globalThis.clearTimeout, setInterval: globalThis.setInterval, clearInterval: globalThis.clearInterval, now: Date.now, perf: performance.now }, immediate = setImmediate;
/** Until everything has run that needs no time. */
const settled = () => new Promise(r => immediate(r));

export class Clock {
  /** counts: performance.now() and the timers go on while the computer sleeps, as in Windows; elsewhere they do not. hidden: the page is in a tab in the background, where browsers only look after its timers once a second. */
  constructor({ counts = false, hidden = false } = {}) { this.t = 1.79e12; this.slept = 0; this.off = 0; this.counts = counts; this.hidden = hidden; this.jobs = new Set(); this.asleep = 0; this.later = []; }
  /** So many ms after now, in true time: run(). own: by the timers of the computer. every: again and again */
  at(ms, run, own = false, every = false) { const due = (own ? this.mine : this.t) + Math.max(own ? 1 : 0, ms || 0), j = { due: own && this.hidden ? Math.ceil(due / 1000) * 1000 : due, run, own, every: every && Math.max(1, ms || 0), unref() { return j; } }; this.jobs.add(j); return j; }
  get mine() { return this.counts ? this.t : this.t - this.slept; }
  /** In place of the real clocks, for the frames and for everything else in this process. */
  install() {
    Object.assign(world, { now: () => this.t, set: (run, ms) => this.at(ms, run), clear: j => { this.jobs.delete(j); } });
    globalThis.setTimeout = (run, ms, ...a) => this.at(ms, () => run(...a), true); globalThis.setInterval = (run, ms, ...a) => this.at(ms, () => run(...a), true, true); globalThis.clearTimeout = globalThis.clearInterval = j => { this.jobs.delete(j); };
    Date.now = () => Math.floor(this.t + this.off); performance.now = () => this.mine - 1.79e12;
    crypto.subtle.digest = async (_, data) => Uint8Array.from(createHash('sha256').update(new Uint8Array(data)).digest()).buffer; return this;
  }
  static restore() {
    Object.assign(globalThis, { setTimeout: real.setTimeout, clearTimeout: real.clearTimeout, setInterval: real.setInterval, clearInterval: real.clearInterval }); Date.now = real.now; delete performance.now; if (performance.now !== real.perf) performance.now = real.perf;
    Object.assign(world, { now: () => Date.now(), set: (run, ms) => setTimeout(run, ms), clear: t => clearTimeout(t) });
  }
  /** The next thing that is due, if it is not later than `end`. -> was there one? */
  step(end = Infinity) {
    let next = null, when = Infinity; for (const j of this.jobs) { if (j.own && this.asleep) continue; const w = j.own && !this.counts ? j.due + this.slept : j.due; if (w < when) { when = w; next = j; } }
    if (!next || when > end) return false; this.t = Math.max(this.t, when); if (next.every) next.due += next.every; else this.jobs.delete(next); next.run(); return true;
  }
  /** Lets time go on until this job is done. -> { value } or { error }; { stuck } if nothing is left that could end it, or `ms` are over */
  async run(job, ms = 86400000) {
    let out = null; const end = this.t + ms; Promise.resolve().then(job).then(value => { out = { value }; }, error => { out = { error }; });
    for (;;) { await settled(); if (out) return out; if (!this.step(end)) return { stuck: true }; }
  }
  /** Lets time go on for good, for a program of its own. It ends when that calls process.exit(). */
  async goes() { for (;;) { await settled(); this.step(); } }
  /** Lets time go on until this is so, for at most so many ms. -> is it so? */
  async until(is, ms) { const end = this.t + ms; for (;;) { await settled(); if (is()) return true; if (!this.step(end)) return false; } }
  /** So many ms go by. */
  async pass(ms) { const end = this.t + ms; for (;;) { await settled(); if (!this.step(end)) break; } this.t = end; }
  /** The computer sleeps for so long. Nothing of it goes on meanwhile; the frames do. */
  nap(ms) { this.asleep++; const from = this.t; return new Promise(r => this.at(ms, () => { this.asleep--; if (!this.asleep) { this.slept += this.t - from; for (const run of this.later.splice(0)) run(); } r(); })); }
  /** What the computer notices: right now, or when it wakes up. */
  notices(run) { if (this.asleep) this.later.push(run); else run(); }
  /** The page is gone, and its timers with it. */
  forget() { for (const j of this.jobs) if (j.own) this.jobs.delete(j); }
}

/** A test by this clock, from its beginning to its end: what has to go by goes by at once, and nothing depends on what else the computer has to do. Never two of them side by side, for a process has only one such clock. */
export async function timeless(job) {
  const clock = new Clock().install(); try { const { error, stuck, value } = await clock.run(job); if (stuck) throw new Error('nothing goes on any more'); if (error) throw error; return value; } finally { Clock.restore(); }
}

/** A port at which every step takes a moment (lag: ms there, and back). hits: { at, when, what, ms }: with step number `at`, before the chip has heard of it, when it has done it but its answer is still on the way, or after that (when: 'before', 'heard', 'after'), the cable comes out ('cable'), the page is closed
 *  ('page') or the computer sleeps for so many ms ('sleep'). opens(n): so many ms it takes to open the port for the nth time; refuses(n): then that fails, somebody else has it. deaf(s): true = the lines do nothing this time. mute(f, b): true = nothing comes back for this. late(f, b): so many ms until it does (0: as always), and with this the computer goes on as soon as its bytes are out, as a real one does. log: the steps so far. over: resolves when the page is closed.
 *  drops: when the whole chip is reset its USB is gone for a moment, as on a real one: the open port is lost, and it can be opened again after that. */
export class Wire extends SimPort {
  constructor(clock, frame, { lag = 1, opens = () => 0, refuses = () => false, hits = [], drops = true } = {}) {
    super(frame); Object.assign(this, { clock, opens, refuses, lag, hits, log: [], lines: 0, tries: 0, closed: false }); this.home = frame; this.over = new Promise(r => { this.end = r; });
    if (drops) frame.restarted = () => clock.notices(() => { if (!this.readable || this.frame !== frame) return; this.unplug(); clock.at(400, () => { if (!this.out) this.plug(frame); }); });
  }
  async _hit(when, n) {
    for (const h of this.hits.filter(h => h.at === n && h.when === when && !h.done)) {
      Object.assign(h, { done: true, t: this.clock.t, step: this.log[n] }); this.struck?.(h);
      if (h.what === 'sleep') { this.alone(); await this.clock.nap(h.ms); h.until = this.clock.t; } else if (h.what === 'cable') { this.out = true; this.unplug(); } else { this.closed = true; this.clock.forget(); await super.close(); this.end(); await new Promise(() => {}); }
    }
  }
  /** A computer that sleeps has gone, for the frame: from 1.4 on one that is held lets go by itself after 3 s of that (HOST_LOST_MS in fw/main/power_core.h, and the main loop), and what was put off begins. */
  alone() { const { app } = this.frame ?? {}, { clock } = this; clock.at(3000, () => { if (app?.held > clock.t && clock.asleep) app.held = clock.t; }); }
  /** One step: something that the computer does with the port, and what the chip makes of it. */
  async _do(what, ms, effect) {
    if (this.closed) await new Promise(() => {}); const n = this.log.push(what) - 1; await this._hit('before', n); if (ms) await new Promise(r => this.clock.at(ms, r)); const out = await effect(n); await this._hit('after', n); return out;
  }
  open() { const nth = this.tries++; return this._do('open', this.opens(nth), async () => {
    if (this.refuses(nth)) throw new DOMException('Failed to open serial port.', 'NetworkError'); await super.open(); const { ctl } = this, mine = this.writable = new WritableStream({ write: b => this._do(this.frame?.loader ? 'loader' : 'program', this.lag, async n => {
      const f = this.frame; if (!f || this.writable !== mine) throw new DOMException('The device has been lost.', 'NetworkError'); const out = f.handle(b); await this._hit('heard', n); if (!out.length || this.mute?.(f, b)) return;
      const give = () => { if (this.writable === mine) this.says(Uint8Array.from(out), ctl); }, late = this.late?.(f, b); if (late !== undefined) { this.clock.at(late || this.lag, give); return; } await new Promise(r => this.clock.at(this.lag, r)); give();
    }) });
  }); }
  close() { return this._do('close', 0, () => { if (this.readable?.locked || this.writable?.locked) throw new TypeError('Cannot close a locked port'); return super.close(); }); }
  setSignals(s) { return this._do('signals ' + Object.entries(s).filter(([, v]) => v !== undefined).map(([k, v]) => (k === 'requestToSend' ? 'R' : 'D') + +v).join(''), this.lag, () => { this.lines++; if (this.frame && this.writable && this.deaf?.(s)) return; return super.setSignals(s); }); }
}
