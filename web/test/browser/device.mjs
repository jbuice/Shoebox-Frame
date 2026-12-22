// SPDX-License-Identifier: MIT
// The page in a real browser, connected to the real test unit through bridge.py: node test/browser/device.mjs photos | update | read | cycle BACKUP.bin
// Photos that are on the frame stay; only the test's own are deleted. "update" installs the firmware contained in the page.
import { readFileSync } from 'node:fs';
import { openPage, realSerial, fixture, check, log, canvasStats } from './common.mjs';
const part = process.argv[2] || 'photos'; let bridge;
const { browser, page, requests, errors } = await openPage(async p => { bridge = await realSerial(p); });
const text = s => page.textContent(s), idle = () => page.waitForFunction(() => !document.querySelector('#gallery')?.textContent.includes('Being drawn'), null, { timeout: 60000 });
const connect = async () => { await page.click('#connect'); await page.waitForSelector('#help[open]'); await page.click('#help-go'); await page.waitForFunction(() => /photo/.test(document.querySelector('#status-text').textContent), null, { timeout: 20000 }); log('status:', await text('#status-text')); };
try {
  if (part === 'photos') {
    await connect();
    await page.click('nav [data-tab=frame]'); await page.waitForTimeout(500); const before = await page.locator('#gallery .item').count();
    await page.click('nav [data-tab=photos]'); await page.setInputFiles('#files', ['face.png', 'plain.heic', 'turned.jpg'].map(fixture)); await page.waitForFunction(() => document.querySelector('#send').textContent.includes('3 photos') && !document.querySelector('#send').disabled);
    const pic = sel => page.$eval(sel, c => { const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; let h = 0; for (let i = 0; i < d.length; i += 4) h = (Math.imul(h, 31) + d[i] + 256 * d[i + 2]) | 0; return c.width + 'x' + c.height + ':' + h; });
    const preview = []; for (let i = 1; i <= 3; i++) preview.push(await pic(`#queue .item:nth-child(${i}) canvas`));
    await page.evaluate(() => { document.querySelector('#send').click(); }); await page.waitForFunction(() => document.querySelectorAll('.state.ok').length === 3, null, { timeout: 20000 }); check(true, 'three photos sent: ' + await text('#notice span'));
    // a second page start has nothing in memory, so its thumbnails come from the frame's flash
    await page.evaluate(() => { window.__again = true; }); await page.reload(); await page.waitForSelector('body[data-ready]'); await connect(); await page.click('nav [data-tab=frame]');
    await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, before + 3); await page.waitForTimeout(1500);
    const item = k => `#gallery .item:nth-child(${before + k})`; for (let k = 1; k <= 3; k++) check(await pic(item(k) + ' canvas') === preview[k - 1], `photo ${k} read back from the frame is pixel for pixel the preview`);
    check((await text(item(1) + ' .state')).match(/drawn|screen/), 'the first new photo is on its way to the screen');
    await page.click(item(3) + ' [title=Earlier]'); await page.waitForTimeout(600); check(await text(item(2) + ' .name') === 'turned', 'order changed');
    await idle(); await page.waitForTimeout(6000); await page.waitForSelector('#gallery .item.showing', { timeout: 30000 });
    if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT });
    await page.click('nav [data-tab=settings]'); const old = await page.evaluate(() => { const f = document.querySelector('#settings').elements; return [f.name.value, f.interval.value, f.daily_at.value]; });
    await page.fill('[name=name]', 'Test <b>frame'); await page.check('[name=interval][value="7200"]'); await page.click('#settings [type=submit]'); await page.waitForFunction(() => document.querySelector('#notice span').textContent === 'Saved on the frame.'); check((await text('#status-text')).startsWith('Test <b>frame'), 'settings saved: ' + await text('#next-change'));
    await page.fill('[name=name]', old[0]); await page.fill('[name=daily_at]', '18:30'); await page.check('[name=interval][value="86400"]'); await page.click('#settings [type=submit]'); await page.waitForTimeout(500); check(/(18|6):30/.test(await text('#next-change')), 'daily at 18:30 by the clock of this computer: ' + await text('#next-change'));
    await page.fill('[name=daily_at]', old[2]); await page.check(`[name=interval][value="${old[1]}"]`); await page.click('#settings [type=submit]'); await page.waitForTimeout(500);
    await page.click('nav [data-tab=frame]'); await page.waitForTimeout(500);
    for (let k = 3; k >= 1; k--) { await page.click(item(k) + ' .danger'); await page.waitForSelector('#ask[open]'); await page.click('#ask [value=yes]'); await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, before + k - 1); } check(true, 'deleted again');
  }
  if (part === 'update' || part === 'read') {
    await connect(); const had = (await text('#status-text')).match(/(\d+) photo/)[1];
    await page.click('nav [data-tab=software]'); log(await text('#sw-state')); await page.click('#sw-check'); await page.waitForSelector('#sw-ours:not([hidden])', { timeout: 30000 }); check(true, await text('#sw-state'));
    if (part === 'update') {
      const t = Date.now(); await page.click('#sw-update'); await page.waitForFunction(() => /Updated|previous software/.test(document.querySelector('#notice span').textContent), null, { timeout: 100000 }); const n = await text('#notice span'); check(n.startsWith('Updated.'), `${n} (${((Date.now() - t) / 1000).toFixed(0)} s)`);
      check((await text('#status-text')).includes(had + ' photo'), 'still ' + had + ' photos'); log(await text('#sw-state'));
    }
  }
  if (part === 'cycle') {
    // Full round trip on the test unit, everything through the page: original software back, copy of it, install ours. About 20 minutes.
    const file = process.argv[3], original = readFileSync(file), minutes = t => ((Date.now() - t) / 60000).toFixed(1) + ' min';
    await page.evaluate(() => { delete window.showSaveFilePicker; window.showSaveFilePicker = undefined; });
    await connect(); await page.click('nav [data-tab=software]'); await page.evaluate(() => { document.querySelectorAll('details').forEach(d => { d.open = true; }); });
    await page.setInputFiles('#sw-restore', { name: 'x.bin', mimeType: 'application/octet-stream', buffer: original.subarray(0, 1 << 20) }); await page.waitForFunction(() => document.querySelector('#notice span').textContent.includes('not a complete')); check(true, 'half a copy is refused');
    let t = Date.now(); await page.setInputFiles('#sw-restore', file); await page.waitForSelector('#ask[open]'); await page.click('#ask [value=yes]');
    await page.waitForFunction(() => document.querySelector('#sw-progress progress').value > 0.002, null, { timeout: 90000 }); await bridge.call('hold', { on: true });
    await page.waitForFunction(() => document.querySelector('#notice:not([hidden]) span')?.textContent.includes('original software again') || document.querySelector('#notice.bad:not([hidden])'), null, { timeout: 1500000 }); check((await text('#notice span')).includes('again'), 'original software written back in ' + minutes(t)); await bridge.call('hold', { on: false });
    await page.click('#sw-check'); await page.waitForSelector('#sw-stock:not([hidden])', { timeout: 30000 }); check((await text('#sw-state')).includes('original software'), await text('#sw-state'));
    check(await page.isDisabled('#sw-install'), 'no installation without a copy');
    const other = Buffer.from(original); for (let i = 0x9000; i < 0x49000; i++) if (other.readUInt32BE(i) === 0x90649B5B) other[i + 5] ^= 1;
    await page.setInputFiles('#sw-have', { name: 'other.bin', mimeType: 'application/octet-stream', buffer: other }); await page.waitForFunction(() => document.querySelector('#notice span').textContent.includes('another frame')); check(await page.isDisabled('#sw-install'), 'the copy of another frame is refused');
    t = Date.now(); const dl = page.waitForEvent('download', { timeout: 1500000 }); await page.click('#sw-backup'); const got = readFileSync(await (await dl).path()); check(got.equals(original), 'copy saved in ' + minutes(t) + ', identical to the original backup, byte for byte');
    t = Date.now(); await page.waitForSelector('#sw-install:not([disabled])'); await page.click('#sw-install'); await page.waitForSelector('#ask[open]'); await page.click('#ask [value=yes]');
    await page.waitForFunction(() => /photo/.test(document.querySelector('#status-text').textContent), null, { timeout: 180000 }); check(true, 'installed and running after ' + minutes(t) + ': ' + await text('#status-text'));
  }
  check(requests.every(u => u.startsWith('file://')), 'no network requests'); check(!errors.length, 'no script errors ' + errors.join());
  console.log('PAGE WITH REAL FRAME: PASSED (' + part + ')');
} catch (e) { log('notice:', await text('#notice span').catch(() => '')); if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT }).catch(() => {}); throw e; } finally { await browser.close(); bridge?.stop(); }
