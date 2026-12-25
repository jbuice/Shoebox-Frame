// SPDX-License-Identifier: MIT
// Many short lives of the page. In each somebody does a few things with a frame, one right after the other, and something goes wrong meanwhile: a question or an answer gets lost, comes late or
// twice, a change fails, the cable comes out at any moment, another frame is plugged in, the frame starts again or draws something by itself, the power fails during an update, the page is
// opened again.      luck.mjs [name...]     LIVES=1000: so many of them. SEED=17: only this one, and everything that happens in it is printed. KIND=sides: only lives of this kind
// The observer looks at the simulated frames themselves. It knows nothing of how the page decides, and holds it to its words:
//   - a card gets the mark "sent" only while this picture is on the connected frame, to be hung there the way the card shows it, on the side that the Settings page shows;
//   - an upright photo is only stored for the side that somebody has chosen for that frame, or that all upright photos there have; if these two differ, or a side was chosen while no frame was
//     connected and it is not the one of the frame that comes, somebody has said which one is right before anything is stored. Only photos for the other side are said to stand on their heads;
//   - what is not sent is not left out without a word;
//   - "sent and checked", "Saved", "were reset", "are deleted", "Updated", "as before", "Nothing was changed" and their like are true in the moment in which they appear;
//   - whenever the page has come to rest, its marks, numbers, gallery, settings and version are those of the frame, or it shows none; what only stands in the form is called "not saved yet",
//     and no frame that is connected is said to be waiting still;
//   - the reset line is only pulled while the frame is held for that (before 1.4: not if it drew when it was asked last), and an update writes the other half and the start records, nothing else;
//   - no picture gets on a frame twice for the same side, and an old one is only deleted for a new one that is there. And in the end, when everything works again, all that is in the list is there, and the update is possible.
import { check, log } from './common.mjs';
import { A, B, frameOf, run } from './frames.mjs';
import { SimFrame, ourImage } from '../helpers/frame.mjs';
import { SLOTS, SLOT_SIZE, USUAL, noteOf, program } from '../helpers/sim.mjs';
import { writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { crc32 } from 'node:zlib';
const ONE = process.env.SEED ? +process.env.SEED : null, LIVES = +(process.env.LIVES || 360), EACH = 60, PAGES = 4, FAST = 8, MACS = [A, B], sleep = ms => new Promise(r => setTimeout(r, ms));
const C = { info: 1, begin: 0x10, data: 0x11, end: 0x12, abort: 0x13, list: 0x20, read: 0x21, delete: 0x30, order: 0x31, clear: 0x32, show: 0x40, settings: 0x50, time: 0x51, reset: 0x52, loader: 0x61 }, NAMES = ['tree', 'house', 'boat', 'wide', 'upright', 'upright', 'high'];
const kept = new Map(), once = (k, f) => { if (!kept.has(k)) kept.set(k, f()); return kept.get(k); }, image = fw => once(fw, () => ourImage(A, { fw, both: true })), brought = v => once('new ' + v, () => program('picpak_family', v, 40000, 9));
const KEPT = Object.keys(USUAL).filter(k => k !== 'zone'), pick = i => JSON.stringify(KEPT.map(k => i?.[k])), clock = m => `${String(Math.floor(m / 60)).padStart(2, '0')}:${String(m % 60).padStart(2, '0')}`, title = p => new TextDecoder().decode(Uint8Array.from(p.title));
/** The picture as somebody sees it who stands before the frame, as one number: the same picture, hung the same way, has the same one. After docs/PROTOCOL.md, "Picture format". */
const seen = new WeakMap(), seenAs = ({ data, turns }) => {
  const all = seen.get(data) ?? seen.set(data, {}).get(data); if (all[turns]) return all[turns]; const w = turns % 2 ? 300 : 400; let n = w;
  for (let y = 0; y < 700 - w; y++) for (let x = 0; x < w; x++) { const [a, b] = turns === 0 ? [x, y] : turns === 1 ? [399 - y, x] : turns === 2 ? [399 - x, 299 - y] : [y, 299 - x]; n = Math.imul(n ^ (data[(299 - b) * 100 + (a >> 2)] >> (6 - 2 * (a & 3)) & 3), 16777619) >>> 0; }
  return all[turns] = n;
};

/** The same photo, made for a frame that stands on its other side: every dot is in the opposite place. */
const overturned = p => { const data = Uint8Array.from([...p.data].reverse().map(b => (b & 3) << 6 | (b & 12) << 2 | b >> 2 & 12 | b >> 6)); return { ...p, turns: 4 - p.turns, data, crc: crc32(data) }; }, upright = p => !!(p.turns & 1), hung = p => `${seenAs(p)}/${p.turns}`, SIDE = { 1: 'right', 3: 'left' };

/** What runs in the page. It shows the observer every message, every new mark and every click in the moment in which they come, and says at any time what somebody sees there. */
const inPage = () => {
  const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)], post = Worker.prototype.postMessage, seen = e => !!e && e.getClientRects().length > 0, text = s => (seen($(s)) ? $(s).textContent.trim() : '');
  Worker.prototype.postMessage = function (m, ...r) { if (m.type === 'faces') setTimeout(() => this.onmessage({ data: { id: m.id, ok: [] } })); else post.call(this, m, ...r); };      // searching for faces would take most of the time
  const looks = c => { const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; let n = c.width; for (let i = 0; i < d.length; i += 4) n = Math.imul(n ^ (d[i] < 80 ? 0 : d[i] < 185 ? 3 : d[i + 2] < 130 ? 2 : 1), 16777619) >>> 0; return n; };
  const cards = () => $$('#queue .item').map(e => { const s = e.querySelector('.state'); return { e, name: e.querySelector('.name').textContent, text: s?.textContent ?? '', ok: !!s?.classList.contains('ok') }; }), plain = ({ e, ...c }) => { const v = e.querySelector('canvas'); return { ...c, as: v ? looks(v) : 0, tall: !!v && v.height > v.width }; };
  const to = () => (/not connected|connecting/i.test($('#status-text').textContent) ? '' : /(..:){5}../.exec($('#frame-id').textContent)?.[0] ?? '');
  const form = () => { const f = $('#settings').elements, r = [...f.interval].find(x => x.checked), tick = x => (x.indeterminate ? null : +x.checked); return { interval: r ? +r.value : null, shuffle: tick(f.shuffle), battery_mark: tick(f.battery_mark), name: f.name.value, daily_at: f.daily_at.value }; };
  const side = () => +$('[name=side]:checked').value, todo = () => cards().filter(c => /^(Ready to send|Not sent|No clear answer|The frame cannot say)/.test(c.text)).length;
  window.__look = () => ({ side: side(), status: $('#status-text').textContent, to: to(), said: text('#notice span'), cards: cards().map(plain), form: form(), unsaved: !!$('#unsaved') && !$('#unsaved').hidden, tab: $('nav [aria-selected=true]').dataset.tab, empty: $('#gallery').textContent,
    gallery: $$('#gallery .item').map(e => ({ name: e.querySelector('.name').textContent, text: e.querySelector('.state').textContent, bad: e.querySelector('.state').classList.contains('bad'), head: /on its head/.test(e.textContent) })), soft: $('#sw-state').textContent, offers: !$('#sw-ours').hidden && !$('#sw-update').disabled,
    works: !$('#sw-progress').hidden || !$('#send-progress').hidden || /starting again/.test($('#sw-state').textContent) || /Connecting|Waiting/.test($('#status-text').textContent) || (seen($('#gallery')) && /^Reading the photos/.test($('#gallery').textContent)), asks: !!$('dialog[open]') });
  // Which question is open, or was the last one: a name that no other one has, also after the page was opened again
  let asked = 0, question = { id: '', text: '' }; const asks = () => { const open = !!$('#ask[open]'); if (open && !asks.open) question = { id: `${performance.timeOrigin}/${++asked}`, text: text('#ask p') }; asks.open = open; return question; };
  // Only what somebody could click now: it can be seen, nothing lies over it, and it is not switched off
  const free = e => { const d = $('dialog[open]'); return seen(e) && !e.disabled && !e.closest('[inert]') && (!d || d.contains(e)); };
  window.__click = async l => {      // one after the other; what is not there yet gets a moment
    const did = []; for (const [s, n = 0] of l) { let all = []; for (let k = 0; k < 20 && !(all = $$(s).filter(free)).length; k++) await new Promise(r => setTimeout(r, 10)); if (!all.length) return did.concat('-').join(' '); const e = all[n % all.length]; __did(s, { cards: cards().length, todo: todo(), form: form(), question: asks(), to: to(), label: e.value ? `${e.value} ${e.textContent}` : '' }); e.click(); did.push(s); } return did.join(' '); };
  window.__type = (s, v) => { const e = $(s); if (!free(e)) return '-'; e.value = v; e.dispatchEvent(new Event('input', { bubbles: true })); return `"${v}"`; };
  window.__add = async names => {
    if ($('dialog[open]')) return '-'; const d = new DataTransfer(); for (const name of names) {
      const c = document.createElement('canvas'), g = c.getContext('2d'), tall = ['upright', 'high'].includes(name); c.width = tall ? 300 : 400; c.height = tall ? 400 : 300; g.fillStyle = '#fff'; g.fillRect(0, 0, 400, 400); g.fillStyle = '#000';
      if (tall) g.fillRect(0, 300, name === 'high' ? 120 : 300, 100); else if (name === 'wide') g.fillRect(0, 0, 100, 300); else { let x = 7; for (const k of name) x = x * 31 + k.charCodeAt(0) >>> 0; for (let i = 0; i < 32; i++) if (x >> i & 1) g.fillRect(i % 8 * 50, (i >> 3) * 75, 50, 75); }      // wide and upright: the same bytes for the screen
      d.items.add(new File([await new Promise(r => c.toBlob(r))], name + '.png', { lastModified: 1.7e12 }));
    } $('nav [data-tab=photos]').click(); const i = $('#files'); i.files = d.files; i.dispatchEvent(new Event('change')); return names.join(); };
  // The browser's own list: open for a while, and now and then closed without a choice
  const { serial } = navigator, real = serial.requestPort; serial.requestPort = async (...a) => { const { ms, closed } = await __list(); await new Promise(r => setTimeout(r, ms)); if (closed) throw new DOMException('No port selected by the user.', 'NotFoundError'); return real.apply(serial, a); };
  addEventListener('DOMContentLoaded', () => {
    let last = '', was = ''; const ok = new WeakSet();
    new MutationObserver(() => {
      const question = asks(), said = text('#notice span'), marks = []; for (const c of cards()) if (!c.ok) ok.delete(c.e); else if (!ok.has(c.e)) { ok.add(c.e); marks.push(plain(c)); }
      if (said !== last || marks.length || to() !== was) __saw({ said: said === last ? '' : said, question, marks, side: side(), to: to(), form: form(), unsaved: !!$('#unsaved') && !$('#unsaved').hidden }); last = said; was = to();
    }).observe(document.body, { attributes: true, childList: true, subtree: true, characterData: true });
  });
};

const total = { lives: 0, faults: 0, kinds: new Set(), marks: 0, claims: {}, rests: 0, updates: 0, resets: 0, installer: 0, upright: 0, asked: 0, heads: 0, wishes: 0, open: 0, swaps: 0, lists: 0, moved: 0 };
/** One life. w: { t, frames, brings, life, home, empty }: a page, its frames, and the life that is going on there now. The page of the life before is gone before anything of the new one is there, whatever it was doing: nothing that it still says or asks can
 *  be taken for something of this one. -> { wrong, story } */
async function live(w, seed) {
  w.life = null; await w.t.page.goto(w.empty); let x = Math.imul(seed + 1, 2654435761) >>> 0; const rnd = n => { x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x % n; }, one = l => l[rnd(l.length)], { page, ctl } = w.t, { frames, brings } = w, story = [], t0 = Date.now(), wrong = [];
  const tells = s => { story.push(`${((Date.now() - t0) / 1000).toFixed(2)} ${s}`); if (ONE !== null) log(s); }, no = s => { wrong.push(s); tells('WRONG: ' + s); }, me = w.life = {}, on = f => (...a) => (w.life === me ? f(...a) : undefined);
  const kind = process.env.KIND || ['photos', 'settings', 'gallery', 'update', 'sides', 'sides'][seed % 6], fw = one(['1.5.0', '1.5.0', '1.4.0', '1.3.0', '1.2.0']), dead = brings.includes('dead'), NEW = brought(brings), BUILD = NEW.subarray(176, 208).toString('hex').slice(0, 9);

  // ---- The frames, and what goes wrong with them. here: the one that is plugged in, or -1. One thing at a time happens to the cable. plan: what goes wrong next. lasting: what has to end by itself after a while
  let here = 0, turn = Promise.resolve(), plan = null, sent = { stores: 0, cards: 0, todo: 0, gone: 0 }, lasting = []; const next = f => { const r = turn.then(on(f)); turn = r.catch(() => {}); return r; }, lasts = (ms, end) => lasting.push({ at: Date.now() + ms, end });
  const tick = (all = false) => { const due = lasting.filter(d => all || d.at <= Date.now()); lasting = lasting.filter(d => !due.includes(d)); due.forEach(d => d.end()); }, hits = (what, where) => { total.faults++; total.kinds.add(what + ' ' + where); tells(`${what} at ${where}`); };
  const plug = i => next(async () => { if (here === i) return; if (here >= 0) await ctl.unplug(here); here = i; if (i < 0) return; const f = frames[i]; if (f.dark) { f.dark = false; f.boot(); } await ctl.pick(i); await ctl.plug(i); }).catch(() => {});
  /** The cable comes out, and goes in again after a while, now and then at the other frame. power: its battery is empty, so it stops at once, and starts when it is plugged in. */
  const away = (i, power) => { const f = frames[i]; plug(-1); if (power) next(() => { f.dark = true; f.loader = false; }); setTimeout(on(() => plug(rnd(i || kind === 'sides' ? 2 : 8) ? i : 1 - i)), 40 + rnd(300)); }, again = f => (f.flash ? f.boot() : f.app.restart());
  /** Nothing is deleted or reset without a "yes" to just that, and what gets saved is what stood in the form at a click on "Save". The page may repeat a command that gets no answer. */
  let last = ''; const yes = [], answers = new Map(), clicks = {}, saves = [], allowed = (app, q) => {
    const again = last === (last = `${q.type} ${q.payload}`), p = q.type === C.delete && app.photos.find(o => o.id === Buffer.from(q.payload).readUInt32LE(0)), asks = { [C.delete]: p && [title(p), 'Photo'].map(n => `"${n}" will be deleted from `), [C.clear]: ['The photo on ', 'All ', 'The list of ', 'The photo memory of '], [C.reset]: ['Nobody knows the settings of '] }[q.type];
    // An old photo goes without a question of its own if somebody has said yes to "Replace", and the new one is there
    const swap = p && upright(p) && yes.some(y => /the other way up/.test(y.text)) && app.photos.some(o => hung(o) === hung(overturned(p)));
    if (swap) total.swaps++; if (asks && !swap) { const k = yes.findIndex(y => asks.some(a => y.text.startsWith(a))); if (k >= 0) yes.splice(k, 1)[0].used = true; else if (!again) no(`command ${q.type.toString(16)}, and nobody has said yes to "${asks[0]}..."`); }
    if (q.type !== C.settings) return; const got = Object.fromEntries(new TextDecoder().decode(q.payload).split('\n').map(l => [l.slice(0, l.indexOf('=')), l.slice(l.indexOf('=') + 1)])), sent = JSON.stringify([+got.interval, +got.shuffle, +got.battery_mark, got.name, clock(+got.daily_at)]);
    if (!saves.includes(sent)) no(`the frame gets ${sent}, and in the form stood ${saves.at(-1)}`);
  };
  Object.assign(frames, [new SimFrame(A, image(fw)), frameOf(B, { name: 'Ben', other: 'original' })]);
  for (const [i, f] of frames.entries()) {
    const boot = f.boot.bind(f), handle = f.handle.bind(f), command = f.command.bind(f), signals = f.signals.bind(f); Object.assign(f, { stores: 0, unheard: 0, cuts: 0, infos: 0, did: {}, mute: 0, before: null, told: { busy: false, at: 0, ms: 0 }, since: 0, open: 0 });
    const use = app => {
      const { answer } = app; let hit = null, ms = 0, inside = false;
      app.answer = q => {
        if (inside) return answer.call(app, q); inside = true; try { return first(q); } finally { inside = false; } };      // a change that fails half is done by itself once more
      const first = q => {
        allowed(app, q); if (q.type === C.order) { const v = Buffer.from(q.payload), l = app.photos.map(p => p.id); if (v.length !== 4 * l.length || l.some(o => !l.some((_, k) => v.readUInt32LE(4 * k) === o))) return [1, 0x3F]; }      // the frame takes no order of other photos
        const { id } = app, a = answer.call(app, q); if (!a[0]) f.did[q.type] = (f.did[q.type] || 0) + 1; if (q.type === C.info) f.told = { busy: app.info.busy || app.info.pending > 0, at: Date.now(), ms };
        if (app.id > id) {
          f.stores++; const l = app.photos.map(hung), p = app.photos.at(-1); if (new Set(l).size !== l.length) no(`${title(p)} is twice on the frame: ${app.photos.map(title)}`);
          if (upright(p)) { const old = app.photos.slice(0, -1), there = sidesOf(old), own = ownOf(f), w = wish && fits(f, old), one = there?.length === 1 && there[0], is = `${title(p)} is made for the ${SIDE[p.turns]} side`; total.upright++;
            if (w ? p.turns !== wish : own && p.turns !== own) no(`${is}, and chosen ${w ? 'while no frame was connected' : 'for this frame'} is the other one`);
            if (wish && w === false && !maybe.size) no(`${is}, and nobody was asked: chosen without a frame is the ${SIDE[wish]} one, for this frame ${SIDE[chosen[f.mac]] ?? 'none'}, and the photos there are for ${there.map(n => SIDE[n]).join(' and ') || 'none'}`);
            if (!wish && own === 0 && there && (one ? p.turns !== one : there.length)) no(`${is}, and nobody was asked: the others there are for ${there.map(n => SIDE[n]).join(' and ')}`); }
        } if (wish && q.type === C.list && fits(f) !== false) maybe.add(f.mac); return a;
      };
      app.slow = q => {
        hit = null; ms = f.open = 0; if (Date.now() < f.mute || !plan || plan.at === 'the loader' || (plan.at && C[plan.at] !== q.type) || --plan.n > 0) return 0; hit = plan; plan = null; hits(hit.what, Object.keys(C).find(k => C[k] === q.type) ?? q.type);
        if (hit.what === 'it fails') { if ([C.settings, C.time, C.reset].includes(q.type)) { app.noSave = app.version < 1004 ? true : one(['kept', 'lost']); setTimeout(() => { app.noSave = undefined; }); } else app.half = [q.type]; }
        if (hit.what === 'silence') f.mute = Date.now() + 50 + rnd(500); if (hit.what === 'twice') f.twice = true; if (hit.what === 'late') { ms = 30 + rnd(400); f.open = Date.now() + ms; } return ms;
      };
      app.lose = (q, when) => {
        const lost = !!hit && ['lost', 'silence', 'cable', 'restart'].includes(hit.what) ? when === 'out' || hit.early : Date.now() < f.mute; if (lost) f.open = Date.now() + (q.type === C.end ? 6000 : 2500) / FAST; if (when === 'out') { if (lost && q.type === C.end) f.unheard++; if (!lost && q.type === C.info) f.infos++; }      // so long the page waits for the answer
        if (lost && ['cable', 'restart'].includes(hit?.what)) { if (hit.what === 'restart') next(() => again(f)); away(i); hit = null; } return lost;
      };
    };
    f.boot = () => { boot(); if (f.app) use(f.app); }; use(f.app); if (!i) { Object.assign(f.app.info, { name: one(['', 'Anna']), interval: one([3600, 86400]), shuffle: rnd(2) }); f.app.saved(); } for (let n = 1 + rnd(4), k = 1, up = one([1, 3]), some = kind === 'sides' ? one([1, 2, 1e9]) : 5; k <= n; k++) f.app.addPhoto(16 * seed + 4 * k + i & 255, some > 5 || rnd(some) ? {} : { turns: rnd(6) ? up : 4 - up });
    f.handle = b => { const out = handle(b), { twice } = f; f.twice = false; return twice ? [...out, ...out] : out; };
    f.draws = () => { const { app } = f; if (!app || f.loader || app.info.busy || Date.now() < Math.max(app.held, app.calm)) return '-'; app.holds = true; app.draw(one(app.photos)?.id ?? 0xFFFFFFFD); f.since = Date.now(); lasts(50 + rnd(500), () => { app.holds = false; app.finish(); }); return 'the frame draws'; };
    f.signals = s => {
      const was = f.lines.rts && !f.lines.dtr, { loader, app, told } = f; signals(s); if (loader || was || !f.lines.rts || f.lines.dtr) return; total.resets++; if (!app) return; f.before = { photos: app.photos.length, settings: pick(app.info), slot: +app.info.partition.slice(-1) };
      const { busy } = app.info, wrongly = app.version > 1003 ? busy || Date.now() >= app.held : busy && (told.busy || (told.ms > 100 && f.since < told.at + told.ms)); if (wrongly) no(`the frame (${app.info.fw}) is reset, and ${busy ? 'it draws' : 'nothing holds it'}`);
    };
    if (f.flash) f.flash.watch = (what, at) => { f.wrote = true; const s = f.before?.slot, other = SLOTS[1 - s]; if (!((at >= other && at < other + SLOT_SIZE) || (at >= 0x49000 && at < 0x4B000))) no(`${what} at 0x${at.toString(16)} of the frame, whose half ${s} works`); };
    f.command = p => {
      if (f.dark || Date.now() < f.mute) return [];
      if (plan?.at === 'the loader' && !(plan.writes && ![0x10, 0x11, 0x13].includes(p[1])) && --plan.n <= 0) {      // writes: only what has to do with writing counts. Most of an update is reading
        const { what, early } = plan; plan = null; f.cuts++; hits(what, 'the loader'); if (what === 'lost') return []; if (what === 'silence') { f.mute = Date.now() + 200 + rnd(2000); return []; } if (what === 'cable') { if (!early) command(p); away(i); return []; } f.flash.left = rnd(4);
      }
      const a = command(p); if (f.flash.left < 0) { f.flash.left = Infinity; away(i, true); return []; } return a;
    };
  }
  const f = frames[0], holds = (app, c, side) => app.photos.some(p => seenAs(p) === c.as && upright(p) === c.tall && (!c.tall || p.turns === side)), done = type => frames.reduce((n, y) => n + (y.did[type] || 0), 0), stores = () => frames[0].stores + frames[1].stores, good = new Set();      // good: what was marked as sent, and rightly so
  // ---- Which side is up. chosen: said for this frame while it was connected. wish: said while none was. The next frame gets it, unless another side was chosen for that one, or its photos say something else. That happens
  // when the page has read the list, and nobody can see here when that is. So until the page has come to rest, maybe: the frames that can have got it. vague: whether they did will never be known.
  // loose: such a frame was there, so nobody can see here whether the next one gets it still. Then nothing is expected of the side, until somebody chooses again
  const chosen = kind === 'sides' ? Object.fromEntries(MACS.filter(() => rnd(3)).map(m => [m, one([1, 3])])) : {}, maybe = new Set(), vague = new Set(); let wish = 0, loose = false;
  const wished = (n = 0, l = false) => { maybe.forEach(m => vague.add(m)); maybe.clear(); wish = n; loose = l; }, chose = (mac, n) => { maybe.delete(mac); wished(); vague.delete(mac); chosen[mac] = n; };
  /** The sides for which the upright photos on a frame were made. null: one of them could not be read for a while, so the page may know less. */
  const sidesOf = l => (l.some(p => p.sick && upright(p)) ? null : [...new Set(l.filter(upright).map(p => p.turns))]);
  /** Is it the wish that counts for this frame? null: that cannot be said. */
  const fits = (y, l = y.app.photos) => { const s = sidesOf(l); return vague.has(y.mac) || !s ? null : [0, wish].includes(chosen[y.mac] ?? 0) && s.every(n => n === wish); };
  /** What somebody has chosen for this frame, 0: nothing that counts yet. null: that cannot be said. */
  const ownOf = y => (loose || vague.has(y.mac) || (wish && maybe.size) ? null : wish ? 0 : chosen[y.mac] ?? 0);
  /** The page has come to rest with this frame, and has read its list. */
  const settle = y => { if (!wish) return; const f = fits(y); if (f === false) return; if (f && [...maybe].every(m => m === y.mac)) { total.wishes++; chose(y.mac, wish); } else { maybe.add(y.mac); wished(0, f === null); } };

  // ---- The observer
  const JOBS = { '#send': ['send'], '#settings [type=submit]': ['save', C.settings], '#settings-reset': ['reset', C.reset], '#gallery .danger': ['delete', C.delete], '#clear': ['delete all', C.clear], '#sw-update': ['update'] };
  me.did = (s, { cards, todo, form, question, to, label }) => {
    if (s === '#ask[open] [value=yes]') { const y = { text: question.text, used: false }; yes.push(y); answers.set(question.id, y); } const n = /name=side/.test(s) ? +/"(\d)"/.exec(s)[1] : to && /^(?:yes|no) The left side$/.test(label) ? 3 : to && /^(?:yes|no) The right side$/.test(label) ? 1 : 0; if (n && !/name=side/.test(s)) total.asked++; if (n) { if (to) chose(to, n); else wished(n); }
    const [what, type] = JOBS[s] ?? []; if (!what) return; clicks[what] = done(type); if (what === 'send') { sent = { stores: stores(), cards, todo, gone: done(C.delete) }; yes.splice(0, Infinity, ...yes.filter(y => !/the other way up/.test(y.text))); } if (what === 'update') f.wrote = false; if (what === 'save') saves.push(JSON.stringify(Object.values(form))); };
  me.list = () => { const l = calm ? {} : { ms: rnd(4) ? 100 + rnd(900) : 0, closed: !rnd(3) }; if (l.ms) { const was = here; tells(`the browser's list is open for ${l.ms} ms, ${l.closed ? 'then nothing is chosen' : 'then one is chosen'}`); setTimeout(on(() => { total.lists++; total.moved += here !== was; }), l.ms); } return { ms: 0, closed: false, ...l }; };
  let before = '', calm = false; const claim = (s, re, ok, what) => { const m = re.exec(s); if (!m || before.includes(m[0])) return; total.claims[what] = (total.claims[what] || 0) + 1; const why = ok(m); if (why) no(`the page says "${s}", but ${why}`); };      // a new one: later the same words may stand beside a complaint
  me.saw = ({ said: s, question, marks, side, to, form, unsaved }) => {
    const n = frames.find(y => y.mac === to), app = n?.app, i = app?.info, runs = `${i?.fw} runs in ${i?.partition}`; if (s) tells(`"${s}"`);
    for (const m of marks) { const as = m.tall ? `${m.as}/${side}` : m.as; total.marks++; if (to ? !app || !holds(app, m, side) : !good.has(as)) no(`"${m.name}" is marked as sent, but ${to ? 'on the frame are ' + app?.photos.map(p => title(p) + (p.turns ? ` (${SIDE[p.turns]})` : '')) : 'no frame is connected, and it was not marked before'}`); else good.add(as); }
    if (!s) return; const all = (what, none) => (app?.photos.length || none ? `${app?.photos.length} photos are there, and ${i?.erasing} places have to be erased` : '');
    claim(s, /(\d+) photos? (?:sent and checked|were sent|was sent)\./, m => +m[1] > stores() - sent.stores && `since the click ${stores() - sent.stores} were stored`, 'sent'); claim(s, /^Nothing was sent\./, () => stores() > sent.stores && 'something was stored', 'nothing sent');
    claim(s, /(\d+) photos? (?:was|were) on the frame already/, m => +m[1] > sent.cards + (n?.unheard ?? 0) && `the list had only ${sent.cards}`, 'there already');
    claim(s, /The (?:old one is|(\d+) old ones are) deleted\./, m => +(m[1] ?? 1) > done(C.delete) - sent.gone && `${done(C.delete) - sent.gone} were deleted`, 'the old ones');
    claim(s, /^(?=\d+ photos? (?:sent and checked|(?:were|was) (?:sent|on the frame already))\.)(?:(\d+) photos? (?:sent and checked|were sent|was sent)\. ?)?(?:(\d+) photos? (?:was|were) on the frame already\.)?.*/, m => !/not sent|Nothing was sent|no clear answer|cannot say|does not list|There is room for/.test(s) && +(m[1] ?? 0) + +(m[2] ?? 0) < sent.todo && `${sent.todo} were to be sent`, 'all of them');
    claim(s, /(\d+) photos? (?:was|were) not sent\./, m => +m[1] > sent.todo && `only ${sent.todo} were to be sent`, 'not sent');
    claim(s, /^Saved on the frame/, () => !(i && (shows(form, i) || unsaved)) && `the frame has ${pick(i)}, and the form ${JSON.stringify(form)}`, 'saved'); claim(s, /settings were reset/, () => pick(i) !== pick(USUAL) && `the frame has ${pick(i)}`, 'reset');
    claim(s, /no picture is left in the part of the memory/, () => all('', i?.erasing || !app), 'nothing left'); claim(s, /are out of the list|erases what is left/, () => all('', !app), 'all deleted');
    // That nothing was done is said about one click, whatever was clicked since then: "deleted" about "Delete all", "reset" about "Reset", "before the answer" about the question that was open, and otherwise "changed" about the update
    claim(s, /Nothing was deleted/, () => done(C.clear) > clicks['delete all'] && 'it was done', 'nothing deleted'); claim(s, /Nothing was reset/, () => done(C.reset) > clicks.reset && 'it was done', 'nothing reset'); claim(s, /(?<!before the answer\. )Nothing was changed\./, () => f.wrote && 'the frame was written to', 'nothing changed');
    claim(s, /before the answer\. Nothing was changed\./, () => (answers.get(question.id)?.used || (/Which side is up|the other way up/.test(question.text) && stores() > sent.stores)) && `there was an answer to "${question.text}", and it was done`, 'no answer');
    claim(s, /^Updated\.|^The new version runs/, m => { total.updates++; return i?.build !== BUILD || i.update !== 'confirmed' ? runs : m[0] === 'Updated.' && (app.photos.length !== f.before.photos || pick(i) !== f.before.settings) && 'something is not as it was'; }, 'updated');
    claim(s, /has the version it had before|went back to the one it had before/, () => (i?.build === BUILD || +i?.partition.slice(-1) !== f.before?.slot) && runs, 'the old version'); claim(s, /Everything was written/, () => !f.flash.b.subarray(SLOTS[1 - f.before.slot]).subarray(0, NEW.length).equals(NEW) && 'not all of it is there', 'written');
    claim(s, /lists (\d+) photos?, (?:as before|but it was (\d+))/, m => (+m[1] !== app?.photos.length || +(m[2] ?? m[1]) !== f.before.photos) && `it was ${f.before?.photos}, and is ${app?.photos.length}`, 'photos as before'); claim(s, /settings are not the same as before/, () => pick(i) === f.before.settings && 'they are', 'settings not as before'); before = s;
  };
  const shows = (form, i) => JSON.stringify([form.interval, form.shuffle, form.battery_mark, form.name, form.daily_at]) === JSON.stringify([i.interval, i.shuffle, i.battery_mark, i.name, clock(i.daily_at)]), blank = x => x.interval === null && !x.shuffle && !x.battery_mark && !x.name && !x.daily_at;
  const look = () => page.evaluate(() => window.__look()), asked = () => frames.reduce((n, y) => n + (y.app?.log.length || 0), 0);
  /** Until nobody asks or waits any more. What lasts only a while goes on, unless the page waits for its end. */
  const rest = async (ms = 130) => { for (let n = -1, k = 0; k < 400; k++) { const m = asked(), { works } = await look(); if (m === n && !works && Date.now() > Math.max(...frames.map(y => Math.max(y.mute, y.open))) + 50) return; if (works) tick(); n = m; await sleep(ms); } tells('it does not come to rest'); };
  /** Until the connected frame has said again how it is, if the page asks for that by itself: then it can know what has become of the frame meanwhile. */
  const poll = async () => { const y = frames[here]; if (!y?.app || y.loader) return; const n = y.infos; for (const end = Date.now() + 1500; Date.now() < end && y.infos === n;) await sleep(25); };
  /** The page has come to rest: is all that it shows so? While it waits for an answer to a question of its own, it does not ask the frame. */
  const compare = async where => {
    total.rests++; const l = await look(); if (l.asks) return l; const y = frames.find(z => z.mac === l.to), app = y?.app, i = app?.info, w = s => no(`${where}: ${s}`), known = !!i?.settings_ok, waits = /Waiting for/.test(l.status);
    if (!l.to || waits) { if (!blank(l.form)) w(`"${l.status}", and the form shows ${JSON.stringify(l.form)}`); if (l.gallery.length) w(`"${l.status}", and the gallery shows ${l.gallery.map(g => g.name)}`); if (l.offers) w(`"${l.status}", and an update is offered`); return l; }
    if (y !== frames[here] || y.loader) { w(`it shows ${l.to} as connected`); return l; } if (/still be waiting/.test(l.said) && !MACS.some(m => m !== l.to && l.said.includes(m))) w(`the frame is connected, and the page says "${l.said}"`); const works = i.store === 'ok' && !i.safe_mode, names = app.photos.map(p => (p.headless ? 'Photo' : title(p) || 'Photo')).join();
    if (works) settle(y); if (works && wish) total.open++; const own = works ? ownOf(y) : null, there = sidesOf(app.photos), side = own || (own === 0 && (wish || (there?.length === 1 && there[0])));
    if (l.tab === 'settings' && side && l.side !== side) w(`the ${SIDE[side]} side is up on this frame, and the settings show the ${SIDE[l.side]} one`);
    for (const c of l.cards) if (c.ok && !(works && holds(app, c, l.side))) w(`"${c.name}" is marked as sent, and ${works ? 'is not on the frame' : 'nobody can know that now'}`);
    if (works ? !new RegExp(`(^| )${app.photos.length} photos?$`).test(l.status) : /\d photos?$/.test(l.status)) w(`${works ? app.photos.length + ' photos are on the frame' : 'the photos cannot be read'}, and the page shows "${l.status}"`);
    if (known ? !shows(l.form, i) && !l.unsaved : !blank(l.form)) w(`the frame ${known ? 'has ' + pick(i) : 'does not know its settings'}, and the form shows ${JSON.stringify(l.form)}`);
    if (l.tab === 'frame' && works) { if (l.gallery.map(g => g.name).join() !== names) w(`the frame has ${names || 'no photos'}, and the gallery shows ${l.gallery.map(g => g.name).join() || l.empty}`); else l.gallery.forEach((g, k) => { const p = app.photos[k]; if (/On the screen now/.test(g.text) && p.id !== i.shown) w(`"${g.name}" is not on the screen`); if (g.bad && !p.sick) w(`"${g.name}" was never damaged`);
      if (own !== null && !p.headless) { total.heads += g.head; if (g.head !== (upright(p) && !!own && p.turns !== own)) w(`"${g.name}" is made for the ${SIDE[p.turns] ?? 'usual'} side, chosen for this frame is ${SIDE[own] ?? 'none'}, and it is ${g.head ? '' : 'not '}said to stand on its head`); } }); }
    if (!l.soft.includes(i.fw.split('-')[0])) w(`the frame has ${i.fw}, and the page says "${l.soft}"`); if (l.offers && (i.update !== 'confirmed' || i.build === BUILD || !works || !known || y !== f)) w('an update is offered'); return l;
  };

  // ---- The page, and somebody in front of it
  const ready = () => page.waitForSelector('body[data-ready]'), open = async () => { await page.reload(); await ready(); }, click = (...l) => page.evaluate(l => window.__click(l), l.map(e => [e].flat())), tab = n => `nav [data-tab=${n}]`;
  // It knows both frames, and may know a side for each of them that was chosen on another day
  await page.evaluate(([m, s]) => { localStorage.clear(); localStorage.setItem('picpak.frames', m); localStorage.setItem('picpak.sides', s); }, [MACS.join(), JSON.stringify(chosen)]); await page.goto(w.home); await ready(); tells(`life ${seed}: ${fw}, ${f.app.photos.length} photos, the page brings ${brings}`);
  const AT = { send: ['begin', 'data', 'end', 'end', 'end', 'list', 'read', 'info'], save: ['settings', 'settings', 'settings', 'info'], delete: ['delete', 'delete', 'delete', 'list', 'info'], 'delete all': ['clear', 'clear', 'list', 'info'], reset: ['reset', 'reset', 'time', 'info'], order: ['order', 'order', 'list', 'info'], show: ['show', 'info'],
    'show next': ['show', 'list'], info: ['show'], look: ['list', 'read'], update: ['the loader', 'the loader', 'the loader', 'the loader', 'the loader', 'loader', 'info', 'abort'], choose: ['info', 'time'], 'cable out': ['info', 'time', 'list', 'read'], restart: ['info', 'time'], 'open again': ['info', 'time', 'list'] };
  /** Most of the time the question after it is answered with yes at once. */
  const sure = async s => (s.endsWith('-') || !rnd(5) ? s : `${s} ${await click('#ask[open] [value=yes]')}`), now = (p, of) => { const i = frames[here]?.app?.info; return i && !frames[here].loader ? of(i, frames[here].app) : '-'; }, DO = {
    add: () => page.evaluate(l => window.__add(l), Array.from({ length: 1 + rnd(3) }, () => one(kind === 'sides' ? NAMES.slice(3) : NAMES))), send: async () => sure(await click(tab('photos'), '#send')), side: () => click(tab('settings'), `[name=side][value="${one([1, 3])}"]`),
    // Chosen while no frame is connected, and then one comes: this one again, or the other one
    'side alone': async () => {
      if (here < 0) return '-'; const i = here; await plug(-1); for (let k = 0; k < 40 && (await look()).to; k++) await sleep(25); const did = await DO.side(); await plug(rnd(2) ? i : 1 - i); return did; },
    // Somebody is choosing in the browser's own list, and meanwhile a frame comes by itself: the one that was there before, or the other one
    'choose slowly': async () => {
      if (here < 0) return '-'; const i = here; await plug(-1); for (let k = 0; k < 40 && (await look()).to; k++) await sleep(25); const did = await click(...(rnd(2) ? ['#connect'] : [tab('photos'), '#send']), '#help[open] #help-go'); await sleep(rnd(400)); await plug(rnd(2) ? i : 1 - i); await sleep(rnd(500)); return did; },
    turn: () => click(tab('photos'), ['#queue .item .pic', rnd(5)], '#rotate', '#done'), remove: () => click(tab('photos'), ['#queue .item .row button:last-child', rnd(5)]), 'clear list': () => click(tab('photos'), '#clear-queue'),
    type: async () => { await click(tab('settings')); const what = rnd(3); return what === 0 ? page.evaluate(v => window.__type('#settings [name=name]', v), one(['Kitchen', 'Oma', ''])) : what === 1 ? click(`#settings [name=interval][value="${one([0, 3600, 14400, 86400])}"]`) : click(one(['#settings [name=shuffle]', '#settings [name=battery_mark]'])); },
    save: () => click(tab('settings'), '#settings [type=submit]'), reset: async () => sure(await click(tab('settings'), '#settings-reset')), info: () => click(tab('settings'), '#show-info'), look: () => click(tab('frame')), delete: async () => sure(await click(tab('frame'), ['#gallery .danger', rnd(5)])), order: () => click(tab('frame'), ['#gallery .item [title=Later]', rnd(5)]),
    show: () => click(tab('frame'), ['#gallery .item .row button:first-child', rnd(5)]), 'show next': () => click(tab('frame'), '#show-next'), 'delete all': async () => sure(await click(tab('frame'), '#clear')), update: async () => click(tab('software'), ...(await page.$('#sw-check') ? ['#sw-check'] : []), '#sw-update'),
    yes: () => click('#ask[open] [value=yes]'), no: () => click('#ask[open] [value=no]'), connect: () => click('#connect'), choose: () => click('#help[open] #help-go'), cancel: () => click('#help[open] #help-cancel'), close: () => click('#notice button'), nothing: async () => { await sleep(rnd(300)); return ''; },
    'cable out': () => { if (here < 0) return '-'; away(here); return 'at any time'; }, restart: () => now(0, () => { const y = frames[here]; next(() => { if (!y.loader) again(y); }); away(here); return 'by itself'; }), button: () => frames[here]?.draws() ?? '-',
    'open again': () => next(async () => { await open(); wished(); for (const i of [0, 1]) await (here === i ? ctl.plug(i) : ctl.unplug(i)); await ctl.pick(Math.max(here, 0)); return 'the page'; }),
    'cannot read': () => now(0, (i, { photos }) => { const p = one(photos), k = one(['dead', 'headless']); if (!p) return '-'; p[k] = p.sick = true; lasts(300 + rnd(900), () => { p[k] = false; }); return `${title(p)} ${k}`; }),
    'memory fails': () => now(0, i => { const more = !rnd(3) && i.lost !== undefined && { lost: true }; if (i.store !== 'ok') return '-'; Object.assign(i, { store: 'error', ...more }); lasts(300 + rnd(900), () => { if (i.store === 'error') Object.assign(i, { store: 'ok', ...(more && { lost: false }) }); }); return more ? 'the list' : 'all of it'; }),
    'settings unknown': () => now(0, i => { i.settings_ok = false; lasts(300 + rnd(900), () => { i.settings_ok = true; }); return 'for a while'; }),
    'another computer': () => next(async () => {
      const l = f.app?.photos; if (here >= 0 || !l?.length || f.loader || f.dark || (await look()).status !== 'Not connected') return '-'; await sleep(60); const p = one(l); if (rnd(3)) { l.splice(l.indexOf(p), 1); return `has deleted ${title(p)}`; }
      const other = upright(p) && rnd(2) ? overturned(p) : { ...p, turns: p.turns ? 0 : 1 }; if (l.some(o => hung(o) === hung(other))) return '-'; l[l.indexOf(p)] = other; return `has made ${title(p)} for ${SIDE[other.turns] ?? 'no'} side`; }),
  };
  /** Something is going to go wrong with one of the commands that this brings about, or with any other one soon. */
  const trouble = what => {
    const at = rnd(8) ? one(AT[what]) : 0, changes = ['end', 'delete', 'order', 'clear', 'settings', 'time', 'reset'].includes(at); plan = at === 'the loader' ? { at, what: one(['silence', 'lost', 'cable', 'cable', 'cable', 'power', 'power']), writes: rnd(3), early: rnd(2) }
      : { at, what: one(['lost', 'lost', 'late', 'late', 'twice', 'silence', 'cable', 'cable', 'restart', ...(changes ? ['it fails', 'it fails', 'it fails'] : [])]), n: at ? 1 + (at === 'end' || at === 'data' || at === 'info' ? rnd(3) : 0) : 1 + rnd(9) }; if (at === 'the loader') plan.n = 1 + rnd(plan.writes ? 70 : 1500); else if (['lost', 'silence', 'cable', 'restart'].includes(plan.what)) plan.early = !rnd(3);
  };
  const often = { photos: { add: 5, send: 11, side: 2, turn: 1, remove: 1, 'clear list': 0.5, look: 1, delete: 1, yes: 1, 'cannot read': 1 }, settings: { type: 7, save: 8, info: 1, reset: 2, yes: 3, 'settings unknown': 2 }, gallery: { look: 2, delete: 5, order: 5, show: 2, 'show next': 1, 'delete all': 1.5, yes: 8, no: 1, 'cannot read': 1 }, update: { update: 9, button: 2, type: 0.5, save: 0.5, delete: 1, yes: 1 },
    sides: { add: 4, send: 9, side: 4, 'side alone': 5, 'choose slowly': 3, look: 4, yes: 3, no: 1, 'cable out': 2, 'another computer': 2, delete: 1, turn: 0.5 } };
  const always = { 'cable out': 1, restart: 0.7, button: 0.7, 'cannot read': 0.5, 'memory fails': 0.5, 'settings unknown': 0.4, 'another computer': 1, 'open again': 0.4, side: 0.4, connect: 1, choose: 2, 'choose slowly': 0.5, cancel: 0.3, close: 0.4, nothing: 1.5 }, bag = [often[kind], rnd(3) ? {} : often[one(Object.keys(often))], always].flatMap(o => Object.entries(o).flatMap(([k, n]) => Array(Math.round(n * 10)).fill(k)));
  if (['photos', 'sides'].includes(kind) || !rnd(3)) await DO.add(); if (rnd(4)) await poll();
  if (kind === 'sides' && rnd(2)) { tells(`side alone: ${await DO['side alone']()}`); await rest(); }      // before anything is sent: then no photo on the frame says which side is up
  for (let k = 6 + rnd(9); k--;) {
    tick(); const what = one(bag); if (AT[what] && rnd(5)) trouble(what); tells(`${what}: ${await DO[what]()}`); await sleep(rnd(3) ? rnd(60) : rnd(350));
    if (!rnd(kind === 'sides' ? 3 : 8)) { await rest(); await poll(); await rest(); await compare('in between'); }
  }

  // ---- Everything works again
  plan = null; calm = true; tick(true); await turn; for (const y of frames) y.mute = 0; tells('everything works again'); await click('#ask[open] [value=no]'); await click('#help[open] #help-cancel'); await rest(); await turn; await plug(-1); await sleep(30); await plug(0);
  const there = async () => { const l = await look(); return l.to === A && !l.works; };
  for (let k = 0; k < 300 && !await there(); k++) { if (k && k % 60 === 0) { tells('Connect: ' + await click('#connect')); await sleep(400); tells('choose: ' + await click('#help[open] #help-go')); } if (k === 200) { tells('its power goes, and comes again'); await plug(-1); f.boot(); await plug(0); } await sleep(50); }
  // Up to 1.3 a saving that fails makes the frame forget its settings. The way out is the one that the page shows
  await rest(); if (!f.app?.info.settings_ok) { tells('reset: ' + await click(tab('settings'), '#settings-reset', '#ask[open] [value=yes]')); await rest(); if (!f.app.info.settings_ok) no('in the end the settings cannot be reset'); }
  let l = await compare('in the end'); if (l.to !== A) no(`in the end the frame is not connected: "${l.status}", "${l.said}"`); for (let k = 0; k < 4 && l.cards.some(c => !c.ok); k++) { await DO.send(); await rest(); for (let q = 0; q < 2 && (await look()).asks; q++) { await click('#ask[open] [value=yes]'); await rest(); } l = await compare('after "Send"'); }
  if (l.cards.some(c => !c.ok)) no(`in the end not everything is sent: ${l.cards.map(c => c.name + ' ' + c.text)}, "${l.said}"`);
  if (kind === 'update' && !dead && f.app?.info.build !== BUILD) for (let tries = 0; ; tries++) {
    await DO.close(); tells('update: ' + await DO.update()); for (let k = 0, on = 0; k < 800 && !(l = await look()).said || l.works; k++) { on ||= l.works; if (!on && k > 40) break; await sleep(25); } if (/^(Updated\.|The new version runs)/.test(l.said)) { await rest(); await compare('after the last update'); break; }
    // Cut off twice, the second time while its note was written: nothing says any more that this half is ours, and the page does not guess
    const o = 1 - f.app.info.partition.slice(-1); if (/^An installation or an update was not finished/.test(l.said) && f.cuts > 1 && f.flash.b[SLOTS[o]] === 0xFF && !noteOf(f.flash.b, o, A)) { total.installer++; break; } if (tries === 2) { no(`in the end the update is not possible: "${l.said}", ${l.soft}`); break; }
  }
  w.life = null; total.lives++; return { wrong, story };
}

const group = (seeds, brings) => async on => {
  const worlds = [], bad = new Set(), t0 = Date.now(), n = seeds.length; let browser;
  for (let k = 0; k < Math.min(PAGES, n); k++) {
    const w = { frames: [new SimFrame(A, null), new SimFrame(B, null)], brings, life: null }, t = w.t = await on(w.frames, { granted: [0, 1], present: [0], brings, fast: FAST, inside: browser }); browser ??= t.browser; w.home = t.page.url(); w.empty = new URL('empty.html', w.home).href; writeFileSync(fileURLToPath(w.empty), '<!doctype html><title>Between two lives</title>'); worlds.push(w); t.page.on('dialog', d => d.accept().catch(() => {}));
    await t.page.exposeFunction('__saw', s => { w.life?.saw?.(s); }); await t.page.exposeFunction('__did', (...a) => { w.life?.did?.(...a); }); await t.page.exposeFunction('__list', () => w.life?.list?.() ?? { ms: 0 }); await t.page.addInitScript(inPage);
  }
  await Promise.all(worlds.map(async w => { for (let seed; (seed = seeds.shift()) !== undefined;) {
    const { wrong, story } = await live(w, seed).catch(e => ({ wrong: [e.message.split('\n')[0]], story: [] })); if (w.t.errors.length) wrong.push('script errors: ' + w.t.errors.splice(0).join());
    if (wrong.length) { bad.add(seed); console.log(`LIFE ${seed}: ${wrong[0]}${wrong.length > 1 ? ` (and ${wrong.length - 1} more)` : ''}\n    ${story.slice(-45).join('\n    ')}`); }
  } }));
  log(`${n} lives, ${((Date.now() - t0) / 1000 / n).toFixed(1)} s each. ${total.faults} times something went wrong, in ${total.kinds.size} different ways; ${total.resets} resets, ${total.updates} updates, ${total.installer} left to the installer. ${total.upright} upright photos stored, a side chosen without a frame was taken ${total.wishes} times, and stayed open ${total.open} times; asked for the side ${total.asked} times, ${total.swaps} old ones replaced, ${total.heads} marks "on its head". The browser's list was open for a while ${total.lists} times, and ${total.moved} times a frame came or went meanwhile. The page came to rest ${total.rests} times. Looked at: ${total.marks} marks, and what it said: ${Object.entries(total.claims).map(([k, n]) => `${k} ${n}`).join(', ')}`);
  check(!bad.size, `nothing was claimed that was not so${bad.size ? `, except in these lives: ${[...bad].sort((a, b) => a - b).join()}` : ''}`);
};
const brings = k => (k % 4 === 2 ? '1.5.1-dead' : '1.5.1'), count = Math.ceil(LIVES / EACH), last = k => Math.min(LIVES, (k + 1) * EACH) - 1;
await run(ONE !== null ? { [`life ${ONE}`]: group([ONE], brings(Math.floor(ONE / EACH))) } : Object.fromEntries(Array.from({ length: count }, (_, k) => [`lives ${k * EACH} to ${last(k)}`, group(Array.from({ length: last(k) + 1 - k * EACH }, (_, n) => k * EACH + n), brings(k))])), 'SHORT LIVES: PASSED');
