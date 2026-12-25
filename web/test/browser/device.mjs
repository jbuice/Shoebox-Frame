// SPDX-License-Identifier: MIT
const HELP = `The photo page in a real browser, connected to the real test unit (tools/bridge.py opens no other one):
  device.mjs photos       sends three photos, reads them back, changes settings; puts everything back
  device.mjs update       writes the program contained in the page. The frame has to have another one, or an older version
What the installer page does with the real frame: install_device.mjs
Without a frame:
  PY=tests/simulated_bridge.py device.mjs photos       against the whole firmware on the simulated board
  device.mjs rehearsal    update, against a simulated chip with its loader that has version 1.3.0`;
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import os from 'node:os';
import { fileURLToPath } from 'node:url';
import { openPage, realSerial, photosOnTheWire, fixture, at, check, log } from './common.mjs';
const part = process.argv[2]; let bridge;
if (part === 'rehearsal') await rehearsal();
if (!['photos', 'update'].includes(part)) { console.log(HELP); process.exit(2); }
process.umask(0o077);                                    // copies and pictures of the page show what is on the frame: only this user may read them
const SIMULATED = !!process.env.PY?.includes('simulated'); if (SIMULATED) log('SIMULATED FRAME, no hardware');
log('page SHA-256', createHash('sha256').update(readFileSync(process.env.PAGE || at('../../picpak.html'))).digest('hex'), new Date().toISOString());
const { browser, page, requests, errors } = await openPage(async p => { bridge = await realSerial(p); }); await bridge.call('present');      // the simulated frame is compiled first, and that can take longer than a person would wait for the page
const text = s => page.textContent(s), idle = () => page.waitForFunction(() => !document.querySelector('#gallery').textContent.includes('Being drawn'), null, { timeout: 60000 });
const connect = async () => { await page.click('#connect'); await page.waitForSelector('#help[open]'); await page.click('#help-go'); await page.waitForFunction(() => /photo/.test(document.querySelector('#status-text').textContent), null, { timeout: 20000 }); log('status:', await text('#status-text')); };
try {
  if (part === 'photos') {
    await connect();
    await page.click('nav [data-tab=frame]'); await page.waitForTimeout(500); const before = await page.locator('#gallery .item').count();
    await page.click('nav [data-tab=photos]'); await page.setInputFiles('#files', ['face.png', 'plain.heic', 'turned.jpg'].map(fixture)); await page.waitForFunction(() => document.querySelector('#send').textContent.includes('3 photos') && !document.querySelector('#send').disabled);
    const pic = sel => page.$eval(sel, c => { const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; let t = c.width + 'x' + c.height + ':'; for (let i = 0; i < d.length; i += 4) t += String.fromCharCode(d[i] + 256 * (d[i + 1] >> 4) + 4096 * (d[i + 2] >> 4)); return t; });
    const preview = []; for (let i = 1; i <= 3; i++) preview.push(await pic(`#queue .item:nth-child(${i}) canvas`));
    await page.evaluate(() => { document.querySelector('#send').click(); });
    // One of the three is an upright one. If the owner has such photos for both sides of the frame, the page asks which side is up: here the first answer does, and only this browser remembers it
    await page.waitForFunction(() => document.querySelector('#ask[open]') || document.querySelectorAll('#queue .state.ok').length === 3, null, { timeout: 20000 });
    if (await page.isVisible('#ask[open]')) { const q = await text('#ask h2'); check(q === 'Which side of the frame is up?', 'the page asks: ' + q); await page.click('#ask [value=yes]'); }
    await page.waitForFunction(() => document.querySelectorAll('#queue .state.ok').length === 3, null, { timeout: 20000 }); check(true, 'three photos sent: ' + await text('#notice span'));
    // a second page start has nothing in memory, so its thumbnails come from the frame's flash
    await page.evaluate(() => { window.__again = true; }); await page.reload(); await page.waitForSelector('body[data-ready]'); await connect(); await page.click('nav [data-tab=frame]');
    await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, before + 3);
    const item = k => `#gallery .item:nth-child(${before + k})`;
    // the page reads one picture after the other, first those that were there before: with some on the frame that takes a few seconds
    for (let k = 1; k <= 3; k++) { let p, end = Date.now() + 30000; do { await page.waitForTimeout(250); p = await pic(item(k) + ' canvas'); } while (p !== preview[k - 1] && Date.now() < end); check(p === preview[k - 1], `photo ${k} read back from the frame is the preview, all ${p.length - 8} pixels`); }
    { const { sent, read } = photosOnTheWire(bridge.traffic), back = [...read.values()]; check(sent.size === 3 && [...sent.values()].every(b => back.some(r => r.equals(b))), 'the 3 × 30,000 packed bytes read from the flash are the bytes that were sent'); }
    check((await text(item(1) + ' .state')).match(/drawn|screen|next/), 'the first new photo is on its way to the screen');
    await page.click(item(3) + ' [title=Earlier]'); await page.waitForFunction(s => document.querySelector(s)?.textContent === 'turned', item(2) + ' .name', { timeout: 15000 }); check(true, 'order changed');
    await idle(); await page.waitForTimeout(6000); await page.waitForSelector('#gallery .item.showing', { timeout: 30000 });
    if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT });
    const saved = async () => { await page.evaluate(() => { document.querySelector('#notice span').textContent = ''; }); await page.click('#settings [type=submit]'); await page.waitForFunction(() => document.querySelector('#notice span').textContent === 'Saved on the frame.', null, { timeout: 15000 }); };
    await page.click('nav [data-tab=settings]'); await page.waitForSelector('[name=name]:not([disabled])'); const old = await page.evaluate(() => { const f = document.querySelector('#settings').elements; return [f.name.value, f.interval.value, f.daily_at.value]; });
    await page.fill('[name=name]', 'Test <b>frame'); await page.check('[name=interval][value="7200"]'); await saved(); check((await text('#status-text')).startsWith('Test <b>frame'), 'settings saved: ' + await text('#next-change'));
    await page.fill('[name=name]', old[0]); await page.fill('[name=daily_at]', '18:30'); await page.check('[name=interval][value="86400"]'); await saved(); check(/(18|6):30/.test(await text('#next-change')), 'daily at 18:30 by the clock of this computer: ' + await text('#next-change'));
    await page.fill('[name=daily_at]', old[2]); await page.check(`[name=interval][value="${old[1]}"]`); await saved();
    await page.click('nav [data-tab=frame]'); await page.waitForTimeout(500);
    for (let k = 3; k >= 1; k--) { await page.click(item(k) + ' .danger'); await page.waitForSelector('#ask[open]'); await page.click('#ask [value=yes]'); await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, before + k - 1); } check(true, 'deleted again');
  }
  if (part === 'update') {
    await connect(); const had = /(\d+ photos?)/.exec(await text('#status-text'))[1], state = () => text('#sw-state');
    await page.click('nav [data-tab=software]'); log(await state()); check(await page.isEnabled('#sw-update') && await page.isVisible('#sw-ours'), 'the page offers its version');
    const t = Date.now(); await page.click('#sw-update'); await page.waitForSelector('#sw-progress:not([hidden])');
    await page.waitForFunction(() => document.querySelector('#sw-progress').hidden && document.querySelector('#notice:not([hidden]) span')?.textContent && !/starting again/.test(document.querySelector('#sw-state').textContent), null, { timeout: 150000 });
    const n = await text('#notice span'); check(n === `Updated. The frame lists ${had}, as before.`, `${n} (${((Date.now() - t) / 1000).toFixed(0)} s)`); check(/the same version as this page/.test(await state()) && !await page.isVisible('#sw-ours'), await state());
  }
  check(requests.every(u => u.startsWith('file://')), 'no network requests'); check(!errors.length, 'no script errors ' + errors.join());
  console.log(`PAGE WITH ${SIMULATED ? 'A SIMULATED FRAME, no hardware' : 'REAL FRAME'}: PASSED (${part})`);
} catch (e) { log('notice:', await text('#notice span').catch(() => '')); if (process.env.SHOT) await page.screenshot({ path: process.env.SHOT }).catch(() => {}); throw e; } finally { await browser.close(); bridge?.stop(); }

/** The page as it is built, with the program that it really brings, and the frame of the installer's rehearsal. Afterwards the simulation says what would start */
async function rehearsal() {
  const { A, outcomeOf, stockImage, withShoebox } = await import('./install/world.mjs'), dir = mkdtempSync(os.tmpdir() + '/picpak-rehearsal-'), flash = dir + '/flash'; process.on('exit', () => rmSync(dir, { recursive: true, force: true }));
  writeFileSync(flash, withShoebox(stockImage({ mac: A }), { fw: '1.3.0', both: true }).flash.b); const { version } = JSON.parse(readFileSync(process.env.PAGE || at('../../picpak.html'), 'utf8').match(/id="fw-manifest">([^<]*)/)[1]);
  const { status } = spawnSync(process.execPath, [fileURLToPath(import.meta.url), 'update'], { env: { ...process.env, PY: at('install/simulated_bridge.mjs'), SIM_FLASH: flash, SIM_PHOTOS: '3' }, stdio: 'inherit' }), runs = outcomeOf(readFileSync(flash));
  check(status === 0 && runs === 'shoebox ' + version, `the simulated frame starts ${runs}, the page brings ${version}`); console.log('REHEARSAL PASSED, no hardware'); process.exit(0);
}
