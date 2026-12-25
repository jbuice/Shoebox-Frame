// SPDX-License-Identifier: MIT
// The owner clicks something at a moment that nobody has thought of, or has another frame in hand than the page: clicks.mjs [name...]
import { readFileSync } from 'node:fs';
import { check } from './common.mjs';
import { A, frameOf, run } from './frames.mjs';

const INFO = 1, END = 0x12, LIST = 0x20, READ = 0x21, TIME = 0x51, count = (f, type) => f.app.log.filter(x => x === type).length;
const question = t => t.page.evaluate(() => { const d = document.querySelector('#ask'); return d.open ? d.querySelector('h2').textContent : ''; }), open = (t, id) => t.page.evaluate(id => document.querySelector(id).open, id);
const titles = f => f.app.photos.map(p => new TextDecoder().decode(Uint8Array.from(p.title)).slice(6)).join('');
const until = async (f, ms = 8000) => { for (const end = Date.now() + ms; !await f() && Date.now() < end;) await new Promise(r => setTimeout(r, 30)); return f(); };

const TESTS = {
  async 'a double click on "Delete all" does not answer the question that it brings'(on) {
    const f = frameOf(A, {}, 3), t = await on([f]), { page } = t; await t.connect(); await t.tab('frame'); await page.waitForSelector('#gallery .item:nth-child(3)'); await t.quiet(); await page.click('#clear'); await page.waitForSelector('#ask[open]');
    const b = await page.locator('#ask [value=yes]').boundingBox(); await page.mouse.move(b.x + b.width / 2, b.y + b.height / 2); await page.mouse.down({ clickCount: 2 }); await page.mouse.up({ clickCount: 2 }); await page.waitForTimeout(500);
    check(await open(t, '#ask') && f.app.photos.length === 3, 'the question is still there, and so are the photos'); await t.yes(); check(await until(() => !f.app.photos.length), 'a click of its own is an answer');
  },
  async 'the time counts only for "Daily": an empty one does not keep anybody from choosing something else, and is never saved'(on) {
    const f = frameOf(A, { interval: 3600, daily_at: 555 }, 2), t = await on([f]), { page } = t; await t.connect(); await t.tab('settings'); await t.quiet(); const pick = v => page.check(`#settings [name=interval][value="${v}"]`), save = async () => { await page.click('#settings [type=submit]'); await t.quiet(); return [f.app.info.interval, f.app.info.daily_at].join(); };
    await page.fill('#settings [name=daily_at]', ''); await pick(0); check(await save() === '0,555', 'Off is saved, and the time from before stays: ' + await save()); await page.fill('#settings [name=daily_at]', ''); await pick(7200); check(await save() === '7200,555', 'every two hours, too');
    await page.fill('#settings [name=daily_at]', ''); await pick(86400); check(await save() === '7200,555' && await page.$eval('#settings [name=daily_at]', x => x.validity.valueMissing), 'Daily without a time is not saved'); await page.fill('#settings [name=daily_at]', '08:00'); check(await save() === '86400,480', 'and with one it is');
    // Only a part of the time is deleted: for the browser that is no time at all, and not an empty one either
    const time = page.locator('#settings [name=daily_at]'), half = async () => { await time.focus(); await time.press('ArrowLeft'); await time.press('Backspace'); return time.evaluate(x => x.validity.badInput); };
    for (const [v, name] of [[0, 'Off'], [7200, 'every two hours']]) { check(await half(), 'half a time'); check(await save() === (v ? '0,480' : '86400,480'), 'Daily with half a time is not saved'); await pick(v); check(await time.inputValue() === '08:00' && await save() === `${v},480`, `${name}: the saved time is back, and it is saved: ${await save()}`); }
  },
  async 'two quick clicks move the same photo twice'(on) {
    const f = frameOf(A, {}, 5), t = await on([f]), { page } = t; await t.connect(); await t.tab('frame'); await page.waitForSelector('#gallery .item:nth-child(5)'); await t.quiet(); f.app.slow = q => (q.type === LIST ? 500 : 0);
    await page.click('#gallery .item:nth-child(1) [title=Later]'); await page.waitForTimeout(250); await page.click('#gallery .item:nth-child(1) [title=Later]').catch(() => {}); await t.quiet(1200); check(titles(f) === '23145', 'the first photo is the third one now: ' + titles(f));
  },
  async '"Connect frame" is clicked again and again'(on) {
    const f = frameOf(A, {}, 2), t = await on([f]), { page } = t; f.app.slow = q => (q.type === INFO ? 300 : 0); await page.evaluate(() => { const b = document.querySelector('#connect'); b.click(); b.click(); }); await page.waitForSelector('#help[open]'); await page.click('#help-cancel'); await page.waitForTimeout(300); check(!await open(t, '#help'), 'cancelled, and there is no second list behind it'); check(!await t.notice(), 'without a complaint');
    await page.click('#connect'); await t.choose(); await page.evaluate(() => { for (let k = 0; k < 5; k++) document.querySelector('#connect').click(); }); await t.connected(); await page.waitForTimeout(500); check(!await open(t, '#help') && !await t.notice(), 'connected, no list stays open, and nothing is complained about ' + await t.notice());
  },
  async 'the cable comes out while a question is open'(on) {
    const f = frameOf(A, {}, 3), t = await on([f]), { page } = t; await t.connect(); await t.tab('frame'); await page.waitForSelector('#gallery .item:nth-child(3)'); await t.quiet(300); for (const s of ['#clear', '#gallery .item:nth-child(2) .danger']) {
      await page.click(s); await page.waitForSelector('#ask[open]'); await t.ctl.unplug(0); await t.wait(() => !document.querySelector('#ask').open); check(true, 'the question goes away'); await t.ctl.plug(0); await t.connected(); await page.waitForSelector('#gallery .item:nth-child(3)'); await t.quiet(300); check(f.app.photos.length === 3, 'and nothing is deleted'); }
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
