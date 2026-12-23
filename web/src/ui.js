// SPDX-License-Identifier: MIT
import { METHODS, render, uprightSize } from './pixels.js';
import { cropRect, settle, EDGE } from './crop.js';
import { crc32, NoAnswer, FrameRefused, VERSION, S } from './protocol.js';
import { Jobs } from './jobs.js';
import { loadPhoto, thaw, freeze, compose, recrop, rotate, photoSize, frameSize, BORDERS, LOOK } from './photo.js';
import { SerialLink, USB_FILTER } from './link.js';
import { Flasher, WrongFrame } from './flasher.js';
import { FLASH_LIMIT, verifyCopy, sha256 } from './stock.js';

const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)];
const el = (tag, props = {}, ...kids) => { const e = Object.assign(document.createElement(tag), props); e.append(...kids); return e; };
const button = (text, onclick, props = {}) => el('button', { type: 'button', textContent: text, onclick, ...props });
const plural = (n, w) => `${n} ${w}${n === 1 ? '' : 's'}`;
const sleep = ms => new Promise(r => setTimeout(r, ms));
const store = { get(k, d) { try { return localStorage.getItem('picpak.' + k) ?? d; } catch { return d; } }, set(k, v) { try { localStorage.setItem('picpak.' + k, v); } catch { /* private window */ } } };
const data = id => Uint8Array.from(atob($('#' + id).textContent.trim()), c => c.charCodeAt(0));

// ---------- messages ----------
let noticeTimer;
function notice(text, bad = false) {
  const n = $('#notice'); n.hidden = false; n.classList.toggle('bad', bad); n.firstElementChild.textContent = text;
  clearTimeout(noticeTimer); if (!bad) noticeTimer = setTimeout(() => { n.hidden = true; }, 8000);
}
$('#notice button').onclick = () => { $('#notice').hidden = true; };
const UNREADABLE = 'The photo memory of the frame cannot be read at the moment. Nothing is deleted, and nothing will be written to it. Unplug the frame, plug it in again and press its button once.';
const plain = e => {
  if (e instanceof NoAnswer) return 'The frame does not answer. Unplug it, plug it in again and press its button once.';
  if (e instanceof FrameRefused) return { [S.FULL]: 'The frame is full. Delete some photos first.', [S.STORE]: UNREADABLE, [S.STATE]: 'The frame is busy just now. Please try again in a few seconds.',
    [S.FLASH]: 'The frame could not write to its memory. Unplug it, plug it in again, press its button once and look at the photos before trying again.' }[e.status] || e.message;
  return e?.message || String(e);
};
const guard = f => async (...a) => { try { return await f(...a); } catch (e) { console.warn(e); notice(plain(e), true); } };
let askEnd = null;       // ends an open question with "no"
function ask(title, text, yes) {
  const d = $('#ask'); d.querySelector('h2').textContent = title; d.querySelector('p').textContent = text;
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

// ---------- the queue ----------
const queue = []; let side = +store.get('side', 1) === 3 ? 3 : 1, sending = false, loading = 0, drawing = 0;
function paint(canvas, frame, turns) {
  const [w, h] = uprightSize(turns); if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
  canvas.getContext('2d').putImageData(new ImageData(render(frame, turns), w, h), 0, 0);
}
/** The case of the frame covers the outermost pixels of the screen. */
function drawCase(canvas) { const g = canvas.getContext('2d'), { width: w, height: h } = canvas; g.fillStyle = '#f3eee4'; g.fillRect(0, 0, w, EDGE); g.fillRect(0, h - EDGE, w, EDGE); g.fillRect(0, 0, EDGE, h); g.fillRect(w - EDGE, 0, EDGE, h); }
async function redrawAll(list) { drawing++; updateSendbar(); try { for (const p of list) { while (!p.src) await thaw(p); redraw(p); if (p !== cur) freeze(p); } } finally { drawing--; updateSendbar(); } }
function redraw(p) { p.stale = false; p.version = (p.version || 0) + 1; Object.assign(p, compose(p, side)); paint(p.canvas, p.frame, p.turns); if (p.state === 'sent' || p.state === 'failed') setState(p, 'ready'); }
function setState(p, state, text = '') {
  p.state = state; const s = p.card.querySelector('.state'); s.className = 'state' + (state === 'sent' ? ' ok' : state === 'failed' ? ' bad' : '');
  s.textContent = text || { ready: 'Ready to send', sending: 'Sending…', sent: '✓ On the frame', failed: 'Not sent' }[state]; updateSendbar();
}
function addCard(p) {
  p.canvas = el('canvas');
  const pic = el('button', { type: 'button', className: 'pic', title: 'Crop and adjust', onclick: () => !sending && openEditor(p) }, p.canvas); pic.setAttribute('aria-label', 'Crop and adjust ' + p.name);
  p.card = el('div', { className: 'item' }, pic, el('div', { className: 'name', textContent: p.name, title: p.name }), el('div', { className: 'state' }),
    el('div', { className: 'row' }, button('Crop & adjust', () => !sending && openEditor(p)), button('Remove', () => { if (sending) return; queue.splice(queue.indexOf(p), 1); p.card.remove(); updateSendbar(); })));
  $('#queue').append(p.card);
}
// However many times files are chosen or dropped: one line for the whole page, and nothing of a file is read before its turn.
const QUEUE = { photos: 404, bytes: 1e9 }; let imports = Promise.resolve();
function addFiles(files) {
  openTab('photos');
  for (const f of files) {
    const wait = el('div', { className: 'item' }, el('div', { className: 'pic', textContent: 'Opening…' }), el('div', { className: 'name', textContent: f.name })); $('#queue').append(wait);
    loading++; updateSendbar(); imports = imports.then(() => addFile(f, wait));
  }
  return imports;
}
async function addFile(f, wait) {
  try {
    if (!wait.isConnected) return;                         // "Remove all" was clicked meanwhile
    if (queue.length >= QUEUE.photos || queue.reduce((n, p) => n + p.blob.size, 0) > QUEUE.bytes) throw new Error('There are too many photos here at once. Send these first, then remove them from the list.');
    const p = await loadPhoto(f, jobs); if (!wait.isConnected) return; queue.push(p); addCard(p); wait.replaceWith(p.card); await redrawAll([p]); setState(p, 'ready');
  } catch (e) { console.warn(e); wait.replaceChildren(el('div', { className: 'pic', textContent: '😕' }), el('div', { className: 'name', textContent: f.name }), el('div', { className: 'state bad', textContent: e.message }), button('Remove', () => wait.remove())); }
  finally { loading--; updateSendbar(); }
}
$('#files').onchange = e => { addFiles([...e.target.files]); e.target.value = ''; };
$('#drop').onkeydown = e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); $('#files').click(); } };
let dragDepth = 0; const hasFiles = e => e.dataTransfer?.types.includes('Files');
addEventListener('dragenter', e => { if (hasFiles(e)) { dragDepth++; document.body.classList.add('dragging'); openTab('photos'); } });
addEventListener('dragleave', e => { if (hasFiles(e) && --dragDepth <= 0) { dragDepth = 0; document.body.classList.remove('dragging'); } });
addEventListener('dragover', e => { if (hasFiles(e)) e.preventDefault(); });
addEventListener('drop', e => { if (!hasFiles(e)) return; e.preventDefault(); dragDepth = 0; document.body.classList.remove('dragging'); addFiles([...e.dataTransfer.files]); });

const toSend = () => queue.filter(p => p.state !== 'sent');
function updateSendbar() {
  const n = toSend().length, wait = sending || loading > 0 || drawing > 0; $('#sendbar').hidden = $('#tab-photos').hidden || !(queue.length || loading);
  $('#send').disabled = wait || !n || frame.info?.store === 'error'; $('#clear-queue').disabled = wait; $('#look-all').disabled = wait; $$('[name=side]').forEach(r => { r.disabled = sending; });
  $('#send').textContent = n ? `Send ${plural(n, 'photo')} to the frame` : 'All sent';
  if (!sending) $('#send-text').textContent = loading ? 'Opening photos…' : drawing ? 'Preparing photos…' : n ? `${plural(n, 'photo')} ready` : `All photos are on ${frame.sentTo || 'the frame'}.`;
}
$('#clear-queue').onclick = () => { queue.length = 0; $('#queue').replaceChildren(); updateSendbar(); };
$('#send').onclick = guard(async () => {
  if (!frame.client && !await connect()) return;
  const c = frame.client, name = who(), list = toSend(); if (frame.info.store === 'error') throw new Error(UNREADABLE); if (!list.length || drawing || loading || sending) return;
  const mac = frame.info.mac; let done = 0, before = 0;
  // Photos whose upload ended without an answer last time: the frame knows whether they have arrived. First of all, or they would be stored twice.
  sending = true; updateSendbar();
  try { for (const p of list) { const o = p.open?.[mac]; if (!o) continue; const id = await c.arrived(o.ticket); delete p.open[mac]; if (id) { pictures.set(id, { crc: o.ticket.crc, frame: o.frame }); if (o.version === p.version && o.title === p.name) { setState(p, 'sent'); before++; frame.sentTo = name; } } } }
  finally { sending = false; updateSendbar(); }
  if (frame.client !== c) throw new Error('The frame was disconnected.'); await updateInfo(); if (frame.client !== c) return;
  for (let i = list.length - 1; i >= 0; i--) if (list[i].state === 'sent') list.splice(i, 1); if (!list.length) { notice(`${plural(before, 'photo')} had arrived already.`); return; }
  if (list.length > frame.info.free) { notice(`There is room for ${plural(frame.info.free, 'more photo')} on the frame, and you want to send ${list.length}. Delete some photos on the frame, or remove some here.`, true); return; }
  // Everything that belongs to one picture is taken at the same moment; later changes count for the next time.
  sending = true; const bar = $('#send-progress'); bar.hidden = false; const items = list.map(p => ({ p, version: p.version, frame: p.frame.slice(), turns: p.turns, title: p.name, taken: p.taken }));
  try {
    for (const j of items) {
      const { p } = j; $('#send-text').textContent = `Sending photo ${done + 1} of ${list.length} to ${name}…`; setState(p, 'sending');
      const ticket = j.ticket = c.ticket(); let id; try { id = await c.upload(j.frame, j, f => { bar.value = (done + f) / list.length; }); }
      catch (e) {
        if (ticket.sent && c.modern) (p.open ??= {})[mac] = { ticket, version: j.version, title: j.title, frame: j.frame };      // unknown whether it was stored: kept until the frame has said so
        setState(p, 'failed', !ticket.sent ? plain(e) : c.modern ? 'The answer got lost. Click "Send" again: a photo that has arrived is not stored twice.' : 'No answer. Look at "On the frame" first: it may have arrived.'); throw e;
      }
      if (frame.client !== c) throw new Error('The frame was disconnected.');
      pictures.set(id, { crc: crc32(j.frame), frame: j.frame }); done++; frame.sentTo = name; setState(p, p.version === j.version && p.name === j.title ? 'sent' : 'ready');
      if (done === 1 && $('#show-new').checked) await c.show(id);
    }
    notice(`${plural(done, 'photo')} sent and checked.${before ? ` ${plural(before, 'more')} had arrived already.`.replace('mores', 'more') : ''}` + ($('#show-new').checked ? ' The frame needs about 20 seconds to draw the new photo.' : ''));
  } finally { sending = false; bar.hidden = true; updateSendbar(); if (frame.client === c) await updateInfo().catch(console.warn); }
});
addEventListener('beforeunload', e => { if (sending || flashing || held) e.preventDefault(); });

// ---------- editor ----------
const ed = $('#editor'), pv = $('#preview'); let cur, raf = 0;
const MAXZOOM = 6;
$('#method').append(...Object.entries(METHODS).map(([value, textContent]) => el('option', { value, textContent })));
$('#border').append(...BORDERS.map(([name, ink]) => { const b = button('', () => { cur.border = ink; edited(); }, { className: 'swatch', title: name }); b.setAttribute('aria-label', name); b.dataset.ink = ink; b.style.background = ['#121412', '#fff', '#caae3e', '#a43f37'][ink]; return b; }));
const openEditor = guard(async p => {
  const old = cur; cur = p; if (old && old !== p) putAway(old);
  while (cur === p && !p.src) await thaw(p); if (cur !== p) { freeze(p); return; }
  $('#title').value = p.name; edited(false); if (!ed.open) ed.showModal();
});
/** The last change may still wait for the next screen refresh. */
function putAway(p) { cancelAnimationFrame(raf); if (p.src && p.stale) redraw(p); freeze(p); }
ed.onclose = () => { const p = cur; cur = undefined; if (p) putAway(p); };
function edited(changed = true) {
  const p = cur, fit = p.crop.fit;
  $$('[data-shape]').forEach(b => b.setAttribute('aria-pressed', b.dataset.shape === p.shape)); $$('[data-fit]').forEach(b => b.setAttribute('aria-pressed', !!+b.dataset.fit === fit));
  $$('.swatch').forEach(b => b.setAttribute('aria-pressed', +b.dataset.ink === p.border)); $$('[data-look]').forEach(i => { i.value = p.look[i.dataset.look]; }); $('#method').value = p.look.method;
  $('#border').hidden = !fit; $('#zoom-row').hidden = fit; $('#zoom').value = Math.log(p.crop.zoom) / Math.log(MAXZOOM); pv.classList.toggle('fit', fit);
  const i = queue.indexOf(p); $('#prev').disabled = i <= 0; $('#next').disabled = i >= queue.length - 1;
  if (changed) p.stale = true;
  cancelAnimationFrame(raf); raf = requestAnimationFrame(() => { if (!p.src) return; if (p.stale) redraw(p); paint(pv, p.frame, p.turns); drawCase(pv); pv.style.width = p.shape === 'portrait' ? '450px' : '640px'; });
}
const moveCrop = c => { cur.crop = settle(...photoSize(cur), ...frameSize(cur), c); edited(); };
$$('[data-shape]').forEach(b => { b.onclick = () => { if (cur.shape === b.dataset.shape) return; cur.shape = b.dataset.shape; const fit = cur.crop.fit; recrop(cur); cur.crop.fit = fit; edited(); }; });
$$('[data-fit]').forEach(b => { b.onclick = () => { recrop(cur); cur.crop.fit = !!+b.dataset.fit; if (cur.crop.fit) { cur.crop.cx = cur.crop.cy = 0.5; } edited(); }; });
$('#rotate').onclick = () => { rotate(cur); edited(); }; $('#auto').onclick = () => { recrop(cur); edited(); };
$('#zoom').oninput = e => moveCrop({ ...cur.crop, zoom: MAXZOOM ** +e.target.value });
$$('[data-look]').forEach(i => { i.oninput = () => { cur.look[i.dataset.look] = +i.value; edited(); }; }); $('#method').onchange = e => { cur.look.method = e.target.value; edited(); };
$('#look-reset').onclick = () => { cur.look = { ...LOOK }; edited(); };
$('#look-all').onclick = guard(async () => { const others = queue.filter(p => p !== cur); for (const p of others) p.look = { ...cur.look }; await redrawAll(others); $('#look-all').textContent = '✓ Done'; setTimeout(() => { $('#look-all').textContent = 'Same look for all photos'; }, 1500); });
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
const frame = { link: null, client: null, info: null, mac: null, sentTo: '' }, pictures = new Map(); let photos = [], connecting = null, flashing = false;
const serial = navigator.serial; $('#unsupported').hidden = !!serial;
/** Frames that somebody has connected here with a click. Only those are connected by themselves later. */
const known = { all: () => store.get('frames', '').split(',').filter(Boolean), has: m => known.all().includes(m), add: m => { if (!known.has(m)) store.set('frames', [...known.all(), m].slice(-50).join()); } };
/** The names the owner gave, so that a question can name a frame that is just starting or waiting in its loader. */
const names = { all: () => { try { return JSON.parse(store.get('names', '{}')) || {}; } catch { return {}; } }, set: (m, n) => { const a = names.all(); if (a[m] !== n) { a[m] = n; store.set('names', JSON.stringify(Object.fromEntries(Object.entries(a).slice(-50)))); } } };
const called = mac => { const n = names.all()[mac]; return typeof n === 'string' && n ? `"${n}" (${mac})` : mac; };
const who = (i = frame.info) => (i ? `${i.name ? `"${i.name}"` : 'the frame'} (${i.mac})` : 'the frame');
/** Right before something that cannot be undone: is the frame on this very connection still the one the question was about? */
async function sure(c) { const mac = frame.mac, i = await c.info(); if (frame.client !== c || i.mac !== mac) { await drop(); throw new WrongFrame(`Another frame (${i.mac}) answered, not ${mac}. Nothing was changed.`); } }
let reserved = null;      // while this frame starts again after a job, no other one may connect
function showStatus() {
  const i = frame.info, on = !!frame.client; $('#dot').className = on ? (i.battery_low || i.store === 'error' ? 'low' : 'on') : '';
  $('#status-text').textContent = !on ? (connecting ? 'Connecting…' : 'Not connected') : `${i.bench ? 'TEST SOFTWARE · ' : ''}${i.name || 'Frame'} · ${i.battery_mv < 0 ? '' : `battery ${i.battery_pct} % · `}${i.store === 'error' ? 'photos cannot be read' : plural(i.photos, 'photo')}`;
  $('#status').title = on ? 'Address of this frame: ' + i.mac : ''; $('#frame-id').textContent = on ? `Address of this frame: ${i.mac}` : '';
  $('#connect').hidden = on || !!connecting || !serial; const usable = on && i.store !== 'error';
  $('#frame-title').textContent = usable ? `On the frame: ${plural(i.photos, 'photo')}, room for ${i.free} more` : 'On the frame'; $('#show-next').disabled = $('#clear').disabled = !usable || !i.photos;
  $('#erasing').hidden = !(usable && (i.erasing || i.replacing)); $('#erasing').textContent = !usable ? '' : [i.replacing && (i.busy ? 'A deleted photo is being replaced on the screen now.' : 'A deleted photo is still on the screen. It is replaced as soon as the frame can draw' + (i.battery_low || i.battery_locked ? '; its battery has to be charged first.' : '.')),
    i.erasing && 'Deleted photos are being erased from the memory. Leave the frame plugged in for a moment.'].filter(Boolean).join(' ');
  $('#settings').querySelectorAll('input,button').forEach(x => { x.disabled = !on || i.settings_ok === false; }); $('#settings-broken').hidden = !(on && i.settings_ok === false);
  $('#next-change').textContent = on && i.next_change_s >= 0 ? `Next change: ${new Date(Math.round(Date.now() / 60000 + i.next_change_s / 60) * 60000).toLocaleString([], { weekday: 'long', hour: '2-digit', minute: '2-digit' })}.` : '';
  showSoftware(); updateSendbar();
}
async function updateInfo() { const c = frame.client; if (!c) return; const i = await c.info(); if (frame.client !== c) return; if (i.mac !== frame.mac) { await drop(); throw new WrongFrame(`Another frame (${i.mac}) answered. Please connect again.`); } frame.info = i; showStatus(); if (!$('#tab-frame').hidden) await refreshGallery(); }
/** Another frame than last time: nothing remembered about the old one may be shown for the new one. */
function meet(mac) {
  if (frame.mac && frame.mac !== mac) { pictures.clear(); photos = []; frame.sentTo = ''; for (const p of queue) if (p.state === 'sent' || p.state === 'failed') setState(p, 'ready'); }
  frame.mac = mac;
}
/** expect: only this frame is acceptable. quiet: nobody has clicked, so only a frame that was connected here before. */
async function attach(port, { quiet = false, expect = reserved } = {}) {
  if (reserved && expect !== reserved) return false;
  if (connecting || frame.client || flashing || held) return !!frame.client && (!expect || frame.info.mac === expect);
  connecting = (async () => {
    const link = new SerialLink(port, lost); let client;
    try { client = await link.open(); } catch (e) { throw new Error(/already open|Failed to open/i.test(e.message) ? 'The frame is in use by another window or program. Close it and try again.' : e.message); }
    try {
      let info = await client.hello(6000); const mac = info.mac, same = i => { if (i.mac !== mac) throw new WrongFrame(`Another frame (${i.mac}) answered in the middle. It was left alone.`); return i; };
      if (info.product !== 'picpak-family') throw new Error('This device is not one of our frames.');
      if (expect && info.mac !== expect) throw new WrongFrame(`This is a different frame (${info.mac}), not ${expect}. It was left alone.`);
      if (quiet && !expect && !known.has(info.mac)) throw new WrongFrame('A frame that was not connected here before. Click "Connect frame" to use it.');
      if (info.proto !== VERSION) throw new Error('The software on this frame does not match this page. Please update it on the Software page.');
      for (let i = 0; info.update === 'trial' && !info.safe_mode && i < 15; i++) { await sleep(1000); info = same(await client.info()); }     // new software is still checking itself
      meet(info.mac); known.add(info.mac); names.set(info.mac, info.name); if (store.get('loader', '') === info.mac) store.set('loader', ''); Object.assign(frame, { link, client, info });
      if (info.safe_mode) { notice('The frame had a problem and started in safe mode. Your photos are safe. On the Software page, click "Check the frame" to repair it.', true); openTab('software'); return true; }
      if (info.store === 'error') notice(UNREADABLE, true); else if (info.settings_ok === false) notice('The settings of the frame cannot be read, so it uses the usual ones. You can reset them on the Settings page. The photos are not affected.', true);
      if (info.update === 'trial' || info.update === 'unknown') { notice('The frame has new software and has not finished checking it. Please wait a minute.', true); fillSettings(); return true; }
      try { await client.setTime(); } catch (e) { if (!(e instanceof FrameRefused)) throw e; console.warn(e); }          // the clock is not worth losing the connection
      frame.info = same(await client.info()); fillSettings(); return true;
    } catch (e) { await link.close(); frame.link = frame.client = null;
      if (e instanceof NoAnswer) throw new Error('The frame does not answer. If it still has its original software, open the Software page. Otherwise unplug it, plug it in again and press its button once.'); throw e; }
  })();
  showStatus();
  try { return await connecting; } catch (e) { console.warn(e); if (!quiet) notice(plain(e), true); return false; } finally { connecting = null; showStatus(); if (frame.client && !$('#tab-frame').hidden) refreshGallery(); }
}
function lost() { frame.link = frame.client = null; photos = []; askEnd?.(); showStatus(); refreshGallery(); if (!flashing) notice('The frame was disconnected. To connect again, plug it in and press its button once.', true); }
async function drop() { const l = frame.link; frame.link = frame.client = null; showStatus(); if (l) await l.close(); }
/** Ask for the frame in the browser's own list. Must follow a click. */
async function choosePort(more = '') {
  const d = $('#help'); $('#help-more').textContent = more; d.returnValue = '';
  return new Promise((res, rej) => {
    let port; d.onclose = () => res(port || null); $('#help-cancel').onclick = () => d.close();
    $('#help-go').onclick = async () => { try { port = await serial.requestPort({ filters: USB_FILTER }); d.close(); } catch (e) { if (e.name === 'NotFoundError') $('#help-more').textContent = 'Nothing chosen. If the list was empty, press the button on the frame once and try again. Some USB cables only charge: try another one.'; else { d.close(); rej(e); } } };
    d.showModal();
  });
}
async function connect() {
  if (reserved) { notice('The frame is starting again. Please wait a moment.'); return false; }
  if (held) { openTab('software'); return false; }
  if (!serial) { notice('Please open this page in Chrome or Edge to connect the frame.', true); return false; }
  const ports = await serial.getPorts(); if (ports.length === 1 && await attach(ports[0], { quiet: true })) return true;
  const port = await choosePort(); return port ? attach(port) : false;
}
$('#connect').onclick = guard(connect);
serial?.addEventListener('connect', async e => { await sleep(400); if (!flashing && !held) attach(e.target, { quiet: true }); });
serial?.getPorts().then(p => { if (p.length === 1) attach(p[0], { quiet: true }); });
setInterval(() => { const c = frame.client; if (c && !sending && !flashing && !document.hidden) c.info().then(i => { if (frame.client !== c) return; if (i.mac !== frame.mac) { drop(); return; } const o = frame.info; frame.info = i; showStatus(); if (['shown', 'photos', 'busy', 'pending', 'store', 'replacing'].some(k => o[k] !== i[k])) refreshGallery(); }).catch(() => {}); }, 5000);

// ---------- photos on the frame ----------
let galleryRun = 0;
async function refreshGallery() {
  const box = $('#gallery'), run = ++galleryRun; if ($('#tab-frame').hidden) return;
  if (!frame.client) { box.replaceChildren(el('p', { className: 'hint', textContent: 'Connect the frame to see its photos.' })); return; }
  if (frame.info.store === 'error') { photos = []; box.replaceChildren(el('p', { className: 'hint', textContent: UNREADABLE })); return; }
  if (!box.children.length || !box.querySelector('.item')) box.replaceChildren(el('p', { className: 'hint', textContent: 'Reading the photos from the frame…' }));
  try {
    const c = frame.client, list = await c.list(); if (run !== galleryRun || frame.client !== c) return; photos = list;
    box.replaceChildren(...photos.map(card)); if (!photos.length) box.append(el('p', { className: 'hint', textContent: 'There are no photos on the frame yet.' }));
    for (const p of photos) {
      let have = pictures.get(p.id);
      if (!have || have.crc !== p.crc) { const f = await c.read(p.id); if (run !== galleryRun || frame.client !== c) return; if (crc32(f) !== p.crc) { p.card.querySelector('.state').textContent = 'This photo is damaged. Please delete it.'; continue; } pictures.set(p.id, have = { crc: p.crc, frame: f }); }
      paint(p.canvas, have.frame, p.turns);
    }
  } catch (e) { if (run === galleryRun && frame.client) { console.warn(e); notice(plain(e), true); } }
}
function card(p, i) {
  const c = frame.client, on = frame.info.shown === p.id, busy = frame.info.pending === p.id; p.canvas = el('canvas', { width: 400, height: 300 });
  const e = el('div', { className: 'item' + (on ? ' showing' : ''), draggable: true }, el('div', { className: 'pic' }, p.canvas), el('div', { className: 'name', textContent: p.title || 'Photo', title: p.title }),
    el('div', { className: 'state' + (on ? ' ok' : ''), textContent: busy ? (frame.info.busy ? 'Being drawn now…' : 'Comes next…') : on ? 'On the screen now' : p.taken ? new Date(p.taken * 1000).toLocaleDateString([], { year: 'numeric', month: 'long', day: 'numeric' }) : '' }),
    el('div', { className: 'row' }, button('Show now', guard(async () => { await c.show(p.id); await updateInfo(); notice('The frame needs about 20 seconds to draw the photo.'); }), { disabled: on && !busy }),
      button('◀', () => move(i, i - 1), { disabled: i === 0, title: 'Earlier' }), button('▶', () => move(i, i + 1), { disabled: i === photos.length - 1, title: 'Later' }),
      button('Delete', guard(async () => { if (await askFor(() => frame.client === c && c, 'Delete this photo?', `"${p.title || 'Photo'}" will be deleted from ${who()}: out of its memory, and off its screen if it is shown there. The original on your computer stays.`, 'Delete')) { await sure(c); try { await c.remove(p.id); } finally { pictures.delete(p.id); await updateInfo(); } } }), { className: 'danger' })));
  e.ondragstart = x => { x.dataTransfer.setData('text/x-photo', i); x.dataTransfer.effectAllowed = 'move'; };
  e.ondragover = x => { if (x.dataTransfer.types.includes('text/x-photo')) { x.preventDefault(); e.classList.add('over'); } }; e.ondragleave = () => e.classList.remove('over');
  e.ondrop = x => { const from = x.dataTransfer.getData('text/x-photo'); if (from !== '') { x.preventDefault(); move(+from, i); } };
  return p.card = e;
}
const move = guard(async (from, to) => { if (from === to) return; const ids = photos.map(p => p.id), [x] = ids.splice(from, 1); ids.splice(to, 0, x); if (!frame.client) return; await frame.client.reorder(ids); await refreshGallery(); });
$('#show-next').onclick = guard(async () => { await frame.client.showNext(); await updateInfo(); });
$('#clear').onclick = guard(async () => { const c = frame.client; if (await askFor(() => frame.client === c && c, 'Delete all photos?', `All ${plural(frame.info.photos, 'photo')} on ${who()} will be deleted. This cannot be undone.`, 'Delete all')) { await sure(c); try { await c.clear(); } finally { pictures.clear(); await updateInfo(); } notice('All photos were deleted. The frame now erases them from its memory; leave it plugged in for a moment.'); } });

// ---------- settings ----------
const form = $('#settings');
function fillSettings() {
  const i = frame.info; form.elements.name.value = i.name; form.elements.interval.value = String(i.interval); form.elements.shuffle.checked = !!i.shuffle; form.elements.battery_mark.checked = !!i.battery_mark;
  form.elements.daily_at.value = `${String(Math.floor(i.daily_at / 60)).padStart(2, '0')}:${String(i.daily_at % 60).padStart(2, '0')}`;
}
form.elements.daily_at.onfocus = () => { form.elements.interval.value = '86400'; };
form.onsubmit = guard(async e => {
  e.preventDefault(); const f = form.elements, [h, m] = f.daily_at.value.split(':');
  frame.info = await frame.client.settings({ name: f.name.value, interval: f.interval.value, daily_at: +h * 60 + +m, shuffle: +f.shuffle.checked, battery_mark: +f.battery_mark.checked }); names.set(frame.mac, frame.info.name); fillSettings(); showStatus(); notice('Saved on the frame.');
});
$('#settings-reset').onclick = guard(async () => { const c = frame.client; if (await askFor(() => frame.client === c && c, 'Reset the settings?', `The settings of ${who()} go back to the usual ones: a new photo every day at 08:00. The photos stay.`, 'Reset')) { await sure(c); frame.info = await c.resetSettings(); fillSettings(); showStatus(); notice('The settings were reset.'); } });
$('#show-info').onclick = guard(async () => { await frame.client.showInfo(); notice('The frame needs about 20 seconds to draw the page. Press its button to go back to the photos.'); });
$$('[name=side]').forEach(r => { r.checked = +r.value === side; r.onchange = () => { side = +r.value; store.set('side', side); redrawAll(queue.filter(p => p.shape === 'portrait')).catch(e => notice(e.message, true)); }; });

// ---------- software ----------
const manifest = JSON.parse($('#fw-manifest').textContent), pkg = { manifest, files: { [manifest.app.file]: data('fw-app') } }, build = manifest.app.build;
let found = null;     // the frame that was looked at last: { mac, kind, receipt }
let held = null;      // its live connection, while it waits in the loader between the steps (with its original software it would fall asleep)
let fresh = null;     // the copy just read from it, still in memory: { mac, image, sha256 }
let copy = null;      // a copy that was saved, read back from the disk and found right: { mac, image }. Nothing else allows an installation.
const fileName = c => `picpak-original-${c.mac.replace(/:/g, '')}-${c.sha256.slice(0, 16)}.bin`;
let restarting = false;   // our software is starting again after a job: nothing is offered until it is connected
const forget = () => { found = held = fresh = copy = null; $('#sw-two').checked = false; };
$('#sw-two').onchange = () => showSoftware();
$('#about').textContent = `Page and frame software version ${manifest.version} (${build}).`; $('#licences').textContent = $('#licence-text').textContent;
$$('[data-save]').forEach(b => { b.onclick = () => { const a = el('a', { href: URL.createObjectURL(new Blob([$('#' + b.dataset.save).textContent], { type: 'text/plain' })), download: b.dataset.name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); }; });
function showSoftware() {
  const i = frame.info, on = !!frame.client, s = $('#sw-state'); if (flashing) return;
  $('#sw-stock').hidden = !(held && found?.kind === 'stock'); $('#sw-ours').hidden = found?.kind !== 'ours' || restarting; $('#sw-start').hidden = !!(held && found) || restarting;
  $('#sw-again').hidden = !fresh; $('#sw-again').textContent = copy ? 'Save a second copy…' : 'Save the copy again…'; $('#sw-backup').hidden = !!fresh;
  $('#sw-install').disabled = !copy || !$('#sw-two').checked; $('#sw-two').disabled = !copy;
  s.textContent = restarting ? 'The frame is starting again…' : found ? { stock: `Frame ${called(found.mac)}: original software.${found.receipt ? ' An installation was begun on it before: only the copy saved then can be used.' : ''}`, ours: `Frame ${called(found.mac)}: our software is installed.`, unknown: `Frame ${called(found.mac)}: this device has some other or damaged software. Nothing can be installed here. If you have the copy of its original software, you can go back to that below.` }[found.kind]
    : on ? (i.build === build ? `The frame has the newest software (version ${i.fw}).` : `The frame has version ${i.fw} (${i.build}). This page brings version ${manifest.version} (${build}).`) : 'Plug in the frame, press its button once, then click "Check the frame". Checking changes nothing.';
}
/** Run one job with a frame in its loader. `expect`: the address it must have; any other frame is let go. Afterwards the frame
 *  starts again, except between the steps of an installation. */
async function withLoader(first, expect, job, failed = '') {
  if (!serial) throw new Error('Please open this page in Chrome or Edge.');
  let f = held, port = f?.port || (frame.client && (!expect || frame.info.mac === expect) ? frame.link.port : null);
  if (f && expect && f.mac !== expect) throw new WrongFrame(`The connected frame is ${called(f.mac)}, not ${called(expect)}. Nothing was changed.`);
  if (!port) port = await choosePort((expect ? `This is about the frame ${called(expect)}. ` : '') + 'For a frame with its original software: hold the button down, plug in the cable, and let go after two seconds. Then choose it here.');
  if (!port || held !== f || flashing) return false;
  $('#notice').hidden = true; flashing = true; held = null; await drop();
  const box = $('#sw-progress'), bar = box.querySelector('progress'), step = t => { $('#sw-step').textContent = t; }, progress = p => { bar.value = p; };
  const controls = $$('#tab-software button, #tab-software input, #tab-software .button'); controls.forEach(b => { b.disabled = true; b.inert = true; });
  box.hidden = false; step(first); progress(0);
  let ok = false;
  try {
    if (!f) {
      f = new Flasher(port, pkg, t => console.debug(t));
      try { await f.open(expect); store.set('loader', f.mac); } catch (e) { if (e instanceof WrongFrame) throw e; console.warn(e); throw new Error('The frame cannot be reached. Unplug it, hold its button down, plug it in again, and let go after two seconds. Then try again.'); }
    }
    await job(f, step, progress); ok = true;
  } catch (e) { if (f?.changed && failed) e.message += ' ' + failed; throw e; } finally {
    if (f?.kind === 'stock' && f.mac && !f.changed && port.readable) { held = f; found = { mac: f.mac, kind: f.kind, receipt: f.receipt }; } else { await f?.finish(); if (!ok) forget(); }                       // the note about the loader goes when the frame answers again
    flashing = false; box.hidden = true; controls.forEach(b => { b.disabled = false; b.inert = false; }); showStatus();
  }
  return ok;
}
$('#sw-leave').onclick = guard(async () => { const f = held; forget(); await f?.finish(); store.set('loader', ''); showSoftware(); notice('Nothing was changed. The frame has started again with its original software.'); });
serial?.addEventListener('disconnect', () => { if (held && !flashing) { forget(); askEnd?.(); showSoftware(); notice('The frame was disconnected. Nothing was changed, but it is still waiting for the computer and will empty its battery. Plug it in again, click "Check the frame", then "Stop here, change nothing".', true); } });
/** Our software starts after a job. Only this frame may connect meanwhile. `want`: { slot, build } that has to be running then.
 *  -> 'ok', or what is wrong: 'gone', 'safe', 'trial', 'back'. Nothing but 'ok' may be called a success. */
async function reconnect(mac, first, want) {
  restarting = true; reserved = mac; showSoftware();
  try {
    for (let i = 0; i < 5 && !(frame.client && frame.info.mac === mac); i++) {
      await sleep(i ? 2000 : 3500); if (frame.client && frame.info.mac !== mac) await drop();
      const now = await serial.getPorts(); for (const p of now.includes(first) ? [first, ...now.filter(x => x !== first)] : now) if (await attach(p, { quiet: true, expect: mac })) break;
    }
    const c = frame.client; if (!c) return 'gone'; const i = await c.info().catch(() => null); if (!i || frame.client !== c || i.mac !== mac) return 'gone'; frame.info = i; showStatus();
    return i.safe_mode ? 'safe' : i.update !== 'confirmed' ? 'trial' : want && (i.build !== want.build || i.partition !== 'ota_' + want.slot) ? 'back' : 'ok';
  } finally { restarting = false; reserved = null; showSoftware(); }
}
/** Say how an installation or update has ended. */
function outcome(how, mac, good) {
  const f = called(mac), t = { ok: good, back: `The new version did not work on the frame ${f}, so it went back to the software it had before. Its photos are still there.`, safe: `The frame ${f} started in safe mode: the new software has a problem with it. The photos are safe. Please click "Check the frame" and update once more, or go back to the original software.`,
    trial: `The frame ${f} has not finished checking its new software. Leave it plugged in and look here again in a minute. Until then it is not certain that the new version stays.`, gone: `Everything was written, but the frame ${f} has not been seen again yet, so it is not certain that the new version works. Press its button once and click "Connect frame".` };
  notice(t[how], how !== 'ok');
}
const portOf = () => held?.port || frame.link?.port;

$('#sw-check').onclick = guard(async () => {
  forget(); let port, seen;
  if (await withLoader('Looking at the frame…', null, async f => { port = f.port; seen = found = { mac: f.mac, kind: f.kind, receipt: f.receipt }; }) && seen.kind === 'ours') { if (await reconnect(seen.mac, port) === 'gone') notice('To connect the frame, press its button once and click "Connect frame".'); found = seen; }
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
  if (await withLoader('Installing…', mac, async (x, step, progress) => { want = await x.install(c.image, progress); }, 'The frame starts with its original software. Check it again to repeat the installation; your copy stays valid.')) { forget(); outcome(await reconnect(mac, port, want), mac, 'Installed. The frame now draws its welcome page, which takes about 20 seconds.'); }
});
$('#sw-update').onclick = guard(async () => {
  const mac = found?.mac; if (!mac) return;
  if (!frame.client || frame.info.mac !== mac) throw new Error(`Please connect the frame ${called(mac)} first: it has to say which of its programs is running. Press its button once and click "Connect frame".`);
  await sure(frame.client); const i = await frame.client.info(), running = { slot: Number(i.partition.slice(-1)), build: i.build, confirmed: i.update === 'confirmed' }, port = portOf(); let used = port, want;
  if (await withLoader('Updating…', mac, async (f, step, progress) => { used = f.port; want = await f.update(progress, running); }, 'The frame starts with the version it had. Photos and settings are untouched. Please try again.')) {
    forget(); outcome(await reconnect(mac, used, want), mac, 'Updated. The photos are still on the frame.'); }
});
$('#sw-restore').onchange = guard(async e => {
  const file = e.target.files[0]; e.target.value = ''; if (!file) return; const image = await readFile(file), { mac } = await verifyCopy(image, null);
  if (frame.client && frame.info.mac !== mac) throw new Error(`This copy belongs to the frame ${called(mac)}, but ${who()} is connected. Nothing was changed.`);
  const at = frame.client || held; if (!await (at ? askFor(() => frame.client || held, ...goBack(mac)) : ask(...goBack(mac)))) return;
  if (await withLoader('Writing the original software…', mac, (f, step, progress) => f.restore(image, progress), 'Do not worry: click "Choose the copy" again with the same file, and it continues where it stopped.')) { forget(); store.set('loader', ''); notice(`The frame ${called(mac)} has its original software again, checked byte for byte.`); showSoftware(); }
});
const goBack = mac => ['Go back to the original software?', `Everything on the frame ${called(mac)} will be replaced by its copy, and all photos on it will be gone. This takes several minutes.`, 'Go back'];

openTab('photos'); showStatus();
if (store.get('loader', '')) notice(`The frame ${called(store.get('loader', ''))} was last seen waiting for the computer, and this empties its battery. Plug it in, open the Software page and click "Check the frame".`, true);
 document.body.dataset.ready = '1';
