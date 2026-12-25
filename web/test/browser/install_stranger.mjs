// SPDX-License-Identifier: MIT
// What random lives of a stranger with one frame and some files have shown on the installer page (fifth fix round): install_stranger.mjs [name...]
// Files of which only the name says that something is the matter with them, one that comes slowly, what the page says at the end, and what stays as it is, however often somebody tries: a loose cable, a frame that is never heard.
import { check } from './common.mjs';
import { A, B, Unit, fresh, nameOf, program, run, stockImage, withShoebox } from './install/world.mjs';
import { SLOTS, outcome, wear } from '../helpers/sim.mjs';

const T = {}, sleep = ms => new Promise(r => setTimeout(r, ms)), has = (s, re, what) => check(re.test(s.title + '. ' + s.text), `${what}: ${s.title}. ${s.text.slice(0, 330)}`), not = (s, re, what) => check(!re.test(s.title + '. ' + s.text), `${what}: ${s.title}. ${s.text.slice(0, 330)}`);
const BACK = { welcome: 'Update it', newest: 'Bring the original', older: 'Bring the original' }, torn = f => { f.flash.b[0x4F000 + 30] ^= 1; return f; };      // the note on the frame cannot be read any more
/** One picture in the file has changed since it was saved. */
const bent = copy => { const b = Buffer.from(copy); b[0x3A0000] ^= 4; return b; };

for (const [what, make] of [['the note on the frame names it', copy => withShoebox(copy)], ['the note on the frame is damaged', copy => torn(withShoebox(copy))]]) T[`going back with a file that has changed since it was saved, and ${what}: the page says so before the yes`] = async open => {
  const copy = stockImage(), name = nameOf(A, copy), file = bent(copy), f = make(copy), w = await open([f], { copy: file, files: [[name, file]] }), s = await w.follow(['changed', 'older-copy', 'sure-back'], { other: BACK });
  has(s, /not as it was when it was saved.*in a second place\? Then choose that one/, 'it looks whole, and only its name says that it is not'); not(s, /older copy|newer copy/, 'it is not called an older one: the newer one would be this very file');
  const again = await w.follow('need-copy', { fresh: true }); has(again, /not the right file.*choose the other file/, 'the recommended button leads to another file'); check(!f.touched, 'nothing was written so far');
  const sure = await w.follow('sure-back', { other: { ...BACK, changed: 'There is no other one' } }); has(sure, /changed since it was saved, and you have chosen to use it all the same/, 'the last question says it once more'); not(sure, /right copy, and it is complete/, 'and does not call it complete');
  await w.follow('restored'); check(f.flash.b.equals(file), 'the frame is as in the file'); check(w.path.filter(p => p === 'changed').length === 2, 'asked once for each choice: ' + w.path.join(', '));
};
T['a file that has changed, and the same one in a second place is good: that one is taken without a question'] = async open => {
  const copy = stockImage(), name = nameOf(A, copy), f = withShoebox(copy), w = await open([f], { copy, files: [[name, bent(copy)]] }); w.picks.push(w.finds(name), w.puts(name.replace('.bin', '-2.bin'), copy));
  await w.follow('changed', { other: BACK }); const s = await w.follow('sure-back', { other: BACK }); has(s, /This is the right copy, and it is complete/, 'the good one'); await w.follow('restored'); check(f.flash.b.equals(copy), 'back, byte for byte');
};
T['a copy that names no frame, and its name says another one: it is refused'] = async open => {
  const copy = stockImage({ mac: null }), f = torn(withShoebox(copy, { both: true, image: copy })), name = nameOf(B, copy), w = await open([f], { copy, files: [[name, copy]] }); w.picks.push(w.puts(name, copy));
  await w.follow('need-copy', { other: BACK }); const s = await w.follow(['vouch', 'need-copy', 'sure-back'], { fresh: true, other: BACK }); check(s.id === 'need-copy', 'nobody is asked to answer for it: ' + s.id); has(s, /By its name .*020000000002.* is the copy of another frame, and nothing shows that it belongs to this one/, 'why'); check(!f.touched, 'untouched');
};
T['a copy that says itself that it is from this frame, under the name of another one: what is in it counts'] = async open => {
  const copy = stockImage(), other = stockImage({ size: 50000 }), f = torn(withShoebox(other, { image: other })), name = nameOf(B, copy), w = await open([f], { copy, files: [[name, copy]] }); w.picks.push(w.finds(name));
  const s = await w.follow(['vouch', 'need-copy'], { other: BACK, until: s => s.id === 'vouch' || /not the right file/.test(s.title) }); check(s.id === 'vouch', `nobody knows whether it is the right one, so the person is asked: ${s.title}`); has(s, /original software of this very frame/, 'and what is in it is said'); await w.follow('restored'); check(f.flash.b.equals(copy), 'back, byte for byte');
};
T['an update that goes over the original software, the note on the frame is damaged, and the copy names no frame: one yes, and then a way that works'] = async open => {
  const copy = stockImage({ mac: null }), f = torn(withShoebox(copy, { fw: '1.3.0', image: copy })), w = await open([f], { copy, files: [[nameOf(A, copy), copy]] }); await w.follow('vouch', { other: { welcome: 'Update it', older: 'Update Shoebox' } });
  const s = await w.follow(['trouble', 'vouch', 'installed', 'updated'], { fresh: true }); check(s.id === 'trouble', `not the same question once more: ${s.id}`); has(s, /note on the frame is damaged.*Bring the original software back with your copy first/, 'why the update does not go'); await w.follow('restored'); check(f.flash.b.equals(copy), 'the original is back, byte for byte');
};
T['a copy that is only in the cloud: the page shows that it waits for it'] = async open => {
  const copy = stockImage(), f = withShoebox(copy), w = await open([f], { copy, files: [[nameOf(A, copy), copy]] }); await w.follow('need-copy', { other: BACK });
  await w.page.evaluate(() => { const { arrayBuffer } = Blob.prototype; Blob.prototype.arrayBuffer = async function () { if (this.size < 1e6) return arrayBuffer.call(this); Blob.prototype.arrayBuffer = arrayBuffer; await new Promise(r => { window.__comes = r; }); return arrayBuffer.call(this); }; });
  await w.click('Choose my copy'); await sleep(1500); const s = await w.see(); check(s.id === 'work', `one and a half seconds after the choice, and the file has not come yet: "${s.title}"`); has(s, /only in your cloud folder\? Then your computer fetches it first/, 'and why that can take long'); await w.page.evaluate(() => window.__comes()); await w.follow('sure-back', { other: BACK });
};
T['right after an installation, and the step for a new owner is not done: the page does not say that nothing was changed'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }); await w.follow('need-copy', { other: { gift: 'It is for someone else' } }); const s = await w.follow('bye', { other: { 'need-copy': 'I cannot find that file' } }); not(s, /Nothing was changed|as it was before/, 'Shoebox was put on the frame a minute ago'); has(s, /That is all.*Shoebox is on your frame, and it works\. Only the step for a new owner was not done/, 'the end'); check(w.runs().startsWith('shoebox'), 'and it is so');
};
T['a cable that is loose: the page does not begin again and again without a word'] = async open => {
  const copy = stockImage(), f = fresh(), w = await open([f], { copy }); let n = 0; w.heads = t => { if (/^Reading the frame/.test(t) && n < 3) { n++; setTimeout(() => { f.pull(); setTimeout(() => f.plug(), 300); }, 500); } };
  const s = await w.follow(['trouble', 'save']); check(s.id === 'trouble' && n === 3, `gone ${n} times for a moment, always while the frame was read: ${s.id}`); has(s, /breaks off again and again.*had to begin that work again from the start.*it is loose, or it is damaged.*Take another USB cable.*Leave the frame as it is/, 'what it is, and what helps'); await w.follow('sure'); check(!f.touched, 'with a better one it goes on');
};
T['the computer has slept while the page waited for the frame, and then only a part of what the loader answers arrives: the page says that the connection is not good, and does not look again and again without a word'] = async open => {
  const f = fresh(), w = await open([f]), { command } = f; await w.follow('held', { until: s => s.id === 'held' }); await w.sleeps(); await sleep(2500); let n = 0; f.command = function (p) { const out = command.call(this, p); return this.loader && p[1] !== 8 ? [] : out; }; w.heads = t => { n += /^Looking at your frame/.test(t); };
  const s = await w.follow(['trouble', 'original'], { till: () => n > 4 }); check(s?.id === 'trouble', `said, and not only looked at again: ${s?.id}, ${w.path.join(', ')}`); has(s, /connection to the frame is not good.*Try again\. If it happens once more, unplug the frame, and plug it in again with another cable/, 'what it is, and what helps'); f.command = command; await w.follow('original');
};
T['the frame perhaps waits for good, and with the next try its loader answers, but its screen cannot be kept at rest: it is told to start, and the page does not say any more that it waits'] = async open => {
  const f = fresh(), w = await open([f]), { takes } = f.dog, WAITS = /Perhaps the frame is still waiting for this page/; f.dog.takes = () => 0; has(await w.follow('trouble'), WAITS, 'its button was held, and no watchdog runs'); f.dog.takes = takes; f.stuckPin = true;
  const s = await w.follow('trouble', { fresh: true }); has(s, /screen of the frame could not be made ready/, 'something else is wrong now'); not(s, WAITS, 'and it does not wait'); check(await w.started(), 'it has started'); f.stuckPin = false; await w.follow('original');
};
T['the frame perhaps waits for good, and somebody plugs in another one: that one is let go, and the page goes on saying that the first one waits'] = async open => {
  const f = fresh(), g = fresh(B), w = await open([f, g]), WAITS = /Perhaps the frame is still waiting for this page/; w.granted.push(0, 1); await w.reopens(); await w.follow('original'); f.pull(); f.dog.reset(); f.dog.takes = () => 0;
  has(await w.follow('trouble', { fresh: true }), WAITS, 'no watchdog can be set'); f.pull(); w.hand = 1; const s = await w.follow('trouble', { fresh: true, until: s => /another frame/.test(s.title) });
  check(f.loader && !f.dog.seconds, 'the first one still waits'); has(s, WAITS, 'and that is still said'); await w.click('Begin again from the start'); has(await w.follow('welcome'), WAITS, 'also on the first screen');
};
/** Its program works, but the computer never hears it: only the loader in the chip. */
const unheard = f => { const { handle } = f; f.handle = function (b) { return this.loader ? handle.call(this, b) : []; }; return f; }, REPAIR = { welcome: 'Repair it', 'need-copy': 'I cannot find that file', without: 'I agree' };
for (const [what, misses] of [['sees now that it does something', false], ['still sees nothing', true]]) T[`Shoebox was written anew without the copy, nobody hears it, and the person ${what}: it is not written once more by itself`] = async open => {
  const f = unheard(withShoebox(stockImage(), { photos: 1 })), w = await open([f], { copy: null, fast: 6 }); w.misses = true; await w.follow('save', { other: REPAIR }); await w.follow('starts', { other: REPAIR }); const n = f.flash.steps.length; check(n > 0, `Shoebox is there anew (${n} steps)`); w.misses = misses;
  if (!misses) { const s = await w.follow(['trouble', 'no-start'], { other: REPAIR }); check(s.id === 'trouble', 'it is listened to once more: ' + s.id); has(s, /does not answer.*Perhaps it works all the same/, 'and then'); await w.follow('bye', { other: REPAIR }); } else {
    const s = await w.follow('no-start', { other: REPAIR, till: () => f.flash.steps.length > n }); check(s, 'the person is asked first'); has(s, /put Shoebox on the frame anew, without your copy, and the frame still does nothing\. So it hardly helps to do the same once more/, 'and hears that this has not helped');
    await w.follow('save', { fresh: true, other: REPAIR, until: () => false, till: () => f.flash.steps.length > n }); check(w.path.filter(p => p === 'without').length === 2, 'only another yes does it once more'); return; }
  check(f.flash.steps.length === n, `nothing was written over (${f.flash.steps.length - n} steps)`);
};
T['the frame went back by itself, and was used for months with new pictures: "Try once more" says that they go, and that the copy does not have them'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy, fast: 6, fw: { fw: '1.4.0 dead' } }), f = w.frame; await w.follow('gave-up'); await w.follow('twice'); check(w.path.filter(p => p === 'sure').length === 1, 'right after the first try the second one asks nothing: ' + w.path.join(', ')); await w.follow('bye'); await w.reopens();
  f.flash.b.fill(0x5A, 0x3A0000, 0x3A8000); const n = f.flash.steps.length, s = await w.follow(['sure', 'installed', 'starts', 'twice'], { other: { 'gave-up': 'Try once more' } }); check(s.id === 'sure' && f.flash.steps.length === n, `asked before anything is written: ${s.id}, ${f.flash.steps.length - n} steps`); has(s, /pictures that the frame shows now go away.*new pictures, is not in that copy/, 'what is lost');
};
/** The cable comes out in the middle of a job, and the page stays open. The watchdog lets the frame start, its owner goes on with what runs there and puts another picture on it, and plugs it in again after so many minutes. -> from then on nothing was written: check() */
async function used(w, f, minutes) {
  f.alone(); await sleep(300); check(!f.loader && w.runs() === 'original', 'the original software runs on it'); f.flash.b.fill(0x5A, 0x3A0000, 0x3A8000); await w.page.evaluate(ms => { const now = Date.now; Date.now = () => now() + ms; }, minutes * 60000); await sleep(1500);
  const n = f.flash.steps.length, { path } = w; while (f.drawing) await sleep(100); f.plug(); return { from: path.length, silent: () => f.flash.steps.length === n, its: () => f.flash.b.subarray(0x3A0000, 0x3A8000).every(x => x === 0x5A) };
}
/** The cable comes out as soon as this is so, right before the next step in the memory. -> a question: has it? */
const cutWhen = (f, so) => { const { watch } = f.flash; let out = false; f.cut = () => { f.flash.left = Infinity; f.pull(); out = true; }; f.flash.watch = (...a) => { watch(...a); if (f.loader && so(...a)) { f.flash.watch = watch; f.flash.left = 0; } }; return () => out; };
for (const minutes of [10, 1]) {
  const asks = minutes > 5, end = asks ? 'the page that is still open asks once more, and writes nothing before the yes' : 'the page that is still open goes on by itself', time = asks ? 'ten minutes' : 'one minute';
  T[`an installation was cut off at its beginning, and the original software was used for ${time} since then: ${end}`] = async open => {
    const copy = stockImage(), w = await open([fresh()], { copy, fast: 6 }), f = w.frame; let n = 0; await w.follow([], { till: cutWhen(f, () => ++n > 6) }); check(f.touched, 'something was written already'); const u = await used(w, f, minutes);
    const s = await w.follow(['sure', 'installed']); check(asks ? s.id === 'sure' && u.silent() && u.its() : s.id === 'installed', `${s.id}: ${w.path.slice(u.from).join(', ')}`); if (!asks) return; has(s, /pictures that the frame shows now go away.*new pictures, is not in that copy/, 'what is lost'); await w.follow('installed'); check(w.runs().startsWith('shoebox'), 'and after another yes it goes on');
  };
  T[`going back was cut off when the original software could start already, and that was used for ${time} since then: ${end}`] = async open => {
    const copy = stockImage(), f = withShoebox(copy), w = await open([f], { copy, files: [[nameOf(A, copy), copy]], fast: 6 }); await w.follow([], { other: BACK, till: cutWhen(f, (what, at) => at < 0x350000 && outcome(f.flash, A).at(-1)?.project === 'PicPak') }); const u = await used(w, f, minutes);
    const s = await w.follow(['sure-back', 'restored'], { other: BACK }); check(asks ? s.id === 'sure-back' && u.silent() && u.its() : s.id === 'restored', `${s.id}: ${w.path.slice(u.from).join(', ')}`); if (!asks) { check(f.flash.b.equals(copy), 'back, byte for byte'); return; } has(s, /What is on the frame now is replaced, also its photos/, 'what is lost');
    await w.click('Stop here, and let'); await w.follow('bye'); check(u.silent() && u.its() && await w.started(), 'whoever stops there keeps the new pictures');
  };
  T[`a new Shoebox has not stayed, and the original software was used for ${time} since then, with the page still open: "Try once more" ${asks ? 'says first that the new pictures go' : 'needs no second yes'}`] = async open => {
    const copy = stockImage(), w = await open([fresh()], { copy, fast: 6, fw: { fw: '1.4.0 dead' } }), f = w.frame; await w.follow('gave-up'); f.pull(); const u = await used(w, f, minutes);
    const s = await w.follow(['sure', 'twice'], { other: { 'gave-up': 'Try once more' } }); check(asks ? s.id === 'sure' && u.silent() && u.its() : s.id === 'twice', `${s.id}: ${w.path.slice(u.from).join(', ')}`); if (asks) has(s, /new pictures, is not in that copy/, 'what is lost');
  };
}
T['going back was complete, only the start was missing, and the original software was used for ten minutes since then: the page that is still open writes nothing any more, and says that it is done'] = async open => {
  const copy = stockImage(), f = withShoebox(copy), w = await open([f], { copy, files: [[nameOf(A, copy), copy]], fast: 6 }), { signals } = f; let out = false;
  f.signals = function (...a) { if (out || !this.loader || !this.flash.b.equals(copy)) return signals.apply(this, a); out = true; this.pull(); };      // the cable comes out in the moment in which the frame is told to start
  await w.follow([], { other: BACK, till: () => out }); const u = await used(w, f, 10), s = await w.follow(['restored', 'sure-back'], { other: BACK }); check(s.id === 'restored' && u.silent() && u.its() && await w.started(), `${s.id}: ${w.path.slice(u.from).join(', ')}`);
  // Its pictures are others now than those in the copy, and this page has not looked
  not(s, /It is the same/, 'not more than is so'); has(s, /After the writing this page compared the frame with your copy: everything was the same, byte for byte\. If something has come on the frame since then, for example new pictures, it is still there/, 'what is said');
};
T['a repair without the copy was cut off, and the original software was used for ten minutes since then: that yes is over, and nothing is written'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { image: copy, fw: '1.5.0 dead', photos: 0 }), w = await open([f], { copy: null, fast: 6 }); let n = 0; await w.follow([], { other: REPAIR, till: cutWhen(f, () => ++n > 12) }); const u = await used(w, f, 10);
  const s = await w.follow(['need-copy', 'without', 'ready', 'starts'], { other: REPAIR }); check(s.id === 'need-copy' && u.silent(), `${s.id}: ${w.path.slice(u.from).join(', ')}`); const t = await w.follow(['trouble', 'ready'], { other: REPAIR }); check(t.id === 'trouble' && u.silent() && u.its(), `asked for the copy, and what is lost is said once more. Then the frame is started, and it does something: ${w.path.slice(u.from).join(', ')}`); has(t, /does something after all/, 'and so it is left alone');
};
// Going back ends with our settings and the note: the original starts already, and its owner can go on with it. This page stays open, and the computer sleeps. When the frame is there again its new pictures are in no copy
for (const [what, older, out] of [['our settings are still there', false, (step, at) => step === 'erase' && at === 0x4C000], ['all of it is written, from an older copy, and only the last look is missing', true, (step, at) => step === 'write' && at === 0x4F000]]) T[`the cable comes out at the end of going back, and the original software gets new pictures: the page that is still open asks before it writes over them (${what})`] = async open => {
  const copy = stockImage(), mine = older ? stockImage({ size: 50000 }) : copy, other = { ...BACK, 'older-copy': 'It is gone' };
  for (const yes of [false, true]) {
    const f = withShoebox(copy), w = await open([f], { copy: mine, files: [[nameOf(A, mine), mine]], fast: 4 }), { watch } = f.flash; if (older) w.picks.push(w.finds(nameOf(A, mine))); f.cut = () => f.pull();
    let done = false; f.flash.watch = (step, at, remains) => { watch(step, at, remains); if (done || !out(step, at)) return; done = true; if (step === 'erase') f.flash.left = 0; else setImmediate(() => f.pull()); };
    await w.follow('again', { other }); check(done && w.runs().startsWith('original') && f.flash.b.equals(mine) === older, `cut off when the original starts already: ${w.runs()}`); await w.sleeps(); f.flash.b.fill(0x5A, 0x3A0000, 0x3A8000); const now = Buffer.from(f.flash.b), n = f.flash.steps.length;
    const s = await w.follow(['sure-back', 'restored', 'trouble'], { fresh: true, other }); check(s.id === 'sure-back' && f.flash.steps.length === n, `asked before anything is written: ${s.id}, ${f.flash.steps.length - n} steps`); has(s, /What is on the frame now is replaced/, 'and what for');
    if (yes) { await w.follow('restored', { other }); check(f.flash.b.equals(mine), 'yes: as in the copy, byte for byte'); } else { await w.click('Stop here, and let the frame start again'); await w.follow('bye', { other }); check(f.flash.b.equals(now), 'no: everything is as it was, the new pictures, too'); }
  }
};
T['a memory that the page does not know, and no button that could help: it says what to do if the frame does not work'] = async open => {
  const b = stockImage(); for (const o of [0x50000, 0x1D0000]) { b.fill(0xFF, o, o + 0x180000); program('SomethingElse', '7', 50000, 30).copy(b, o); } let w = await open([new Unit(A, b)]), s = await w.follow('unknown'); has(s, /does nothing any more, begin again, and click .Repair it/, 'another program in both halves'); await w.click('Leave the frame as it is'); await w.follow('need-copy', { other: { bye: 'Begin again', welcome: 'Repair it', unknown: 'It does nothing any more' } }); check(w.path.filter(p => p === 'unknown').length === 2, 'and there the button is: ' + w.path.join(', '));
  w = await open([new Unit(A, Buffer.alloc(0x1000000, 0xFF))]); s = await w.follow('unknown', { other: { welcome: 'Repair it' } }); has(s, /this page cannot help it.*ask for help where you got this page/, 'nothing at all in it, not even the start program');
};

T['Shoebox runs, and in the other half of the memory is neither the original software nor a whole Shoebox: the page does not say that the original is there'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { both: true, fw: '1.3.0' }), half = SLOTS.find(o => o !== SLOTS[f.app.info.slot ?? outcome(f.flash, A).at(-1).slot]); f.flash.b.fill(0xFF, half, half + 0x1000); f.flash.b.fill(0xFF, half + 0x17F000, half + 0x180000); const w = await open([f], { copy, files: [[nameOf(A, copy), copy]] });
  const s = await w.follow('need-copy', { other: { welcome: 'Update it', older: 'Update Shoebox' } }); not(s, /as a reserve/, 'it is not'); has(s, /something that this page does not know\. Perhaps it is what is left of the original software/, 'why the copy is needed all the same');
  await w.click('I cannot find that file'); const n = await w.follow('no-copy', { fresh: true }); not(n, /the last one that there is/, 'and it is not the last one either'); has(n, /without your copy this page does not do it.*goes on working as it is/, 'what is so'); check(!f.touched, 'nothing was written'); await w.follow('ready', { other: { 'no-copy': 'I have found it' } }); check(f.app.info.fw === '1.5.0', 'with the copy it goes on: ' + f.app.info.fw);
};
T['two worn-out places among the pictures, and one where our settings were: going back gets to its end, and the last screen says what that means'] = async open => {
  const copy = stockImage(), f = withShoebox(copy), O = [0x3A0000, 0x900000, 0x4D000]; for (const o of O.slice(0, 2)) f.flash.b.fill(0x5A, o + 16, o + 200); wear(f.flash, new Map(O.map(o => [o, 'nothing']))); const was = Buffer.from(f.flash.b), want = Buffer.from(copy); for (const o of O) was.copy(want, o, o, o + 4096);
  const w = await open([f], { copy, files: [[nameOf(A, copy), copy]], fast: 6 }), s = await w.follow(['restored', 'trouble'], { other: BACK }); check(s.id === 'restored', `not a mistake that has to be repeated: ${s.id}`); check(f.flash.b.equals(want) && w.runs().startsWith('original'), 'the original is back, and everything but these three places is as in the copy');
  has(s, /All that the original software needs to start is the same, byte for byte\. But 2 small places in the memory for its pictures are worn out.*one of its pictures may be damaged.*may still be there.*Something small of Shoebox could not be erased.*nothing has to be done about it.*leave the frame as it is/, 'what is said'); not(s, /It is the same, byte for byte/, 'and not more than is so');
  await w.follow('bye'); await w.reopens(); const n = f.flash.steps.length, t = await w.follow('no-note', { other: BACK }); has(t, /told you, at the end of going back, that something of Shoebox could not be erased\? Then this is what was left over.*leave the frame as it is/, 'on another day'); await w.click('Leave the frame as it is'); await w.follow('bye'); check(f.flash.steps.length === n, 'nothing was written any more');
};

await run(T, 'WHAT RANDOM LIVES HAVE SHOWN: PASSED');
