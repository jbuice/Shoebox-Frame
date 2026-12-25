// SPDX-License-Identifier: MIT
// The owner clicks something at a moment that nobody has thought of, or has another frame in hand than the page: clicks.mjs [name...]
import { readFileSync } from 'node:fs';
import { check } from './common.mjs';
import { A, B, frameOf, run } from './frames.mjs';
import { SimFrame, ourImage } from '../helpers/frame.mjs';
const INFO = 1, BEGIN = 0x10, END = 0x12, LIST = 0x20, READ = 0x21, TIME = 0x51, count = (f, type) => f.app.log.filter(x => x === type).length;
const question = t => t.page.evaluate(() => { const d = document.querySelector('#ask'); return d.open ? d.querySelector('h2').textContent : ''; }), open = (t, id) => t.page.evaluate(id => document.querySelector(id).open, id);
const titles = f => f.app.photos.map(p => new TextDecoder().decode(Uint8Array.from(p.title)).slice(6)).join('');
const until = async (f, ms = 8000) => { for (const end = Date.now() + ms; !await f() && Date.now() < end;) await new Promise(r => setTimeout(r, 30)); return f(); };

const TESTS = {
  async 'a question does not become another one while somebody reads it'(on) {
    const f = frameOf(A, {}, 6), t = await on([f]), { page } = t; await t.connect(); await t.tab('frame'); await page.waitForSelector('#gallery .item:nth-child(6)'); await t.quiet();
    let lost = 1; f.app.lose = (r, way) => r.type === INFO && way === 'out' && lost-- > 0;            // one answer gets lost, so "Delete all" has to ask the frame again before it can ask its question
    await page.click('#clear'); await page.waitForTimeout(400); await page.click('#gallery .item:nth-child(2) .danger'); await page.waitForSelector('#ask[open]'); const was = await question(t); check(was === 'Delete this photo?', 'the first question: ' + was);
    for (let i = 0; i < 60; i++) { const now = await question(t); if (now !== was) check(false, 'it has become: ' + now); await page.waitForTimeout(100); }
    await t.yes(); await t.quiet(); check(f.app.photos.length === 5, 'after "yes" one photo is gone, not all of them'); await page.click('#gallery .item:nth-child(1) .danger'); await page.waitForSelector('#ask[open]'); await page.click('#ask [value=no]'); await t.quiet(); check(f.app.photos.length === 5, 'and the buttons still work');
  },
  async 'a double click on "Delete all" does not answer the question that it brings'(on) {
    const f = frameOf(A, {}, 3), t = await on([f]), { page } = t; await t.connect(); await t.tab('frame'); await page.waitForSelector('#gallery .item:nth-child(3)'); await t.quiet(); await page.click('#clear'); await page.waitForSelector('#ask[open]');
    const b = await page.locator('#ask [value=yes]').boundingBox(); await page.mouse.move(b.x + b.width / 2, b.y + b.height / 2); await page.mouse.down({ clickCount: 2 }); await page.mouse.up({ clickCount: 2 }); await page.waitForTimeout(500);
    check(await open(t, '#ask') && f.app.photos.length === 3, 'the question is still there, and so are the photos'); await t.yes(); check(await until(() => !f.app.photos.length), 'a click of its own is an answer');
  },
  async 'the Tab key only passes the time'(on) {
    const f = frameOf(A, { interval: 3600 }, 2), t = await on([f]), { page } = t; await t.connect(); await t.tab('settings'); const chosen = () => page.$eval('#settings', x => x.elements.interval.value); await page.focus('#settings [name=interval]:checked');
    for (let i = 0; i < 8 && !await page.evaluate(() => document.activeElement?.name === 'daily_at'); i++) await page.keyboard.press('Tab'); check(await page.evaluate(() => document.activeElement?.name === 'daily_at') && await chosen() === '3600', 'every hour is still chosen');
    await page.keyboard.press('ArrowUp'); check(await chosen() === '86400', 'who changes the time wants "Daily"'); await page.check('#settings [name=interval][value="0"]'); await page.click('#settings [name=daily_at]'); check(await chosen() === '86400', 'and so does who clicks on it');
  },
  async 'the time counts only for "Daily": an empty one does not keep anybody from choosing something else, and is never saved'(on) {
    const f = frameOf(A, { interval: 3600, daily_at: 555 }, 2), t = await on([f]), { page } = t; await t.connect(); await t.tab('settings'); await t.quiet(); const pick = v => page.check(`#settings [name=interval][value="${v}"]`), save = async () => { await page.click('#settings [type=submit]'); await t.quiet(); return [f.app.info.interval, f.app.info.daily_at].join(); };
    await page.fill('#settings [name=daily_at]', ''); await pick(0); check(await save() === '0,555', 'Off is saved, and the time from before stays: ' + await save()); await page.fill('#settings [name=daily_at]', ''); await pick(7200); check(await save() === '7200,555', 'every two hours, too');
    await page.fill('#settings [name=daily_at]', ''); await pick(86400); check(await save() === '7200,555' && await page.$eval('#settings [name=daily_at]', x => x.validity.valueMissing), 'Daily without a time is not saved'); await page.fill('#settings [name=daily_at]', '08:00'); check(await save() === '86400,480', 'and with one it is');
  },
  async 'two quick clicks move the same photo twice'(on) {
    const f = frameOf(A, {}, 5), t = await on([f]), { page } = t; await t.connect(); await t.tab('frame'); await page.waitForSelector('#gallery .item:nth-child(5)'); await t.quiet(); f.app.slow = q => (q.type === LIST ? 500 : 0);
    await page.click('#gallery .item:nth-child(1) [title=Later]'); await page.waitForTimeout(250); await page.click('#gallery .item:nth-child(1) [title=Later]').catch(() => {}); await t.quiet(1200); check(titles(f) === '23145', 'the first photo is the third one now: ' + titles(f));
  },
  async 'a quick second click does not reach another frame'(on) {
    const a = frameOf(A, {}, 4), b = frameOf(B, {}, 4), t = await on([a, b], { granted: [0, 1], present: [0] }); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), [A, B].join()); await t.page.click('#connect'); await t.connected(); await t.tab('frame'); await t.page.waitForSelector('#gallery .item:nth-child(4)'); await t.quiet(); a.app.slow = q => (q.type === 0x31 ? 1500 : 0);
    await t.page.evaluate(() => { const b = document.querySelector('#gallery .item:nth-child(1) [title=Later]'); b.click(); b.click(); }); await t.page.waitForTimeout(300); await t.ctl.unplug(0); await t.ctl.plug(1); await t.wait(m => document.querySelector('#frame-id').textContent.includes(m), B); await t.quiet(1500); check(titles(b) === '1234' && !b.app.log.includes(0x31), 'the frames were changed between two clicks: the photos of the other one stay in their order: ' + titles(b));
  },
  async '"Connect frame" is clicked again and again'(on) {
    const f = frameOf(A, {}, 2), t = await on([f]), { page } = t; f.app.slow = q => (q.type === INFO ? 300 : 0); await page.evaluate(() => { const b = document.querySelector('#connect'); b.click(); b.click(); }); await page.waitForSelector('#help[open]'); await page.click('#help-cancel'); await page.waitForTimeout(300); check(!await open(t, '#help'), 'cancelled, and there is no second list behind it'); check(!await t.notice(), 'without a complaint');
    await page.click('#connect'); await t.choose(); await page.evaluate(() => { for (let k = 0; k < 5; k++) document.querySelector('#connect').click(); }); await t.connected(); await page.waitForTimeout(500); check(!await open(t, '#help') && !await t.notice(), 'connected, no list stays open, and nothing is complained about ' + await t.notice());
  },
  async 'photos and updates wait for each other'(on) {
    const f = new SimFrame(A, ourImage(A, { both: true })), t = await on([f], { brings: '1.5.1' }), { page } = t; await t.connect(); await t.add('one', 'two'); f.app.slow = q => (q.type === 0x11 ? 60 : 0); await page.click('#send'); await t.tab('software'); let on1 = 0, looks = 0;
    for (; !f.app.photos[1]; looks++) { on1 += await page.isEnabled('#sw-update'); await page.waitForTimeout(20); } check(looks > 5 && !on1, `while photos are sent, "Update now" is off (looked ${looks} times)`); await t.message(/2 photos sent/); await t.quiet(300); await t.tab('photos'); await t.add('three'); await t.tab('software');
    f.app.holds = true; f.app.draw(1); await page.click('#sw-update'); await t.wait(() => /still drawing/.test(document.querySelector('#sw-step').textContent)); const n = count(f, BEGIN); await page.evaluate(() => { for (const s of ['#sw-update', '#send', '#clear', '#show-next', '#connect', '#settings [type=submit]']) document.querySelector(s).click(); }); await page.waitForTimeout(500);
    check(await page.isDisabled('#sw-update') && await page.isDisabled('#send') && count(f, BEGIN) === n && !f.loader, 'while an update waits, no photo is sent, and it is not begun twice'); await page.click('#ask [value=no]').catch(() => {}); f.app.finish(); const m = await t.message(/Updated|Nothing was changed/, 30000); check(/^Updated\./.test(m), m); await t.tab('photos'); await t.close(); await page.click('#send'); check(await until(() => f.app.photos.length === 3), 'and then the photo is sent: ' + await t.message(/sent/));
  },
  async 'the cable comes out while a question is open'(on) {
    const f = frameOf(A, {}, 3), t = await on([f]), { page } = t; await t.connect(); await t.tab('frame'); await page.waitForSelector('#gallery .item:nth-child(3)'); await t.quiet(300); for (const s of ['#clear', '#gallery .item:nth-child(2) .danger']) {
      await page.click(s); await page.waitForSelector('#ask[open]'); await t.ctl.unplug(0); await t.wait(() => !document.querySelector('#ask').open); check(true, 'the question goes away'); await t.ctl.plug(0); await t.connected(); await page.waitForSelector('#gallery .item:nth-child(3)'); await t.quiet(300); check(f.app.photos.length === 3, 'and nothing is deleted'); }
  },
  async 'B2 delete all, while the frames change places'(on) {
    const a = frameOf(A, { name: 'Anna' }, 3), b = frameOf(B, { name: 'Ben' }, 3), t = await on([a, b]); await t.connect(1); await t.ctl.unplug(1); await t.page.waitForTimeout(100); await t.connect(0); await t.page.click('nav [data-tab=frame]'); await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); const q = await t.text('#ask p');
    await t.ctl.unplug(0); await t.ctl.plug(1); await t.page.waitForTimeout(1500); await t.yes(); await t.page.waitForTimeout(500);
    check(b.app.photos.length === 3, `the other frame keeps its photos (${b.app.photos.length})`); check(a.app.photos.length === 3, 'the first one too'); check(q.includes('Anna') && q.includes(A), 'the question names the frame: ' + q);
  },
  async 'B2 what is remembered about one frame is not shown for another'(on) {
    const a = frameOf(A), b = frameOf(B), t = await on([a, b]); await t.connect(0); await t.add('one'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'sent to the first frame');
    await t.ctl.unplug(0); await t.page.waitForTimeout(100); await t.connect(1); check(await t.page.isEnabled('#send') && !await t.page.isVisible('#queue .state.ok'), 'for the second frame the photo is not marked as sent');
  },
  async 'B2 an unknown frame is not touched without a click'(on) {
    const a = frameOf(A), t = await on([a], { granted: [0] }), only = () => a.app.log.every(x => [INFO, LIST, READ].includes(x)); check(await until(() => count(a, INFO)), 'the page asks who it is'); await t.quiet(1500); check(only() && !a.app.changes, `and nothing else: nothing was changed on it, not even its clock (${a.app.changes})`);
    // The click: until its clock is set, it is only asked. That it is set is waited for, and not looked for at some moment
    let before = false; const set = new Promise(r => { a.app.then = q => { if (q.type !== TIME) return; before = a.app.log.indexOf(TIME) === a.app.log.length - 1 && a.app.log.slice(0, -1).every(x => [INFO, LIST, READ].includes(x)); a.app.then = () => {}; r(true); }; }), soon = () => Promise.race([set, new Promise(r => setTimeout(r, 9000))]); await t.connect(); check(await soon() && before && count(a, TIME) === 1, 'after a click its clock is set, and before that it was only asked');
    await t.ctl.unplug(0); const n = count(a, TIME); await t.ctl.plug(0); await t.connected(); check(await until(() => count(a, TIME) === n + 1), 'and later it connects by itself');
  },
  async 'R6 the last free place, the answer gets lost, "Send" again'(on) {
    const f = frameOf(A), t = await on([f]); f.app.room = 1; await t.connect(); await t.add('one'); f.app.lose = (q, when) => when === 'out' && q.type === END; await t.page.click('#send'); await t.page.waitForSelector('#queue .state.bad', { timeout: 60000 }); check(f.app.photos.length === 1, 'stored, but every answer was lost: ' + await t.text('#queue .state'));
    f.app.lose = () => false; await t.page.waitForSelector('#send:not([disabled])'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok', { timeout: 20000 }).catch(() => {}); check(f.app.photos.length === 1 && await t.page.isVisible('#queue .state.ok'), `sent again by hand on the full frame: once on the frame (${f.app.photos.length}), and the page knows it: ` + await t.notice());
  },
  async 'a folder that is dropped onto the page is no photo, and the card says so in our words'(on) {
    const t = await on([]), c = await t.page.context().newCDPSession(t.page), data = { items: [], files: [import.meta.dirname], dragOperationsMask: 1 }; for (const type of ['dragEnter', 'dragOver', 'drop']) await c.send('Input.dispatchDragEvent', { type, x: 640, y: 300, data });
    await t.page.waitForSelector('#queue .state.bad'); const [{ text }] = await t.cards(); check(/^This cannot be read\. If it is a folder, open it and add the photos in it\./.test(text), text);
  },
  async 'R7 photos dropped twenty times at once are opened one after another'(on) {
    const t = await on([]); const r = await t.page.evaluate(async () => {
      let now = 0, peak = 0, big = 0; const real = window.createImageBitmap; window.createImageBitmap = async (...a) => { const file = a[0] instanceof Blob && a[1]; if (!file) return real(...a); big++; peak = Math.max(peak, ++now); try { const b = await real(...a); await new Promise(r => setTimeout(r, 20)); return b; } finally { now--; } };
      let reading = 0, most = 0; const ab = File.prototype.arrayBuffer; File.prototype.arrayBuffer = async function () { most = Math.max(most, ++reading); try { return await ab.call(this); } finally { reading--; } };
      const c = document.createElement('canvas'); c.width = 1600; c.height = 1200; c.getContext('2d').fillRect(0, 0, 900, 900); const b = await new Promise(r => c.toBlob(r, 'image/jpeg'));
      for (let i = 0; i < 20; i++) { const d = new DataTransfer(); d.items.add(new File([b], `p${i}.jpg`)); dispatchEvent(new DragEvent('drop', { dataTransfer: d, cancelable: true, bubbles: true })); }
      const end = Date.now() + 50000; while (Date.now() < end && document.querySelectorAll('#queue canvas').length < 20) await new Promise(r => setTimeout(r, 100));
      return { peak, big, most, cards: document.querySelectorAll('#queue canvas').length };
    });
    check(r.cards === 20 && r.big === 20, `all opened (${r.cards})`); check(r.peak === 1 && r.most === 1, `never more than one file read (${r.most}) or decoded (${r.peak}) at a time`);
  },
  async 'messages: the photo memory cannot be read'(on) {
    const a = frameOf(A, { store: 'error' }, 1), t = await on([a]); await t.page.click('#connect'); await t.choose(); await t.wait(() => /cannot be read/.test(document.querySelector('#status-text').textContent)); check((await t.notice()).includes('Nothing is deleted') && await t.isBad(), await t.notice()); await t.tab('frame'); await t.page.waitForTimeout(200);
    check((await t.text('#gallery')).includes('cannot be read') && !(await t.text('#gallery')).includes('no photos'), 'never "no photos": ' + await t.text('#gallery')); check(await t.page.isEnabled('#clear') && await t.page.isDisabled('#show-next') && !await t.page.locator('#gallery .danger').count(), 'the only thing that is offered is the last way out, "Delete all"'); await t.tab('photos'); await t.page.setInputFiles('#files', new URL('../fixtures/plain.png', import.meta.url).pathname); await t.page.waitForSelector('#queue canvas'); check(await t.page.isDisabled('#send'), 'nor sending');
    a.app.info.store = 'ok'; await t.connected(9000); check(await until(async () => !await t.notice() && await t.page.isEnabled('#send')), 'it can be read again: all of that is over'); await t.tab('frame'); check(await until(async () => await t.page.locator('#gallery .item').count() === 1), 'and the photo is there');
  },
  async 'M9 the source text of the MPL files comes out of the page'(on) {
    const t = await on([]); await t.tab('software'); await t.page.evaluate(() => document.querySelectorAll('details').forEach(d => { d.open = true; }));
    for (const n of ['epd.c', 'epd.h']) { const dl = t.page.waitForEvent('download'); await t.page.click(`[data-name="${n}"]`); const d = await dl; check(d.suggestedFilename() === n && readFileSync(await d.path()).equals(readFileSync(new URL('../../../fw/main/' + n, import.meta.url))), n + ' is byte for byte the compiled file'); }
    const l = await t.text('#licences'); for (const x of ['Matthew Conte', 'Amazon.com', 'Shiqi Yu', 'Vitaly Puzrin', 'Jean-loup Gailly', 'Espressif', 'heifer', 'Unicode', 'Mozilla Public License Version 2.0', 'Red Hat']) check(l.includes(x), 'notice: ' + x);
  },
};
await run(TESTS, 'CLICKS AT THE WRONG MOMENT, IN THE BROWSER: PASSED');
