// Screenshots of every screen of the page, against a simulated frame (no hardware): node test/browser/shots.mjs OUTDIR photos...
import { openPage } from './common.mjs';
import { FakeApp, SimFrame, plugIn } from '../helpers/frame.mjs';
const dir = process.argv[2], pics = process.argv.slice(3);
const f = new FakeApp('02:00:00:00:00:01'); f.info.name = "Grandma's kitchen"; let page;
const o = await openPage(async p => { page = p; await plugIn(p, [new SimFrame(f.info.mac, null, { app: f })]); }, { viewport: { width: 1280, height: 860 } });
const shot = async (n, full = true) => { await page.waitForTimeout(400); await page.screenshot({ path: `${dir}/${n}.png`, fullPage: full }); console.log('shot', n); };
try {
  await shot('01_start');
  await page.click('#connect'); await shot('02_connect', false);
  await page.click('#help-go'); await page.waitForFunction(() => /photo/.test(document.querySelector('#status-text').textContent));
  await page.setInputFiles('#files', pics);
  await page.waitForFunction(n => document.querySelector('#send').textContent.includes(n + ' photo') && !document.querySelector('#send').disabled, pics.length, { timeout: 90000 });
  await shot('03_add_photos');
  await page.click('#queue .item:nth-child(1) .pic'); await page.waitForSelector('#editor[open]'); await shot('04_editor_fill', false);
  await page.click('[data-fit="1"]'); await shot('05_editor_whole_photo', false);
  await page.click('[data-fit="0"]').catch(() => {}); await page.click('#done');
  await page.click('#send');
  await page.waitForFunction(() => /sent and checked/.test(document.querySelector('#notice span').textContent) || document.querySelector('#notice.bad:not([hidden])'), null, { timeout: 120000 });
  await shot('06_sent');
  await page.click('nav [data-tab=frame]'); await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, pics.length, { timeout: 60000 }); await page.waitForTimeout(800);
  await shot('07_on_the_frame');
  await page.click('nav [data-tab=settings]'); await shot('08_settings');
  await page.click('nav [data-tab=software]');
  await page.evaluate(() => document.querySelectorAll('#tab-software details').forEach(d => d.open = true));
  await shot('09_software');
  await page.click('#sw-check').catch(() => {}); await page.waitForTimeout(1500); await shot('10_software_checked');
} catch (e) { console.log('ERROR', e.message, await page.textContent('#notice span').catch(() => '')); process.exitCode = 1; } finally { await o.browser.close(); }
