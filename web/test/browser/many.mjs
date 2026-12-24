// SPDX-License-Identifier: MIT
// Many large photos at once must not exhaust the memory: node test/browser/many.mjs [usual | largest | worker]
// Of every photo is written down when it was ready, how much memory the browser took meanwhile, and what became of the workers. So a run that fails says how far it came, and with what.
import { check, log, memory } from './common.mjs';
import { run } from './frames.mjs';

/** Counts the workers of the page: how many were started, how many ended with an error, and what they said. */
const kit = { init: page => page.addInitScript(() => {
  const w = window.__workers = { started: 0, ended: 0, failed: [] }; window.Worker = class extends Worker { constructor(...a) { super(...a); w.started++; this.addEventListener('error', e => { w.failed.push(e.message || 'error'); }); } terminate() { w.ended++; super.terminate(); } };
}) };
/** Choose n photos of this size at once, and look on. -> the most memory in MB that the browser took for that, all its processes together, above what it had before */
async function open(t, m, n, w, h) {
  const { page } = t; await page.evaluate(async ([n, w, h]) => {
    const some = [], d = new DataTransfer(), c = document.createElement('canvas'), g = c.getContext('2d'); c.width = w; c.height = h;
    for (let k = 0; k < Math.min(n, 6); k++) { for (let i = 0; i < 300; i++) { g.fillStyle = `hsl(${(k * 60 + i * 7) % 360} 80% ${20 + i % 60}%)`; g.fillRect(i * 7919 % w, i * 104729 % h, w / 5, h / 5); } g.fillStyle = '#fff'; g.font = h * 0.3 + 'px sans-serif'; g.fillText(k, w * 0.2, h * 0.6); some.push(await new Promise(r => c.toBlob(r, 'image/jpeg', 0.9))); }
    c.width = c.height = 0; for (let k = 0; k < n; k++) d.items.add(new File([some[k % some.length]], `photo ${k}.jpg`)); window.__chosen = d.files;
  }, [n, w, h]);
  await page.waitForTimeout(1000); const before = m.now(), t0 = Date.now(); m.peak(); await page.evaluate(() => { const i = document.querySelector('#files'); i.files = window.__chosen; i.dispatchEvent(new Event('change')); });
  let ready = 0, last = t0, most = 0, s; for (;;) {
    s = await page.evaluate(() => ({ ready: document.querySelectorAll('#queue canvas').length, bad: [...document.querySelectorAll('#queue .state.bad')].map(e => e.textContent), over: !document.querySelector('#send').disabled && !/Opening/.test(document.querySelector('#queue').textContent), ...window.__workers }));
    if (s.ready > ready) { const now = Date.now(), mb = m.peak() - before; most = Math.max(most, mb); log(`photo ${s.ready} of ${n}: ready after ${((now - t0) / 1000).toFixed(1)} s, ${now - last} ms${s.ready - ready > 1 ? ` with ${s.ready - ready - 1} others` : ''}, ${Math.round(mb)} MB at the most, workers: ${s.started} started, ${s.ended} ended, ${s.failed.length} failed`); ready = s.ready; last = now; }
    if (s.over) break; if (Date.now() - t0 > 150000) check(false, `after 150 s only ${ready} of ${n} photos are ready, the last one ${((Date.now() - last) / 1000).toFixed(0)} s ago. ${Math.round(m.peak() - before)} MB. Workers: ${JSON.stringify([s.started, s.ended, s.failed])} ${s.bad.join(' | ')}`); await page.waitForTimeout(50);
  }
  most = Math.round(Math.max(most, m.peak() - before)); log(`${n} photos of ${w * h / 1e6} megapixels opened, ${((Date.now() - t0) / n).toFixed(0)} ms each, ${most} MB at the most`); check(ready === n && !s.bad.length && !s.failed.length, `all ${n} are in the list, and no worker has failed ${[...s.bad, ...s.failed].join(' | ')}`); return most;
}
const TESTS = {
  async 'usual: 60 photos of 12 megapixels'(on) {
    const t = await on([]), { page } = t, mb = await open(t, memory(), 60, 4000, 3000); check(mb < 700, `with less than 700 MB (${mb})`);
    await page.click('#queue .item:nth-child(3) .pic'); await page.waitForSelector('#editor[open]'); await page.fill('[data-look=bright]', '50'); await page.click('#look-all'); await t.wait(() => document.querySelector('#look-all').textContent.includes('✓')); check(true, 'same look for all');
    await page.click('#next'); await page.click('#next'); await t.wait(() => document.querySelector('#title').value === 'photo 4'); await page.click('#rotate'); await page.waitForTimeout(150); await page.click('#done'); await page.waitForTimeout(100);
    check(await page.$eval('#queue .item:nth-child(5) canvas', c => c.width) === 300, 'edited photo is updated in the list');
  },
  async 'largest: five photos of 64 megapixels, more than that is not possible'(on) { const t = await on([]), mb = await open(t, memory(), 5, 8000, 8000); check(mb < 1200, `with less than 1200 MB (${mb})`); },
  async 'a worker that dies takes no photo with it'(on) {
    const t = await on([]); await t.page.evaluate(() => { const post = Worker.prototype.postMessage; let n = 0; Worker.prototype.postMessage = function (m, ...r) { if (m.type === 'faces' && ++n === 2) setTimeout(() => this.onerror(Object.assign(new ErrorEvent('error', { message: 'out of memory', cancelable: true })))); else post.call(this, m, ...r); }; });
    await t.add('one', 'two', 'three', 'four'); const s = await t.page.evaluate(() => window.__workers); check((await t.cards()).every(c => c.text === 'Ready to send') && s.started === 2 && s.ended === 1, `the second one was looking for faces when it died: all four are ready, and a new worker goes on (${s.started} started, ${s.ended} ended)`);
  },
};
await run(TESTS, 'MANY PHOTOS: PASSED', kit);
