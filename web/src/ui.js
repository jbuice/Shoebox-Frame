// SPDX-License-Identifier: MIT
import { METHODS, render, uprightSize } from './pixels.js';
import { cropRect, settle, EDGE } from './crop.js';
import { crc32, clipText, nameless, NoAnswer, FrameRefused, BadAnswer, Gone, Stop, S } from './protocol.js';
import { plural, troubles, leftover, ghost, low, places, works, settled, knows, takes, clears, clean, everything, safeMode, LOST, UNREADABLE, INSTALLER } from './health.js';
import { Tickets } from './tickets.js';
import { Jobs, Line } from './jobs.js';
import { loadPhoto, NoRoom, ROOM, thaw, freeze, compose, turnOver, recrop, rotate, photoSize, frameSize, BORDERS, LOOK } from './photo.js';
import { SerialLink, USB_FILTER } from './link.js';
import { Flasher, mayUpdate } from './flasher.js';
import { enter, release, became } from './approach.js';

const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)];
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
const button = (text, onclick, props = {}) => el('button', { type: 'button', textContent: text, onclick, ...props });
const sleep = ms => new Promise(r => setTimeout(r, ms));
const store = { get(k, d) { try { return localStorage.getItem('picpak.' + k) ?? d; } catch { return d; } }, set(k, v) { try { localStorage.setItem('picpak.' + k, v); } catch { /* private window */ } } };
/** Something that is kept for each frame, by its address. */
const byFrame = key => {
  let mem = {}; const all = () => { try { mem = { ...mem, ...JSON.parse(store.get(key, '{}')) }; } catch { /* nothing that can be read */ } return mem; };
  return { get: m => all()[m], set(m, v) { if (all()[m] === v) return; mem[m] = v; store.set(key, JSON.stringify(Object.fromEntries(Object.entries(mem).slice(-50)))); } };
};
/** The frames that an update from here has left in their loader, as far as anybody knows. Their watchdog should start them after 12 minutes without a word from here, if it runs already (flasher.js, leash), but nobody is told to wait for that: with the next connection they are told to start. Only those that are noted here: any other one waits for the installer page. */
const waiting = { all: () => store.get('loader', '').split(' ').filter(Boolean), set(mac, on) { store.set('loader', [...waiting.all().filter(m => m !== mac), ...(on ? [mac] : [])].join(' ')); } };
const data = id => Uint8Array.from(atob($('#' + id).textContent.trim()), c => c.charCodeAt(0));

// ---------- messages ----------
/** Write a text into the page. In it the name of the installer's file becomes a link. That page opens beside this one, and this one lets go of the frame: only one of them can have it. */
const write = (e, text) => { e.replaceChildren(...text.split('install.html').flatMap((t, k) => (k ? [el('a', { href: 'install.html', target: '_blank', rel: 'noopener', textContent: 'install.html', onclick: letGo }), t] : [t]))); return e; };
const para = (text, className = 'hint') => write(el('p', { className }), text);
// One line on top of the page, and this is the only place that writes it. It has three parts: what the page wants to say, what is wrong with the connection, and
// what the connected frame complains about. The last part always comes from the frame's last answer. So nothing is called sent, saved, updated or deleted without
// it, whoever says so, and a complaint that comes later is added while the message still stands. The part about the connection ends with the next one that works.
let said = null, closed = [], fade, written;       // said: { text, bad, link, of, then, what, old, again } or null; closed: complaints that were read and closed
const complaints = () => (frame.client ? troubles(frame.info) : []);
/** link: about the connection; only the frame `of` ends it, if that is given. then: what to say instead as soon as it has answered. what: the change that this is about. page: it is about this page or its list, and about no frame.
 *  self: the page has asked something by itself. Then there is nothing that somebody could try again */
function notice(text, bad = false, { link = '', of = null, then = '', what = '', page = false, self = false } = {}) {
  const it = said = { text, bad, link, of, then, what, page, self, client: frame.client }; written = null; clearTimeout(fade); if (!bad && !link) fade = setTimeout(() => { it.old = true; showNotice(); }, 8000); showNotice();
}
/** The frame has answered, on a new connection or again on the same one: nobody has to unplug it any more. But what it did not answer to may not have happened. */
function answers(c) {
  // "Cannot be read at the moment" is over as soon as the frame can. Nobody is to go on with "Delete all" because of a fault that has passed
  if ([LOST, UNREADABLE].includes(said?.text) && !said.link && works(frame.info)) { said = null; return showNotice(); }
  if (!said?.link || (said.of && said.of !== frame.mac)) return; const { text, bad, then, what, page, self, client } = said;
  if (then) notice(typeof then === 'function' ? then() : then, bad, { what }); else if (client === c && !self) { notice([text, 'The frame did not answer for a moment. Please try again.'].filter(Boolean).join(' '), true); said.again = true; } else if (text) notice(text, bad, { what, page }); else { said = null; showNotice(); }
}
/** Another frame is connected now. Whatever "the frame" was in the message, it is not this one; only what names its own frame can stay. */
function forget() { if (said && !said.page && !(said.of && said.text.includes(said.of))) said = null; }
/** Something that somebody has clicked has worked: it has been tried again. */
function worked() { if (said?.again) { said = null; showNotice(); } }
function hush() { said = null; closed = complaints(); showNotice(); }
function showNotice() {
  const n = $('#notice'), now = complaints(); closed = closed.filter(t => now.includes(t)); if (said?.old && !now.length) said = null; n.hidden = !said && now.every(t => closed.includes(t));
  $('#complaints').replaceChildren(...(n.hidden ? now : []).map(t => para(t, 'notice bad')));      // closed on top, but still true
  if (n.hidden) return; let own = said ? [said.text, said.link].filter(Boolean).join(' ') : ''; if (now.some(t => t.startsWith(UNREADABLE + ' '))) own = own.replace(UNREADABLE, '').trim();      // the frame says the same itself by now, and what else can be done: once is enough
  const good = own && !said.bad && !said.link; n.classList.toggle('bad', now.length > 0 || !good);
  const more = now.filter(t => !own.includes(t)), text = [own, good && now.length && 'But there is a problem:', ...more, good && frame.client && low(frame.info)].filter(Boolean).join(' ');
  if (text !== written) write(n.firstElementChild, written = text);
}
$('#notice button').onclick = hush;
const UNSURE = 'The frame cannot read one of its photos, so it cannot say whether the photos marked here are on it already. They were not sent. Wait a minute, then click "Send" again. If this message comes back, open "On the frame", delete the photo that is marked as damaged there, and click "Send" again.';
/** What helps a frame that perhaps waits in its loader. It is the same whether its watchdog runs already or not (flasher.js, leash). */
const WAITING = 'The frame may still be waiting for the computer, and then its button does nothing. Plug it in again, and click "Connect frame": this page looks for it, and lets it start again.';
/** Why there is no update, in the words of this page, by `code` or `half` (flasher.js, approach.js). For all others their own words will do. */
const STOPS = {
  // Also if only the time was used up that the frame had allowed, or the page for its waiting. Which of these it was cannot always be told: the frame may have finished while the computer slept
  busy: 'The update could not begin in time. Perhaps the frame is still drawing, or it cannot finish its picture. Or another tab or window was in front of this page, or the computer fell asleep. Please try again in a minute, and leave this page in front until the update is done.',
  original: `The original software is still on this frame, next to Shoebox, and the first update takes its place. So this one is done with the installer page, which checks your copy of the original first: open ${INSTALLER}`,
  empty: `An installation or an update was not finished on this frame, and this page cannot finish it. The frame goes on working with the version it has. Open ${INSTALLER}`,
  unclear: `What the frame says about its software and what is in its memory do not agree. The installer page can help: open ${INSTALLER}`,
  old: `This frame has a very old version of Shoebox, which this page does not know any more. The installer page can help: open ${INSTALLER}` };
STOPS.unknown = STOPS.empty;
const plain = e => {
  if (e instanceof NoAnswer) return 'The frame does not answer. Unplug it, plug it in again and press its button once.';
  if (e instanceof FrameRefused) return { [S.FULL]: 'The frame is full. Delete some photos first.', [S.STORE]: frame.info?.lost ? LOST : UNREADABLE, [S.STATE]: 'The frame is busy just now. Please try again in a few seconds.',
    [S.CRC]: 'What was sent did not get into the memory of the frame undamaged. Look at the photos there, then try again.',
    [S.FLASH]: 'The frame had a problem with its memory. Unplug it, plug it in again, press its button once and look at the photos before trying again.',
    [S.SAFE_MODE]: safeMode(frame.info) }[e.status] || e.message;
  if (e instanceof Stop) return STOPS[e.half || e.code] || e.message;
  return e?.message || String(e);
};
const offline = e => [Gone, NoAnswer, BadAnswer].some(k => e instanceof k);      // what to do about it is to connect the frame again
/** An error becomes a message. `waits`: the frame of this address may be waiting for the computer since then */
const tell = e => { console.warn(e); if (offline(e)) notice('', false, { link: plain(e) }); else notice(plain(e), true, e.waits ? { link: WAITING, of: e.waits } : {}); };
/** The same when the page has asked by itself, and does that again soon. What was said before is still so, and comes back as soon as the frame answers. */
function tellSelf(e) {
  console.warn(e); if (said?.link || (e instanceof FrameRefused && e.status === S.STATE)) return;
  if (offline(e)) { const { text = '', bad = false, what, page } = said ?? {}; notice(text, bad, { link: plain(e), self: true, what, page }); } else notice(plain(e), true);
}
/** What a click does. One at a time: a second click before the first has ended does nothing. */
const guard = f => { let on = false; return async (...a) => { if (on) return; on = true; try { const r = await f(...a); worked(); return r; } catch (e) { tell(e); } finally { on = false; } }; };
let askEnd = null;       // ends an open question without an answer
/** -> true: yes; false: no; null: there was no answer */
function ask(title, text, yes, no) {
  const d = $('#ask'); if (d.open) return Promise.resolve(null);      // what somebody is reading right now must not become another question under their finger
  d.querySelector('h2').textContent = title; d.querySelector('p').textContent = text;
  d.querySelector('[value=yes]').textContent = yes; d.querySelector('[value=yes]').classList.toggle('delete', /^(Delete|Reset)/.test(yes)); d.querySelector('[value=no]').textContent = no;
  return new Promise(res => { d.returnValue = ''; askEnd = () => { if (d.open) d.close(''); }; d.onclose = () => { askEnd = null; res(d.returnValue ? d.returnValue === 'yes' : null); }; d.querySelectorAll('button').forEach(x => { x.onclick = e => { if (e.detail < 2) d.close(x.value); }; }); d.showModal(); });
}
/** A question about one particular frame. `target()` names the live connection it is about; a yes only counts while that is
 *  still the same one, and the question disappears by itself when the frame does. */
async function askFor(target, title, text, yes, no = 'Cancel') {
  const before = target(); if (!before) return null; const answer = await ask(title, text, yes, no);
  if (target() === before) return answer; notice('The frame was disconnected before the answer. Nothing was changed.', true); return null;
}

// ---------- tabs ----------
function openTab(name) {
  $$('nav button').forEach(b => b.setAttribute('aria-selected', b.dataset.tab === name));
  $$('main > section').forEach(s => { s.hidden = s.id !== 'tab-' + name; });
  if (name === 'frame' || name === 'settings') refresh();
  updateSendbar();
}
$$('nav button').forEach(b => { b.onclick = () => openTab(b.dataset.tab); });

// ---------- slow work in the background ----------
const jobs = (() => {
  const wasm = data('heic-wasm'), weights = data('face-weights'), code = URL.createObjectURL(new Blob([$('#worker-js').textContent], { type: 'text/javascript' }));
  return new Jobs(() => { const w = new Worker(code); w.postMessage({ type: 'init', wasm: wasm.buffer, weights: weights.buffer }); return w; });
})();

// ---------- the list of photos to send ----------
const queue = []; let sending = false, loading = 0, drawing = 0;
// Which side is up when the frame stands on its short side? Only somebody who sees it can know that. So it counts for the frame for which it was chosen, and for any other one it is a guess, which the photos there may
// contradict. usual: what was chosen last in this browser, for whatever frame, 0: nothing. picked: the frame for which somebody has chosen on this page while it was connected.
// wish: chosen while none was connected, 0: nothing. It may have been meant for another frame than the one that comes next. So it only counts for a frame if nothing else was chosen for that one, and its photos do not say something else.
// Until then nothing is noted or marked, and before sending it asks.
const SIDES = { 1: 'right', 3: 'left' }, sides = byFrame('sides'); let usual = SIDES[store.get('side')] ? +store.get('side') : 0, picked = '', wish = 0, side = usual || 1;
/** What somebody has chosen in this browser for the frame that is used now, 0: nobody has. */
const own = () => (wish ? 0 : noted()), noted = () => { const n = sides.get(frame.mac); return SIDES[n] ? n : 0; };
function choose(n) { store.set('side', usual = n); if (frame.client) sides.set(picked = frame.mac, n); else picked = ''; wish = frame.client ? 0 : n; turnTo(n); }
/** For which side the upright photos in a frame's list were made: the newest one, most of them, and do they all agree? */
const sidesOn = list => { const l = list.filter(p => p.turns & 1).sort((a, b) => b.id - a.id).map(p => p.turns), n = l.filter(t => t === l[0]).length; return { newest: l[0], most: 2 * n < l.length ? 4 - l[0] : l[0], agree: n > 0 && n === l.length }; };
/** From now on this side is up. The upright photos in the list look the same as before, but for the frame they are other ones. */
function turnTo(n) {
  side = n; $$('[name=side]').forEach(r => { r.checked = +r.value === side; });
  for (const p of queue) if (p.turns & 1 && p.turns !== side) { p.frame = turnOver(p.frame); p.crc = crc32(p.frame); p.turns = side; if (p.state !== 'broken') setState(p, 'ready'); }
}
/** This photo on the frame was made for the other side than the one that was chosen for this frame. As long as nobody has chosen, nobody knows. */
const onHead = p => !!(p.turns & 1) && !!own() && p.turns !== own();
function paint(canvas, frame, turns) {
  const [w, h] = uprightSize(turns); if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
  canvas.getContext('2d').putImageData(new ImageData(render(frame, turns), w, h), 0, 0);
}
/** The case of the frame covers the outermost pixels of the screen. */
function drawCase(canvas) { const g = canvas.getContext('2d'), { width: w, height: h } = canvas; g.fillStyle = '#f3eee4'; g.fillRect(0, 0, w, EDGE); g.fillRect(0, h - EDGE, w, EDGE); g.fillRect(0, 0, EDGE, h); g.fillRect(w - EDGE, 0, EDGE, h); }
const line = new Line();
/** Make the frame's picture from the photo and its settings. Only from inside the line. */
async function draw(p) { await thaw(p); redraw(p); if (p !== cur) freeze(p); }
/** The same for photos in the list, after a change. One that fails stays out of what is sent: its picture is not the one that was asked for. */
async function redrawAll(list) {
  drawing++; for (const p of list) p.stale = true; updateSendbar();
  for (const p of list) await line.run(() => queue.includes(p) && p.stale && draw(p)).catch(e => { console.warn(e); setState(p, 'broken'); });
  drawing--; updateSendbar();
}
function redraw(p) { Object.assign(p, compose(p, side)); p.crc = crc32(p.frame); p.stale = false; paint(p.canvas, p.frame, p.turns); setState(p, 'ready'); }
/** sent, and there are two more answers to "is it on the frame?": it is being asked, and nobody can say. */
const TELLS = { ready: 'Ready to send', sending: 'Sending…', sent: '✓ Sent to the frame', asked: 'Looking whether it is still on the frame…', unknown: 'The frame cannot say now whether it is there already.', failed: 'Not sent', broken: 'This photo could not be prepared. Remove it and add it again.' };
const marked = p => ['sent', 'asked', 'unknown'].includes(p.state);
function setState(p, state, text = TELLS[state]) {
  p.state = state; const s = p.card.querySelector('.state'); s.className = 'state' + (state === 'sent' ? ' ok' : ['unknown', 'failed', 'broken'].includes(state) ? ' bad' : ''); s.textContent = text; updateSendbar();
}
function addCard(p) {
  p.canvas = el('canvas');
  const pic = el('button', { type: 'button', className: 'pic', title: 'Crop and adjust', onclick: () => openEditor(p) }, p.canvas); pic.setAttribute('aria-label', 'Crop and adjust ' + p.name);
  p.card = el('div', { className: 'item' }, pic, el('div', { className: 'name', textContent: p.name, title: p.name }), el('div', { className: 'state' }),
    el('div', { className: 'row' }, button('Crop & adjust', () => openEditor(p)), button('Remove', () => { const i = queue.indexOf(p); if (sending || i < 0) return; queue.splice(i, 1); p.card.remove(); updateSendbar(); })));
}
// However many times files are chosen or dropped: one line for the whole page, nothing of a file is read before its turn, and never more cards than the
// frame has places. Nothing is left out without a word: photos that find no room are counted in one message, and those that had a card keep it.
let leftOut = 0;
function leaveOut(n) { leftOut += n; notice(`There was no room in this list for ${plural(leftOut, 'photo')}. Send the photos that are ready, click "Clear list", then add the others again.`, true, { page: true }); }
function addFiles(files) {
  openTab('photos'); if (!loading) leftOut = 0; const room = Math.max(0, ROOM.photos - $('#queue').children.length);
  for (const f of files.slice(0, room)) {
    const wait = el('div', { className: 'item' }, el('div', { className: 'pic', textContent: 'Opening…' }), el('div', { className: 'name', textContent: f.name })); $('#queue').append(wait);
    loading++; line.run(() => addFile(f, wait));
  }
  if (files.length > room) leaveOut(files.length - room); updateSendbar();
}
async function addFile(f, wait) {
  try {
    if (!wait.isConnected) return;                         // "Clear list" was clicked meanwhile
    const p = await loadPhoto(f, jobs, queue); addCard(p); await draw(p); if (wait.isConnected) { queue.push(p); wait.replaceWith(p.card); }
  } catch (e) {
    console.warn(e); if (!wait.isConnected) return; if (e instanceof NoRoom) leaveOut(1);
    wait.replaceChildren(el('div', { className: 'pic', textContent: '😕' }), el('div', { className: 'name', textContent: f.name }), el('div', { className: 'state bad', textContent: e.message }), button('Remove', () => wait.remove()));
  } finally { loading--; updateSendbar(); }
}
$('#files').onchange = e => { addFiles([...e.target.files]); e.target.value = ''; };
$('#drop').onkeydown = e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); $('#files').click(); } };
let dragDepth = 0; const hasFiles = e => e.dataTransfer?.types.includes('Files');
addEventListener('dragenter', e => { if (hasFiles(e)) { dragDepth++; document.body.classList.add('dragging'); openTab('photos'); } });
addEventListener('dragleave', e => { if (hasFiles(e) && --dragDepth <= 0) { dragDepth = 0; document.body.classList.remove('dragging'); } });
addEventListener('dragover', e => { if (hasFiles(e)) e.preventDefault(); });
addEventListener('drop', e => { if (!hasFiles(e)) return; e.preventDefault(); dragDepth = 0; document.body.classList.remove('dragging'); addFiles([...e.dataTransfer.files]); });

const toSend = () => queue.filter(p => ['ready', 'failed', 'unknown'].includes(p.state));
function updateSendbar() {
  const n = toSend().length, wait = sending || loading > 0 || drawing > 0; $('#sendbar').hidden = $('#tab-photos').hidden || !(queue.length || loading);
  $('#send').disabled = wait || flashing || !n || (!!frame.client && !(frame.sure && works(frame.info))); $('#clear-queue').disabled = $('#queue').inert = sending; $('#look-all').disabled = wait; $$('[name=side]').forEach(r => { r.disabled = sending; });
  const all = queue.length > 0 && queue.every(p => p.state === 'sent'); $('#send').textContent = n ? `Send ${plural(n, 'photo')} to the frame` : all ? 'All sent' : 'Send to the frame';
  if (!sending) $('#send-text').textContent = loading ? 'Opening photos…' : drawing ? 'Preparing photos…' : n ? `${plural(n, 'photo')} ready` : all ? `All photos were sent to ${frame.sentTo || 'the frame'}.${complaints().length ? ' But the frame has a problem: see "On the frame".' : ''}` : '';
}
$('#clear-queue').onclick = () => { if (sending) return; queue.length = 0; $('#queue').replaceChildren(); updateSendbar(); };
const tickets = new Tickets(() => localStorage);
/** One click holds the list from here to the end, whatever the frame is asked before and after. Meanwhile nothing in it can be removed, changed or sent a
 *  second time, and no other job can get at the frame. What is sent is what was ready at the click, made for the side of the frame that is connected then. */
$('#send').onclick = guard(async () => {
  if (sending || ed.open) return; if (cur) ed.onclose(); if (loading || drawing) return;
  const list = toSend().map(p => ({ p })); sending = true; showStatus();
  try { if (frame.client || await connect()) await sendAll(frame.client, list); } finally { sending = false; $('#send-progress').hidden = true; showStatus(); }
});
const sameBytes = (a, b) => { if (a.length !== b.length) return false; for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false; return true; };
/** The same picture, to be hung the same way. The checksum only spares comparing: which side is up is not in it, and two pictures may have the same one. */
const same = (a, b) => a.crc === b.crc && a.turns === b.turns && sameBytes(a.picture, b.picture);
/** Is this picture on the frame, and will it hang there as it is meant to? Decided by the photos there and by nothing else: not by a number or a checksum that somebody has written down. there: the frame's list.
 *  -> the photo there; undefined: no; null: nobody can say now, because a photo cannot be read that could be it. It is not sent then, or there might be two, and it is not called sent. */
async function find(c, x, there) {
  let unknown = false;
  for (const y of there) {
    if (nameless(y)) { unknown = true; continue; } if (y.crc !== x.crc || y.turns !== x.turns) continue;
    const picture = await pictureOf(c, y, true); if (!picture) unknown = true; else if (sameBytes(picture, x.picture)) return y;
  }
  return unknown ? null : undefined;
}
const QUIT = new Error('Nothing was sent.');
async function sendAll(c, list) {
  const mac = frame.mac, name = who(), bar = $('#send-progress'), step = t => { $('#send-text').textContent = t; }, still = () => { if (!c || frame.client !== c) throw new Gone(); };
  const came = new Set(), there = [], rest = [], sent = [], old = new Map(), gone = new Map(); let had = 0, renamed = false, unclear = false, unheard = false, told = false, first = $('#show-new').checked, drawn = false, swap = false, error = null; run++;      // the marks are ours until the end
  const stored = (x, id) => { if (frame.mac !== mac) return; x.id = id; there.push(x); frame.sentTo = name; setState(x.p, 'sent'); };      // only for the frame that has answered: another one may be connected by now
  /** The photo is on the frame, and the frame has confirmed that. Only now the old one may go: the same picture, made for the other side. */
  const replace = async x => {
    for (const id of swap && x.id ? old.get(x) ?? [] : []) if (!gone.has(id)) {
      still(); pictures.delete(id); try { await c.remove(id); gone.set(id, x.id); } catch (e) { if (!(e instanceof FrameRefused)) throw e; error = new Error('The frame has not confirmed that an old photo is deleted. Please look at the page "On the frame".'); }
    }
  };
  const show = async id => { if (first) try { first = false; await c.show(id); drawn = true; } catch (e) { if (!(e instanceof FrameRefused)) throw e; error = new Error('The frame has not confirmed that it shows the new photo. Open "On the frame" and click "Show now".'); } };
  try {
    // First of all what was left open: it may have taken the last free place, and nobody has heard which number the frame has given to it.
    still(); step('Asking the frame…');
    for (const t of tickets.of(mac)) try { const id = await c.arrived(t); if (id) came.add(id); tickets.drop(mac, t); } catch (e) { if (!(e instanceof FrameRefused) || e.status !== S.STORE) throw e; }
    const i = await sure(c); if (!takes(i)) throw QUIT;
    // A picture that is on the frame already is not stored again, whoever has sent it and whenever that was.
    const now = await c.list(), { newest, most, agree } = sidesOn(now), set = wish || own() || usual, before = wish && noted() !== wish && noted();
    // Made for the wrong side they would hang there upside down, and here nobody would see that. Who has chosen just now is not asked again.
    if ((newest || before) && picked !== mac && list.some(x => x.p.turns & 1)) {
      const mixed = newest && !own() && !agree, against = newest && set && set !== newest; if (mixed || against || before) {
        const up = n => `${SIDES[n]} side`, first = mixed ? most : against ? newest : before, says = mixed ? `Some upright photos on ${name} were made for a frame with its right side up, and some for one with its left side up.`
          : against ? `The newest upright photo on ${name} was made for a frame with its ${up(newest)} up. On this computer, the ${up(set)} is chosen.` : `On this computer, the ${up(before)} was chosen for ${name}, and after that the ${up(wish)} while no frame was connected.`;
        const yes = await askFor(() => frame.client === c && c, 'Which side of the frame is up?', `${says} Which side is up when this frame stands on its short side?`, `The ${up(first)}`, `The ${up(4 - first)}`);
        still(); if (yes === null) throw QUIT; choose(yes ? first : 4 - first);
      } else turnTo(newest);
    }
    // Only now it is certain which way round each picture has to lie: the frame may have been connected after the click, and it may stand on another side than the one for which the cards were made.
    for (const x of list) Object.assign(x, { picture: x.p.frame, crc: x.p.crc, turns: x.p.turns });
    for (const x of list) {
      const y = await find(c, x, now); still(); if (y === undefined) { rest.push(x); continue; } if (!y) { setState(x.p, 'unknown'); continue; }
      stored(x, y.id); had++; renamed ||= y.title !== clipText(x.p.name, 63); if (came.delete(y.id)) await show(y.id);
    }
    had += now.filter(y => came.has(y.id)).length;            // those that are not in this list any more
    const need = rest.filter((x, k) => !rest.slice(0, k).some(y => same(x, y))).length; told = need > i.free; if (told) throw new Error(`There is room for ${plural(i.free, 'more photo')} on the frame, and you want to send ${need}. Delete some photos on the frame, or remove some here.${now.some(onHead) ? ' Upright photos that stand on their heads are marked there.' : ''}`);
    // The same picture may be there for the other side: then there would be two that look the same here, and one of them stands on its head.
    for (const x of [...there, ...rest]) if (x.turns & 1) {
      const picture = turnOver(x.picture), other = { picture, crc: crc32(picture), turns: 4 - x.turns }, ids = [];
      for (let l = now, y; (y = await find(c, other, l)); l = l.filter(z => z !== y)) ids.push(y.id); still(); if (ids.length) old.set(x, ids);
    }
    if (old.size) {
      const ids = [...old.values()], n = new Set(ids.map(l => l[0])).size, all = new Set(ids.flat()).size, one = n === 1; swap = await askFor(() => frame.client === c && c, one ? 'Replace the old one?' : 'Replace the old ones?',
        `${one ? 'One of these photos is' : `${n} of these photos are`} on ${name} already, but the other way up${all > n ? `, in ${all} copies` : ''}. If you replace ${one ? 'it, the' : 'them, each'} new one is stored first. Then ${all > n ? 'all old copies of it are' : 'the old one is'} deleted, and the new one takes its place in the order.`, 'Replace', 'Keep both');
      still(); if (swap === null) throw QUIT; for (const x of [...there]) await replace(x);
    }
    bar.value = 0; bar.hidden = !rest.length;
    for (const [k, x] of rest.entries()) {
      const { p, picture, crc, turns } = x, t = Object.assign(c.ticket(), { crc, turns }); let id;
      // The last look, and nothing waits between it and the first byte.
      still(); if (!queue.includes(p) || p.frame !== picture) continue; const twin = there.find(y => same(x, y)); if (twin) { stored(x, twin.id); had++; continue; }
      tickets.keep(mac, t); step(`Sending photo ${k + 1} of ${rest.length} to ${name}…`); setState(p, 'sending');
      try { id = await c.upload(picture, { title: p.name, taken: p.taken, turns, ticket: t }, f => { bar.value = (k + f) / rest.length; }); tickets.drop(mac, t); if (frame.mac === mac) pictures.set(id, { crc, from: c, frame: picture }); stored(x, id); sent.push(x); } catch (e) {
        if (!t.sent) tickets.drop(mac, t); unheard = t.sent; unclear = t.sent && e instanceof FrameRefused && e.status === S.STORE; setState(p, 'failed', t.sent ? 'No clear answer yet. Click "Send" again: if it has arrived, it is not stored twice.' : undefined); throw e;
      }
      still(); await show(id); await replace(x);
    }
    if (gone.size) {      // new ones come last on the frame. These go where the old ones were
      const is = (await c.list()).map(y => y.id), want = [...new Set([...now.map(y => gone.get(y.id) ?? y.id), ...is])].filter(id => is.includes(id)); still();
      if (want.join() !== is.join()) try { await c.reorder(want); } catch (e) { if (!(e instanceof FrameRefused)) throw e; error = new Error('The frame has not confirmed the new order. The page shows how it is now.'); }
    }
  } catch (e) { console.warn(e); error = e; if (frame.client === c) doubt(); }
  // What is said at the end includes how the frame is now, and what is on it: a success is none if it has something to complain about, or does not list what it has just stored.
  let self = false; if (c && frame.client === c) try { await look(c, true); } catch (e) { self = !error; error ??= e; }      // all of it is there, and only the question how the frame is now got no answer
  const were = (n, what) => `${plural(n, 'photo')} ${n === 1 ? 'was' : 'were'} ${what}`, state = (l, what) => l.filter(x => x.p.state === what).length, ok = state(sent, 'sent'), lost = state(there, 'unknown'), asks = works(frame.info) && (unclear || state(list, 'unknown') > lost);
  if (state(there, 'ready')) error ??= new Error('The frame does not list all of them. What is not marked as sent here has to be sent again.');
  // Nothing is left out without a word: what was to be sent, and is neither on the frame nor in doubt, is counted here, whatever has kept it back.
  const left = told ? 0 : list.filter(x => !there.includes(x) && ['ready', 'failed'].includes(x.p.state)).length - (unheard ? 1 : 0), none = left === list.length || (error === QUIT && !left); if (left) error ??= new Error('They were changed meanwhile. Please click "Send" again.');
  const good = [ok && (complaints().length ? were(ok, 'sent.') : `${plural(ok, 'photo')} sent and checked.`), had && were(had, 'on the frame already.'), gone.size && (gone.size === 1 ? 'The old one is deleted.' : `The ${gone.size} old ones are deleted.`), renamed && 'The title there stays as it was: to change it, delete the photo on the frame and send it again.', drawn && ok + had && 'The frame needs about 20 seconds to draw the new photo.'].filter(Boolean);
  const link = error && offline(error) ? plain(error) : '', bad = [none ? QUIT.message : left && were(left, 'not sent.'), unheard && !asks && 'For 1 photo there is no clear answer yet. Click "Send" again: if it has arrived, it is not stored twice.', lost && were(lost, `stored, but the frame cannot say now whether ${lost === 1 ? 'it is' : 'they are'} still there.`), asks && UNSURE, error && error !== QUIT && !link && !(asks && unclear) && plain(error)].filter(Boolean);
  notice([...good, ...bad].join(' '), bad.length > 0, { link, page: none && bad.length === 1 && !good.length, self });
}
addEventListener('beforeunload', e => { if ((sending && frame.client) || flashing || tickets.loose) e.preventDefault(); });

// ---------- editor ----------
const ed = $('#editor'), pv = $('#preview'); let cur, raf = 0;
const MAXZOOM = 6;
$('#method').append(...Object.entries(METHODS).map(([value, textContent]) => el('option', { value, textContent })));
$('#border').append(...BORDERS.map(([name, ink]) => { const b = button('', () => { cur.border = ink; edited(); }, { className: 'swatch', title: name }); b.setAttribute('aria-label', name); b.dataset.ink = ink; b.style.background = ['#121412', '#fff', '#caae3e', '#a43f37'][ink]; return b; }));
/** It opens at once with the picture as it is. What changes need is unpacked next in the line; changes made before that are drawn then. */
function openEditor(p) {
  if (sending || !queue.includes(p)) return; const old = cur; cur = p; if (old && old !== p) putAway(old);
  $('#title').value = p.name; edited(false); if (!ed.open) ed.showModal();
  line.run(async () => { if (cur === p) await thaw(p); if (cur !== p) freeze(p); }, true).then(() => { if (cur === p) edited(false); }, e => { console.warn(e); if (cur === p) ed.close(); notice(plain(e), true, { page: true }); });
}
/** The last change may still wait for the next screen refresh, or for the unpacked photo. */
function putAway(p) { cancelAnimationFrame(raf); if (p.src && p.stale) redraw(p); freeze(p); if (p.stale) redrawAll([p]); }
ed.onclose = () => { const p = cur; cur = undefined; if (p) putAway(p); };
function edited(changed = true) {
  const p = cur, fit = p.crop.fit;
  $$('[data-shape]').forEach(b => b.setAttribute('aria-pressed', b.dataset.shape === p.shape)); $$('[data-fit]').forEach(b => b.setAttribute('aria-pressed', !!+b.dataset.fit === fit));
  $$('.swatch').forEach(b => b.setAttribute('aria-pressed', +b.dataset.ink === p.border)); $$('[data-look]').forEach(i => { i.value = p.look[i.dataset.look]; }); $('#method').value = p.look.method;
  $('#border').hidden = !fit; $('#zoom-row').hidden = fit; $('#zoom').value = Math.log(p.crop.zoom) / Math.log(MAXZOOM); pv.classList.toggle('fit', fit);
  const i = queue.indexOf(p); $('#prev').disabled = i <= 0; $('#next').disabled = i >= queue.length - 1;
  if (changed) p.stale = true;
  cancelAnimationFrame(raf); raf = requestAnimationFrame(() => { if (p.src && p.stale) redraw(p); paint(pv, p.frame, p.turns); drawCase(pv); pv.style.width = pv.width < pv.height ? '450px' : '640px'; });
}
const moveCrop = c => { cur.crop = settle(...photoSize(cur), ...frameSize(cur), c); edited(); };
$$('[data-shape]').forEach(b => { b.onclick = () => { if (cur.shape === b.dataset.shape) return; cur.shape = b.dataset.shape; const fit = cur.crop.fit; recrop(cur); cur.crop.fit = fit; edited(); }; });
$$('[data-fit]').forEach(b => { b.onclick = () => { recrop(cur); cur.crop.fit = !!+b.dataset.fit; if (cur.crop.fit) { cur.crop.cx = cur.crop.cy = 0.5; } edited(); }; });
$('#rotate').onclick = () => { rotate(cur); edited(); }; $('#auto').onclick = () => { recrop(cur); edited(); };
$('#zoom').oninput = e => moveCrop({ ...cur.crop, zoom: MAXZOOM ** +e.target.value });
$$('[data-look]').forEach(i => { i.oninput = () => { cur.look[i.dataset.look] = +i.value; edited(); }; }); $('#method').onchange = e => { cur.look.method = e.target.value; edited(); };
$('#look-reset').onclick = () => { cur.look = { ...LOOK }; edited(); };
$('#look-all').onclick = async () => { const others = queue.filter(p => p !== cur); for (const p of others) p.look = { ...cur.look }; await redrawAll(others); $('#look-all').textContent = '✓ Done'; setTimeout(() => { $('#look-all').textContent = 'Same look for all photos'; }, 1500); };
$('#title').oninput = e => { cur.name = e.target.value; const n = cur.card.querySelector('.name'); n.textContent = n.title = cur.name; if (marked(cur)) setState(cur, 'ready'); };
$('#prev').onclick = () => openEditor(queue[queue.indexOf(cur) - 1]); $('#next').onclick = () => openEditor(queue[queue.indexOf(cur) + 1]); $('#done').onclick = () => ed.close();
let drag;
pv.onpointerdown = e => { if (cur.crop.fit) return; pv.setPointerCapture(e.pointerId); drag = { x: e.clientX, y: e.clientY }; };
pv.onpointermove = e => { if (!drag) return; pan(e.clientX - drag.x, e.clientY - drag.y); drag = { x: e.clientX, y: e.clientY }; };
pv.onpointerup = pv.onpointercancel = () => { drag = null; };
function pan(dx, dy) { if (cur.crop.fit) return; const [iw, ih] = photoSize(cur), r = cropRect(iw, ih, ...frameSize(cur), cur.crop), k = r.w / pv.getBoundingClientRect().width; moveCrop({ ...cur.crop, cx: cur.crop.cx - dx * k / iw, cy: cur.crop.cy - dy * k / ih }); }
pv.addEventListener('wheel', e => {
  e.preventDefault(); if (cur.crop.fit) return;
  const [iw, ih] = photoSize(cur), f = frameSize(cur), b = pv.getBoundingClientRect(), u = (e.clientX - b.left) / b.width - 0.5, v = (e.clientY - b.top) / b.height - 0.5, r = cropRect(iw, ih, ...f, cur.crop);
  const zoom = Math.min(MAXZOOM, Math.max(1, cur.crop.zoom * Math.exp(-Math.sign(e.deltaY) * Math.min(100, Math.abs(e.deltaY)) * 0.0015))), k = cur.crop.zoom / zoom;   // the point under the mouse stays put
  moveCrop({ ...cur.crop, zoom, cx: cur.crop.cx + u * r.w * (1 - k) / iw, cy: cur.crop.cy + v * r.h * (1 - k) / ih });
}, { passive: false });
pv.onkeydown = e => { const d = { ArrowLeft: [20, 0], ArrowRight: [-20, 0], ArrowUp: [0, 20], ArrowDown: [0, -20] }[e.key]; if (d) { e.preventDefault(); pan(...d); } };

// ---------- the frame ----------
// One connection to one frame. `client` is a new object for every connection, so it also serves as its name: whoever asked a
// question or started a job compares it before acting. `sure`: nothing has been tried on the frame since its last answer (`info`) of which nobody knows whether it has happened. While that is not so,
// nothing of what it said before is shown.
const frame = { link: null, client: null, info: null, sure: false, mac: null, clock: false, sentTo: '' }, pictures = new Map(); let photos = [], connecting = null, flashing = false;
const serial = navigator.serial; $('#unsupported').hidden = !!serial;
/** Frames that somebody has connected here with a click. Only those are connected by themselves later. */
const known = { all: () => store.get('frames', '').split(',').filter(Boolean), has: m => known.all().includes(m), add: m => { if (!known.has(m)) store.set('frames', [...known.all(), m].slice(-50).join()); } };
/** The names the owner gave, so that a question can name a frame that is just starting or waiting in its loader. */
const names = byFrame('names');
const called = mac => { const n = names.get(mac); return typeof n === 'string' && n ? `"${n}" (${mac})` : mac; };
const who = (i = frame.info) => (i ? `${i.name ? `"${i.name}"` : 'the frame'} (${i.mac})` : 'the frame');
/** Whatever the frame says about itself comes in here, from any command, and nowhere else: the status, the form, the messages and what is offered follow from it. */
function learn(c, i) {
  if (!c || frame.client !== c) throw new Gone(); const sick = x => [x?.unreadable, x?.damaged, x?.blocked, x?.store].join(), was = frame.info; frame.info = i; frame.sure = true;
  if (sick(was) !== sick(i)) for (const x of pictures.values()) x.from = null;      // what could be read before is no proof any more
  if (knows(i)) names.set(i.mac, i.name); showStatus(); answers(c); if (outdated) { outdated = false; notice([said?.text, 'The settings of the frame have changed since you typed yours, which were not saved. The page shows what the frame has now.'].filter(Boolean).join(' '), true); } showNotice(); decide(i); return i;
}
/** Something was tried on the frame, and nobody knows whether it has happened: until its next answer nothing of what it said before is shown. */
function doubt() { frame.sure = false; showStatus(); refresh(); }
/** Ask the frame on this connection how it is, also right before something that cannot be undone. An answer that makes no sense, or that comes from another
 *  frame or another program than before, ends the connection. `answer`: of a command that answers with the same. */
async function sure(c, answer = c?.info()) {
  try { return learn(c, await answer); } catch (e) { if (e instanceof BadAnswer && frame.client === c) await drop(); throw e; }
}
let reserved = null;      // while this frame starts again after an update, no other one may connect
function showStatus() {
  const i = frame.info, on = !!frame.client, now = on && frame.sure, ok = now && works(i), free = !sending && !flashing; $('#dot').className = on ? (!now || i.battery_low || troubles(i).length ? 'low' : 'on') : '';
  $('#status-text').textContent = !on ? (connecting ? 'Connecting…' : 'Not connected') : !now ? 'Waiting for the answer of the frame…'
    : `${i.name || 'Frame'} · ${i.battery_mv < 0 ? '' : `battery ${i.battery_pct} % · `}${i.safe_mode ? 'safe mode' : i.lost ? 'the list of photos cannot be read' : i.store === 'error' ? 'photos cannot be read' : i.store === 'new' ? 'getting ready' : plural(i.photos, 'photo')}`;
  $('#status').title = on ? 'Address of this frame: ' + i.mac : ''; $('#frame-id').textContent = on ? `Address of this frame: ${i.mac}` : ''; $('#connect').hidden = on || !!connecting || !serial;
  $('#frame-title').textContent = ok ? `On the frame: ${plural(i.photos, 'photo')}, room for ${i.free} more` : 'On the frame'; $('#gallery').inert = !free; $('#show-next').disabled = !(ok && free && (i.photos || i.replacing));
  // Also when the list is empty: that alone does not mean that nothing is left in the memory.
  $('#clear').disabled = !(now && free && clears(i));
  $('#notes').replaceChildren(...(ok ? [low(i), ghost(i), leftover(i)] : []).filter(Boolean).map(t => para(t)));
  $('#next-change').textContent = now && i.next_change_s >= 0 ? `Next change: ${new Date(Math.round(Date.now() / 60000 + i.next_change_s / 60) * 60000).toLocaleString([], { weekday: 'long', hour: '2-digit', minute: '2-digit' })}.` : '';
  fillSettings(); showSoftware(); updateSendbar();
}
const live = () => { if (!frame.client) throw new Gone(); return frame.client; };
/** Ask the frame how it is and what is on it, and show that. mine: the marks in our list may be changed although photos are being sent, see sendAll(). */
async function look(c, mine) { await sure(c); await read(mine); if (frame.client !== c) throw new Gone(); }
/** Something on the frame is to be changed. Whatever comes of it, the frame is asked afterwards, and what it says then is shown: the settings, the photos, their order. If it has not confirmed the change, for whatever reason, nobody
 *  knows whether it has happened, also when it says that it has failed. So nothing is concluded. The message says that it was not confirmed, and the page shows how it is; if the frame cannot be asked now, as soon as it answers again.
 *  If it has confirmed the change, and only cannot be asked afterwards, that is said, so that nobody does it a second time.
 *  what: of which it has not confirmed anything; now: where to look, or a function (what helps if it happens again) that says what is so now, and what to do; self: nobody has clicked anything. -> has the frame confirmed it, and is it known how it is now? If not, a message says so already */
const change = (...a) => { const run = changed(...a); changing = run.catch(() => {}); return run; }; let changing = Promise.resolve();
async function changed(c, what, act, { now = 'The page shows how it is now.', self = false } = {}) {
  const mac = frame.mac, not = `The frame has not confirmed ${what}.`; let error = null, asked = null;
  try { await act(); } catch (e) { console.warn(e); error = e; if (frame.client === c) doubt(); }
  try { await look(c); } catch (e) { asked = error && offline(error) && !(error instanceof NoAnswer) ? error : e; }
  if (!error && !asked) { if (said?.what === what) { said = null; showNotice(); } return true; }
  if (!error) {
    if (frame.client === c) doubt(); if (self) { tellSelf(asked); return false; } console.warn(asked); const done = `The frame has confirmed ${what}.`;
    notice(done, false, offline(asked) ? { link: plain(asked), of: mac, then: `${done} The page shows how it is now.`, what } : { what }); return false;
  }
  const why = error.why ?? (error instanceof NoAnswer ? 'It did not answer for a moment.' : !(error instanceof FrameRefused) ? '' : { [S.FLASH]: 'It had a problem with its memory.', [S.STATE]: 'It was busy: please try again in a few seconds.', [S.STORE]: '', [S.SAFE_MODE]: '' }[error.status] ?? `It says: ${error.message}.`);
  // What helps when its memory takes nothing: a new start, for then the frame looks at every place again. Before version 1.5 it took no settings after that until it had slept and woken up four times, which is about three hours
  const again = () => (error.status !== S.FLASH ? '' : frame.info?.settings_places === undefined ? 'If this happens again, unplug the frame, leave it alone until tomorrow, and try once more.' : 'If this happens again, unplug the frame, wait a minute, plug it in again, press its button once, and try once more.');
  // Only the answer that comes after it says what is in force. That may be the first one of the next connection
  const then = () => [not, why, typeof now === 'function' ? now(again()) : [now, again()]].flat().filter(Boolean).join(' ');
  if (asked) notice(not, true, { link: plain(asked), of: mac, then, what }); else notice(then(), true, { what }); return false;
}
/** Another frame than last time: nothing remembered about the old one may be shown for the new one. The same one: whether what was sent is still there, only it can say. */
function meet(mac) {
  const other = frame.mac !== mac; frame.mac = mac; if (!other) { for (const p of queue) if (p.state === 'sent') setState(p, 'asked'); return; }
  forget(); photos = []; pictures.clear(); frame.sentTo = ''; for (const p of queue) if (marked(p) || p.state === 'failed') setState(p, 'ready');
  turnTo(wish || own() || usual || 1);
}
/** The frame refuses a time (status 1) that cannot be: a computer that has lost it says 1970 or the like. */
const CLOCK = () => `The clock of this computer says ${new Date().toLocaleString([], { dateStyle: 'long', timeStyle: 'short' })}. Please set its date, time and time zone right, then unplug the frame and connect it again.`;
/** Give the frame the time and the coming clock changes. It takes them when its software has proven itself and its settings are known; until then, and when no answer came, it is tried again now and then. */
async function setClock(c) {
  const i = frame.info; if (frame.clock || !frame.sure || i.safe_mode || !settled(i) || !knows(i)) return true;
  return change(c, 'the time of this computer', async () => { try { await c.setTime(); frame.clock = true; } catch (e) { frame.clock = e instanceof FrameRefused && e.status !== S.STATE; if (e.status === 1) e.why = CLOCK(); if (!(e instanceof FrameRefused) || frame.clock) throw e; } },
    { now: 'A daily change may come at another time: "Next change" on the Settings page is what the frame has planned now.', self: true });
}
/** expect: only this frame is acceptable. quiet: nobody has clicked, so only a frame that was connected here before. */
async function attach(port, { quiet = false, expect = reserved } = {}) {
  if (reserved && expect !== reserved) return false;
  if (connecting || frame.client || flashing) return !!frame.client && (!expect || frame.info.mac === expect);
  const talk = async () => {
    const link = new SerialLink(port, lost); let client;
    try { client = await link.open(); } catch (e) { throw Object.assign(new Error(/already open|Failed to open/i.test(e.message) ? 'The frame is in use by another window or program. Close it and try again.' : e.message), { shut: true }); }
    try {
      let info = await client.hello(6000);
      if (expect && info.mac !== expect) throw new Error(`This is a different frame (${info.mac}), not ${expect}. It was left alone.`);
      if (quiet && !expect && !known.has(info.mac)) throw new Error('A frame that was not connected here before. Click "Connect frame" to use it.');
      for (let i = 0; info.update === 'trial' && !info.safe_mode && i < 15; i++) { await sleep(1000); info = await client.info(); }     // new software is still checking itself
      if (info.held) await release(client);                          // for a page that is not there any more
      meet(info.mac); known.add(info.mac); waiting.set(info.mac, false); Object.assign(frame, { link, client, clock: false }); refresh(); learn(client, info);      // refresh(): nothing is asked yet, but the gallery wants no frame any more
    } catch (e) { await link.close(); if (frame.link === link) off(); throw e; }
    await setClock(client); return frame.client === client;      // that it is connected does not hang on this
  };
  connecting = (async () => { try { return await talk(); } catch (e) { if (!(e instanceof NoAnswer)) throw e; if (quiet && !waiting.all().length) throw new Error(SILENT); await wake(port, quiet); await sleep(3500); return await talk().catch(e => { throw e instanceof NoAnswer ? new Error(SILENT) : e instanceof Gone || e.shut ? new Error(STARTS) : e; }); } })();
  showStatus();
  try { return await connecting; } catch (e) { console.warn(e); failure = e; if (!quiet) notice('', false, { link: plain(e), of: e.waits }); return false; } finally { connecting = null; showStatus(); showNotice(); refresh(); if (frame.client) arrived?.(); }
}
const SILENT = `The frame does not answer. Unplug it, plug it in again and press its button once. If Shoebox was never installed on it, or its installation was not finished, open ${INSTALLER}`;
/** One that is in its loader because of its button comes out of it only by its watchdog, 5 s after it was told to (flasher.js, finish), and the port goes for a moment then. attach() does the rest when it is back. */
const STARTS = 'The frame is just starting. This page connects to it by itself. If nothing happens within ten seconds, press the button on the frame once, and click "Connect frame".';
/** A frame that does not answer may be waiting in its loader. That is only asked, nothing is reset for it. One that says there that it waits has no picture to finish, so it is told to start: an update from here has left it there, or its button was held
 *  down while it was plugged in. Or a job of the installer page was cut off: then something can start all the same, at every step of it, and that page goes on from there. By itself this page only does that for a frame that it has left there. */
async function wake(port, quiet) {
  const f = new Flasher(port, pkg, t => console.debug(t)); let mac; try { ({ mac } = await f.open({})); } catch (e) { console.warn(e); throw new Error(SILENT); }
  if (quiet && !waiting.all().includes(mac)) { await f.leave(); throw new Error(`The frame ${called(mac)} is waiting for a computer. Click "Connect frame", and this page lets it start.`); }
  if (!quiet) known.add(mac);         // somebody has just clicked for this one
  if (!await f.finish() && f.waiting) { waiting.set(mac, true); throw Object.assign(new Error('The frame could not be told to start.'), { waits: mac }); }
}
/** The connection is over. Nothing of what the frame has said is shown any more. What was marked as sent was sent: whether it is still there is asked with the next connection. */
function off() { const l = frame.link; frame.link = frame.client = null; frame.sure = false; askEnd?.(); for (const p of queue) if (p.state === 'asked') setState(p, 'sent'); showStatus(); showNotice(); refresh(); return l; }
function lost(link) { if (frame.link !== link) return; off(); if (!flashing) tell(new Gone()); }
async function drop() { await off()?.close(); }
/** Somebody goes on in the installer page. It needs the frame, and only one page can have it. */
function letGo() { if (frame.client && !sending && !flashing) drop(); }
let failure = null;       // why the last attempt to connect did not work
let clicks = 0;           // that want a frame. Before the list is opened the page may try for some seconds by itself; if there was another click meanwhile, only the last one opens it
let arrived = null;       // a frame has been connected by itself: nobody has to choose one in the open window any more
/** Ask for the frame in the browser's own list. Must follow a click. -> the port; true: a frame was connected by itself meanwhile; null: given up. While the browser's list is open somebody is choosing there: the window stays, and what is chosen counts. */
async function choosePort(more = '') {
  const d = $('#help'); if (d.open) return null; $('#help-more').textContent = more; d.returnValue = '';
  return new Promise((res, rej) => {
    let port = null, open = true, lists = 0; const close = p => { if (open) { open = false; port = p; d.close(); } }; d.onclose = () => { open = false; arrived = null; res(port); }; $('#help-cancel').onclick = () => close(null); arrived = () => { if (!lists) close(true); };
    $('#help-go').onclick = async () => {
      lists++; try { close(await serial.requestPort({ filters: USB_FILTER })); } catch (e) {
        lists--; if (!open) return; if (e.name !== 'NotFoundError') { rej(e); close(null); } else if (frame.client) close(true); else $('#help-more').textContent = 'Nothing chosen. If the list was empty, press the button on the frame once and try again. Some USB cables only charge: try another one. If no list has opened at all, this browser may not be allowed to use USB devices, as on some computers of a school or a company: take another computer.';
      }
    };
    d.showModal();
  });
}
async function connect() {
  if (reserved || flashing) { notice('The frame is busy with its software. Please wait a moment.'); return false; }
  if (!serial) { notice('Please open this page in Chrome or Edge to connect the frame.', true); return false; }
  const n = ++clicks; if (connecting && await connecting.catch(() => false)) return true;
  const ports = await serial.getPorts(); if (ports.length === 1 && await attach(ports[0], { quiet: true })) return true;
  if (n !== clicks) return false; const port = await choosePort(); if (!port) return false; if (connecting) await connecting.catch(() => {});
  if (port === true || frame.link?.port === port) return !!frame.client; await drop(); return attach(port);      // another one may have been connected by itself while somebody was choosing this one
}
$('#connect').onclick = guard(connect);
// By itself only a page that somebody looks at: behind another one it may be the installer that works with the frame.
serial?.addEventListener('connect', async e => { await sleep(400); if (!flashing && !document.hidden) attach(e.target, { quiet: true }); });
serial?.getPorts().then(p => { if (p.length === 1) attach(p[0], { quiet: true }); });
/** What the gallery and the marks follow from. shows: what they were made from last (read() below), null: they are not complete. If the frame says something else, whoever has asked it, they are made anew. */
let shows = ''; const seen = i => [i.shown, i.photos, i.busy, i.pending, i.store, i.lost, i.replacing, i.unreadable, i.damaged, i.blocked, i.records, !i.erasing, !i.foreign].join();
setInterval(async () => {
  const c = frame.client; if (!c || sending || flashing || document.hidden) return;
  try { if (seen(await sure(c)) !== shows) refresh(); await setClock(c); } catch (e) { if (e instanceof BadAnswer) tell(e); }          // no answer: perhaps next time
}, 5000);

// ---------- photos on the frame ----------
let run = 0;
/** What is on the frame, asked anew: the cards, the marks in our own list, and then the pictures. A later call ends an earlier one. -> as soon as cards and marks are right */
async function read(mine) {
  const c = frame.client, me = ++run, box = $('#gallery'), old = () => me !== run || frame.client !== c, say = t => { photos = []; box.replaceChildren(para(t)); }; shows = c && frame.sure ? seen(frame.info) : '';
  if (!c) return say('Connect the frame to see its photos.'); if (!frame.sure) return say('Reading the photos from the frame…');      // that comes with its next answer
  if (!works(frame.info)) { for (const p of queue) if (marked(p)) setState(p, 'unknown'); return say(frame.info.lost ? 'The list of photos on the frame is damaged or cannot be read now.' : frame.info.store === 'new' ? 'The frame is getting ready for its first photos.' : 'The photos on the frame cannot be read at the moment.'); }
  const shown = !$('#tab-frame').hidden, marks = (mine || !sending) && queue.filter(marked); if (!marks && queue.some(marked)) shows = null;      // they belong to "Send" now, and are looked at after it, whatever becomes of it
  if (!shown && !marks.length && !wish && (own() || $('#tab-settings').hidden)) return;
  if (!box.querySelector('.item')) say('Reading the photos from the frame…');
  try {
    const list = await c.list(); if (old()) return; const { newest, agree } = sidesOn(list); if (wish) { if ([0, wish].includes(noted()) && (!newest || (agree && newest === wish))) { sides.set(frame.mac, wish); wish = 0; } } else if (agree && !own() && !sending) turnTo(newest);
    if (shown) {
      photos = list;
      // An empty list is one thing, an empty memory another: only the frame can say that.
      if (!list.length) say(clean(frame.info) ? 'There are no photos on the frame, and no picture is left in the part of its memory that Shoebox uses.' : 'There are no photos in the list of the frame.'); else box.replaceChildren(...list.map(card));
    }
    for (const p of marks || []) {                         // does "sent" still hold? Decided as before sending
      const { state, frame: picture } = p; if (!marked(p)) continue; const y = await find(c, { picture, crc: p.crc, turns: p.turns }, list); if (old()) return;
      if (p.state === state && p.frame === picture) setState(p, y ? 'sent' : y === null ? 'unknown' : 'ready');
    }
    if (shown) paintAll(c, list, old);
  } catch (e) { if (old()) return; shows = null; if (shown || marks.length) throw e; }      // with the next answer of the frame it begins again. For the side alone nobody has to be told
}
/** The same when nobody waits for it. */
function refresh() { const c = frame.client; read().catch(e => { if (frame.client === c) tellSelf(e); }); }
async function paintAll(c, list, old) {
  try {
    for (const p of list) {
      const have = await pictureOf(c, p); if (old()) return; if (have) paint(p.canvas, have, p.turns); else p.card.querySelector('.row button').disabled = true;
      if (!have && frame.info.blocked !== p.id) { const s = p.card.querySelector('.state'); s.className = 'state bad'; s.textContent = 'This photo is damaged. Delete it and send it again.'; }
      if (!have || !onHead(p)) continue; const picture = turnOver(have), right = await find(c, { picture, crc: crc32(picture), turns: own() }, list); if (old()) return;
      if (right) p.card.querySelector('.head').textContent = `${HEAD} The right one is on the frame too: delete this one here.`;
    }
  } catch (e) { if (!old()) { shows = null; tellSelf(e); } }
}
/** The picture of a photo on the frame, or null if it is damaged there: also the second time it did not come out as it was stored. One that was sent from here, or
 *  read before, is good enough to look at, unless the frame says that it cannot read some. `now`: it must have been there on this connection, and a damaged one is tried again. */
async function pictureOf(c, p, now = false) {
  if (nameless(p)) return null; const i = frame.info; let have = pictures.get(p.id); if (have?.crc === p.crc && (have.from === c ? have.frame || !now : !now && have.frame && !i.unreadable && !i.damaged && !i.blocked)) return have.frame;
  have = { crc: p.crc, from: c, frame: null };
  for (let tries = 0; tries < 2 && !have.frame; tries++) try { const f = await c.read(p.id); if (crc32(f) === p.crc) have.frame = f; } catch (e) { if (!(e instanceof FrameRefused) || e.status === S.STORE) throw e; }
  if (frame.client === c) pictures.set(p.id, have); return have.frame;
}
const HEAD = 'Stands on its head, if the setting for upright photos is right.';
function card(p, i) {
  const c = frame.client, on = frame.info.shown === p.id, busy = frame.info.pending === p.id, blocks = frame.info.blocked === p.id, name = p.title || 'Photo'; p.canvas = el('canvas', { width: 400, height: 300 });
  const text = blocks ? `Photo ${i + 1} of ${photos.length}. The frame cannot read it now, and waits with the next photo because of it. Delete it here. If you want to keep it, send it again after that.` : busy ? (frame.info.busy ? 'Being drawn now…' : 'Comes next…') : on ? 'On the screen now' : p.taken ? new Date(p.taken * 1000).toLocaleDateString([], { year: 'numeric', month: 'long', day: 'numeric' }) : '';
  const e = el('div', { className: 'item' + (on ? ' showing' : ''), draggable: true }, el('div', { className: 'pic' }, p.canvas), el('div', { className: 'name', textContent: name, title: p.title }), el('div', { className: 'state' + (blocks ? ' bad' : on ? ' ok' : ''), textContent: text }), ...(onHead(p) ? [el('div', { className: 'state bad head', textContent: `${HEAD} Send it again to replace it.` })] : []),
    el('div', { className: 'row' }, button('Show now', guard(async () => { if (await change(c, 'that it shows this photo', () => c.show(p.id))) notice('The frame needs about 20 seconds to draw the photo.'); }), { disabled: on && !busy }),
      button('◀', () => move(p.id, -1), { disabled: i === 0, title: 'Earlier' }), button('▶', () => move(p.id, 1), { disabled: i === photos.length - 1, title: 'Later' }),
      button('Delete', guard(async () => {
        if (!await askFor(() => frame.client === c && c, 'Delete this photo?', `"${name}" will be deleted from ${who()}: out of its memory, and off its screen, if it is shown there, when the next picture is drawn. The original on your computer stays.`, 'Delete')) return;
        await sure(c); pictures.delete(p.id); await change(c, 'that the photo is deleted', () => c.remove(p.id));
      }), { className: 'danger' })));
  e.ondragstart = x => { x.dataTransfer.setData('text/x-photo', p.id); x.dataTransfer.effectAllowed = 'move'; };
  e.ondragover = x => { if (x.dataTransfer.types.includes('text/x-photo')) { x.preventDefault(); e.classList.add('over'); } }; e.ondragleave = () => e.classList.remove('over');
  e.ondrop = x => { const from = x.dataTransfer.getData('text/x-photo'); if (from !== '') { x.preventDefault(); move(+from, 0, p.id); } };
  return p.card = e;
}
/** The photo `id` some places on, or to the place of the photo `onto`. By their numbers: the page may still show an order that is over. Here every click counts: one that comes
 *  before the last one has ended is done after it, if it is still the same connection. */
let moves = Promise.resolve(); const moveOne = guard(async (c, id, by, onto) => {
  if (!c || frame.client !== c) return; const now = [...photos], at = n => now.findIndex(p => p.id === n), from = at(id), to = at(onto) + by; if (from < 0 || to < 0 || to >= now.length || from === to) return;
  now.splice(to, 0, ...now.splice(from, 1)); await change(c, 'the new order', () => c.reorder(now.map(p => p.id)));
}), move = (id, by, onto = id) => { const c = frame.client; moves = moves.then(() => moveOne(c, id, by, onto)); };
$('#show-next').onclick = guard(async () => { const c = live(); await change(c, 'that it shows the next photo', () => c.showNext()); });
$('#clear').onclick = guard(async () => {
  const c = frame.client, ready = i => { if (!clears(i)) throw new Error(i.busy ? 'The frame is drawing just now. Nothing was deleted. Please try again in a minute.' : 'Nothing was deleted.'); return i; };      // (if it is something else, the frame complains about it)
  const i = ready(await sure(c)), q = everything(i, who()); if (!await askFor(() => frame.client === c && c, q.title, q.text, q.yes)) return;
  const now = await sure(c); if (works(now) && !works(i)) throw new Error('The frame can read its photos again. Nothing was deleted.');
  ready(now); if (now.store !== i.store || now.lost !== i.lost || now.photos !== i.photos) throw new Error('The photos on the frame have changed since the question. Nothing was deleted.');
  pictures.clear(); if (!await change(c, 'that everything is deleted', () => c.clear())) return;
  const then = frame.info; if (works(then) && then.photos) throw new Error(`The frame still lists ${plural(then.photos, 'photo')}. Please try again.`);
  notice([clean(then) ? 'All photos are deleted, and no picture is left in the part of the memory that Shoebox uses.' : i.photos || !works(i) ? 'All photos are out of the list of the frame.' : 'The frame erases what is left.', ...(works(then) ? [leftover(then), ghost(then)] : [])].filter(Boolean).join(' '));
});

// ---------- settings ----------
const form = $('#settings'), field = form.elements, KEPT = ['name', 'interval', 'daily_at', 'shuffle', 'battery_mark']; let filled = '';
/** The settings as the connected frame has said them last. null: nobody knows them. It cannot read them, or has not confirmed a change and said nothing since, or there is no frame. */
const settingsNow = () => (frame.client && frame.sure && knows(frame.info) ? Object.fromEntries(KEPT.map(k => [k, frame.info[k]])) : null);
/** What somebody has typed for a frame and not saved, while its settings are not known: address -> { on: the settings that it had then, typed }. outdated: it could not be used any more. */
const drafts = new Map(); let outdated = false;
const clockTime = m => `${String(Math.floor(m / 60)).padStart(2, '0')}:${String(m % 60).padStart(2, '0')}`;
const inForm = () => ({ name: field.name.value, interval: field.interval.value, daily_at: field.daily_at.value, shuffle: field.shuffle.checked, battery_mark: field.battery_mark.checked });
function intoForm(v) { for (const k of ['name', 'interval', 'daily_at']) field[k].value = v[k]; for (const k of ['shuffle', 'battery_mark']) field[k].checked = v[k]; }
/** The form shows what the frame has, and nothing where nobody knows that. What somebody is typing stays as long as the frame says the same as before, and comes back with it if the frame was gone meanwhile; after "Save" (`filled` is empty then) it goes, whatever has become of it. */
function fillSettings() {
  const s = settingsNow(), now = JSON.stringify(s), safe = frame.info?.safe_mode; form.querySelectorAll('input,button').forEach(x => { x.disabled = !s || safe || flashing; }); $('#settings-broken').hidden = !(frame.client && frame.sure && !safe && !knows(frame.info));
  // Before 1.5 a place that had failed was left alone for some hours. From then on the frame looks at each of them again with every start
  const old = frame.info?.settings_places === undefined, note = s ? places(frame.info) : ''; $('#settings-wait').hidden = !old; $('#settings-now').hidden = $('#settings-worn').hidden = old; $('#settings-places').textContent = note; $('#settings-places').hidden = !note;
  if (now !== filled) {
    if (filled && filled !== 'null' && differs(wanted(), JSON.parse(filled))) drafts.set(frame.mac, { on: filled, typed: inForm() });
    filled = now; field.name.value = s?.name ?? ''; field.name.placeholder = s ? NAMES : ''; field.interval.forEach(r => { r.checked = !!s && +r.value === s.interval; }); field.daily_at.value = s ? clockTime(s.daily_at) : '';
    for (const k of ['shuffle', 'battery_mark']) { field[k].checked = !!s?.[k]; field[k].indeterminate = !s; }
    const d = s && drafts.get(frame.mac); if (d) { drafts.delete(frame.mac); if (d.on === now) intoForm(d.typed); else outdated = true; }
  }
  typed();
}
const NAMES = field.name.placeholder;
/** The time of the daily change counts only for "Daily", and only there it has to be filled in. With anything else an empty or half-typed one becomes the one that the frame has: half a time would keep the browser from saving. */
const minute = () => { const [h, m] = field.daily_at.value.split(':'); return field.daily_at.value ? +h * 60 + +m : settingsNow()?.daily_at ?? 480; };
const wanted = () => ({ name: clipText(field.name.value, 31), interval: +field.interval.value, daily_at: minute(), shuffle: +field.shuffle.checked, battery_mark: +field.battery_mark.checked });
const differs = (a, b) => KEPT.some(k => a[k] !== b[k]);
/** What only stands in the form is not on the frame. */
function typed() { const s = settingsNow(), daily = field.interval.value === '86400'; field.daily_at.required = daily; if (s && !daily && !field.daily_at.value) field.daily_at.value = clockTime(s.daily_at); $('#unsaved').hidden = !s || !differs(wanted(), s); }
form.oninput = typed;
field.daily_at.onpointerdown = field.daily_at.oninput = () => { field.interval.value = '86400'; typed(); };      // not onfocus: the Tab key only passes by
/** The frame has not confirmed them. Its memory may have taken them all the same, so it was asked: what is in force now, if anybody knows? If not, it complains about that by itself, and the card on this page says what to do. */
const inForce = want => again => { const s = settingsNow(); return !s ? [] : differs(want, s) ? ['The page shows the settings that are in force now. Enter yours once more, and save them again.', again] : ['But they are in force: what the page shows now is what the frame has.']; };
const save = guard(async () => {
  const c = live(), want = wanted(), wrote = field.name.value; filled = '';
  if (!await change(c, 'the new settings', () => sure(c, c.settings(want)), { now: inForce(want) })) return;
  const now = settingsNow(); if (!now || differs(want, now)) throw new Error('The frame has not kept all of it. The page shows what it uses now.');
  const signs = clipText(wrote, 999), why = [signs !== wrote && 'the signs " and \\ cannot be in it', now.name !== signs && 'there is no room for a longer one'].filter(Boolean).join(', and '); notice(['Saved on the frame.', why && `Its name there is ${now.name ? `"${now.name}"` : 'empty'}: ${why}.`, places(frame.info)].filter(Boolean).join(' '));
});
form.onsubmit = e => { e.preventDefault(); save(); };
$('#settings-reset').onclick = guard(async () => {
  const c = frame.client; if (!await askFor(() => frame.client === c && c, 'Reset the settings?', `Nobody knows the settings of ${who()} now. A reset replaces them by the usual ones: no name, a new photo every day at 08:00, in order, and a small sign when the battery is low. The old ones are gone for good then. The photos are not touched. After that, enter your own settings again.`, 'Reset')) return;
  if (knows(await sure(c))) throw new Error('The frame can read its settings again, and the page shows them. Nothing was reset.');
  if (!await change(c, 'the reset of its settings', () => { frame.clock = false; return sure(c, c.resetSettings()); }, { now: again => (settingsNow() ? ['But they can be read now: the page shows which ones are in force. If they are not the right ones, enter your own, and save them.'] : [again]) })) return;      // the hours of this computer are among them, and may be gone even if it is not confirmed
  if (!await setClock(c) || !frame.sure) return; if (!knows(frame.info)) throw new Error('The frame still cannot read its settings.'); notice('The settings were reset. Please enter your own now, and save them.');
});
$('#show-info').onclick = guard(async () => { const c = live(); if (await change(c, 'that it shows the info page', () => c.showInfo())) notice('The frame needs about 20 seconds to draw the page. Press its button to go back to the photos.'); });
$$('[name=side]').forEach(r => { r.checked = +r.value === side; r.onclick = () => choose(+r.value); });      // not onchange: a click on the one that is marked already confirms it

// ---------- software ----------
// An update, and nothing else. Installing, going back, and a frame that does not start any more are the business of the installer page, and none of the code for that is in this file.
const manifest = JSON.parse($('#fw-manifest').textContent), pkg = { manifest, files: { [manifest.app.file]: data('fw-app') } }, build = manifest.app.build;
let restarting = false;   // the frame is starting again after an update: nothing is offered until it is connected
let parked = false;       // it could not be told to start
const undecided = new Map();      // address -> { want, was, whole, tried }: an update of which it is not known yet how it ended. tried: what the new version has said last on trial. If it goes back, only it knows why
$('#about').textContent = `Shoebox ${manifest.version} (${build}), this page and the software of the frame.`; $('#licences').textContent = $('#licence-text').textContent; write($('#sw-other'), `All of that is done with the installer page: open ${INSTALLER}`);
write($('#settings-worn'), `Does the frame not confirm the reset, also after you have unplugged it and tried again? Then its memory takes no settings any more. Its button and the photos on it still work, but no photo comes by itself, and the frame takes no new ones. You can go on using it like that, or bring its original software back with the installer page: open ${INSTALLER}`);
$$('[data-save]').forEach(b => { b.onclick = () => { const a = el('a', { href: URL.createObjectURL(new Blob([$('#' + b.dataset.save).textContent], { type: 'text/plain' })), download: b.dataset.name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); }; });
const older = (a, b) => { const [x, y] = [a, b].map(v => v.split(/[.+-]/).map(Number)); for (let k = 0; k < 3; k++) if (x[k] !== y[k]) return x[k] < y[k]; return false; };
/** What is to be said about the software of this frame, and may it be updated from here? The library looks at the frame itself once more. -> [text, yes] */
function offer(i) {
  const has = `The frame has Shoebox ${i.fw}`, both = `${has}. This page brings version ${manifest.version}.`;
  if (i.safe_mode) return [`${has}, and it has started in safe mode. There it cannot be updated from here.`];
  if (!settled(i)) return [`${has}. It has not finished checking this version.`];
  if (i.build === build) return [`${has}, the same version as this page. There is nothing to update.`];
  if (older(manifest.version, i.fw)) return [`${has}. That is newer than this page, which has version ${manifest.version}. Get the newest page where you got this one.`];
  if (i.other === 'original') return [`${both} But: ${STOPS.original}`];
  if (!works(i) || !knows(i)) return [`${both} But first it has to be able to read its photos and its settings.`];
  return [[both, places(i)].filter(Boolean).join(' '), true];
}
function showSoftware() {
  if (flashing) return; const i = frame.client && frame.sure ? frame.info : null, [text, yes] = restarting ? ['The frame is starting again…'] : i ? offer(i) : ['Connect the frame to see which version of Shoebox it has.'];
  write($('#sw-state'), text); $('#sw-ours').hidden = !yes; $('#sw-update').disabled = sending;
}
/** The update. Into the loader it goes by one way only (approach.js): the frame itself has to say that it draws nothing and waits for that. If it says anything else, or nothing, the job ends there, and nothing has been done to the frame. */
$('#sw-update').onclick = guard(async () => {
  const c = live(), was = await sure(c), { mac } = was, { port } = frame.link; if (sending || flashing || !offer(was)[1]) return;
  // The ring never says 100 %: at the end the page is still checking, and when that is done, the ring is gone
  const box = $('#sw-progress'), bar = box.querySelector('progress'), step = t => { $('#sw-step').textContent = t; }, reach = p => { p = Math.min(p, 0.99); bar.value = p; bar.parentNode.style.setProperty('--p', p); bar.parentNode.style.setProperty('--pct', Math.floor(100 * p)); }, u = { want: { slot: 1 - Number(was.partition.slice(-1)), build }, was, whole: false }, rests = x => { parked = !!x.waiting; }; let f = null, error = null;
  hush(); run++; clicks++; flashing = true; parked = false; $('#sw-update').disabled = true; box.hidden = false; reach(0); step('Waiting until the frame has nothing to do…'); showStatus();
  try {
    // As long as the frame only answers, it stays connected, and nothing was done to it. The first met: at once, the cable may come out any moment from then on. The second one: a first try led nowhere, and it has spoken again, so it does not wait
    await changing; await enter(port, () => Object.assign(f = new Flasher(port, pkg, t => console.debug(t)), { met: m => waiting.set(m, true) }), { expect: mac, link: frame.link, busy: () => step('The frame is still drawing. Please wait a moment…'),
      met: () => waiting.set(mac, false), look: r => { mayUpdate(r); u.was = r.info; off(); step('Looking at the frame…'); } }).catch(e => { rests(e); throw e; });      // was: the last thing it has said, so what was clicked before the update is in it
    try { step('Writing the new version…'); u.want = await f.update(reach); u.whole = true; } finally { await f.finish().catch(() => {}); rests(f); }
  } catch (e) { error = e; }
  flashing = false; box.hidden = true; showStatus();
  if (!f) { refresh(); throw offline(error) ? error : new Error(`${plain(error)} Nothing was changed.`); }
  // Has anything been written? Then only the frame can say which version it has now, also if the job was cut off: it may have been the very last step.
  if (f.changed) { undecided.set(mac, u); if (error) notice('The update was not finished.', true, { link: plain(error), of: mac }); outcome(await reconnect(mac, port, u.want), mac, u, error); return; }
  reconnect(mac, port, u.want).catch(console.warn); throw Object.assign(new Error(`${plain(error)} Nothing was changed.`), { waits: parked ? mac : null });
});
/** The frame starts after an update. Only this one may connect meanwhile. -> what has become of it (approach.js), or 'gone': it does not say */
async function reconnect(mac, first, want) {
  restarting = true; reserved = mac; failure = null; showSoftware();
  try {
    for (let i = 0; i < 5 && !(frame.client && frame.info.mac === mac); i++) {
      await sleep(i ? 2000 : 3500); if (frame.client && frame.info.mac !== mac) await drop();
      const now = await serial.getPorts(); for (const p of now.includes(first) ? [first, ...now.filter(x => x !== first)] : now) if (await attach(p, { quiet: true, expect: mac })) break;
    }
    const i = frame.client && await sure(frame.client).catch(e => { failure = e; }); return i && i.mac === mac ? became(i, want) : 'gone';
  } finally { restarting = false; reserved = null; showSoftware(); }
}
/** Say how an update has ended: by what the frame says now, and by nothing else. Nothing but 'ok' may be called a success. What the frame complains about comes with it, as with every message.
 *  Of its photos and settings only this is known: how many photos it lists, and which settings it has. That is compared with what it said right before (`was`), and nothing is promised. */
function outcome(how, mac, u, error) {
  if (how === 'gone' || how === 'trial') undecided.set(mac, u); else undecided.delete(mac); if (how === 'trial') u.tried = frame.info;
  const { was, whole } = u, f = called(mac), i = frame.info, there = how !== 'gone' && works(i), same = !there || was.photos === i.photos, others = how !== 'gone' && knows(i) && KEPT.some(k => was[k] !== i[k]), well = same && !others && !troubles(i).length;
  const text = { ok: () => (well ? 'Updated.' : `The new version runs on the frame ${f}.`), trial: () => `Everything was written to the frame ${f}. Leave it plugged in: until the check has ended, it is not certain that the new version stays.`,
    back: () => (whole ? `The new version did not work on the frame ${f}, so it went back to the one it had before. ${[u.tried, i].some(x => x?.settings_places < 3) ? 'It keeps its settings in three places, and not all of them are in order. A new version only stays if it can use them all. With the version that it has the frame goes on as before, and it puts those places in order by itself if it can. So you can try the update again another day.'
      : 'Was it unplugged too early? Then try the update once more. If it goes back again, leave it with the version that it has. A new version only stays if it can use all three places where the frame keeps its settings: perhaps one of them is out of order.'}` : `The update was not finished. The frame ${f} has the version it had before.`), safe: () => `The frame ${f} does not work properly.`,
    gone: () => (whole ? 'Everything was written' : 'The update was not finished') + `, and the frame ${f} has not been seen again yet, so it is not certain which version it has now.` }[how]();
  if (how === 'gone') return notice(text, true, { link: failure instanceof BadAnswer ? plain(failure) : parked ? WAITING : 'Unplug it, plug it in again, press its button once and click "Connect frame".', of: mac });
  notice([text, there && `The frame lists ${plural(i.photos, 'photo')}, ${same ? 'as before.' : `but it was ${was.photos} before. Please look at the page "On the frame".`}`, others && 'Its settings are not the same as before: please look at the Settings page.'].filter(Boolean).join(' '), how !== 'ok' || !same || others);
}
/** What was not known then is told as soon as the frame says it: it may have needed longer, or was connected again by hand. */
function decide(i) { const u = undecided.get(i.mac); if (!u || restarting) return; const how = became(i, u.want); if (how === 'trial') u.tried = i; else outcome(how, i.mac, u); }

openTab('photos'); showStatus(); showNotice();
document.body.dataset.ready = '1';
