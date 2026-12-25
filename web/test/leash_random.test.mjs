// SPDX-License-Identifier: MIT
// F-D and F-E of docs/DESIGN.md in random mixtures of everything that can go wrong on the way into the loader of a frame, while it is in there and on the way out: up to three visits at the same frame, each with trouble of its own. Every single
// kind of trouble for itself: leash.test.mjs, leash_wrong.test.mjs. The same numbers give the same runs:
//   SEED=17 RUNS=1 node test/leash_random.test.mjs            this one only, and what happened in it
//   SEED=100000 RUNS=50000 node test/leash_random.test.mjs    others, and more of them
//   SRC=.../web/src/ node test/leash_random.test.mjs          with the pages of another version. Those of 1.4.0 fail here, and the message says in how many of the visits
import test from 'node:test';
import { Clock } from './helpers/clock.mjs';
import { world } from './helpers/frame.mjs';
import { Book, FEED, KINDS, LOCK, OWN, again, asks, resets, spoils, stays, updates, visit, writesOne } from './helpers/visit.mjs';

const SEED = +process.env.SEED || 1, RUNS = +process.env.RUNS || 2500; test.after(() => Clock.restore());
const dice = seed => { let n = Math.imul(seed, 2654435761); return () => { n = n + 0x6D2B79F5 | 0; let x = Math.imul(n ^ n >>> 15, 1 | n); x = x + Math.imul(x ^ x >>> 7, 61 | x) ^ x; return ((x ^ x >>> 14) >>> 0) / 2 ** 32; }; };
/** Its next change is due in so many ms, or as soon as it is not held any more. It draws for 19 s then. */
function comes(f, ms) {
  const { app } = f; if (app.planned) return; app.planned = true; let due = world.now() + ms; Object.defineProperty(app.info, 'next_change_s', { configurable: true, enumerable: true, get: () => Math.max(0, Math.ceil((due - world.now()) / 1000)) });
  const go = () => { if (f.app !== app || f.loader || f.starts) return; if (app.held > world.now()) { world.set(go, app.held - world.now()); return; } due += 4e7; app.holds = true; app.draw(7); world.set(() => app.finish(), 19000); }; world.set(go, ms);
}

async function life(seed, book, tell) {
  const roll = dice(seed), below = n => Math.floor(roll() * n), one = list => list[below(list.length)], chance = p => roll() < p, kind = one(KINDS), speed = 0.93 + 0.14 * roll(), counts = chance(0.5), eager = chance(0.3), hidden = seed % 7 === 3; let on;      // hidden: the page is in a tab in the background
  const starts = f => { if (f.app && eager) comes(f, one([0, 1000, 20000])); };      // 1.4 begins with a change that has come due as soon as it runs
  for (let n = 1 + below(3); n--;) {
    const lag = one([0.5, 1, 2, 5, 15]), at = () => (chance(0.8) ? below(90) : below(400)), sleep = () => Math.round(1000 * 10 ** (4 * roll())), trouble = [], say = (...a) => { trouble.push(a.join(' ')); };
    const hits = Array.from({ length: one([0, 0, 1, 1, 2]) }, () => ({ at: at(), when: one(['before', 'heard', 'after']), what: one(['cable', 'page', 'sleep', 'sleep']), ms: sleep() })), slow = chance(0.4) && Array.from({ length: 6 }, () => (chance(0.5) ? 0 : chance(0.7) ? 1000 * one([5, 20, 29, 31, 60]) : below(60000)));
    const nowhere = chance(0.3) && Array.from({ length: one([1, 1, 2, 2, 3]) }, () => one(['nothing', 'program', 'mute', 'mute and silent'])), bad = chance(0.35) && { p: one([0.03, 0.1, 0.3, 1]), from: chance(0.5) ? 0 : below(30), how: one(['refused', 'lies', 'unheard', 'unanswered', 'any']) }, dead = chance(0.1) && below(12);
    const pin = chance(0.05), inside = !on && chance(0.08), due = chance(0.3) && below(60000), busy = chance(0.15) && below(40000), waits = chance(0.4) && sleep(), writes = chance(0.6), leaves = chance(0.15), drops = chance(0.7), taken = chance(0.1) && [below(4), one([1, 3, 9])], photo = kind !== 'original' && chance(0.4), hush = chance(0.12) && [at(), one([1, 5, 30, 1000])], set = (counts || !hits.some(h => h.what === 'sleep')) && chance(0.15) && [below(60000), one([-1, 1]) * 10 * sleep()];
    for (const [k, x] of Object.entries({ lag, hidden, hits: hits.length && hits, slow, nowhere, bad, dead, pin, inside, due, busy, waits, writes, leaves, drops, taken, photo, hush, set })) if (x || x === 0) say(k, JSON.stringify(x));
    let later, locked; const lied = {}, where = `SEED=${seed} (${kind}, ${trouble.join(', ')})`, v = await visit(kind, { on, speed, counts, hidden, starts, lag, hits, drops, enters: photo ? updates : asks, opens: slow ? i => slow[i] ?? 0 : undefined, refuses: taken ? i => i >= taken[0] && i < taken[0] + taken[1] : undefined, ends: leaves ? x => x.leave() : undefined,
      prepare(f, port, clock) {
        if (inside) { f.loader = f.strapped = true; f.dog.set = 0; f.dog.count(); } if (f.app && busy !== false) { f.app.holds = true; f.app.draw(7); const { app } = f; world.set(() => app.finish(), busy); } if (f.app && due !== false) comes(f, due); if (pin) f.stuckPin = true; else delete f.stuckPin;
        // The same register does not say something wrong twice in a row, and its lock not for longer than a minute: without it nothing is fed. That it has been fed cannot be read back, so there it never lies here
        if (bad) spoils(f, (i, name) => {
          let how = i >= bad.from && chance(bad.p) && (bad.how === 'any' ? one(['refused', 'lies', 'unheard', 'unanswered']) : bad.how); if (how === 'lies' && (lied[name] || name.endsWith(FEED.toString(16)) || (name.endsWith(LOCK.toString(16)) && (locked = (locked || 0) + 1) > 2))) how = false; lied[name] = how === 'lies'; return how;
        });
        if (nowhere) resets(f, clock, i => nowhere[i]); if (dead !== false) port.deaf = () => port.lines > dead; if (hush) port.mute = f => f.loader && port.log.length > hush[0] && port.log.length <= hush[0] + hush[1]; if (set) later = clock.at(set[0], () => { clock.off += set[1]; });
      },
      async job(x) { if (waits !== false) await new Promise(r => setTimeout(r, waits)); if (writes) await writesOne(x); } }).catch(e => { throw new Error(`${where}: ${e.message}`, { cause: e }); });
    v.clock.jobs.delete(later); const { f, clock, port } = v, first = f.marks.findIndex(m => m[0] === 'loader'), written = f.marks.some(m => m[0] === 'written'); book.runs++;
    if (tell) console.log(where, '\n ', port.log.length, 'steps:', port.log.join(' ').replace(/((\S+)( \2)+)(?= |$)/g, (_, all, w) => `${w} x${all.split(' ').length}`), '\n ', f.marks.map(m => [m[0], Math.round(m[1] - 1.79e12), m[2] !== undefined && Math.round(m[2])].filter(y => y !== false).join(' ')).join(', '), '\n ', v.closed ? 'closed' : v.e ? `${v.e.code} ${v.e.message}` : `told ${v.told}`, 'waiting', v.waiting, 'leash', v.leash, 'harm', f.harm, f.loader ? `in its loader, ${f.dog.seconds} s` : 'runs');
    // Nobody can notice that the computer falls asleep between the last look and the reset itself
    for (const [k, t] of f.hurt.entries()) if (hits.some(h => h.until && h.when === 'before' && /D0|R1/.test(h.step) && t >= h.until && t - h.until <= lag + 0.01)) book.count('asleep at the reset itself'); else book.ok(false, /written/.test(f.harm[k]) ? 'written to when it must not be' : 'restarted while it draws or may draw', `${where}: ${f.harm[k]}`);
    book.ok(f.marks.filter(m => ['loader', 'restart'].includes(m[0])).length <= 3, 'more than three resets', where);
    // From when on does it start by itself? Without a watchdog only the original, 1.2 and 1.3, before it was set there, or one that was put into its loader by hand and that nobody has touched
    const open = f.loader && !f.dog.seconds, since = f.marks.slice(f.marks.findLastIndex(m => m[0] === 'loader') + 1).some(m => m[0] === 'set'); if (open) { book.ok(!since && (!OWN(kind) || f.strapped), 'its watchdog is off, though it has run before', where); book.count(f.strapped ? 'by hand' : 'window'); }
    const s = await stays({ clock, f: Object.assign(f, f.plain) }); book.ok(open || s <= 720 / speed + 0.1, 'stays in its loader', `${where}: ${s} s`);
    if (v.closed) book.count('closed'); else if (first < 0 && !v.x?.there) book.count('not taken'); else {
      book.ok(v.waiting ? !v.leash || s <= v.leash / speed + 0.1 : s <= 5 / speed + 0.1, 'the page says something that is not true', `${where}: stays ${s} s, and the page says ${v.waiting ? `${v.leash} s` : 'nothing'}`); book.count(!v.waiting ? 'started' : v.leash ? 'says that it waits' : 'says that it may wait for good');
    }
    if (written) book.count('written'); if (open) { await again(v); book.ok(await stays(v) <= 5 / speed + 0.1, 'the next visit does not start it', where); } f.strapped = false; if (chance(0.5)) await clock.pass(below(1200000)); on = v;
  }
}

test('random mixtures: ports that open late, resets that lead nowhere, registers that are refused or lie, cables, sleep, clocks', async t => {
  const book = new Book(); for (let k = SEED; k < SEED + RUNS; k++) await life(k, book, RUNS < 4);
  book.close(); t.diagnostic(`SEED ${SEED} to ${SEED + RUNS - 1}: ${book.runs} visits, moments in them: ${JSON.stringify(book.all)}`);
});
