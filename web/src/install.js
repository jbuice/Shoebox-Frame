// SPDX-License-Identifier: MIT
// The installer page: one screen after the other, each with one thing to do. What is safe is not decided here: approach.js knows when a frame may be taken into its
// loader, installer.js which job is possible on it and in which order it is written. This file asks the person, shows what happens, and leads back from whatever goes
// wrong. It relies on nothing that it remembers about a frame: with every visit, and after every failure, the frame itself is asked where it stands.
import { USB_FILTER } from './link.js';
import { NoAnswer, Stop } from './protocol.js';
import { became, clock, comesBack, enter } from './approach.js';
import { Installer, copyName, verifyCopy } from './installer.js';
import { FLASH_LIMIT, sha256 } from './stock.js';

const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)], text = id => $('#' + id).textContent, sleep = ms => new Promise(r => setTimeout(r, ms)), plural = (n, w) => `${n} ${w}${n === 1 ? '' : 's'}`;
const manifest = JSON.parse(text('fw-manifest')), pkg = { manifest, files: { [manifest.app.file]: Uint8Array.from(atob(text('fw-app').trim()), c => c.charCodeAt(0)) } };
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
 *  job: a method of installer.js. want: what has to run now that all of it is written ('original', or { slot, build }), until the frame has said so. copy: { image, sum, files, done }, read from this
 *  frame or chosen by the person. sure, read, loader, vouched, still: what the person has said yes to. nothing: the person has come because the frame does nothing; tried: and has seen so after this page
 *  has started it. gift: a frame for somebody else. torn: the note on the frame could not be read when a job needed it. changed: something was written to the frame. wrong: why the last file was not the
 *  right one. times: how often has which trouble been there? told: false = the frame could not be told to start; leash: after so many seconds it does so by itself, 0: never, as far as this page knows */
let task = null;
/** The computer has slept since the frame was taken in hand: the timers of this page stood still. A frame that hears nothing from here for 12 minutes starts by itself, so what fails then is no fault of the cable. */
let slept = false, beat = Date.now(); setInterval(() => { const now = Date.now(); slept ||= now - beat > 90000; beat = now; }, 1000);
/** How the names of the files with the copy begin. sum: which copy; the frame may not say it. */
const begins = sum => (sum ? copyName({ mac: task.mac, sha256: sum }).replace('.bin', '') : 'picpak-original-' + task.mac.replace(/:/g, ''));

// ---------- screens ----------
let waiting = null;       // the screen that waits for a click: { yes, no, port, alone }
const GONE = () => new Stop('gone', 'The frame was unplugged.'), JOBS = ['install', 'update', 'restore', 'rescue', 'repair', 'clearReceipt', 'start'];
/** Is this job possible on the frame? The rescue takes the place of going back. */
const can = job => !here || (here.actions.includes(job) && !(job === 'restore' && here.actions.includes('rescue')));
/** Put one screen on the page. fill: the texts for its gaps; what gets no text is not there, and neither is a button for a job that is not possible. */
function show(id, fill = {}) {
  waiting = null; note('screen: ' + [id, fill.title].filter(Boolean).join(', ')); const s = $('#' + id);
  for (const e of s.querySelectorAll('[data-fill]')) { e.textContent = fill[e.dataset.fill] ?? ''; e.hidden = !e.textContent; }
  for (const b of s.querySelectorAll('[data-say]')) if (JOBS.includes(b.dataset.say)) b.hidden = !can(b.dataset.say);
  for (const x of $$('.screen')) x.hidden = x !== s; $('#leash').hidden = !frame || frame.gone || working;
  const h = s.querySelector('h2'); h.tabIndex = -1; h.focus(); scrollTo(0, 0); document.title = h.textContent;
}
/** The same, and wait for a click. -> what the button stands for, or the file that was chosen. port: a frame that is plugged in or wakes up is an answer, too ('new': not one that is there already).
 *  When the frame that waits is unplugged, that ends the waiting; alone: not if the screen does not need it. */
const ask = (id, fill, { port = false, alone = false } = {}) => new Promise((yes, no) => { if (frame?.gone && !alone) return no(GONE()); show(id, fill); waiting = { yes, no, port, alone }; });
const settle = (how, x) => { const w = waiting; waiting = null; w?.[how](x); };
/** The person wants to stop. quietly: and to begin again at the first screen */
class Leave extends Error { constructor(quietly = false) { super('leave'); this.quietly = quietly; } }
document.addEventListener('click', e => {
  const say = e.target.closest?.('[data-say]')?.dataset.say; if (!say || !waiting) return;
  if (say === 'choose') { const f = $('#file'); f.value = ''; f.click(); } else if (say === 'over') settle('no', new Leave(true)); else settle('yes', say);      // a dialog that is closed without a file changes nothing: the screen still waits
});
// The window for choosing stays open while the page goes on, for example because the frame came out for the stick with the copy. A file only answers a screen that asks for one.
$('#file').onchange = () => { const [f] = $('#file').files; if (f && $('.screen:not([hidden]) [data-say=choose]')) settle('yes', f); };
$('#stop').onclick = () => settle('no', new Leave());
serial?.addEventListener('connect', e => { if (waiting?.port && ours(e.target)) settle('yes', e.target); });
setInterval(async () => { const w = waiting; if (w?.port !== true) return; const [p] = await ports(); if (p && waiting === w) settle('yes', p); }, 1000);      // it may have come just before the screen did
serial?.addEventListener('disconnect', e => { if (frame?.port !== e.target) return; frame.gone = true; $('#leash').hidden = true; if (!waiting?.alone) settle('no', GONE()); });

const STEPS = { repair: ['Connect', 'Install', 'Done'], install: ['Connect', 'Copy', 'Install', 'Done'], update: ['Connect', 'Update', 'Done'], restore: ['Connect', 'Your copy', 'Go back', 'Done'] };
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
  const progress = (p, what) => {
    bar.value = p; document.title = `${Math.floor(100 * p)} % · ${title}`; const s = (Date.now() - t0) / 1000; if (s >= 4 && p >= 0.03) more = remaining(s, p, 60 * minutes, more);
    const left = !more ? `This takes about ${plural(minutes, 'minute')}.` : more > 100 ? `About ${Math.round(more / 60)} minutes left.` : more > 40 ? 'About one minute left.' : 'Less than a minute left.';
    const t = p >= 1 ? 'Checking everything once more…' : (what === 'check' ? 'Checking everything once more. ' : '') + left; if (t !== last) $('#left').textContent = last = t;
  };
  $('#left').textContent = ''; if (minutes) progress(0); else bar.removeAttribute('value');
  try { return await job(progress); } finally { working = false; document.removeEventListener('visibilitychange', awake); lock?.release().catch(() => {}); }
}
/** The same with the frame. */
async function onFrame(title, about, minutes, job) { try { return await work(title, about, minutes, job); } finally { task.changed ||= !!frame?.changed; } }
/** Closed now, this page would leave something half done, a frame that waits, also one that only this page can let go on, or a copy that is not in any file. */
addEventListener('beforeunload', e => { if (working || (frame && !frame.gone) || (task?.told === false && task.leash === 0) || (task?.copy && !task.copy.files.length)) e.preventDefault(); });

// ---------- the way to the frame ----------
/** The frame that is plugged in, if this page may use it already. */
async function only() { for (;;) { const p = await ports(); if (p.length < 2) return p[0] || null; await ask('two'); } }
/** What becomes of a frame that this page cannot tell to start. */
const alone = () => (task.leash === 0 ? 'Its button does nothing now, and that does not end by itself. Open this page again, and plug the frame in: then this page finds it, and lets it go on.' : 'The frame stops waiting by itself, in a quarter of an hour at the latest. Before that its button does nothing.');
/** Say how to connect the frame. -> its port, from the browser's own list or because the page knows it and it has just appeared; null: none was chosen */
async function reach(way) {
  const port = await ask(way, way === 'again' ? { ...task.again, stop: task.told === false && task.leash !== 0 ? 'Do you want to stop here? Then just close this page. ' + alone() : '' } : {}, { port: true }); if (port !== 'find') return port; show('pick');
  try { return await serial.requestPort({ filters: USB_FILTER }); } catch (e) { if (e.name !== 'NotFoundError') throw e; return null; }
}
/** Take the frame at this port in hand: it waits in its loader already, or Shoebox answers and lets itself be held, or a person has said that the picture on it stands still (still: a clock that runs since then).
 *  Throws a Stop; the code 'silent' stands for every frame that has not said a word, also one that has gone again: the original software switches its socket off after some seconds. e.again: what the person has said is used up.
 *  e.waiting: it may be waiting in its loader now; e.leash: does it stop that by itself? */
async function take(port, still) {
  show('looking'); $('#drawing').textContent = ''; let said = null;
  try {
    return await enter(port, () => new Installer(port, pkg, note), { expect: task.mac || undefined, still, met: i => {
      said = i; if (task.told === false) Object.assign(task, { told: true, again: null }); if (task.mac && i.mac !== task.mac) throw new Stop('wrong-frame', 'This is not the frame that was chosen.'); if (i.safe_mode && !task.tried) throw new Stop('safe-mode', 'The frame says that it has crashed several times.');
    }, busy: () => { $('#drawing').textContent = 'The frame is drawing a picture or tidying up. This page waits until it has finished.'; } });
  } catch (e) {
    const { waiting, leash } = e, again = !said && !!e.again, mute = (said ? ['refused'] : ['gone', 'refused', ...(task.tried ? ['old'] : [])]).includes(e.code);
    // If it has said something, but its loader did not, three times: that is no frame that says nothing
    throw Object.assign(mute ? new NoAnswer() : said && e.again && e.code === 'silent' ? new Stop('cable', e.message) : e, { again, waiting, leash });
  }
}
/** Until a frame is in the hand of this page. One that says nothing has the original software, or does not work. It must not be interrupted while its picture changes, and only the
 *  person can see that. Then first the way in which no program runs on it at all, with the button held down while it is plugged in; after that right after a press of its button.
 *  What the person has said is good for one minute, and for one restart. The minute begins with their click. After "now press the button once" it begins when the frame appears: it slept until then. If the minute was over before anything
 *  was done, or the restart has led nowhere, the person is asked again, twice at most. If the frame may be waiting in its loader now, that is kept in the task until this page has it in its hand, or has heard of it. */
async function connect() {
  let way = task.again ? 'again' : task.way, held = way === 'held' || way === 'hold', still = task.still ? clock() : null, more = 2; task.still = false;
  for (;;) {
    const port = await only() || await reach(way); if (!port) { way = 'none'; still = null; continue; }
    try { return await take(port, still === 'now' ? clock() : still); } catch (e) {
      note(`${e.code}: ${e.message}`); if (e.waiting) Object.assign(task, { told: false, leash: e.leash, again: LOST(e.leash) }); if (e.again && !more--) throw new Stop('mute', '');
      if (e.waiting && ['silent', 'gone'].includes(e.code)) { way = 'again'; still = null; continue; } if (e.code !== 'silent' && !(e.again && still)) throw e;
    }
    still = await ask('still') === 'go' ? clock() : null; if (await only()) continue;
    way = held ? 'once' : 'hold'; still = held ? 'now' : null; held = !held;
  }
}
/** It has gone just after it went into its loader. leash: does its watchdog run already? If not, waiting does not help: only this page can let it start. */
const LOST = leash => ({ title: 'Please plug the frame in again', what: 'It has gone just when it had begun to wait for this page. ' + (leash ? 'It stops waiting by itself, in a quarter of an hour at the latest. Until then its button does nothing.'
  : 'Its button does nothing now, and that does not end by itself: only this page can let it go on. So please do not stop here. Should this page get closed before, open it again and plug the frame in: then it finds it.'), safe: safe() });
/** Let the frame start again. -> was it told to? If not, the watchdog of the chip does it, but only after 12 minutes. */
async function letGo() { const f = frame; frame = here = null; task.told = await f.finish(); task.leash = f.leash; return task.told; }
/** Let it start, and listen to what it says: after everything that was written, only that counts. -> its last INFO if all is well, else undefined: the next visit finds out more */
async function listen(title, about) {
  if (!await letGo()) throw GONE();
  const { mac, want } = task, { how, link, info } = await work(title, about, 0, () => comesBack(ports, { mac, want })); await link?.close(); note(`after the start: ${how}`);
  if (how === 'ok') return info; if (how !== 'silent') throw new Stop(how, '');
  // Nobody has heard it, and only the person can see whether it works. The first answer is no reason yet to take anything off the frame: its light flashes very briefly, and without photos a press changes nothing on its screen
  const no = await ask('starts', {}, { port: 'new' }) === 'no', { times } = task;
  if (no && (times.mute || task.nothing)) Object.assign(task, { tried: true, still: true, way: 'hold', again: null });
  else if (no || times.works) throw new Stop('mute', '');
  else { times.works = 1; task.again = { title: 'Press the button on the frame once', what: 'The frame works, but it has not said anything to this page yet. Perhaps it is only asleep again.' }; }
}

// ---------- the copy of the original software ----------
/** Is this file, as it is on the disk now, all of the copy? null: it is not there, for example because the stick is out. One that is there and cannot be read is no copy; that is also what the browser says of a chosen file that was changed later. */
async function same(f, { image, sum }) {
  let there = false;
  try { const file = f.getFile ? await f.getFile() : f; there = true; const b = new Uint8Array(await file.arrayBuffer()); return b.length === image.length && await sha256(b) === sum; }
  catch (e) { note(e.message); return there && e.name !== 'NotFoundError' ? false : null; }
}
/** Read everything that is on the frame, and see it saved. */
async function makeCopy() {
  if (!task.copy) {
    if (!task.read) { await ask('why'); task.read = true; }
    const image = await onFrame('Reading the frame…', 'Everything that is on it goes into the copy. In the end this page compares all of it with the frame once more.', 4, async p => { const b = await frame.backup(p); await frame.belongs(b); return b; });
    task.copy = { image, sum: await sha256(image), files: [], done: false, read: 'Everything on the frame has been read.', fails: 0 };
  }
  await keep();
}
/** The copy has to be in two places; for one of them the person's word is enough. Each job calls this right before it writes, for from then on a file may be the only way back. Then every file that counts is opened again. At least one has to be
 *  read, and to be all of the copy, or nothing is written. One that can be read and is something else ends everything, too, until it is saved anew. One that is not there now does not: whoever has a single socket had to take the stick out for the
 *  frame, and the frame out for the stick. -> which ones were read just now, for the person; '' if there is no copy that matters */
async function keep() {
  const c = task.copy, first = c && begins(c.sum) + '.bin', picker = !!window.showSaveFilePicker; let bad = '';
  while (c) {
    while (!c.done) {
      // The second copy has another name, so that it does not go over the first one in the same folder. If choosing a place has not worked twice, or if the browser cannot do it: by the downloads, and the second one by hand
      const name = c.files.some(f => f.name === first) ? first.replace('.bin', '-second.bin') : first, self = !picker || c.fails > 1, fill = { note: bad, read: c.read, file: c.files[0]?.name, where: c.where || 'the folder where the first copy is', place: picker ? 'Choose another place…' : '' };
      const say = await ask((c.files.length ? 'second' : 'save') + (self ? '-self' : ''), fill, { alone: true }); if (say === 'place') c.fails = 0;
      bad = say === 'save' ? await (self ? download(c, name, fill) : saveAs(c, name)) : ''; c.done = say === 'done' || c.files.length > 1;
    }
    const is = await work('Opening your copy once more…', 'This page changes nothing on a frame before it has seen that its copy is there, and complete.', 0, async () => { const all = []; for (const f of c.files) all.push(await same(f, c)); return all; });
    const names = l => l.map(f => `“${f.name}”`).join(' and '), good = c.files.filter((f, i) => is[i]); if (good.length && !is.includes(false)) return ` Read just now, and complete: ${names(good)}.`;
    const lost = c.files.filter(f => !good.includes(f)); c.files = good; c.done = false;
    bad = names(lost) + (lost.length > 1 ? ': These files are not there any more, or not complete.' : ': This file is not there any more, or not complete.') + ' Perhaps something was moved, or something else was saved under the same name. So please save the copy once more: this page still has all of it.';
  }
  return '';
}
/** Was the copy of another frame in this file before, or an earlier one of this frame? Its name says so. The system has asked whether it may be replaced, and now it is empty, or has ours in it. Nobody can undo that, but the person has to know.
 *  Nothing counts under that name: later it would be taken for what it was. */
async function replaced(name, c) {
  const [was] = name.match(/^picpak-original-[0-9A-F]{12}/i) || []; if (!was || name.startsWith(begins(c.sum))) return false; const mine = was.toUpperCase() === begins().toUpperCase();
  await ask('replaced', { title: mine ? 'That was an earlier copy of this frame' : 'That was the copy of another frame', file: name, what: mine ? 'For the way back only the copy counts that you are saving now, so nothing is missing. You can delete that file.'
    : 'That other frame needs it for its own way back. So look for its second copy, for example on your USB stick, and put it in this place again. If that frame still has its original software, this page can also make a new copy of it later.' }, { alone: true }); return true;
}
/** Save the copy where the person wants it. It counts only after it was opened again from there, and compared. By the time this page hears of the place, the browser has emptied a file that was there: also one that counts.
 *  -> '' or what the person has to know */
async function saveAs(c, name) {
  let to, mine, ok = false;
  try { to = await showSaveFilePicker({ suggestedName: name, types: [{ description: 'Copy of a PICPAK frame', accept: { 'application/octet-stream': ['.bin'] } }] }); }
  catch (e) { note(e.message); if (e.name === 'AbortError') return 'Nothing was saved. Please click the button again, and choose a place for the file.'; }
  if (to) {
    for (const f of c.files) if (await f.isSameEntry?.(to)) mine = f; c.files = c.files.filter(f => f !== mine);
    if (!mine && await replaced(to.name, c)) return '';
    try { ok = await work('Saving the copy…', 'Then this page opens it again, and compares all of it.', 0, async () => { const w = await to.createWritable(); await w.write(c.image); await w.close(); return same(to, c); }); } catch (e) { note(e.message); }
    if (!ok) await to.remove?.().catch(() => {});      // an empty file with this name would only be taken for the copy later
  }
  if (ok) { c.files.push(to); c.fails = 0; return mine ? 'That is the file that you had already. This page has saved the copy in it once more, and it is complete. But the second one has to go to another place.' : ''; }
  return (mine ? 'That was the file that you had already, and now it is not complete any more. ' : '') + 'The copy could not be saved there. Perhaps there is not enough room, or the USB stick came out or is protected against writing. '
    + (++c.fails > 1 ? 'That was not the first time, so here is another way.' : 'Please choose another place.');
}
/** The other way: the file goes to the downloads, and the person shows it to this page. It is never the second copy: that would be on the same computer. */
async function download(c, name, fill) {
  const get = () => { const a = Object.assign(document.createElement('a'), { href: URL.createObjectURL(new Blob([c.image])), download: name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); }; get();
  for (let bad = ''; ;) {
    const file = await ask('check', { ...fill, file: name, note: bad }, { alone: true }); if (file === 'save') { get(); continue; } if (file === 'place') { c.fails = 0; return ''; }
    if (await same(file, c)) { if (!await replaced(file.name, c)) { c.files.push(file); c.where = 'your folder Downloads'; } return ''; } bad = 'That file is not the copy, or not all of it is there. Perhaps there is another one with the same name. Please go to your folder Downloads, and choose the one there, or save it again.';
  }
}

/** job: [why the copy is needed, what it means if it cannot be found, how the frame is then] */
const LAST = 'The original software on the frame is the last one that there is. Without your copy it would be gone for good, so this page does not go over it.', STAYS = 'Your frame goes on working as it is, with the Shoebox and the photos that it has.';
const WHY = {
  install: ['Shoebox may only come on the frame if you can go back. So this page checks first that your copy is good.', 'Without your copy there would be no way back, so this page does not go on with Shoebox.', 'Your frame goes on working with its original software.'],
  update: ['Your frame still has the original software as a reserve, and this step goes over it. So this page checks first that your copy is good.', LAST, STAYS],
  gift: ['The original software is still on the frame as a reserve, and this step goes over it. After that it is only in your copy. So this page checks first that your copy is good.', LAST, STAYS],
  restore: ['The original software comes from the copy that you saved before Shoebox came on the frame.', '', 'Your frame goes on working as it is.'],
};
/** Going back without the copy: is the original software really nowhere else? Where Shoebox can be installed, it is what starts. */
const nowhere = () => (here.other === 'original' || here.state === 'damaged-note' || here.actions.includes('install') ? 'The original software itself is still on your frame. But this page puts everything back as it was before Shoebox, and that is only in your copy.'
  : 'The original software is only in your copy. Nobody else has it, not even we.');
WHY.rescue = WHY.restore;
/** The copy is from this very frame, but the note on it names a later one; or nothing on the frame says any more which copy belongs to it. Then the person has to, and not every copy says from which frame it is.
 *  Nothing on the frame can say whether an older one is as it was when it was saved. Its name can: the sum is in it. */
const vouch = async (image, named, name) => {
  const { mac, sha256 } = await verifyCopy(image), [, sum] = name.match(/^picpak-original-[0-9A-F]{12}-([0-9a-f]{16})/i) || [];
  return await (named ? ask('older-copy', { file: named, doubt: sum && !sha256.startsWith(sum.toLowerCase()) ? 'Careful: something in this file is not as its name says. Perhaps a part of it is damaged. If you have the same file in a second place, choose that one.' : '' }) : ask('vouch', { whose: mac ? 'The file is a complete copy of the original software of this very frame. Usually a note on the frame says that it is the right one, but this note is damaged.'
  : 'The file is a complete copy of the original software of a frame, but it does not say of which one. Usually a note on the frame says that it is the right copy, but this note is damaged. So only you can know whether it is from this frame. If you have made copies of several frames and are not sure, do not use it: with the copy of another frame this one may never work properly again.' })) === 'go';
};
/** The person's own copy, from where it was saved, and checked: all of it is there, it is from this frame, and it is the one that the frame itself names. For going back an older one will do if that one is gone.
 *  -> false: it cannot be found, and the person has chosen what is possible without it. That is only offered for a frame that does nothing any more: on one that works, Shoebox needs a way back */
async function findCopy() {
  const [why, hopeless, safe] = WHY[task.gift ? 'gift' : task.job], file = begins(here.receipt?.sha256), broken = task.job === 'rescue' || ['going-back', 'unknown'].includes(here.state);
  while (!task.copy) {
    let f = await ask('need-copy', { title: task.wrong ? 'This is not the right file' : 'Show this page your copy of the original software', why: task.wrong || why, file });
    if (f === 'lost') f = await ask(task.job === 'rescue' && can('repair') ? 'without' : 'no-copy', { why: hopeless || nowhere(), safe: broken ? '' : safe, start: begins() }); if (f === 'done') { if (task.job === 'install') task.job = 'repair'; throw new Leave(); } if (f === 'repair') return false;      // without a copy it does not go on where it stopped
    task.wrong = ''; if (f.size !== FLASH_LIMIT) { task.wrong = `“${f.name}” is not a copy of a frame, or a part of it is missing: it has the wrong size.`; continue; }
    let image; try { image = new Uint8Array(await f.arrayBuffer()); } catch (e) { note(e.message); task.wrong = `This page cannot open “${f.name}”. If it is in your cloud folder, open that folder first and let the file be downloaded. Then choose it again.`; continue; }
    // What the person has said yes to was another file, perhaps
    task.vouched = false; const check = p => (task.job === 'install' ? frame.matches(image, p) : frame.belongs(image, { vouched: task.vouched, back: ['restore', 'rescue'].includes(task.job) }));
    let facts = await onFrame('Checking your copy…', 'Is all of it there, and is it from this frame?', 0, check).catch(e => { if (e.code !== 'vouch') throw e; return e; });
    if (facts instanceof Stop) { if (!await vouch(image, facts.named, f.name)) { task.wrong = 'Then please choose the other file.'; continue; } task.vouched = true; facts = await onFrame('Checking your copy…', 'Is all of it there, and is it from this frame?', 0, check); }
    task.copy = { image, sum: facts.sha256, files: [f], done: true, fails: 0 };
  }
  return true;
}

// ---------- the jobs ----------
const sure = async (id, fill) => { while (!task.sure) task.sure = await ask(id, fill) === 'go'; };
/** Nobody knows how this frame behaves if a new version does not start. */
const knownStart = async () => { if (!here.loader.known && !task.loader) { if (await ask('unknown-start') !== 'go') throw new Leave(); task.loader = true; } };
const FIRST = 'The frame checks itself, and then it reports to this page. That takes up to a minute.';
const DO = {
  async install() {
    step(1); if (here.state === 'original') await makeCopy(); else await findCopy();
    step(2); await knownStart(); await sure('sure', { reserve: here.loader.known ? 'If Shoebox does not start properly, the frame goes back to it by itself.' : 'If Shoebox does not start properly, perhaps the frame does not go back to it by itself. Then this page brings it back, with your copy.' }); const read = await keep(); if (frame.gone) throw GONE();
    task.want = await onFrame('Installing Shoebox…', 'First this page compares the frame with your copy, then it writes Shoebox.' + read, 3, p => frame.install(task.copy.image, p, { loader: task.loader }));
    const info = await listen('Shoebox starts for the first time…', FIRST); if (info) await finished(info);
  },
  async update() {
    step(1); if (here.other !== 'shoebox') await findCopy(); await knownStart(); const read = await keep(); if (frame.gone) throw GONE();
    task.want = await onFrame(task.gift ? 'Installing Shoebox in the other half of the memory…' : 'Updating Shoebox…', 'Your photos and settings stay on the frame.' + read, 1, p => frame.update(p, task.copy?.image, { loader: task.loader }));
    const info = await listen('The new Shoebox starts…', FIRST); if (info) await finished(info);
  },
  async restore() {
    step(1); if (!await findCopy()) return DO.repair(); step(2); await sure('sure-back'); const read = await keep(), dead = task.job === 'rescue'; if (frame.gone) throw GONE();
    await onFrame('Bringing the original software back…', 'Everything is written and compared, so this takes its time.' + read, 4, p => (dead ? frame.rescue(task.copy.image, p, { vouched: task.vouched, dead }) : frame.restore(task.copy.image, p, { vouched: task.vouched })));
    task.want = 'original'; if (!await letGo()) throw GONE(); await finished(null);
  },
  rescue: () => DO.restore(),
  /** Shoebox once more into its own half. The original software in the other one is not touched, so this needs no copy. */
  async repair() {
    task.job = 'repair'; step(1); await knownStart(); const again = e => { throw e.code === 'not-now' ? new Stop('unclear', '') : e; };      // it has answered after all
    task.want = await onFrame('Installing Shoebox…', 'This page writes Shoebox once more. The original software is not touched.', 1, p => frame.repair(p, { dead: true, loader: task.loader }).catch(again));
    const info = await listen('Shoebox starts for the first time…', FIRST); if (info) await finished(info);
  },
  async clearReceipt() { await onFrame('Removing the note…', 'That takes a few seconds.', 0, () => frame.clearReceipt()); task.job = ''; here = null; },
  /** Shoebox is there and would start, but it has not said that it works. So it is started, and asked. A frame that has not said anything is not listened to for a minute: perhaps it cannot talk. */
  async start() {
    if (task.job === 'start') task.job = ''; if (here.state === 'unclear' && !here.running) { await letGo(); task.again = PRESS; return; }
    const info = await listen('Starting the frame…', 'Then this page asks it how it is.'); if (info && task.want) await finished(info);
  },
};
/** The frame is as it was meant to be. info: what it says about itself; null: the original software, which says nothing */
async function finished(info) {
  const { job, mac, copy, gift } = task, file = copy && begins(copy.sum); step(9); if (!info) { await ask('restored'); await ask('bye', { title: 'That is all', about: 'Thank you for trying Shoebox.' }); }
  const fine = info.store !== 'error' && info.settings_ok !== false, photos = !info.photos ? 'everything is in order' : info.photos === 1 ? 'its photo is there' : `its ${info.photos} photos are there`;
  const good = `The frame has said so itself: Shoebox ${info.fw} is running${fine ? `, and ${photos}` : ''}.`, bad = fine ? '' : 'But it cannot read its photos or its settings just now. The photo page says what helps.';
  if (job === 'install') { await ask('installed', { good, bad, greets: fine ? 'Its screen flickers for about 20 seconds now, and then it shows a greeting. That is normal.' : '' }); if (await ask('gift') === 'update') { task = { mac, job: 'update', gift: true, times: {}, again: { title: 'Press the button on the frame once', what: 'It has gone to sleep in the meantime.' } }; return; } }
  await ask('ready', { title: gift ? 'The frame is ready for its new owner' : job === 'update' ? 'The update is done' : 'Your frame is ready', good: good + (gift ? ' Later updates need only the photo page.' : ''), bad, copy: gift ? 'Your copy belongs to this frame,' : job === 'repair' ? 'Go on looking for your copy' : 'Keep your copy',
    keep: gift ? `and now the original software is nowhere else. So give it to the new owner, or keep it for them. Its name begins with ${file}. But it is private: the pictures that were on the frame before Shoebox are in it, and the password of your Wi-Fi if the frame knew it.`
      : job === 'repair' ? `of the original software. Only with it can everything become again as it was. Its name begins with ${begins()}` : `of the original software in two safe places.${file ? ` Its name begins with ${file}` : ''}` });
}

/** Is version a newer than b? */
const newer = (a, b) => { const [x, y] = [a, b].map(v => v.split('.').map(Number)), i = [0, 1, 2].find(i => x[i] !== y[i]); return i !== undefined && x[i] > y[i]; };
/** The first moments of an installation and the last ones of going back leave the same on a frame. So both are offered, and what the person has come for is recommended. */
const BOTH = { install: 'Put Shoebox on the frame', restore: 'Bring everything back as it was before Shoebox…', rescue: 'It does nothing any more: bring the original software back…' };
/** What is on this frame, and what does the person want to do about it? -> a job */
async function choose() {
  const wants = task.nothing ? 'rescue' : task.way === 'press-once' ? 'restore' : 'install', [first, second] = Object.keys(BOTH).filter(can).sort((a, b) => (b === wants) - (a === wants));
  const { state, receipt, running, refused, other, fixable } = here, has = running?.version, brings = manifest.version;
  const id = state === 'gave-up' && task.times.back > 1 ? 'twice' : state === 'shoebox' ? (refused ? 'unwell' : newer(has, brings) ? 'newer' : here.newest || has === brings ? 'newest' : 'older') : { 'damaged-note': fixable ? 'torn' : 'no-note', silent: 'no-start' }[state] || state;
  let say = await ask(id, { has, brings, safe: safe(state), tried: can('restore') || can('rescue') ? '' : 'It does nothing any more: bring the original software back…', first: BOTH[first], second: BOTH[second], why: refused?.why, what: refused?.what, file: begins(receipt?.sha256), gift: other === 'shoebox' ? '' : 'Is this frame for someone else? If you install Shoebox again, later updates need only the photo page. The original software is then only in your copy.' });
  if (say === 'done') throw new Leave(); if (say === 'tried') { Object.assign(task, { tried: true, sure: false }); here = null; return 'rescue'; } say = { first, second }[say] || say;
  Object.assign(task, { gift: id === 'newest' && say === 'update' && other !== 'shoebox', sure: say === 'install' ? !['original', 'begun'].includes(state) : state === 'dead' }); return say;
}
/** This trouble is there once more. -> how often since the first screen */
const PRESS = { title: 'Press the button on the frame once', what: 'Then this page looks at it again.' }, nth = code => (task.times[code] = (task.times[code] || 0) + 1);
/** Connect the frame, ask it where it stands, and do what the person wants of what is possible. Whatever goes wrong ends this with an error, and the next visit goes on from there. */
async function visit() {
  if (!frame) { step(0, task.job || (task.way === 'held' && !task.nothing ? 'install' : '')); frame = await connect(); slept = false; Object.assign(task, { mac: frame.mac, again: null, told: true }); }
  if (!here) { if ($('#looking').hidden) show('looking'); here = await frame.situation({ tried: task.tried || task.nothing }); note(`found: ${here.state}, other half: ${here.other}, possible: ${here.actions.join(' ')}`); }
  const { state, running } = here, { want } = task; if (state === 'shoebox') task.tried = task.nothing = false;
  // In the middle of going back the frame is no longer what it has said before, and in the end all of the original is there. So this goes on: it writes only what is still missing, compares, and then the person hears that it is done
  if (task.changed && task.copy && ['restore', 'rescue'].includes(task.job) && ['original', 'unclear'].includes(state)) { if (state === 'original') task.job = 'restore'; return DO.restore(); }
  // Is the note really damaged? Only then the way leads back over the original software. If it can be read now, the job goes on that the person has come for
  if (task.torn && state !== 'unclear') { task.torn = false; if (!here.receipt) Object.assign(task, { job: 'restore', sure: false }); }
  // What was read does not fit together. Going back would cost the photos of a frame that perhaps works, so the page looks again first, over another cable. Only after that there is a choice
  if (state === 'unclear' && nth('unclear') < 2) throw new Stop('unclear', '');
  if (want) {      // it was written before, and only the word of the frame was missing
    const how = want === 'original' ? state === 'original' && 'ok' : running && became(running.info, want); if (how === 'ok') { const info = running?.info || null; if (!await letGo()) throw GONE(); return finished(info); }
    if (how) throw new Stop(how, ''); if (state !== 'silent') { Object.assign(task, { want: null, job: '', sure: false }); nth('back'); }
  }
  if (state === 'silent' && !task.tried) { if (frame.running) throw new Stop('unclear', 'What the frame says about its program and what is in its memory do not agree.'); return DO.start(); }
  if (!here.actions.includes(task.job)) task.job = await choose();
  if (here) await DO[task.job]();      // otherwise the person has said more, and it is looked at again
}

// ---------- when something goes wrong ----------
/** Is anything lost? This is only said where the order in which installer.js writes makes it true. */
const SAFE = { install: 'Nothing is lost: the original software is still on the frame.', update: 'Nothing is lost: the Shoebox that was on the frame is still there, and so are your photos.',
  restore: 'Nothing is lost for good: everything is in your copy. But the frame may not work until this is finished.' };
SAFE.rescue = SAFE.restore; SAFE.repair = SAFE.install; const ODD = ['safe', 'safe-mode', 'unclear', 'other-half', 'unsure'], safe = code => (!task.changed ? 'Nothing was changed on your frame just now.' : ODD.includes(code) || code === 'trial' ? '' : task.want && code !== 'back' ? 'Everything is written already. Now the frame only has to start.' : SAFE[task.job] || '');
const LOOK = 'Look again', DAMAGED = 'If you have done this, and the frame still says the same, something in its memory is damaged. Then bring the original software back with your copy. After that you can put Shoebox on the frame anew.',
  IF = 'If the frame works, leave it as it is. If it does nothing any more, even after a press of its button, this page can bring the original software back from your copy.';
/** code: [what has happened, why, what helps, the button, what helps if that did not]. Where nothing is said here, installer.js or approach.js has said it. */
const TROUBLE = {
  silent: ['This page cannot go on with this frame', 'Its software is neither the one from your copy, nor a Shoebox that says that it works. So this page cannot be sure of a way back, and changes nothing.', IF, 'Leave the frame as it is'],
  'not-now': ['The original software has updated itself', 'The frame has another version of it now than your copy. So nothing has to be brought back, and this page changes nothing.', IF, 'Leave the frame as it is'],
  'in-use': ['Another window or program is using the frame', 'Only one at a time can talk to it.', 'Close the photo page picpak.html, other windows with this page, and every other program that uses the frame. Then try again.'],
  cable: ['The connection to the frame is not good', 'Something got lost between the computer and the frame. Mostly that is the cable.', 'Try again. If it happens once more, unplug the frame, and plug it in again with another cable, or into another USB socket of this computer.'],
  mute: ['The frame does not answer', 'Perhaps it works all the same, and only the connection is missing.', 'Unplug it. Plug it in again with another USB cable, or into another USB socket of this computer, and press its button once. Is the photo page open? Then close it.', LOOK],
  busy: ['The frame is busy', '', 'Wait until its picture stands still, then try again. If that does not help, connect the frame on the photo page: it says what is wrong.'],
  old: ['This Shoebox is too old for an update', 'First the original software has to come back from your copy. After that you can put the new Shoebox on the frame.', 'The next screens show how.', 'Go on'],
  'not-a-frame': ['This is not a PICPAK frame', 'It is something else that has the same name in the list.', 'Unplug it, and plug in your frame.', 'Go on'],
  'wrong-frame': ['This is another frame', 'It is not the one that you began with, and every frame needs its own copy.', 'Unplug this one, and plug in the frame that you began with.', 'Go on'],
  backup: ['The frame has changed since the copy was made', 'The original software has written something in the meantime. So the copy is no longer complete.', 'This page reads the frame once more, and you save the new copy.', 'Read the frame once more'],
  restore: ['The original software on the frame has changed', 'It is not where your copy has it. So first everything has to go back to how it is in your copy.', 'After that you can put Shoebox on the frame.', 'Go on'],
  note: ['The note on the frame is damaged', 'It should say which copy belongs to this frame. Without it this page does not write over the original software.', 'Bring the original software back with your copy first. After that you can put Shoebox on the frame anew.', 'Go on'],
  useless: ['This page cannot make a good copy of this frame', 'What it has read is not complete, or does not fit together. So it would not be a safe way back.', 'Let the frame start, and leave it alone for some minutes: perhaps its original software is just updating itself. Then try again. If it stays like this, Shoebox cannot be installed on this frame.'],
  trial: ['The new Shoebox is still checking itself', 'It does that after its first start.', 'Leave the frame plugged in, wait a minute, then look again.', LOOK],
  back: ['The frame went back to the Shoebox that it had', 'The new version did not report in time that all is well. So the frame took the one that it had before, by itself.', 'Most often the frame was only unplugged too early. So try it once more, and leave it plugged in.', 'Try once more', 'This was not the first time, so the new version does not work on your frame as it is. Leave the frame with the Shoebox that it has. Perhaps a later version helps.'],
  'safe-mode': ['Shoebox has stopped several times', 'The frame says that its program has crashed again and again. Now it does only the most necessary things.', 'Unplug the frame, and wait half a minute. Press its button once, and wait until its picture stands still. Then plug it in again and press the button once more.', LOOK, DAMAGED],
  unclear: ['Something about this frame does not fit together', 'What it says and what this page reads from its memory is not the same. Mostly that is the connection, and not the frame.', 'Unplug it. Plug it in again with another USB cable, or into another USB socket of this computer, press its button once, and wait a minute.', LOOK, DAMAGED],
  unsure: ['This page is not sure how your frame is', 'It has looked at the frame several times, and what it reads from the memory still does not fit together. Mostly that is the connection, and not the frame.', IF, 'Leave the frame as it is'],
  store: ['The frame cannot read its photos just now', '', ''],      // what else there is to say, the library says
  settings: ['The frame cannot read its settings just now', '', ''],
  loader: ['The start program of this frame does not fit', '', ''],
  guard: ['The frame could not be made ready', '', ''],
  panel: ['The screen of the frame could not be made ready', '', ''],
  'no-repair': ['Without your copy nothing can be done for this frame', '', ''],
  internal: ['That did not work', '', ''],
  write: ['Something was not written correctly', 'This page reads everything again that it writes, and this time it was not the same.', 'Try again. If it happens several times, the memory of the frame may be worn out: then stop, and ask for help.'],
};
TROUBLE.safe = TROUBLE['safe-mode']; TROUBLE['other-half'] = TROUBLE.unclear;
/** out: a button with another way out. often: trying it has not helped, so now that is the recommended one. -> has the way out been chosen? */
async function trouble(e, out = '', often = false) {
  const [title, what, next, button = 'Try again', then] = TROUBLE[e.code] || TROUBLE.internal; note(`trouble: ${title}`);
  return often === (await ask('trouble', { title, what: what || e.why || e.message, safe: safe(e.code), next: next || e.what || 'Try again. If it happens once more, ask for help where you got this page, and send the text below with your question.', then: often ? then : '',
    button: often ? out : button, more: often ? button : out, log: notes.join('\n') }) === 'go');
}
/** After whatever has ended a visit. The next one begins where the frame is then. */
async function recover(e) {
  if (e instanceof Leave) return leave(e); let { code } = e; if (code === 'cable' && slept) code = 'gone'; const { state: was, receipt } = here || {}; here = null; note(`${code || e.name}: ${e.message}${e.cause ? ` (${e.cause.message})` : ''}`); task.changed ||= !!e.changed;
  if (code === 'note' && receipt) e = new Stop(code = 'unclear', '');      // this page has just read the note, complete: so it is only the memory that has not answered
  const odd = ODD.includes(code);
  if (frame && (odd || frame.gone || !frame.waiting || ['gone', 'trial', 'back'].includes(code))) await letGo();      // what comes next needs a frame that has started, or one that is plugged in again
  if (code === 'gone') { task.again = { title: 'The frame was unplugged', what: 'Or perhaps the computer went to sleep. Please plug the frame in again.', safe: safe() }; return; }
  if (code === 'vouch') { if (await vouch(task.copy.image, e.named, task.copy.files[0]?.name || '')) task.vouched = true; else task.copy = null; return; }
  if (code === 'copy') {
    code = e.first || (was === 'original' ? 'useless' : ''); if (code !== 'restore') task.copy = null; if (!code) { task.wrong = e.why; return; }
    e = Object.assign(new Stop(code, e.why, e.what), { changed: e.changed });
  }
  // What does not get better by trying needs another way out. In the end that one is recommended, unless the frame may not work before this is finished. And if only the memory does not read as it should, the frame may work
  // as well as ever: then leaving it is recommended, and not what would cost its photos
  const n = nth(odd ? 'odd' : code), half = task.changed && SAFE[task.job] === SAFE.restore; if (n > 2 && !half && ['unclear', 'other-half'].includes(code)) e = new Stop(code = 'unsure', '');
  const rests = ['silent', 'not-now', 'unsure'].includes(code), [from, often] = rests ? [1, 9] : code === 'back' ? [1, 2] : [2, 3], broken = odd || rests, out = n < from ? '' : broken ? 'It does not work: bring the original software back…' : 'Leave the frame as it is';
  const other = await trouble(e, out, n >= often && (broken || !half)); if (code === 'back') task.want = null; if (code === 'mute') task.again = PRESS;
  if (other ? !broken : rests) throw new Leave(); if (other || code === 'old') Object.assign(task, { tried: true, job: 'rescue', sure: false, want: null, way: 'hold', again: null }); if (code === 'restore') Object.assign(task, { job: 'restore', sure: false }); if (code === 'note') task.torn = true;
}
/** The person wants to stop. The frame is told to start, and what is said in the end depends on what has been done to it. */
async function leave({ quietly }) {
  if (frame) await letGo(); const goes = task.told === false ? `This page cannot reach your frame any more. ${alone()}` : 'This page lets your frame go now.';
  // Nothing is said here about how the frame works: perhaps it is one that does not
  const about = task.changed && (task.want ? LEFT[task.want === 'original' ? 'goneBack' : 'unheard'] : LEFT[task.job]); step(-1, '');
  if (!quietly) await ask('bye', { title: about ? 'Not finished yet' : task.changed ? 'That is all' : 'Nothing was changed', goes, about: about || (task.changed ? '' : 'It is as it was before.') });
  task = null;
}
const LEFT = {
  install: 'Shoebox is not on the frame yet. The frame goes on with its original software. Whenever you like, open this page again: it goes on where it stopped.',
  update: 'The new version is not on the frame yet. The frame goes on with the Shoebox that it had. Whenever you like, open this page again: it goes on where it stopped.',
  restore: 'The original software is not complete yet, and the frame may not work until it is. Open this page again soon, with your copy at hand: it goes on where it stopped.',
  goneBack: 'All of the original software is written. Now the frame only has to start: unplug it, and press its button once.',
  unheard: 'Everything is written, but the frame has not told this page yet that all is well. Leave it plugged in for a minute, and press its button once. Then open the photo page, or this page again, to see how it is.' };
LEFT.rescue = LEFT.restore;
/** Without the copy nothing goes on later: the next visit finds an installation that was begun, and asks for it. */
LEFT.repair = 'Shoebox is not on the frame now. The frame goes on with its original software, and you can use it like that. To try again later, this page needs your copy of the original software. If the frame does nothing at all, open this page again, and click “Repair it”.';

async function main() {
  for (;;) {
    task = { times: {} }; step(-1, ''); task.way = await ask('welcome');
    if (task.way === 'nothing') { if (!await ask('nothing').catch(() => '')) continue; Object.assign(task, { way: 'held', nothing: true }); }
    for (let e; task;) try { if (e) { const last = e; e = null; await recover(last); } else await visit(); } catch (x) { e = x; }
  }
}

$('#about').textContent = `Installer for Shoebox ${manifest.version} (${manifest.app.build}).`; $('#licences').textContent = text('licence-text');
for (const b of $$('[data-save]')) b.onclick = () => { const a = Object.assign(document.createElement('a'), { href: URL.createObjectURL(new Blob([text(b.dataset.save)], { type: 'text/plain' })), download: b.dataset.name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); };
if (serial) main(); else { const disk = location.protocol === 'file:'; $('#from-disk').hidden = !disk; $('#from-web').hidden = disk; show('browser'); }
document.body.dataset.ready = '1';
