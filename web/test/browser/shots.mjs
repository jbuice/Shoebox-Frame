// SPDX-License-Identifier: MIT
// The pictures of the photo page in docs/, with a simulated frame: node test/browser/shots.mjs FOLDER photos...
// FOLDER/screenshots are those of README.md, FOLDER/images those of USER_GUIDE.md. The ones in the project were made with a cat, a rocket and a cup of coffee (THIRD_PARTY.md)
import { mkdirSync } from 'node:fs';
import { openPage } from './common.mjs';
import { FakeApp, SimFrame, plugIn } from '../helpers/frame.mjs';
const dir = process.argv[2], pics = process.argv.slice(3); for (const d of ['screenshots', 'images']) mkdirSync(`${dir}/${d}`, { recursive: true });
const f = new FakeApp('02:00:00:00:00:01'); f.info.name = "Grandma's kitchen"; let page;
const next = new Date(); next.setHours(0, f.info.daily_at, 0, 0); if (next < Date.now()) next.setDate(next.getDate() + 1); f.info.next_change_s = Math.round((next - Date.now()) / 1000);       // what the page says about it has to fit
const o = await openPage(async p => { page = p; await plugIn(p, [new SimFrame(f.info.mac, null, { app: f })]); }, { viewport: { width: 1280, height: 860 } });
/** The whole page, however long, for the README; for the guide only what is seen at first, or only this window. Two bars stay where they are in the window, so the window gets as high as the page. */
const shot = async (n, guide, part) => {
  const height = part ? 860 : Math.max(860, await page.evaluate(() => document.documentElement.scrollHeight));
  if (guide) { await page.waitForTimeout(400); await (part ? page.locator(part) : page).screenshot({ path: `${dir}/images/${guide}.png` }); }
  await page.setViewportSize({ width: 1280, height }); await page.waitForTimeout(400); await page.screenshot({ path: `${dir}/screenshots/${n}.png` }); await page.setViewportSize({ width: 1280, height: 860 }); console.log('shot', n, guide || '');
};
try {
  await shot('01_start');
  await page.click('#connect'); await shot('02_connect', 'connect', '#help');
  await page.click('#help-go'); await page.waitForFunction(() => /photo/.test(document.querySelector('#status-text').textContent));
  await page.setInputFiles('#files', pics);
  await page.waitForFunction(n => document.querySelector('#send').textContent.includes(n + ' photo') && !document.querySelector('#send').disabled, pics.length, { timeout: 90000 });
  await shot('03_add_photos', 'photos');
  await page.click('#queue .item:nth-child(1) .pic'); await page.waitForSelector('#editor[open]'); await shot('04_editor_fill', 'crop', '#editor');
  await page.click('[data-fit="1"]'); await shot('05_editor_whole_photo', '', '#editor');
  await page.click('[data-fit="0"]').catch(() => {}); await page.click('#done');
  await page.click('#send');
  await page.waitForFunction(() => /sent and checked/.test(document.querySelector('#notice span').textContent) || document.querySelector('#notice.bad:not([hidden])'), null, { timeout: 120000 });
  await page.click('nav [data-tab=frame]'); await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, pics.length, { timeout: 60000 }); await page.waitForTimeout(800);
  await shot('07_on_the_frame', 'frame');
  await page.click('nav [data-tab=settings]'); await shot('08_settings', 'settings');
} catch (e) { console.log('ERROR', e.message, await page.textContent('#notice span').catch(() => '')); process.exitCode = 1; } finally { await o.browser.close(); }
