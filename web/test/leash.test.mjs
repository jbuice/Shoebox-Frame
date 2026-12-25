// SPDX-License-Identifier: MIT
// F2 (with Q8, R9, M3) and F3 (with Q4, S9) of the review of 1.4.0, rules F-E and F-D of docs/DESIGN.md: no frame is restarted while it draws or may draw, and none stays in its loader for good, at whatever step the cable comes out, the page is closed or the computer falls asleep. Simulated frames with a watchdog that
// runs in simulated time (helpers/clock.mjs, helpers/visit.mjs), and the real esptool-js in between. What else can go wrong: leash_wrong.test.mjs; mixtures of all that: leash_random.test.mjs
//   SRC=.../web/src/ node test/leash.test.mjs     the same with the pages of another version. Those of 1.4.0 fail here, and the message says in how many of the moments
import test from 'node:test';
import assert from 'node:assert/strict';
import { Clock } from './helpers/clock.mjs';
import { Book, KINDS, OLD, OWN, again, asks, stays, visit, when } from './helpers/visit.mjs';

test.after(() => Clock.restore());

test('F2 F3 every step, from the first change of a line to the end of finish(): the cable comes out, the page is closed, or the computer sleeps', async t => {
  const book = new Book(), window = {}, careful = {}, late = {}, count = (all, k) => { all[k] = (all[k] || 0) + 1; };
  for (const [kind, came] of [...KINDS.map(k => [k]), ['original', true]]) {      // came: its port has only just appeared, after a press of its button (approach.js, SEEN)
    const { port: { log }, f } = await visit(kind, { came }), first = log.findIndex(s => s.startsWith('signals')); assert.deepEqual(f.harm, []); assert.ok(first > 0 && log.length - first > 50);
    const cases = []; for (let at = first; at < log.length; at++) for (const w of log[at] === 'loader' ? ['before', 'heard', 'after'] : ['before', 'after']) for (const [what, ms] of [['cable'], ['page'], ['sleep', 20000], ['sleep', 600000], ['sleep', 7200000]]) cases.push({ at, when: w, what, ms });
    for (const hit of cases) {
      const where = `${kind}${came ? ', its port has just appeared' : ''}, step ${hit.at - first} (${log[hit.at]}), ${hit.when}: ${hit.what}${hit.ms ? ` ${hit.ms / 1000} s` : ''}`; let state; const v = await visit(kind, { came, hits: [{ ...hit }], drops: hit.at % 2 === 0, prepare: (f, port) => { port.struck = () => { state = { loader: f.loader, dog: f.dog.seconds, set: when(f, 'set') }; }; } }); book.runs++;
      if (!book.ok(state, 'never came so far', where)) continue; const s = await stays(v), open = state.loader && !state.dog, { harm } = v.f;
      if (open && book.ok(!OWN(kind) && !state.set, 'the watchdog is off, though it has run before', where)) count(window, kind);      // the only window that there is: the original, 1.2 and 1.3, before the watchdog was set
      if (hit.what === 'sleep') {      // the page goes on afterwards. Only what has left it already when it falls asleep cannot be looked at any more: those are the two resets themselves
        if (harm.length && hit.when === 'before' && ['signals D0', 'signals R1'].includes(log[hit.at])) count(late, `${log[hit.at]} ${hit.ms / 1000} s`); else book.ok(!harm.length, 'restarted while it draws or may draw', `${where}: ${harm}`);
        book.ok(s <= 720, 'stays in its loader', where); continue;
      }
      book.ok(!harm.length, 'restarted while it draws or may draw', `${where}: ${harm}`);
      if (open) { if (s === Infinity) book.ok(await again(v), 'the next visit does not start it', where); } else book.ok(s <= (state.dog || 0), 'stays longer than its watchdog allows', `${where}: ${s} s`);
      if (hit.what !== 'cable') continue;      // what the page says then: nothing about waiting, or that it ends by itself, or that only this page can end it
      book.ok(v.waiting ? !v.leash || s <= v.leash : s <= 5, 'the page says something that is not true', `${where}: stays ${s} s, and the page says ${v.waiting ? `${v.leash} s` : 'nothing'}`); if (v.waiting && !v.leash && !open) count(careful, kind); if (OWN(kind) && v.waiting && !OLD) book.ok(v.leash === 720, 'the page does not say that it ends by itself', where);
    }
  }
  book.close(); assert.ok(Object.values(late).reduce((a, b) => a + b) <= 2 * 3 * (KINDS.length + 1));
  t.diagnostic(`${book.runs} moments in which it ends. The frame waits for good in ${JSON.stringify(window)} of them, and the next visit starts it. The page takes that for possible in ${JSON.stringify(careful)} more: it could not read back that the watchdog runs, or does not know whether the reset has reached the chip`);
  t.diagnostic(`moments that nobody can notice, the computer sleeps between the last look and the reset itself: ${JSON.stringify(late)}`);
});

test('G1 a frame without a watchdog of its own is not reset while its page is covered. When the page is in front again, what was allowed is looked at anew', async () => {
  for (const kind of KINDS) for (const [seconds, enters] of [[20, undefined], [90, asks]]) {
    const page = Object.assign(new EventTarget(), { hidden: true }); globalThis.document = page; let from;
    try {
      const v = await visit(kind, { enters, prepare: (f, port, clock) => { from = clock.t; clock.at(seconds * 1000, () => { page.hidden = false; page.dispatchEvent(new Event('visibilitychange')); }); } }), at = (when(v.f, 'loader') - from) / 1000;
      assert.ok(v.told && !v.e && !v.f.harm.length, `${kind}, ${seconds} s: ${v.e?.message} ${v.f.harm}`); assert.ok(OWN(kind) ? at < 15 : at >= seconds && at < seconds + 30, `${kind}, ${seconds} s: into its loader after ${at} s`);
    } finally { delete globalThis.document; Clock.restore(); }
  }
});

test('F2 the time without a watchdog, for frames that have none of their own: how long is it?', async t => {
  // In a tab in the background browsers look after the timers of a page only once a second, and there is one timer in between: the reset line is held for 100 ms. That second is longer than the half one that the design speaks of
  for (const hidden of [false, true]) for (const lag of [0.5, 2, 5, 15]) {
    const out = []; for (const kind of KINDS) { const { f, e } = await visit(kind, { lag, hidden }); assert.ok(!e && !f.harm.length, `${kind}: ${e?.message} ${f.harm}`); if (!OWN(kind)) out.push(when(f, 'set') - when(f, 'loader')); }
    assert.ok(Math.max(...out) < (hidden ? 1500 : 500), `${out} ms`); t.diagnostic(`${2 * lag} ms for each question and its answer${hidden ? ', in a tab in the background' : ''}: ${[...new Set(out.map(Math.round))].join(', ')} ms (moments in between: the reset, and the watchdog that runs)`);
  }
});
