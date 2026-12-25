// SPDX-License-Identifier: MIT
// enter() in approach.js, the one way into the loader of a frame for both pages and the tool: who is asked, what stays open, when it is asked anew, and what is never touched. In simulated time, with the real esptool-js (helpers/visit.mjs).
// What must never happen to a frame, at whatever step it is cut off: leash.test.mjs
import test from 'node:test';
import assert from 'node:assert/strict';
import { MAC } from './helpers/sim.mjs';
import { Clock, Wire } from './helpers/clock.mjs';
import { Flasher, KINDS, OLD, OWN, SerialLink, approach, enter, frame, resets, when } from './helpers/visit.mjs';

const TALK = KINDS.slice(1), OTHER = '02:00:00:00:00:02'; test.after(() => Clock.restore());
/** A frame at a port. way(how): enter() at it, with what() a page would say. asked: how often it was asked to hold still. all: every flasher that was made. link(): a connection that is open already. */
function at(kind, how = {}) {
  const clock = new Clock({ counts: how.counts, hidden: how.hidden }).install(), f = frame(clock, kind), port = new Wire(clock, f, how), x = { clock, f, port, all: [], held: 0, met: [], make: () => { const y = new Flasher(port, {}, () => {}); x.all.push(y); return y; }, way: more => enter(port, x.make, { expect: MAC, met: i => x.met.push(i.mac), ...more }),
    async link() { const l = new SerialLink(port), c = await l.open(); await c.hello(5000); return l; }, async run(job) { const { value, error, stuck } = await clock.run(job); if (stuck) throw new Error('nothing goes on'); if (error) throw error; return value; } };
  if (f.app) { const { then } = f.app; f.app.then = q => { then(q); if (q.type === 0x61 && q.payload[0]) x.held++; }; } return x;
}
/** What the installer page says after "Now press the button on the frame once", when the port appears. */
const now = () => { const came = approach.clock(); return { still: () => (came() < 4000 ? 0 : Infinity), came }; };
const fails = async (job, code, words = /./) => { let e; try { await job(); } catch (x) { e = x; } assert.ok(e, `accepted, instead of ${code}`); assert.equal(e.code, code, e.stack); assert.match(e.message, words); return e; };

test('the port stays open from the last answer to the reset: nothing in between can take long, and no line changes', async () => {
  for (const kind of TALK) for (const photo of [false, true]) {
    const x = at(kind); await x.run(async () => { const link = photo ? await x.link() : undefined, y = await x.way({ link }); await y.finish(); }); const { log } = x.port, last = log.lastIndexOf('program', log.findIndex(s => s.startsWith('signals')));
    assert.equal(x.port.tries, photo ? 1 : 2, `${kind}: opened`); assert.match(log[last + 1], /^signals/, `${kind}: ${log.slice(last, last + 4)}`); assert.deepEqual([x.f.harm, x.f.loader], [[], false]); assert.equal(x.port.readable, null, 'the port is free again');
  }
});
test('a connection that is open already stays open, and nothing was done to the frame, as long as it only answers: this is no frame for the job, it draws and draws, or it is another one', async () => {
  for (const kind of TALK) {
    const x = at(kind); await x.run(async () => {
      const link = await x.link(), untouched = async what => { const i = await link.client.info(); assert.equal(i.held ?? 0, 0, `${kind}, ${what}: not let go`); assert.deepEqual([x.port.lines, x.port.tries, x.all.length, x.f.boots], [0, 1, 0, 1], `${kind}, ${what}`); };
      await assert.rejects(x.way({ link, look: r => { assert.equal(r.mac, MAC); throw new Error('not this one'); } }), /not this one/); await untouched('look() says no');
      await fails(() => x.way({ link, expect: OTHER }), 'wrong-frame', new RegExp(`${MAC}.*${OTHER}`)); await untouched('another frame'); x.f.app.holds = true; x.f.app.draw(7); await fails(() => x.way({ link }), 'busy'); await untouched('it draws'); x.f.app.finish();
      await (await x.way({ link })).finish(); assert.equal(x.f.harm.length, 0);
    });
  }
});
test('its own connection is closed when it goes no further, and no line was touched: another frame, one that says nothing, or somebody says no', async () => {
  for (const kind of TALK) { const x = at(kind); await x.run(async () => { await fails(() => x.way({ expect: OTHER }), 'wrong-frame'); await assert.rejects(x.way({ met: () => { throw new Error('not this one'); } }), /not this one/); }); assert.deepEqual([x.port.lines, x.port.readable, x.held], [0, null, 0], kind); }
  const x = at('original'), e = await x.run(() => fails(() => x.way(), 'silent')); assert.deepEqual([x.port.lines, x.port.readable, !!e.again, !!e.waiting], [0, null, false, false]);
});
test('a reset that leads nowhere: the frame is asked anew each time, from the beginning, and after the third one it ends', async () => {
  for (const kind of TALK) for (const often of [0, 1, 2, 3, 9]) for (const how of ['nothing', 'program']) {
    const x = at(kind), what = `${kind}, ${often} times ${how}`; resets(x.f, x.clock, n => n < often && how); let e; await x.run(async () => { try { await (await x.way()).finish(); } catch (y) { e = y; } }); assert.deepEqual([x.f.harm, x.f.tried, x.met.length], [[], Math.min(3, often + 1), Math.min(3, often + 1)], what); if (OWN(kind) && how === 'nothing') assert.equal(x.held, x.f.tried, what);
    if (often < 3) assert.ok(!e, what); else assert.deepEqual([e.code, e.again], ['silent', true], what); assert.equal(x.port.readable, null);
  }
});
test('what a person has said only counts for a frame that says nothing: one that answers is asked itself, and it draws to its end first', async () => {
  for (const kind of TALK) { const x = at(kind), { app } = x.f; app.holds = true; app.draw(7); x.clock.at(30000, () => app.finish()); await x.run(async () => { await (await x.way({ still: true })).finish(); }); assert.deepEqual([x.f.harm, x.f.boots], [[], 2], kind); assert.ok(x.clock.t - 1.79e12 > 30000); }
  const x = at('original'); x.f.word = x.clock.t; await x.run(async () => { await (await x.way({ still: true })).finish(); }); assert.deepEqual([x.f.harm, x.f.boots], [[], 2]);
});
test('a frame that says something that cannot be right is no frame that says nothing: whatever a person has seen, it is not reset, and no line is touched', async () => {
  for (const kind of TALK) for (const way of [{}, { still: true }, null]) {      // null: right after "Now press the button on the frame once"
    const x = at(kind); x.f.app.info.interval = 999; x.f.word = x.clock.t; await x.run(() => fails(() => x.way(way || now()), 'bad-answer', /cannot be right/)); assert.deepEqual([x.port.lines, x.f.harm, x.f.boots, x.port.readable], [0, [], 1, null], `${kind}, ${JSON.stringify(way)}`);
  }
});
test('a port that somebody else has: it is tried again for a moment, and then that is said', async () => {
  for (const n of [1, 3, 9]) { const x = at('1.5.0', { refuses: k => k < n }); await x.run(async () => { if (n < 5) await (await x.way()).finish(); else await fails(() => x.way(), 'in-use'); }); assert.equal(x.port.lines > 0, n < 5); assert.equal(x.f.harm.length, 0); }
});
test('the cable comes out, and who writes hears of it before who reads does: it is said that the frame is gone, in our words and not in those of the browser', async () => {
  for (const kind of KINDS) {
    const goes = async (x, n) => { const { port, clock } = x, { _hit } = port; let e; port._hit = function (when, k) { if (when === 'before' && k === n && port.frame) { x.step = port.log[n]; port.frame = null; clock.at(50, () => port.unplug()); } return _hit.call(this, when, k); }; await x.run(async () => { try { await x.way({ still: kind === 'original' || undefined }); } catch (y) { e = y; } }); return e; };
    const clean = at(kind); clean.f.word = clean.clock.t; assert.ok(!await goes(clean, Infinity)); for (let n = 0; n < clean.port.log.length; n++) { const x = at(kind); x.f.word = x.clock.t; const e = await goes(x, n); if (OLD && !e) continue; /* 1.4.0 went on without a watchdog, or a panel that is held */ assert.ok(['gone', 'silent', 'in-use'].includes(e?.code) && /plug/i.test(e.message), `${kind}, step ${n} (${x.step}): ${e?.name} ${e?.code} ${e?.message}`); assert.deepEqual(x.f.harm, []); }
  }
});
test('something cannot be written, and the port stays open all the same: that is a bad connection, and no mistake of the page', async () => {
  for (const kind of KINDS) {
    const x = at(kind); x.f.word = x.clock.t; await x.run(async () => {
      const y = await x.way({ still: kind === 'original' || undefined }), good = x.port.writable; x.port.writable = new WritableStream({ write() { x.port.writable = good; throw new DOMException('An unknown system error has occurred.', 'UnknownError'); } });
      const e = await fails(() => y._job(() => y.read(0x8000, 64)), 'cable', /another USB cable/); assert.deepEqual([e.waiting, e.leash], [true, 720], kind); assert.equal(await y.finish(), true, kind);
    }); assert.deepEqual([x.f.harm, x.f.loader], [[], false], kind);
  }
});
test('the computer sleeps for a minute while the frame in its loader is looked at, and its timers go on, as in Windows: the watchdog is not fed in the middle of a question, and it goes on as if nothing had been', async () => {
  for (const kind of KINDS) {
    const goes = async x => { x.f.word = x.clock.t; x.port.late = () => 0; let y, e; await x.run(async () => { try { y = await x.way({ still: kind === 'original' || undefined }); } catch (z) { e = z; } }); return { y, e }; }, clean = at(kind); await goes(clean); const { log } = clean.port, from = log.findLastIndex(s => s.startsWith('signals')) + 1;
    for (let n = from; n < log.length; n++) for (const when of ['before', 'heard', 'after']) {
      const x = at(kind, { counts: true, hits: [{ at: n, when, what: 'sleep', ms: 61000 }] }), { y, e } = await goes(x), what = `${kind}, step ${n - from} of ${log.length - from}, ${when}`; assert.ok(y && !e, `${what}: ${e?.code} ${e?.message}`); assert.ok(y.dog && (OLD || y.calm) && Math.abs(x.f.dog.seconds - 720) < 1, what); await x.run(async () => { assert.equal(await y.finish(), true, what); }); assert.deepEqual([x.f.harm, x.f.loader], [[], false], what);
    }
  }
});
test('how long somebody waits for a frame does not hang on the clock of the computer: it is set, back or forward, while the frame draws, says nothing, or starts again', async () => {
  const H = 3600000, says = async (x, job, ms) => { const from = x.clock.t, out = await x.run(job); return [out, Math.round((x.clock.t - from) / 1000), ms / 1000]; }, near = ([out, s, want], what, how) => { assert.equal(out, how, `${what}: ${out} after ${s} s`); assert.ok(Math.abs(s - want) <= 2, `${what}: ${out} after ${s} s, not ${want}`); };
  for (const kind of ['1.3.0', '1.5.0']) for (const by of [0, 60000, H, 10 * H, -60000, -H, -10 * H]) {
    const set = x => x.clock.at(3000, () => { x.clock.off += by; }), what = `${kind}, set by ${by / 1000} s, `, draws = (x, ms) => { x.f.app.holds = true; x.f.app.draw(7); if (ms) x.clock.at(ms, () => x.f.app.finish()); set(x); }, takes = x => async () => { try { await (await x.way()).finish(); return 'taken'; } catch (e) { return e.code; } };
    let x = at(kind); draws(x, 20000); near(await says(x, takes(x), 20000), what + 'draws for 20 s', 'taken'); assert.deepEqual(x.f.harm, []); x = at(kind); draws(x); near(await says(x, takes(x), 100000), what + 'draws for good', 'busy');
    const back = y => async () => (await approach.comesBack(async () => [y.port], { mac: MAC })).how; x = at(kind); x.f.app.lose = () => true; set(x); near(await says(x, back(x), 60000), what + 'never says anything again', 'silent');
    x = at(kind); x.f.app.lose = () => true; x.clock.at(30000, () => { x.f.app.lose = () => false; }); set(x); near(await says(x, back(x), 30000), what + 'is back after 30 s', 'ok');
  }
});
// "Now press the button on the frame once": the port appears, and the original software begins to draw at once. So the page asks it only as long as a program of ours could need for its first answer (approach.js, SEEN)
test('the port has only just appeared: the original software is reset one second later, once, however long it takes to open the port', async t => {
  for (const hidden of [false, true]) {
    const says = [], all = []; for (const lag of [1, 5, 20]) for (const opens of hidden ? [0, 300] : [0, 100, 300, 400, 900]) {
      const x = at('original', { hidden, lag, opens: () => opens }), from = x.clock.t; x.f.word = from; await x.run(async () => { await (await x.way(now())).finish(); }); const ms = when(x.f, 'loader') - from; says.push(`${opens} ms to open, ${2 * lag} ms for an answer: ${ms} ms`); all.push(ms);
      assert.deepEqual([x.f.harm, x.f.marks.filter(m => m[0] === 'loader').length, x.port.tries, x.port.log.slice(0, x.port.log.findIndex(s => s.startsWith('signals'))).filter(s => s === 'program').length <= 2], [[], 1, 1, true], says.at(-1)); if (!hidden) assert.ok(ms >= 1000 && ms <= Math.max(1000, opens + 600) + 10 * lag, says.at(-1));
    }
    t.diagnostic(`${hidden ? 'in a tab in the background' : 'the page is in front'}: into the loader ${Math.min(...all)} to ${Math.max(...all)} ms after the port has appeared (${says[0]}; ${says.at(-1)})`); if (hidden) assert.ok(Math.max(...all) <= 3100);
  }
});
test('the port has only just appeared, and it is one of ours that has just been woken: whenever its first answer comes, it is held before it is reset, and it draws to its end first', async t => {
  for (const kind of TALK) for (const [lag, opens] of [[1, 0], [1, 300], [20, 0], [5, 900]]) {
    const end = Math.max(1000, opens + 600); let last = -1; for (let first = 0; first <= end + 40; first += first < end - 240 ? 100 : 10) for (const draws of first % 50 ? [false] : [false, true]) {
      const x = at(kind, { lag, opens: () => opens }), from = x.clock.t, { app } = x.f, what = `${kind}, the first answer after ${first} ms, ${opens} ms to open, ${2 * lag} ms for an answer`; x.port.late = f => (f.loader || x.clock.t >= from + first ? undefined : from + first - x.clock.t + lag);      // what is asked before that is answered then
      if (draws) x.clock.at(first, () => { if (x.f.app !== app || x.f.loader) return; app.holds = true; app.draw(7); x.clock.at(18000, () => app.finish()); });
      let e; await x.run(async () => { try { await (await x.way(now())).finish(); } catch (y) { e = y; } }); if (!x.met.length) { assert.ok(first >= end, `${what}: taken for one that says nothing`); continue; }
      assert.deepEqual([e, x.f.harm, x.f.boots, x.met.length, x.held > 0], [undefined, [], 2, 1, OWN(kind)], what); last = Math.max(last, first);
    }
    assert.ok(last >= end); if (kind === '1.5.0') t.diagnostic(`${opens} ms to open, ${2 * lag} ms for an answer: a first answer is heard until ${last} ms after the port has appeared`);
  }
});
test('the port has only just appeared, and the frame waits in its loader: that is not asked, and it is there after the reset, too', async () => {
  for (const kind of KINDS) {
    const x = at(kind); x.f.loader = true; x.f.dog.set = 0; x.f.dog.count(); x.f.word = x.clock.t; let y; await x.run(async () => { y = await x.way(now()); }); assert.deepEqual([x.f.loader, x.met.length, y.mac, y.leash, x.f.harm], [true, 0, MAC, 720, []], kind);
    assert.ok(Math.abs(x.f.dog.seconds - 720) < 1 && x.f.quiet); assert.ok(x.clock.t - 1.79e12 < 2000); await x.run(() => y.finish()); assert.ok(!x.f.loader);
  }
});
test('the port has only just appeared, and somebody else has it for a moment, as in Windows: it is tried again, and then everything goes on as always', async () => {
  for (const kind of KINDS) for (const n of [1, 2, 9]) { const x = at(kind, { refuses: k => k < n }); x.f.word = x.clock.t; await x.run(async () => { if (n < 5) await (await x.way(now())).finish(); else await fails(() => x.way(now()), 'in-use'); }); assert.deepEqual([x.f.harm, x.f.boots], [[], n < 5 ? 2 : 1], `${kind}, ${n} times`); }
});
test('one that waits in its loader already is taken as it is, and nobody is asked: no line is touched', async () => {
  for (const kind of KINDS) { const x = at(kind); x.f.loader = true; x.f.dog.set = 0; x.f.dog.count(); let y; await x.run(async () => { y = await x.way(); }); assert.deepEqual([x.port.lines, x.met.length, y.mac, y.leash], [0, 0, MAC, 720], kind); assert.ok(Math.abs(x.f.dog.seconds - 720) < 1 && x.f.quiet); await x.run(() => y.finish()); assert.ok(!x.f.loader); }
});
