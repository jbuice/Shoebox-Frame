// SPDX-License-Identifier: MIT
// The page connected to a simulated frame, no hardware needed: node test/browser/fake.mjs [folder for screenshots] [photos...]
import { openPage, fixture, check, log, at } from './common.mjs';
import { crc32 } from '../../src/protocol.js';
import { FakeApp, SimFrame, plugIn } from '../helpers/frame.mjs';
const dir = process.argv[2], pics = process.argv.length > 3 ? process.argv.slice(3) : ['face.png', 'plain.png', 'turned.jpg'].map(fixture), txt = s => [...new TextEncoder().encode(s)];
const f = new FakeApp('02:00:00:00:00:01'); let page, ctl;
const o = await openPage(async p => { page = p; ctl = await plugIn(p, [new SimFrame(f.info.mac, null, { app: f })]); });
const shot = async (n, sel) => { if (dir) await (sel ? page.locator(sel) : page).screenshot({ path: `${dir}/${n}.png` }); }, text = s => page.textContent(s);
try {
  await shot('start'); await page.click('#connect'); await shot('connect', '#help'); await page.click('#help-go'); await page.waitForFunction(() => /photo/.test(document.querySelector('#status-text').textContent)); check(true, await text('#status-text'));
  check(!await page.evaluate(() => window.__signals), 'connecting does not touch the reset lines');
  await page.setInputFiles('#files', pics); await page.waitForFunction(n => document.querySelector('#send').textContent.includes(n + ' photo') && !document.querySelector('#send').disabled, pics.length, { timeout: 60000 }); await shot('photos');
  await page.click('#queue .item:nth-child(1) .pic'); await page.waitForTimeout(300); await shot('crop', '#editor'); await page.click('[data-fit="1"]'); await page.waitForTimeout(300); await shot('whole', '#editor'); await page.click('#auto'); await page.click('#done');
  let n = 0; f.lose = (q, when) => ++n % 9 === 0 || (when === 'out' && q.type === 0x12 && f.lost++ < 1e9 && !f[`seen${q.payload.join()}`] && (f[`seen${q.payload.join()}`] = true)); f.lost = 0; await page.click('#send'); await page.waitForFunction(() => /sent and checked/.test(document.querySelector('#notice span').textContent) || document.querySelector('#notice.bad:not([hidden])'), null, { timeout: 60000 }); f.lose = () => false; log('lost requests:', f.lost, '·', await text('#notice span'));
  check(f.lost >= 3 && (await text('#notice span')).includes('sent and checked'), 'sending goes on although requests get lost');
  const card = '#queue .item:has(.state.ok)'; const title = await page.$eval(card + ' .name', e => e.textContent), state = () => page.evaluate(t => [...document.querySelectorAll('#queue .item')].find(i => i.querySelector('.name').textContent === t).querySelector('.state').className, title);
  await page.click(card + ' .pic'); await page.waitForSelector('#editor[open]'); await page.waitForTimeout(200); await page.click('#done'); await page.waitForTimeout(100);
  check((await state()).includes('ok'), 'looking at a sent photo does not mark it as changed');
  await page.click(card + ' .pic'); await page.waitForSelector('#editor[open]'); await page.waitForTimeout(200); await page.evaluate(() => { document.querySelector('#rotate').click(); document.querySelector('#done').click(); }); await page.waitForTimeout(100);
  check(!(await state()).includes('ok'), 'a change made just before Done is kept');
  check(f.photos.length === pics.length && f.photos.every(p => crc32(p.data) === p.crc), `all photos arrived whole and exactly once (${f.photos.length}), although requests and answers got lost, and every first "stored"`);
  await page.click('nav [data-tab=frame]'); await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, f.photos.length); await page.waitForTimeout(700); await shot('frame'); check(await page.locator('#gallery .item').count() === f.photos.length, 'gallery');
  f.photos[0].title = txt('<img src=x onerror=alert(1)>'); f.info.name = '<b>x'; await page.click('nav [data-tab=photos]'); await page.click('nav [data-tab=frame]'); await page.waitForTimeout(400); check(await page.locator('#gallery img').count() === 0, 'text from the frame is never treated as HTML'); f.info.name = 'Grandma'; await page.waitForTimeout(100);
  const before = f.photos.map(p => p.id); await page.dragAndDrop('#gallery .item:nth-child(1)', '#gallery .item:nth-child(3)'); await page.waitForTimeout(400); check(f.photos.map(p => p.id).join() === [before[1], before[2], before[0], ...before.slice(3)].join(), 'drag and drop changes the order');
  f.photos = f.photos.map(p => p.id === before[0] ? { ...p, data: p.data.map((b, i) => i ? b : b ^ 1), crc: p.crc } : p); await page.reload(); await page.waitForSelector('body[data-ready]'); await page.click('#connect'); await page.click('#help-go'); await page.waitForFunction(() => /Grandma/.test(document.querySelector('#status-text').textContent)); await page.click('nav [data-tab=frame]'); await page.waitForTimeout(500); check((await text('#gallery')).includes('This photo is damaged'), 'a damaged photo is recognised');
  await page.click('nav [data-tab=settings]'); await shot('settings'); await page.click('nav [data-tab=software]'); await shot('software'); await page.click('nav [data-tab=photos]');
  await ctl.unplug(0); await page.waitForFunction(() => document.querySelector('#status-text').textContent === 'Not connected'); check((await text('#notice span')).includes('press its button once'), 'pulled cable: ' + await text('#notice span'));
  check(o.requests.every(u => u.startsWith('file://')) && !o.errors.length, 'no network requests, no script errors ' + o.errors.join());
  console.log('PAGE WITH SIMULATED FRAME: PASSED');
} catch (e) { log('notice:', await text('#notice span')); throw e; } finally { await o.browser.close(); }
