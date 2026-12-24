// SPDX-License-Identifier: MIT
// Somebody does one job after the other on the Software page, with two frames, while everything goes wrong that can: at any command the cable comes out, the power fails or no answer comes,
// the new version crashes, the wrong frame is chosen, frames are swapped, the page is opened again, and the next click comes before the last job has ended:
// jobs.mjs [name...]     SEEDS=11,12,13 for other lives
// Only the observer sees what the frames really do. Whatever happens: nothing but the frame that was asked about is written to, never its loader, and something that works always starts. Every
// success, every number of photos and every "Nothing was changed" is true when it is said. Whenever the page comes to rest, it names each frame that waits in its loader and no other one, and
// offers and marks only what is there. And in the end, when everything works again, each frame gets our newest software, and then its original one.
import { check } from './common.mjs';
import { A, B, run } from './frames.mjs';
import { SimFrame, installed, receipt } from '../helpers/frame.mjs';
import { look, outcome, stockImage } from '../helpers/sim.mjs';
const FAST = 8, JOBS = 10, MACS = [A, B], BLANK = Buffer.alloc(4096, 0xFF), id = i => MACS[i]?.slice(-2), which = s => MACS.findIndex(m => s.includes(m)), title = p => new TextDecoder().decode(Uint8Array.from(p.title));

const life = seed => async on => {
  let x = Math.imul(seed + 1, 2654435761) >>> 0; const rnd = n => { x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x % n; }, one = l => l[rnd(l.length)], story = [], wrong = [], did = { jobs: 0, cuts: 0, looks: 0, good: 0 };
  const no = why => wrong.push(`${why} [${story.slice(-16).join(', ')}]`), copies = MACS.map(mac => stockImage({ mac })), kinds = [one(['original', 'ours', 'begun', 'torn note']), one(['ours', 'ours', 'original'])];
  const frames = MACS.map((mac, i) => { if (kinds[i] === 'ours') return installed(mac, copies[i], 2 + rnd(3)); const f = new SimFrame(mac, copies[i]); if (kinds[i] !== 'original') receipt(mac, copies[i]).copy(f.flash.b, 0x4F000, 0, kinds[i] === 'begun' ? undefined : 100); return f; });
  const t = await on(frames, { present: [0] }), { page, ctl } = t, BUILD = /\((\w{9})\)/.exec(await t.text('#about'))[1]; page.on('dialog', d => d.accept().catch(() => {})); story.push(kinds.join(' and '));
  // here: plugged in. chosen: the browser knows them. job: the frame that may be written to, and how many steps were written before. trap: what is going to happen to a frame, after how many commands.
  const here = new Set([0]), chosen = new Set(); let turn = Promise.resolve(), trap = null, job = -1, before = 0, heard = [];
  const next = f => { const r = turn.then(f); turn = r.catch(() => {}); return r; }, steps = () => frames.reduce((n, f) => n + f.flash.steps.length, 0);
  const pull = i => next(async () => { frames[i].stayed = false; if (here.delete(i)) await ctl.unplug(i); }), plug = i => next(async () => { if (here.has(i)) return; here.add(i); if (frames[i].dark) { frames[i].dark = false; frames[i].boot(); } await ctl.plug(i); });
  for (const [i, f] of frames.entries()) {
    // met: the page has read its address in its loader (asked: it is on its way). lost: it has started since, and the page cannot know that. stayed: the page has started it, and the cable is still in.
    // read: somebody has closed the line about it. from, listed: which half ran and how many photos there were before the last job that wrote something (next: before this one). back: ... and that was going back
    const { flash } = f, boot = f.boot.bind(f), command = f.command.bind(f), signals = f.signals.bind(f), record = () => [0, 1].map(s => look(flash.b, s)).find(r => r.state === 1);
    const out = power => { did.cuts++; trap = null; flash.left = Infinity; if (power) { f.dark = f.lost = true; f.loader = f.asked = f.met = f.read = false; f.app = null; } pull(i); if (!outcome(flash).at(-1)?.works) no(`${id(i)}: after the cut nothing that works would start`); };
    flash.watch = (what, at) => { Object.assign(f, f.next); f.next = null; if (at < 0x9000) no(`${id(i)}: ${what} at 0x${at.toString(16)}, in the loader or the table`); if (job !== i) no(`${id(i)} is written to, but the job is about ${id(job)}`); };
    f.after = app => { if (!rnd(5)) app.photos.pop(); };
    f.boot = () => {
      f.asked = f.met = f.read = false; f.says = f.bad ? { update: 'trial' } : undefined; boot(); if (!f.bad || !f.app) return; if (!record()) { f.running.confirm(); f.app.info.update = 'confirmed'; return; }
      f.app = null; setTimeout(() => { if (f.loader || f.dark) return; const r = record(); if (r && rnd(2)) flash.b.writeUInt32LE(3, 0x49000 + r.s * 0x1000 + 24); f.boot(); }, 1200 / FAST);      // the new version crashes, or gives itself up: then the one before starts
    };
    f.signals = s => { const n = f.boots; if (!f.dark) signals(s); if (f.boots > n) f.stayed = true; };
    f.command = p => {
      if (f.dark) return []; if (trap?.i === i && trap.what !== 'power in a write' && --trap.n < 0) { const { what, late } = trap; if (what !== 'no answer') { if (late) command(p); out(what === 'power'); } else if (trap.n < -2) trap = null; return []; }
      if (f.asked) { f.met = true; f.lost = false; } const a = command(p); if (p[1] === 0x0A && p.readUInt32LE(8) === 0x60008848) f.asked = true; if (flash.left < 0) { out(true); return []; } return a;
    };
  }
  // Every message is looked at in the moment in which it appears; `address`: the frame that the page shows as connected then
  await page.exposeFunction('__heard', (s, address) => {
    heard.push(s); const f = frames[MACS.indexOf(address)], r = f?.app && f.running, lists = /lists (\d+) photos?, (?:as before|but it was (\d+))/.exec(s);
    if (/^(Installed|Updated)\.|^The new software runs/.test(s)) { did.good++; if (f?.app?.info.build !== BUILD || f.app.info.update !== 'confirmed' || r.slot === f.from) no(`"${s}", but ${f ? `${address} runs ${f.app?.info.build} from half ${r?.slot}` : 'nothing is connected'}`); }
    if (/did not work on the frame/.test(s) && r?.slot !== f?.from) no(`"${s}", but the new one runs`);
    if (/not certain|not been seen working/.test(s) && frames[which(s)].back) no(`"${s}", but since then it has got its original software back`);
    if (/original software again, checked/.test(s)) { did.good++; frames[which(s)].back = true; const is = frames[which(s)].flash.b, copy = copies[which(s)]; if (!is.subarray(0, 0x49000).equals(copy.subarray(0, 0x49000)) || !is.subarray(0x4B000).equals(copy.subarray(0x4B000))) no(`"${s}", but it differs from the copy`); }
    if (lists && (+lists[1] !== f?.app?.photos.length || +(lists[2] ?? lists[1]) !== f.listed)) no(`"${s}", but it was ${f?.listed}, and is ${f?.app?.photos.length}`);
    if (/Nothing was changed/.test(s) && !/^The frame was disconnected\. /.test(s) && steps() !== before) no(`"${s}", but ${steps() - before} steps were written`);
  });
  await page.addInitScript(k => {      // the page's clock runs fast, nobody searches for faces, and the messages are passed on
    const later = setTimeout, every = setInterval, now = Date.now.bind(Date), t0 = now(), ms = n => (n > 100 ? Math.max(100, n / k) : n); window.setTimeout = (f, n, ...a) => later(f, ms(n), ...a); window.setInterval = (f, n, ...a) => every(f, ms(n), ...a); Date.now = () => t0 + (now() - t0) * k;
    const post = Worker.prototype.postMessage; Worker.prototype.postMessage = function (m, ...r) { if (m.type === 'faces') later(() => this.onmessage({ data: { id: m.id, ok: [] } })); else post.call(this, m, ...r); };
    addEventListener('DOMContentLoaded', () => { let last = ''; const n = document.querySelector('#notice'), q = s => document.querySelector(s).textContent; new MutationObserver(() => { const s = n.hidden ? '' : q('#notice span'); if (s && s !== last) __heard(s, /not connected/i.test(q('#status-text')) ? '' : /(..:){5}../.exec(q('#frame-id'))?.[0] ?? ''); last = s; }).observe(n, { attributes: true, childList: true, subtree: true, characterData: true }); });
  }, FAST);
  const opened = async () => { await page.waitForSelector('body[data-ready]'); await page.evaluate(() => { document.querySelectorAll('#tab-software details').forEach(d => { d.open = true; }); document.querySelector('nav [data-tab=software]').click(); }); };
  /** The page is opened again. The browser still knows which frames were chosen, and which are plugged in. If the old page has started one in its last moment, the new one cannot know that. */
  const reopen = () => next(async () => { await page.reload(); for (const f of frames) if (!f.loader) f.lost = true; await opened(); for (const i of chosen) if (here.has(i)) { await ctl.plug(i); await ctl.pick(i); await page.evaluate(() => { navigator.serial.requestPort(); }); } for (const i of [0, 1]) await (here.has(i) ? ctl.plug(i) : ctl.unplug(i)); });

  const state = () => page.evaluate(() => { const top = s => { const e = document.querySelector(s), b = e.getBoundingClientRect(); return b.width > 0 && document.elementFromPoint(b.x + b.width / 2, b.y + b.height / 2) === e; }, v = s => document.querySelector(s).getClientRects().length > 0, x = s => (v(s) ? document.querySelector(s).textContent : ''), address = s => /(..:){5}../.exec(s)?.[0] ?? '', cards = [...document.querySelectorAll('#queue .item')].map(e => [e.querySelector('.name').textContent, e.querySelector('.state')?.textContent ?? '', !!e.querySelector('.state.ok')]);
    return { top: x('#notice span'), line: x('#left span'), soft: x('#sw-state'), held: v('#sw-stock') ? address(x('#sw-state')) : '', connected: /not connected|connecting/i.test(x('#status-text')) ? '' : address(document.querySelector('#frame-id').textContent), sent: cards.filter(c => c[2]).map(c => c[0]), asks: top('#ask [value=yes]'), chooses: top('#help-go'), works: v('#sw-progress'),
      busy: v('#sw-progress') || /starting again|Connecting/.test(x('#sw-state') + x('#status-text')) || cards.some(c => /^Sending/.test(c[1])), known: localStorage.getItem('picpak.frames') ?? '', stored: localStorage.getItem('picpak.loader') ?? '' }; });
  const rest = async () => { for (let n = 0, k = 0; k < 1500; k++) { const s = await state(); n = s.busy ? 0 : n + 1; if (n === 3) return s; await page.waitForTimeout(40); } throw new Error('the page does not come to rest: ' + JSON.stringify(await state())); };
  /** What the page shows, compared with what is */
  const faults = s => {
    const l = [], on = MACS.indexOf(s.connected), silent = frames.filter((f, i) => f.loader && f.met && !f.read && s.held !== MACS[i] && !s.line.includes(MACS[i])); did.looks++;
    if (on >= 0) { if (!here.has(on) || !frames[on].app || frames[on].loader) l.push(`${id(on)} is shown as connected`); else frames[on].lost = false; for (const n of s.sent) if (!frames[on].app?.photos.some(p => title(p) === n)) l.push(`"${n}" is marked as sent, but it is not on ${id(on)}`); }
    if (silent.length > (/waiting for the computer/.test(s.top) ? 1 : 0)) l.push(`${silent.map(f => f.mac.slice(-2)).join(' and ')} waits in its loader, and the page does not say so`);
    for (const [i, f] of frames.entries()) {
      if (s.held === MACS[i] && (!here.has(i) || !f.loader)) l.push(`${id(i)} is offered as waiting in its loader`);
      const knows = on === i || (!f.lost && (!f.app || (f.stayed && on < 0 && !s.held && s.known.includes(MACS[i])))); if (s.line.includes(MACS[i]) && !f.loader && knows) l.push(`${id(i)} has started again, and the line says that it waits`);      // ours has to answer for that, and the page asks it by itself
    }
    if (on >= 0 && !frames.some(f => f.loader || f.lost) && /cannot be reached|does not answer|To connect again|waiting for the computer/.test(s.top)) l.push(`${id(on)} is connected, none waits, and the message is still there`); return l;
  };
  /** The page does some things by itself after a few seconds. What is wrong then is wrong. */
  const judge = async () => { let s = await rest(); const l = faults(s); if (l.length) { await page.waitForTimeout(12000 / FAST); s = await rest(); const still = faults(s).find(w => l.includes(w)); if (still) no(`${still}. On top: "${s.top}", the line: "${s.line}", below: "${s.soft}"`); } if (wrong.length) check(false, wrong[0]); return s; };

  const can = s => page.evaluate(s => { const e = document.querySelector(s), d = document.querySelector('dialog[open]'); return !e.disabled && !e.closest('[inert]') && (!d || !!e.closest('dialog')) && (e.type === 'file' || e.getClientRects().length > 0); }, s), click = async s => { if (!await can(s)) return false; await page.evaluate(s => document.querySelector(s).click(), s); return true; };
  const older = b => { const c = Buffer.from(b); c[0x400000] ^= 1; return c; }, sectors = b => Array.from({ length: b.length >> 12 }, (_, k) => [k << 12, b.subarray(k << 12, k + 1 << 12)]).filter(([, s]) => !s.equals(BLANK)).map(([o, s]) => [o, s.toString('base64')]);
  /** Choose a file: the right copy or, unless `sure`, now and then an older one of this frame or that of the other one */
  const give = async (s, i, sure) => { if (await can(s)) await page.evaluate(([s, parts]) => { const e = document.querySelector(s), b = new Uint8Array(1 << 24).fill(255), d = new DataTransfer(); for (const [o, x] of parts) b.set(Uint8Array.from(atob(x), c => c.charCodeAt(0)), o); d.items.add(new File([b], 'copy.bin')); e.files = d.files; e.dispatchEvent(new Event('change')); }, [s, sectors(sure || rnd(4) ? copies[i] : one([older(copies[i]), copies[1 - i]]))]); await page.waitForTimeout(150); };
  const begin = i => { const f = frames[i]; job = i; before = steps(); did.jobs++; if (f) f.next = { from: f.app ? f.running.slot : null, listed: f.app?.photos.length, back: false }; };
  /** Questions, and the list of the browser: mostly yes and the right frame, until the job runs or nothing more is asked */
  const answer = async (i, sure) => {
    for (let k = sure ? 40 : 8, n = 0; k && n < 100; k--, n++) {
      const s = await state(); if (s.asks) { begin(which(await t.text('#ask p'))); await click(sure || rnd(9) ? '#ask [value=yes]' : '#ask [value=no]'); k = 8; }
      else if (s.chooses) { const j = sure || rnd(4) ? i : 1 - i; if (here.has(j)) { await ctl.pick(j); chosen.add(j); await click('#help-go'); } else await click('#help-cancel'); k = 8; } else if (s.works) return; await page.waitForTimeout(25);
    }
  };
  const DO = {
    async check(i, sure) { before = steps(); await click('#sw-check'); await answer(i, sure); }, async connect(i, sure) { await click('#connect'); await answer(i, sure); }, async leave() { before = steps(); await click('#sw-leave'); },
    async note() { if (await can('#sw-clear-note')) { begin(which((await state()).soft)); await click('#sw-clear-note'); } },
    async install(i, sure) { if ((await state()).held !== MACS[i]) await DO.check(i, sure); await rest(); if (sure) { await DO.note(); await rest(); } await give('#sw-have', i, sure); await rest(); await click('#sw-two'); before = steps(); if (await click('#sw-install')) await answer(i, sure); },
    async update(i, sure) { if (which((await state()).soft) !== i || !await can('#sw-update')) { await DO.check(i, sure); await rest(); } if (!await can('#sw-update')) return; begin(which((await state()).soft)); await click('#sw-update'); await answer(i, sure); },
    async back(i, sure) { before = steps(); await give('#sw-restore', i, sure); await answer(i, sure); },
  };
  const { install, ...others } = DO, swap = i => (here.has(i) ? pull(i) : plug(i)), MORE = { ...others, close: () => click('#notice button'), read: async () => { const { line } = await state(); if (await click('#left button')) frames.forEach((f, i) => { if (line.includes(MACS[i])) f.read = f.loader; }); }, send: () => page.evaluate(() => { document.querySelector('#send').click(); }), 'same cable': swap, 'other cable': i => swap(1 - i), 'open again': reopen };

  await page.reload(); await opened(); await t.add('tree', 'house'); await t.tab('software');
  for (let k = 0; k < JOBS; k++) {
    let i = rnd(2); if (rnd(4)) await plug(i); if (!rnd(3)) await swap(1 - i); if (!rnd(3)) await MORE.send(); if (!rnd(4)) await MORE.read(); const { held } = await rest(); if (held) i = MACS.indexOf(held); const f = frames[i], what = one(held ? ['install', 'install', 'install', 'leave', 'note', 'back', 'same cable'] : ['check', 'check', 'update', 'update', 'update', 'back', 'install', 'connect', 'open again']); f.bad = !rnd(4);
    if (rnd(4)) { trap = { i, what: one(['cable', 'cable', 'power', 'no answer', ...['install', 'update', 'back', 'note'].includes(what) ? Array(4).fill('power in a write') : []]), n: rnd(one([10, 40, 300])), late: rnd(2) }; if (trap.what === 'power in a write') Object.assign(f.flash, { left: rnd(2) ? rnd(14) : rnd(200), torn: rnd(6) }); }
    story.push(`${what} ${id(i)}${f.bad ? ', it crashes' : ''}${trap ? `, ${trap.what} at ${trap.what === 'power in a write' ? f.flash.left : trap.n}` : ''}`); await { install, ...MORE }[what](i);
    for (let n = rnd(4); n; n--) { await page.waitForTimeout(rnd(400)); const [name, act] = one(Object.entries(MORE)), j = rnd(3) ? i : 1 - i; story.push(`${name} ${id(j)}`); await act(j); }
    await rest(); trap = null; for (const g of frames) g.flash.left = Infinity; await click('#ask [value=no]'); await click('#help-cancel'); const s = await judge(); if (s.top && rnd(2)) { await MORE.close(); await judge(); }
  }
  // Everything works again. If the page says what has to be done first, or that it has to be tried once more, that helps.
  story.push('the end'); for (const i of [0, 1]) { frames[i].bad = false; await pull(i); }
  for (const [i, f] of frames.entries()) {
    const must = async (what, re) => { let ok = false; heard = []; for (let n = 0; n < 2 && !ok; n++) { await rest(); await MORE.close(); if (/go back to the original software with this copy first/.test(heard.at(-1) ?? '')) { await DO.back(i, true); await rest(); await MORE.close(); } await DO[what](i, true); await rest(); ok = heard.some(s => re.test(s)); } check(ok, `${id(i)}, ${what}: ${heard.at(-1) ?? 'nothing is said'}${ok ? '' : ` [${story.slice(-12).join(', ')}]`}`); await judge(); };
    await plug(i); await rest(); await DO.check(i, true); if ((await rest()).held) await must('install', /^Installed\./); else await must('update', /^(Updated\.|The new software runs)/); await must('back', /original software again/); check(!f.app && !f.loader, 'and that runs'); await pull(i);
  }
  const s = await judge(); check(!s.line && !s.stored, `both frames have started again: "${s.line}" ${s.stored}`); check(true, `${did.jobs} jobs, ${did.cuts} of them cut off, ${did.good} successes, looked at ${did.looks} times`);
};
// On the page of commit 817b990 each of these finds a fault of another kind, every time: a frame that has started is said to wait, one that waits is not mentioned, photos are marked as sent and are not there.
const seeds = (process.env.SEEDS || '21,23,30').split(',').map(Number); await run(Object.fromEntries(seeds.map(s => [`S1 S8 S9 jobs ${s}`, life(s)])), 'ONE JOB AFTER THE OTHER, AT RANDOM: PASSED');
