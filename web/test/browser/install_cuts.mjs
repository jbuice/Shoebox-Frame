// SPDX-License-Identifier: MIT
// In the middle of a job the cable comes out, the battery is empty, the computer goes to sleep, or the page is closed: at every screen, in every part of what is written, and in lives in which everything happens
// by chance. Afterwards a new page leads the person only by its recommended buttons, and in the end the frame has to work: install_cuts.mjs [name...]     RUNS=300 FROM=1000: that many other lives
// What must be true at every single moment is watched in install/world.mjs: guard(), checks().
import { check, log } from './common.mjs';
import { A, dead, fresh, nameOf, run, stockImage, withShoebox } from './install/world.mjs';

const sleep = ms => new Promise(r => setTimeout(r, ms)), END = ['ready', 'restored', 'bye'], OWNER = { welcome: 'Update it' };
/** job: [the frame, what the person clicks at first, the screen at the end]. k: another one each time, where there are several */
const JOBS = {
  install: [() => fresh(), {}, 'ready'], update: [(copy, k) => withShoebox(copy, { fw: ['1.3.0', '1.4.0'][k % 2] }), OWNER, 'ready'], again: [copy => withShoebox(copy), { ...OWNER, newest: 'Install Shoebox again' }, 'ready'],
  back: [copy => withShoebox(copy), { ...OWNER, newest: 'Bring the original' }, 'restored'], repair: [dead, {}, 'restored'],
};
const HAPPENS = {
  'the cable comes out': (w, f) => f.pull(), 'the battery is empty': (w, f) => f.dies(), 'the computer sleeps': (w, f) => { f.pull(); setTimeout(() => { if (!f.cable) f.plug(); }, 1500); }, 'the page is closed': w => w.reopens(),
  'the page is closed for a quarter of an hour': async (w, f) => { await w.reopens(); f.alone(); }, 'the computer sleeps for a quarter of an hour': w => w.sleeps(),
};
const start = (open, job, k, more) => { const copy = stockImage(), [make] = JOBS[job]; return open([make(copy, k)], { copy, fast: 4, ...(job !== 'install' && { files: [[nameOf(A, copy), copy]] }), ...more }); };
/** Nothing happens any more. A new page, and only what it recommends. */
async function goodEnd(w, what, reopen = true) {
  const f = w.frame; w.event = null; f.flash.left = Infinity; await w.busy; if (reopen) await w.reopens(); const from = w.path.length, s = await w.follow(END, { ms: 120000 }), way = w.path.slice(from).join(', ');
  if (s.id === 'ready' && f.app?.info.fw !== '1.5.0') check(false, `${what}: "${s.title}", but it runs ${w.runs()}`); if (s.id === 'restored' && !f.flash.b.equals(w.copy)) check(false, `${what}: "${s.title}", but it is not the copy`);
  if (!await w.started()) check(false, `${what}: "${s.title}", but the frame still waits in its loader`); f.pull(); await sleep(50); f.press(); const runs = w.runs(); check(runs !== 'nothing' && f.running && w.kept(w.copy), `${what}: it runs ${runs}, and the original is safe. Then: ${way}`); return s;
}

const T = {};
for (const job of Object.keys(JOBS)) for (const [k, what] of Object.keys(HAPPENS).entries()) T[`${job}: ${what} at every screen`] = async open => {
  const w = await start(open, job, k), seen = new Set(), [, other, end] = JOBS[job];
  w.event = async s => { const k = s.id + s.title; if (END.includes(s.id) || seen.has(k)) return false; seen.add(k); if (s.id === 'work') await sleep(20 + 90 * seen.size % 400); await HAPPENS[what](w, w.frame); return true; };
  // Seventeen visits, one after the other: 110 s on a computer that has nothing else to do, 200 on a busy one
  const s = await w.follow([end, 'bye'], { other, ms: 400000 }); check(s.id === end || seen.size > 5, `${seen.size} times, and still it comes to an end: "${s.title}"`); await goodEnd(w, 'and a new page');
};
/** Cut off in the middle of a write: after so many steps, and with these remains in the sector that is being written */
for (const job of Object.keys(JOBS)) for (const part of [0, 1]) T[`${job}: cut off while it writes, ${part + 1}`] = async open => {
  let w = await start(open, job, part); const [, other, end] = JOBS[job]; await w.follow(end, { other }); const all = w.frame.flash.steps.length, places = [1, 2, 3, 9, all >> 3, all >> 2, all >> 1, all * 3 >> 2, all - 40, all - 12, all - 5, all - 1].filter((n, i) => i % 2 === part);
  for (const [i, n] of places.entries()) {
    const what = Object.keys(HAPPENS)[(i + part) % 6]; w = await start(open, job, part); w.frame.flash.left = n; w.frame.flash.torn = i % 5; let done = false; w.frame.cut = () => { w.busy = Promise.resolve(HAPPENS[what](w, w.frame)); done = true; };
    while (!done) await w.follow([], { other, ms: 90000, till: () => done }); await goodEnd(w, `step ${n} of ${all}, ${what}`);
  }
};
const life = seed => async open => {
  let x = Math.imul(seed + 1, 2654435761) >>> 0; const rnd = n => { x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x % n; }, one = l => l[rnd(l.length)], story = [], tell = t => { story.push(t); if (process.env.VERBOSE) log('     ', t); };
  const job = one(Object.keys(JOBS)), fw = { fw: rnd(6) ? '1.5.0' : '1.5.0 dead' }, w = await start(open, job, seed, { fw, ...(/dead/.test(fw.fw) && { fast: 10 }) }), f = w.frame, [, other] = JOBS[job]; let left = 1 + rnd(4); tell(`${job} with ${fw.fw}`);
  const happens = () => { const what = one(Object.keys(HAPPENS)); left--; tell(what); w.busy = Promise.resolve(HAPPENS[what](w, f)); return w.busy; };
  // Something happens in the middle of a write, or on a screen; now and then the person clicks any other button that is there, or shows the page a wrong file
  const aim = () => { if (left > 0 && rnd(3)) { f.flash.left = 1 + (rnd(2) ? rnd(40) : rnd(1500)); f.flash.torn = rnd(6); } }; f.cut = () => { happens(); setTimeout(aim, 3000); }; aim();
  w.event = async s => {
    if (s.id === 'work' && left > 0 && !rnd(6)) { setTimeout(() => { if (w.event) happens(); }, rnd(4000)); return false; } if (left > 0 && !rnd(9)) { await happens(); return true; } if (END.includes(s.id) || rnd(8)) return false;
    if (s.id === 'need-copy') { w.picks.push(w.puts('other.bin', stockImage({ mac: '02:00:00:00:00:07' }))); return false; } const b = one(s.buttons.filter(b => !/Open the photo page|Save|picpak/.test(b.text)).concat(s.leash ? [{ text: 'Stop here, and let' }] : [])); if (!b) return false; tell(`clicks "${b.text}" on ${s.id}`); await w.tries(b.text); return true;
  };
  const until = Date.now() + 50000; let ends = 0; while (Date.now() < until && ends < 2) { const s = await w.follow(END, { other, ms: 90000, till: () => Date.now() > until }).catch(e => { throw new Error(`${e.message} [${story.join(', ')}]`); }); if (!s) break; if (left <= 0) break; ends++; w.last = ''; if (left > 0) await happens(); await sleep(300); }
  await goodEnd(w, `life ${seed} [${story.join(', ')}]`).catch(e => { throw new Error(`${e.message} [${story.join(', ')}]`); });
};
const { RUNS = 9, FROM = 1 } = process.env; for (let i = +FROM; i < +FROM + +RUNS; i++) T[`life ${i}.`] = life(i);

run(T, 'INSTALLER CUTS PASSED');
