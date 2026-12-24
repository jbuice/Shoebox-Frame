// SPDX-License-Identifier: MIT
// The screens of the photo page that web/test/browser/shots.mjs does not visit, with a simulated frame: [PAGE=other.html] [SCALE=2] [SCHEME=dark] node mockups/shots_more.mjs FOLDER photos...
import { openPage } from '../web/test/browser/common.mjs';
import { SimFrame, ourImage, plugIn } from '../web/test/helpers/frame.mjs';
const [, , dir, ...pics] = process.argv, look = { viewport: { width: 1280, height: 860 } };
const f = new SimFrame('02:00:00:00:00:01', ourImage('02:00:00:00:00:01', { fw: '1.2.0', both: true })), { app } = f; Object.assign(app.info, { name: "Grandma's kitchen", interval: 86400, daily_at: 8 * 60 });
let page; const o = await openPage(async p => { page = p; await plugIn(p, [f]); }, look), shot = async (n, full = true) => { const h = full ? Math.max(860, await page.evaluate(() => document.documentElement.scrollHeight)) : 860; await page.setViewportSize({ width: 1280, height: h }); await page.waitForTimeout(400); await page.screenshot({ path: `${dir}/${n}.png` }); await page.setViewportSize({ width: 1280, height: 860 }); console.log('shot', n); };
try {
  await page.click('#connect'); await page.click('#help-go'); await page.waitForFunction(() => /photo/.test(document.querySelector('#status-text').textContent));
  await page.click('nav [data-tab=software]'); await page.waitForSelector('#sw-ours:not([hidden])'); await shot('10_software');
  await page.click('nav [data-tab=photos]'); await page.setInputFiles('#files', pics); await page.waitForFunction(n => document.querySelector('#send').textContent.includes(n + ' photo') && !document.querySelector('#send').disabled, pics.length, { timeout: 90000 });
  app.slow = () => 60; await page.click('#send'); await page.waitForFunction(() => document.querySelector('#send-progress').value > 0.45, null, { timeout: 60000 }); await page.screenshot({ path: `${dir}/09_sending.png` }); console.log('shot 09_sending'); app.slow = () => 0;
  await page.waitForFunction(() => /sent and checked/.test(document.querySelector('#notice span').textContent), null, { timeout: 60000 }); app.finish?.();
  await page.click('nav [data-tab=frame]'); await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, pics.length); await page.waitForTimeout(900); await page.click('#gallery .item:nth-child(2) .danger'); await page.waitForSelector('#ask[open]'); await shot('12_question', false); await page.click('#ask [value=no]');
  Object.assign(app.info, { settings_ok: false }); await page.click('nav [data-tab=settings]'); await page.waitForSelector('#settings-broken:not([hidden])', { timeout: 15000 }); await shot('13_problem'); Object.assign(app.info, { settings_ok: true });
  await page.click('nav [data-tab=software]'); await page.waitForSelector('#sw-ours:not([hidden])', { timeout: 15000 }); await page.click('#sw-update'); await page.waitForFunction(() => document.querySelector('#sw-progress progress').value > 0.3, null, { timeout: 60000 }); await page.screenshot({ path: `${dir}/11_updating.png` }); console.log('shot 11_updating');
} catch (e) { console.log('ERROR', e.message.slice(0, 400), await page.textContent('#notice span').catch(() => '')); process.exitCode = 1; } finally { await o.browser.close(); }
