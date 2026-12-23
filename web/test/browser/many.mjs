// SPDX-License-Identifier: MIT
// Many large photos at once must not exhaust the memory: node test/browser/many.mjs [usual | largest]
import { openPage, check, log, memory } from './common.mjs';
const { browser, page, errors } = await openPage(), N = 60, m = memory(), ready = () => page.waitForFunction(() => !document.querySelector('#send').disabled && !/Opening/.test(document.querySelector('#queue').textContent), null, { timeout: 100000 });
/** Choose n photos of this size at once. -> the most memory in MB that the browser took for that, all its processes together, above what it had before */
const open = async (n, w, h) => {
  await page.evaluate(async ([n, w, h]) => {
    const some = [], d = new DataTransfer(), c = document.createElement('canvas'), g = c.getContext('2d'); c.width = w; c.height = h;
    for (let k = 0; k < Math.min(n, 6); k++) { for (let i = 0; i < 300; i++) { g.fillStyle = `hsl(${(k * 60 + i * 7) % 360} 80% ${20 + i % 60}%)`; g.fillRect(i * 7919 % w, i * 104729 % h, w / 5, h / 5); } g.fillStyle = '#fff'; g.font = h * 0.3 + 'px sans-serif'; g.fillText(k, w * 0.2, h * 0.6); some.push(await new Promise(r => c.toBlob(r, 'image/jpeg', 0.9))); }
    c.width = c.height = 0; for (let k = 0; k < n; k++) d.items.add(new File([some[k % some.length]], `photo ${k}.jpg`)); window.__chosen = d.files;
  }, [n, w, h]);
  await page.waitForTimeout(1000); const before = m.now(), t = Date.now(); m.peak(); await page.evaluate(() => { const i = document.querySelector('#files'); i.files = window.__chosen; i.dispatchEvent(new Event('change')); }); await ready();
  const mb = Math.round(m.peak() - before); log(`${n} photos of ${w * h / 1e6} megapixels opened, ${((Date.now() - t) / n).toFixed(0)} ms each, ${mb} MB at the most`); return mb;
};
const part = process.argv[2];
try {
  if (part !== 'largest') {
    const usual = await open(N, 4000, 3000); check(await page.locator('#queue canvas').count() === N && usual < 700, `all ${N} are in the list, with less than 700 MB (${usual})`);
    await page.click('#queue .item:nth-child(3) .pic'); await page.waitForSelector('#editor[open]'); await page.fill('[data-look=bright]', '50'); await page.click('#look-all'); await page.waitForFunction(() => document.querySelector('#look-all').textContent.includes('✓'), null, { timeout: 60000 }); check(true, 'same look for all');
    await page.click('#next'); await page.click('#next'); await page.waitForFunction(() => document.querySelector('#title').value === 'photo 4'); await page.click('#rotate'); await page.waitForTimeout(150); await page.click('#done'); await page.waitForTimeout(100);
    check(await page.$eval('#queue .item:nth-child(5) canvas', c => c.width) === 300, 'edited photo is updated in the list');
  }
  if (part !== 'usual') { await page.evaluate(() => document.querySelector('#clear-queue').click()); const large = await open(5, 8000, 8000); check(await page.locator('#queue canvas').count() === 5 && large < 1200, `five of the largest photos that are possible, with less than 1200 MB (${large})`); }
  check(!errors.length, 'no errors ' + errors.join()); console.log('MANY PHOTOS: PASSED');
} finally { await browser.close(); }
