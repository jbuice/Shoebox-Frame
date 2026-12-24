// SPDX-License-Identifier: MIT
// A page with simulated frames plugged in, for the tests of both pages. PAGE selects another file: tests/on_old_code.sh runs some of them on the pages that
// were reviewed before, where they must fail.
import { existsSync, mkdirSync, writeFileSync } from 'node:fs';
import { Infrastructure, check, log, openPage } from './common.mjs';
import { FakeApp, SimFrame, plugIn } from '../helpers/frame.mjs';
import { program } from '../helpers/sim.mjs';
import { createHash } from 'node:crypto';
export const A = '02:00:00:00:00:01', B = '02:00:00:00:00:02', bin = (name, buffer) => ({ name, mimeType: 'application/octet-stream', buffer });
/** A frame with our software and so many photos; without flash, so its loader does not work. info: what it says about itself, see FakeApp. */
export const frameOf = (mac, info, photos = 0) => { const app = new FakeApp(mac, info); for (let i = 1; i <= photos; i++) app.addPhoto(i); return new SimFrame(mac, null, { app }); };

/** Choose one picture of 400 x 300 or 300 x 400. Hung as they are meant to, `wide` and `upright` show different things, but for the screen their bytes are the same ones (ASTRA, turns.mjs). k: another one of the same shape. */
export const picture = async (t, tall, k = 0) => {
  await t.tab('photos'); const n = await t.page.locator('#queue canvas').count(); await t.page.evaluate(async ([tall, k]) => {
    const d = new DataTransfer(), c = document.createElement('canvas'); c.width = tall ? 300 : 400; c.height = tall ? 400 : 300; const g = c.getContext('2d'); g.fillStyle = '#fff'; g.fillRect(0, 0, c.width, c.height); g.fillStyle = '#000'; if (tall) g.fillRect(0, 300 - 40 * k, 300, 100); else g.fillRect(40 * k, 0, 100, 300);
    d.items.add(new File([await new Promise(r => c.toBlob(r))], `${tall ? 'upright' : 'wide'}${k || ''}.png`, { lastModified: 1.7e12 })); const i = document.querySelector('#files'); i.files = d.files; i.dispatchEvent(new Event('change'));
  }, [tall, k]); await t.wait(n => document.querySelectorAll('#queue canvas').length > n && !document.querySelector('#send').disabled, n);
};

/** Every time that the reset line of this frame is pulled: did it draw then (busy), or was it in its loader (loader)? Its program is not asked, and does not know of it. */
export const resets = f => { const real = f.signals.bind(f), l = [], on = () => f.lines.rts && !f.lines.dtr; f.signals = s => { const was = on(), { loader } = f, busy = !loader && !!f.app?.info.busy; real(s); if (on() && !was) l.push({ at: Date.now(), loader, busy }); }; return l; };

/** The page's clock runs so many times as fast. What it waits for less than 100 ms is not made shorter. */
export const fastClock = (page, k) => page.addInitScript(k => {
  const later = setTimeout, every = setInterval, now = Date.now.bind(Date), t0 = now(), ms = n => (n > 100 ? Math.max(100, n / k) : n); window.setTimeout = (f, n, ...a) => later(f, ms(n), ...a); window.setInterval = (f, n, ...a) => every(f, ms(n), ...a); Date.now = () => t0 + (now() - t0) * k;
}, k);
/** The page brings along a small simulated program of this version, instead of the real one. */
const bringing = version => html => {
  const app = program('picpak_family', version, 40000, 9), manifest = { name: 'simulated', version, chip: 'esp32c3', app: { file: 'picpak_family.bin', sha256: createHash('sha256').update(app).digest('hex'), size: app.length, build: app.subarray(176, 208).toString('hex').slice(0, 9) } };
  const put = (id, s) => { const re = new RegExp(`(id="${id}">)[^<]*`); check(re.test(html), 'the page has its data ' + id); html = html.replace(re, (_, a) => a + s); }; put('fw-manifest', JSON.stringify(manifest)); put('fw-app', app.toString('base64')); return html;
};
/** Open the page with these frames. granted: frames that the browser may use without asking. present: those that are plugged in. brings: the page has a program of this version. fast: see fastClock. inside: see openPage. Whatever else is given goes to kit.init, before the page is there.
 *  kit: { file, init(page, more), helpers(t) }: which page, and what its own tests need beside what is here. */
async function setup(frames, { granted, present, brings, fast, inside, ...more } = {}, kit = {}) {
  let ctl; const o = await openPage(async p => { ctl = await plugIn(p, frames, { granted, present }); if (fast) await fastClock(p, fast); await kit.init?.(p, more); }, { file: kit.file, edit: brings && bringing(brings), inside });
  /** The message on top, "" while there is none: what stands in a hidden bar is an old one. */
  const { page } = o, text = s => page.textContent(s), notice = async () => (await page.isVisible('#notice') ? text('#notice span') : ''), tab = name => page.click(`nav [data-tab=${name}]`);
  const wait = (f, a, t = 60000) => page.waitForFunction(f, a, { timeout: t }), busy = () => wait(() => document.querySelector('#sw-progress').hidden);
  /** The line about frames that still wait for the computer ("" on pages that have none). */
  const left = async () => (await page.isVisible('#left') ? text('#left span') : '');
  const choose = async () => { await page.waitForSelector('#help[open]'); await page.click('#help-go'); };
  /** Say yes if the question is still there. */
  const yes = async () => { if (await page.isVisible('#ask')) await page.evaluate(() => document.querySelector('#ask [value=yes]').click()); };
  const connected = (ms = 8000) => wait(() => /photo/.test(document.querySelector('#status-text').textContent), null, ms);
  const connect = async (i = 0) => { await ctl.pick(i); await page.click('#connect'); await choose(); await connected(60000); };
  /** The message is closed, so that the next one can be told from it. */
  const close = async () => { if (await page.isVisible('#notice')) await page.click('#notice button'); };
  /** Until no frame has been asked anything for a while: whatever a click has begun is over. */
  const quiet = async (ms = 700) => { for (let n = -1, now; (now = frames.reduce((s, f) => s + (f.app?.log.length || 0), 0)) !== n; n = now) await page.waitForTimeout(ms); };
  /** Choose pictures in the page, each made from its name: the same name gives the same file again. */
  const add = async (...names) => {
    const n = await page.locator('#queue canvas').count(); await tab('photos');
    await page.evaluate(async names => { const d = new DataTransfer(); for (const name of names) { const c = document.createElement('canvas'), g = c.getContext('2d'); c.width = 400; c.height = 300; let x = 7; for (const k of name) x = x * 31 + k.charCodeAt(0) >>> 0; g.fillStyle = '#fff'; g.fillRect(0, 0, 400, 300); g.fillStyle = '#000'; for (let i = 0; i < 32; i++) if (x >> i & 1) g.fillRect(i % 8 * 50, (i >> 3) * 75, 50, 75); d.items.add(new File([await new Promise(r => c.toBlob(r))], name + '.png', { lastModified: 1.7e12 })); } const i = document.querySelector('#files'); i.files = d.files; i.dispatchEvent(new Event('change')); }, names);
    await wait(n => document.querySelectorAll('#queue canvas').length >= n && !document.querySelector('#send').disabled, n + names.length);
  };
  /** The cards in the list: { name, ok (marked as sent), bad, text }. */
  const cards = () => page.$$eval('#queue .item', l => l.map(e => { const s = e.querySelector('.state'); return { name: e.querySelector('.name').textContent, ok: s?.classList.contains('ok') || false, bad: s?.classList.contains('bad') || false, text: s?.textContent ?? '' }; }));
  /** The message on top as soon as it fits, or else whatever is there after that time. */
  const message = async (re, ms = 6000) => { await wait(([s, f]) => { const n = document.querySelector('#notice'); return !n.hidden && new RegExp(s, f).test(n.querySelector('span').textContent); }, [re.source, re.flags], ms).catch(() => {}); return notice(); };
  const isBad = () => page.$eval('#notice', n => !n.hidden && n.classList.contains('bad'));
  const t = { ...o, ctl, text, notice, left, wait, busy, choose, tab, yes, connected, connect, close, quiet, add, cards, message, isBad };
  return Object.assign(t, kit.helpers?.(t));
}

/** Run the tests that are named on the command line, or all, each in a browser of its own. --list: only print their names, for run.sh. What the page looked like when a test failed is kept in the
 *  folder $KEEP. Exit code 2: not the page has failed, but the browser. */
export async function run(tests, passed, kit) {
  if (process.argv[2] === '--list') { console.log(Object.keys(tests).join('\n')); process.exit(0); }
  const want = process.argv.slice(2), names = Object.keys(tests).filter(n => !want.length || want.some(w => n.includes(w))); let failed = names.length ? 0 : 1, broken = 0; if (failed) console.log('FAILED: there is no such test');
  for (const name of names) {
    let t; log('== ' + name);
    try { await tests[name](async (...a) => (t = await setup(a[0], a[1], kit))); check(t.requests.every(u => u.startsWith('file://')), 'no network requests'); if (!process.env.PAGE) check(!t.errors.length, 'no script errors ' + t.errors.join()); }
    catch (e) {
      const why = t?.broken || (e instanceof Infrastructure && e.message); if (why) broken++; else failed++; console.log(why ? `NOT TESTED ${name}: ${why}` : `FAILED ${name}: ${e.message.split('\n')[0]}`);
      if (t && !why) { log('notice:', await t.notice().catch(() => '')); await keep(t, name).catch(x => log('nothing kept:', x.message)); }
    } finally { await t?.browser.close().catch(() => {}); }
  }
  console.log(failed ? `${failed} FAILED` : broken ? `${broken} NOT TESTED` : passed); process.exit(failed ? 1 : broken ? 2 : 0);
}
async function keep(t, name) {
  const dir = process.env.KEEP; if (!dir) return; if (!existsSync(dir)) mkdirSync(dir, { recursive: true }); const f = `${dir}/${name.replace(/\W+/g, '_').slice(0, 80)}`;
  writeFileSync(f + '.txt', await t.page.evaluate(() => document.body.innerText)); await t.page.screenshot({ path: f + '.png' }); log('kept:', f + '.png');
}
