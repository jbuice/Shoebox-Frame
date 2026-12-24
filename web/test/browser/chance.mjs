// SPDX-License-Identifier: MIT
// Somebody clicks about at random while photos are sent, the cable is pulled at the worst moments, frames are swapped, the page is opened again:
// chance.mjs [name...]     SEEDS=11,12,13 for other lives
// Whatever happens: no picture is ever twice on a frame; nothing is sent but the photo that the list shows as "Sending…" at that moment; no photo is stored that is
// not in the list any more; and in the end, when everything works again, all that is in the list gets to the frame, once, and only then it is marked as sent.
// In every other four lives no picture is ever added twice: there a second copy can only be the page's own doing. In the others the same few come again and again.
import { check } from './common.mjs';
import { A, B, frameOf, run } from './frames.mjs';
const INFO = 1, BEGIN = 0x10, DATA = 0x11, END = 0x12, ABORT = 0x13, LIST = 0x20, STEPS = 260, NAMES = ['tree', 'house', 'boat', 'cat', 'moon', 'cake'];

const life = seed => async on => {
  let x = Math.imul(seed + 1, 2654435761) >>> 0; const rnd = n => { x ^= x << 13; x >>>= 0; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x % n; }, one = l => l[rnd(l.length)], wrong = [], story = [], did = { ended: 0, pulled: 0, unheard: 0, unread: 0 }, once = seed >> 2 & 1; let n = 0; const name = () => (once ? 'photo ' + ++n : one(NAMES));
  const frames = [frameOf(A, { fw: ['1.3.0', '1.2.0', '1.1.0', '1.0.0'][seed % 4] }), frameOf(B, { name: 'Ben' })], apps = frames.map(f => f.app), titles = a => a.photos.map(p => new TextDecoder().decode(Uint8Array.from(p.title)));
  const t = await on(frames, { granted: [0, 1], present: [0] }), { page, ctl } = t; page.on('dialog', d => d.accept().catch(() => {}));
  // here: which frame is plugged in, or -1. One thing at a time happens to the cable and the page; opening the page again finds the first frame plugged in.
  let here = 0, turn = Promise.resolve(), trap = null; const next = f => { const run = turn.then(f); turn = run.catch(() => {}); return run; };
  const plug = i => next(async () => { if (here === i) return; if (here >= 0) await ctl.unplug(here); here = i; if (i >= 0) { await ctl.pick(i); await ctl.plug(i); } }).catch(() => {});      // it may be pulled after the end
  for (const [i, a] of apps.entries()) {
    const pull = () => { did.pulled++; if (trap.restart) a.restart(); trap = null; plug(-1); const then = rnd(6) ? i : 1 - i; setTimeout(() => plug(then), 50 + rnd(200)); }, hit = (q, early) => trap?.type === q.type && trap.early === early && !--trap.n;
    let last = a.id; a.then = q => {
      if (q.type === END) {
        did.ended++; if (new Set(titles(a)).size !== a.photos.length) wrong.push('twice on a frame: ' + titles(a));
        const one = titles(a).at(-1); if (a.id !== last && !a.list.includes(one)) wrong.push(`"${one}" is stored, but not in the list any more: "${a.list}"`); last = a.id;
      }
      if (hit(q, false)) { if (trap.mute) { a.mute = true; if (q.type === END) { did.unheard++; if (once && rnd(3) && a.photos.length) { did.unread++; a.photos.at(-1).headless = true; } } } pull(); } };
    a.lose = (q, when) => (when === 'in' ? hit(q, true) && (pull(), true) : a.mute && !(a.mute = false)); if (a.version === 1000) a.steady = true;
  }
  // Looks at the page at the very moment when a photo is announced to a frame, and when it is to be stored. Nobody searches for faces here, that would take most of the time.
  await page.exposeFunction('__list', (i, names) => { apps[i].list = names; });
  const watch = () => page.evaluate(() => {
    const post = Worker.prototype.postMessage, tx = window.__tx; window.__wrong ??= [];
    Worker.prototype.postMessage = function (m, ...r) { if (m.type === 'faces') setTimeout(() => this.onmessage({ data: { id: m.id, ok: [] } })); else post.call(this, m, ...r); };
    window.__tx = (i, s) => {
      const b = atob(s), type = b.charCodeAt(3), list = [...document.querySelectorAll('#queue .item')], names = l => l.map(e => e.querySelector('.name').textContent);
      if (type === 0x10) { const title = b.slice(8 + 19, 8 + 19 + b.charCodeAt(8 + 18)), now = names(list.filter(e => /^Sending/.test(e.querySelector('.state')?.textContent ?? ''))).join(); if (now !== title) window.__wrong.push(`"${title}" is sent, but the list is sending "${now}"`); }
      if (type === 0x12) __list(i, names(list)); return tx(i, s);
    };
  });
  const click = (s, n = 0) => page.evaluate(([s, n]) => { const l = [...document.querySelectorAll(s)]; l[n % (l.length || 1)]?.click(); }, [s, n]);
  const add = name => page.evaluate(async name => { const d = new DataTransfer(), c = document.createElement('canvas'), g = c.getContext('2d'); c.width = 400; c.height = 300; let x = 7; for (const k of name) x = x * 31 + k.charCodeAt(0) >>> 0; g.fillStyle = '#fff'; g.fillRect(0, 0, 400, 300); g.fillStyle = '#000'; for (let i = 0; i < 32; i++) if (x >> i & 1) g.fillRect(i % 8 * 50, (i >> 3) * 75, 50, 75); d.items.add(new File([await new Promise(r => c.toBlob(r))], name + '.png')); const i = document.querySelector('#files'); i.files = d.files; i.dispatchEvent(new Event('change')); }, name);
  const DO = {      // how often, and what
    add: [12, () => add(name())], send: [16, () => click('#send')], 'send twice': [5, async () => { await click('#send'); await page.waitForTimeout(rnd(40)); await click('#send'); }], 'clear list': [1, () => click('#clear-queue')], remove: [5, () => click('#queue .item .row button:last-child', rnd(9))],
    trap: [6, () => { trap ??= { type: rnd(4) ? END : one([INFO, LIST, BEGIN, DATA, ABORT]), n: 1 + rnd(2), early: !rnd(5), mute: !!rnd(4), restart: !rnd(3) }; }], swap: [1, () => plug(here === 0 ? 1 : 0)], slow: [2, () => { const ms = rnd(3) * 20; for (const a of apps) a.slow = q => (q.type === DATA ? ms >> 2 : ms); }],
    unreadable: [1, () => { for (const a of apps) for (const p of a.photos) p.dead = !rnd(4); }], 'without notes': [once, () => { for (const a of apps) for (const p of a.photos) p.headless = !rnd(4); }],
    readable: [once ? 6 : 2, () => { for (const a of apps) for (const p of a.photos) p.dead = p.headless = false; }], 'memory fails': [1, () => { const a = one(apps); if (!a.steady) a.info.store = 'error'; }], 'memory works': [5, () => { for (const a of apps) if (!a.steady) a.info.store = 'ok'; }],
    look: [3, () => click('nav button', rnd(2))], 'delete one': [2, () => click('#gallery .danger', rnd(9))], 'delete all': [1, () => click('#clear')], yes: [4, () => click('#ask[open] [value=yes]')], no: [2, () => click('#ask[open] [value=no]')],
    choose: [4, () => click('#help[open] #help-go')], cancel: [2, () => click('#help[open] #help-cancel')], 'open again': [1, () => next(async () => { await page.reload(); here = 0; await page.waitForSelector('body[data-ready]'); await watch(); })] };
  const all = Object.entries(DO).flatMap(([name, [n]]) => Array(n).fill(name)), look = async () => { wrong.push(...await page.evaluate(() => window.__wrong.splice(0))); if (wrong.length) check(false, `${wrong[0]} [${story.slice(-14).join(', ')}]`); };
  await page.evaluate(m => localStorage.setItem('picpak.frames', m), [A, B].join()); await watch(); await click('#connect'); await add(name());
  for (let i = 0; i < STEPS; i++) { const what = one(all); story.push(what); await DO[what][1](); await page.waitForTimeout(rnd(8) ? rnd(50) : 200); await look(); }
  // Everything works again
  trap = null; await page.waitForTimeout(600); for (const a of apps) { a.slow = () => 0; if (!a.steady) a.info.store = 'ok'; for (const p of a.photos) p.dead = p.headless = false; } await click('#ask[open] [value=no]'); await click('#help[open] #help-cancel'); await plug(-1); await t.quiet(300); await plug(0); await t.wait(() => /\d photo/.test(document.querySelector('#status-text').textContent), null, 15000); await click('nav button', 1); await t.quiet(400); await add(name()); await t.quiet(400);
  const open = () => page.locator('#queue .item:not(:has(.state.ok))').count(); for (let i = 0; i < 4 && await open(); i++) { await click('#send'); await t.quiet(500); } await look();
  const cards = (await t.cards()).map(c => c.name), there = titles(apps[0]); check(!await open() && cards.every(n => there.filter(m => m === n).length === 1), `everything in the list (${cards.length}) is on the frame (${there.length}), once, and marked as sent. Before that ${did.ended} uploads ended, the cable was pulled ${did.pulled} times, ${did.unheard} times before the answer (and ${did.unread} times the notes of that photo could not be read then): ` + await t.notice());
};
const seeds = (process.env.SEEDS || '2,3,4,5,8').split(',').map(Number); await run(Object.fromEntries(seeds.map(s => [`S8 S9 life ${s}`, life(s)])), 'RANDOM CLICKS: PASSED');
