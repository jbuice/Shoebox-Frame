// SPDX-License-Identifier: MIT
// The page connected to a simulated frame, no hardware needed: node test/browser/fake.mjs [folder for screenshots] [photos...]
import { openPage, fixture, check, log, at } from './common.mjs';
import { FrameParser, buildFrame, crc32 } from '../../src/protocol.js';
const dir = process.argv[2], pics = process.argv.length > 3 ? process.argv.slice(3) : ['face.png', 'plain.png', 'turned.jpg'].map(fixture);
const le = (v, n) => Array.from({ length: n }, (_, i) => Math.floor(v / 256 ** i) & 255), txt = s => [...new TextEncoder().encode(s)];
const f = { info: { product: 'picpak-family', proto: 1, fw: '1.0.0', build: 'simulated', mac: '00:00:00:00:00:01', battery_mv: 3980, battery_pct: 80, battery_low: false, free: 404, photos: 0, shown: 0, pending: 0, busy: false, name: '', interval: 86400, daily_at: 480, shuffle: 0, battery_mark: 1, next_change_s: 40000, safe_mode: false }, photos: [], id: 0, lossy: 0, cut: false };
const parser = new FrameParser(); let page;
const send = (q, status, ...b) => page.evaluate(d => window.__rx(d), [...buildFrame(q.type | 0x80, q.seq, Uint8Array.from([status, ...b]))]);
async function onWrite(bytes) {
  for (const q of parser.feed(Uint8Array.from(bytes))) {
    const p = q.payload, v = new DataView(p.buffer); if (f.lossy && !(++f.n % f.lossy)) { f.lost = (f.lost || 0) + 1; continue; }
    f.info.photos = f.photos.length; f.info.free = 404 - f.photos.length; const json = () => send(q, 0, ...txt(JSON.stringify(f.info)));
    if (q.type === 1) json();
    else if (q.type === 0x51) send(q, 0, 0, 0, 0, 0);
    else if (q.type === 0x10) { f.up = { data: new Uint8Array(30000), crc: v.getUint32(4, true), taken: v.getUint32(8, true), turns: p[16], title: [...p.subarray(19)] }; send(q, 0); }
    else if (q.type === 0x11) { f.up.data.set(p.subarray(4), v.getUint32(0, true)); send(q, 0, 0, 0, 0, 0); }
    else if (q.type === 0x12) { if (crc32(f.up.data) !== f.up.crc) { send(q, 5, ...txt('damaged')); continue; } f.photos.push({ ...f.up, id: ++f.id }); send(q, 0, ...le(f.id, 4), ...le(f.up.crc, 4)); }
    else if (q.type === 0x20) { const s = v.getUint16(0, true), l = f.photos.slice(s, s + 40); send(q, 0, ...le(f.photos.length, 2), ...le(s, 2), l.length, ...l.flatMap(x => [...le(x.id, 4), ...le(x.crc, 4), ...le(x.taken, 4), 0, 0, 0, 0, x.turns, 0, x.title.length, ...x.title])); }
    else if (q.type === 0x21) { const x = f.photos.find(y => y.id === v.getUint32(0, true)), o = v.getUint32(4, true); x ? send(q, 0, ...x.data.subarray(o, o + v.getUint16(8, true))) : send(q, 3, ...txt('no such photo')); }
    else if (q.type === 0x30) { f.photos = f.photos.filter(x => x.id !== v.getUint32(0, true)); send(q, 0); }
    else if (q.type === 0x31) { f.photos = Array.from({ length: p.length / 4 }, (_, i) => f.photos.find(x => x.id === v.getUint32(4 * i, true))); send(q, 0); }
    else if (q.type === 0x40) { if (p[0] === 0) f.info.shown = v.getUint32(1, true); send(q, 0); }
    else if (q.type === 0x50) { for (const l of new TextDecoder().decode(p).split('\n')) { const [k, w] = l.split('='); f.info[k] = k === 'name' ? w : +w; } json(); }
    else send(q, 2, ...txt('unknown command'));
  }
}
const o = await openPage(async p => { page = p; await p.exposeFunction('__tx', onWrite); await p.addInitScript(() => {
  let c; const port = { readable: null, writable: null, getInfo: () => ({}), async open() { port.readable = new ReadableStream({ start(x) { c = x; } }); port.writable = new WritableStream({ write: b => __tx([...b]) }); }, async close() { port.readable = port.writable = null; }, async setSignals() { window.__signals = true; } };
  window.__rx = d => c.enqueue(Uint8Array.from(d)); window.__pull = () => { const x = c; port.readable = null; x.error(new DOMException('gone', 'NetworkError')); }; let ok = false;
  Object.defineProperty(navigator, 'serial', { value: Object.assign(new EventTarget(), { getPorts: async () => (ok ? [port] : []), requestPort: async () => { ok = true; return port; } }) }); }); });
const shot = async (n, sel) => { if (dir) await (sel ? page.locator(sel) : page).screenshot({ path: `${dir}/${n}.png` }); }, text = s => page.textContent(s);
try {
  await shot('start'); await page.click('#connect'); await shot('connect', '#help'); await page.click('#help-go'); await page.waitForFunction(() => /photo/.test(document.querySelector('#status-text').textContent)); check(true, await text('#status-text'));
  check(!await page.evaluate(() => window.__signals), 'connecting does not touch the reset lines');
  await page.setInputFiles('#files', pics); await page.waitForFunction(n => document.querySelector('#send').textContent.includes(n + ' photo') && !document.querySelector('#send').disabled, pics.length, { timeout: 60000 }); await shot('photos');
  await page.click('#queue .item:nth-child(1) .pic'); await page.waitForTimeout(300); await shot('crop', '#editor'); await page.click('[data-fit="1"]'); await page.waitForTimeout(300); await shot('whole', '#editor'); await page.click('#auto'); await page.click('#done');
  f.lossy = 9; f.n = 0; await page.click('#send'); await page.waitForFunction(() => /sent and checked/.test(document.querySelector('#notice span').textContent) || document.querySelector('#notice.bad:not([hidden])'), null, { timeout: 60000 }); f.lossy = 0; log('lost requests:', f.lost, '·', await text('#notice span'));
  check(f.lost >= 3 && (await text('#notice span')).includes('sent and checked'), 'sending goes on although requests get lost');
  const card = '#queue .item:has(.state.ok)'; const title = await page.$eval(card + ' .name', e => e.textContent), state = () => page.evaluate(t => [...document.querySelectorAll('#queue .item')].find(i => i.querySelector('.name').textContent === t).querySelector('.state').className, title);
  await page.click(card + ' .pic'); await page.waitForSelector('#editor[open]'); await page.waitForTimeout(200); await page.click('#done'); await page.waitForTimeout(100);
  check((await state()).includes('ok'), 'looking at a sent photo does not mark it as changed');
  await page.click(card + ' .pic'); await page.waitForSelector('#editor[open]'); await page.waitForTimeout(200); await page.evaluate(() => { document.querySelector('#rotate').click(); document.querySelector('#done').click(); }); await page.waitForTimeout(100);
  check(!(await state()).includes('ok'), 'a change made just before Done is kept');
  check(f.photos.length >= pics.length && f.photos.every(p => crc32(p.data) === p.crc), 'all photos arrived whole although requests got lost');
  await page.click('nav [data-tab=frame]'); await page.waitForFunction(n => document.querySelectorAll('#gallery .item').length === n, f.photos.length); await page.waitForTimeout(700); await shot('frame'); check(await page.locator('#gallery .item').count() === f.photos.length, 'gallery');
  f.photos[0].title = txt('<img src=x onerror=alert(1)>'); f.info.name = '<b>x'; await page.click('nav [data-tab=photos]'); await page.click('nav [data-tab=frame]'); await page.waitForTimeout(400); check(await page.locator('#gallery img').count() === 0, 'text from the frame is never treated as HTML'); f.info.name = 'Grandma'; await page.waitForTimeout(100);
  const before = f.photos.map(p => p.id); await page.dragAndDrop('#gallery .item:nth-child(1)', '#gallery .item:nth-child(3)'); await page.waitForTimeout(400); check(f.photos.map(p => p.id).join() === [before[1], before[2], before[0], ...before.slice(3)].join(), 'drag and drop changes the order');
  f.photos = f.photos.map(p => p.id === before[0] ? { ...p, data: p.data.map((b, i) => i ? b : b ^ 1), crc: p.crc } : p); await page.reload(); await page.waitForSelector('body[data-ready]'); await page.click('#connect'); await page.click('#help-go'); await page.waitForFunction(() => /Grandma/.test(document.querySelector('#status-text').textContent)); await page.click('nav [data-tab=frame]'); await page.waitForTimeout(500); check((await text('#gallery')).includes('This photo is damaged'), 'a damaged photo is recognised');
  await page.click('nav [data-tab=settings]'); await shot('settings'); await page.click('nav [data-tab=software]'); await shot('software'); await page.click('nav [data-tab=photos]');
  await page.evaluate(() => window.__pull()); await page.waitForFunction(() => document.querySelector('#status-text').textContent === 'Not connected'); check((await text('#notice span')).includes('press its button once'), 'pulled cable: ' + await text('#notice span'));
  check(o.requests.every(u => u.startsWith('file://')) && !o.errors.length, 'no network requests, no script errors ' + o.errors.join());
  console.log('PAGE WITH SIMULATED FRAME: PASSED');
} catch (e) { log('notice:', await text('#notice span')); throw e; } finally { await o.browser.close(); }
