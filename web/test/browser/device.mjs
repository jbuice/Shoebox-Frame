// SPDX-License-Identifier: MIT
const HELP = `The page in a real browser, connected to the real test unit (tools/bridge.py opens no other one):
  device.mjs photos       sends three photos, reads them back, changes settings; puts everything back
  device.mjs read         "Check the frame", nothing is written
  device.mjs update       installs the program contained in the page
  device.mjs cycle BACKUP.bin --erase-everything-on-the-frame
      original software back, copy of it, installation, all through the page. Only on a frame without photos: they would be lost.
      The bridge ignores the page's restart signal after the restoration, because the original software would switch USB off after a few
      seconds and only its button brings it back. That it really starts is shown elsewhere (tools/ppflash.mjs bootlog).
Without a frame: PY=tests/simulated_bridge.py device.mjs photos       against the whole firmware on the simulated board
                 tests/simulated_cycle.sh                             read, update and cycle against a simulated chip with its loader`;
import { readFileSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { openPage, realSerial, photosOnTheWire, fixture, at, check, log } from './common.mjs';
const [part, file, ok] = process.argv.slice(2); let bridge;
if (!['photos', 'read', 'update', 'cycle'].includes(part) || (part === 'cycle' && ok !== '--erase-everything-on-the-frame')) { console.log(HELP); process.exit(2); }
process.umask(0o077);                                    // copies and pictures of the page show what is on the frame: only this user may read them
const SIMULATED = !!process.env.PY?.includes('simulated'); if (SIMULATED) log('SIMULATED FRAME, no hardware');
log('page SHA-256', createHash('sha256').update(readFileSync(process.env.PAGE || at('../../picpak.html'))).digest('hex'), new Date().toISOString());
const { browser, page, requests, errors } = await openPage(async p => { bridge = await realSerial(p); });
const text = s => page.textContent(s), idle = () => page.waitForFunction(() => !document.querySelector('#gallery').textContent.includes('Being drawn'), null, { timeout: 60000 });
/** An installation has ended, well or badly: while it runs there is no message at all. -> what the page says then */
const ended = async timeout => { await page.waitForFunction(() => document.querySelector('#notice:not([hidden]) span')?.textContent && !/starting again/.test(document.querySelector('#sw-state').textContent), null, { timeout }); return text('#notice span'); };
const connect = async () => { await page.click('#connect'); await page.waitForSelector('#help[open]'); await page.click('#help-go'); await page.waitForFunction(() => /photo/.test(document.querySelector('#status-text').textContent), null, { timeout: 20000 }); log('status:', await text('#status-text')); };
try {
  if (part === 'photos') {
    await connect();
    await page.click('nav [data-tab=frame]'); await page.waitForTimeout(500); const before = await page.locator('#gallery .item').count();
    await page.click('nav [data-tab=photos]'); await page.setInputFiles('#files', ['face.png', 'plain.heic', 'turned.jpg'].map(fixture)); await page.waitForFunction(() => document.querySelector('#send').textContent.includes('3 photos') && !document.querySelector('#send').disabled);
    const pic = sel => page.$eval(sel, c => { const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; let t = c.width + 'x' + c.height + ':'; for (let i = 0; i < d.length; i += 4) t += String.fromCharCode(d[i] + 256 * (d[i + 1] >> 4) + 4096 * (d[i + 2] >> 4)); return t; });
    const preview = []; for (let i = 1; i <= 3; i++) preview.push(await pic(`#queue .item:nth-child(${i}) canvas`));
    await page.evaluate(() => { document.querySelector('#send').click(); }); await page.waitForFunction(() => document.querySelectorAll('.state.ok').length === 3, null, { timeout: 20000 }); check(true, 'three photos sent: ' + await text('#notice span'));
    // a second page start has nothing in memory, so its thumbnails come from the frame's flash
    await page.evaluate(() => { window.__again = true; }); await page.reload(); await page.waitForSelector('body[data-ready]'); await connect(); await page.click('nav [data-tab=frame]');
    await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, before + 3); await page.waitForTimeout(1500);
    const item = k => `#gallery .item:nth-child(${before + k})`; for (let k = 1; k <= 3; k++) check(await pic(item(k) + ' canvas') === preview[k - 1], `photo ${k} read back from the frame is the preview, all ${(await pic(item(k) + ' canvas')).length - 8} pixels`);
    { const { sent, read } = photosOnTheWire(bridge.traffic), back = [...read.values()]; check(sent.size === 3 && [...sent.values()].every(b => back.some(r => r.equals(b))), 'the 3 × 30,000 packed bytes read from the flash are the bytes that were sent'); }
    check((await text(item(1) + ' .state')).match(/drawn|screen/), 'the first new photo is on its way to the screen');
    await page.click(item(3) + ' [title=Earlier]'); await page.waitForFunction(s => document.querySelector(s)?.textContent === 'turned', item(2) + ' .name', { timeout: 15000 }); check(true, 'order changed');
    await idle(); await page.waitForTimeout(6000); await page.waitForSelector('#gallery .item.showing', { timeout: 30000 });
    if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT });
    const saved = async () => { await page.evaluate(() => { document.querySelector('#notice span').textContent = ''; }); await page.click('#settings [type=submit]'); await page.waitForFunction(() => document.querySelector('#notice span').textContent === 'Saved on the frame.', null, { timeout: 15000 }); };
    await page.click('nav [data-tab=settings]'); const old = await page.evaluate(() => { const f = document.querySelector('#settings').elements; return [f.name.value, f.interval.value, f.daily_at.value]; });
    await page.fill('[name=name]', 'Test <b>frame'); await page.check('[name=interval][value="7200"]'); await saved(); check((await text('#status-text')).startsWith('Test <b>frame'), 'settings saved: ' + await text('#next-change'));
    await page.fill('[name=name]', old[0]); await page.fill('[name=daily_at]', '18:30'); await page.check('[name=interval][value="86400"]'); await saved(); check(/(18|6):30/.test(await text('#next-change')), 'daily at 18:30 by the clock of this computer: ' + await text('#next-change'));
    await page.fill('[name=daily_at]', old[2]); await page.check(`[name=interval][value="${old[1]}"]`); await saved();
    await page.click('nav [data-tab=frame]'); await page.waitForTimeout(500);
    for (let k = 3; k >= 1; k--) { await page.click(item(k) + ' .danger'); await page.waitForSelector('#ask[open]'); await page.click('#ask [value=yes]'); await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, before + k - 1); } check(true, 'deleted again');
  }
  if (part === 'update' || part === 'read') {
    await connect(); const had = (await text('#status-text')).match(/(\d+) photo/)[1];
    await page.click('nav [data-tab=software]'); log(await text('#sw-state')); await page.click('#sw-check'); await page.waitForSelector('#sw-ours:not([hidden])', { timeout: 30000 }); check(true, await text('#sw-state'));
    if (part === 'update') {
      const t = Date.now(); await page.click('#sw-update'); const n = await ended(100000); check(n.startsWith('Updated.'), `${n} (${((Date.now() - t) / 1000).toFixed(0)} s)`);
      check((await text('#status-text')).includes(had + ' photo'), 'still ' + had + ' photos'); log(await text('#sw-state'));
    }
  }
  if (part === 'cycle') {
    const original = readFileSync(file), minutes = t => ((Date.now() - t) / 60000).toFixed(1) + ' min', bin = buffer => ({ name: 'x.bin', mimeType: 'application/octet-stream', buffer }), notice = () => text('#notice span');
    const says = (re, timeout = 60000) => page.waitForFunction(s => new RegExp(s).test(document.querySelector('#notice:not([hidden]) span')?.textContent ?? ''), re, { timeout }), quiet = () => page.evaluate(() => { document.querySelector('#notice span').textContent = ''; });
    await page.evaluate(() => { window.showSaveFilePicker = undefined; });               // the way without a "save as" dialog: download, then choose the file again
    await connect(); check(/\b0 photos|no photos/i.test(await text('#status-text')), 'no photos on the frame that could be lost: ' + await text('#status-text'));
    await page.click('nav [data-tab=software]'); await page.evaluate(() => { document.querySelectorAll('details').forEach(d => { d.open = true; }); });
    await page.setInputFiles('#sw-restore', bin(original.subarray(0, 1 << 20))); await says('not a complete'); check(true, 'the first 1 MiB of a copy is refused: ' + await notice()); await quiet();
    const broken = Buffer.from(original); broken[0x60000] ^= 1; await page.setInputFiles('#sw-restore', bin(broken)); await says('the original program is missing or damaged'); check(!await page.isVisible('#ask'), 'a copy with one changed bit in the program is refused: ' + await notice()); await quiet();
    const photo = Buffer.from(original); photo[0x500000] ^= 1; await page.setInputFiles('#sw-restore', bin(photo)); await page.waitForSelector('#ask[open]', { timeout: 60000 }); await page.click('#ask [value=yes]'); await says('not the copy that was saved', 90000); check(true, 'a copy with one changed bit in the photo area is refused by the receipt: ' + await notice()); await quiet();
    await page.waitForFunction(() => document.querySelector('#sw-progress').hidden); await page.waitForTimeout(3000);
    // our software runs again; one click connects it, without the help because the browser knows this frame
    check(await text('#status-text') === 'Not connected', 'afterwards the page says: Not connected'); await page.click('#connect'); await page.waitForFunction(() => /\d+ photos/.test(document.querySelector('#status-text').textContent), null, { timeout: 20000 }); check(!await page.isVisible('#help'), 'one click on "Connect frame" is enough: ' + await text('#status-text')); await page.click('nav [data-tab=software]');
    let t = Date.now(); await page.setInputFiles('#sw-restore', file); await page.waitForSelector('#ask[open]', { timeout: 60000 }); log('question:', await text('#ask p')); await page.click('#ask [value=yes]');
    await page.waitForFunction(() => document.querySelector('#sw-progress progress').value > 0.002, null, { timeout: 90000 }); await bridge.call('hold', { on: true });
    await says('byte for byte|.*(failed|stopped|lost|not )', 1500000); check((await notice()).includes('byte for byte'), `original software written back in ${minutes(t)} (restart suppressed by the test): ` + await notice()); await quiet();
    await page.click('#sw-check'); await page.waitForSelector('#help[open]', { timeout: 3000 }).then(() => page.click('#help-go')).catch(() => {}); await page.waitForSelector('#sw-stock:not([hidden])', { timeout: 60000 }); await bridge.call('hold', { on: false }); log(await text('#sw-state'));
    check(await page.isDisabled('#sw-install'), 'no installation without a copy');
    const other = Buffer.from(original); for (let i = 0x9000; i < 0x49000; i++) if (other.readUInt32BE(i) === 0x90649B5B) other[i + 5] ^= 1;
    await page.setInputFiles('#sw-have', bin(other)); await says('does not say which frame it is from'); check(true, 'a copy with another address (made from this one) is refused: ' + await notice()); await quiet();
    t = Date.now(); const dl = page.waitForEvent('download', { timeout: 1500000 }); await page.click('#sw-backup'); const d = await dl, saved = await d.path(), got = readFileSync(saved); check(got.equals(original), `copy ${d.suggestedFilename()} saved in ${minutes(t)}, identical to the original backup, byte for byte`);
    await says('should now be in your downloads'); check(await page.isDisabled('#sw-install'), 'a download alone does not count'); await quiet();
    await page.setInputFiles('#sw-have', saved); await page.waitForSelector('#sw-two:not([disabled])', { timeout: 200000 }); check(await page.isDisabled('#sw-install'), 'the downloaded file, chosen again: ' + await notice()); await page.check('#sw-two'); check(await page.isEnabled('#sw-install'), 'installation only after the tick for the second copy'); await quiet();
    t = Date.now(); await page.click('#sw-install'); await page.waitForSelector('#ask[open]'); log('question:', await text('#ask p')); await page.click('#ask [value=yes]');
    const n = await ended(300000); check(n.startsWith('Installed.'), 'installed, running and confirmed after ' + minutes(t) + ': ' + n + ' ' + await text('#status-text'));
  }
  check(requests.every(u => u.startsWith('file://')), 'no network requests'); check(!errors.length, 'no script errors ' + errors.join());
  console.log(`PAGE WITH ${SIMULATED ? 'A SIMULATED FRAME, no hardware' : 'REAL FRAME'}: PASSED (${part})`);
} catch (e) { log('notice:', await text('#notice span').catch(() => '')); if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT }).catch(() => {}); throw e; } finally { await browser.close(); bridge?.stop(); }
