// SPDX-License-Identifier: MIT
// The page in a real browser, opened from disk, without a frame: node test/browser/offline.mjs
import { openPage, fixture, check, log, canvasStats } from './common.mjs';
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import os from 'node:os';
const { browser, page, requests, errors } = await openPage();
try {
  check(await page.evaluate(() => isSecureContext), 'opened from disk, secure context'); log('Web Serial in this browser:', await page.evaluate(() => 'serial' in navigator));
  const tmp = os.homedir() + '/esp/tmp/pp'; mkdirSync(tmp, { recursive: true }); writeFileSync(tmp + '/broken.jpg', 'not a picture'); writeFileSync(tmp + '/broken.heic', readFileSync(fixture('plain.heic')).subarray(0, 3000));
  await page.setInputFiles('#files', ['plain.png', 'turned.jpg', 'plain.webp', 'plain.heic', 'turned.heic', 'face.png'].map(fixture).concat(tmp + '/broken.jpg', tmp + '/broken.heic'));
  await page.waitForFunction(() => document.querySelector('#send').textContent.includes('6 photos') && !document.querySelector('#send').disabled, null, { timeout: 30000 });
  const names = await page.$$eval('.item .name', e => e.map(x => x.textContent)); check(names.length === 8, 'six photos and two unreadable files: ' + names.join(', '));
  const bad = await page.$$eval('.state.bad', e => e.map(x => x.textContent)); check(bad.length === 2, 'clear messages: ' + bad.join(' | '));
  const INKS = ['18,20,18', '205,206,198', '202,174,62', '164,63,55'];
  const sizes = []; for (let i = 1; i <= 6; i++) { const s = await canvasStats(page, `#queue .item:nth-child(${i}) canvas`); check(Object.keys(s.colours).every(c => INKS.includes(c)), `photo ${i}: only the four inks, ${s.w}x${s.h}`); sizes.push(s.w + 'x' + s.h); }
  check(sizes.join() === '400x300,300x400,400x300,400x300,300x400,400x300', 'EXIF and HEIC rotation give upright photos the upright shape');
  // where is the red corner? top left in the source; turned clockwise by EXIF 6 it is top right
  const corner = (n, x, y) => page.$eval(`#queue .item:nth-child(${n}) canvas`, (c, [x, y]) => { const d = c.getContext('2d').getImageData(x < 0 ? c.width + x : x, y, 40, 40).data; let r = 0; for (let i = 0; i < d.length; i += 4) r += d[i] === 164; return r / 1600; }, [x, y]);
  for (const [n, x, what] of [[1, 5, 'PNG'], [4, 5, 'HEIC'], [2, -45, 'turned JPEG'], [5, -45, 'turned HEIC']]) check(await corner(n, x, 5) > 0.5, 'red corner in place: ' + what);
  // the outermost rows must look like the ones next to them (no line around the picture)
  const edge = await page.$eval('#queue .item:nth-child(6) canvas', c => { const row = y => { const d = c.getContext('2d').getImageData(0, y, 400, 1).data; let n = 0; for (let i = 0; i < d.length; i += 4) n += d[i] === 202; return n; }; return [row(0), (row(4) + row(5) + row(6) + row(7)) / 4]; }); check(edge[0] < edge[1] * 1.6 + 12, `no yellow line at the edge (${edge})`);

  await page.click('#queue .item:nth-child(6) .pic'); await page.waitForSelector('#editor[open]');
  await page.waitForTimeout(150); const shot = () => page.$eval('#preview', c => { const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; let h = 0; for (let i = 0; i < d.length; i += 4) h = (h * 31 + d[i] + d[i + 2]) | 0; return c.width + ':' + h; });
  let last = await shot(); const changes = async what => { await page.waitForTimeout(120); const s = await shot(); check(s !== last, what + ' changes the preview'); last = s; };
  const box = await page.locator('#preview').boundingBox(), mid = [box.x + box.width / 2, box.y + box.height / 2];
  await page.mouse.move(...mid); await page.mouse.wheel(0, -300); await changes('mouse wheel');
  await page.mouse.down(); await page.mouse.move(mid[0] + 60, mid[1] + 40, { steps: 4 }); await page.mouse.up(); await changes('dragging');
  await page.fill('#zoom', '0.5'); await changes('zoom slider'); await page.click('#auto'); await changes('Automatic');
  await page.click('[data-shape=portrait]'); await changes('Upright'); check(last.startsWith('300:'), 'upright is 300 wide'); await page.click('[data-shape=landscape]'); await changes('Wide');
  await page.click('[data-fit="1"]'); await changes('Whole photo'); await page.click('.swatch[data-ink="3"]'); await changes('border colour');
  const border = await page.$eval('#queue .item:nth-child(6) canvas', c => { const d = c.getContext('2d').getImageData(0, 0, 40, 300).data; for (let i = 0; i < d.length; i += 4) if (d[i] !== 164) return false; return true; }); check(border, 'border is solid red');
  const cover = await page.$eval('#preview', c => [[9, 150], [390, 150], [200, 9], [200, 290], [10, 150]].map(([x, y]) => c.getContext('2d').getImageData(x, y, 1, 1).data[0]).join()); check(cover === '243,243,243,243,164', 'preview shows the edge of the case ' + cover);
  await page.click('[data-fit="0"]'); await changes('Fill the frame'); await page.click('#rotate'); await changes('Turn'); for (let i = 0; i < 3; i++) await page.click('#rotate'); await page.waitForTimeout(120); last = await shot();
  for (const [k, v] of [['bright', 60], ['contrast', 50], ['sat', 70]]) { await page.fill(`[data-look=${k}]`, String(v)); await changes(k); }
  for (const m of ['atkinson', 'ordered', 'none']) { await page.selectOption('#method', m); await changes('style ' + m); }
  await page.click('#look-reset'); await changes('Reset look');
  const t = await page.evaluate(async () => { const c = document.querySelector('[data-look=bright]'); const t = performance.now(); for (let i = 1; i <= 10; i++) { c.value = i; c.oninput(); await new Promise(r => requestAnimationFrame(() => setTimeout(r))); } return (performance.now() - t) / 10; }); check(t < 120, `live preview: ${t.toFixed(0)} ms per change`);
  await page.click('#done');
  for (const tab of ['frame', 'settings', 'software', 'photos']) { await page.click(`nav [data-tab=${tab}]`); check(await page.isVisible('#tab-' + tab), 'tab ' + tab); }
  const blocked = await page.evaluate(async () => { const r = []; try { await fetch('https://example.com/'); r.push('fetch worked'); } catch { /* good */ } r.push(...await new Promise(ok => { const i = new Image(); i.onload = () => ok(['image loaded']); i.onerror = () => ok([]); i.src = 'https://example.com/x.png'; })); return r; }); check(!blocked.length, 'the page rules block every connection');
  const real = requests.filter(u => !u.startsWith('file://') && !u.includes('example.com')); check(real.length === 0 && requests.filter(u => u.startsWith('file://')).length === 1, 'the page loads nothing but itself');
  const other = errors.filter(e => !/example\.com|Content Security Policy|ERR_/.test(e)); check(!other.length, 'no script errors ' + other.join());
  console.log('OFFLINE PAGE TESTS PASSED');
} finally { await browser.close(); }
