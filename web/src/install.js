// SPDX-License-Identifier: MIT
// The installer page: one screen after the other, each with one thing to do. What is safe is not decided here: approach.js knows when a frame may be taken into its
// loader, installer.js which job is possible on it and in which order it is written. This file asks the person, shows what happens, and leads back from whatever goes
// wrong. It relies on nothing that it remembers about a frame: with every visit, and after every failure, the frame itself is asked where it stands.
import { USB_FILTER } from './link.js';
import { NoAnswer, Stop } from './protocol.js';
import { became, clock, comesBack, enter } from './approach.js';
import { Installer, copyName, verifyCopy } from './installer.js';
import { FLASH_LIMIT, sha256 } from './stock.js';
import { places } from './health.js';

const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)], text = id => $('#' + id).textContent, sleep = ms => new Promise(r => setTimeout(r, ms)), plural = (n, w) => `${n} ${w}${n === 1 ? '' : 's'}`;
const un64 = id => Uint8Array.from(atob(text(id).trim()), c => c.charCodeAt(0)), manifest = JSON.parse(text('fw-manifest')), pkg = { manifest, files: { [manifest.app.file]: un64('fw-app') } };
// Since 1.6.0 the package also brings our boot chain; only this page's Installer ever writes it (the photo page does not put these files into its pkg)
for (const [k, id] of [['bootloader', 'fw-loader'], ['partition_table', 'fw-table']]) if (manifest[k]) pkg.files[manifest[k].file] = un64(id);
const serial = navigator.serial, ours = p => { const i = p.getInfo(); return USB_FILTER.some(f => f.usbVendorId === i.usbVendorId && f.usbProductId === i.usbProductId); };
/** The frames that are plugged in, as far as the browser has been allowed to show them. A file on the disk shares this permission with every other one, so there may be other things among them. */
const ports = async () => (await serial.getPorts()).filter(ours);
/** For somebody who helps: what this page has seen and done, the last lines of it. Of the frame only its address is in it. */
const notes = [], note = t => { notes.push(`${new Date().toISOString().slice(11, 19)} ${String(t).trim()}`); if (notes.length > 200) notes.shift(); };

// ---------- what this visit is about ----------
let frame = null;         // the Installer that has a frame in its loader. As long as it is there, the frame waits for this page
let here = null;          // what installer.js has found on it. Not valid any more after anything was tried
let working = false;      // something is being read or written: not the moment to leave
/** What the person has decided, until it is done or given up. way: the screen that says how to connect the frame. again: the same for a frame that was there before, { title, what, safe }. mac: the frame.
 *  job: a method of installer.js. want: what has to run now that all of it is written ('original', or { slot, build }), until the frame has said so. copy: the original software, read from this frame or
 *  chosen by the person; now: what is on the frame before a repair without that copy; see whole(). sure, loader, vouched, still: what the person has said yes to; agreed: to what is lost by that repair,
 *  and how the frame was then. nothing: the person has come because the frame does nothing; tried: and has seen so after this page has started it; proven: and once more after having agreed.
 *  over: that repair was done, and has not helped. gift: a frame for somebody else; before: what was done for it already. torn: the note on the frame could not be read when a job needed it. changed: something was written to the frame. worn, end: what the frame did not take on its way back, see flaws(). wrong: why the last file was not
 *  the right one. times: how often has which trouble been there? later: the frame was away for longer than a yes is good for, see SITTING */
let task = null;
/** The computer has slept since the frame was taken in hand: the timers of this page stood still. A frame that hears nothing from here for 12 minutes starts by itself, so what fails then is no fault of the cable. */
let slept = false, beat = Date.now();
/** What somebody has said yes to is good for this sitting: as long as the frame is in the hand of this page, and for so long (ms) after that. So a loose cable or a second try goes on by itself. After a longer time the owner may have used it in between,
 *  with new pictures on it, and is asked once more, as a page that is opened anew does it. hand: the last moment in which it was in hand for certain. After a sleep that is not said before the next beat: by then it is known whether the cable is out. */
const SITTING = 300000; let hand = null; const inHand = () => { hand = [clock(), clock(Math.min)]; }, longAway = () => !hand || hand[1]() < 0 || hand[0]() > SITTING;      // a clock that was set back since then says nothing about the time
setInterval(() => { const now = Date.now(), gap = now - beat; slept ||= gap > 90000; beat = now; if (gap < 90000 && frame && !frame.gone && !frame.away) inHand(); }, 1000);
/** How the names of the files with the copy begin. sum: which copy; the frame may not say it. */
const mac12 = () => task.mac.replace(/:/g, ''), begins = sum => (sum ? copyName({ mac: task.mac, sha256: sum }).replace('.bin', '') : 'picpak-original-' + mac12());

// ---------- screens ----------
let waiting = null;       // the screen that waits for a click: { yes, no, port, alone }
const GONE = () => new Stop('gone', 'The frame was unplugged.'), JOBS = ['install', 'update', 'restore', 'rescue', 'repair', 'clearReceipt', 'start'];
/** Is this job possible on the frame? The rescue takes the place of going back. */
const can = job => !here || (here.actions.includes(job) && !(job === 'restore' && here.actions.includes('rescue')));
/** Put one screen on the page. fill: the texts for its gaps; what gets no text is not there, and neither is a button for a job that is not possible. */
function show(id, fill = {}) {
  waiting = null; note('screen: ' + [id, fill.title].filter(Boolean).join(', ')); const s = $('#' + id);
  for (const e of s.querySelectorAll('[data-fill]')) { e.textContent = fill[e.dataset.fill] ?? ''; e.hidden = !e.textContent; }
  for (const e of s.querySelectorAll('[data-when]')) e.hidden = !fill[e.dataset.when];      // whole parts of a screen that only one of its moods needs
  for (const b of s.querySelectorAll('[data-say]')) if (JOBS.includes(b.dataset.say)) b.hidden = !can(b.dataset.say);
  for (const x of $$('.screen')) x.hidden = x !== s; $('#leash').hidden = !frame || frame.gone || working; const w = $('#waits'); w.textContent = astray && !s.textContent.includes(WAITS) ? ANYHOW : ''; w.hidden = !w.textContent;
  const h = s.querySelector('h2'); h.tabIndex = -1; h.focus(); scrollTo(0, 0); document.title = h.textContent;
}
/** The same, and wait for a click. -> what the button stands for, or the file that was chosen. port: a frame that is plugged in or wakes up is an answer, too ('new': not one that is there already).
 *  When the frame that waits is unplugged, that ends the waiting; alone: not if the screen does not need it. */
const ask = (id, fill, { port = false, alone = false } = {}) => new Promise((yes, no) => { if (frame?.gone && !alone) return no(GONE()); show(id, fill); waiting = { yes, no, port, alone }; });
const settle = (how, x) => { const w = waiting; waiting = null; w?.[how](x); };
/** The person wants to stop. quietly: and to begin again at the first screen */
class Leave extends Error { constructor(quietly = false) { super('leave'); this.quietly = quietly; } }
// The second click of a double click is no answer to the screen that the first one has brought: it only happens to be under the same finger
document.addEventListener('click', e => {
  const say = e.target.closest?.('[data-say]')?.dataset.say; if (!say || !waiting || e.detail > 1) return;
  if (say === 'choose') { const f = $('#file'); f.value = ''; f.click(); } else if (say === 'over') settle('no', new Leave(true)); else settle('yes', say);      // a dialog that is closed without a file changes nothing: the screen still waits
});
// The window for choosing stays open while the page goes on, for example because the frame came out for the stick with the copy. A file only answers a screen that asks for one.
$('#file').onchange = () => { const [f] = $('#file').files; if (f && $('.screen:not([hidden]) [data-say=choose]')) settle('yes', f); };
$('#stop').onclick = e => { if (e.detail < 2) settle('no', new Leave()); };
/** Since when has a port been there? Only of those that this page has seen coming: a few. It holds them on purpose. Chrome and Edge keep the object of a port only as long as somebody holds it, and make a new one the next time. Nobody else does while the
 *  person looks at the picture (screen "still"), and then a frame that has just been started would count as one that was there before. No test shows that: the simulated ports are always held. */
const came = new Map();
serial?.addEventListener('connect', e => { came.set(e.target, clock()); if (waiting?.port && ours(e.target)) settle('yes', e.target); });
setInterval(async () => { const w = waiting; if (w?.port !== true) return; const [p] = await ports(); if (p && waiting === w) settle('yes', p); }, 1000);      // it may have come just before the screen did
serial?.addEventListener('disconnect', e => { if (frame?.port !== e.target) return; frame.gone = true; $('#leash').hidden = true; if (!waiting?.alone) settle('no', GONE()); });

const STEPS = { repair: ['Connect', 'Back up', 'Install', 'Done'], install: ['Connect', 'Back up', 'Install', 'Done'], update: ['Connect', 'Update', 'Done'], restore: ['Connect', 'Your copy', 'Go back', 'Done'] };
function step(n, job = task?.job) {
  $('#steps').replaceChildren(...(STEPS[job === 'rescue' ? 'restore' : job] || []).map((t, i) => { const li = document.createElement('li'); li.textContent = t; if (i < n) li.className = 'done'; if (i === n) li.setAttribute('aria-current', 'step'); return li; }));
}

// ---------- at work ----------
/** So many seconds it will still take. s: so far; p: how much of it is done; usual: how long all of it usually takes; last: what was said before. The first parts go much slower than the rest, they hardly get smaller on the
 *  cable. So the measured time counts more and more, and alone only from the middle on: by itself it said "25 minutes" in the first minute of a job that took 4. Only a job that really is slow makes it go up again. */
const remaining = (s, p, usual, last = Infinity) => { const all = s / p, w = Math.min(1, 2 * p); return Math.min((usual * (1 - w) + all * w) * (1 - p), Math.max(last, all * (1 - p))); };
/** Something that must not be interrupted. The computer stays awake meanwhile, if the browser can see to that. minutes: what it usually takes, 0: a few seconds, or nobody knows */
async function work(title, about, minutes, job) {
  working = true; show('work', { title, about }); const bar = $('#bar'), t0 = Date.now(); let lock, last = '', more;
  const awake = async () => { if (!document.hidden) try { lock = await navigator.wakeLock?.request('screen'); } catch { /* then not */ } }; awake(); document.addEventListener('visibilitychange', awake);
  const progress = (p, what) => {      // never 100 % here: at the end it is still checking, and when that is done, there is another screen
    const seen = Math.min(p, 0.99), pct = Math.floor(100 * seen); bar.value = seen; bar.parentNode.style.setProperty('--p', seen); bar.parentNode.style.setProperty('--pct', pct); document.title = `${pct} % · ${title}`; if (what === 'chain' && task) task.risky = true;      // from now on, and until the job says that it is done, a cut can leave a frame that does not start
    const s = (Date.now() - t0) / 1000; if (s >= 4 && p >= 0.03) more = remaining(s, p, 60 * minutes, more);
    const left = !more ? `This takes about ${plural(minutes, 'minute')}.` : more > 100 ? `About ${Math.round(more / 60)} minutes left.` : more > 40 ? 'About one minute left.' : 'Less than a minute left.';
    const t = p >= 1 ? 'Checking everything once more…' : (what === 'chain' ? 'Replacing the small program that starts the frame — leave everything as it is. ' : what === 'check' ? 'Checking everything once more. ' : '') + left; if (t !== last) $('#left').textContent = last = t;
  };
  $('#left').textContent = ''; if (minutes) progress(0); else bar.removeAttribute('value');
  try { return await job(progress); } finally { working = false; document.removeEventListener('visibilitychange', awake); lock?.release().catch(() => {}); }
}
/** The same with the frame. */
async function onFrame(title, about, minutes, job) { try { return await work(title, about, minutes, job); } finally { task.changed ||= !!frame?.changed; task.worn = frame?.worn || task.worn; } }
/** Closed now, this page would leave something half done, a frame that waits, also one that only a page can let go on, or a copy that is not in any file. */
addEventListener('beforeunload', e => { if (working || (frame && !frame.gone) || taking?.waiting || astray?.leash === 0 || unsaved()) e.preventDefault(); });

// ---------- the way to the frame ----------
/** The frame that is plugged in, if this page may use it already. */
async function only() { for (;;) { const p = await ports(); if (p.length < 2) return p[0] || null; await ask('two'); } }
/** The frame may wait in its loader where this page cannot reach it any more: it was there, and this page does not know that it has started since. leash: after so many seconds its watchdog should start it (flasher.js); 0: never, as far as this page knows. Nobody is told
 *  to wait for that. To come back with it helps in both cases: this page finds it, and lets it go. It is not kept in the task, because it outlives that one. Until a frame is in the hand of this page, or has been heard, show() says it on every screen that
 *  does not do so itself, whatever has gone wrong before, and also on the first one after "Begin again". If nothing but a page leads out of there, closing this one asks first. taking: the frame that is being taken in hand just now, or let go. */
let astray = null, taking = null;
const WAITS = 'Perhaps the frame is still waiting for this page, and then its button does nothing.', FOUND = 'As soon as this page has found it, ', LETS = FOUND + 'click “Stop here, and let the frame start again”.',
  ANYHOW = `${WAITS} So do not leave it like that: plug it in, and connect it as before. ${FOUND}you can go on, or click “Stop here, and let the frame start again”.`;
/** Say how to connect the frame. The first screen and the hold-the-button second try are the same screen, 'welcome': the simple way first (plug in, press the button once), the held button only when the frame
 *  was not found or did not answer. held: so often this page has asked for its button to be held down before; anew: it is there, but only one that comes from now on counts.
 *  -> its port, from the browser's own list or because the page knows it and it has just appeared; null: none was chosen */
async function reach(way, held, anew) {
  // One that still waits is there as soon as the cable is in, and its button does nothing. So the button only helps if it is not there although the cable is.
  // While the frame may not start by itself (task.risky: the boot chain is not known to be complete) a press of its button may do nothing, and "it sleeps" would be a guess: the held button is the one hint that always helps
  const more = task?.risky ? { slow: 'Unplug the frame, hold its round button down, and plug the cable in while you press. Keep the button down while you count to three.' }
    : !astray ? { slow: 'Then press the round button on the frame once.' } : { slow: 'Look whether the cable sits firmly at both ends. If it does, the frame does not wait any more, but sleeps: press the round button on it once.', stop: `Do you want to stop here? ${WAITS} So plug it in all the same. ${LETS}` };
  const fill = way === 'again' ? { ...task.again, ...more } : way === 'hold' ? { title: 'Plug the frame in again, with its button held down', hold: '1', missed: MISSED(held) }
    : way === 'welcome' ? { title: 'Shoebox for your PICPAK frame', simple: '1' } : { missed: MISSED(held) };
  const port = await ask(['welcome', 'hold'].includes(way) ? 'welcome' : way, fill, { port: way === 'welcome' || anew ? 'new' : true }); if (port !== 'find') return port;
  if (way === 'welcome') { const p = await only(); if (p) return p; }      // a frame that is plugged in and was chosen before needs no window
  show('pick');
  // The browser tells this page nothing about a frame that was never chosen, so the press on the first screen cannot be seen here. But the original software switches its socket off a few seconds after
  // a press: a frame that can still be chosen in the window has woken only just now, by the press that the first screen has asked for. So on that way the choice itself counts as the press.
  try { const p = await serial.requestPort({ filters: USB_FILTER }); if (p && way === 'welcome' && !came.has(p)) came.set(p, clock()); return p; } catch (e) { if (e.name !== 'NotFoundError') throw e; return null; }
}
/** Take the frame at this port in hand: it waits in its loader already, or Shoebox answers and lets itself be held, or a person has said that the picture on it stands still (still: a clock that runs since then).
 *  since: a clock that runs since the port has appeared, if that was right after a press of the button. Then a frame that says nothing is reset about one second after that (approach.js, SEEN), and one of ours is heard until then.
 *  Throws a Stop; the code 'silent' stands for every frame that has not said a word, also one that has gone again: the original software switches its socket off after some seconds. e.again: what the person has said is used up.
 *  e.waiting: it may be waiting in its loader now; e.leash: does it stop that by itself? */
async function take(port, still, since) {
  show('looking'); slept = false; $('#drawing').textContent = ''; let said = null;      // that it has slept before this explains nothing of what fails now: otherwise a bad cable would be tried again and again, without a word
  try {
    return await enter(port, () => (taking = new Installer(port, pkg, note)), { expect: task.mac || undefined, still, came: since, met: i => {
      said = i; if (task.mac && i.mac !== task.mac) throw new Stop('wrong-frame', 'This is not the frame that was chosen.'); if (astray) astray = task.again = null; if (i.safe_mode && !task.tried) throw new Stop('safe-mode', 'The frame says that it has crashed several times.');
    }, busy: () => { $('#drawing').textContent = 'The frame is drawing a picture or tidying up. This page waits until it has finished.'; } });
  } catch (e) {
    if (astray && e.code !== 'wrong-frame' && taking?.there && !taking.waiting) astray = task.again = null;      // its loader was there, and it was told to start, for certain: whatever has gone wrong, it does not wait any more. Another frame says nothing about it
    const { waiting, leash } = e, again = !said && !!e.again, mute = (said ? ['refused'] : ['gone', 'refused', ...(task.tried ? ['old'] : [])]).includes(e.code);
    // If it has said something, but its loader did not, three times: that is no frame that says nothing
    throw Object.assign(mute ? new NoAnswer() : said && e.again && e.code === 'silent' ? new Stop('cable', e.message) : e, { again, waiting, leash });
  } finally { taking = null; }
}
/** The ways to a frame that says nothing, one after the other. With its button held down while it is plugged in no program runs on it at all, and no picture is interrupted. That is easy to get wrong, so it comes twice, with what goes wrong easily.
 *  "once", right after a press of its button, is the one exception from the rule that no picture is interrupted (docs/DESIGN.md, rule 5): the original software begins to draw at each press, and switches its socket off long before it
 *  has finished. So this comes only when the other way has led nowhere, and the screen says before what happens. The frame is restarted about one second after its port has appeared, and
 *  within SOON ms in any case, or not at all. */
const WAYS = ['hold', 'hold', 'once', 'hold', 'once', 'hold'], SOON = 4000;
/** What the screen "hold" says first. n: so often this page has asked before to hold the button down. It has seen the frame since then, and that one did not wait */
const MISSED = n => (n > 1 ? 'That has not worked this time either. Please try this way once more.' : n ? 'This page has seen your frame, but the frame was not waiting for it. Perhaps it was one of the mistakes below. So please try it once more, slowly.' : '');
/** Until a frame is in the hand of this page. One that says nothing has the original software, or does not work. It must not be interrupted while its picture changes, and only the person can see that. So they are asked each time, and then comes the
 *  next one of the WAYS. When there is none left this page stops, and says what else can help.
 *  What the person has said is good for one minute, for one restart, and only for a frame that was there when they were asked: one that has appeared since then has just been started, and may be drawing, whatever they have seen before. If the
 *  minute was over before anything was done, or the restart has led nowhere, they are asked again, twice at most. */
async function connect() {
  let way = task.again ? 'again' : task.way, still = task.still ? clock() : null, anew = false, more = 2, n = 0, held = 0; task.still = false;
  for (;;) {
    let port = anew || way === 'welcome' ? null : await only(), word = still, since; still = null;      // the first screen waits for a click, or for a frame that appears after a press: it never takes one by itself
    if (!port) {
      if (way === WAYS[n]) n++; port = await reach(way, held, anew); anew = false;
      if (port === 'nothing') { const go = await ask('nothing').catch(() => ''); way = go ? 'hold' : 'welcome'; if (go) Object.assign(task, { way: 'hold', nothing: true }); continue; }
      if (way === 'hold') held++; if (!port) { way = way === 'none' ? 'hold' : 'none'; continue; }      // not found: first the checklist, then the hold-the-button second try on the first screen
      since = ((way === 'once' || way === 'welcome') && came.get(port)) || undefined; word = since ? () => (since() < SOON ? 0 : Infinity) : null;
    }
    try { return await take(port, word, since); } catch (e) {
      note(`${e.code}: ${e.message}`); if (e.waiting) { astray = { leash: e.leash }; task.again = LOST(); } if (e.again && !more--) throw new Stop('mute', '');
      if (e.waiting && ['silent', 'gone'].includes(e.code)) { way = 'again'; continue; } if (e.code !== 'silent' && !(e.again && word)) throw e;
    }
    const asked = clock(); await ask('still'); const there = await only(); if (there && !(came.get(there)?.() <= asked())) { still = clock(); continue; }
    anew = !!there; way = WAYS[n]; if (!way) throw new Stop('mute', '');
  }
}
/** It has gone just after it went into its loader. Whether its watchdog runs already (astray.leash) makes no difference for what helps, and that is said. */
const LOST = () => ({ title: 'Please plug the frame in again', what: 'It has gone just when it had begun to wait for this page. Do that right away, and do not leave the frame like that overnight. If this page gets closed before you have done that, open it once more, and connect the frame as before.', safe: safe() });
/** Let the frame start again. -> was it told to? If not, only the watchdog of the chip can do it (flasher.js). */
async function letGo() { const f = taking = frame; frame = here = null; const told = await f.finish(); taking = null; astray = told ? null : { leash: f.leash }; return told; }
/** Let it start, and listen to what it says: after everything that was written, only that counts. -> its last INFO if all is well, else undefined: the next visit finds out more */
async function listen(title, about) {
  if (!await letGo()) throw GONE();
  const { mac, want } = task, { how, link, info, tried } = await work(title, about, 0, () => comesBack(ports, { mac, want })); await link?.close(); note(`after the start: ${how}`);
  if (how === 'ok') return info; if (how !== 'silent') throw Object.assign(new Stop(how, ''), { info: [tried, info].find(i => i?.settings_places < 3) || info });      // that is why it went back, and 1.4 does not know such a thing
  // Nobody has heard it, and only the person can see whether it works. The first answer is no reason yet to take anything off the frame: its light flashes very briefly, and without photos a press changes nothing on its screen.
  // Five flashes: since 1.5 a frame says in this way that it has crashed again and again
  const say = await ask('starts', {}, { port: 'new' }), no = say === 'no', { times } = task; if (say === 'five') throw new Stop('safe', '');
  if (no && (times.mute || task.nothing)) Object.assign(task, { tried: true, still: true, way: 'hold', again: null });
  else if (no || times.works) throw new Stop('mute', '');
  else { times.works = 1; task.tried = task.nothing = false; task.again = { title: 'Press the button on the frame once', what: 'The frame works, but it has not said anything to this page yet. Perhaps it is only asleep again.' }; }
}

// ---------- the copy of the original software ----------
// A file of the person is never deleted, emptied or replaced from here, also not one that this page has made and that has not turned out well. It writes only into a file that is empty and has the name of this very copy, sum and
// all. What it cannot prevent: when somebody agrees in the browser's own window to replace a file, Chrome and Edge empty that one at once, before the page hears of it. So what to choose there is said before, and every file gets
// a name of its own.
/** Is this file, as it is on the disk now, all of the copy? null: it cannot be reached, for example because the stick is out. One that is there and cannot be read is no copy; that is also what the browser says of a chosen file that was changed later.
 *  same.why: the name of the error, or 'other': it was read, and is something else */
async function same(f, { image, sum }) {
  let there = false; same.why = 'other';
  try { const file = f.getFile ? await f.getFile() : f; there = true; const b = new Uint8Array(await file.arrayBuffer()); return b.length === image.length && await sha256(b) === sum; }
  catch (e) { note(e.message); same.why = e.name; return there && e.name !== 'NotFoundError' ? false : null; }
}
/** Read everything on the frame that anything of ours will ever change, and see it saved. That is its memory up to FLASH_LIMIT (flasher.js). There may be more above that, where the original software can have put pictures: nothing of ours
 *  reads or writes there, so it stays as it is, and nothing here says that the copy is everything. */
async function makeCopy() {
  if (!task.copy) {
    const image = await onFrame('Reading the frame…', 'Your frame has its original software. Everything on it that Shoebox will ever change goes into one copy — the way back, should you ever want it. Reading changes nothing on the frame. In the end this page compares all of it with the frame once more.', 4, async p => { const b = await frame.backup(p); await frame.belongs(b); return b; }), sum = await sha256(image);
    task.copy = whole(image, sum, begins(sum), { read: 'Everything for the copy has been read from the frame. So far it is only in this page.' });
  }
  await keep();
}
/** 16 MiB that this page has in its memory, and that have to be in a file before anything is written. base: how the names of its files begin. files: those from which all of it was read back. doubt: [{ file, why }], those that should have it, and that could
 *  not be read or are something else: they stay as they are, and do not count. places: so many files it takes. n: so many names were given out. fails: so often a place has not taken it. read: what the person hears about it.
 *  bent: by its name something in the file has changed since it was saved. right, own: what the last question says about it, if it is not certainly the right one: what this page has seen, and what the person has to answer for */
/** What the save screen says the file is for (Astra, 1.7.0 review): only the original copy is the way back; the snapshot before a repair is not. */
const WAY = [{ wayhead: 'It is the only way back.', waytext: 'Without it nobody can ever bring the original software back to this frame, not even we.' },
  { wayhead: 'Keep it for troubleshooting.', waytext: 'It shows the frame as it is now, before the repair. To bring the original software back, you need your original copy: the file whose name begins with picpak-original.' }];
const whole = (image, sum, base, more) => ({ image, sum, base, files: [], doubt: [], places: 1, n: 0, fails: 0, tries: 0, done: false, ...more });
/** Something that is in this page only: then it is not left without a question. */
const unsaved = () => [task?.copy, task?.now].some(c => c && !c.files.length);
/** The name for the next file. So many this browser has given out for this copy already, also on another day: a new one is not to meet an older one. */
const given = (c, n) => { const key = 'picpak.copies.' + c.base; try { if (n) localStorage.setItem(key, n); return +localStorage.getItem(key) || 0; } catch { return 0; } }, named = c => { c.n = Math.max(c.n, given(c)); return `${c.base}${c.n ? `-${c.n + 1}` : ''}.bin`; };
const called = l => l.map(f => `“${f.name}”`).join(' and '), those = l => `The file${l.length > 1 ? 's are' : ' is'} called ${called(l)}.`;
/** Which of these files have all of the copy now? -> [those, { file, why, gone } for each of the others]. gone: it is not there, and nobody can say more about it */
const reads = async (c, files) => { const good = [], odd = []; for (const file of files) { const is = await same(file, c); if (is) good.push(file); else odd.push({ file, why: same.why, gone: is === null }); } return [good, odd]; };
const FETCHES = 'Is it only in your cloud folder? Then your computer fetches it first, and that can take some minutes.', OPENS = 'Checking the saved copy…', FIRST_SEEN = 'This page changes nothing on a frame before it has seen that its copy is there, and complete.';
/** The copy has to be in a saved file (J.T., 2026-12-26: one, on this computer, is enough). Each job calls this right before it writes, for from then on that file may be the only way back. Then every file that counts is opened again.
 *  At least one has to be read, and to be all of the copy, or nothing is written. One that can be read and is something else stops everything, too, until the person has said what to do about it. One that is not there now does not: whoever
 *  has a single socket had to take the stick out for the frame, and the frame out for the stick. -> which ones were read just now, for the person; '' if there is no copy that matters */
async function keep() {
  const c = ['repair', 'clearReceipt'].includes(task.job) ? task.now : task.copy, picker = !!window.showSaveFilePicker; let bad = '';
  while (c) {
    while (!c.done) {
      if (c.doubt.length) { bad = await doubtful(c); continue; }
      // If choosing a place has not worked twice, or if the browser cannot do it: by the downloads
      const self = !picker || c.fails > 1, fill = { note: bad, read: c.read, file: c.files[0]?.name, place: picker ? 'Choose another place…' : '', ...WAY[c.snapshot ? 1 : 0] };
      const say = await ask('save' + (self ? '-self' : ''), fill, { alone: true }); if (say === 'place') c.fails = 0;
      bad = say === 'save' ? await (self ? download(c, named(c), fill) : saveAs(c, named(c))) : ''; given(c, c.n); c.done = c.files.length >= c.places;
    }
    const [good, odd] = await work(OPENS, FIRST_SEEN, 0, () => reads(c, c.files)); if (good.length && odd.every(o => o.gone)) return ` Read just now${c.bent ? '' : ', and complete'}: ${called(good)}.`;
    Object.assign(c, { files: good, doubt: odd, done: false, was: true });
  }
  return '';
}
/** What is the matter with a file that does not count? */
const MATTER = { other: 'What is in it is not the same as the copy, or a part of it is missing.', NotAllowedError: 'Your browser does not let this page open it. If it asks you about that in a moment, allow it.',
  NotFoundError: 'It is not there now. If it is on a USB stick, plug the stick in again. If it is in your cloud folder, open that folder first.' }, matter = why => MATTER[why] || 'It cannot be read just now. Perhaps another program is using it, or somebody has changed it.';
/** Files that should have the copy, and that this page could not read, or that are something else. They stay where they are, and as they are. As soon as the stick is in again, or the browser allows it, they can be read once more; or the copy goes into
 *  another file. -> '' or what the next screen says */
async function doubtful(c) {
  const l = c.doubt, other = l.every(o => o.why === 'other'), again = l.length > 1 ? 'Read them once more' : 'Read it once more', anew = 'Save the copy once more…', first = other || c.tries ? anew : again, second = first === anew ? again : anew;
  let say = await ask('doubt', { title: other ? 'The saved file is not the same as the copy' : 'This page cannot read the saved file', note: c.wrong, what: l.map(o => `${called([o.file])}: ${matter(o.why)}`).join(' '), first, second, choose: l.some(o => !o.file.getFile) ? 'Choose the file again…' : '' }, { alone: true });
  c.wrong = ''; say = { first, second }[say] || say;
  if (say === anew) { Object.assign(c, { doubt: [], tries: 0, was: false }); return `${called(l.map(o => o.file))} ${l.length > 1 ? 'do' : 'does'} not count, but this page has left ${l.length > 1 ? 'them' : 'it'} as ${l.length > 1 ? 'they are' : 'it is'}. ${ELSEWHERE(++c.fails)}`; }
  if (say === again) {
    for (const { file } of l) try { await file.requestPermission?.({ mode: 'read' }); } catch (e) { note(e.message); }      // the browser only asks right after a click
    const [good, odd] = await work(OPENS, FIRST_SEEN, 0, () => reads(c, l.map(o => o.file))); c.files.push(...good); c.doubt = odd; c.tries++;
  } else if (await work(OPENS, FETCHES, 0, () => same(say, c))) { if (!await replaced(say.name, c, true)) { c.files.push(say); c.doubt = l.filter(o => o.file.getFile); } }
  else c.wrong = `${called([say])}: ${matter(same.why)}`;
  if (!c.doubt.length) { c.tries = c.fails = 0; c.done = c.was || c.files.length >= c.places; } return '';
}
const ELSEWHERE = n => (n > 1 ? 'That was not the first time, so here is another way.' : 'Please choose another place, or save it there under the new name that this page proposes.');
/** The person has chosen a file with another name than this page has proposed. If there was one with that name, the browser has emptied it (see above), and nobody can undo that here. The name may say what it was: the copy of another frame, or another one
 *  of this frame. Nothing is written into it: perhaps somebody can still bring back what was in it, and under that name the new copy would not be found again, or later it would be taken for what the name says.
 *  saved: the browser itself has put the copy there, as a download. Then only the name of another copy matters. -> true: this file does not count */
async function replaced(name, c, saved = false) {
  const [was, kind, mac] = name.match(/^picpak-(original|before-repair)-([0-9A-F]{12})/i) || []; if (name.startsWith(c.base) || (saved && !was)) return false;
  const mine = mac?.toUpperCase() === mac12(), only = mine && c === task.now && /original/i.test(kind);
  await ask('replaced', { title: !was ? 'Please leave the name of the file as it is' : !mine ? 'That was the copy of another frame' : only ? 'That was a copy of the original software' : 'That was an earlier copy of this frame', file: name,
    lost: (was ? '' : 'If you had a file with this name, it is empty now. ') + (saved ? '' : 'When somebody agrees to replace a file, the browser empties it at once, and this page has not written anything into it. ') + (was || saved ? 'What was in it before is gone now, and this page cannot bring it back.' : 'This page cannot bring back what was in it.'),
    what: !was ? 'The copy needs the name that this page proposes: only then can you find it again later.' : !mine ? 'That other frame needs it for its own way back. So look whether you have another copy of it, for example on a USB stick, and put it in this place again. If that frame still has its original software, this page can also make a new copy of it later.'
      : only ? 'It was the file that this page has asked you for. So look whether you have it in another place, for example on a USB stick, before you go on. Sometimes a computer or a cloud keeps older versions of a file, too: ask somebody who knows about that.' : 'For the way back only the copy counts that you are saving now, so nothing is missing. You can delete that file.' }, { alone: true }); return true;
}
/** Save the copy where the person wants it. It counts only after it was opened again from there, and compared. A file with something in it is not written to; that is only there if a browser does not empty it. What is written goes into a file of the browser's
 *  own first, and takes the place of the empty one in the very end: whatever fails before that changes nothing on the disk. -> '' or what the person has to know */
async function saveAs(c, name) {
  let to, mine, ok = false, there = false;
  try { to = await showSaveFilePicker({ suggestedName: name, types: [{ description: 'Copy of a PICPAK frame', accept: { 'application/octet-stream': ['.bin'] } }] }); }
  catch (e) { note(e.message); if (e.name === 'AbortError') return 'Nothing was saved. Please click the button again, and choose a place for the file.'; }
  if (to) {
    c.n = (c.n || 0) + 1; for (const f of c.files) if (await f.isSameEntry?.(to)) mine = f;
    const full = await to.getFile().then(f => f.size > 0, e => { note(e.message); return null; });      // null: nobody can say what is there
    if (full) {
      if (!await same(to, c)) return `There is something in “${to.name}” already. So this page has written nothing there, and the file is as it was. Please click the button again, and leave the name as this page proposes it.`;
      if (mine) return 'That is the file that you had already, and it is complete.'; c.files.push(to); c.fails = 0; return `This very copy was in “${to.name}” already, and it is complete. So this page has written nothing there.`;
    }
    if (full === false) {
      if (!mine && await replaced(to.name, c)) return ''; c.files = c.files.filter(f => f !== mine);
      try { ok = await work('Saving the copy…', 'Then this page opens it again, and compares all of it.', 0, async () => { const w = await to.createWritable(); try { await w.write(c.image); } catch (e) { await w.abort?.().catch(() => {}); throw e; } await w.close(); there = true; return same(to, c); }); } catch (e) { note(e.message); }
      if (there && !ok) { c.doubt = [{ file: to, why: same.why }]; return ''; }
    }
  }
  if (ok) { c.files.push(to); c.fails = 0; return mine ? 'That is the file that you had already. This page has saved the copy in it once more, and it is complete.' : ''; }
  return (mine ? 'That was the file that you had already. Your browser has emptied it when you chose it, and now it does not count any more. ' : '') + 'The copy could not be saved there. Perhaps there is not enough room, or the USB stick came out or is protected against writing. '
    + (to ? `If there is an empty file “${to.name}” there now, you can delete it: it is no copy. ` : '') + (++c.fails > 1 ? 'That was not the first time, so here is another way.' : 'Please choose another place.');
}
/** The other way: the file goes to the downloads, and the person shows it to this page. Only here the person has to choose the file once: the browser has written it without a handle, so this page truly cannot read it back by itself. */
async function download(c, name, fill) {
  const get = () => { c.n++; const a = Object.assign(document.createElement('a'), { href: URL.createObjectURL(new Blob([c.image])), download: name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); }; get();
  for (let bad = ''; ;) {
    const file = await ask('check', { ...fill, file: name, note: bad }, { alone: true }); if (file === 'save') { name = named(c); get(); bad = ''; continue; } if (file === 'place') { c.fails = 0; return ''; }
    if (await same(file, c)) { if (!await replaced(file.name, c, true)) c.files.push(file); return ''; }
    bad = same.why === 'other' ? 'That file is not the copy, or not all of it is there. Perhaps there is another one with the same name. Please go to your folder Downloads, and choose the one there, or save it again.' : `${called([file])}: ${matter(same.why)} Then choose it once more, or save it again.`;
  }
}

/** job: [why the copy is needed, what it means if it cannot be found, how the frame is then] */
const LAST = 'The original software on the frame is the last one that there is. Without your copy it would be gone for good, so this page does not go over it.', STAYS = 'Your frame goes on working as it is, with the Shoebox and the photos that it has.';
const WHY = {
  install: ['Shoebox may only come on the frame if you can go back. So this page checks first that your copy is good.', 'Without your copy there would be no way back, so this page does not go on with Shoebox.', 'Your frame goes on working with its original software.'],
  update: ['Your frame still has the original software as a reserve, and this step goes over it. So this page checks first that your copy is good.', LAST, STAYS],
  gift: ['The original software is still on the frame as a reserve, and this step goes over it. After that it is only in your copy. So this page checks first that your copy is good.', LAST, STAYS],
  odd: ['This step goes over a part of the memory of your frame in which there is something that this page does not know. Perhaps it is what is left of the original software. So this page checks first that your copy is good.', 'Perhaps something of the original software is in the part of the memory that this step goes over. So without your copy this page does not do it.', STAYS],
  restore: ['The original software comes from the copy that you saved before Shoebox came on the frame.', '', 'Your frame goes on working as it is.'],
};
/** Going back without the copy: is the original software really nowhere else? Where Shoebox can be installed, it is what starts. If what is read from the frame does not fit together, nobody can say whether it is there, too. */
const nowhere = () => (here.other === 'original' || here.state === 'damaged-note' || here.actions.includes('install') ? 'The original software itself is still on your frame. But this page puts everything back as it was before Shoebox, and that is only in your copy.'
  : `${here.state === 'unclear' ? 'Everything as it was before Shoebox' : 'The original software'} is only in your copy. Nobody else has it, not even we.`);
WHY.rescue = WHY.restore;
/** What the name of a file says about it, as this page has given it: from which frame it is, and what was in it then. of: another frame than this one; bent: it is not as it was, for the sum in its name is another one. If the note on the frame
 *  does not name a copy, nothing but its name can say that: in the file itself the programs and the settings have checksums, its pictures have none. */
const says = (name, sum) => { const [, of, was] = name.match(/^picpak-original-([0-9A-F]{12})(?:-([0-9a-f]{16}))?/i) || []; return { of: !!of && of.toUpperCase() !== mac12(), bent: !!was && !sum.startsWith(was.toLowerCase()) }; };
/** The copy is from this very frame, but the note on it names a later one; or nothing on the frame says any more which copy belongs to it. Then the person has to, and not every copy says from which frame it is.
 *  By its name it may be the one that the note names, and only not as it was. Then to look for "the newer one" would lead to the same file again. */
const vouch = async (image, named, name) => {
  const { mac, sha256 } = await verifyCopy(image), { bent } = says(name, sha256); if (bent && (!named || name.toLowerCase().startsWith(named.toLowerCase().replace('.bin', '')))) { if (await ask('changed') !== 'go') return false; if (named) return true; }
  return await (named ? ask('older-copy', { file: named, doubt: bent ? 'Careful: something in this file is not as its name says. Perhaps a part of it is damaged. If you have the same file in a second place, choose that one.' : '' }) : ask('vouch', { whose: mac ? 'The file is a complete copy of the original software of this very frame. Usually a note on the frame says that it is the right one, but this note is damaged.'
  : 'The file is a complete copy of the original software of a frame, but it does not say of which one. Usually a note on the frame says that it is the right copy, but this note is damaged. So only you can know whether it is from this frame. If you have made copies of several frames and are not sure, do not use it: with the copy of another frame this one may never work properly again.' })) === 'go';
};
/** The person's own copy, from where it was saved, and checked: all of it is there, it is from this frame, and it is the one that the frame itself names. For going back an older one will do if that one is gone.
 *  -> false: it cannot be found, and the person has chosen what is possible without it. That is only offered for a frame that does nothing any more: on one that works, Shoebox needs a way back */
async function findCopy() {
  const [why, hopeless, safe] = WHY[['empty', 'unknown'].includes(here.other) && task.job === 'update' ? 'odd' : task.gift ? 'gift' : task.job], file = begins(here.receipt?.sha256), broken = task.job === 'rescue' || ['going-back', 'unknown', 'unclear'].includes(here.state);
  while (!task.copy) {
    let f = await ask('need-copy', { title: task.wrong ? 'This is not the right file' : 'Show this page your copy of the original software', why: task.wrong || why, file });
    if (f === 'lost') f = await ask(task.job === 'rescue' && can('repair') ? 'without' : 'no-copy', { why: hopeless || nowhere(), safe: broken ? '' : safe, start: begins(), reserve: 'If Shoebox does not start this time either, the frame goes back to its original software by itself.' });
    if (f === 'done') { if (task.job === 'install') task.job = 'repair'; throw new Leave(); } if (f === 'repair') return false;      // without a copy it does not go on where it stopped
    task.wrong = ''; if (f.size !== FLASH_LIMIT) { task.wrong = `“${f.name}” is not a copy of a frame, or a part of it is missing: it has the wrong size.`; continue; }
    // If it is only in the cloud, reading it takes as long as the computer needs to fetch it, and nothing else on the page would show that
    let image; try { image = await work('Opening your copy…', FETCHES, 0, async () => new Uint8Array(await f.arrayBuffer())); } catch (e) { note(e.message); task.wrong = `This page cannot open “${f.name}”. If it is in your cloud folder, open that folder first and let the file be downloaded. Then choose it again.`; continue; }
    // What the person has said yes to was another file, perhaps
    task.vouched = false; const check = p => (task.job === 'install' ? frame.matches(image, p) : frame.belongs(image, { vouched: task.vouched, back: ['restore', 'rescue'].includes(task.job) }));
    let facts = await onFrame('Checking your copy…', 'Is all of it there, and is it from this frame?', 0, check).catch(e => { if (e.code !== 'vouch') throw e; return e; });
    const asked = facts instanceof Stop, now = await sha256(image), named = now === here.receipt?.sha256, { of, bent } = says(f.name, now), nameless = !(await verifyCopy(image)).mac, ANOTHER = 'Then please choose the other file.';
    if (asked) {
      if (of && nameless) { task.wrong = `By its name “${f.name}” is the copy of another frame, and nothing shows that it belongs to this one. With the copy of another frame this one may never work properly again.`; continue; }
      if (!await vouch(image, facts.named, f.name)) { task.wrong = ANOTHER; continue; } task.vouched = true; facts = await onFrame('Checking your copy…', 'Is all of it there, and is it from this frame?', 0, check);
    } else if (bent && !named && task.job !== 'install' && await ask('changed') !== 'go') { task.wrong = ANOTHER; continue; }
    // Only what the note on the frame names, or what is on the frame byte for byte, is known to be the right one, and complete
    task.copy = whole(image, now, begins(now), { files: [f], done: true, bent: bent && !named, right: named ? '' : 'This copy is from this very frame, and the original software in it is complete.',
      own: named ? '' : bent ? 'Something in this file has changed since it was saved, and you have chosen to use it all the same. The original software in it is complete.' : asked && nameless ? 'You have said that this copy is from this frame. The original software in it is complete.' : '' });
  }
  return true;
}

// ---------- the jobs ----------
const sure = async (id, fill) => { while (!task.sure) task.sure = await ask(id, fill) === 'go'; task.later = false; };
/** Nobody knows how this frame behaves if a new version does not start. Only an update next to a start program that is neither ours nor the tried factory one still asks this: a first installation and the repair
 *  replace the frame's start program with Shoebox's own, so their way back no longer hangs on the old one. */
const knownStart = async () => { if (!here.loader.known && !task.loader) { if (await ask('unknown-start') !== 'go') throw new Leave(); task.loader = true; } };
const FIRST = 'The frame checks itself, and then it reports to this page. That takes up to a minute.';
const DO = {
  async install() {
    step(1); if (here.state === 'original') await makeCopy(); else await findCopy();
    step(2); await sure('sure', { since: here.state === 'original' ? '' : 'What has come on the frame after your copy was saved, for example new pictures, is not in that copy.', reserve: 'If Shoebox does not start properly, the frame is built to go back to the original software on it by itself; and should even that not happen, this page can bring it back with your copy.' }); const read = await keep(); if (frame.gone) throw GONE();
    task.want = await onFrame('Installing Shoebox…', 'First this page compares the frame with your copy, then it writes Shoebox.' + read, 3, p => frame.install(task.copy.image, p)); task.risky = false;
    const info = await listen('Shoebox starts for the first time…', FIRST); if (info) await finished(info);
  },
  async update() {
    step(1); if (here.other !== 'shoebox') await findCopy(); await knownStart(); const read = await keep(); if (frame.gone) throw GONE();
    task.want = await onFrame(task.gift ? 'Installing Shoebox in the other half of the memory…' : 'Updating Shoebox…', 'Your photos and settings stay on the frame.' + read, 1, p => frame.update(p, task.copy?.image, { loader: task.loader }));
    const info = await listen('The new Shoebox starts…', FIRST); if (info) await finished(info);
  },
  async restore() {
    step(1); if (!await findCopy()) { Object.assign(task, { agreed: spot(), proven: false, later: false }); return DO.repair(); } step(2); await sure('sure-back', task.copy.own ? { own: task.copy.own } : { right: task.copy.right || 'This is the right copy, and it is complete.' }); const read = await keep(), dead = task.job === 'rescue'; if (frame.gone) throw GONE();
    task.end = await onFrame('Bringing the original software back…', 'Everything is written and compared, so this takes its time.' + read, 4, p => (dead ? frame.rescue(task.copy.image, p, { vouched: task.vouched, dead }) : frame.restore(task.copy.image, p, { vouched: task.vouched, worn: task.worn }))); task.risky = false;
    task.want = 'original'; if (!await letGo()) throw GONE(); await finished(null);
  },
  rescue: () => DO.restore(),
  /** Shoebox once more into its own half, without the copy. The original software in the other half is not touched. What is lost by it the person has read before the yes (the screen "without"). And nothing is written over because of something that is
   *  only probably so: first the frame is started once more, and asked; then it has to be the same frame, as it was before; and then everything that is on it now goes into a file. Whoever is interrupted goes on where that was. */
  async repair() {
    task.job = 'repair'; step(1); if (!task.proven) return onceMore(); if (!task.now) await makeNow();
    const read = await keep(), { now } = task; step(2); if (frame.gone) throw GONE(); const again = e => { throw e.code === 'not-now' ? new Stop('works', '') : e; };      // it has answered after all
    // Once the first of it is written the frame is not as in that file any more, and does not have to be: then this only goes on
    task.want = await onFrame('Installing Shoebox…', 'This page writes Shoebox once more into its own half of the memory. The original software in the other half is not touched.' + read, 3, p => frame.repair(p, { dead: true, image: now.begun ? undefined : now.image }).catch(again).finally(() => { if (frame?.changed) now.begun = true; })); task.risky = false;
    const info = await listen('Shoebox starts for the first time…', FIRST); if (info) return finished(info);
    if (task.tried) { task.over = true; nth('anew'); }      // it is there anew, and still nobody sees anything. To write it again and again would never end, so the person hears that, and decides
  },
  /** Even a torn note only goes after everything on the frame is in a file that was read back: the same rule as for every other write. */
  async clearReceipt() {
    if (!task.now) await makeNow(); const read = await keep(); if (frame.gone) throw GONE();
    await onFrame('Removing the note…', 'First this page compares the frame with the saved file, then it removes the note.' + read, 1, p => frame.clearReceipt(task.now.image, p)); task.job = ''; here = null;
  },
  /** Shoebox is there and would start, but it has not said that it works. So it is started, and asked. A frame that has not said anything is not listened to for a minute: perhaps it cannot talk. */
  async start() {
    if (task.job === 'start') task.job = ''; if (here.state === 'unclear' && !here.running) { await letGo(); task.again = PRESS; return; }
    const info = await listen('Starting the frame…', 'Then this page asks it how it is.'); if (info && task.want) await finished(info);
  },
};
/** What a yes to the repair without the copy was good for: which half is ours next to the original one, and which note the frame has. Nothing of that changes while the frame starts, nor by the repair. The start
 *  program is not in it: the repair itself replaces it with Shoebox's own. */
const spot = () => JSON.stringify([here.beside, here.receipt?.sha256 ?? null]);
/** Does the frame really do nothing? It has just been said, but what follows cannot be undone. So it is started once more, and asked who it is. Whatever answers ends this, and so does anything that the person sees. What says itself that it has crashed again and
 *  again, by its answer or by its light, does not have to be looked at: that agrees with what the person has said. */
async function onceMore() {
  const { mac } = task; if (!await letGo()) throw GONE();
  const { how, link } = await work('Starting the frame once more…', 'This page asks it who it is. If it answers, there is nothing to repair.', 0, () => comesBack(ports, { mac })); await link?.close(); note(`started once more: ${how}`);
  const say = how === 'silent' ? await ask('starts', {}, { port: 'new' }) : how; if (!['safe', 'five', 'no'].includes(say)) { Object.assign(task, { job: '', agreed: '', tried: false, nothing: false }); throw new Stop('works', ''); }
  Object.assign(task, { proven: true, tried: true, still: say === 'no', way: 'hold', again: null });
}
/** The same part of its memory now, as it is: photos, what is left of Shoebox, and the original software. This page cannot bring it back by itself, but then it is not gone. If it cannot be read, not even over another cable, this page stops: without that file nothing is written. */
async function makeNow() {
  const image = await onFrame('Reading the frame…', 'Your photos, what is left of Shoebox and the original software go into a file, before anything is written.', 4, p => frame.backup(p)).catch(e => { if (e.code !== 'cable' || !task.times.cable || frame.gone) throw e; note(e.message); });
  if (!image) { await ask('unread'); throw new Leave(); } const sum = await sha256(image);
  task.now = whole(image, sum, `picpak-before-repair-${mac12()}-${sum.slice(0, 16)}`, { places: 1, snapshot: true, read: 'Before this page writes anything, this goes into a file: your photos, what is left of Shoebox, and the original software as it is now. This page cannot bring it back by itself, but somebody who helps you may need it one day.' });
}
/** What a memory with worn-out places has not taken on the way back (installer.js, spread). It is only said: there is nothing to decide, and nothing that would help */
function flaws({ worn, left }, before = false) {      // before: that was compared before the frame was away for longer than SITTING. What its owner has put on it since is not in the copy
  const n = worn.length, all = !n && !left.length;
  return { same: before ? `After the writing this page compared the frame with your copy: ${all ? 'everything' : 'all that the original software needs to start'} was the same, byte for byte. If something has come on the frame since then, for example new pictures, it is still there.`
    : `This page has compared everything that is in your copy with the frame. ${all ? 'It is the same, byte for byte.' : 'All that the original software needs to start is the same, byte for byte.'}`,
    worn: n ? `But ${n > 1 ? `${n} small places` : 'one small place'} in the memory for its pictures ${n > 1 ? 'are' : 'is'} worn out, and could not be written. So one of its pictures may be damaged, and what was stored there before may still be there, for example a part of a photo of yours. To go back once more does not help.` : '',
    left: left.length ? 'Something small of Shoebox could not be erased, because that place in the memory is worn out. The original software does not use that place, so nothing has to be done about it. If you connect the frame to this page again one day, the page may say that something was not finished, or that a note is damaged. That is only what was left over: leave the frame as it is then.' : '' };
}
/** The frame is as it was meant to be. info: what it says about itself; null: the original software, which says nothing */
async function finished(info) {
  const { job, mac, copy, gift, now } = task; step(9); if (!info) { await ask('restored', flaws(task.end, task.later)); await ask('bye', { title: 'That is all', about: 'Thank you for trying Shoebox.', end: 'You can unplug the frame and close this page.' }); }
  const fine = info.store !== 'error' && info.settings_ok !== false, but = places(info), photos = info.photos > 1 ? `its ${info.photos} photos are there` : info.photos ? 'its photo is there' : but ? '' : 'everything is in order';
  const good = `The frame has said so itself: Shoebox ${info.fw} is running${fine && photos ? `, and ${photos}` : ''}.`;
  // "Your frame is ready" and the step for a new owner are offered in this function alone, and only below this line: a frame that reports that it cannot read its photos or its settings is not called
  // ready and gets no further step, whatever else it says. Its screen says what is wrong, and what to do about it
  if (!fine) { await ask('unwell-done', { good, bad: info.store === 'error' ? 'But it cannot read its photo memory just now.' : 'But it cannot read its settings just now.' }); throw new Leave(true); }
  // The one screen at the end of an installation. It is only reached when the frame has reported healthy storage and settings (invariant B, the !fine gate above), and so is the small step for a gift
  if (job === 'install') for (;;) {
    const say = await ask('done', { good, bad: but, greets: 'Its screen flickers for about 20 seconds now, and then it shows a greeting. That is normal.',
      saved: copy?.files.length ? `${those(copy.files)} It is the only way back to the original software, and it is private: the pictures from before Shoebox are in it, and the password of your Wi-Fi if the frame knew it. If you like, copy it to a USB stick as well one day — good to have, never a step you owe this page.` : '' });
    if (say === 'gift' && await ask('gift') === 'update') { task = { mac, job: 'update', gift: true, before: 'Shoebox is on your frame, and it works. Only the step for a new owner was not done. You can do it on another day, with this page.', times: {}, again: { title: 'Press the button on the frame once', what: 'It has gone to sleep in the meantime.' } }; return; }
  }
  await ask('ready', { title: gift ? 'The frame is ready for its new owner' : job === 'update' ? 'The update is done' : 'Your frame is ready', good: good + (gift ? ' Later updates need only the photo page.' : ''), bad: but, copy: gift ? 'Your copy belongs to this frame,' : job === 'repair' ? 'Go on looking for your copy' : 'Keep your copy',
    keep: gift ? `and now the original software is nowhere else. So give it to the new owner, or keep it for them. ${those(copy.files)} But it is private: the pictures that were on the frame before Shoebox are in it, and the password of your Wi-Fi if the frame knew it.`
      : job === 'repair' ? `of the original software. Only with it can everything become again as it was. Its name begins with ${begins()}.${now ? ` And keep ${called(now.files)}: in it is what was on the frame before. It is private, too.` : ''}`
      : `of the original software: it is the only way back.${copy ? ` ${those(copy.files)}` : ''}` });
}

/** Is version a newer than b? */
const newer = (a, b) => { const [x, y] = [a, b].map(v => v.split('.').map(Number)), i = [0, 1, 2].find(i => x[i] !== y[i]); return i !== undefined && x[i] > y[i]; };
/** The first moments of an installation and the last ones of going back leave the same on a frame. So both are offered, and what the person has come for is recommended. */
const BOTH = { install: 'Put Shoebox on the frame', restore: 'Bring everything back as it was before Shoebox…', rescue: 'It does nothing any more: bring the original software back…' };
/** What is on this frame, and what does the person want to do about it? -> a job */
async function choose() {
  // An untouched frame with its original software needs no question for the usual way: the backup begins (it changes nothing), and "Your frame has its original software" is a line on the screens that follow.
  // Only somebody who has come because the frame does nothing keeps the screen with the choice: for them "it answers, and it is the original" is news.
  if (here.state === 'original' && !task.nothing && !task.tried) { task.sure = false; return 'install'; }
  const wants = task.nothing ? 'rescue' : 'install', [first, second] = Object.keys(BOTH).filter(can).sort((a, b) => (b === wants) - (a === wants));
  const { state, receipt, running, refused, other, fixable } = here, has = running?.version, brings = manifest.version;
  const id = state === 'gave-up' && task.times.back > 1 ? 'twice' : state === 'shoebox' ? (refused ? 'unwell' : newer(has, brings) ? 'newer' : here.newest || has === brings ? 'newest' : 'older') : { 'damaged-note': fixable ? 'torn' : 'no-note', silent: 'no-start' }[state] || state;
  // stuck: there is no button for a frame that does not work, so the person has to hear what else there is. Since 1.6.0 a cut inside the chain writes can leave the table unreadable, too; situation() sees that (boots) and leads to install or restore
  // "Try once more" needs no question right after this page has tried it. Later it does: the frame has gone on with its original software since then
  let say = await ask(id, { has, brings, anew: task.times.anew ? 'This page has just put Shoebox on the frame anew, without your copy, and the frame still does nothing. So it hardly helps to do the same once more.' : '', safe: safe(state),
    whole: here.boots === false ? '' : 'The original software is complete, and it is what starts on the frame.',
    risk: here.boots === false ? 'The original software is still saved in its half of the memory, but the frame may not start by itself: the small program that starts everything is not complete. So keep the frame connected until one of the steps below is done. If the cable comes out, hold the round button down while you plug it in again, then open install.html once more and go on with this frame\'s saved copy.' : '', stuck: can('restore') || can('rescue') ? '' : task.nothing || task.tried ? 'If it does not work, this page cannot help it: something else than Shoebox or the original software has changed its memory. Please ask for help where you got this page.' : 'If it does nothing any more, begin again, and click “Repair it” on the first screen.', tried: can('restore') || can('rescue') ? '' : 'It does nothing any more: bring the original software back…', first: BOTH[first], second: BOTH[second], rest: here.receiptDamaged ? '' : 'Has this page told you, at the end of going back, that something of Shoebox could not be erased? Then this is what was left over. The original software is back already, and does not use that place. So leave the frame as it is.', why: refused?.why, what: refused?.what, places: running ? places(running.info) : '', file: begins(receipt?.sha256), gift: other === 'shoebox' ? '' : 'Is this frame for someone else? If you install Shoebox again, later updates need only the photo page. The original software is then only in your copy.' });
  if (say === 'done') throw new Leave(); if (say === 'tried') { Object.assign(task, { tried: true, sure: false }); here = null; return 'rescue'; } say = { first, second }[say] || say;
  Object.assign(task, { gift: id === 'newest' && say === 'update' && other !== 'shoebox', sure: say === 'install' ? state === 'gave-up' && task.times.back > 0 && !task.later : state === 'dead' }); return say;
}
/** This trouble is there once more. -> how often since the first screen */
const PRESS = { title: 'Press the button on the frame once', what: 'Then this page looks at it again.' }, nth = code => (task.times[code] = (task.times[code] || 0) + 1);
/** Connect the frame, ask it where it stands, and do what the person wants of what is possible. Whatever goes wrong ends this with an error, and the next visit goes on from there. */
async function visit() {
  if (!frame) { step(0, task.job || (task.nothing ? '' : 'install')); frame = await connect(); slept = false; astray = null; Object.assign(task, { mac: frame.mac, again: null }); if (longAway()) Object.assign(task, { sure: false, later: true }); inHand(); }
  // boots === false makes the visit risky only where this page has a way on (actions): on a frame that it does not understand and has never touched ('unsupported', 'unknown') it offers nothing, changed nothing,
  // and must not claim an unfinished installation or a saved copy. A saved file is a fact only where something shows one: the complete note on the frame (a copy was saved before it was written), or the
  // copy in this page's hand — never boot uncertainty by itself
  if (!here) { if ($('#looking').hidden) show('looking'); here = await frame.situation({ tried: task.tried || task.nothing }); task.risky = here.boots === false && here.actions.length > 0; task.filed = !!task.copy || here.receipt?.mac === here.mac; note(`found: ${here.state}, other half: ${here.other}, boots: ${here.boots}, possible: ${here.actions.join(' ')}`); }
  const { state, running } = here, { want } = task; if (state === 'shoebox') task.tried = task.nothing = false;
  // In the middle of going back the frame is no longer what it has said before, and in the end all of the original is there. So this goes on: it writes only what is still missing, compares, and then the person hears that it is done
  // (If all of it was written and compared already, and the original software was used since, it is done.)
  if (task.changed && task.copy && !(want && task.later) && ['restore', 'rescue'].includes(task.job) && ['original', 'unclear'].includes(state)) { if (state === 'original') task.job = 'restore'; return DO.restore(); }
  // Is the note really damaged? Only then the way leads back over the original software. If it can be read now, the job goes on that the person has come for
  if (task.torn && state !== 'unclear') { task.torn = false; if (!here.receipt) Object.assign(task, { job: 'restore', sure: false }); }
  // What was read does not fit together. Going back would cost the photos of a frame that perhaps works, so the page looks again first, over another cable. Only after that there is a choice
  if (state === 'unclear' && nth('unclear') < 2) throw new Stop('unclear', '');
  if (want) {      // it was written before, and only the word of the frame was missing
    const how = want === 'original' ? (state === 'original' || (task.end.left.length && ['damaged-note', 'begun', 'going-back'].includes(state))) && 'ok' : running && became(running.info, want); if (how === 'ok') { const info = running?.info || null; if (!await letGo()) throw GONE(); return finished(info); }
    if (how) throw Object.assign(new Stop(how, ''), { info: running?.info }); if (state !== 'silent') { Object.assign(task, { want: null, job: '', sure: false }); nth('back'); }
  }
  if (state === 'silent' && !task.tried) { if (frame.running) throw new Stop('unclear', 'What the frame says about its program and what is in its memory do not agree.'); return DO.start(); }
  // Nor does the yes to a repair without the copy last longer, and what is in its file is older than what is on the frame now. So that one begins anew: with the copy, or with what is lost without it
  if (task.later && task.job === 'repair') Object.assign(task, { job: 'rescue', agreed: '', proven: false, now: null, want: null });
  if (task.job === 'repair' && task.agreed && state !== 'shoebox' && task.agreed !== spot()) { Object.assign(task, { job: '', agreed: '', proven: false }); throw new Stop('unclear', ''); }      // that yes was for a frame that was different
  if (task.over || !here.actions.includes(task.job)) { task.over = false; task.job = await choose(); }
  if (here) await DO[task.job]();      // otherwise the person has said more, and it is looked at again
}

// ---------- when something goes wrong ----------
/** What is still there? This is only said where the order in which installer.js writes makes it true. That nothing is lost is said nowhere: the photos of the person may be gone, or what they had set. */
const SAFE = { install: 'The original software is still on the frame, and this page does not write over it.', update: 'The Shoebox that was on the frame is still there, and so are your photos.',
  restore: 'The original software is not lost: all of it is in your copy. But the frame may not work until this is finished.' };
SAFE.rescue = SAFE.restore; SAFE.repair = 'The original software is still on the frame, in its own half of the memory. This page does not write there.'; const ODD = ['safe', 'safe-mode', 'unclear', 'other-half', 'unsure'], safe = code => (!task.changed ? (task.before ? 'Shoebox is on your frame, and nothing was changed in this last step so far.' : 'Nothing was changed on your frame just now.') : ODD.includes(code) || code === 'trial' ? '' : task.want && code !== 'back' ? 'Everything is written already. Now the frame only has to start.' : SAFE[task.job] || '');
const LOOK = 'Look again', DAMAGED = 'If you have done this, and the frame still says the same, something in its memory is damaged. Then bring the original software back with your copy. After that you can put Shoebox on the frame anew.',
  IF = 'If the frame works, leave it as it is. If it does nothing any more, even after a press of its button, this page can bring the original software back from your copy.';
/** code: [what has happened, why, what helps, the button, what helps if that did not]. Where nothing is said here, installer.js or approach.js has said it. */
const TROUBLE = {
  silent: ['This page cannot go on with this frame', 'Its software is neither the one from your copy, nor a Shoebox that says that it works. So this page cannot be sure of a way back, and changes nothing.', IF, 'Leave the frame as it is'],
  'not-now': ['The original software has updated itself', 'The frame has another version of it now than your copy. So nothing has to be brought back, and this page changes nothing.', IF, 'Leave the frame as it is'],
  'in-use': ['Another window or program is using the frame', 'Only one at a time can talk to it.', 'Close the photo page picpak.html, other windows with this page, and every other program that uses the frame. Then try again.'],
  cable: ['The connection to the frame is not good', 'Something got lost between the computer and the frame. Perhaps that is the cable.', 'Try again. If it happens once more, unplug the frame, and plug it in again with another cable, or into another USB socket of this computer.'],
  loose: ['The connection to the frame breaks off again and again', 'This page was at work each time, and had to begin that work again from the start. If nobody has pulled the cable, it is loose, or it is damaged.', 'Take another USB cable, or another USB socket of this computer, and let the frame lie still while this page is at work. Then go on.', 'Go on'],
  mute: ['The frame does not answer', 'Perhaps it works all the same, and only the connection is missing.', 'Unplug it. Plug it in again with another USB cable, or into another USB socket of this computer, and press its button once. Is the photo page open? Then close it.', LOOK],
  works: ['The frame does something after all', 'So this page does not write over it. Perhaps it works, and only the connection was missing.', 'Plug it in with another USB cable, or into another USB socket of this computer. Then this page looks at it again.', 'Go on'],
  busy: ['The frame is busy', '', 'Wait until its picture stands still, then try again. If that does not help, connect the frame on the photo page: it says what is wrong.'],
  old: ['This Shoebox is too old for an update', 'First the original software has to come back from your copy. After that you can put the new Shoebox on the frame.', 'The next screens show how.', 'Go on'],
  'not-a-frame': ['This is not a PICPAK frame', 'It is something else that has the same name in the list.', 'Unplug it, and plug in your frame.', 'Go on'],
  locked: ['This frame is locked', '', '', 'Leave the frame as it is'],      // what installer.js says (secure boot or encrypted memory); nothing was changed
  small: ['The memory of this frame is too small', '', '', 'Leave the frame as it is'],
  'wrong-frame': ['This is another frame', 'It is not the one that you began with, and every frame needs its own copy.', 'Unplug this one, and plug in the frame that you began with.', 'Go on'],
  backup: ['The frame has changed since the copy was made', 'The software on it has written something in the meantime. So the copy is no longer complete.', 'This page reads the frame once more, and you save the new copy.', 'Read the frame once more'],
  restore: ['The original software on the frame has changed', 'It is not where your copy has it. So first everything has to go back to how it is in your copy.', 'After that you can put Shoebox on the frame.', 'Go on'],
  note: ['The note on the frame is damaged', 'It should say which copy belongs to this frame. Without it this page does not write over the original software.', 'Bring the original software back with your copy first. After that you can put Shoebox on the frame anew.', 'Go on'],
  useless: ['This page cannot make a good copy of this frame', 'What it has read is not complete, or does not fit together. So it would not be a safe way back.', 'Let the frame start, and leave it alone for some minutes: perhaps its original software is just updating itself. Then try again. If it stays like this, Shoebox cannot be installed on this frame.'],
  trial: ['The new Shoebox is still checking itself', 'It does that after its first start.', 'Leave the frame plugged in, wait a minute, then look again.', LOOK],
  back: ['The frame went back to the Shoebox that it had', 'The new version did not report in time that all is well. So the frame took the one that it had before, by itself.', 'Perhaps the frame was only unplugged too early. So try it once more, and leave it plugged in.', 'Try once more', 'This was not the first time, so perhaps the new version does not suit your frame. Leave the frame with the Shoebox that it has. Perhaps a later version helps.'],
  'safe-mode': ['Shoebox has stopped several times', 'The frame says that its program has crashed again and again. Now it does only the most necessary things.', 'Unplug the frame, and wait half a minute. Press its button once. If its light flashes five times then, that is how it should be: the frame tries to start as always. Wait until its picture stands still. Then plug it in again and press the button once more.', LOOK, DAMAGED],
  unclear: ['Something about this frame does not fit together', 'What it says and what this page reads from its memory is not the same. Perhaps that is only the connection, and not the frame.', 'Unplug it. Plug it in again with another USB cable, or into another USB socket of this computer, press its button once, and wait a minute.', LOOK, DAMAGED],
  unsure: ['This page is not sure how your frame is', 'It has looked at the frame several times, and what it reads from the memory still does not fit together. Perhaps that is only the connection, and not the frame.', IF, 'Leave the frame as it is'],
  store: ['The frame cannot read its photos just now', '', ''],      // what else there is to say, the library says
  settings: ['The frame cannot read its settings just now', '', ''],
  loader: ['The start program of this frame does not fit', '', ''],
  guard: ['The frame could not be made ready', '', ''],
  panel: ['The screen of the frame could not be made ready', '', ''],
  'no-repair': ['Without your copy nothing can be done for this frame', '', ''],
  'no-backup': ['Nothing was changed on this frame', 'Before this page writes or removes anything, everything on the frame has to be saved in a file and checked — or a complete note of an earlier installation has to be on the frame. Neither is so.', 'Begin again from the start: then this page saves the copy first.', 'Begin again'],
  internal: ['That did not work', '', ''],
  write: ['Something was not written correctly', 'This page reads everything again that it writes, and this time it was not the same.', 'Try again. If it happens several times, the memory of the frame may be worn out: then stop, and ask for help.'],
};
/** The same as "back", if the frame says why (INFO: settings_places). */
TROUBLE.worn = [TROUBLE.back[0], 'The frame keeps its settings in three places, and not all of them are in order. A new version only stays if it can use them all. So the frame took the one that it had before, by itself.', 'With the Shoebox that it has the frame goes on as before.', TROUBLE.back[3], 'So leave the frame as it is. It puts those places in order by itself if it can: then you can try the update again another day.'];
TROUBLE.safe = TROUBLE['safe-mode']; TROUBLE['other-half'] = TROUBLE.unclear;
/** What helps a frame that perhaps still waits, instead of a press of its button: that does nothing then, see ANYHOW */
const PLUG = 'Unplug it, and plug it in again, with another USB cable if you have one, or into another USB socket of this computer. Then try again. If this happens again, please ask for help.';
/** out: a button with another way out. often: trying it has not helped, so now that is the recommended one. -> has the way out been chosen? */
async function trouble(e, out = '', often = false) {
  const [title, what, next, button = 'Try again', then] = TROUBLE[e.info?.settings_places < 3 && e.code === 'back' ? 'worn' : e.code] || TROUBLE.internal; note(`trouble: ${title}`);
  const helps = next || e.what || 'Try again. If it happens once more, ask for help where you got this page, and send the text below with your question.';
  return often === (await ask('trouble', { title, what: what || e.why || e.message, safe: safe(e.code), next: astray && /press (its|the) button/i.test(helps) ? PLUG : helps, then: often ? then : '',
    button: often ? out : button, more: often ? button : out, log: notes.join('\n') }) === 'go');
}
/** After whatever has ended a visit. The next one begins where the frame is then. */
async function recover(e) {
  // What only this page has is gone when it is left. That is asked once more, and before the frame is let go
  if (e instanceof Leave) { if (!unsaved() || await ask('unsaved', { what: task.copy && here?.state !== 'original' ? 'Perhaps there is no other copy of it.' : 'Nothing was changed on the frame. But to go on another day, this page has to read all of it again.' }, { alone: true }).catch(() => 'stop') === 'stop') return leave(e); here = null; return; }
  let { code } = e; if (code === 'cable' && slept) code = 'gone'; const { state: was, receipt } = here || {}; here = null; note(`${code || e.name}: ${e.message}${e.cause ? ` (${e.cause.message})` : ''}`); task.changed ||= !!e.changed;
  if (code === 'note' && receipt) e = new Stop(code = 'unclear', '');      // this page has just read the note, complete: so it is only the memory that has not answered
  const odd = ODD.includes(code);
  if (frame && (odd || frame.gone || !frame.waiting || ['gone', 'trial', 'back'].includes(code))) await letGo();      // what comes next needs a frame that has started, or one that is plugged in again
  if (code === 'gone') {
    task.again = task.risky ? { title: 'Please plug the frame in again, with its button held down', what: 'The frame may not start by itself just now: the small program that starts everything is not complete. So press its round button, keep it pressed, plug the cable in while you press, and count to three. Then this page can go on.', safe: safe() }
      : { title: 'The frame was unplugged', what: 'Or perhaps the computer went to sleep. Please plug the frame in again.', safe: safe() };
    // In the middle of the work (e.waiting: only what flasher.js throws has that), and nobody was asleep. Once or twice somebody may have pulled the cable. A loose one comes back by itself: then this page would begin its work anew each time, from the start,
    // without a word and without an end
    if (e.waiting === undefined || slept || nth('loose') % 3) return; if (await trouble(new Stop('loose', ''), 'Leave the frame as it is')) throw new Leave(); return;
  }
  if (code === 'vouch') { if (await vouch(task.copy.image, e.named, task.copy.files[0]?.name || '')) task.vouched = true; else task.copy = null; return; }
  if (code === 'copy') {
    code = e.first || (was === 'original' ? 'useless' : ''); if (code !== 'restore') task.copy = task.now = null; if (!code) { task.wrong = e.why; return; }
    e = Object.assign(new Stop(code, e.why, e.what), { changed: e.changed });
  }
  // What does not get better by trying needs another way out. In the end that one is recommended, unless the frame may not work before this is finished. And if only the memory does not read as it should, the frame may work
  // as well as ever: then leaving it is recommended, and not what would cost its photos
  const n = nth(odd ? 'odd' : code), half = task.changed && SAFE[task.job] === SAFE.restore; if (n > 2 && !half && ['unclear', 'other-half'].includes(code)) e = new Stop(code = 'unsure', '');
  const rests = ['silent', 'not-now', 'unsure', 'locked', 'small'].includes(code), [from, often] = rests ? [1, 9] : code === 'back' ? [1, e.info?.settings_places < 3 ? 1 : 2] : [2, 3], broken = odd || rests, out = n < from ? '' : broken ? 'It does not work: bring the original software back…' : 'Leave the frame as it is';
  const other = await trouble(e, out, n >= often && (broken || !half)); if (code === 'back') task.want = null; if (['mute', 'works'].includes(code)) task.again = astray ? LOST() : PRESS;
  if (other ? !broken : rests) throw new Leave(); if (other || code === 'old') Object.assign(task, { tried: true, job: 'rescue', sure: false, want: null, way: 'hold', again: null }); if (code === 'restore') Object.assign(task, { job: 'restore', sure: false }); if (code === 'note') task.torn = true;
}
/** The person wants to stop. The frame is told to start, and what is said in the end depends on what has been done to it. */
async function leave({ quietly }) {
  const back = here?.state === 'original' && ['restore', 'rescue'].includes(task.job); if (frame) await letGo(); const lost = !!astray, goes = lost ? `This page cannot reach your frame any more. ${WAITS} If that is so, plug it in again, click “Begin again, or connect another frame”, and connect it as before. ${LETS}` : 'This page lets your frame go now.';
  // Nothing is said here about how the frame works: perhaps it is one that does not. And nobody is sent to a button that may do nothing
  let about = task.changed && (task.want ? LEFT[task.want === 'original' ? 'goneBack' : 'unheard'] : LEFT[back ? 'goneBack' : task.job]); if (lost && about) [about] = about.split(/ Now the frame only| Leave it plugged in/); step(-1, ''); if (unsaved()) task.copy = task.now = null;      // that was asked before (recover)
  if (task.risky) about = LEFT.broken(task.filed || !!task.copy);      // whatever else was begun: a frame that may not start comes first, and "whenever you like" would be wrong
  if (!quietly) await ask('bye', { title: about ? 'Not finished yet' : task.changed || task.before ? 'That is all' : 'Nothing was changed', goes, about: about || (task.changed ? '' : task.before || 'It is as it was before.'), end: lost || task.risky ? '' : 'You can unplug the frame and close this page.' });
  task = null;
}
const LEFT = {
  install: 'Shoebox is not on the frame yet. The frame goes on with its original software. Whenever you like, open this page again: it goes on where it stopped.',
  update: 'The new version is not on the frame yet. The frame goes on with the Shoebox that it had. Whenever you like, open this page again: it goes on where it stopped.',
  restore: 'The original software is not complete yet, and the frame may not work until it is. Open this page again soon, with your copy at hand: it goes on where it stopped.',
  goneBack: 'All of the original software is written. Now the frame only has to start: unplug it, and press its button once.',
  unheard: 'Everything is written, but the frame has not told this page yet that all is well. Leave it plugged in for a minute, and press its button once. Then open the photo page, or this page again, to see how it is.' };
LEFT.rescue = LEFT.restore;
/** The small program that starts the frame is not complete: said instead of everything above, and never "whenever you like". The saved file is named only where one is known (filed: the complete note on the
 *  frame, or the copy in this page's hand), never from boot uncertainty alone. */
LEFT.broken = filed => `The frame may not start by itself: the small program that starts everything is not complete. The original software is saved in its half of the memory${filed ? ', and your copy of it is in your files' : ''} — but do not put the frame away or leave it overnight. Open this page again soon, connect the frame — if it stays dark, hold its round button down while you plug it in — and ${filed ? 'finish with this frame\'s saved copy: install Shoebox, or bring everything back' : 'go on with one of the steps that this page offers'}.`;
/** Without the copy nothing goes on later: the next visit finds an installation that was begun, and asks for it. */
LEFT.repair = 'Shoebox is not on the frame now. What starts there is its original software. If that works, you can use the frame like that. To put Shoebox on it again, this page needs your copy of the original software. If the frame does nothing at all, open this page again, and click “Repair it”.';

async function main() {
  for (;;) {
    task = { times: {}, way: 'welcome' }; step(-1, '');
    for (let e; task;) try { if (e) { const last = e; e = null; await recover(last); } else await visit(); } catch (x) { e = x; }
  }
}

$('#about').textContent = `Installer for Shoebox ${manifest.version} (${manifest.app.build}).`; $('#licences').textContent = text('licence-text');
for (const b of $$('[data-save]')) b.onclick = () => { const a = Object.assign(document.createElement('a'), { href: URL.createObjectURL(new Blob([text(b.dataset.save)], { type: 'text/plain' })), download: b.dataset.name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); };
if (serial) main(); else { const disk = location.protocol === 'file:'; $('#from-disk').hidden = !disk; $('#from-web').hidden = disk; show('browser'); }
document.body.dataset.ready = '1';
