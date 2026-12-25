// SPDX-License-Identifier: MIT
// The way into the loader and out of it, as a person meets it on the installer page: the cable comes out, or the page is closed, after the reset and before a watchdog runs; the port opens late; the computer falls asleep; and what has to be sure
// before anything is written cannot be had. What the page says then has to be so: nobody is told to wait for a frame that waits for good. Every single moment of that way: ../leash.test.mjs      install_leash.mjs [name...]
import { check } from './common.mjs';
import { A, fresh, nameOf, pressesLate, run, stockImage, withShoebox } from './install/world.mjs';

const T = {}, sleep = ms => new Promise(r => setTimeout(r, ms)), has = (s, re, what) => check(re.test(s.title + '. ' + s.text), `${what}: ${s.title}. ${s.text.slice(0, 420)}`), OWNER = { welcome: 'Update it' };
/** In the first moment of a frame in its loader, before the page has set its watchdog, something happens. If its button was held when it was plugged in the page only knows that from its first answer. */
const atOnce = (f, happens) => { const { command } = f; f.command = function (p) { if (!this.loader || (this.strapped && p[1] === 0x08)) return command.call(this, p); f.command = command; happens(); return []; }; };
/** The clock of the page goes on by so much at once: its computer was asleep. */
const asleep = (w, ms) => w.page.evaluate(ms => { const now = Date.now; Date.now = () => now() + ms; }, ms);
/** what: [a frame, how the person goes on, does its loader have a watchdog by itself, the first screen with the frame in hand] */
const FRAMES = copy => ({
  'the original software, its button held down': [fresh(), () => {}, 0, 'original'], 'the original software, right after a press of its button': [fresh(), pressesLate, 0, 'original'],
  'Shoebox 1.3.0': [withShoebox(copy, { fw: '1.3.0' }), () => {}, 0, 'older'], 'Shoebox 1.4.0': [withShoebox(copy, { fw: '1.4.0' }), () => {}, 720, 'older'], 'Shoebox 1.5.0': [withShoebox(copy), () => {}, 720, 'newest'],
});

T['F2 the cable comes out before a watchdog runs: what becomes of the frame is said, and plugged in again it goes on'] = async open => {
  const copy = stockImage(); for (const [what, [f, how, seconds, next]] of Object.entries(FRAMES(copy))) {
    const w = await open([f], { copy, files: [[nameOf(A, copy), copy]] }), other = f.app ? OWNER : {}; how(w); atOnce(f, () => f.pull()); const s = await w.follow('again', { other }), steps = f.flash.steps.length; check(f.loader && f.dog.seconds === seconds, `${what}: it waits in its loader, ${seconds ? 'and its own watchdog runs' : 'and nothing ends that by itself'}`);
    has(s, /Please plug the frame in again.*It has gone just when it had begun to wait for this page\. Do that right away, and do not leave the frame like that overnight\. If this page gets closed before you have done that, open it once more, and connect the frame as before\./, 'the page says so'); has(s, /want to stop here\? Perhaps the frame is still waiting for this page, and then its button does nothing\. So plug it in all the same\. As soon as this page has found it, click “Stop here, and let the frame start again”/, 'and what helps somebody who wants to stop'); has(s, /Nothing happens after ten seconds\? Look whether the cable sits firmly at both ends\. If it does, the frame does not wait any more, but sleeps: press the round button on it once\./, 'the button only helps if it does not wait');
    w.stays = true; const { dialogs } = w; await w.page.close({ runBeforeUnload: true }); await sleep(400); if (!seconds) check(w.dialogs === dialogs + 1 && !w.page.isClosed(), 'closed by mistake, the browser asks first'); w.stays = false;
    if (w.page.isClosed()) await w.reopens(); await w.follow(next, { other }); check(f.flash.steps.length === steps && f.dog.seconds === 720, 'plugged in again, the page has it in its hand, and nothing was written: ' + w.path.slice(-4).join(', ')); await w.click('Stop here, and let'); await w.follow('bye'); check(await w.started() && w.runs() !== 'nothing', 'and lets it go on: ' + w.runs());
  }
};
T['F2 the page is closed before a watchdog runs: the next one finds the frame, and lets it go on'] = async open => {
  const copy = stockImage(); for (const [what, [f, how, seconds, next]] of Object.entries(FRAMES(copy))) {
    const w = await open([f], { copy, files: [[nameOf(A, copy), copy]] }), other = f.app ? OWNER : {}; how(w); let gone; atOnce(f, () => { gone = w.reopens(); }); await w.follow([], { other, till: () => gone }); await gone; check(f.loader && f.dog.seconds === seconds, `${what}: it waits in its loader, ${seconds ? 'and its own watchdog runs' : 'and nothing ends that by itself'}`);
    await w.follow(next, { other }); check(f.dog.seconds === 720, 'the next page has it in its hand: ' + w.path.slice(-4).join(', ')); await w.click('Stop here, and let'); await w.follow('bye'); check(await w.started() && w.runs() !== 'nothing', 'and lets it go on: ' + w.runs());
  }
};
T['F2 its watchdog, or its panel, cannot be made sure of: nothing is written, and the frame goes on'] = async open => {
  const copy = stockImage();
  for (const [what, spoil, title, tells] of [['watchdog', f => { f.dog.takes = () => 0; }, 'The frame could not be made ready', /starts again by itself if the cable comes out\. Without that it does not write anything.*Nothing was changed.*press its button once/], ['panel', f => { f.stuckPin = true; }, 'The screen of the frame could not be made ready', /stays at rest while it works on the frame\. Without that it does not write anything.*Nothing was changed/]]) {
    for (const [frame, f, other, next] of [['the original software', fresh(), {}, 'original'], ['Shoebox 1.3.0', withShoebox(copy, { fw: '1.3.0' }), OWNER, 'older'], ['Shoebox 1.4.0', withShoebox(copy, { fw: '1.4.0' }), OWNER, 'older'], ['Shoebox 1.5.0', withShoebox(copy), OWNER, 'newest']]) {
      const w = await open([f], { copy, files: [[nameOf(A, copy), copy]] }), { takes } = f.dog; if (!f.app) pressesLate(w); spoil(f); const s = await w.follow('trouble', { other }); check(s.title === title, `${what}, ${frame}: ${s.title}`); has(s, tells, 'why, and what to do'); check(!f.touched && !f.loader && w.runs() !== 'nothing', 'nothing was written, and it runs again: ' + w.runs());
      f.dog.takes = takes; f.stuckPin = false; await w.follow(next, { other }); check(true, 'the next time it works: ' + w.path.slice(-5).join(', '));
    }
  }
};
T['F2 the page cannot let it go on, and no watchdog runs any more: nobody is told to wait'] = async open => {
  const f = fresh(), w = await open([f]); await w.follow('why', { other: { why: () => {} } }); const { takes } = f.dog; f.dog.takes = () => 0; w.mute = w.loose = true; await w.click('Stop here, and let'); const s = await w.follow('bye'); check(f.loader && !f.dog.seconds, 'it waits for good');
  has(s, /cannot reach your frame any more\. Perhaps the frame is still waiting for this page, and then its button does nothing\. If that is so, plug it in again, click “Begin again, or connect another frame”, and connect it as before\. As soon as this page has found it, click “Stop here, and let the frame start again”/, 'said'); f.dog.takes = takes; w.mute = false; await w.reopens(); await w.follow('original'); await w.click('Stop here, and let'); await w.follow('bye'); check(await w.started(), 'and so it is');
};
/** Its loader has answered, and no watchdog can be made sure of. -> puts it in order again */
const dies = n => f => { const { command } = f; let more = n; f.command = function (p) { const out = command.call(this, p); return this.loader && more-- <= 0 ? [] : out; }; return () => { f.command = command; }; };
const SPOILT = { 'its watchdog takes no value, and every second answer is lost': f => { const { takes } = f.dog; f.dog.takes = () => 0; f.noise = 2; return () => { f.dog.takes = takes; f.noise = 0; }; }, 'its watchdog takes no value': f => { const { takes } = f.dog; f.dog.takes = () => 0; return () => { f.dog.takes = takes; }; }, 'the connection dies after three answers': dies(3), 'the connection dies after ten answers': dies(10) };
const STILL = /Perhaps the frame is still waiting for this page, and then its button does nothing\. So do not leave it like that: plug it in, and connect it as before\. As soon as this page has found it, you can go on, or click “Stop here, and let the frame start again”\./;
/** Somebody closes the window, and stays when the browser asks. -> has it asked? */
const closes = async w => { w.stays = true; const { dialogs } = w; await w.page.close({ runBeforeUnload: true }); await sleep(500); w.stays = false; return w.dialogs > dialogs && !w.page.isClosed(); };
for (const [what, spoil] of Object.entries(SPOILT)) T[`F2 the button was held down, and ${what}: the frame perhaps waits for good. Every screen says so, also the first one after "Begin again", and closing the window asks`] = async open => {
  const f = fresh(), w = await open([f]), mend = spoil(f), s = await w.follow('trouble'); check(f.loader && (!f.dog.seconds || /ten/.test(what)), `it waits in its loader, and ${f.dog.seconds ? 'this page cannot know that its watchdog runs' : 'nothing ends that'}: ${s.title}`); has(s, STILL, 'said, with what helps'); check(!/press (its|the) button/i.test(s.text), 'nobody is sent to a button that does nothing: ' + s.text.slice(0, 420)); check(await closes(w), 'closing the window asks');
  await w.click('Begin again from the start'); const t = await w.follow('welcome'); has(t, STILL, 'also on the first screen'); check(f.loader && await closes(w), 'and there closing the window asks, too');
  mend(); const u = await w.follow('original'); check(!/still waiting/.test(u.text) && f.dog.seconds === 720, 'connected as before, with a connection that is good: ' + w.path.slice(-3).join(', ')); await w.click('Stop here, and let'); const v = await w.follow('bye'); check(await w.started() && w.runs() === 'original' && !f.touched && !/still waiting/.test(v.text), 'it has started: ' + v.text.slice(0, 160)); await w.page.close({ runBeforeUnload: true }); await sleep(500); check(w.page.isClosed(), 'and the window closes without a question'); w.closed = true;
};
T['F2 the window is closed in the moment in which the frame is taken in hand, and no watchdog runs yet: the browser asks first'] = async open => {
  const f = fresh(), w = await open([f]); let asked; atOnce(f, () => { asked = closes(w); }); await w.follow([], { till: () => asked }); check(await asked && f.loader, 'asked'); await w.follow('original'); await w.click('Stop here, and let'); await w.follow('bye'); check(await w.started(), 'whoever stays gets it back: ' + w.path.slice(-4).join(', '));
};
for (const late of [false, true]) T[`F2 the last way, and it is Shoebox that wakes up with that press${late ? ', and its first answer comes when the page has begun to pull the lines' : ''}: it is not taken for one that says nothing, but draws to its end, holds still, and is taken then`] = async open => {
  const copy = stockImage(), f = withShoebox(copy), w = await open([f], { copy, files: [[nameOf(A, copy), copy]] }), { handle, signals } = f, taken = [], kept = []; let hears = '';      // until then nobody hears it: a bad cable. Each time the cable comes out before anybody has said that its picture stands still
  f.handle = function (b) { const out = handle.call(this, b); if (this.loader || hears === 'all') return out; if (hears) kept.push(Buffer.from(out)); return []; };
  f.signals = function (s, ms) { const was = this.loader, held = Date.now() < this.app.held; if (kept.length) { hears = 'all'; this.tells(Buffer.concat(kept.splice(0))); taken.push('the lines'); } signals.call(this, s, ms); if (this.loader && !was) taken.push(held ? 'held' : 'not held'); };
  pressesLate(w); w.event = async s => { if (s.id === 'once') { hears = late ? 'kept' : 'all'; f.slow = 4000; } return false; }; await w.follow('newest', { other: { ...OWNER, still: async () => { f.pull(); await w.click('The picture stands still'); } } });
  check(w.path.filter(p => p === 'once').length === 1 && taken.join() === (late ? 'the lines,held' : 'held') && !f.harm.length, `${taken.join(', ')}: ${w.path.slice(4).join(', ')}`);
};
T['F3 a computer that was asleep: what the frame has allowed before that is over, and it is asked anew'] = async open => {
  const copy = stockImage(), f = withShoebox(copy), w = await open([f], { copy, files: [[nameOf(A, copy), copy]] }), taken = [], { signals } = f; let n = 0, before = 0, holds = 0;
  f.after = app => { app.slow = q => { const last = q.type === 1 && before === 0x61; before = q.type; holds += q.type === 0x61; if (!last || n++) return 0; asleep(w, 45000); return 200; }; }; f.signals = function (s) { const was = this.loader; signals.call(this, s); if (this.loader && !was) taken.push(holds); };
  await w.follow('newest', { other: OWNER }); check(n > 1 && taken.length === 1 && taken[0] === 2, `Shoebox: told to hold still ${holds} times, and taken once, after ${taken}`);
};
T['F3 a port that opens late: nobody goes by what is over, and the person is asked anew whether the picture stands still'] = async open => {
  for (const [times, end] of [[1, 'original'], [99, 'trouble']]) {
    const f = fresh(), w = await open([f]); pressesLate(w); let late = 0; const { boots } = f, pressed = () => w.path.filter(p => p === 'once').length; Object.defineProperty(w, 'taken', { get: () => { if (w.word && late < times) { late++; w.word = false; asleep(w, 5000); } return false; } }); w.event = async s => { if (s.id === 'once') w.word = true; return false; };
    const s = await w.follow(end), asked = w.path.filter(p => p === 'still').length; if (end === 'original') { check(late === 1 && w.order(['still', 'once', 'looking', 'still', 'hold', 'looking', 'still', 'once', 'looking', 'original']) && f.cuts.length === 1 && f.boots - boots === pressed() + 1 + w.path.filter(p => p === 'hold').length, `the original software on the last way, and once the port took five seconds to open: its picture was not interrupted, the person was asked again whether it stands still, and then it went on: ${w.path.slice(4).join(', ')}`); continue; }
    check(late === 2 && asked > 3 && !f.cuts.length && !f.touched && !f.loader && !f.harm.length && f.boots - boots === pressed() + 1 + w.path.filter(p => p === 'hold').length, `too late every time: it was never restarted, only its button was pressed ${f.boots - boots} times. After the second one, and the held button once more, this ends: ${s.title}`); has(s, /Nothing was changed/, 'said');
  }
};

run(T, 'INSTALLER LEASH PASSED');
