// SPDX-License-Identifier: MIT
// The page with simulated frames plugged in, for the tests in installer.mjs and trouble.mjs.
// PAGE selects another page: tests/on_old_code.sh runs some of them on the reviewed pages, where they must fail.
import { openPage, check, log } from './common.mjs';
import { FakeApp, SimFrame, plugIn } from '../helpers/frame.mjs';
export const A = '02:00:00:00:00:01', B = '02:00:00:00:00:02', bin = (name, buffer) => ({ name, mimeType: 'application/octet-stream', buffer });
/** A frame with our software and so many photos; without flash, so its loader does not work. info: what it says about itself, see FakeApp. */
export const frameOf = (mac, info, photos = 0) => { const app = new FakeApp(mac, info); for (let i = 1; i <= photos; i++) app.addPhoto(i); return new SimFrame(mac, null, { app }); };

/** Open the page with these frames. save: how the browser's "save as" behaves. granted: frames that the browser may use without asking. present: those that are plugged in. */
async function setup(frames, { save = 'works', granted, present } = {}) {
  let ctl; const o = await openPage(async p => {
    ctl = await plugIn(p, frames, { granted, present });
    await p.addInitScript(save => {
      window.__files = {}; window.__save = save;
      if (save === 'none') { delete window.showSaveFilePicker; window.showSaveFilePicker = undefined; HTMLAnchorElement.prototype.click = function () { window.__download = this.download; }; return; }   // a browser that blocks downloads without a word
      window.showSaveFilePicker = async ({ suggestedName: name }) => {
        const how = window.__save; if (how === 'cancel') throw new DOMException('The user aborted a request.', 'AbortError'); if (how === 'refused') { HTMLAnchorElement.prototype.click = () => {}; throw new DOMException('Not allowed here.', 'SecurityError'); }
        const parts = []; return { name, async createWritable() { return { async write(b) { if (how === 'full') throw new DOMException('No space left.', 'QuotaExceededError'); parts.push(how === 'short' ? b.subarray(0, 5e6) : b); }, async close() { window.__files[name] = new Blob(parts); }, async abort() {} }; }, async getFile() { return new File(parts, name); } };
      };
    }, save);
  });
  /** The message on top, "" while there is none: what stands in a hidden bar is an old one. */
  const { page } = o, text = s => page.textContent(s), notice = async () => (await page.isVisible('#notice') ? text('#notice span') : ''), tab = name => page.click(`nav [data-tab=${name}]`);
  const wait = (f, a, t = 60000) => page.waitForFunction(f, a, { timeout: t }), busy = () => wait(() => document.querySelector('#sw-progress').hidden);
  /** The line about frames that still wait for the computer ("" on pages that have none). */
  const left = async () => (await page.isVisible('#left') ? text('#left span') : '');
  const choose = async () => { await page.waitForSelector('#help[open]'); await page.click('#help-go'); };
  const software = () => tab('software');
  /** "Check the frame", until its original software was recognised and it waits in the loader */
  const look = async () => { await software(); await page.click('#sw-check'); await choose(); await page.waitForSelector('#sw-stock:not([hidden])', { timeout: 30000 }); await busy(); };
  /** "Check the frame", until our software was recognised and it is connected again: now it can be updated. */
  const ours = async () => { await software(); await page.click('#sw-check'); await page.waitForSelector('#sw-ours:not([hidden])', { timeout: 60000 }); };
  /** Choose a copy of the original software to go back to, and say yes. */
  const back = async copy => { await software(); await page.evaluate(() => document.querySelectorAll('details').forEach(d => { d.open = true; })); await page.setInputFiles('#sw-restore', bin('copy.bin', copy)); await page.waitForSelector('#ask[open]', { timeout: 60000 }); await yes(); };
  /** Tick "I have two copies" where that is possible (the page of the first review does not ask). */
  const two = async () => { if (await page.locator('#sw-two').count() && await page.isEnabled('#sw-two')) await page.check('#sw-two'); };
  const canInstall = async () => { await two(); return page.isEnabled('#sw-install'); };
  const ready = async () => { await wait(() => !(document.querySelector('#sw-two') || document.querySelector('#sw-install')).disabled); if (await page.locator('#sw-two').count()) { check(await page.isDisabled('#sw-install'), 'without the tick for the second copy nothing can be installed'); await two(); } await page.waitForSelector('#sw-install:not([disabled])'); };
  /** Say yes if the question is still there. */
  const yes = async () => { if (await page.isVisible('#ask')) await page.evaluate(() => document.querySelector('#ask [value=yes]').click()); };
  const connect = async (i = 0) => { await ctl.pick(i); await page.click('#connect'); await choose(); await wait(() => /photo/.test(document.querySelector('#status-text').textContent)); };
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
  /** The cards in the list: { name, ok (marked as sent), text }. */
  const cards = () => page.$$eval('#queue .item', l => l.map(e => ({ name: e.querySelector('.name').textContent, ok: e.querySelector('.state')?.classList.contains('ok') || false, text: e.querySelector('.state')?.textContent ?? '' })));
  return { ...o, ctl, text, notice, left, wait, busy, choose, look, ours, back, software, tab, canInstall, ready, two, yes, connect, close, quiet, add, cards };
}

/** Run the tests that are named on the command line, or all, each in a browser of its own. --list: only print their names, for run.sh. */
export async function run(tests, passed) {
  if (process.argv[2] === '--list') { console.log(Object.keys(tests).join('\n')); process.exit(0); }
  const want = process.argv.slice(2), names = Object.keys(tests).filter(n => !want.length || want.some(w => n.includes(w))); let failed = names.length ? 0 : 1; if (failed) console.log('FAILED: there is no such test');
  for (const name of names) {
    let t; log('== ' + name);
    try { await tests[name](async (...a) => (t = await setup(...a))); check(t.requests.every(u => u.startsWith('file://')), 'no network requests'); if (!process.env.PAGE) check(!t.errors.length, 'no script errors ' + t.errors.join()); }
    catch (e) { failed++; console.log(`FAILED ${name}: ${e.message.split('\n')[0]}`); if (t) log('notice:', await t.notice().catch(() => '')); } finally { await t?.browser.close(); }
  }
  console.log(failed ? `${failed} FAILED` : passed); process.exit(failed ? 1 : 0);
}
