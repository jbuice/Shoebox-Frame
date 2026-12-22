// SPDX-License-Identifier: MIT
import { METHODS, render, uprightSize } from './pixels.js';
import { cropRect, settle, EDGE } from './crop.js';
import { crc32, NoAnswer, FrameRefused, VERSION } from './protocol.js';
import { decodeHeic } from './heic.js';
import { findFaces, loadWeights } from './faces.js';
import { loadPhoto, thaw, freeze, compose, recrop, rotate, photoSize, frameSize, BORDERS, LOOK } from './photo.js';
import { SerialLink, USB_FILTER } from './link.js';
import { Flasher, checkBackup } from './flasher.js';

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
const plain = e => (e instanceof FrameRefused && e.status === 4 ? 'The frame is full. Delete some photos first.' : e instanceof NoAnswer ? 'The frame does not answer. Unplug it, plug it in again and press its button once.' : e?.message || String(e));
const guard = f => async (...a) => { try { return await f(...a); } catch (e) { console.warn(e); notice(plain(e), true); } };
function ask(title, text, yes) {
  const d = $('#ask'); d.querySelector('h2').textContent = title; d.querySelector('p').textContent = text;
  const b = d.querySelector('[value=yes]'); b.textContent = yes;
  return new Promise(res => { d.returnValue = 'no'; d.onclose = () => res(d.returnValue === 'yes'); d.querySelectorAll('button').forEach(x => { x.onclick = () => d.close(x.value); }); d.showModal(); });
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
  let worker, n = 0, direct; const open = new Map(), wasm = data('heic-wasm'), weights = data('face-weights');
  const local = async m => {
    direct ??= { wasm: await WebAssembly.compile(wasm), weights: loadWeights(weights) };
    return m.type === 'heic' ? decodeHeic(new Uint8Array(m.file), direct.wasm) : findFaces(m.rgba, m.w, m.h, direct.weights);
  };
  try {
    worker = new Worker(URL.createObjectURL(new Blob([$('#worker-js').textContent], { type: 'text/javascript' })));
    worker.onmessage = ({ data: m }) => { const j = open.get(m.id); open.delete(m.id); m.error ? j?.no(new Error(m.error)) : j?.yes(m.ok); };
    worker.onerror = () => { worker = null; for (const j of open.values()) local(j.m).then(j.yes, j.no); open.clear(); };
    worker.postMessage({ type: 'init', wasm: wasm.buffer.slice(0), weights: weights.buffer.slice(0) });
  } catch { worker = null; }
  const run = m => (worker ? new Promise((yes, no) => { m.id = ++n; open.set(m.id, { yes, no, m }); worker.postMessage(m); }) : local(m));
  return { heic: async file => { try { return await run({ type: 'heic', file }); } catch (e) { throw new Error('This iPhone photo could not be opened (' + e.message + ').'); } }, faces: (rgba, w, h) => run({ type: 'faces', rgba, w, h }) };
})();

// ---------- the queue ----------
const queue = []; let side = +store.get('side', 1) === 3 ? 3 : 1, sending = false, loading = 0;
function paint(canvas, frame, turns) {
  const [w, h] = uprightSize(turns); if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
  canvas.getContext('2d').putImageData(new ImageData(render(frame, turns), w, h), 0, 0);
}
/** The case of the frame covers the outermost pixels of the screen. */
function drawCase(canvas) { const g = canvas.getContext('2d'), { width: w, height: h } = canvas; g.fillStyle = '#f3eee4'; g.fillRect(0, 0, w, EDGE); g.fillRect(0, h - EDGE, w, EDGE); g.fillRect(0, 0, EDGE, h); g.fillRect(w - EDGE, 0, EDGE, h); }
async function redrawAll(list) { for (const p of list) { while (!p.src) await thaw(p); redraw(p); if (p !== cur) freeze(p); } }
function redraw(p) { p.stale = false; Object.assign(p, compose(p, side)); paint(p.canvas, p.frame, p.turns); if (p.state === 'sent' || p.state === 'failed') setState(p, 'ready'); }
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
async function addFiles(files) {
  openTab('photos');
  for (const f of files) {
    const wait = el('div', { className: 'item' }, el('div', { className: 'pic', textContent: 'Opening…' }), el('div', { className: 'name', textContent: f.name })); $('#queue').append(wait);
    loading++; updateSendbar();
    try { const p = await loadPhoto(f, jobs); queue.push(p); addCard(p); wait.replaceWith(p.card); await redrawAll([p]); setState(p, 'ready'); }
    catch (e) { console.warn(e); wait.replaceChildren(el('div', { className: 'pic', textContent: '😕' }), el('div', { className: 'name', textContent: f.name }), el('div', { className: 'state bad', textContent: e.message }), button('Remove', () => wait.remove())); }
    finally { loading--; updateSendbar(); }
  }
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
  const n = toSend().length; $('#sendbar').hidden = $('#tab-photos').hidden || !(queue.length || loading);
  $('#send').disabled = sending || loading > 0 || !n; $('#clear-queue').disabled = sending || loading > 0; $('#send').textContent = n ? `Send ${plural(n, 'photo')} to the frame` : 'All sent';
  if (!sending) $('#send-text').textContent = loading ? 'Opening photos…' : n ? `${plural(n, 'photo')} ready` : 'All photos are on the frame.';
}
$('#clear-queue').onclick = () => { queue.length = 0; $('#queue').replaceChildren(); updateSendbar(); };
$('#send').onclick = guard(async () => {
  if (!frame.client && !await connect()) return;
  const list = toSend(); if (list.length > frame.info.free) { notice(`There is room for ${plural(frame.info.free, 'more photo')} on the frame, and you want to send ${list.length}. Delete some photos on the frame, or remove some here.`, true); return; }
  sending = true; const bar = $('#send-progress'); bar.hidden = false; let first = 0, done = 0;
  try {
    for (const p of list) {
      $('#send-text').textContent = `Sending photo ${done + 1} of ${list.length}…`; setState(p, 'sending'); updateSendbar();
      const put = () => frame.client.upload(p.frame, { title: p.name, taken: p.taken, turns: p.turns }, f => { bar.value = (done + f) / list.length; });
      let id;
      try { id = await put().catch(e => { if (e instanceof NoAnswer || (e instanceof FrameRefused && e.status === 5)) return put(); throw e; }); }
      catch (e) { setState(p, 'failed', plain(e)); throw e; }
      pictures.set(id, { crc: crc32(p.frame), frame: p.frame }); first ||= id; done++; setState(p, 'sent');
      if (done === 1 && $('#show-new').checked) await frame.client.show(id);
    }
    notice(`${plural(done, 'photo')} sent and checked.` + ($('#show-new').checked ? ' The frame needs about 20 seconds to draw the new photo.' : ''));
  } finally { sending = false; bar.hidden = true; updateSendbar(); if (frame.client) await updateInfo(); }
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
$('#look-all').onclick = guard(async () => { const others = queue.filter(p => p !== cur); for (const p of others) p.look = { ...cur.look }; $('#look-all').disabled = true; try { await redrawAll(others); } finally { $('#look-all').disabled = false; } $('#look-all').textContent = '✓ Done'; setTimeout(() => { $('#look-all').textContent = 'Same look for all photos'; }, 1500); });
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
const frame = { link: null, client: null, info: null }, pictures = new Map(); let photos = [], connecting = null, flashing = false;
const serial = navigator.serial; $('#unsupported').hidden = !!serial;
function showStatus() {
  const i = frame.info, on = !!frame.client; $('#dot').className = on ? (i.battery_low ? 'low' : 'on') : '';
  $('#status-text').textContent = !on ? (connecting ? 'Connecting…' : 'Not connected') : `${i.name || 'Frame'} · ${i.battery_mv < 0 ? '' : `battery ${i.battery_pct} % · `}${plural(i.photos, 'photo')}`;
  $('#connect').hidden = on || !!connecting || !serial;
  $('#frame-title').textContent = on ? `On the frame: ${plural(i.photos, 'photo')}, room for ${i.free} more` : 'On the frame'; $('#show-next').disabled = $('#clear').disabled = !on || !i.photos;
  $('#settings').querySelectorAll('input,button').forEach(x => { x.disabled = !on; });
  $('#next-change').textContent = on && i.next_change_s >= 0 ? `Next change: ${new Date(Math.round(Date.now() / 60000 + i.next_change_s / 60) * 60000).toLocaleString([], { weekday: 'long', hour: '2-digit', minute: '2-digit' })}.` : '';
  showSoftware();
}
async function updateInfo() { frame.info = await frame.client.info(); showStatus(); if (!$('#tab-frame').hidden) await refreshGallery(); }
async function attach(port, quiet) {
  if (connecting || frame.client || flashing || held) return !!frame.client;
  connecting = (async () => {
    const link = new SerialLink(port, lost); let client;
    try { client = await link.open(); } catch (e) { throw new Error(/already open|Failed to open/i.test(e.message) ? 'The frame is in use by another window or program. Close it and try again.' : e.message); }
    try {
      const info = await client.hello(6000);
      if (info.product !== 'picpak-family') throw new Error('This device is not one of our frames.');
      if (info.proto !== VERSION) throw new Error('The software on this frame does not match this page. Please update it on the Software page.');
      Object.assign(frame, { link, client, info });
      if (info.safe_mode) { notice('The frame had a problem and started in safe mode. Your photos are safe. On the Software page, click "Check the frame" to repair it.', true); openTab('software'); return true; }
      await client.setTime(); frame.info = await client.info(); fillSettings(); return true;
    } catch (e) { await link.close(); frame.link = frame.client = null;
      if (e instanceof NoAnswer) throw new Error('The frame does not answer. If it still has its original software, open the Software page. Otherwise unplug it, plug it in again and press its button once.'); throw e; }
  })();
  showStatus();
  try { return await connecting; } catch (e) { console.warn(e); if (!quiet) notice(plain(e), true); return false; } finally { connecting = null; showStatus(); if (frame.client && !$('#tab-frame').hidden) refreshGallery(); }
}
function lost() { frame.link = frame.client = null; photos = []; showStatus(); refreshGallery(); if (!flashing) notice('The frame was disconnected. To connect again, plug it in and press its button once.', true); }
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
  if (held) { openTab('software'); return false; }
  if (!serial) { notice('Please open this page in Chrome or Edge to connect the frame.', true); return false; }
  const known = await serial.getPorts(); if (known.length === 1 && await attach(known[0], true)) return true;
  const port = await choosePort(); return port ? attach(port) : false;
}
$('#connect').onclick = guard(connect);
serial?.addEventListener('connect', async e => { await sleep(400); if (!flashing && !held) attach(e.target, true); });
serial?.getPorts().then(p => { if (p.length === 1) attach(p[0], true); });
setInterval(() => { if (frame.client && !sending && !flashing && !document.hidden) frame.client.info().then(i => { const o = frame.info; frame.info = i; showStatus(); if (o.shown !== i.shown || o.photos !== i.photos || o.busy !== i.busy || o.pending !== i.pending) refreshGallery(); }).catch(() => {}); }, 5000);

// ---------- photos on the frame ----------
let galleryRun = 0;
async function refreshGallery() {
  const box = $('#gallery'), run = ++galleryRun; if ($('#tab-frame').hidden) return;
  if (!frame.client) { box.replaceChildren(el('p', { className: 'hint', textContent: 'Connect the frame to see its photos.' })); return; }
  if (!box.children.length || !box.querySelector('.item')) box.replaceChildren(el('p', { className: 'hint', textContent: 'Reading the photos from the frame…' }));
  try {
    const c = frame.client; photos = await c.list(); if (run !== galleryRun) return;
    box.replaceChildren(...photos.map(card)); if (!photos.length) box.append(el('p', { className: 'hint', textContent: 'There are no photos on the frame yet.' }));
    for (const p of photos) {
      let have = pictures.get(p.id);
      if (!have || have.crc !== p.crc) { const f = await c.read(p.id); if (run !== galleryRun) return; if (crc32(f) !== p.crc) { p.card.querySelector('.state').textContent = 'This photo is damaged. Please delete it.'; continue; } pictures.set(p.id, have = { crc: p.crc, frame: f }); }
      paint(p.canvas, have.frame, p.turns);
    }
  } catch (e) { if (run === galleryRun && frame.client) { console.warn(e); notice(plain(e), true); } }
}
function card(p, i) {
  const c = frame.client, on = frame.info.shown === p.id, busy = frame.info.busy && on || frame.info.pending === p.id; p.canvas = el('canvas', { width: 400, height: 300 });
  const e = el('div', { className: 'item' + (on ? ' showing' : ''), draggable: true }, el('div', { className: 'pic' }, p.canvas), el('div', { className: 'name', textContent: p.title || 'Photo', title: p.title }),
    el('div', { className: 'state' + (on ? ' ok' : ''), textContent: busy ? 'Being drawn now…' : on ? 'On the screen now' : p.taken ? new Date(p.taken * 1000).toLocaleDateString([], { year: 'numeric', month: 'long', day: 'numeric' }) : '' }),
    el('div', { className: 'row' }, button('Show now', guard(async () => { await c.show(p.id); await updateInfo(); notice('The frame needs about 20 seconds to draw the photo.'); }), { disabled: on && !busy }),
      button('◀', () => move(i, i - 1), { disabled: i === 0, title: 'Earlier' }), button('▶', () => move(i, i + 1), { disabled: i === photos.length - 1, title: 'Later' }),
      button('Delete', guard(async () => { if (await ask('Delete this photo?', `"${p.title || 'Photo'}" will be removed from the frame. The original on your computer stays.`, 'Delete')) { await c.remove(p.id); pictures.delete(p.id); await updateInfo(); } }), { className: 'danger' })));
  e.ondragstart = x => { x.dataTransfer.setData('text/x-photo', i); x.dataTransfer.effectAllowed = 'move'; };
  e.ondragover = x => { if (x.dataTransfer.types.includes('text/x-photo')) { x.preventDefault(); e.classList.add('over'); } }; e.ondragleave = () => e.classList.remove('over');
  e.ondrop = x => { const from = x.dataTransfer.getData('text/x-photo'); if (from !== '') { x.preventDefault(); move(+from, i); } };
  return p.card = e;
}
const move = guard(async (from, to) => { if (from === to) return; const ids = photos.map(p => p.id), [x] = ids.splice(from, 1); ids.splice(to, 0, x); await frame.client.reorder(ids); await refreshGallery(); });
$('#show-next').onclick = guard(async () => { await frame.client.showNext(); await updateInfo(); });
$('#clear').onclick = guard(async () => { if (await ask('Delete all photos?', `All ${plural(frame.info.photos, 'photo')} on the frame will be deleted. This cannot be undone.`, 'Delete all')) { await frame.client.clear(); pictures.clear(); await updateInfo(); notice('All photos were deleted.'); } });

// ---------- settings ----------
const form = $('#settings');
function fillSettings() {
  const i = frame.info; form.elements.name.value = i.name; form.elements.interval.value = String(i.interval); form.elements.shuffle.checked = !!i.shuffle; form.elements.battery_mark.checked = !!i.battery_mark;
  form.elements.daily_at.value = `${String(Math.floor(i.daily_at / 60)).padStart(2, '0')}:${String(i.daily_at % 60).padStart(2, '0')}`;
}
form.elements.daily_at.onfocus = () => { form.elements.interval.value = '86400'; };
form.onsubmit = guard(async e => {
  e.preventDefault(); const f = form.elements, [h, m] = f.daily_at.value.split(':');
  frame.info = await frame.client.settings({ name: f.name.value, interval: f.interval.value, daily_at: +h * 60 + +m, shuffle: +f.shuffle.checked, battery_mark: +f.battery_mark.checked }); fillSettings(); showStatus(); notice('Saved on the frame.');
});
$('#show-info').onclick = guard(async () => { await frame.client.showInfo(); notice('The frame needs about 20 seconds to draw the page. Press its button to go back to the photos.'); });
$$('[name=side]').forEach(r => { r.checked = +r.value === side; r.onchange = () => { side = +r.value; store.set('side', side); redrawAll(queue.filter(p => p.shape === 'portrait')).catch(e => notice(e.message, true)); }; });

// ---------- software ----------
const manifest = JSON.parse($('#fw-manifest').textContent);
const pkg = { manifest, files: Object.fromEntries(['bootloader', 'partition_table', 'app'].map(k => [manifest[k].file, data('fw-' + k)])) };
const build = $('#fw-build').textContent.trim(); let found = null, haveCopy = false;
$('#about').textContent = `Page and frame software version ${manifest.version} (${build}).`; $('#licences').textContent = $('#licence-text').textContent;
function showSoftware() {
  const i = frame.info, on = !!frame.client, s = $('#sw-state'); if (flashing) return;
  $('#sw-stock').hidden = found?.kind !== 'stock'; $('#sw-ours').hidden = found?.kind !== 'ours'; $('#sw-install').disabled = !haveCopy; $('#sw-start').hidden = !!found;
  s.textContent = found ? { stock: `Frame ${found.mac}: original software.`, ours: `Frame ${found.mac}: our software is installed.`, unknown: `Frame ${found.mac}: this device has some other software. Nothing can be installed here.` }[found.kind]
    : on ? (i.build === build ? `The frame has the newest software (version ${i.fw}).` : `The frame has version ${i.fw} (${i.build}). This page brings version ${manifest.version} (${build}).`) : 'Plug in the frame, press its button once, then click "Check the frame". Checking changes nothing.';
}
let lastPort = null;
let held = null;      // a frame with its original software stays in the loader between the steps, or it would fall asleep
/** Run one job with the frame in its loader. Afterwards the frame starts again, except between the steps of an installation. */
async function withLoader(first, job) {
  if (!serial) throw new Error('Please open this page in Chrome or Edge.');
  let f = held, port = held?.port || lastPort || frame.link?.port; held = null;
  if (!port) { const known = await serial.getPorts(); port = known.length === 1 ? known[0] : null; }
  if (!port) port = await choosePort('For a frame with its original software: hold the button down, plug in the cable, and let go after two seconds. Then choose it here.');
  if (!port) return;
  $('#notice').hidden = true; flashing = true; await drop(); lastPort = port;
  const box = $('#sw-progress'), bar = box.querySelector('progress'), step = t => { $('#sw-step').textContent = t; }, progress = p => { bar.value = p; };
  const controls = $$('#tab-software button, #tab-software input, #tab-software .button'); controls.forEach(b => { b.disabled = true; b.inert = true; });
  box.hidden = false; step(first); progress(0);
  let ok = false;
  try {
    if (!f) {
      f = new Flasher(port, pkg, t => console.debug(t));
      try { await f.open(); } catch (e) { if (/PICPAK/.test(e.message)) throw e; console.warn(e); lastPort = null; throw new Error('The frame cannot be reached. Unplug it, hold its button down, plug it in again, and let go after two seconds. Then try again.'); }
    }
    if (found && found.mac !== f.mac) { found = null; haveCopy = false; throw new Error('This is a different frame than before. Please check it again.'); }
    await job(f, step, progress); ok = true;
  } catch (e) { found = null; haveCopy = false; throw e; } finally {
    if (ok && f.kind === 'stock' && !f.changed) held = f; else await f?.finish();
    flashing = false; box.hidden = true; controls.forEach(b => { b.disabled = false; b.inert = false; }); showSoftware();
  }
  return ok;
}
$('#sw-leave').onclick = guard(async () => { const f = held; held = null; found = null; haveCopy = false; lastPort = null; await f?.finish(); showSoftware(); notice('Nothing was changed. The frame has started again with its original software.'); });
serial?.addEventListener('disconnect', () => { if (held && !flashing) { held = null; found = null; haveCopy = false; lastPort = null; showSoftware(); notice('The frame was disconnected. Nothing was changed, but it is still waiting for the computer and will empty its battery. Plug it in again, click "Check the frame", then "Stop here, change nothing".', true); } });
/** Our software starts after a job: connect to it. The computer may need a moment to see the frame again. */
async function reconnect() {
  const p = lastPort; found = null; lastPort = null;
  for (let i = 0; i < 4 && !frame.client; i++) { await sleep(i ? 2000 : 3500); const now = await serial.getPorts(); if (now.length) await attach(now.includes(p) ? p : now[now.length - 1], true); }
  if (!frame.client) notice('The software is on the frame. To connect, press the button on the frame once and click "Connect frame".');
  showSoftware();
}

$('#sw-check').onclick = guard(async () => {
  haveCopy = false; found = null;
  if (await withLoader('Looking at the frame…', async f => { found = { mac: f.mac, kind: f.kind }; }) && found.kind === 'ours') { const keep = found; await reconnect(); found = keep; }
  showSoftware();
});
$('#sw-backup').onclick = guard(async () => {
  const name = `picpak-original-${found.mac.replace(/:/g, '')}.bin`; let file = null;
  if (window.showSaveFilePicker) { try { file = await showSaveFilePicker({ suggestedName: name }); } catch (e) { if (e.name === 'AbortError') return; } }
  await withLoader('Saving a copy of the original software. This takes several minutes…', async (f, step, progress) => {
    const t0 = Date.now(), image = await f.backup(p => { progress(p); const left = p > 0.03 ? Math.ceil((Date.now() - t0) / p * (1 - p) / 60000) : 0; step('Saving a copy of the original software' + (left ? `, about ${plural(left, 'minute')} left…` : '…')); });
    const bad = checkBackup(image, f.mac); if (bad) throw new Error('The copy is not usable: ' + bad);
    if (file) { const w = await file.createWritable(); await w.write(image); await w.close(); const back = new Uint8Array(await (await file.getFile()).arrayBuffer()); if (back.length !== image.length || crc32(back) !== crc32(image)) throw new Error('The copy was not written correctly. Is the disk full?'); }
    else { const a = el('a', { href: URL.createObjectURL(new Blob([image])), download: name }); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); }
    haveCopy = true;
  });
  showSoftware(); if (haveCopy) notice(`The copy "${name}" was saved and checked. Keep it in a safe place. Now you can install the new software.`);
});
$('#sw-have').onchange = guard(async e => { const f = e.target.files[0]; e.target.value = ''; if (!f) return; const bad = checkBackup(new Uint8Array(await f.arrayBuffer()), found.mac); if (bad) throw new Error(bad); haveCopy = true; showSoftware(); notice('This is the right copy. Now you can install the new software.'); });
$('#sw-install').onclick = guard(async () => {
  if (!haveCopy || !await ask('Install the new software?', `The original software of frame ${found.mac} will be replaced. The photos that are on it now will be gone. It takes about a minute.`, 'Install')) return;
  if (await withLoader('Installing…', async (f, step, progress) => { if (f.kind !== 'stock') throw new Error('This frame does not have its original software any more. Please check it again.'); await f.install(progress); })) { haveCopy = false; await reconnect(); if (frame.client) notice('Installed. The frame now draws its welcome page, which takes about 20 seconds.'); }
});
$('#sw-update').onclick = guard(async () => { if (await withLoader('Updating…', (f, step, progress) => f.update(progress))) { await reconnect(); if (frame.client) notice(frame.info.build === build ? 'Updated. The photos are still on the frame.' : 'The frame went back to its previous software. Please try again.', frame.info.build !== build); } });
$('#sw-restore').onchange = guard(async e => {
  const file = e.target.files[0]; e.target.value = ''; if (!file) return; const image = new Uint8Array(await file.arrayBuffer()), bad = checkBackup(image, null); if (bad) throw new Error(bad);
  if (!await ask('Go back to the original software?', 'Everything on the frame will be replaced by the copy. This takes several minutes.', 'Go back')) return;
  if (await withLoader('Writing the original software…', (f, step, progress) => f.restore(image, progress))) { found = null; lastPort = null; notice('The frame has its original software again.'); showSoftware(); }
});

openTab('photos'); showStatus(); document.body.dataset.ready = '1';
