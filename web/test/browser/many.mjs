// SPDX-License-Identifier: MIT
// 60 large photos at once must not exhaust the memory: node test/browser/many.mjs
import { openPage, check, log } from './common.mjs';
const { browser, page, errors } = await openPage(); const N = 60;
try {
  await page.evaluate(async n => { const f = []; for (let k = 0; k < n; k++) { const c = document.createElement('canvas'); c.width = 4000; c.height = 3000; const g = c.getContext('2d'); g.fillStyle = `hsl(${k * 6} 80% 50%)`; g.fillRect(0, 0, 4000, 3000); g.fillStyle = '#fff'; g.font = '900px sans-serif'; g.fillText(k, 900, 1800); f.push(new File([await new Promise(r => c.toBlob(r, 'image/jpeg', 0.8))], `photo ${k}.jpg`)); } const d = new DataTransfer(); f.forEach(x => d.items.add(x)); const i = document.querySelector('#files'); i.files = d.files; i.dispatchEvent(new Event('change')); }, N);
  const t = Date.now(); await page.waitForFunction(n => document.querySelector('#send').textContent.includes(n + ' photos') && !document.querySelector('#send').disabled, N, { timeout: 100000 }); log(`${N} photos of 12 megapixels opened, ${((Date.now() - t) / N).toFixed(0)} ms each`);
  await page.click('#queue .item:nth-child(3) .pic'); await page.waitForSelector('#editor[open]'); await page.fill('[data-look=bright]', '50'); await page.click('#look-all'); await page.waitForFunction(() => document.querySelector('#look-all').textContent.includes('✓'), null, { timeout: 60000 }); check(true, 'same look for all');
  await page.click('#next'); await page.click('#next'); await page.waitForFunction(() => document.querySelector('#title').value === 'photo 4'); await page.click('#rotate'); await page.waitForTimeout(150); await page.click('#done'); await page.waitForTimeout(100);
  check(await page.$eval('#queue .item:nth-child(5) canvas', c => c.width) === 300, 'edited photo is updated in the list'); check(!errors.length, 'no errors ' + errors.join()); console.log('MANY PHOTOS: PASSED');
} finally { await browser.close(); }
