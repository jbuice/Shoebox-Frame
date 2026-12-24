// SPDX-License-Identifier: MIT
import { METHODS, render, uprightSize } from './pixels.js';
import { cropRect, settle, EDGE } from './crop.js';
import { crc32, clipText, nameless, NoAnswer, FrameRefused, BadAnswer, Gone, S } from './protocol.js';
import { plural, troubles, leftover, ghost, low, works, settled, clean, everything, LOST, SAFE, UNREADABLE } from './health.js';
import { Tickets } from './tickets.js';
import { Jobs, Line } from './jobs.js';
import { loadPhoto, NoRoom, ROOM, thaw, freeze, compose, recrop, rotate, photoSize, frameSize, BORDERS, LOOK } from './photo.js';
import { SerialLink, USB_FILTER } from './link.js';
import { Flasher, WrongFrame } from './flasher.js';
import { FLASH_LIMIT, verifyCopy, sha256 } from './stock.js';

const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)];
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
const button = (text, onclick, props = {}) => el('button', { type: 'button', textContent: text, onclick, ...props });
const sleep = ms => new Promise(r => setTimeout(r, ms));
const store = { get(k, d) { try { return localStorage.getItem('picpak.' + k) ?? d; } catch { return d; } }, set(k, v) { try { localStorage.setItem('picpak.' + k, v); } catch { /* private window */ } } };
/** The frames that were last seen waiting for the computer, in their loader or with their original software, until they are known to have started again: it empties their battery. */
const waiting = { all: () => store.get('loader', '').split(' ').filter(Boolean), set(mac, on) { store.set('loader', [...waiting.all().filter(m => m !== mac), ...(on ? [mac] : [])].join(' ')); showNotice(); } };
const data = id => Uint8Array.from(atob($('#' + id).textContent.trim()), c => c.charCodeAt(0));

// ---------- messages ----------
// One line on top of the page, and this is the only place that writes it. It has three parts: what the page wants to say, what is wrong with the connection, and
// what the connected frame complains about. The last part always comes from the frame's last answer. So nothing is called sent, saved, updated or deleted without
// it, whoever says so, and a complaint that comes later is added while the message still stands. The part about the connection ends with the next one that works.
let said = null, closed = [], fade, written;       // said: { text, bad, link, of, old, again } or null; closed: complaints that were read and closed
const complaints = () => (frame.client ? troubles(frame.info) : []);
/** link: about the connection; only one with the frame `of` ends it, if that is given */
function notice(text, bad = false, link = '', of = null) {
  const it = said = { text, bad, link, of, client: frame.client }; written = null; clearTimeout(fade); if (!bad && !link) fade = setTimeout(() => { it.old = true; showNotice(); }, 8000); showNotice();
}
function connected() { if (!said?.link || (said.of && said.of !== frame.mac)) return; if (said.text) notice(said.text, said.bad); else { said = null; showNotice(); } }
/** On the same connection, too: when the frame answers again, nobody has to unplug it any more. But what it did not answer to may not have happened. */
function answers(c) { if (said?.link && said.client === c) { notice([said.text, 'The frame did not answer for a moment. Please try again.'].filter(Boolean).join(' '), true); said.again = true; } }
/** Something that somebody has clicked has worked: it has been tried again. */
function worked() { if (said?.again) { said = null; showNotice(); } }
function hush() { said = null; closed = complaints(); showNotice(); }
function showNotice() {
  const n = $('#notice'), now = complaints(); closed = closed.filter(t => now.includes(t)); if (said?.old && !now.length) said = null; n.hidden = !said && now.every(t => closed.includes(t));
  $('#complaints').replaceChildren(...(n.hidden ? now : []).map(t => el('p', { className: 'notice bad', textContent: t })));      // closed on top, but still true
  showLeft(); if (n.hidden) return; const own = said ? [said.text, said.link].filter(Boolean).join(' ') : '', good = own && !said.bad && !said.link; n.classList.toggle('bad', now.length > 0 || !good);
  const more = now.filter(t => !own.includes(t)), text = [own, good && now.length && 'But there is a problem:', ...more, good && frame.client && low(frame.info)].filter(Boolean).join(' ');
  if (text !== written) { n.firstElementChild.textContent = written = text; showLeft(); }
}
$('#notice button').onclick = hush;
/** The frames that nobody has in hand and that go on emptying their battery, whatever else is being done here. So this has a line of its own, which no other message replaces. */
const left = () => waiting.all().filter(m => ![held?.mac, atWork, reserved].includes(m)); let named = [], leftRead = [];      // the frames in the line, and those of them with which it was closed
function showLeft(l = left()) {
  if (said?.link) l = l.filter(m => m !== said.of);         // the message on top says already what to do with it
  const n = $('#left'), many = l.length > 1; named = l; leftRead = leftRead.filter(m => l.includes(m)); n.hidden = l.every(m => leftRead.includes(m));
  n.firstElementChild.textContent = `The frame${many ? 's' : ''} ${l.map(called).join(' and ')} ${many ? 'were' : 'was'} last seen waiting for the computer, and this empties ${many ? 'their batteries. Plug one of them' : 'its battery. Plug it'} in, open the Software page and click "Check the frame".`;
}
$('#left button').onclick = () => { leftRead = named; showLeft(); };
addEventListener('storage', () => showLeft(left().filter(m => named.includes(m))));      // another window has started one of them again. One that is new there may be in its hands
const UNSURE = 'The frame cannot read one of its photos, so it cannot say whether the photos marked here are on it already. They were not sent. Wait a minute, then click "Send" again. If this message comes back, open "On the frame", delete the photo that is marked as damaged there, and click "Send" again.';
const BROKEN = 'A photo of this list is on the frame already, but damaged there. Open "On the frame", delete it there, then click "Send" again.';
const WAITING = 'The frame may still be waiting for the computer, and that empties its battery. Plug it in again, open the Software page and click "Check the frame".';
const plain = e => {
  if (e instanceof NoAnswer) return 'The frame does not answer. Unplug it, plug it in again and press its button once.';
  if (e instanceof FrameRefused) return { [S.FULL]: 'The frame is full. Delete some photos first.', [S.STORE]: frame.info?.lost ? LOST : UNREADABLE, [S.STATE]: 'The frame is busy just now. Please try again in a few seconds.',
    [S.CRC]: 'What was sent did not get into the memory of the frame undamaged. Look at the photos there, then try again.',
    [S.FLASH]: 'The frame could not write to its memory. Unplug it, plug it in again, press its button once and look at the photos before trying again.',
    [S.SAFE_MODE]: SAFE }[e.status] || e.message;
  return e?.message || String(e);
};
class Unreached extends Error {}
const offline = e => [Gone, NoAnswer, BadAnswer, Unreached].some(k => e instanceof k);      // what to do about it is to connect the frame again
/** After a job with the loader an error brings along: `more`, how to go on; `link`, that the frame `of` may be waiting */
const tell = e => { console.warn(e); if (offline(e)) notice('', false, plain(e), e.of); else notice([plain(e), e.more].filter(Boolean).join(' '), true, e.link, e.of); };
/** What a click does. One at a time: a second click before the first has ended does nothing. An error becomes a message. */
const guard = f => { let on = false; return async (...a) => { if (on) return; on = true; try { return await f(...a); } catch (e) { tell(e); } finally { on = false; } }; };
let askEnd = null;       // ends an open question with "no"
function ask(title, text, yes) {
  const d = $('#ask'); if (d.open) return Promise.resolve(false);      // what somebody is reading right now must not become another question under their finger
  d.querySelector('h2').textContent = title; d.querySelector('p').textContent = text;
  const b = d.querySelector('[value=yes]'); b.textContent = yes;
  return new Promise(res => { d.returnValue = 'no'; askEnd = () => { if (d.open) d.close('no'); }; d.onclose = () => { askEnd = null; res(d.returnValue === 'yes'); }; d.querySelectorAll('button').forEach(x => { x.onclick = () => d.close(x.value); }); d.showModal(); });
}
/** A question about one particular frame. `target()` names the live connection it is about; a yes only counts while that is
 *  still the same one, and the question disappears by itself when the frame does. */
async function askFor(target, title, text, yes) {
  const before = target(); if (!before) return false; const ok = await ask(title, text, yes);
  if (target() === before) return ok; notice('The frame was disconnected before the answer. Nothing was changed.', true); return false;
}

// ---------- tabs ----------
function openTab(name) {
  $$('nav button').forEach(b => b.setAttribute('aria-selected', b.dataset.tab === name));
  $$('main > section').forEach(s => { s.hidden = s.id !== 'tab-' + name; });
  if (name === 'frame') refreshGallery();
  updateSendbar();
}
$$('nav button').forEach(b => { b.onclick = () => openTab(b.dataset.tab); });

// ---------- slow work in the background ----------
const jobs = (() => {
  const wasm = data('heic-wasm'), weights = data('face-weights'), code = URL.createObjectURL(new Blob([$('#worker-js').textContent], { type: 'text/javascript' }));
  return new Jobs(() => { const w = new Worker(code); w.postMessage({ type: 'init', wasm: wasm.buffer, weights: weights.buffer }); return w; });
})();

// ---------- the list of photos to send ----------
const queue = []; let side = +store.get('side', 1) === 3 ? 3 : 1, sending = false, loading = 0, drawing = 0;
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
function redraw(p) { Object.assign(p, compose(p, side)); p.stale = false; paint(p.canvas, p.frame, p.turns); setState(p, 'ready'); }
function setState(p, state, text = '') {
  p.state = state; const s = p.card.querySelector('.state'); s.className = 'state' + (state === 'sent' ? ' ok' : state === 'failed' || state === 'broken' ? ' bad' : '');
  s.textContent = text || { ready: 'Ready to send', sending: 'Sending…', sent: '✓ Sent to the frame', failed: 'Not sent', broken: 'This photo could not be prepared. Remove it and add it again.' }[state]; updateSendbar();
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
function leaveOut(n) { leftOut += n; notice(`There was no room in this list for ${plural(leftOut, 'photo')}. Send the photos that are ready, click "Clear list", then add the others again.`, true); }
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

const toSend = () => queue.filter(p => p.state === 'ready' || p.state === 'failed');
function updateSendbar() {
  const n = toSend().length, wait = sending || loading > 0 || drawing > 0; $('#sendbar').hidden = $('#tab-photos').hidden || !(queue.length || loading);
  $('#send').disabled = wait || flashing || !n || (!!frame.client && !works(frame.info)); $('#clear-queue').disabled = $('#queue').inert = sending; $('#look-all').disabled = wait; $$('[name=side]').forEach(r => { r.disabled = sending; });
  const all = queue.length > 0 && queue.every(p => p.state === 'sent'); $('#send').textContent = n ? `Send ${plural(n, 'photo')} to the frame` : all ? 'All sent' : 'Send to the frame';
  if (!sending) $('#send-text').textContent = loading ? 'Opening photos…' : drawing ? 'Preparing photos…' : n ? `${plural(n, 'photo')} ready` : all ? `All photos were sent to ${frame.sentTo || 'the frame'}.${complaints().length ? ' But the frame has a problem: see "On the frame".' : ''}` : '';
}
$('#clear-queue').onclick = () => { if (sending) return; queue.length = 0; $('#queue').replaceChildren(); updateSendbar(); };
const tickets = new Tickets(() => localStorage);
/** One click holds the list from here to the end, whatever the frame is asked before and after. Meanwhile nothing in it can be removed, changed or sent a
 *  second time, and no other job can get at the frame. What is sent is what was ready at the click. */
$('#send').onclick = guard(async () => {
  if (sending || ed.open) return; if (cur) ed.onclose(); if (loading || drawing) return;
  const list = toSend().map(p => ({ p, picture: p.frame, crc: crc32(p.frame), turns: p.turns, key: crc32(p.frame) + '/' + p.turns })); sending = true; showStatus();
  try { if (frame.client || await connect()) await sendAll(frame.client, list); } finally { sending = false; $('#send-progress').hidden = true; showStatus(); }
});
async function sendAll(c, list) {
  const mac = frame.mac, name = who(), bar = $('#send-progress'), step = t => { $('#send-text').textContent = t; }, still = () => { if (!c || frame.client !== c) throw new Gone(); };
  const came = new Map(), over = [], unsure = new Set(), here = new Map(), rest = []; let sent = 0, had = 0, renamed = false, broken = false, unclear = false, first = $('#show-new').checked, drawn = false, error = null;
  // Only for the frame that has answered: another one may be connected by now.
  const stored = ({ p, picture, crc, key }, id) => { if (frame.mac !== mac) return; pictures.set(id, { crc, from: c, frame: picture }); here.set(key, id); p.id = id; frame.sentTo = name; setState(p, 'sent'); };
  const show = async id => { if (first) try { first = false; await c.show(id); drawn = true; } catch (e) { if (!(e instanceof FrameRefused)) throw e; error = new Error('The new photo could not be shown right away. Open "On the frame" and click "Show now".'); } };
  try {
    // First of all what was left open: only the frame knows whether that has arrived. It may be in this list again, or have taken the last free place.
    still(); step('Asking the frame…');
    for (const t of tickets.of(mac)) try { const id = await c.arrived(t); if (id) { came.set(t.crc, id); over.push(t); } else tickets.drop(mac, t); } catch (e) { if (!(e instanceof FrameRefused) || e.status !== S.STORE) throw e; unsure.add(t.crc); }
    const i = await sure(c); if (!works(i) || !settled(i)) throw new Error('Nothing was sent.');
    // A picture that is on the frame already is not stored again, whoever has sent it and whenever that was. Every byte is compared. If it cannot be read there now,
    // it is not sent either: it may be readable again later, and then there would be two. And as long as there is a photo of which nothing is known, it could be any of these.
    const there = await c.list(), hidden = there.some(nameless); had = [...came.keys()].filter(crc => !list.some(x => x.crc === crc)).length;
    for (const x of list) {
      let id = came.get(x.crc) || 0, bad = false; for (const y of id ? [] : there.filter(y => y.crc === x.crc && y.turns === x.turns)) { const have = await pictureOf(c, y, true); if (!have) bad = true; else if (sameBytes(have, x.picture)) id = y.id; } still();
      if (id) { stored(x, id); had++; renamed ||= there.some(y => y.id === id && y.title !== clipText(x.p.name, 63)); if (came.has(x.crc)) await show(id); } else if (bad) { setState(x.p, 'failed', 'It is on the frame, but damaged there. Delete it there first.'); broken = true; } else if (hidden || unsure.has(x.crc)) { unsure.add(x.crc); setState(x.p, 'failed', 'The frame cannot say yet whether it is there already.'); } else rest.push(x);
    }
    for (const t of over) tickets.drop(mac, t);              // not before the list knows it: until here it could be asked again
    const need = new Set(rest.map(x => x.key)).size; if (need > i.free) throw new Error(`There is room for ${plural(i.free, 'more photo')} on the frame, and you want to send ${need}. Delete some photos on the frame, or remove some here.`);
    bar.value = 0; bar.hidden = !rest.length;
    for (const [k, x] of rest.entries()) {
      const { p, picture, crc } = x, id = here.get(x.key), t = Object.assign(c.ticket(), { crc });
      // The last look, and nothing waits between it and the first byte.
      still(); if (!queue.includes(p) || p.frame !== picture) continue; if (id) { stored(x, id); had++; continue; }
      tickets.keep(mac, t); step(`Sending photo ${k + 1} of ${rest.length} to ${name}…`); setState(p, 'sending');
      try { stored(x, await c.upload(picture, { title: p.name, taken: p.taken, turns: p.turns, ticket: t }, f => { bar.value = (k + f) / rest.length; })); tickets.drop(mac, t); sent++; } catch (e) {
        if (!t.sent) tickets.drop(mac, t); unclear = t.sent && e instanceof FrameRefused && e.status === S.STORE; setState(p, 'failed', t.sent ? 'No clear answer yet. Click "Send" again: if it has arrived, it is not stored twice.' : ''); throw e;
      }
      still(); await show(p.id);
    }
  } catch (e) { console.warn(e); error = e; }
  // What is said at the end includes how the frame is now: a success is none if it has something to complain about.
  if (c && frame.client === c) try { await updateInfo(); } catch (e) { error ??= e; }
  const were = (n, what) => `${plural(n, 'photo')} ${n === 1 ? 'was' : 'were'} ${what}.`, asks = works(frame.info) && (unclear || list.some(x => unsure.has(x.crc)));
  const good = [sent && (complaints().length ? were(sent, 'sent') : `${plural(sent, 'photo')} sent and checked.`), had && were(had, 'on the frame already'), renamed && 'The title there stays as it was: to change it, delete the photo on the frame and send it again.', drawn && 'The frame needs about 20 seconds to draw the new photo.'];
  const link = error && offline(error) ? plain(error) : '', bad = [asks && UNSURE, broken && BROKEN, error && !link && !(asks && unclear) && plain(error)].filter(Boolean); notice([...good, ...bad].filter(Boolean).join(' ') || (link ? '' : 'Nothing was sent.'), bad.length > 0, link);
}
addEventListener('beforeunload', e => { if ((sending && frame.client) || flashing || held || tickets.loose) e.preventDefault(); });

// ---------- editor ----------
const ed = $('#editor'), pv = $('#preview'); let cur, raf = 0;
const MAXZOOM = 6;
$('#method').append(...Object.entries(METHODS).map(([value, textContent]) => el('option', { value, textContent })));
$('#border').append(...BORDERS.map(([name, ink]) => { const b = button('', () => { cur.border = ink; edited(); }, { className: 'swatch', title: name }); b.setAttribute('aria-label', name); b.dataset.ink = ink; b.style.background = ['#121412', '#fff', '#caae3e', '#a43f37'][ink]; return b; }));
/** It opens at once with the picture as it is. What changes need is unpacked next in the line; changes made before that are drawn then. */
function openEditor(p) {
  if (sending || !queue.includes(p)) return; const old = cur; cur = p; if (old && old !== p) putAway(old);
  $('#title').value = p.name; edited(false); if (!ed.open) ed.showModal();
  line.run(async () => { if (cur === p) await thaw(p); if (cur !== p) freeze(p); }, true).then(() => { if (cur === p) edited(false); }, e => { console.warn(e); if (cur === p) ed.close(); notice(plain(e), true); });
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
$('#title').oninput = e => { cur.name = e.target.value; const n = cur.card.querySelector('.name'); n.textContent = n.title = cur.name; if (cur.state === 'sent') setState(cur, 'ready'); };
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
// question or started a job compares it before acting.
const frame = { link: null, client: null, info: null, mac: null, clock: false, sentTo: '' }, pictures = new Map(); let photos = [], connecting = null, flashing = false;
const serial = navigator.serial; $('#unsupported').hidden = !!serial;
/** Frames that somebody has connected here with a click. Only those are connected by themselves later. */
const known = { all: () => store.get('frames', '').split(',').filter(Boolean), has: m => known.all().includes(m), add: m => { if (!known.has(m)) store.set('frames', [...known.all(), m].slice(-50).join()); } };
/** The names the owner gave, so that a question can name a frame that is just starting or waiting in its loader. */
const names = { all: () => { try { return JSON.parse(store.get('names', '{}')) || {}; } catch { return {}; } }, set: (m, n) => { const a = names.all(); if (a[m] !== n) { a[m] = n; store.set('names', JSON.stringify(Object.fromEntries(Object.entries(a).slice(-50)))); } } };
const called = mac => { const n = names.all()[mac]; return typeof n === 'string' && n ? `"${n}" (${mac})` : mac; };
const who = (i = frame.info) => (i ? `${i.name ? `"${i.name}"` : 'the frame'} (${i.mac})` : 'the frame');
/** Whatever the frame says about itself comes in here, from any command, and nowhere else: the status, the messages and what is offered follow from it. */
function learn(c, i) { if (!c || frame.client !== c) throw new Gone(); frame.info = i; names.set(i.mac, i.name); showStatus(); answers(c); showNotice(); decide(i); return i; }
/** Ask the frame on this connection how it is, also right before something that cannot be undone. An answer that makes no sense, or that comes from another
 *  frame or another program than before, ends the connection. `answer`: of a command that answers with the same. */
async function sure(c, answer = c?.info()) {
  try { return learn(c, await answer); } catch (e) { if (e instanceof BadAnswer && frame.client === c) await drop(); throw e; }
}
let reserved = null;      // while this frame starts again after a job, no other one may connect
let atWork = null;        // the frame that a job with the loader is about, as long as it runs
function showStatus() {
  const i = frame.info, on = !!frame.client, ok = on && works(i), free = !sending; $('#dot').className = on ? (i.battery_low || troubles(i).length ? 'low' : 'on') : '';
  $('#status-text').textContent = !on ? (connecting ? 'Connecting…' : 'Not connected') : `${i.bench ? 'TEST SOFTWARE · ' : ''}${i.name || 'Frame'} · ${i.battery_mv < 0 ? '' : `battery ${i.battery_pct} % · `}${i.safe_mode ? 'safe mode' : i.lost ? 'the list of photos is damaged' : i.store === 'error' ? 'photos cannot be read' : plural(i.photos, 'photo')}`;
  $('#status').title = on ? 'Address of this frame: ' + i.mac : ''; $('#frame-id').textContent = on ? `Address of this frame: ${i.mac}` : ''; $('#connect').hidden = on || !!connecting || !serial;
  $('#frame-title').textContent = ok ? `On the frame: ${plural(i.photos, 'photo')}, room for ${i.free} more` : 'On the frame'; $('#gallery').inert = !free; $('#show-next').disabled = !(ok && free && (i.photos || i.replacing));
  // Also when the list is empty: that alone does not mean that nothing is left in the memory.
  $('#clear').disabled = !(on && free && (ok || i.lost));
  $('#notes').replaceChildren(...(ok ? [low(i), ghost(i), leftover(i)] : []).filter(Boolean).map(t => el('p', { className: 'hint', textContent: t })));
  $('#settings').querySelectorAll('input,button').forEach(x => { x.disabled = !on || i.safe_mode || i.settings_ok === false; }); $('#settings-broken').hidden = !(on && !i.safe_mode && i.settings_ok === false);
  $('#next-change').textContent = on && i.next_change_s >= 0 ? `Next change: ${new Date(Math.round(Date.now() / 60000 + i.next_change_s / 60) * 60000).toLocaleString([], { weekday: 'long', hour: '2-digit', minute: '2-digit' })}.` : '';
  showSoftware(); updateSendbar();
}
const live = () => { if (!frame.client) throw new Gone(); return frame.client; };
async function updateInfo() { if (!frame.client) return; await sure(frame.client); worked(); refreshGallery(); }
/** Another frame than last time: nothing remembered about the old one may be shown for the new one. */
function meet(mac) { if (frame.mac && frame.mac !== mac) { photos = []; unsent(); } frame.mac = mac; }
/** Nothing of the list is known to be on the frame. Before anything is sent the frame is asked. */
function unsent() { pictures.clear(); frame.sentTo = ''; for (const p of queue) if (p.state === 'sent' || p.state === 'failed') setState(p, 'ready'); }
/** What is marked as sent, but not in the frame's list any more: deleted since, or lost. Not only by the number: they begin anew when a frame is installed anew. */
function compare(list) { for (const p of queue) if (p.state === 'sent' && !list.some(x => x.id === p.id && (nameless(x) || x.crc === crc32(p.frame)))) setState(p, 'ready'); }
/** Give the frame the time and the coming clock changes. It takes them when its software has proven itself; until then it is tried again now and then. */
async function setClock(c) {
  if (frame.clock || frame.info.safe_mode || !settled(frame.info)) return;
  try { await c.setTime(); frame.clock = true; } catch (e) { if (!(e instanceof FrameRefused)) throw e; console.warn(e); frame.clock = e.status !== S.STATE; if (frame.clock) notice('The clock of the frame could not be set, so a daily change may come at another time.', true); }
  await sure(c);
}
/** expect: only this frame is acceptable. quiet: nobody has clicked, so only a frame that was connected here before. */
async function attach(port, { quiet = false, expect = reserved } = {}) {
  if (reserved && expect !== reserved) return false;
  if (connecting || frame.client || flashing || held) return !!frame.client && (!expect || frame.info.mac === expect);
  connecting = (async () => {
    const link = new SerialLink(port, lost); let client;
    try { client = await link.open(); } catch (e) { throw new Error(/already open|Failed to open/i.test(e.message) ? 'The frame is in use by another window or program. Close it and try again.' : e.message); }
    try {
      let info = await client.hello(6000);
      if (expect && info.mac !== expect) throw new WrongFrame(`This is a different frame (${info.mac}), not ${expect}. It was left alone.`);
      if (quiet && !expect && !known.has(info.mac)) throw new WrongFrame('A frame that was not connected here before. Click "Connect frame" to use it.');
      for (let i = 0; info.update === 'trial' && !info.safe_mode && i < 15; i++) { await sleep(1000); info = await client.info(); }     // new software is still checking itself
      meet(info.mac); known.add(info.mac); waiting.set(info.mac, false); Object.assign(frame, { link, client, clock: false }); learn(client, info); connected();
      if (info.safe_mode) openTab('software'); await setClock(client); fillSettings();
      if (works(frame.info) && queue.some(p => p.state === 'sent')) await client.list().then(compare).catch(console.warn); return true;
    } catch (e) { await link.close(); if (frame.link === link) frame.link = frame.client = null;
      if (e instanceof NoAnswer) throw new Error('The frame does not answer. If it still has its original software, open the Software page. Otherwise unplug it, plug it in again and press its button once.'); throw e; }
  })();
  showStatus();
  try { return await connecting; } catch (e) { console.warn(e); failure = e; if (!quiet) notice('', false, plain(e)); return false; } finally { connecting = null; showStatus(); showNotice(); if (frame.client && !$('#tab-frame').hidden) refreshGallery(); }
}
function lost(link) { if (frame.link !== link) return; frame.link = frame.client = null; photos = []; askEnd?.(); showStatus(); refreshGallery(); if (!flashing) tell(new Gone()); }
let failure = null;       // why the last attempt to connect did not work
async function drop() { const l = frame.link; frame.link = frame.client = null; photos = []; askEnd?.(); showStatus(); showNotice(); refreshGallery(); if (l) await l.close(); }
let clicks = 0;           // that want a frame. Before the list is opened the page may try for some seconds by itself; if there was another click meanwhile, only the last one opens it
/** Ask for the frame in the browser's own list. Must follow a click. */
async function choosePort(more = '') {
  const d = $('#help'); if (d.open) return null; $('#help-more').textContent = more; d.returnValue = '';
  return new Promise((res, rej) => {
    let port; d.onclose = () => res(port || null); $('#help-cancel').onclick = () => d.close();
    $('#help-go').onclick = async () => { try { port = await serial.requestPort({ filters: USB_FILTER }); d.close(); } catch (e) { if (e.name === 'NotFoundError') $('#help-more').textContent = 'Nothing chosen. If the list was empty, press the button on the frame once and try again. Some USB cables only charge: try another one.'; else { d.close(); rej(e); } } };
    d.showModal();
  });
}
async function connect() {
  if (reserved || flashing) { notice('The frame is busy with its software. Please wait a moment.'); return false; }
  if (held) { openTab('software'); return false; }
  if (!serial) { notice('Please open this page in Chrome or Edge to connect the frame.', true); return false; }
  const n = ++clicks; if (connecting && await connecting.catch(() => false)) return true;
  const ports = await serial.getPorts(); if (ports.length === 1 && await attach(ports[0], { quiet: true })) return true;
  if (n !== clicks) return false; const port = await choosePort(); return port ? attach(port) : false;
}
$('#connect').onclick = guard(connect);
serial?.addEventListener('connect', async e => { await sleep(400); if (!flashing && !held) attach(e.target, { quiet: true }); });
serial?.getPorts().then(p => { if (p.length === 1) attach(p[0], { quiet: true }); });
const seen = i => [i.shown, i.photos, i.busy, i.pending, i.store, i.lost, i.replacing, i.unreadable, i.damaged, !i.erasing, !i.foreign].join();
setInterval(async () => {
  const c = frame.client, was = frame.info; if (!c || sending || flashing || document.hidden) return;
  try { if (seen(await sure(c)) !== seen(was)) refreshGallery(); await setClock(c); } catch (e) { if (e instanceof BadAnswer) tell(e); }          // no answer: perhaps next time
}, 5000);

// ---------- photos on the frame ----------
let galleryRun = 0, unread = false;      // unread: the last time it did not work
async function refreshGallery() {
  const box = $('#gallery'), run = ++galleryRun, say = t => box.replaceChildren(el('p', { className: 'hint', textContent: t })); if ($('#tab-frame').hidden) return;
  if (!frame.client) { say('Connect the frame to see its photos.'); return; }
  if (!works(frame.info)) { photos = []; say(frame.info.lost ? 'The list of photos on the frame is damaged.' : 'The photos on the frame cannot be read at the moment.'); return; }
  if (!box.querySelector('.item')) say('Reading the photos from the frame…');
  try {
    const c = frame.client, list = await c.list(), old = () => run !== galleryRun || frame.client !== c; if (old()) return; photos = list;
    compare(list);
    // An empty list is one thing, an empty memory another: only the frame can say that.
    if (!photos.length) say(clean(frame.info) ? 'There are no photos on the frame, and no picture is left in its memory.' : 'There are no photos in the list of the frame.'); else box.replaceChildren(...photos.map(card));
    for (const p of photos) {
      const have = await pictureOf(c, p); if (old()) return;
      if (have) paint(p.canvas, have, p.turns); else { const s = p.card.querySelector('.state'); s.className = 'state bad'; s.textContent = 'This photo is damaged. Delete it and send it again.'; p.card.querySelector('.row button').disabled = true; }
    }
    if (unread) { unread = false; worked(); }
  } catch (e) { if (run === galleryRun && frame.client) { unread = true; tell(e); } }
}
/** The picture of a photo on the frame, or null if it is damaged there: also the second time it did not come out as it was stored. One that was sent from here, or
 *  read before, is good enough to look at, unless the frame says that it cannot read some. `now`: it must have been there on this connection, and a damaged one is tried again. */
async function pictureOf(c, p, now = false) {
  if (nameless(p)) return null; let have = pictures.get(p.id); if (have?.crc === p.crc && (have.from === c ? have.frame || !now : !now && have.frame && !frame.info.unreadable && !frame.info.damaged)) return have.frame;
  have = { crc: p.crc, from: c, frame: null };
  for (let tries = 0; tries < 2 && !have.frame; tries++) try { const f = await c.read(p.id); if (crc32(f) === p.crc) have.frame = f; } catch (e) { if (!(e instanceof FrameRefused) || e.status === S.STORE) throw e; }
  if (frame.client === c) pictures.set(p.id, have); return have.frame;
}
function card(p, i) {
  const c = frame.client, on = frame.info.shown === p.id, busy = frame.info.pending === p.id; p.canvas = el('canvas', { width: 400, height: 300 });
  const e = el('div', { className: 'item' + (on ? ' showing' : ''), draggable: true }, el('div', { className: 'pic' }, p.canvas), el('div', { className: 'name', textContent: p.title || 'Photo', title: p.title }),
    el('div', { className: 'state' + (on ? ' ok' : ''), textContent: busy ? (frame.info.busy ? 'Being drawn now…' : 'Comes next…') : on ? 'On the screen now' : p.taken ? new Date(p.taken * 1000).toLocaleDateString([], { year: 'numeric', month: 'long', day: 'numeric' }) : '' }),
    el('div', { className: 'row' }, button('Show now', guard(async () => { await c.show(p.id); await updateInfo(); notice('The frame needs about 20 seconds to draw the photo.'); }), { disabled: on && !busy }),
      button('◀', () => move(p.id, -1), { disabled: i === 0, title: 'Earlier' }), button('▶', () => move(p.id, 1), { disabled: i === photos.length - 1, title: 'Later' }),
      button('Delete', guard(async () => {
        if (!await askFor(() => frame.client === c && c, 'Delete this photo?', `"${p.title || 'Photo'}" will be deleted from ${who()}: out of its memory, and off its screen, if it is shown there, when the next picture is drawn. The original on your computer stays.`, 'Delete')) return;
        await sure(c); try { await c.remove(p.id); } finally { pictures.delete(p.id); await updateInfo(); }
      }), { className: 'danger' })));
  e.ondragstart = x => { x.dataTransfer.setData('text/x-photo', p.id); x.dataTransfer.effectAllowed = 'move'; };
  e.ondragover = x => { if (x.dataTransfer.types.includes('text/x-photo')) { x.preventDefault(); e.classList.add('over'); } }; e.ondragleave = () => e.classList.remove('over');
  e.ondrop = x => { const from = x.dataTransfer.getData('text/x-photo'); if (from !== '') { x.preventDefault(); move(+from, 0, p.id); } };
  return p.card = e;
}
/** The photo `id` some places on, or to the place of the photo `onto`. By their numbers: the page may still show an order that is over. */
const move = guard(async (id, by, onto = id) => { const c = frame.client, now = [...photos], at = n => now.findIndex(p => p.id === n), from = at(id), to = at(onto) + by; if (!c || from < 0 || to < 0 || to >= now.length || from === to) return; now.splice(to, 0, ...now.splice(from, 1));
  try { await c.reorder(now.map(p => p.id)); if (frame.client === c) photos = now; } finally { if (frame.client === c) await updateInfo(); } });      // also after an error: it may have happened all the same
$('#show-next').onclick = guard(async () => { await live().showNext(); await updateInfo(); });
$('#clear').onclick = guard(async () => {
  const c = frame.client, i = await sure(c), q = everything(i, who()); if (!await askFor(() => frame.client === c && c, q.title, q.text, q.yes)) return;
  const now = await sure(c); if (now.lost !== i.lost || now.photos !== i.photos) throw new Error('The photos on the frame have changed since the question. Nothing was deleted.');
  try { await c.clear(); } finally { pictures.clear(); await updateInfo(); }
  const then = frame.info; if (works(then) && then.photos) throw new Error(`The frame still lists ${plural(then.photos, 'photo')}. Please try again.`);
  notice([clean(then) ? 'All photos are deleted, and no picture is left in the memory of the frame.' : i.photos || i.lost ? 'All photos are out of the list of the frame.' : 'The frame erases what is left.', ...(works(then) ? [leftover(then), ghost(then)] : [])].filter(Boolean).join(' '));
});

// ---------- settings ----------
const form = $('#settings');
function fillSettings() {
  const i = frame.info; form.elements.name.value = i.name; form.elements.interval.value = String(i.interval); form.elements.shuffle.checked = !!i.shuffle; form.elements.battery_mark.checked = !!i.battery_mark;
  form.elements.daily_at.value = `${String(Math.floor(i.daily_at / 60)).padStart(2, '0')}:${String(i.daily_at % 60).padStart(2, '0')}`;
}
form.elements.daily_at.onpointerdown = form.elements.daily_at.oninput = () => { form.elements.interval.value = '86400'; };      // not onfocus: the Tab key only passes by
const save = guard(async () => {
  const c = live(), f = form.elements, [h, m] = f.daily_at.value.split(':'), want = { name: clipText(f.name.value, 31), interval: +f.interval.value, daily_at: +h * 60 + +m, shuffle: +f.shuffle.checked, battery_mark: +f.battery_mark.checked };
  let i; try { i = await sure(c, c.settings(want)); } catch (e) { if (!(e instanceof FrameRefused) || e.status !== S.FLASH) throw e; await sure(c); throw new Error('The frame could not save the settings.'); }
  fillSettings(); if (i.settings_ok === false || Object.keys(want).some(k => i[k] !== want[k])) throw new Error('The frame has not kept all of it. The page shows what it uses now.');
  notice('Saved on the frame.');
});
form.onsubmit = e => { e.preventDefault(); save(); };
$('#settings-reset').onclick = guard(async () => {
  const c = frame.client; if (!await askFor(() => frame.client === c && c, 'Reset the settings?', `The settings of ${who()} go back to the usual ones: a new photo every day at 08:00. The photos are not touched.`, 'Reset')) return;
  await sure(c); const i = await sure(c, c.resetSettings()); fillSettings(); if (i.settings_ok === false) throw new Error('The settings could not be reset.'); notice('The settings were reset.');
});
$('#show-info').onclick = guard(async () => { await live().showInfo(); await updateInfo(); notice('The frame needs about 20 seconds to draw the page. Press its button to go back to the photos.'); });
$$('[name=side]').forEach(r => { r.checked = +r.value === side; r.onchange = () => { side = +r.value; store.set('side', side); redrawAll(queue.filter(p => p.shape === 'portrait')); }; });

// ---------- software ----------
const manifest = JSON.parse($('#fw-manifest').textContent), pkg = { manifest, files: { [manifest.app.file]: data('fw-app') } }, build = manifest.app.build;
let found = null;     // the frame that was looked at last, see facts()
let held = null;      // its live connection, while it waits in the loader between the steps (with its original software it would fall asleep)
let fresh = null;     // the copy just read from it, still in memory: { mac, image, sha256 }
let copy = null;      // a copy that was saved, read back from the disk and found right: { mac, image }. Nothing else allows an installation.
const fileName = c => `picpak-original-${c.mac.replace(/:/g, '')}-${c.sha256.slice(0, 16)}.bin`;
let restarting = false;   // our software is starting again after a job: nothing is offered until it is connected
let parked = false;       // the last frame that was in its loader could not be told to start
const undecided = new Map();      // address -> { want, good, was }: an installation or update of which it is not known yet how it ended
/** torn: the damaged rest of a note about an installation is on it, see "Remove the damaged note" */
const facts = f => ({ mac: f.mac, kind: f.kind, receipt: f.receipt, torn: !!f.receiptDamaged, fixable: !!f.canClearReceipt, gaveUp: !!f.receipt && f.gaveUp });
const forget = () => { found = held = fresh = copy = null; $('#sw-two').checked = false; };
$('#sw-two').onchange = () => showSoftware();
$('#about').textContent = `Page and frame software version ${manifest.version} (${build}).`; $('#licences').textContent = $('#licence-text').textContent;
$$('[data-save]').forEach(b => { b.onclick = () => { const a = el('a', { href: URL.createObjectURL(new Blob([$('#' + b.dataset.save).textContent], { type: 'text/plain' })), download: b.dataset.name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); }; });
function showSoftware() {
  showLeft(); const i = frame.info, on = !!frame.client, s = $('#sw-state'); if (flashing) return; for (const b of ['check', 'backup', 'leave', 'clear-note', 'update', 'restore']) $('#sw-' + b).disabled = sending;
  $('#sw-stock').hidden = !(held && found?.kind === 'stock'); $('#sw-note').hidden = !found?.torn; $('#sw-clear-note').hidden = !found?.fixable; $('#sw-no-help').hidden = !!found?.fixable; $('#sw-ours').hidden = found?.kind !== 'ours' || restarting; $('#sw-start').hidden = !!(held && found) || restarting;
  $('#sw-again').hidden = !fresh; $('#sw-again').textContent = copy ? 'Save a second copy…' : 'Save the copy again…'; $('#sw-backup').hidden = !!fresh || !!found?.torn || !!found?.receipt;
  $('#sw-first').hidden = !!found?.receipt; $('#sw-had').hidden = !found?.receipt;         // a new copy would not be accepted, and must not take the place of the one that is
  $('#sw-install').disabled = !copy || !$('#sw-two').checked; $('#sw-two').disabled = !copy;
  s.textContent = restarting ? 'The frame is starting again…' : found ? { stock: `Frame ${called(found.mac)}: original software.${found.gaveUp ? ' The new software was tried on it and did not work, so the frame went back by itself. You can try it once more. If that happens again, ask the person who gave you the frame.' : found.receipt ? ' An installation was begun on it before: only the copy saved then can be used.' : ''}`, ours: `Frame ${called(found.mac)}: our software is installed.`, unknown: `Frame ${called(found.mac)}: this device has some other or damaged software. Nothing can be installed here. If you have the copy of its original software, you can go back to that below.` }[found.kind]
    : on ? (i.build === build ? `The frame has the newest software (version ${i.fw}).` : `The frame has version ${i.fw} (${i.build}). This page brings version ${manifest.version} (${build}).`) + (i.update && i.update !== 'confirmed' ? ' It has not finished checking it.' : '') : 'Plug in the frame, press its button once, then click "Check the frame". Checking changes nothing.';
}
/** Not in the middle of a drawing: the screen would stay under high voltage for as long as the frame is in its loader. A drawing takes about 20 seconds. A frame that does not end it, or
 *  does not answer any more, is taken as it is. It is asked first: it may have begun since its last answer, with its button for example. */
async function drawn(step) {
  for (const t0 = Date.now(); frame.client && Date.now() - t0 < 70000; await sleep(1000)) {
    try { await sure(frame.client); } catch (e) { console.warn(e); return; }
    if (!frame.info.busy && !(frame.info.pending && Date.now() - t0 < 5000)) return; step('The frame is still drawing. Please wait a moment…');
  }
}
/** Run one job with a frame in its loader. `expect`: the address it must have; any other frame is let go. Afterwards the frame
 *  starts again, except between the steps of an installation. */
async function withLoader(first, expect, job, failed = '') {
  while (restarting) await sleep(200);      // the frame starts again after the last job, and how that ends is to be told first
  if (!serial) throw new Error('Please open this page in Chrome or Edge.'); if (sending) throw new Error('Please wait until the photos are sent.');
  // The page may be trying the very same frame by itself, because it has just been plugged in. Both at once reach nothing.
  clicks++; const attached = async () => { if (connecting) { $('#sw-state').textContent = 'Connecting…'; await connecting.catch(() => {}); } }; await attached();
  let f = held, port = f?.port || (frame.client && (!expect || frame.info.mac === expect) ? frame.link.port : null);
  if (f && expect && f.mac !== expect) throw new WrongFrame(`The connected frame is ${called(f.mac)}, not ${called(expect)}. Nothing was changed.`);
  if (!port) { port = await choosePort((expect ? `This is about the frame ${called(expect)}. ` : '') + 'For a frame with its original software: hold the button down, plug in the cable, and let go after two seconds. Then choose it here.'); await attached(); }
  if (!port || held !== f || flashing || sending) return false;
  const was = frame.client && frame.link.port === port ? frame.info.mac : '';        // the one that is connected may be another one: it came while the list was open
  hush(); flashing = true; atWork = f?.mac; held = null; parked = false;
  const box = $('#sw-progress'), bar = box.querySelector('progress'), step = t => { $('#sw-step').textContent = t; }, progress = p => { bar.value = p; };
  const controls = $$('#tab-software button, #tab-software input, #tab-software .button'); controls.forEach(b => { b.disabled = true; b.inert = true; });
  box.hidden = false; progress(0); step(first); if (was) await drawn(step); await drop(); step(first);
  let ok = false, error = null;
  try {
    if (!f) {
      f = new Flasher(port, pkg, t => console.debug(t)); f.met = m => { atWork = m; waiting.set(m, true); };         // at once: the cable may come out any moment from now on
      try { await f.open(expect, was); } catch (e) { if (e instanceof WrongFrame) throw e; console.warn(e); throw new Unreached('The frame cannot be reached. Unplug it, hold its button down, plug it in again, and let go after two seconds. Then try again. If you leave it like this, it may go on waiting for the computer, and that empties its battery.'); }
    }
    await job(f, step, progress); ok = true;
  } catch (e) { error = e; }
  if (f?.changed) { undecided.delete(f.mac); if (f.kind !== 'ours' && f.mac === frame.mac) unsent(); }
  if (f?.kind === 'stock' && f.mac && !f.changed && port.readable) { held = f; found = facts(f); } else { const told = await f?.finish().catch(() => false); parked = !!f?.seen && told === false; if (f?.seen && !parked && f.kind !== 'ours') waiting.set(f.seen, false); if (!ok) forget(); }      // our software has to answer first, the original one cannot
  flashing = false; atWork = null; box.hidden = true; controls.forEach(b => { b.disabled = false; b.inert = false; }); showStatus();
  if (!error) return true; if (f?.kind === 'ours' && !parked) reconnect(f.mac, port).catch(console.warn);        // refused or not finished: it starts with the program it had
  throw Object.assign(error, { more: f?.changed ? failed : '', link: parked ? WAITING : '', of: waiting.all().find(m => m === f?.seen) });      // what is said about a frame that does not wait ends with the next one that is connected
}
$('#sw-leave').onclick = guard(async () => {
  const f = held; if (!f) return; forget(); const told = await f.finish() !== false; if (told) waiting.set(f.mac, false); showSoftware();
  if (told) notice('Nothing was changed. The frame has started again with its original software.'); else notice('Nothing was changed.', false, WAITING, f.mac);
});
// An installation that was cut off while it wrote its very first note leaves a damaged one, and with that no new copy could be accepted.
$('#sw-clear-note').onclick = guard(async () => {
  const mac = held?.mac; if (!mac || !found?.fixable) return;
  if (await withLoader('Removing the damaged note…', mac, f => f.clearReceipt(), 'The frame starts with its original software. Check it again and repeat this.')) notice('The damaged note is gone, and nothing else was changed. Now save a new copy (step 1), then install (step 2).');
});
serial?.addEventListener('disconnect', e => { const f = held; if (f?.port === e.target && !flashing) { forget(); askEnd?.(); showSoftware(); notice('', false, 'The frame was disconnected. Nothing was changed, but it is still waiting for the computer and will empty its battery. Plug it in again, click "Check the frame", then "Stop here, change nothing".', f.mac); } });
/** How did a job end, by what the frame says now? `want`: { slot, build } that has to be running. Nothing but 'ok' may be called a success. */
const ended = (i, want) => (i.safe_mode ? 'safe' : want && (i.build !== want.build || i.partition !== 'ota_' + want.slot) ? 'back' : i.update !== 'confirmed' ? 'trial' : 'ok');
/** Our software starts after a job. Only this frame may connect meanwhile. -> how it ended, or 'gone': the frame does not say */
async function reconnect(mac, first, want) {
  restarting = true; reserved = mac; failure = null; showSoftware();
  try {
    for (let i = 0; i < 5 && !(frame.client && frame.info.mac === mac); i++) {
      await sleep(i ? 2000 : 3500); if (frame.client && frame.info.mac !== mac) await drop();
      const now = await serial.getPorts(); for (const p of now.includes(first) ? [first, ...now.filter(x => x !== first)] : now) if (await attach(p, { quiet: true, expect: mac })) break;
    }
    const i = frame.client && await sure(frame.client).catch(e => { failure = e; }); return i && i.mac === mac ? ended(i, want) : 'gone';
  } finally { restarting = false; reserved = null; showSoftware(); }
}
/** Say how an installation or update has ended. That the new version runs and has proved itself is all that is known then. What the frame complains about comes with
 *  it, as with every message. Of its photos only one thing is known: how many it lists. That is compared with what it said right before (`was`), and nothing is promised. */
function outcome(how, mac, want, good, was, more = '') {
  if (how === 'gone' || how === 'trial') undecided.set(mac, { want, good, was }); else undecided.delete(mac);
  const f = called(mac), i = frame.info, counted = how !== 'gone' && !!was && works(was) && works(i), same = !counted || was.photos === i.photos;
  const text = { ok: () => (same && !troubles(i).length ? good + more : `The new software runs on the frame ${f}.`), back: () => `The new version did not work on the frame ${f}, so it went back to the software it had before.`,
    safe: () => `The new software does not work properly on the frame ${f}.`, trial: () => `Everything was written to the frame ${f}. Leave it plugged in: until the check has ended, it is not certain that the new version stays.`,
    gone: () => (failure instanceof BadAnswer ? `Everything was written, but the new version has not been seen working on the frame ${f}. ${plain(failure)}`
      : `Everything was written, but the frame ${f} has not been seen again yet, so it is not certain that the new version works. ${parked ? WAITING : 'Press its button once and click "Connect frame".'}`) }[how]();
  if (how === 'gone') notice('', false, text, mac); else notice(text + (counted ? ` The frame lists ${plural(i.photos, 'photo')}, ${same ? 'as before.' : `but it was ${was.photos} before. Please look at the page "On the frame".`}` : ''), how !== 'ok' || !same);
}
/** What was not known then is told as soon as the frame says it: it may have needed longer, or was connected again by hand. */
function decide(i) { const u = undecided.get(i.mac); if (!u || restarting) return; const how = ended(i, u.want); if (how !== 'trial') outcome(how, i.mac, u.want, u.good, u.was); }
const portOf = () => held?.port || frame.link?.port;

$('#sw-check').onclick = guard(async () => {
  forget(); let port, seen; try { if (!await withLoader('Looking at the frame…', null, async f => { port = f.port; seen = found = facts(f); })) return; } finally { showSoftware(); }
  if (seen.kind === 'ours') { if (await reconnect(seen.mac, port) === 'gone') notice('', false, parked ? WAITING : 'To connect the frame, press its button once and click "Connect frame".', seen.mac); found = seen; } else if (parked) notice('', false, WAITING, seen.mac);
  showSoftware();
});
const sameBytes = (a, b) => { if (a.length !== b.length) return false; for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false; return true; };
/** Write the copy to a file, open that file again and compare every byte. Only then does it count. */
async function saveCopy(c, handle) {
  const w = await handle.createWritable(); try { await w.write(c.image); await w.close(); } catch (e) { await w.abort?.().catch(() => {}); throw e; }
  const file = await handle.getFile(); if (file.size !== FLASH_LIMIT) throw new Error('the file is not complete'); const back = new Uint8Array(await file.arrayBuffer());
  if (!sameBytes(back, c.image)) throw new Error('the file is not the same as the original'); return back;
}
/** Where should the copy go? A file, or 'download' in browsers that cannot say, or null: cancelled. */
async function chooseFile(name) {
  if (!window.showSaveFilePicker) return 'download';
  try { return await showSaveFilePicker({ suggestedName: name }); } catch (e) { if (e.name === 'AbortError') return null; throw new Error('No file could be chosen (' + e.message + '). Nothing was saved.'); }
}
async function keep(c, where) {
  if (where === 'download') {
    const a = el('a', { href: URL.createObjectURL(new Blob([c.image])), download: fileName(c) }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000);
    notice(`The copy "${fileName(c)}" should now be in your downloads. Click "I already have the copy" and choose that file, so that it can be checked. Until then nothing can be installed.`, true); return;
  }
  let back; try { back = await saveCopy(c, where); } catch (e) { throw new Error(`The copy was not saved: ${e.message}. Is the disk full? Click "Save the copy again".`); }
  const second = !!copy; if (held?.mac !== c.mac) return; copy = { mac: c.mac, image: back };
  notice(second ? 'The second copy was saved and checked. Keep the two in different places.' : `The copy "${where.name}" was saved, read back and checked. Now save a second one somewhere else, for example on a USB stick, and tick the box. Then you can install the new software.`);
}
$('#sw-backup').onclick = guard(async () => {
  const mac = held?.mac; if (!mac) return; const where = await chooseFile(`picpak-original-${mac.replace(/:/g, '')}.bin`); if (!where) { notice('Nothing was saved.'); return; }
  await withLoader('Saving a copy of the original software. This takes several minutes…', mac, async (f, step, progress) => {
    const t0 = Date.now(), image = await f.backup(p => { progress(p); const left = p > 0.03 ? Math.ceil((Date.now() - t0) / p * (1 - p) / 60000) : 0; step('Saving a copy of the original software' + (left ? `, about ${plural(left, 'minute')} left…` : '…')); });
    await f.matches(image); fresh = { mac: f.mac, image, sha256: await sha256(image) };
  });
  if (fresh) try { await keep(fresh, where); } finally { showSoftware(); }
});
$('#sw-again').onclick = guard(async () => { const c = fresh; if (!c) return; const where = await chooseFile(fileName(c)); if (where && fresh === c) try { await keep(c, where); } finally { showSoftware(); } });
async function readFile(file) { if (file.size !== FLASH_LIMIT) throw new Error('This file is not a complete copy of a frame\'s original software (wrong size).'); return new Uint8Array(await file.arrayBuffer()); }
$('#sw-have').onchange = guard(async e => {
  const file = e.target.files[0], f = held; e.target.value = ''; if (!file || !f) return; copy = null; showSoftware(); const image = await readFile(file); await verifyCopy(image, f.mac);
  if (fresh && !sameBytes(fresh.image, image)) throw new Error('This is not the copy that was just made. Please choose that file.');
  if (await withLoader('Comparing the copy with the frame…', f.mac, (x, step, progress) => x.matches(image, progress)) && held === f) { copy = { mac: f.mac, image }; showSoftware(); notice('This is the right copy, complete and undamaged. Keep it in two different places, tick the box, and you can install the new software.'); }
});
$('#sw-install').onclick = guard(async () => {
  const f = held, c = copy; if (!f || !c || c.mac !== f.mac || !$('#sw-two').checked) return;
  if (!await askFor(() => held === f && copy === c && f, 'Install the new software?', `This is about the frame ${called(f.mac)}. Photos that are on it now will be gone. Its original software stays as a fallback until the new one has started properly. It takes about a minute.`, 'Install')) return;
  const port = f.port, mac = f.mac; let want;
  if (await withLoader('Installing…', mac, async (x, step, progress) => { want = await x.install(c.image, progress); }, 'The frame starts with its original software. Check it again to repeat the installation; your copy stays valid.')) { forget(); outcome(await reconnect(mac, port, want), mac, want, 'Installed.', null, ' The frame now draws its welcome page, which takes about 20 seconds.'); }
});
$('#sw-update').onclick = guard(async () => {
  const mac = found?.mac; if (!mac) return;
  const c = frame.client; if (!c || frame.info.mac !== mac) throw new Error(`Please connect the frame ${called(mac)} first: it has to say which of its programs is running. Press its button once and click "Connect frame".`);
  const i = await sure(c), running = { slot: Number(i.partition.slice(-1)), build: i.build, confirmed: i.update === 'confirmed' }, port = portOf(); let used = port, want;
  if (await withLoader('Updating…', mac, async (f, step, progress) => { used = f.port; want = await f.update(progress, running); }, 'The frame starts with the version it had. Please try again.')) { forget(); outcome(await reconnect(mac, used, want), mac, want, 'Updated.', i); }
});
$('#sw-restore').onchange = guard(async e => {
  const file = e.target.files[0]; e.target.value = ''; if (!file) return; const image = await readFile(file), { mac } = await verifyCopy(image, null);
  if (frame.client && frame.info.mac !== mac) throw new Error(`This copy belongs to the frame ${called(mac)}, but ${who()} is connected. Nothing was changed.`);
  const at = frame.client || held; if (!await (at ? askFor(() => frame.client || held, ...goBack(mac)) : ask(...goBack(mac)))) return;
  if (await withLoader('Writing the original software…', mac, (f, step, progress) => f.restore(image, progress), 'Do not worry: click "Choose the copy" again with the same file, and it continues where it stopped.')) {
    forget(); showSoftware(); notice(`The frame ${called(mac)} has its original software again, checked byte for byte.`, false, parked ? WAITING : '', mac); }
});
const goBack = mac => ['Go back to the original software?', `Everything on the frame ${called(mac)} will be replaced by its copy, and all photos on it will be gone. This takes several minutes.`, 'Go back'];

openTab('photos'); showStatus(); showNotice();
document.body.dataset.ready = '1';
