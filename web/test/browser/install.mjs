// SPDX-License-Identifier: MIT
// The installer page with a person who only does what is on the screen (install/world.mjs): the four jobs from beginning to end, and everything that can go wrong on the way: install.mjs [name...]
// Where the cable, the power or the page goes in the middle of something: install_cuts.mjs
import { readFileSync, renameSync, rmSync, utimesSync, writeFileSync } from 'node:fs';
import { basename } from 'node:path';
import { at, check, log } from './common.mjs';
import { givesUp } from '../helpers/frame.mjs';
import { SLOTS, SLOT_SIZE } from '../helpers/sim.mjs';
import { A, B, Unit, begun, dead, fresh, gap, nameOf, pressesLate, program, run, stockImage, withShoebox } from './install/world.mjs';

const T = {}, sleep = ms => new Promise(r => setTimeout(r, ms)), has = (s, re, what) => check(re.test(s.title + '. ' + s.text), `${what}: ${s.title}. ${s.text.slice(0, 260)}`);
/** Somebody who has the frame with Shoebox already, and what the first screens need for that */
const OWNER = { welcome: 'Update it' }, mine = copy => ({ copy, files: [[nameOf(A, copy), copy]] });
const back = (f, copy) => check(f.flash.b.equals(copy), 'the memory of the frame is the copy, byte for byte');
const whole = (w, copy) => w.files().filter(f => readFileSync(f).equals(copy)).length;      // so many files have all of it
const steps = w => w.frame.flash.steps.length, same = (w, n, what = 'nothing was written') => check(steps(w) === n, `${what} (${steps(w) - n} steps)`);

// ---- the four jobs ----
T['install, from the first screen to the last'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }), s = await w.follow('ready');
  check(whole(w, copy) === 2 && new Set(w.files().map(f => basename(f))).size === 2, 'the copy is on the disk and on the stick, under two names: ' + w.files().map(f => basename(f)).join(', ')); check(w.runs().startsWith('shoebox') && w.frame.app?.info.update === 'confirmed', 'Shoebox runs and stays'); has(s, /Shoebox 1\.5\.0 is running/, 'the page says what the frame has said');
  check(w.frame.flash.b.subarray(0, 0x49000).equals(copy.subarray(0, 0x49000)), 'start program, table and settings of the original are untouched'); check(w.frame.flash.b.subarray(0x50000, 0x1D0000).equals(copy.subarray(0x50000, 0x1D0000)), 'and the original is still there, as the reserve');
  const { asked, locks, kept } = await w.page.evaluate(() => ({ asked: window.__asked, locks: window.__locks, kept: Object.entries(localStorage).join() })); check(asked >= 4 && locks === 0, `the computer was kept awake for each piece of work (${asked}), and not longer`); check(/^picpak\.copies\.picpak-original-020000000001-[0-9a-f]{16},2$/.test(kept), 'the browser keeps how many files were named for this copy, and nothing else: ' + kept);
  await w.page.close({ runBeforeUnload: true }); await sleep(600); check(!w.dialogs && w.page.isClosed(), 'the page can be closed without a question');
  check(w.order(['welcome', 'held', '(list of ports)', 'looking', 'original', 'why', 'work', 'save', '(where to save)', 'work', 'second', '(where to save)', 'work', 'sure', 'work', 'installed', 'gift', 'ready']), 'one step after the other: ' + w.path.join(', '));
};
T['install in a browser that cannot ask for a place'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy, plain: true }); await w.follow('check'); await sleep(1500); check(w.files().length === 1, 'the file is in the downloads'); w.picks.push(w.puts('other.bin', stockImage({ mac: B })), w.puts('half.bin', copy.subarray(0, 9e6)));
  has(await w.follow('check', { fresh: true }), /That file is not the copy/, 'another file'); await w.follow('sure'); check(w.path.includes('second-self'), 'the second copy is made by hand'); await w.follow('ready'); check(w.runs().startsWith('shoebox'), 'installed');
};
T['a frame whose radio has never been on: copy, install, and back'] = async open => {
  const copy = stockImage({ mac: null }), w = await open([fresh(A, { mac: null })], { copy }); await w.follow('ready'); check(w.runs().startsWith('shoebox'), 'its copy does not say whose it is, but it was made from this very frame just now'); await w.reopens();
  await w.follow('restored', { other: { ...OWNER, newest: 'Bring the original' } }); check(!w.path.includes('trouble') && !w.path.includes('vouch'), 'and the note on the frame names it: ' + w.path.join(', ')); back(w.frame, copy);
};
T['update: one button, and no copy is needed when both halves hold Shoebox'] = async open => {
  for (const [fw, brings] of [['1.3.0', '1.5.0'], ['1.4.0', '1.5.0'], ['1.5.0', '1.5.1']]) {
    const copy = stockImage(), f = withShoebox(copy, { fw, both: true }), w = await open([f], { copy, fw: { fw: brings } }), n = v => v.replace(/\./g, '\\.'); let s = await w.follow('older', { other: OWNER }); has(s, new RegExp(`${n(fw)}.*${n(brings)}`), 'which versions'); s = await w.follow('ready'); has(s, new RegExp(`update is done.*${n(brings)} is running, and its 3 photos are there`), 'done');
    check(!w.path.some(p => /copy|which file/.test(p)), 'no file was asked for'); check(f.app.photos.length === 3 && f.app.info.fw === brings, 'the photos are there');
  }
};
T['update over the original: only with the right copy'] = async open => {
  const copy = stockImage(), changed = Buffer.from(copy), f = withShoebox(copy, { fw: '1.3.0' }), w = await open([f], mine(copy)); changed[0x400000] ^= 1; const [broken, program1] = [0x1000, 0x50000 + 20000].map(o => { const b = Buffer.from(copy); b[o] ^= 1; return b; });
  await w.follow('need-copy', { other: OWNER }); const n = steps(w);
  for (const [name, bytes, re] of [['holiday.jpg', Buffer.alloc(5000, 7), /“holiday\.jpg” is not a copy of a frame.*wrong size/], ['half.bin', copy.subarray(0, 9e6), /wrong size/], ['damaged.bin', broken, /start program is damaged/], ['damaged too.bin', program1, /not the copy that was saved before Shoebox/], ['other-frame.bin', stockImage({ mac: B }), /belongs to another frame \(02:00:00:00:00:02\)/], ['earlier.bin', changed, /not the copy that was saved before Shoebox/]]) {
    w.picks.push(w.puts(name, bytes)); const s = await w.follow('need-copy', { fresh: true }); has(s, re, name); check(s.title === 'This is not the right file', s.title);
  }
  same(w, n); await w.unreadable(); w.picks.push(w.finds(nameOf(A, copy))); has(await w.follow('need-copy', { fresh: true }), /cannot open.*cloud folder/, 'a file that cannot be read');
  await w.follow('ready'); check(f.app.photos.length === 3 && f.app.info.fw === '1.5.0' && f.app.info.other === 'shoebox' || f.app.other() === 'shoebox', 'updated, and the photo page can do it from now on');
};
T['back to the original, from the own copy'] = async open => {
  const copy = stockImage({ active: 1 }), f = withShoebox(copy, { image: copy }), w = await open([f], mine(copy)); await w.follow('sure-back', { other: { ...OWNER, newest: 'Bring the original' } }); const s = await w.follow('restored'); has(s, /byte for byte/, 'the last screen'); back(f, copy);
  await w.follow('bye'); f.pull(); await sleep(300); f.press(); check(f.running?.project === 'PicPak' && !f.loader, 'and after a press of its button it works');
};
T['a frame for somebody else: first skipped, later from the menu'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }); await w.follow('ready'); check(w.path.includes('gift') && w.frame.app.other() === 'original', 'skipped: the original is still on the frame'); await w.reopens();
  const s = await w.follow('newest', { other: OWNER }); has(s, /for someone else\? If you install Shoebox again, later updates need only the photo page/, 'the menu offers it'); await w.follow('ready', { other: { newest: 'Install Shoebox again' } });
  check(w.frame.app.other() === 'shoebox' && w.saved(copy), 'now both halves hold Shoebox, and the original is in the copy');
};
T['a frame for somebody else: right after the installation'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }); await w.follow('gift'); const n = steps(w); w.picks.push(w.puts('wrong.bin', stockImage({ mac: B })));
  await w.follow('need-copy', { other: { gift: 'It is for someone else' } }); has(await w.follow('need-copy', { fresh: true }), /not the right file.*another frame/, 'a wrong copy is refused'); same(w, n); const s = await w.follow('ready'); has(s, /ready for its new owner.*Later updates need only the photo page.*belongs to this frame, and now the original software is nowhere else.*give it to the new owner, or keep it for them.*picpak-original-.*private/, 'done');
  check(w.frame.app.other() === 'shoebox', 'both halves hold Shoebox'); check(w.path.filter(p => p === '(which file)').length === 2, 'the copy had to be chosen again');
};
T['a frame for somebody else: without the copy it is refused, and the frame works on'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }); await w.follow('gift'); for (const f of w.files()) rmSync(f); const n = steps(w), s = await w.follow('no-copy', { other: { gift: 'It is for someone else' } }); has(s, /last one that there is.*goes on working as it is/, 'refused'); await w.follow('bye'); same(w, n); check(w.runs().startsWith('shoebox') && w.kept(copy), 'the frame works, and the original is still on it');
};
T['nothing starts any more: the repair'] = async open => {
  const copy = stockImage(), f = dead(copy), w = await open([f], mine(copy)), s = await w.follow('dead'); has(s, /can be repaired.*photos that you have put on the frame go away/, 'what the person reads'); await w.follow('restored'); back(f, copy); await w.follow('bye');
};
T['cut off in the first moments of an installation, or in the last ones of going back: it looks the same, and both are offered'] = async open => {
  const copy = stockImage(), says = s => { has(s, /not finished.*original software is complete, and it is what starts.*was just coming on this frame, or it was just being taken off.*cannot see which.*Choose what you want.*photos of yours are still in the memory of the frame, they go away with both/, 'said'); return s.buttons.map(b => (b.first ? '* ' : '') + b.text).join(' / '); };
  let f = begun(copy), w = await open([f], mine(copy)), b = says(await w.follow('begun')); check(b === '* Put Shoebox on the frame / Bring everything back as it was before Shoebox…', 'come to install: ' + b); await w.follow('ready'); check(w.path.includes('sure') && w.runs().startsWith('shoebox'), 'asked once more, and installed');
  f = begun(copy); w = await open([f], mine(copy)); b = says(await w.follow('begun', { other: OWNER })); check(b === '* Bring everything back as it was before Shoebox… / Put Shoebox on the frame', 'come to go back: ' + b); await w.follow('restored'); check(w.path.includes('sure-back'), 'asked once more'); back(f, copy);
};
T['the Shoebox on the frame is damaged, and the original starts: nobody was going back, and the photos that are still in the memory do not go without a word'] = async open => {
  const copy = stockImage(); for (const [other, end, runs] of [[{}, 'ready', 'shoebox'], [{ begun: 'Bring everything back' }, 'restored', 'original']]) {
    const f = withShoebox(copy); f.flash.b.fill(0xFF, 0x1D0000, 0x1D1000); f.boot(); const w = await open([f], mine(copy)), s = await w.follow(['begun', 'going-back']);
    has(s, /not finished.*Or the Shoebox on it is damaged.*photos of yours are still in the memory of the frame, they go away with both/, 'what the person reads'); check(!/Nothing is lost/.test(s.text), 'and not that nothing is lost'); await w.follow(end, { other }); check(w.runs().startsWith(runs), w.runs());
  }
};
T['Shoebox does not start any more, and the person says so'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.5.0 dead', both: 'dead' }), w = await open([f], { ...mine(copy), fast: 6 }); await w.follow('restored', { other: OWNER }); check(w.order(['starts', 'trouble', 'starts', 'no-start', 'need-copy', 'sure-back', 'restored']), 'only after another try, with another cable: ' + w.path.join(', ')); back(f, copy);
};
/** Shoebox starts for the first time, and works, but this page does not hear it. */
const UNHEARD = {
  'the cable comes out too early': (w, f) => { const { app } = f; app.lose = () => true; setTimeout(() => { f.pull(); app.lose = () => false; }, 1500); }, 'the photo page in another window is quicker': w => { w.taken = true; setTimeout(() => { w.taken = false; }, 12000); },
};
for (const [what, happens] of Object.entries(UNHEARD)) T[`Shoebox works, but nobody hears it or notices its light: ${what}`] = async open => {
  const w = await open([fresh()], { copy: stockImage(), fast: 6 }), f = w.frame, { boot } = f; let first = true; w.misses = true; f.boot = function () { boot.call(this); if (first && this.app) { first = false; happens(w, f); } };
  const s = await w.follow('starts', { until: s => { check(f.app && !f.app.photos.length, 'it works, and has no photos: a press changes nothing on its screen'); return s; } }); has(s, /Press the round button three times.*small light.*flashes very briefly.*Without photos on the frame it stays/, 'the question'); has(await w.follow('trouble'), /does not answer.*Everything is written already.*another USB cable.*another USB socket/, 'nobody has seen anything');
  await w.follow('ready'); check(w.runs().startsWith('shoebox') && !w.path.includes('no-start'), 'nothing was taken off the frame: ' + w.path.join(', '));
};

/** Somebody whose frame does nothing any more, also after charging it, and has a copy */
const NOTHING = { welcome: 'Repair it' };
T['the guide says what a person sees, step by step'] = async open => {
  const guide = readFileSync(at('../../../docs/INSTALL.md'), 'utf8'), named = title => [...guide.split(`\n## ${title}\n`)[1].split('\n## ')[0].replace(/\s+/g, ' ').matchAll(/"([^"]+)"/g)].map(m => m[1].replace(/[.,:]$/, ''));
  // What only some people see, and what the page shows while it works
  const some = ['Please open this page in Chrome or Edge', 'Please look at the frame: is its picture still changing?', 'The picture stands still', 'Put Shoebox on the frame once more, without your copy?'], short = /^(Looking at|Reading|Saving|Opening|Checking|Installing|Updating|The new Shoebox starts|Shoebox starts|Bringing the)/, first = named('Step by step');
  const copy = stockImage(), OWNS = { welcome: 'Update it, or go back to the original software' };
  for (const [title, f, other, end] of [['Step by step', fresh(), {}, 'ready'], ['Updating Shoebox', withShoebox(copy, { fw: '1.3.0' }), OWNS, 'ready'], ['Going back to the original software', withShoebox(copy), { ...OWNS, newest: 'Bring the original software back…' }, 'restored']]) {
    const w = await open([f], f.app ? mine(copy) : { copy }), s = await w.follow(end, { other }), sees = [...w.words.slice(0, w.words.lastIndexOf(s.title) + 1), ...s.buttons.filter(b => b.first).map(b => b.text)], says = named(title).filter(t => !some.includes(t));
    let i = 0; for (const t of sees) if (t === says[i]) i++; check(i === says.length, `${title}: all ${says.length} titles and buttons come in this order${i < says.length ? ', but not ' + says[i] : ''}`);
    const more = sees.filter(t => !says.includes(t) && !first.includes(t) && !short.test(t) && !(end === 'restored' && t === 'Finish')); check(!more.length, `and nothing else: ${more.join(' | ')}`);
  }
};
T['a frame that does nothing any more, from the first screen'] = async open => {
  const copy = stockImage(), f = dead(copy); let w = await open([f], mine(copy)); has(await w.follow('nothing', { other: NOTHING }), /Perhaps only its battery is empty.*Charge the frame.*need your copy/, 'the simple things first');
  await w.follow('welcome', { other: { nothing: 'It works again' }, fresh: true }); await w.follow('restored', { other: NOTHING }); check(w.path.includes('dead'), w.path.join(', ')); back(f, copy);
  const ours = withShoebox(copy, { fw: '1.5.0 dead', both: 'dead' }); w = await open([ours], { ...mine(copy), fast: 6 }); await w.follow('restored', { other: NOTHING }); check(w.order(['nothing', 'starts', 'no-start', 'need-copy', 'restored']), 'Shoebox gets one more chance to start: ' + w.path.join(', ')); back(ours, copy);
  const works = withShoebox(copy); w = await open([works], mine(copy)); await w.follow('newest', { other: NOTHING }); await w.follow('bye'); check(!works.touched, 'one that works after all is left as it is');
};
T['the original software does nothing, and somebody has a copy from when it worked'] = async open => {
  const copy = stockImage(), f = fresh(); f.flash.b.fill(0x11, 0x9000, 0xF000); const w = await open([f], mine(copy)), offers = s => s.buttons.some(b => /does nothing any more/.test(b.text)); check(!offers(await w.follow('original')), 'not offered to somebody whose frame works'); await w.click('Stop here, and let'); await w.follow('bye');
  await w.click('Begin again'); check(offers(await w.follow('original', { other: NOTHING })), 'offered to somebody who has come for that'); await w.follow('restored', { other: { original: 'It does nothing any more' } }); back(f, copy);
};

// ---- the way to the frame ----
T['the list of frames is empty: cancelled, then with help'] = async open => {
  const w = await open([fresh()]), lists = w.lists; let n = 0; w.lists = async function () { return n++ ? lists.call(this) : -1; }; w.moves = async () => false; const s = await w.follow('none'); has(s, /Press the button on the frame.*Take another cable.*another USB socket.*Charge.*Did no list open at all\? Then this browser may not be allowed to use USB devices.*Take another computer/, 'four things to try, and what it is if there is no list');
  delete w.moves; await w.follow('original'); check(w.path.includes('none'), 'and after a press of the button it is there: ' + w.path.join(', '));
};
T['a cable that can only charge, and the button was held down: the frame waits, with a button that does nothing. That is said, and with another cable the page finds it, and lets it go'] = async open => {
  const f = fresh(), w = await open([f]); Object.defineProperty(f, 'there', { get: () => false, configurable: true }); const s = await w.follow('none'), { boots } = f; f.press(); check(f.loader && !f.dog.seconds && f.boots === boots, 'it waits for good, and its button does nothing');
  has(s, /Have you held the button down while the cable went in\? Then the frame may be waiting for this page now, and as long as it does that its button does nothing\. It is not broken, but waiting costs battery\. So do not leave it like that: plug it in with a cable that carries data\./, 'and that is said');
  delete f.there; f.pull(); f.plug(); await w.follow('original'); check(f.dog.seconds > 0 && !f.cuts.length, 'with another cable it is found: ' + w.path.join(', ')); await w.click('Stop here, and let'); await w.follow('bye'); check(await w.started() && !f.touched, 'and let go');
};
T['what the frame says cannot be right, also after somebody has said that its picture stands still: it is not taken for one that says nothing'] = async open => {
  for (const mute of [false, true]) {
    const copy = stockImage(), f = withShoebox(copy), w = await open([f], mine(copy)), { handle, signals } = f; let hears = !mute, lines = 0; f.after = app => { app.info.interval = 17; }; f.handle = function (b) { const out = handle.call(this, b); return hears || this.loader ? out : []; }; f.signals = function (...a) { lines++; return signals.apply(this, a); };
    const other = { ...OWNER, still: async () => { hears = true; await w.click('The picture stands still'); } }, s = await w.follow('trouble', { other }); check(!mute || w.path.includes('still'), w.path.join(', ')); has(s, /That did not work.*sent an answer that cannot be right.*press its button once\. If this message stays, ask for help where you got this page.*Nothing was changed on your frame/, 'said'); check(!f.loader && !lines && !f.touched, 'it is left alone');
    f.after = null; f.pull(); f.plug(); f.press(); await w.follow('newest', { other }); check(f.app.photos.length === 3, 'done as it says, and what it says is right now: the page goes on. ' + w.path.slice(-4).join(', '));
  }
};
T['the original software says nothing: the person looks at the picture first'] = async open => {
  const f = fresh(), w = await open([f]), { moves } = w; w.moves = async s => (s.id === 'held' ? false : moves.call(w, s));      // the button is only pressed, not held down
  const s = await w.follow('still'); has(s, /is its picture still changing\?.*Wait until nothing moves/, 'the question'); check(!f.loader, 'until then it is left alone'); await w.follow('original'); check(!f.drawing || f.loader, 'then the page takes it in hand: ' + w.path.join(', '));
};
T['the original software, and the button is pressed only when the cable is in: the page says what goes wrong easily, and interrupts no picture'] = async open => {
  const f = fresh(), w = await open([f]); pressesLate(w, 1); const s = await w.follow(['hold', 'once', 'original']); check(s.id === 'hold', 'first the same way once more: ' + w.path.join(', '));
  has(s, /This page has seen your frame, but the frame was not waiting for it\. Perhaps it was one of the mistakes below\. So please try it once more, slowly.*What goes wrong easily: the cable is in before the button is down, or the button is let go before the cable is in/, 'it says'); await w.follow('original'); check(!f.cuts.length && !w.path.includes('once'), `and with the button held down it goes on, and ${f.cuts.length} pictures were interrupted: ${w.path.join(', ')}`);
};
/** On the last way the frame is reset one second after its port has appeared (web/src/approach.js, SEEN), by the clock of the page: not before a program of ours could have answered, and not two or three seconds later, as it was before. The rest is for a busy computer. */
const SECOND = ms => ms >= 900 && ms < 2000;
/** What the page asks a frame whose program runs, from now on: [so many questions for the loader in the chip, so many for a program of ours]. The first ones take time that this way does not have, and are left out if enter() is told since when the port is there (came). */
const asked = f => { const n = [0, 0], { handle } = f; f.handle = function (b) { if (!this.loader) n[b[0] === 0xC0 ? 0 : 1]++; return handle.call(this, b); }; return n; };
T['the original software, and the button never comes in time: only the last way interrupts a picture, and it says so before'] = async open => {
  const f = fresh(), w = await open([f]), said = []; w.event = async s => { said.push(`${s.title} ${s.text}`); return false; }; pressesLate(w); const s = await w.follow('once'), n = f.boots; check(w.order(['held', 'still', 'hold', 'still', 'hold', 'still', 'once']) && !f.cuts.length, 'the held button first, and twice more: ' + w.path.join(', '));
  has(s, /The other way has not worked, so here is the last one.*your frame wakes up, and begins to change its picture\. A moment later this page stops that, in the middle of the picture\..*the original software switches the connection off.*half changed, until the next one is drawn\. Nobody has measured whether that does the screen any harm\..*Would you rather not do that\? Then try the way from before once more/, 'what happens there');
  check(!said.some(t => /not good for the screen/.test(t)), 'and nothing before says the opposite'); check(/That has not worked this time either\. Please try this way once more/.test(said.filter(t => /^Plug the frame in again, with its button held down/.test(t)).at(-1)), 'the second time the screen does not look as if nothing had happened');
  const q = asked(f); await w.follow('original'); check(!q[0] && q[1], `only a program of ours was asked before, ${q[1]} times, and the loader ${q[0]} times`); check(f.cuts.length === 1 && SECOND(f.cuts[0]) && f.boots === n + 1, `one picture was interrupted, ${f.cuts} ms after the port had appeared`);
};
T['the last way, and the person would rather not press the button: with the button held down it goes on as well'] = async open => {
  const f = fresh(), w = await open([f]); pressesLate(w); const { hands } = w; w.hands = async s => { if (s.id !== 'once') return hands.call(w, s); f.pull(); f.plug({ button: true }); return true; }; await w.follow('original'); check(!f.cuts.length && w.path.includes('once'), `no picture was interrupted: ${w.path.slice(-4).join(', ')}`);
};
T['the last way leads nowhere: after two pictures that were interrupted the page stops, and says what else can help'] = async open => {
  const f = fresh(), w = await open([f]), { signals } = f; pressesLate(w); f.signals = function (s, ms) { const { loader } = this; signals.call(this, s, ms); if (this.loader && !loader) this.boot(); };      // its program starts again each time, and not its loader
  const s = await w.follow('trouble', { ms: 200000 }); check(s.title === 'The frame does not answer' && f.cuts.length === 2 && f.cuts.every(SECOND) && w.path.filter(p => p === 'once').length === 2, `${f.cuts.length} times, ${f.cuts} ms after the port had appeared: ${w.path.join(', ')}`); has(s, /Nothing was changed on your frame.*another USB cable, or into another USB socket/, 'then'); check(!f.touched, 'untouched');
};
T['"nothing at all" was said, and then the frame was started once more: that word is over, and nobody interrupts its picture'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { photos: 1 }), { handle } = f, w = await open([f], { ...mine(copy), fast: 4 }); f.handle = function (b) { return this.loader ? handle.call(this, b) : []; }; w.misses = true; pressesLate(w); let word = false;
  await w.follow('hold', { other: { ...NOTHING, starts: async () => { word = true; f.pull(); f.slow = 9000; await w.click('No, nothing at all'); } }, until: () => word }); const n = w.path.length; await w.follow(['still', 'no-start', 'need-copy', 'trouble'], { fresh: true, other: NOTHING }); check(!f.loader && f.drawing && w.path.slice(n).includes('still'), 'it draws, and the person is asked once more: ' + w.path.slice(n).join(', '));
};
T['the button is pressed once more just before "The picture stands still": that word is about the picture before, and nobody interrupts the new one'] = async open => {
  const f = fresh(), w = await open([f]); pressesLate(w, 1); let n = 0; const s = await w.follow(['original', 'hold'], { other: { still: async () => { while (f.drawing) await sleep(100); f.press(); n = f.boots; await sleep(300); await w.click('The picture stands still'); } }, only: ['welcome', 'held', 'still'] });
  check(s.id === 'hold' && f.drawing && f.boots === n && !f.cuts.length, `it draws, and the page goes on with another way: ${w.path.join(', ')}`); await sleep(1500); check((await w.see()).id === 'hold' && !f.cuts.length, 'also while it is there'); await w.follow('original'); check(!f.cuts.length, 'no picture was interrupted: ' + w.path.slice(-3).join(', '));
};
T['two frames are plugged in'] = async open => {
  const copy = stockImage(), a = withShoebox(copy), b = withShoebox(stockImage({ mac: B }), { mac: B }), w = await open([a, b], mine(copy)); w.granted.push(0, 1); await w.reopens(); a.plug(); a.press(); b.plug(); b.press(); const s = await w.follow('two', { other: OWNER }); has(s, /cannot tell which one/, 'asked'); check(!b.loader && !a.loader, 'both are left alone'); await w.follow('newest'); check(!b.cable, 'one is left');
};
T['another frame is plugged in instead'] = async open => {
  const a = fresh(), b = fresh(B), w = await open([a, b]); w.granted.push(0, 1); await w.reopens(); await w.follow('second'); a.pull(); w.hand = 1; const n = b.flash.steps.length, s = await w.follow('trouble'); has(s, /This is another frame.*Unplug this one/, 'noticed'); w.hand = 0; check(b.flash.steps.length === n, 'nothing was written to it');
  check(await w.started(b), 'and it starts again'); await w.follow('ready'); check(b.flash.b.equals(stockImage({ mac: B })) || b.flash.steps.length === n, 'the right one was installed'); check(w.runs().startsWith('shoebox'), 'to the end');
};
T['another program uses the frame'] = async open => {
  const copy = stockImage(), w = await open([withShoebox(copy)], mine(copy)); w.taken = true; const s = await w.follow('trouble', { other: OWNER }); has(s, /Another window or program is using the frame.*picpak\.html/, 'said'); w.taken = false; await w.follow('newest'); check(true, 'closed, and tried again');
};
T['something else than a PICPAK frame'] = async open => {
  const f = new Unit('02:00:00:00:00:09', stockImage(), { chip: 's3' }), w = await open([f]), s = await w.follow('trouble'); has(s, /This is not a PICPAK frame/, 'said'); check(!f.touched && f.regWrites === 0 && !f.dog.seconds, 'nothing written, no register touched'); check(f.loader, 'its button was held when it was plugged in, so it stays in its loader until it is unplugged: what helps against that on our chip nobody tries on another one');
};
T['a browser that cannot do it'] = async open => { const w = await open([], { deaf: true }), s = await w.see(); check(s.id === 'browser' && !s.buttons.length, s.title); has(s, /Chrome.*Edge.*phone/, 'what to do'); };
T['a frame that draws is not disturbed'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.3.0', both: true }), w = await open([f], mine(copy)); f.slow = 4000; await w.follow('older', { other: OWNER }); const s = await w.follow('ready'); has(s, /update is done/, 'every time it waited until the picture stood still, see the last line');
};
T['a very old Shoebox'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.1.0' }), w = await open([f], mine(copy)); has(await w.follow('trouble', { other: OWNER }), /too old.*original software has to come back/, 'said'); await w.follow('restored'); back(f, copy);
};
T['Shoebox has crashed several times: help first, then back to the original'] = async open => {
  const copy = stockImage(), f = withShoebox(copy), w = await open([f], mine(copy)); f.says = { safe_mode: true }; let s = await w.follow('trouble', { other: OWNER }); has(s, /stopped several times.*Unplug the frame, and wait half a minute.*Look again/, 'help'); check(!s.buttons.some(b => /original/.test(b.text)), 'going back is not offered yet');
  const n = steps(w); await w.follow('restored'); check(w.path.filter(p => p === 'trouble').length === 3, 'after three looks that did not help it is recommended: ' + w.path.join(', ')); back(f, copy); check(n === 0, 'until then nothing was written');
};
T['Shoebox has crashed several times, and the help helps'] = async open => {
  const copy = stockImage(), f = withShoebox(copy), w = await open([f], mine(copy)); f.says = { safe_mode: true }; await w.follow('trouble', { other: OWNER }); f.says = undefined; const s = await w.follow('newest'); check(!f.touched, s.title);
};

// ---- the copy ----
/** The disks of these tests, and of copy.test.mjs, are made up. What the page relies on is measured here in a real browser: how it writes, in its private file system, which needs no window for choosing a place; and what becomes of a file
 *  from the window for opening, with one on this disk. (The window for saving itself cannot be opened by a test. That it empties a file at once is what the rules of the browsers say.) */
T['a real browser: a file has what it had until the writing has ended, and one that was chosen can be read when it is back, but not when it was changed'] = async open => {
  const w = await open([]), c = await w.browser.newContext(), tab = async () => { const p = await c.newPage(); await p.route('**/*', r => r.fulfill({ contentType: 'text/html', body: '<input type="file">' })); await p.goto('http://localhost/'); return p; }, p = await tab();
  const r = await p.evaluate(async () => {
    const f = await (await navigator.storage.getDirectory()).getFileHandle('there.bin', { create: true }), text = async () => (await f.getFile()).text(), r = { made: await text() }, how = p => p.then(() => 'done', e => e.name);
    let s = await f.createWritable(); await s.write('half'); r.fresh = await text(); await s.abort(); r.given = await text(); s = await f.createWritable(); await s.write('a letter'); await s.close(); r.put = await text();
    s = await f.createWritable(); await s.write('x'); r.during = await text(); await s.abort(); r.aborted = await text();
    s = await f.createWritable(); await s.write('x'); r.wrong = await how(s.write({ type: 'seek' })); r.close = await how(s.close()); r.failed = await text(); window.left = await f.createWritable(); await window.left.write('x'); return r;
  });
  check(r.made === '' && r.fresh === '' && r.given === '', 'a new file is empty until the end of the writing, and stays so if there is none'); check(r.put === 'a letter' && r.during === 'a letter' && r.aborted === 'a letter', 'one that was there has what it had while it is written, and after giving up');
  check(r.wrong !== 'done' && r.close !== 'done' && r.failed === 'a letter', `and after an error in the middle (${r.wrong}); then the writing cannot be ended as if nothing had been (${r.close})`); const q = await tab(); await p.close();
  check(await q.evaluate(async () => (await (await (await navigator.storage.getDirectory()).getFileHandle('there.bin')).getFile()).text()) === 'a letter', 'and if the page is closed in the middle of it');
  const file = w.puts('chosen.bin', 'a letter'), reads = () => q.evaluate(async () => { try { return await document.querySelector('input').files[0].text(); } catch (e) { return e.name; } }), later = new Date(Date.now() + 9000), said = []; await q.setInputFiles('input', file);
  said.push(await reads()); renameSync(file, file + '.away'); said.push(await reads()); renameSync(file + '.away', file); said.push(await reads()); writeFileSync(file, 'another!'); utimesSync(file, later, later); said.push(await reads());
  check(said.join() === 'a letter,NotFoundError,a letter,NotReadableError', 'a chosen file: there, the stick is out, it is in again, and then something else is in the file: ' + said.join()); await c.close();
};
T['saving: cancelled, no room, damaged, the stick comes out, the browser asks for a permission'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy, fast: 4 }), { disk } = w, { saves } = w, n = steps(w), calm = () => { for (const k of Object.keys(disk)) delete disk[k]; }, held = () => { check(!w.spoiled.length, 'no file was deleted, emptied or replaced'); same(w, n); };
  for (const screen of ['save', 'second']) {
    await w.follow(screen); w.saves = () => null; has(await w.follow(screen, { fresh: true }), /Nothing was saved.*click the button again/, 'cancelled'); w.saves = saves;
    for (const [how, re] of [['full', /could not be saved there.*empty file “picpak-original-[^”]*”.*you can delete it.*choose another place/], ['torn', /could not be saved there.*USB stick came out/]]) { disk[how] = true; has(await w.follow([screen, screen + '-self'], { fresh: true }), re, how); calm(); await w.follow(screen, { other: { [screen + '-self']: 'Choose another place' } }); held(); }
    // It is there, but this page could not read it back. As soon as that is put right it is read once more, and the same file counts
    for (const [how, re] of [['pulled', /cannot read the saved file.*not there now.*plug the stick in again.*leaves every file as it is, and deletes none.*still in this page/], ['denied', /cannot read the saved file.*browser does not let this page open it/]]) {
      disk[how] = true; const before = w.files().length; has(await w.follow('doubt'), re, how); held(); if (how === 'pulled') calm(); if (screen === 'second' || how === 'denied') break; await w.click('Save the copy once more'); has(await w.follow('save'), /does not count, but this page has left it as it is/, 'or it is given up'); check(w.files().length === before + 1, 'and it is still there');
    }
    if (screen === 'save') await w.follow('second'); else await w.follow('sure'); check(w.path.includes('(may it read the file?)') || screen === 'second', 'the browser was asked for the permission');
  }
  check(whole(w, copy) >= 2 && !w.frame.touched, `${w.files().length} files, ${whole(w, copy)} of them whole, and nothing was written to the frame so far`);
};
T['a saved file has one wrong byte, or half of it is missing: it stays as it is, and does not count'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy, fast: 4 }), { disk } = w; for (const [screen, how] of [['save', 'bad'], ['second', 'short']]) {
    await w.follow(screen); const had = w.files().length; disk[how] = true; const s = await w.follow('doubt'); has(s, /not the same as the copy.*or a part of it is missing.*leaves every file as it is, and deletes none.*only counts.*still in this page/, how); check(s.buttons.find(b => b.first).text === 'Save the copy once more…', 'another file is recommended'); disk[how] = false; const odd = w.files().find(f => !readFileSync(f).equals(copy)), was = readFileSync(odd);
    await w.follow('doubt', { fresh: true, other: { doubt: 'Read it once more' } }); has(await w.follow(screen), /does not count, but this page has left it as it is/, 'and it says so'); check(readFileSync(odd).equals(was) && w.files().length === had + 1, 'it is as it was'); rmSync(odd);
  }
  await w.follow('ready'); check(whole(w, copy) === 2, 'in the end there are two good ones');
};
T['the file with the first copy is chosen for the second one: the browser empties it before the page hears of it'] = async open => {
  const copy = stockImage(), begins = async () => { const w = await open([fresh()], { copy, fast: 4 }), { saves } = w; await w.follow('second'); const [first] = w.files(); let name; w.saves = async n => { name = n; return first; }; return { w, first, name: () => name, elsewhere: () => { w.saves = saves; } }; };
  const a = await begins(); has(await a.w.follow('second', { fresh: true }), /file that you had already.*in it once more, and it is complete.*second one has to go to another place/, 'said'); check(readFileSync(a.first).equals(copy), 'and it was written again at once');
  check(a.name() !== basename(a.first) && a.name().startsWith(basename(a.first, '.bin')), 'although the page has proposed another name: ' + a.name()); await a.w.follow('ready', { other: { second: 'I have put it in a second place myself' } }); check(whole(a.w, copy) === 1, 'it is there and complete when Shoebox is installed');
  const b = await begins(); b.w.disk.full = true; has(await b.w.follow('save', { fresh: true }), /file that you had already. Your browser has emptied it when you chose it, and now it does not count any more.*could not be saved/, 'writing it again fails: then there is no copy any more, and the page says so'); same(b.w, 0); b.w.disk.full = false; b.elsewhere(); await b.w.follow('ready'); check(whole(b.w, copy) === 2, 'saved anew, then installed');
};
T['any other file is chosen as the place, also in a browser that does not empty it: nothing is written into it'] = async open => {
  const copy = stockImage(), letter = Buffer.from('a letter to somebody'); for (const keeps of [false, true]) {
    const w = await open([fresh()], { copy, fast: 4, files: [['letter.bin', letter]] }), { saves } = w, [theirs] = w.files(); w.disk.keeps = keeps; await w.follow('save'); w.saves = () => theirs; const s = await w.follow(keeps ? 'save' : 'replaced', { fresh: true });
    has(s, keeps ? /something in “letter\.bin” already.*written nothing there, and the file is as it was/ : /leave the name of the file as it is.*letter\.bin.*browser empties it at once.*has not written anything into it.*cannot bring back what was in it.*does not count/, keeps ? 'left as it is' : 'emptied by the browser'); check(readFileSync(theirs).equals(keeps ? letter : Buffer.alloc(0)), 'as the browser has left it'); w.saves = saves; await w.follow('ready'); check(whole(w, copy) === 2, 'and the copy is in two files of its own');
  }
};
T['whoever wants to stop before the copy is in a file is asked once more'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }); await w.follow('save'); w.stays = true; await w.page.close({ runBeforeUnload: true }); await sleep(600); check(w.dialogs === 1 && !w.page.isClosed(), 'closing the window: the browser asks');
  await w.click('Stop here, and let'); const s = await w.follow('unsaved'); has(s, /not saved yet.*what only this page has is gone.*Nothing was changed on the frame.*read all of it again/, 'the button that stops'); await w.follow('save'); check(w.frame.loader, 'the frame still waits');
  await w.click('Stop here, and let'); await w.follow('bye', { other: { unsaved: 'Stop all the same' } }); check(await w.started() && !w.frame.touched, 'or it is left'); await w.page.close({ runBeforeUnload: true }); await sleep(600); check(w.dialogs === 1, 'and then nobody asks any more'); w.closed = true;
};
T['the second place does not take the file: the downloads are on the same computer, and do not count for it'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }); await w.follow('second'); w.saves = () => 'forbidden'; has(await w.follow('second', { fresh: true }), /could not be saved there.*protected against writing.*choose another place/, 'said'); const s = await w.follow('second-self'); has(s, /copy the file to a second place yourself.*folder where the first copy is/, 'the second time: by hand');
  await w.follow('sure'); check(!w.path.includes('check') && w.files().length === 1, 'nothing was put into the downloads: ' + w.path.join(', '));
};
T['the browser may not save anywhere: then by the downloads'] = async open => { const w = await open([fresh()]); w.disk.forbidden = true; await w.follow('sure'); check(w.order(['save', 'save', 'save-self', 'check', 'second-self', 'sure']), w.path.join(', ')); };
T['the browser refuses to write the file, wherever it is to go: the downloads are the last way'] = async open => {
  // Chrome looks at every file that a page has written, and can block it: then the end of the writing fails, also with an AbortError. That is not a window that somebody has closed
  const copy = stockImage(), w = await open([fresh()], { copy, fast: 4 }), { stores } = w; w.stores = function (what, ...a) { return what === 'save' ? ['Write operation blocked by Safe Browsing.', 'AbortError'] : stores.call(this, what, ...a); }; await w.follow('save');
  has(await w.follow('save', { fresh: true }), /could not be saved there.*choose another place/, 'the first time'); const s = await w.follow('save-self'); has(s, /not the first time, so here is another way.*into your folder Downloads/, 'the second time'); check(s.buttons.some(b => !b.first && b.text === 'Choose another place…'), 'and the first way stays open');
  has(s, /empty file “picpak-original-[^”]*” there now, you can delete it: it is no copy/, 'what the browser has made there is not deleted, and the page says so'); check(w.files().length === 2 && !w.spoiled.length, 'they are there'); w.picks.push(w.files()[0]);
  has(await w.follow('check', { fresh: true, until: s => /not the copy/.test(s.text) }), /not the copy.*another one with the same name.*go to your folder Downloads, and choose the one there/, 'somebody chooses such an empty one'); await w.follow('ready'); check(w.order(['save', 'save', 'save-self', 'check', 'second-self', 'ready']) && w.files().some(f => f.includes('/Downloads/')) && whole(w, copy) === 1, w.path.join(', '));
};
T['the only socket is needed for the stick: the frame is unplugged for the saving, and then the stick'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }), { moves } = w, [one, two] = [nameOf(A, copy), nameOf(A, copy).replace('.bin', '-2.bin')], stick = f => f.includes('/Stick/'), said = []; w.event = s => { if (s.id === 'work') said.push(s.title + ' ' + s.text); };
  await w.follow('second'); w.frame.pull(); await sleep(1500); check((await w.see()).id === 'second', 'the page goes on with the saving'); w.moves = s => { if (s.id === 'again') for (const f of w.files()) if (stick(f)) rmSync(f); return moves.call(w, s); };
  await w.follow('ready'); check(w.order(['second', 'again', 'sure', 'ready']) && !w.path.slice(w.path.indexOf('sure')).includes('second'), 'then it asks for the frame, and that the stick is out does not matter: ' + w.path.join(', '));
  const now = said.find(t => /^Installing/.test(t)); check(now.includes(`Read just now, and complete: “${one}”.`) && !now.includes(two), 'it says which file it has read just now, and does not claim more: ' + now.slice(0, 300));
  // A file that is there and is something else is not the same as a stick that is not there
  const v = await open([fresh()], { copy }); await v.follow('sure'); for (const f of v.files()) if (stick(f)) writeFileSync(f, ''); const s = await v.follow('doubt'); has(s, /not the same as the copy.*a part of it is missing/, 'the second one is empty'); check(s.text.includes(two), 'it is named'); same(v, 0);
  await v.follow('ready'); check(whole(v, copy) === 2 && v.files().some(f => !readFileSync(f).length), 'it stays as it is, and there is another second one before Shoebox is installed');
};
T['the computer asks whether to replace the copy of another frame: the screen behind that window has the answer'] = async open => {
  const copy = stockImage({ mac: B }), one = stockImage(), w = await open([fresh(B)], { copy, files: [[nameOf(A, one), one]], fast: 4 }), { saves } = w, [his] = w.files(), at = [];
  // Whoever has clicked on that file in the window is asked by Windows, and follows the page if it has said anything about it
  w.saves = async name => { const { id, text } = await w.see(); at.push(id); return /ask whether to replace a file\? Then click No, and choose another/.test(text) ? saves.call(w, name) : his; };
  await w.follow('sure'); check(at.join() === 'save,second' && readFileSync(his).equals(one) && whole(w, copy) === 2, 'at both places: that file is as it was, and this frame has its two copies');
};
T['the file with the copy of another frame is chosen as the place, and replaced'] = async open => {
  const one = stockImage(), two = stockImage({ mac: B }), old = Buffer.from(two); old[0x400000] ^= 1; const w = await open([fresh(B)], { files: [[nameOf(A, one), one], [nameOf(B, old), old]], fast: 4 }), { saves } = w; await w.follow('save'); const [his, earlier] = [nameOf(A, one), nameOf(B, old)].map(n => w.files().find(f => f.endsWith(n)));
  w.saves = async () => his; let s = await w.follow('replaced'); has(s, /copy of another frame.*You have chosen this file: picpak-original-020000000001-.*browser empties it at once.*has not written anything into it.*gone now.*look for its second copy.*make a new copy.*does not count.*choose another place/, 'the other frame'); check(!readFileSync(his).length, 'and nothing of this frame is put under that name');
  w.saves = async () => earlier; s = await w.follow('replaced', { fresh: true }); has(s, /earlier copy of this frame.*picpak-original-020000000002-.*nothing is missing/, 'an earlier copy of this frame'); check(!readFileSync(earlier).length, 'the same there'); w.saves = saves;
  await w.follow('ready'); check(whole(w, two) === 2 && w.files().filter(f => readFileSync(f).equals(two)).every(f => basename(f).startsWith(basename(nameOf(B, two), '.bin'))), 'in the end this frame has two copies, under its own name');
  const v = await open([fresh(B)], { plain: true, files: [[nameOf(A, one), two]], fast: 4 }); await v.follow('check'); v.picks.push(v.files().find(f => f.endsWith(nameOf(A, one)))); has(await v.follow('replaced'), /copy of another frame/, 'the same when the browser saves into the downloads, and has asked for a name'); await v.follow('check', { fresh: true });
};
/** Everything that is written to a frame that has to do with the copy: [the frame, what the person clicks, the last screen before it, the end] */
const WRITES = {
  'a first installation': [() => fresh(), {}, /^Install Shoebox now/, 'ready'], 'an installation that goes on': [begun, {}, /^Checking your copy/, 'ready'], 'an update over the original': [c => withShoebox(c, { fw: '1.3.0' }), OWNER, /^Checking your copy/, 'ready'],
  'Shoebox once more, for somebody else': [c => withShoebox(c), { ...OWNER, newest: 'Install Shoebox again' }, /^Checking your copy/, 'ready'], 'going back': [c => withShoebox(c), { ...OWNER, newest: 'Bring the original' }, /^Bring the original software back now/, 'restored'], 'the repair': [dead, {}, /^Checking your copy/, 'restored'],
};
for (const [what, [make, other, last, end]] of Object.entries(WRITES)) T[`${what}: the copy is gone, or empty, right before it begins`] = async open => {
  const copy = stockImage(), f = make(copy), w = await open([f], { ...(what === 'a first installation' ? { copy } : mine(copy)), fast: 4 }); let gone = false;
  w.heads = t => { if (!gone && last.test(t)) { gone = true; w.files().forEach((p, i) => (i ? rmSync(p) : writeFileSync(p, ''))); } }; const s = await w.follow('doubt', { other, until: () => gone }); has(s, /This page cannot read the saved file|not the same as the copy/, 'noticed'); has(s, /leaves every file as it is, and deletes none.*All of the copy is still in this page.*leave this window open/, 'and nothing is lost'); same(w, 0);
  await w.follow(end, { other }); check(whole(w, copy) > 0 && steps(w) > 0, `saved again, and only then written: ${w.path.join(', ')}`);
};
T['back, used for a while, and installed once more: from then on only the new copy counts, and nothing on the way says something else'] = async open => {
  const f = fresh(), old = Buffer.from(f.flash.b), w = await open([f], { fast: 4 }), BACK = { ...OWNER, newest: 'Bring the original' }; await w.follow('ready'); await w.reopens(); let s = await w.follow('restored', { other: BACK }); check(f.flash.b.equals(old), 'back');
  has(s, /keep the copy all the same.*this page can repair it with this file/, 'what the copy is still good for'); check(!/need it again/.test(s.text), 'not for another installation'); await w.follow('bye'); f.pull(); f.press(); for (const [at, n] of [[0x700000, 0x40], [0x12000, 0x10]]) f.flash.b.fill(0x5A, at, at + n);      // it writes a picture and a setting of its own
  const now = Buffer.from(f.flash.b), all = w.files(), from = w.path.length; await w.reopens(); await w.follow('ready'); check(!w.path.slice(from).includes('need-copy') && w.files().length === 2 * all.length, 'a new copy is made, and nobody asks for the old one');
  await w.reopens(); w.picks.push(all[0]); s = await w.follow('need-copy', { other: { ...BACK, 'need-copy': 'Choose my copy' }, until: s => /not the right file/.test(s.title) }); check(s.text.includes(basename(nameOf(A, now), '.bin')), 'with the old one the page says how the new one is called'); await w.follow('restored', { other: BACK }); back(f, now);
};
T['a copy that cannot be found: refused, and why'] = async open => {
  const copy = stockImage();
  for (const [what, f, other, re] of [['undoing what was begun', begun(copy), { begun: 'Bring everything back' }, /still on your frame.*only in your copy.*goes on working as it is/], ['a begun installation', begun(copy), {}, /no way back.*goes on working with its original software/], ['an update over the original', withShoebox(copy, { fw: '1.3.0' }), OWNER, /last one that there is.*gone for good.*goes on working as it is/], ['going back', withShoebox(copy), { ...OWNER, newest: 'Bring the original' }, /still on your frame.*goes on working as it is/],
    ['going back after an update', withShoebox(copy, { both: true }), { ...OWNER, newest: 'Bring the original' }, /only in your copy.*Nobody else has it, not even we.*goes on working as it is/]]) {
    const w = await open([f], { copy }); has(await w.follow('no-copy', { other }), re, what); await w.follow('bye'); check(!f.touched && w.runs() !== 'nothing', 'nothing was written, and it works on: ' + w.runs());
  }
  const f = withShoebox(copy), w = await open([f], { ...mine(copy), fast: 4 }); f.flash.left = 700; let cut = false; f.cut = () => { cut = true; for (const p of w.files()) rmSync(p); w.busy = w.reopens(); }; await w.follow([], { other: { ...OWNER, newest: 'Bring the original' }, till: () => cut, ms: 60000 }); await w.busy;
  await w.follow('going-back'); check(w.runs() === 'original', 'going back was cut off when the original software was there again'); has(await w.follow('no-copy'), /itself is still on your frame.*only in your copy/, 'then it is not only in the copy');
};
T['a frame that does not work, and the copy is lost: nothing is promised that is not so'] = async open => {
  const copy = stockImage(); for (const [what, f, other] of [['nothing starts', dead(copy), {}], ['two versions of Shoebox that do not work', withShoebox(copy, { fw: '1.5.0 dead', both: 'dead' }), OWNER]]) {
    const w = await open([f], { copy, fast: 6 }), n = f.flash.steps.length, s = await w.follow('no-copy', { other, ms: 120000 }); has(s, /only in your copy.*Nobody else has it/, what); check(!/goes on/.test(s.text), 'and nobody says that it goes on working'); has(await w.follow('bye'), /Nothing was changed.*It is as it was before/, 'at the end'); same(w, n);
  }
};
/** The window for choosing a file is open while this happens. The file is chosen when the page has gone on to another question, and must not be taken for the answer to that one. */
const late = async (w, id, happens) => {
  let c, s; const { opens } = w; w.opens = x => { c = x; w.opens = opens; }; await w.click('Choose my copy'); for (let k = 0; k < 50 && !c; k++) await sleep(100);
  await happens(); for (let k = 0; k < 150 && (s = await w.see())?.id !== id; k++) await sleep(100); check(s?.id === id, `behind the open window: ${s?.title}`);
  await c.setFiles(w.files()[0]); await sleep(1000); const now = await w.see(); check(now?.n === s.n, `the file is no answer to that: ${now?.title}`);
};
T['the window for choosing a file is still open when the frame is unplugged: the file is no answer to what the page asks then'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.3.0' }), w = await open([f], mine(copy)), n = steps(w); await w.follow('need-copy', { other: OWNER }); await late(w, 'again', () => f.pull()); same(w, n);
  await w.follow('need-copy', { fresh: true }); check(w.order(['need-copy', 'again', 'looking', 'need-copy']) && !w.path.some(p => ['trouble', 'still'].includes(p)), 'plugged in again, it asks for the copy as before: ' + w.path.join(', ')); await w.follow('ready'); check(w.frame.app.info.fw === '1.5.0', 'and goes on');
};
T['the same while the original software draws its picture: the file does not say that it stands still'] = async open => {
  const copy = stockImage(), f = begun(copy), w = await open([f], mine(copy)); await w.follow('need-copy'); f.pace = 3; await late(w, 'still', () => { f.dies(); f.plug(); }); check(f.drawing && !f.loader, 'it draws, and nobody has interrupted it');
  f.pace = 1; await w.follow('need-copy', { fresh: true }); await w.follow('ready'); check(w.order(['need-copy', 'still', 'need-copy', 'sure', 'ready']), 'then it goes on: ' + w.path.join(', '));
};
T['the frame has changed since the copy was made'] = async open => {
  const w = await open([fresh()]); await w.follow('sure'); w.frame.flash.b[0x3A0000] = 0; const now = Buffer.from(w.frame.flash.b); w.frame.pull(); w.frame.plug({ button: true }); const s = await w.follow('trouble'); has(s, /The frame has changed since the copy was made.*reads the frame once more/, 'noticed'); check(!w.frame.touched, 'before anything was written'); await w.follow('ready'); check(w.saved(now) && w.runs().startsWith('shoebox'), 'installed, and the new copy is right');
};

// ---- after the start ----
T['the new Shoebox does not work: back to the original by itself, and no endless trying'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy, fast: 6, fw: { fw: '1.5.0 dead' } }); await w.follow('gave-up'); check(w.runs() === 'original', 'the frame helps itself'); const s = await w.follow('twice'); has(s, /not the first time.*Leave the frame as it is/, 'the second time'); await w.follow('bye'); check(w.runs() === 'original' && w.kept(copy), 'it works as before');
  await w.reopens(); await w.follow('restored', { other: { 'gave-up': 'Undo everything' } }); back(w.frame, copy);
};
T['the new version does not work: the Shoebox from before runs on'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.3.0', both: true }), w = await open([f], { ...mine(copy), fast: 6, fw: { fw: '1.5.0 dead' } }); let s = await w.follow('trouble', { other: OWNER }); has(s, /went back to the Shoebox that it had.*Shoebox that was on the frame is still there, and so are your photos.*Try once more/, 'the first time');
  s = await w.follow('trouble', { fresh: true }); has(s, /not the first time/, 'the second time'); check(/Leave the frame/.test(s.buttons.find(b => b.first).text), 'now leaving it is recommended'); await w.follow('bye'); check(f.app?.info.fw === '1.3.0' && f.app.photos.length === 3, 'it runs the version from before, with its photos');
};
T['one of the three places for the settings is out of order: that is said before and after an update, and it is no alarm'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.5.0', both: true }); f.says = { settings_places: 2 }; f.boot(); const w = await open([f], { ...mine(copy), fast: 4, fw: { fw: '1.5.1' } }), s = await w.follow('older', { other: OWNER }); has(s, /1\.5\.0.*1\.5\.1.*settings in three places, and one of them is out of order just now\. Everything works all the same.*an update may fail.*goes back by itself to the version that it has now/, 'before');
  const r = await w.follow('ready'); has(r, /The update is done.*1\.5\.1 is running, and its 3 photos are there.*one of them is out of order just now/, 'after'); check(!/cannot read|everything is in order/.test(r.text), 'and nothing else');
  const g = withShoebox(copy, { fw: '1.5.0', photos: 0, both: true }), v = await open([g], { ...mine(copy), fw: { fw: '1.5.0' } }); check(!/three places/.test((await v.follow('newest', { other: OWNER })).text), 'all three are in order: not a word');
};
T['the new version goes back because one of these places is out of order: that is the reason that is given, and nobody is sent into the same update once more'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.5.0', both: true }); f.says = { settings_places: 2 }; f.boot(); const w = await open([f], { ...mine(copy), fast: 6, fw: { fw: '1.5.1 dead' } }), s = await w.follow('trouble', { other: OWNER });
  has(s, /went back to the Shoebox that it had.*settings in three places, and not all of them are in order\. A new version only stays if it can use them all.*so are your photos.*the Shoebox that it has the frame goes on as before.*So leave the frame as it is.*another day/, 'the first time'); check(!/unplugged too early/.test(s.text) && s.buttons.find(b => b.first).text === 'Leave the frame as it is', 'leaving it is recommended at once: ' + s.buttons.map(b => b.text).join(' / '));
  await w.follow('bye'); check(f.app?.info.fw === '1.5.0' && f.app.photos.length === 3, 'it runs the version from before, with its photos');
  // The update that everybody does: 1.4 knows nothing about its places. Only the new version has said it, while it was on trial
  const g = withShoebox(copy, { fw: '1.4.0', both: true }), v = await open([g], { ...mine(copy), fast: 6, fw: { fw: '1.5.1' } }); givesUp(g, { settings_places: 2 }, 1500);
  const r = await v.follow('trouble', { other: OWNER }); has(r, /went back to the Shoebox that it had.*settings in three places, and not all of them are in order\. A new version only stays if it can use them all/, 'from 1.4'); check(!/unplugged too early/.test(r.text) && r.buttons.find(b => b.first).text === 'Leave the frame as it is', 'leaving it is recommended at once: ' + r.text); await v.follow('bye'); check(g.app?.info.fw === '1.4.0' && g.app.info.settings_places === undefined, 'it runs 1.4');
};
T['the frame is not heard, and its light flashes five times at a press: it has crashed again and again, and that is what the page says then'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.5.0', both: true }), w = await open([f], { ...mine(copy), fast: 6, fw: { fw: '1.5.0' } }), { boot } = f; f.five = true; f.boot = function () { boot.call(this); if (this.app) this.app.lose = () => !!this.five; }; f.boot();
  const s = await w.follow('trouble', { other: OWNER }); check(w.path.includes('starts'), 'asked what can be seen'); has(s, /Shoebox has stopped several times.*crashed again and again.*Press its button once\. If its light flashes five times then, that is how it should be: the frame tries to start as always/, 'said'); check(!f.touched, 'nothing was written');
  f.five = false; await w.follow('newest', { other: OWNER }); check(!f.touched && f.app.photos.length === 3, 'the help helps: ' + w.path.join(', '));
};
T['what the frame says after its start is what counts'] = async open => {
  const copy = stockImage();
  for (const [says, re] of [[{ update: 'trial' }, /still checking itself/], [{ safe_mode: true }, /stopped several times/], [{ build: '0123456ab' }, /went back/]]) { const f = withShoebox(copy, { fw: '1.3.0', both: true }), w = await open([f], { ...mine(copy), fast: 6 }); await w.follow('older', { other: OWNER }); f.says = says; has(await w.follow('trouble'), re, JSON.stringify(says)); check(!w.path.includes('ready'), 'it is not called a success'); }
};
T['a frame that cannot read its photo memory right after the installation'] = async open => {
  const f = fresh(), w = await open([f], { copy: stockImage() }); f.after = a => { a.info.store = 'error'; }; for (const id of ['installed', 'ready']) { const s = await w.follow(id); has(s, /Shoebox 1\.5\.0 is running\. .*But it cannot read its photos.*photo page says what helps/, id); check(!/in order|shows a greeting/.test(s.text), 'and nobody says that everything is in order'); }
};
T['a frame that has trouble with its photos after the update'] = async open => { const copy = stockImage(), f = withShoebox(copy, { fw: '1.3.0', both: true }), w = await open([f], { copy }); await w.follow('older', { other: OWNER }); f.after = a => { a.info.store = 'error'; }; const s = await w.follow('ready'); has(s, /cannot read its photos.*photo page says what helps/, 'said'); check(!/photos are there/.test(s.text), 'and nothing else'); };
T['the note on the frame is damaged'] = async open => {
  const copy = stockImage(), torn = begun(copy); torn.flash.b.fill(0xFF, 0x4F000 + 60, 0x50000); let w = await open([torn], mine(copy)); await w.follow('torn'); await w.follow('original'); check(torn.flash.b.equals(copy), 'half a note, and nothing else: it is removed'); await w.follow('ready');
  const f = withShoebox(copy, { fw: '1.3.0' }); f.flash.b[0x4F000 + 30] ^= 1; w = await open([f], mine(copy)); const s = await w.follow('trouble', { other: OWNER }); has(s, /note on the frame is damaged.*Bring the original software back/, 'Shoebox next to the original, and nobody knows its copy'); await w.follow('restored'); back(f, copy);
};
T['a copy that nothing speaks for: the person decides'] = async open => {
  const copy = stockImage({ mac: null }), f = withShoebox(copy, { both: true, image: copy }); f.flash.b[0x4F000 + 30] ^= 1; const w = await open([f], mine(copy)), s = await w.follow('vouch', { other: { ...OWNER, newest: 'Bring the original' } }); has(s, /does not say of which one.*only you can know.*not sure, do not use it/, 'a nameless copy'); await w.follow('restored'); back(f, copy);
  const named = stockImage(), g = withShoebox(named, { both: true }); g.flash.b[0x4F000 + 30] ^= 1; const v = await open([g], mine(named)); has(await v.follow('vouch', { other: { ...OWNER, newest: 'Bring the original' } }), /of this very frame/, 'one that names this frame'); v.picks.push(v.finds(nameOf(A, named))); await v.follow('need-copy', { other: { vouch: 'No, choose another' } }); check(!g.touched, 'no: another file is asked for');
};
for (const [what, make, other] of [['a frame that works', copy => withShoebox(copy), { ...OWNER, newest: 'Bring the original' }], ['one on which nothing starts', copy => dead(copy), {}]]) T[`an older copy of ${what}: for going back it will do if the last one is gone, and the person is asked`] = async open => {
  const copy = stockImage(), older = stockImage({ size: 50000 });      // the original had another version when the older one was made
  let f = make(copy), w = await open([f], { copy: older, files: [[nameOf(A, older), older]] }); w.picks.push(w.finds(nameOf(A, older))); const s = await w.follow('older-copy', { other }); check(s.text.includes(nameOf(A, copy)) && /from this very frame.*a newer copy was saved.*Do you still have that file\? Then choose it.*as it was on the day/.test(s.text) && !f.touched, `${s.title}. ${s.text}`.slice(0, 500));
  await w.follow('restored', { other: { ...other, 'older-copy': 'It is gone' } }); back(f, older); check(w.path.filter(p => p === 'older-copy').length === 1, 'asked once: ' + w.path.join(', '));
  f = make(copy); w = await open([f], { copy, files: [[nameOf(A, older), older], [nameOf(A, copy), copy]] }); w.picks.push(w.finds(nameOf(A, older))); await w.follow('older-copy', { other }); await w.follow('restored', { other }); back(f, copy); check(w.order(['older-copy', 'need-copy', '(which file)', 'restored']), 'or the last one is there after all, and is taken');
};
T['an older copy of the same frame: the yes counts for this file only, and an update does not take it'] = async open => {
  const copy = stockImage(), older = stockImage({ size: 50000 }), oldest = stockImage({ size: 40000 }), bad = Buffer.from(oldest), files = [[nameOf(A, older), older], [nameOf(A, oldest), bad]]; bad[0x351000] ^= 1; let f = withShoebox(copy), w = await open([f], { copy: older, files, fast: 4 });
  w.picks.push(w.finds(nameOf(A, older))); check(!/Careful/.test((await w.follow('older-copy', { other: { ...OWNER, newest: 'Bring the original' } })).text), 'a good one'); await w.follow('trouble', { other: { 'older-copy': async () => { f.noise = 1; await w.click('It is gone'); } } }); f.noise = 0;      // nothing gets through any more while it is checked
  w.picks.push(w.finds(nameOf(A, oldest))); has(await w.follow(['older-copy', 'sure-back']), /Careful.*not as its name says.*Perhaps a part of it is damaged/, 'another file, and one picture in it has changed: asked again. ' + w.path.join(', ')); check(!f.touched, 'untouched');
  f = withShoebox(copy, { fw: '1.3.0' }); w = await open([f], { copy, files }); w.picks.push(w.finds(nameOf(A, older))); await w.follow('need-copy', { other: OWNER }); const s = await w.follow(['need-copy', 'older-copy'], { fresh: true, until: s => s.id === 'older-copy' || /not the right file/.test(s.title) }); has(s, /not the copy that was saved before Shoebox was installed.*picpak-original-020000000001/, 'an update'); check(s.id === 'need-copy' && !f.touched, 'untouched');
};
T['a start program that nobody knows: stopping is recommended'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy, fw: { strange: true } }), s = await w.follow('unknown-start'); has(s, /not met before.*Stop here.*recommended/, 'asked'); await w.follow('bye'); check(!w.frame.touched && w.runs() === 'original', 'stopped: nothing was written'); await w.reopens();
  const t = await w.follow('sure', { other: { 'unknown-start': 'Go on all the same' } }); has(t, /perhaps the frame does not go back to it by itself/, 'and the next screen promises no more'); await w.follow('ready'); check(w.runs().startsWith('shoebox'), 'or gone on');
};

// ---- what does not get better by trying again ----
/** Only the recommended button, until the page itself recommends to stop. -> how often it was tried */
const stops = async (w, other, re, what) => {
  has(await w.follow('trouble', { other }), re, what); await w.follow('bye', { other }); const n = w.path.filter(p => p === 'trouble').length; check(n > 1 && n < 5, `then leaving it is recommended, after ${n} times`);
  // One whose button was held only starts when its watchdog lets it. If the line is so bad that the short time could not be set, that takes 12 minutes, and the page says what helps
  if (!await w.started()) { has(await w.see(), /cannot reach your frame any more\. Perhaps the frame is still waiting for this page, and then its button does nothing\. If that is so, plug it in again/, 'not told to start'); w.frame.alone(); } check(w.runs() !== 'nothing' && !w.frame.loader, 'and the frame works: ' + w.runs());
};
T['a cable that loses something: tried again, then it ends'] = async open => { const copy = stockImage(), f = begun(copy), w = await open([f], { ...mine(copy), fast: 4 }); await w.follow('begun'); f.noise = 3; await stops(w, {}, /connection to the frame is not good.*another cable/, 'a bad line'); };
T['a cable that loses something now and then does no harm'] = async open => { const copy = stockImage(), f = begun(copy), w = await open([f], { ...mine(copy), fast: 4 }); await w.follow('begun'); f.noise = 151; await w.follow('ready', { ms: 200000 }); check(w.runs().startsWith('shoebox'), 'installed: ' + w.path.join(', ')); };
T['memory that does not keep what is written'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.3.0', both: true }), w = await open([f], mine(copy)); f.worn = 0x52000; await stops(w, OWNER, /not written correctly.*is still there, and so are your photos/, 'an update'); check(f.app.info.fw === '1.3.0', 'the one from before runs');
};
T['a frame that never ends its picture'] = async open => { const copy = stockImage(), f = withShoebox(copy), w = await open([f], { ...mine(copy), fast: 12 }); f.slow = 1e8; await w.follow('trouble', { other: OWNER }); has(await w.see(), /frame is busy.*photo page/, 'said'); await w.follow('bye', { other: OWNER }); check(!f.loader && !f.touched, 'and it is never taken into its loader'); };
T['a copy that would be no good is not made'] = async open => { const f = fresh(); f.flash.b.writeUInt32LE(1, 0x49018 + (f.flash.b.readUInt32LE(0x4A000) > f.flash.b.readUInt32LE(0x49000) ? 0x1000 : 0)); const w = await open([f]); await stops(w, {}, /cannot make a good copy.*perhaps its original software is just updating itself/, 'the original is in the middle of its own update'); check(!w.files().length, 'and nothing was saved'); };
T['what the frame says and what is in its memory do not agree'] = async open => { const copy = stockImage(), f = withShoebox(copy), w = await open([f], { ...mine(copy), fast: 4 }); f.says = { build: '0123456ab' }; has(await w.follow('trouble', { other: OWNER }), /does not fit together/, 'said'); await w.follow('restored', { other: { ...OWNER, unclear: 'It does not work' } }); back(f, copy); };
T['begun, and then the original has updated itself twice'] = async open => {
  const copy = stockImage(), f = begun(copy); f.flash.b.fill(0xFF, 0x50000, 0x350000); program('PicPak', 'V9.9.8', 61000, 21).copy(f.flash.b, 0x50000); program('PicPak', 'V9.9.9', 61000, 22).copy(f.flash.b, 0x1D0000); f.boot(); const w = await open([f], mine(copy)); let s = await w.follow('trouble'); has(s, /has changed/, 'nothing on it is as in the copy');
  s = await w.follow('trouble', { fresh: true }); has(s, /original software has updated itself.*another version of it now than your copy.*changes nothing.*Leave the frame as it is/, 'and the page says that it changes nothing'); await w.follow('bye'); check(!f.touched && w.runs() === 'original', 'it works on as it is');
  await w.click('Begin again'); await w.follow('restored', { other: { trouble: s => w.click(/updated itself/.test(s.title) ? 'It does not work' : 'Go on') } }); back(f, copy);
};

// ---- other frames than expected ----
/** So many times in a row, from this sum on, the memory chip does not answer: then everything reads as blank, without any error, and the sums are wrong in the same way. */
const blackout = (f, from, many) => { const { command } = f; let n = 0; f.command = function (p) { const op = p[1]; if (op === 0x13) n++; if (![0x13, 0x0E].includes(op) || n < from || n >= from + many) return command.call(this, p); const { b } = this.flash, at = p.readUInt32LE(8), len = p.readUInt32LE(12), was = Buffer.from(b.subarray(at, at + len)); this.blank++; b.fill(0xFF, at, at + len); try { return command.call(this, p); } finally { was.copy(b, at); } }; f.blank = 0; };
T['a frame that works, and its memory does not answer for a moment while the page looks at it'] = async open => {
  const copy = stockImage(), seen = new Set(); for (const [from, many] of [[9, 3], [6, 8], [12, 14], [14, 14]]) {
    const f = withShoebox(copy, { fw: '1.3.0', photos: 5 }), w = await open([f], { ...mine(copy), fast: 4 }); blackout(f, from, many); const s = await w.follow('ready', { other: OWNER }); has(s, /1\.5\.0 is running, and its 5 photos are there/, `${f.blank} answers were blank, from ${from} on: the update is done`); check(!w.path.includes('sure-back') && !w.path.includes('going-back'), w.path.join(', ')); for (const p of w.path) seen.add(p);
  }
  check(seen.has('trouble'), 'sometimes it had to look again');
};
T['what a frame says and what is in its memory does not fit together, and stays like that: nothing is taken off it, unless somebody says so twice'] = async open => {
  const copy = stockImage(); for (const [other, end] of [[{}, 'bye'], [{ unclear: 'bring the original software back' }, 'sure-back']]) {
    const f = withShoebox(copy, { fw: '1.3.0', photos: 5 }), w = await open([f], { ...mine(copy), fast: 4 }); f.after = a => { a.info.build = '0123456ab'; }; f.build = '0123456ab'; f.boot(); let s = await w.follow('trouble', { other: OWNER }); has(s, /does not fit together.*Perhaps that is only the connection.*another USB cable/, 'first over another cable'); check(!s.buttons.some(b => /original/.test(b.text)), 'going back is not offered yet');
    s = await w.follow('unclear', { other: OWNER }); has(s, /If your frame works, leave it as it is/, 'the second time'); await w.follow('unclear', { fresh: true, other: { ...OWNER, unclear: 'Look again' } }); s = await w.follow(end, { other: { ...OWNER, ...other } }); check(!f.touched && f.app.photos.length === 5, `${s.title}: nothing was written, and its photos are there`); if (end === 'sure-back') has(s, /also its photos/, 'and asked before that');
  }
};
T['the same without any original software left on it: there is a way back all the same'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.3.0', both: true }), w = await open([f], { ...mine(copy), fast: 4 }); f.build = '0123456ab'; f.boot(); const s = await w.follow('unclear', { other: OWNER }); check(s.buttons.map(b => b.text).join(' / ') === 'Leave the frame as it is / Look again / It does nothing any more: bring the original software back…', s.buttons.map(b => b.text).join(' / '));
  await w.follow('sure-back', { other: { ...OWNER, unclear: 'It does nothing any more' } }); check(!f.touched, 'asked before anything is written'); await w.follow('restored', { other: OWNER }); back(f, copy);
};
T['the original software, never touched, and one answer about its memory is wrong: nobody is asked for the light of Shoebox, and nothing is taken off'] = async open => {
  const copy = stockImage(); for (const [at, n] of [[0x4F000, 1], [0x4C000, 1]]) {      // a note, or settings of ours: seen once, and gone when the page looks again
    const f = fresh(), w = await open([f], { copy, fast: 4 }), { command } = f; let left = n;
    f.command = function (p) { const { b } = this.flash, op = p[1], hit = left > 0 && [0x13, 0x0E].includes(op) && p.readUInt32LE(8) <= at && at < p.readUInt32LE(8) + p.readUInt32LE(12) && p.readUInt32LE(12) < 0x100000; if (!hit) return command.call(this, p); if (op === 0x13) left--; const was = b[at + 40]; b[at + 40] ^= 0x5A; try { return command.call(this, p); } finally { b[at + 40] = was; } };
    await w.follow('ready'); check(!w.path.includes('starts') && !w.path.includes('need-copy') && !w.path.includes('sure-back'), `${at.toString(16)}: ${w.path.join(', ')}`);
  }
};
T['the very last comparison of going back fails once: the person hears in the end that the original software is back'] = async open => {
  const copy = stockImage(); for (const [make, other] of [[() => withShoebox(copy), { ...OWNER, newest: 'Bring the original' }], [() => dead(copy), {}]]) {
    const f = make(), w = await open([f], { ...mine(copy), fast: 4 }), { command } = f; let wrong = 0;
    f.command = function (p) { const at = p.length >= 16 ? p.readUInt32LE(8) : 0, last = p[1] === 0x13 && at <= 0x4C000 && at + p.readUInt32LE(12) > 0x4C000 && wrong < 2 && this.flash.b.equals(copy); if (!last) return command.call(this, p); wrong++; const { b } = this.flash; b[0x4C000] ^= 1; try { return command.call(this, p); } finally { b[0x4C000] ^= 1; } };
    has(await w.follow('trouble', { other }), /not written correctly/, 'wrong at both looks'); const from = w.path.length, s = await w.follow(['restored', 'original', 'sure'], { other }); check(s.id === 'restored' && !w.path.slice(from).includes('trouble'), `then: ${w.path.slice(from).join(', ')}`); back(f, copy);
  }
};
T['the note on the frame does not answer just when the update needs it: nobody is led into going back'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.3.0', photos: 5 }), w = await open([f], { ...mine(copy), fast: 4 }); gap(w, f, 0x4F000, 0x50000, /^Updating/); has(await w.follow('trouble', { other: OWNER }), /does not fit together.*Perhaps that is only the connection/, 'the page has read this note a minute ago');
  const s = await w.follow(['ready', 'sure-back'], { other: OWNER }); has(s, /1\.5\.0 is running, and its 5 photos are there/, w.path.join(', ')); check(!w.path.includes('sure-back'), 'the next look finds the note in order, and the update goes on');
};
T['half a note, and when it is to be removed all of it is there: the way does not lead back either'] = async open => {
  const copy = stockImage(), f = begun(copy), w = await open([f], { ...mine(copy), fast: 4 }); gap(w, f, 0x4F000 + 60, 0x50000, /^Looking/); await w.follow('torn'); has(await w.follow('trouble'), /note on the frame/, 'it is not removed'); const s = await w.follow(['begun', 'sure-back', 'need-copy']); check(s.id === 'begun', w.path.join(', ')); await w.follow('ready'); check(w.runs().startsWith('shoebox'), 'installed');
};
T['a part of the memory does not answer each time the update begins: leaving the frame as it is, that is recommended in the end'] = async open => {
  const copy = stockImage(); for (const [from, to, both, what] of [[0x4F000, 0x50000, false, 'the note'], [0x50000, 0x1D0000, true, 'the other half']]) {
    const f = withShoebox(copy, { fw: '1.3.0', photos: 5, both }), w = await open([f], { ...mine(copy), fast: 4 }); gap(w, f, from, to, /^Updating/, 99); await stops(w, OWNER, /does not fit together/, what); check(!f.touched && f.app.photos.length === 5 && !w.path.includes('sure-back'), `untouched: ${w.path.join(', ')}`);
  }
};
T['the other half of the memory does not answer when the update begins: nobody is sent to the page that is open already'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.3.0', both: true }), w = await open([f], { ...mine(copy), fast: 4 }); gap(w, f, 0x50000, 0x1D0000, /^Updating/);
  const s = await w.follow(['trouble', 'ready'], { other: OWNER }); check(!/use the installer page/.test(s.text), `${s.title} ${s.text}`.slice(0, 300)); await w.follow('ready', { other: OWNER }); check(f.app.photos.length === 3, 'and then it is done');
};
T['a frame with a newer Shoebox than the page has'] = async open => { const copy = stockImage(), f = withShoebox(copy, { fw: '1.6.0' }), w = await open([f], mine(copy)), s = await w.follow('newer', { other: OWNER }); has(s, /1\.6\.0.*only version 1\.5\.0/, 'said'); check(!s.buttons.some(b => /Install|Update/.test(b.text)), 'an older one is not offered'); await w.follow('bye'); check(!f.touched, 'untouched'); };
T['a frame that cannot read its photos is not updated'] = async open => { const copy = stockImage(), f = withShoebox(copy, { fw: '1.3.0', both: true }); f.after = a => { a.info.store = 'error'; }; const w = await open([f], mine(copy)), s = await w.follow('unwell', { other: OWNER }); has(s, /cannot be updated now.*cannot read its list of photos.*photo page.*says what helps/, 'said'); await w.follow('bye'); check(!f.touched, 'untouched'); };
T['software that nobody knows'] = async open => { const b = stockImage(); for (const [i, o] of [0x50000, 0x1D0000].entries()) { b.fill(0xFF, o, o + 0x180000); program('SomethingElse', '7', 50000, 30 + i).copy(b, o); } const f = new Unit(A, b), w = await open([f]), s = await w.follow(['unknown', 'original']); if (s.id === 'original') has(await w.follow('trouble'), /cannot make a good copy/, 'no copy of it'); await w.follow('bye'); check(!f.touched, 'untouched: ' + w.path.join(', ')); };
T['a damaged note next to more of Shoebox'] = async open => { const copy = stockImage(), f = begun(copy); f.flash.b[0x4F000 + 30] ^= 1; f.flash.b.fill(0x11, 0x4C000, 0x4C040); const w = await open([f], mine(copy)), s = await w.follow('no-note'); has(s, /note on this frame is damaged.*put everything back/, 'said'); await w.follow('restored'); back(f, copy); };

// ---- the person stops, or closes the page ----
T['stopping while the frame waits'] = async open => {
  const w = await open([fresh()]); await w.follow('why', { other: { why: () => {} } }); check((await w.see()).leash, 'the page says that the frame waits'); await w.click('Stop here, and let'); const s = await w.follow('bye'); has(s, /Nothing was changed.*lets your frame go now/, 'let go'); check(await w.started(), 'it has started');
  await w.click('Begin again'); await w.follow('why'); w.frame.pull(); const t = await w.follow('again'); has(t, /was unplugged.*want to stop here\? Perhaps the frame is still waiting for this page, and then its button does nothing\. So plug it in all the same\. As soon as this page has found it, click “Stop here, and let the frame start again”/, 'unplugged'); check(w.frame.loader, 'it still waits');
  await w.follow('why', { other: { why: () => {} } }); await w.click('Stop here, and let'); await w.follow('bye'); check(await w.started() && w.runs() === 'original' && !w.frame.touched, 'whoever does that has a frame that has started');
  await w.click('Begin again'); await w.follow('why'); w.frame.pull(); await w.follow('again'); await w.page.close({ runBeforeUnload: false }); w.frame.alone(); check(!w.frame.loader && w.runs() === 'original', 'the page is closed instead: that is what its watchdog is for, and nobody has been told to rely on it');
  await w.reopens(); await w.follow('ready'); check(w.runs().startsWith('shoebox'), 'and a new page begins with it anew');
};
T['the computer sleeps for a quarter of an hour, and the frame has started by itself in the meantime'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }); await w.follow('why', { other: { why: () => {} } }); await w.sleeps(); await sleep(1500); await w.tries('Read the frame'); await w.follow('save'); check(!w.path.includes('trouble'), 'nobody blames the cable: ' + w.path.join(', '));
  const f = withShoebox(copy, { fw: '1.3.0' }), v = await open([f], mine(copy)); v.event = async s => { if (s.id !== 'need-copy') return false; v.event = null; await v.sleeps(); return false; }; const s = await v.follow('ready', { other: OWNER }); has(s, /its 3 photos are there/, 'one with Shoebox'); check(!v.path.includes('trouble'), v.path.join(', '));
};
T['a frame that could not be told to start: what helps is said, and it does'] = async open => {
  const w = await open([fresh()]), f = w.frame; await w.follow('why', { other: { why: () => {} } }); w.mute = true; f.handle = () => []; await w.click('Stop here, and let'); const s = await w.follow('bye'); has(s, /Nothing was changed.*cannot reach your frame any more\. Perhaps the frame is still waiting for this page, and then its button does nothing\. If that is so, plug it in again, click “Begin again, or connect another frame”, and connect it as before\. As soon as this page has found it, click “Stop here, and let the frame start again”/, 'nothing gets through any more');
  check(f.loader && !/can unplug the frame/.test(s.text), 'it still waits, and nobody is told that all is well'); w.mute = false; delete f.handle; f.pull(); f.press(); check(f.loader, 'its button does nothing'); f.plug(); await w.click('Begin again'); await w.follow('why', { other: { why: () => {} } }); await w.click('Stop here, and let'); has(await w.follow('bye'), /lets your frame go now.*can unplug the frame/, 'connected as before'); check(await w.started() && w.runs() === 'original' && !f.touched, 'it has started');
};
T['the cable comes out in the moment in which the frame is taken in hand: what helps is said, also for somebody who wants to stop'] = async open => {
  const copy = stockImage(), f = withShoebox(copy, { fw: '1.3.0' }), w = await open([f], { ...mine(copy), fast: 6 }), { signals } = f; let cut = false; f.signals = function (s) { signals.call(this, s); if (this.loader && !cut) { cut = true; this.pull(); } };      // 1.3 has no watchdog running
  const s = await w.follow(['again', 'older'], { other: OWNER }); check(cut && f.loader && !f.dog.seconds, 'it waits in its loader, and nothing else would ever start it'); has(s, /gone just when it had begun to wait for this page\. If this page gets closed before you have done that, open it once more, and connect the frame as before\..*want to stop here\? Perhaps the frame is still waiting for this page, and then its button does nothing\. So plug it in all the same/, 'said'); f.press(); check(f.loader, 'its button does nothing');
  await w.follow('older', { other: OWNER }); await w.click('Stop here, and let'); await w.follow('bye'); check(!f.loader && w.runs().startsWith('shoebox') && !f.touched && f.app.photos.length === 3, 'that helps: ' + w.path.join(', '));
};
T['closing the page while the frame waits: the browser asks first'] = async open => {
  const w = await open([fresh()]); await w.follow('why', { other: { why: () => {} } }); w.stays = true; await w.page.close({ runBeforeUnload: true }); await sleep(600); check(w.dialogs === 1 && !w.page.isClosed(), 'asked'); w.stays = false; await w.click('Stop here, and let'); await w.follow('bye'); await w.page.close({ runBeforeUnload: true }); await sleep(600); check(w.dialogs === 1, 'not when there is nothing to lose'); w.closed = true;
};
T['the bar only ever goes on, and the page says when it compares'] = async open => {
  const copy = stockImage(), seen = async (w, end, other) => {
    await w.page.evaluate(() => { window.__all = []; const bar = document.querySelector('#bar'), left = document.querySelector('#left'); new MutationObserver(() => __all.push([document.querySelector('#work h2').textContent, bar.value, left.textContent])).observe(document.querySelector('#work'), { subtree: true, childList: true, attributes: true, attributeFilter: ['value'] }); });
    await w.follow(end, { other }); const all = await w.page.evaluate(() => __all), jobs = new Map(); for (const [title, p, t] of all) jobs.set(title, [...(jobs.get(title) || []), [p, t]]);
    for (const [title, l] of jobs) check(l.every(([p], i) => !i || p >= l[i - 1][0]), `${title}: ${l.length} steps, and the bar never goes back`);
    return [...jobs].filter(([, l]) => l.some(([p, t]) => p < 1 && /^Checking everything once more\. ./.test(t))).map(([title]) => title).join(' ');
  };
  const w = await open([fresh()], { copy }); await w.follow('why', { other: { why: () => {} } }); check(/^Reading the frame/.test(await seen(w, 'ready')), 'said while the copy is compared with the frame');
  const v = await open([withShoebox(copy, { fw: '1.3.0' })], mine(copy)); await v.follow('older', { other: OWNER }); check(/Bringing the original/.test(await seen(v, 'restored', { older: 'Bring the original' })), 'and while the frame is compared with the copy');
};
T['with the keyboard only'] = async open => {
  const w = await open([fresh()]); w.keys = true; await w.follow('ready'); check(w.runs().startsWith('shoebox'), 'every button can be reached and pressed');
};
/** The second click of a double click, on what the first one has brought under the finger. Returns the screen after that */
const second = async (w, css) => { const b = await w.page.locator(css).boundingBox(); await w.page.mouse.move(b.x + b.width / 2, b.y + b.height / 2); await w.page.mouse.down({ clickCount: 2 }); await w.page.mouse.up({ clickCount: 2 }); await sleep(500); return (await w.see()).id; };
T['a double click: the second click does not throw away the copy that is not saved yet'] = async open => {
  const w = await open([fresh()]); await w.follow('save'); await w.click('Stop here, and let'); await w.follow('unsaved'); check(await second(w, '#stop') === 'unsaved', 'the question is still there'); await w.follow('ready'); check(w.runs().startsWith('shoebox'), 'and the way goes on');
};
T['a double click: the second click does not begin the installation'] = async open => {
  const w = await open([fresh()]); await w.follow('sure'); const n = steps(w); check(await second(w, '#sure .primary') === 'sure', 'nothing begins before somebody has seen what it means'); same(w, n); await w.follow('ready'); check(w.runs().startsWith('shoebox'), 'a click of its own is an answer');
};
T['the text for somebody who helps'] = async open => { const f = fresh(), w = await open([f]); w.taken = true; f.plug({ button: true }); w.granted.push(0); await w.reopens(); await w.follow('trouble'); const log = await w.page.evaluate(() => document.querySelector('[data-fill=log]').textContent); check(/in-use/.test(log) && /screen: welcome/.test(log) && log.length < 20000, `it says what has happened (${log.length} characters)`); check(!/password|token|key/i.test(log), 'and nothing private'); };

run(T, 'INSTALLER PAGE TESTS PASSED');
