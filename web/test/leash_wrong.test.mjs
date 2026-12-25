// SPDX-License-Identifier: MIT
// F2 and F3 of the review of 1.4.0, rules F-E and F-D of docs/DESIGN.md, when something is wrong with the chip, the lines of the port, the port or the panel: no frame is restarted while it draws or may draw, none stays in its loader for good, and nothing is written without a watchdog
// that has been read back and a panel that is held. See leash.test.mjs
//   SRC=.../web/src/ node test/leash_wrong.test.mjs     the same with the pages of another version. Those of 1.4.0 fail here
import test from 'node:test';
import assert from 'node:assert/strict';
import { Clock } from './helpers/clock.mjs';
import { world } from './helpers/frame.mjs';
import { Book, FEED, KINDS, OWN, again, asks, enter, isDog, resets, spoils, stays, until14, visit, writesOne } from './helpers/visit.mjs';

test.after(() => Clock.restore());

test('F2 its registers are refused, or lie, or do not answer: once, or from then on', async t => {
  const book = new Book(); for (const kind of ['original', '1.3.0', '1.4.0', '1.5.0']) {
    const seen = []; await visit(kind, { prepare: f => spoils(f, () => {}, seen) }); assert.ok(seen.length > 10);
    for (let n = 0; n < seen.length; n++) for (const how of ['refused', 'lies', 'unheard', 'unanswered']) for (const on of [false, true]) {
      const where = `${kind}, question ${n} (${seen[n]}): ${how}${on ? ' from then on' : ''}`; let ran; const v = await visit(kind, { prepare: f => spoils(f, i => (on ? i >= n : i === n) && how, []), job: async (x, f) => { ran = f.dog.seconds; await writesOne(x); } }), s = await stays(v), early = n < seen.length / 2; book.runs++;
      book.ok(!v.f.harm.length, 'written to or restarted when it must not be', `${where}: ${v.f.harm}`); book.ok(s <= 5, 'stays in its loader', `${where}: ${s} s`);
      // One wrong answer: it is asked once more, and goes on. More of them at the beginning: there is no job; at the end: the 12 minutes go on, and the lines start it. Only one thing cannot be read back: that it has been fed. It may start at once then, in the
      // middle of the questions, and all that the page can say is that it may still wait
      const written = v.f.marks.some(m => m[0] === 'written'), blind = how === 'lies' && seen[n] === `write ${FEED.toString(16)}`; if (written) book.ok(Math.abs(ran - 720) < 1, 'its time is not the one that was meant', `${where}: ${ran} s`);
      if (blind) continue; book.ok(!v.waiting || v.leash, 'the page says that it may wait for good', where); if (on && early) book.ok(written || v.e?.code === 'guard', 'no clear end', `${where}: ${v.e?.message}`); else if (!on) book.ok(!v.e && written, 'one wrong answer ends the job', `${where}: ${v.e?.message}`); else book.ok(!v.e, 'the way out fails', `${where}: ${v.e?.message}`); book.count(written ? 'written' : 'refused');
    }
  }
  book.close(); t.diagnostic(`${book.runs} moments with a wrong answer: ${JSON.stringify(book.all)}`);
});

test('F2 one answer comes so late that the next question takes it for its own: none has a number. The time of its watchdog is the one that was meant all the same, or there is no job', async t => {
  const book = new Book(); for (const kind of ['original', '1.5.0']) for (const [clock, delay] of [[0, 0], [0, 1], [2, 0], [2, 3]]) {
    const own = f => { Object.assign(f.dog, { clock, delay }); f.dog.count(); }, seen = []; await visit(kind, { prepare: f => { own(f); spoils(f, () => {}, seen); } });
    for (let n = 0; n < seen.length; n++) for (const ms of [3001, 3104, 3107]) {      // it waits for 3 s, and then for a tenth of a second until nothing comes any more. After that it can only be noticed
      const where = `${kind}, clock ${clock}, fuses ${delay}, question ${n} (${seen[n]}) is answered after ${ms} ms`; let ran, k = 0; const v = await visit(kind, { prepare: (f, port) => { own(f); port.late = (f, b) => (f.loader && isDog(Buffer.from(b.subarray(1))) && k++ === n ? ms : 0); }, job: async (x, f) => { ran = f.dog.seconds; await writesOne(x); } }), s = await stays(v); book.runs++;
      book.ok(k > n, 'never came so far', where); book.ok(!v.f.harm.length && s <= 5, 'written to or restarted when it must not be, or stays in its loader', `${where}: ${v.f.harm}, ${s} s`); if (ran === undefined) { book.ok(v.e?.code === 'guard', 'no clear end', `${where}: ${v.e?.message}`); book.count('no job'); } else book.ok(Math.abs(ran - 720) < 1, 'its time is not the one that was meant', `${where}: ${ran} s`);
    }
  }
  book.close(); t.diagnostic(`${book.runs} late answers: ${JSON.stringify(book.all)}`);
});

test('F3 a port that takes long to open: what the frame has allowed for a time is only used within that time', async t => {
  const book = new Book(); for (const kind of KINDS) for (const enters of new Set([enter, until14])) for (let nth = 0; nth < 3; nth++) for (const s of [0, 5, 20, 29, 31, 60]) {
    const where = `${kind}, ${enters === until14 ? 'closed after the answer, and ' : ''}opened for the ${nth + 1}. time after ${s} s`, v = await visit(kind, { enters, opens: n => (n === nth ? 1000 * s : 0) }); book.runs++; if (v.port.tries <= nth) continue;
    book.ok(!v.f.harm.length, 'restarted while it draws or may draw', `${where}: ${v.f.harm}`); book.ok(await stays(v) === 0, 'stays in its loader', where); const [, , left] = v.f.marks.find(m => m[0] === 'loader') || []; if (left !== undefined) book.ok(left >= (OWN(kind) || kind === 'original' ? 4900 : 900), 'nothing to spare', `${where}: ${left} ms`);
    if (v.e) { book.ok(v.e.code === 'busy' && v.e.again && !v.waiting, 'no clear end', `${where}: ${v.e.message}`); book.ok(!v.f.marks.length, 'touched all the same', where); } else book.count('taken');
    if (enters !== until14 && kind !== 'original') book.ok(!v.e, 'the port was open, so it did not matter', where);
  }
  book.close(); t.diagnostic(`${book.runs} moments of opening, taken in ${book.all.taken}`);
});

test('F3 a reset that leads nowhere, once, twice, or each time; and the time is over before the next one', async t => {
  const book = new Book(); for (const kind of KINDS) for (const how of ['nothing', 'program', 'mute', 'mute and silent']) for (const often of [1, 2, 9]) for (const slow of [0, 20000]) for (const draws of [false, true]) {
    const where = `${kind}: ${how}, ${often} times${slow ? ', and the port takes 20 s' : ''}${draws ? ', and it draws as soon as it starts' : ''}`, v = await visit(kind, { enters: asks, opens: n => (n > 1 ? slow : 0), prepare: (f, port, clock) => resets(f, clock, n => n < often && how), starts: f => { const { app } = f; if (app && draws) { app.holds = true; app.draw(7); world.set(() => app.finish(), 19000); } } }), s = await stays(v); book.runs++;
    book.ok(!v.f.harm.length, 'restarted while it draws or may draw', `${where}: ${v.f.harm}`); book.ok(v.waiting ? !v.leash || s <= v.leash : s <= 5, 'the page says something that is not true', `${where}: ${s} s, ${v.waiting}, ${v.leash}`); book.ok(s <= 720 || kind < '1.4' || kind === 'original', 'stays in its loader', where);
    // Where nobody can tell whether it is in its loader or draws, one with a watchdog of its own is left alone: that lets it start
    if (how === 'mute and silent' && OWN(kind)) book.ok(v.waiting && v.leash === 720 && s > 600, 'not left alone', `${where}: ${s} s`); else if (often < 3) book.ok(!v.e, 'not taken in the end', `${where}: ${v.e?.code} ${v.e?.message}`); const n = v.f.tried; book.ok(n <= 3, 'more than three resets', `${where}: ${n}`);
  }
  book.close(); t.diagnostic(`${book.runs} moments with a reset that leads nowhere`);
});

test('F2 silence is no sign that it has started: without the 5 seconds only the chip itself can say so, and until then the page says that the frame may wait, and what helps', async () => {
  const IN = 14, inside = f => { f.loader = f.strapped = true; f.dog.set = 0; f.dog.count(); }, cases = {      // so many line changes make up the way in
    'its loader says nothing from the beginning, and the lines do nothing any more': (f, port, clock) => { resets(f, clock, () => 'mute'); port.deaf = () => port.lines > IN; },
    'nothing about its watchdog can be set, the lines do nothing any more, and from then on it says nothing': (f, port) => { spoils(f, () => 'refused'); port.deaf = () => port.lines > IN; port.mute = f => f.loader && port.lines > IN; },
    'its button was held, nothing about its watchdog can be set, and it says nothing any more after the lines': (f, port) => { inside(f); spoils(f, () => 'refused'); port.mute = f => f.loader && port.lines > 3; } };
  for (const kind of KINDS) for (const [what, prepare] of Object.entries(cases)) {
    const v = await visit(kind, { prepare }), own = OWN(kind) && !v.f.strapped, s = await stays(v); assert.ok(v.e && v.waiting, `${kind}, ${what}: the page says nothing about it`); assert.deepEqual([v.leash, v.f.harm], [own ? 720 : 0, []], `${kind}, ${what}`); assert.ok(own ? s > 600 && s <= 720 : s === Infinity, `${kind}, ${what}: ${s} s`);
    if (!own) { await again(v); assert.ok(await stays(v) <= 5, `${kind}, ${what}: the next visit does not start it`); }
  }
});

test('F2 the computer falls asleep between the last look and the reset itself, and the loader says nothing after it: that much time is no sign that the frame has started, because its watchdog only runs since the reset', async () => {
  for (const kind of KINDS) for (const ms of [20000, 900000, 9500000]) for (const counts of [false, true]) {      // counts: the clock that nobody can set goes on meanwhile, as in Windows
    const { port: { log } } = await visit(kind), at = log.indexOf('signals R1') + 2; assert.equal(log[at], 'signals D0');
    const v = await visit(kind, { counts, hits: [{ at, when: 'before', what: 'sleep', ms }], drops: false, prepare: (f, port, clock) => resets(f, clock, () => 'mute') }), s = await stays(v); assert.equal(v.e?.code, 'silent', `${kind}, ${ms} ms`);
    // The chip has said that it is in its loader. One that has no watchdog of its own is started by the lines then. The other ones may have started by themselves meanwhile, for all the page knows, so after a long sleep they are left alone, and it says so
    if (OWN(kind) && ms > 720000) { assert.deepEqual([v.waiting, v.leash], [true, 720], `${kind}, ${ms} ms: the page says nothing about it`); assert.ok(s > 600 && s <= 720, `${kind}, ${ms} ms: ${s} s`); } else assert.deepEqual([v.waiting, s], [false, 0], `${kind}, ${ms} ms`);
  }
});

test('F2 a panel that cannot be held, by its pin: nothing is written, and the frame starts', async () => {
  for (const kind of KINDS) { const v = await visit(kind, { prepare: f => { f.stuckPin = true; }, job: writesOne }); assert.equal(v.e?.code, 'panel', kind); assert.ok(!v.f.marks.some(m => m[0] === 'written') && !v.waiting && !v.f.harm.length, kind); assert.equal(await stays(v), 0, kind); }
});

test('F2 somebody has held its button: a reset over the lines leads into the loader again, and only its watchdog lets it start', async () => {
  for (const kind of KINDS) for (const finger of [false, true]) {
    const inside = f => { f.loader = f.strapped = true; f.dog.set = 0; f.dog.count(); f.finger = finger; }, v = await visit(kind, { prepare: inside, job: writesOne }), s = await stays(v); assert.ok(!v.e && !v.waiting, `${kind}: ${v.e?.message}`);
    if (!finger) { assert.ok(s > 0 && s <= 5, `${kind}: ${s} s`); continue; } assert.equal(s, Infinity); v.f.finger = false; const { clock, f } = v; f.strapped = false; assert.ok(await again({ clock, f }), kind);      // held down until then: that is limit in section 10
    const w = await visit(kind, { prepare: inside, ends: x => x.leave() }); w.f.finger = false; const left = await stays(w); assert.ok(left > 700 && left <= 720, `${kind}: ${left} s`);
  }
});
