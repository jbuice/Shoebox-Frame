// SPDX-License-Identifier: MIT
// The installer page: one screen after the other, each with one thing to do. What is safe is not decided here: approach.js knows when a frame may be taken into its
// loader, installer.js which job is possible on it and in which order it is written. This file asks the person, shows what happens, and leads back from whatever goes
// wrong. It relies on nothing that it remembers about a frame: with every visit, and after every failure, the frame itself is asked where it stands.
import { SerialLink, USB_FILTER } from './link.js';
import { Stop } from './protocol.js';
import { became, comesBack, hold } from './approach.js';
import { Installer } from './installer.js';
import { FLASH_LIMIT, sha256 } from './stock.js';

const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)], text = id => $('#' + id).textContent, plural = (n, w) => `${n} ${w}${n === 1 ? '' : 's'}`;
const manifest = JSON.parse(text('fw-manifest')), pkg = { manifest, files: { [manifest.app.file]: Uint8Array.from(atob(text('fw-app').trim()), c => c.charCodeAt(0)) } };
const serial = navigator.serial, ours = p => { const i = p.getInfo(); return USB_FILTER.some(f => f.usbVendorId === i.usbVendorId && f.usbProductId === i.usbProductId); };
/** The frames that are plugged in, as far as the browser has been allowed to show them. A file on the disk shares this permission with every other one, so there may be other things among them. */
const ports = async () => (await serial.getPorts()).filter(ours);
/** For somebody who helps: what this page has seen and done, the last lines of it. Of the frame only its address is in it. */
const notes = [], note = t => { notes.push(`${new Date().toISOString().slice(11, 19)} ${String(t).trim()}`); if (notes.length > 200) notes.shift(); };

// ---------- what this visit is about ----------
let frame = null;         // the Installer that has a frame in its loader. As long as it is there, the frame waits for this page
let here = null;          // what installer.js has found on this frame. Not valid any more after anything was tried on it
let working = false;      // something is being read or written: not the moment to leave
/** What the person has decided, until it is done or given up. way: how the frame is connected first. mac: the frame. job: a job of installer.js. want: what has to run now that all of it is
 *  written ('original', or { slot, build }), as long as the frame has not said so. copy: { image, sum, files, done }, read from this frame or chosen by the person. sure, read, loader, vouched, tried:
 *  what the person has said yes to. gift: a frame for somebody else. changed: something was written to the frame. wrong: why the last file was not the right one. lost: how to say that the frame is gone */
let task = null;
const KEY = 'picpak.install.waiting';
/** A frame that waits in its loader empties its battery, and goes on waiting when this page is closed. So that is remembered for the next visit. */
const left = { get: () => { try { return localStorage.getItem(KEY) || ''; } catch { return ''; } }, set: m => { try { m ? localStorage.setItem(KEY, m) : localStorage.removeItem(KEY); } catch { /* private window */ } } };
/** The name of a copy says which frame it is from, and which copy it is. */
const named = mac => 'picpak-original-' + mac.replace(/:/g, ''), fileName = (mac, sum) => `${named(mac)}-${sum.slice(0, 16)}.bin`;

// ---------- screens ----------
let waiting = null;       // the screen that waits for a click: { yes, no, port }
const GONE = () => new Stop('gone', 'The frame was unplugged.'), JOB = ['install', 'update', 'restore', 'rescue', 'clearReceipt', 'start'];
/** Put one screen on the page. fill: the texts for its gaps; what gets no text is not there, and neither is a button for a job that is not possible. */
function show(id, fill = {}) {
  waiting = null; note('screen: ' + [id, fill.title].filter(Boolean).join(', ')); const s = $('#' + id);
  for (const e of s.querySelectorAll('[data-fill]')) { e.textContent = fill[e.dataset.fill] ?? ''; e.hidden = !e.textContent; }
  for (const b of s.querySelectorAll('[data-say]')) if (JOB.includes(b.dataset.say)) b.hidden = !!here && !here.actions.includes(b.dataset.say);
  for (const x of $$('.screen')) x.hidden = x !== s; $('#leash').hidden = !frame || frame.gone || working;
  const h = s.querySelector('h2'); h.tabIndex = -1; h.focus(); scrollTo(0, 0); document.title = h.textContent;
}
/** The same, and wait for a click. -> what the button stands for, or the file that was chosen. port: a frame that is plugged in or wakes up is an answer, too.
 *  When the frame that waits is unplugged, that ends the waiting; alone: not if the screen is not about it. */
const ask = (id, fill, { port = false, alone = false } = {}) => new Promise((yes, no) => { if (frame?.gone && !alone) return no(GONE()); show(id, fill); waiting = { yes, no, port, alone }; });
const settle = (how, x) => { const w = waiting; waiting = null; w?.[how](x); };
/** The person wants to stop. quietly: and to begin again at the first screen */
class Leave extends Error { constructor(quietly = false) { super('leave'); this.quietly = quietly; } }
document.addEventListener('click', e => {
  const say = e.target.closest?.('[data-say]')?.dataset.say; if (!say || !waiting) return;
  if (say === 'choose') { const f = $('#file'); f.value = ''; f.click(); } else if (say === 'over') settle('no', new Leave(true)); else settle('yes', say);      // a dialog that is closed without a file changes nothing: the screen still waits
});
$('#file').onchange = () => { const [f] = $('#file').files; if (f) settle('yes', f); };
$('#stop').onclick = () => settle('no', new Leave());
serial?.addEventListener('connect', e => { if (waiting?.port && ours(e.target)) settle('yes', e.target); });
serial?.addEventListener('disconnect', e => { if (frame?.port !== e.target) return; frame.gone = true; $('#leash').hidden = true; if (!waiting?.alone) settle('no', GONE()); });

const STEPS = { install: ['Connect', 'Copy', 'Install', 'Done'], update: ['Connect', 'Update', 'Done'], restore: ['Connect', 'Your copy', 'Go back', 'Done'] };
function step(n, job = task?.job) {
  $('#steps').replaceChildren(...(STEPS[job === 'rescue' ? 'restore' : job] || []).map((t, i) => { const li = document.createElement('li'); li.textContent = t; if (i < n) li.className = 'done'; if (i === n) li.setAttribute('aria-current', 'step'); return li; }));
}

// ---------- at work ----------
/** How long will it still take? By what has been done so far; until that says something, what it usually takes. */
function remaining(t0, p, usual) {
  const s = (Date.now() - t0) / 1000; if (p < 0.03 || s < 4) return `This takes about ${plural(usual, 'minute')}.`;
  const more = s / p * (1 - p); return more > 100 ? `About ${Math.round(more / 60)} minutes left.` : more > 40 ? 'About one minute left.' : 'Less than a minute left.';
}
/** Something that must not be interrupted. The computer stays awake meanwhile, if the browser can see to that. minutes: what it usually takes, 0: a few seconds */
async function work(title, about, minutes, job) {
  working = true; show('work', { title, about }); const bar = $('#bar'), t0 = Date.now(); let lock, last = '';
  const awake = async () => { if (!document.hidden) try { lock = await navigator.wakeLock?.request('screen'); } catch { /* then not */ } }; awake(); document.addEventListener('visibilitychange', awake);
  const progress = (p, what) => {
    bar.value = p; document.title = `${Math.floor(100 * p)} % · ${title}`; const t = p >= 1 || what === 'check' ? 'Checking everything once more…' : remaining(t0, p, minutes); if (t !== last) $('#left').textContent = last = t;
  };
  $('#left').textContent = ''; if (minutes) progress(0); else bar.removeAttribute('value');
  try { return await job(progress); } finally { working = false; document.removeEventListener('visibilitychange', awake); lock?.release().catch(() => {}); }
}
/** The same with the frame: whatever was found on it before may be different now. */
async function onFrame(title, about, minutes, job) { try { return await work(title, about, minutes, job); } finally { task.changed ||= !!frame?.changed; } }
addEventListener('beforeunload', e => { if (working || (frame && !frame.gone)) e.preventDefault(); });

// ---------- the way to the frame ----------
/** The frame that is plugged in, if this page may use it already. */
async function only() { for (;;) { const p = await ports(); if (p.length < 2) return p[0] || null; await ask('two'); } }
/** Say how to connect the frame. -> its port, from the browser's own list or because the page knows it and it has just appeared; null: none was chosen */
async function reach(way) {
  const port = await ask(way, way === 'again' ? { title: 'Plug the frame in again', ...task.lost } : {}, { port: true }); if (port !== 'find') return port; show('pick');
  try { return await serial.requestPort({ filters: USB_FILTER }); } catch (e) { if (e.name !== 'NotFoundError') throw e; return null; }
}
/** Take the frame on this port in hand: it waits in its loader already, or Shoebox answers and lets itself be held, or somebody has said that the picture on it stands still. */
async function look(port, still) {
  show('looking'); $('#drawing').textContent = ''; const take = async how => { const f = new Installer(port, pkg, note); f.met = mac => left.set(mac); await f.open({ expect: task.mac || undefined, ...how }); return f; };
  if (still) return take({ still });
  try { return await take({}); } catch (e) { if (e.waiting === false) left.set(''); if (e.code !== 'silent') throw e; }
  const link = new SerialLink(port, () => {}); let running;
  try { running = await hold(await link.open(), { busy: () => { $('#drawing').textContent = 'The frame is drawing a picture or tidying up. This page waits until it has finished.'; } }); } finally { await link.close(); }
  return take({ running });
}
/** Until a frame is in the hand of this page. One that says nothing has the original software, or does not work. It must not be interrupted while its picture changes, and only the
 *  person can see that. Then first the way in which no program runs on it at all, with the button held down while it is plugged in; after that right after a press of its button. */
async function connect() {
  let way = task.lost ? 'again' : task.way, held = way === 'held', still = false;
  for (;;) {
    const port = await only() || await reach(way); if (!port) { way = 'none'; still = false; continue; }
    try { return await look(port, still); } catch (e) { note(`${e.code}: ${e.message}`); if (e.code !== 'silent' && !(still && e.code === 'gone')) throw e; }
    await ask('still'); still = true; if (await only()) continue;
    way = held ? 'once' : 'hold'; still = held; held = !held;
  }
}
/** Let the frame start again. -> was it told to? If not, it goes on waiting in its loader, and this page has to come back to it. */
async function letGo() { const f = frame; frame = here = null; const ok = await f.finish(); if (ok) left.set(''); return ok; }

// ---------- the copy of the original software ----------
const same = async (file, { image, sum }) => { try { const b = new Uint8Array(await file.arrayBuffer()); return b.length === image.length && await sha256(b) === sum; } catch (e) { note(e.message); return false; } };
/** Read everything that is on the frame, and see it saved in two places. The frame is not needed for the saving: perhaps its socket is the only one, and the stick needs it. */
async function makeCopy() {
  if (!task.copy) {
    if (!task.read) { await ask('why'); task.read = true; }
    const image = await onFrame('Reading the frame…', 'Everything that is on it goes into the copy.', 3, p => frame.backup(p)); task.copy = { image, sum: await sha256(image), files: [], done: false };
  }
  const c = task.copy, name = fileName(task.mac, c.sum); let bad = '';
  while (!c.done) {
    const say = await ask(!c.files.length ? 'save' : c.plain ? 'second-self' : 'second', { note: bad, file: name }, { alone: true });
    if (say === 'done') c.done = true; else { bad = await (c.plain ? download(c, name) : saveAs(c, name)); c.done = c.files.length > 1; }
  }
}
/** Save the copy where the person wants it. It counts only after it was opened again from there, and compared. -> '' or why it does not count */
async function saveAs(c, name) {
  if (!window.showSaveFilePicker) { c.plain = true; return download(c, name); } let to;
  try { to = await showSaveFilePicker({ suggestedName: name, types: [{ description: 'Copy of a PICPAK frame', accept: { 'application/octet-stream': ['.bin'] } }] }); }
  catch (e) { note(e.message); if (e.name === 'AbortError') return 'Nothing was saved. Please click the button again, and choose a place for the file.'; c.plain = true; return download(c, name); }      // the browser may not save anywhere but in its downloads
  for (const f of c.files) if (await to.isSameEntry(f)) return 'That is the copy that you have already. The second one has to go to another place.';
  let ok = false;
  try { ok = await work('Saving the copy…', 'Then this page opens it again, and compares all of it.', 0, async () => { const w = await to.createWritable(); await w.write(c.image); await w.close(); return same(await to.getFile(), c); }); } catch (e) { note(e.message); }
  if (ok) c.files.push(to); return ok ? '' : 'The copy could not be saved there completely. Perhaps there is not enough room, or the USB stick came out. Please choose another place.';
}
/** For browsers that cannot ask for a place: the file goes to the downloads, and the person shows it to this page. */
async function download(c, name) {
  const get = () => { const a = Object.assign(document.createElement('a'), { href: URL.createObjectURL(new Blob([c.image])), download: name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); }; get();
  for (let bad = ''; ;) {
    const file = await ask('check', { file: name, note: bad }, { alone: true }); if (file === 'save') { get(); continue; }
    if (await same(file, c)) { c.files.push(file); return ''; } bad = 'That file is not the copy, or not all of it is there. Please choose the one with the name below, or save it again.';
  }
}

/** Why the copy is needed, and what it means if it cannot be found. */
const WHY = {
  install: ['Shoebox may only come on the frame if you can go back. So this page checks first that your copy is good.', 'Without your copy there would be no way back, so this page does not go on with Shoebox.', 'Your frame goes on working with its original software.'],
  update: ['Your frame still has the original software as a reserve, and this step goes over it. So this page checks first that your copy is good.', 'The original software on the frame is the last one that there is. Without your copy it would be gone for good, so this page does not go over it.', 'Your frame goes on working as it is, with the Shoebox and the photos that it has.'],
  gift: ['The original software is still on the frame as a reserve, and this step goes over it. After that it is only in your copy. So this page checks first that your copy is good.', 'The original software on the frame is the last one that there is. Without your copy it would be gone for good, so this page does not go over it.', 'Your frame goes on working as it is, with the Shoebox and the photos that it has.'],
  restore: ['The original software comes from the copy that you saved before Shoebox came on the frame.', 'The original software is only in your copy. Nobody else has it, not even we.', ''],
};
/** The person's own copy, from where it was saved, and checked: all of it is there, it is from this frame, and it is the one that the frame itself names. */
async function findCopy() {
  const [why, hopeless, safe] = WHY[task.gift ? 'gift' : task.job === 'rescue' ? 'restore' : task.job], sum = here.receipt?.sha256, file = sum ? fileName(task.mac, sum) : named(task.mac) + '….bin';
  const works = ['shoebox', 'begun', 'gave-up'].includes(here.state);
  while (!task.copy) {
    let f = await ask('need-copy', { title: task.wrong ? 'This is not the right file' : 'Show this page your copy of the original software', why: task.wrong || why, file });
    if (f === 'lost') f = await ask('no-copy', { why: hopeless, safe: safe || (works ? 'Your frame goes on working as it is.' : ''), start: named(task.mac) }); if (f === 'done') throw new Leave();
    task.wrong = ''; if (f.size !== FLASH_LIMIT) { task.wrong = `“${f.name}” is not a copy of a frame, or a part of it is missing: it has the wrong size.`; continue; }
    let image; try { image = new Uint8Array(await f.arrayBuffer()); } catch (e) { note(e.message); task.wrong = `This page cannot open “${f.name}”. If it is in your cloud folder, open that folder first and let the file be downloaded. Then choose it again.`; continue; }
    const facts = await onFrame('Checking your copy…', 'Is all of it there, and is it from this frame?', 1, p => frame.matches(image, p)).catch(e => { if (!['copy', 'vouch'].includes(e.code)) throw e; return e; });
    if (facts.code === 'copy') { task.wrong = facts.why; continue; }
    if (facts.code === 'vouch' && !task.vouched) { note(facts.message); const say = await ask('vouch'); if (say !== 'go') { task.wrong = 'Then choose the other file, please.'; continue; } task.vouched = true; }
    task.copy = { image, sum: await sha256(image), done: true };
  }
}

// ---------- the jobs ----------
/** Everything is written. The frame starts, and from now on only what it says itself counts. */
async function starts(want, title) {
  Object.assign(task, { want, tried: false }); if (!await letGo()) throw GONE();
  const { how, link, info } = await work(title, 'That takes up to a minute. The frame checks itself, and then it reports to this page.', 0, () => comesBack(ports, { mac: task.mac, want })); await link?.close(); note(`after the start: ${how}`);
  if (how === 'ok') return finished(info); if (how !== 'silent') return outcome(how);
  task.lost = { title: 'Press the button on the frame once', what: 'Everything is written, but the frame has not said anything yet. Perhaps it is only asleep.' };
}
/** It has said something else than that all is well. */
function outcome(how) { if (how !== 'trial') Object.assign(task, { want: null, job: '', sure: false }); throw new Stop({ safe: 'safe-mode' }[how] || how, ''); }
/** The frame that the person began with is as it was meant to be. info: what it says about itself; null: the original software, which says nothing */
async function finished(info) {
  const { job, mac, copy, gift } = task, file = copy && fileName(mac, copy.sum); step(9, job); left.set('');
  if (!info) { await ask('restored'); task = null; return; }
  const fine = info.store !== 'error' && info.settings_ok !== false, has = `Shoebox ${info.fw} is running`;
  if (job === 'install') { await ask('installed', { has: info.fw }); if (await ask('gift') === 'update') { task = { way: 'press-once', mac, job: 'update', gift: true, lost: {} }; return; } }
  await ask('ready', { title: gift ? 'The frame is ready for its new owner' : job === 'install' ? 'Your frame is ready' : 'Shoebox is up to date',
    good: `The frame has said so itself: ${has}${!fine ? '' : job === 'install' ? ', and everything is in order' : `, and ${info.photos ? `its ${plural(info.photos, 'photo')} ${info.photos === 1 ? 'is' : 'are'} there` : 'everything is in order'}`}.${gift ? ' Later updates need only the photo page.' : ''}`,
    bad: fine ? '' : 'But it cannot read its photos or its settings just now. The photo page says what helps.',
    keep: file ? `Keep your copy of the original software in two safe places: ${file}` : 'Keep your copy of the original software in two safe places.' });
}
const begin = async id => { if (!task.sure) { await ask(id); task.sure = true; } };
/** Nobody knows how this frame's start program behaves if a new version does not start. */
const knownStart = async () => { if (!here.loader.known && !task.loader) { if (await ask('unknown-start') !== 'go') throw new Leave(); task.loader = true; } };
const JOBS = {
  async install() {
    step(1); if (here.state === 'original') { await makeCopy(); if (frame.gone) throw GONE(); } else await findCopy();
    step(2); await knownStart(); await begin('sure'); const want = await onFrame('Installing Shoebox…', 'First this page compares the frame with your copy, then it writes Shoebox.', 1, p => frame.install(task.copy.image, p, { loader: task.loader }));
    await starts(want, 'Shoebox starts for the first time…');
  },
  async update() {
    step(1); if (here.other !== 'shoebox') await findCopy(); await knownStart();
    await starts(await onFrame(task.gift ? 'Installing Shoebox in the second half of the memory…' : 'Updating Shoebox…', 'Your photos and settings stay on the frame.', 1, p => frame.update(p, task.copy?.image, { loader: task.loader })), 'The new Shoebox starts…');
  },
  async restore(how = 'restore') {
    step(1); await findCopy(); step(2); if (how === 'restore') await begin('sure-back');
    await onFrame('Bringing the original software back…', 'Everything is written and compared, so this takes its time.', 4, p => frame[how](task.copy.image, p, { vouched: task.vouched, dead: how === 'rescue' }));
    task.want = 'original'; if (!await letGo()) throw GONE(); await finished(null);
  },
  rescue: () => JOBS.restore('rescue'),
  async clearReceipt() { await onFrame('Removing the note…', 'That takes a few seconds.', 0, () => frame.clearReceipt()); here = null; task.job = ''; task.changed = false; },
  /** Shoebox is there and would start, but it has not said that it works. So it is started, and asked. */
  async start() {
    Object.assign(task, { job: '', tried: false }); if (!await letGo()) throw GONE();
    const { how, link } = await work('Starting the frame…', 'Then this page asks it how it is.', 0, () => comesBack(ports, { mac: task.mac })); await link?.close(); note(`after the start: ${how}`);
    if (how === 'silent') { task.tried = await ask('starts') === 'no'; task.lost = task.tried ? null : { title: 'Press the button on the frame once', what: 'The frame works, but it has not said anything to this page yet.' }; if (task.tried) task.way = 'hold'; }
  },
};

/** What is on this frame, and what does the person want to do about it? -> a job */
async function choose() {
  const { state, receipt, running, other, fixable } = here, newer = (a, b) => { const [x, y] = [a, b].map(v => v.split('.').map(Number)); for (let i = 0; i < 3; i++) if (x[i] !== y[i]) return x[i] > y[i]; return false; };
  const has = running?.info?.fw, id = state === 'shoebox' ? (newer(has, manifest.version) ? 'newer' : here.newest ? 'newest' : 'older') : { 'damaged-note': fixable ? 'torn' : 'no-note', silent: 'no-start' }[state] || state;
  const say = await ask(id, { has, brings: manifest.version, file: receipt?.sha256 ? fileName(task.mac, receipt.sha256) : named(task.mac) + '….bin',
    gift: other === 'shoebox' ? '' : 'Is this frame for someone else? If you install Shoebox again, later updates need only the photo page. The original software is then only in your copy.' });
  if (say === 'done') throw new Leave(); task.gift = say === 'update' && id === 'newest' && other !== 'shoebox'; task.sure = state === 'going-back'; return say;
}
/** Connect the frame, ask it where it stands, and do what the person wants of what is possible. Whatever goes wrong ends this with an error, and the next visit goes on from there. */
async function visit() {
  if (!frame) { step(0); frame = await connect(); task.mac = frame.mac; task.lost = null; }
  if (task.stop) throw new Leave();
  if (!here) { if ($('#looking').hidden) show('looking'); here = await frame.situation({ tried: task.tried }); note(`found: ${here.state}, other half: ${here.other}, possible: ${here.actions.join(' ')}`); }
  const { want } = task, how = want && (want === 'original' ? here.state === 'original' && 'ok' : here.running && became(here.running.info, want));
  if (how === 'ok') { const { info = null } = here.running || {}; if (!await letGo()) throw GONE(); return finished(info); }      // it was written before, and only the word of the frame was missing
  if (how) outcome(how); if (want && here.state !== 'silent') Object.assign(task, { want: null, job: '', sure: false });
  if (here.state === 'silent' && here.actions.includes('start') && !task.tried) return JOBS.start();
  if (!here.actions.includes(task.job)) task.job = await choose();
  await JOBS[task.job]();
}

// ---------- when something goes wrong ----------
/** Is anything lost? This is only said where the order in which installer.js writes makes it true. */
function safe() {
  if (!task.changed) return 'Nothing was changed on your frame.';
  return { install: 'Nothing is lost: the original software is still on the frame, and it still works.', update: 'Nothing is lost: the Shoebox that was on the frame still works, and your photos are there.' }[task.job]
    || 'Nothing is lost for good: everything is in your copy. But the frame may not work until this is finished.';
}
/** code: [what has happened, why, what helps, the button]. Where nothing is said here, installer.js has said it. */
const TROUBLE = {
  'in-use': ['Another window or program is using the frame', 'Only one at a time can talk to it.', 'Close the photo page picpak.html, other windows with this page, and every other program that uses the frame. Then try again.'],
  cable: ['The connection to the frame is not good', 'Something got lost between the computer and the frame. Mostly that is the cable.', 'Try again. If it happens once more, take another cable, or another USB socket of this computer.'],
  busy: ['The frame is busy', 'It has been drawing or tidying up for a long time, and it must not be interrupted in that.', 'Wait until its picture stands still, then try again.'],
  old: ['This frame has a very early Shoebox', 'That version cannot wait for this page by itself, so the frame has to be plugged in with its button held down.', 'The next screen shows how.', 'Go on'],
  'not-a-frame': ['This is not a PICPAK frame', '', 'Unplug it, and plug in your frame.', 'Go on'],
  'wrong-frame': ['This is another frame', 'It is not the one that you began with, and every frame needs its own copy.', 'Unplug this one, and plug in the frame that you began with.', 'Go on'],
  changed: ['The frame has changed since the copy was made', 'The original software has written something in the meantime. So the copy is no longer complete.', 'This page reads the frame once more, and you save the new copy.', 'Read the frame once more'],
  trial: ['The new Shoebox is still checking itself', 'It does that after its first start.', 'Leave the frame plugged in, wait a minute, then look again.', 'Look again'],
  back: ['The frame went back to the Shoebox that it had', 'The new version did not report in time that all is well. So the frame took the one that it had before, by itself.', 'Look at the frame again: then you can try it once more, or leave it as it is.', 'Look again'],
  'safe-mode': ['Shoebox has stopped several times', 'The frame says that its program has crashed again and again, and that it now does only the most necessary things.', 'Unplug the frame, plug it in again, press its button once, and wait a minute. Then look again.', 'Look again'],
  write: ['Something was not written correctly', 'This page reads everything again that it writes, and this time it was not the same.', 'Try again. If it happens several times, the memory of the frame may be worn out: then stop, and ask for help.'],
  waits: ['The frame is still waiting', 'This page could not tell it to start, because it is not connected. As long as it waits, its battery runs down.', 'Plug it in once more. Then this page lets it start.', 'Go on'],
};
async function trouble(e) {
  const [title, what, next, button = 'Try again'] = TROUBLE[e.code] || ['That did not work', '', '']; note(`trouble: ${title}`);
  await ask('trouble', { title, what: what || e.why || e.message, safe: e.code === 'waits' ? '' : safe(), next: next || e.what || 'Try again. If it happens once more, ask for help where you got this page, and send the text below with your question.', button, log: notes.join('\n') });
}
/** After whatever has ended a visit. The next one begins where the frame is then. */
async function recover(e) {
  if (e instanceof Leave) return leave(e); note(`${e.code || e.name}: ${e.message}${e.cause ? ` (${e.cause.message})` : ''}`); task.changed ||= !!e.changed; const was = here; here = null;
  if (e.code === 'gone' || (frame && (frame.gone || !frame.waiting))) {
    if (frame) await letGo(); if (e.code === 'gone') { task.lost = { title: 'The frame was unplugged', what: 'Or the computer went to sleep for a moment.', safe: safe() }; return; }
  }
  if (e.code === 'loader') { if (await ask('unknown-start') !== 'go') throw new Leave(); task.loader = true; return; }
  if (e.code === 'vouch') { if (await ask('vouch') !== 'go') task.copy = null; task.vouched = !!task.copy; return; }
  if (e.code === 'copy') { task.copy = null; if (was?.state !== 'original') { task.wrong = e.why; return; } e = new Stop('changed', e.why); }
  await trouble(e); if (e.code === 'old') Object.assign(task, { way: 'hold', lost: null });
}
/** The person wants to stop. The frame is told to start, and what is said in the end depends on what has been done to it. */
async function leave({ quietly }) {
  if (frame && !await letGo()) { task.stop = true; task.lost = { title: 'Plug the frame in once more', what: 'Then this page lets it start.' }; return trouble(new Stop('waits', '')); }
  const { changed, job } = task; step(-1, ''); if (!quietly) await ask('bye', !changed ? { title: 'Nothing was changed', about: 'Your frame starts again now, and goes on as before.' } : { title: 'Not finished yet', about: { install: 'Shoebox is not on the frame yet. The frame goes on with its original software. Whenever you like, open this page again: it goes on where it stopped.',
    update: 'The new version is not on the frame yet. The frame goes on with the Shoebox that it had. Whenever you like, open this page again: it goes on where it stopped.' }[job] || 'The original software is not complete yet, and the frame may not work until it is. Open this page again soon, with your copy at hand: it goes on where it stopped.' });
  task = null;
}

async function main() {
  for (;;) {
    step(-1, ''); task = {}; if (left.get() && await ask('waits').catch(() => 'over') === 'go') Object.assign(task, { way: 'again', lost: { title: 'Plug the frame in' } }); else { left.set(''); task.way = await ask('welcome'); if (task.way === 'press') task.way = 'press-once'; }
    for (let e; task;) try { if (e) { const last = e; e = null; await recover(last); } else await visit(); } catch (x) { e = x; }
  }
}

$('#about').textContent = `Installer for Shoebox ${manifest.version} (${manifest.app.build}).`; $('#licences').textContent = text('licence-text');
for (const b of $$('[data-save]')) b.onclick = () => { const a = Object.assign(document.createElement('a'), { href: URL.createObjectURL(new Blob([text(b.dataset.save)], { type: 'text/plain' })), download: b.dataset.name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); };
if (serial) main(); else { const disk = location.protocol === 'file:'; $('#from-disk').hidden = !disk; $('#from-web').hidden = disk; show('browser'); }
document.body.dataset.ready = '1';
