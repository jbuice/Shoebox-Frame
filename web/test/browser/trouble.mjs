// SPDX-License-Identifier: MIT
// The page and a frame that has a problem, is slow, or cannot say what became of a photo (third review, S6 to S9): trouble.mjs [name...]
import { check } from './common.mjs';
import { A, B, frameOf, run } from './frames.mjs';
import { SimFrame, ourImage } from '../helpers/frame.mjs';
const BEGIN = 0x10, END = 0x12, CLEAR = 0x32, SETTINGS = 0x50, INFO = 1, count = (f, type) => f.app.log.filter(x => x === type).length;
/** Everything that the page says about the frame: the message on top, and what stands on the page "On the frame". */
const told = t => t.page.evaluate(() => ['#notice:not([hidden]) span', '#complaints', '#notes'].map(s => document.querySelector(s)?.textContent || '').join(' ').trim());
const PROBLEMS = {
  'its settings cannot be read': [{ settings_ok: false }, /settings of the frame cannot be read/], 'two photos cannot be read': [{ unreadable: 2 }, /cannot read 2 photos/], 'the notes of a photo cannot be read': [{ damaged: 1 }, /cannot read 1 photo/],
  'its screen hangs': [{ stuck: 3 }, /screen of the frame has not answered/], 'the last drawing failed': [{ panel: { ever: true, ok: false } }, /did not finish its last picture/], 'it has crashed': [{ crashes: 2 }, /started again by itself/],
  'the photo that comes next cannot be read': [{ blocked: 1, unreadable: 1 }, /waits with the next photo because of it/], 'its button does not wake it': [{ sleep: { wakes: 3, arm_fails: 1 } }, /switch on its button/], 'its battery was empty': [{ battery_locked: true }, /nearly empty/] };

/** One photo is sent, it arrives, and the cable is pulled before anybody hears of it. It is plugged in again, `then` something happens, and "Send" is clicked again.
 *  -> how many copies of it are on the frame */
async function unheard(t, a, what, then = () => {}) {
  const n = a.app.photos.length; await t.add(what); a.app.lose = (q, when) => when === 'out' && q.type === END; a.app.then = q => { if (q.type === END) t.ctl.unplug(0); }; await t.page.click('#send'); await t.wait(() => document.querySelector('#queue .item:last-child .state.bad')); a.app.lose = () => false; a.app.then = () => {};
  check(a.app.photos.length === n + 1, `${what}: stored, but no answer came: ` + (await t.cards()).at(-1).text); a.app.up = null; await t.ctl.plug(0); await t.connected(); await t.close(); await t.quiet(300); await then();
  await t.page.waitForSelector('#send:not([disabled])'); await t.page.click('#send'); await t.quiet(); return a.app.photos.length - n;
}

const TESTS = {
  async 'S9 whatever is done, a problem of the frame is told with it'(on) {
    const a = frameOf(A, {}, 4), t = await on([a]), healthy = { ...a.app.info }; await t.connect(); let k = 0;
    const DO = {      // each with what the page says when it has worked
      sent: [/photo was sent/, async () => { await t.add('photo ' + ++k); await t.page.click('#send'); }], saved: [/Saved/, async () => { await t.tab('settings'); await t.page.fill('[name=name]', 'Kitchen ' + ++k); await t.page.click('#settings [type=submit]'); }],
      shown: [/20 seconds/, async () => { await t.tab('photos'); await t.tab('frame'); await t.page.waitForSelector('#gallery .item'); await t.page.click('#gallery .item:not(.showing) .row button:not([disabled])'); }],
      'info page': [/20 seconds/, async () => { await t.tab('settings'); await t.page.click('#show-info'); }] };
    for (const [what, [says, tells]] of Object.entries(PROBLEMS)) for (const [done, [good, act]] of Object.entries(DO)) {
      if (says.settings_ok === false && done !== 'shown') continue;                       // not offered then, and no photo is taken: see doubt.mjs
      Object.assign(a.app.info, healthy, { shown: a.app.info.shown, name: a.app.info.name }); await t.page.waitForTimeout(20); Object.assign(a.app.info, says); if (says.panel) a.app.holds = true; await t.close(); await act();
      await t.message(good); const n = await t.notice(); check(good.test(n) && !/sent and checked/.test(n) && tells.test(n) && await t.isBad(), `${what}, ${done}: ${n}`); a.app.holds = false; a.app.finish();
    }
  },
  async 'S9 a problem that begins while photos are sent or deleted'(on) {
    const a = frameOf(A, {}, 3), t = await on([a]); await t.connect(); await t.add('one', 'two'); let n = 0;
    a.app.then = q => { if (q.type === END && ++n === 2) a.app.info.store = 'error'; }; await t.page.click('#send'); await t.message(/./); await t.quiet(); let said = await t.notice();
    check(/^2 photos were stored, but the frame cannot say now whether they are still there\./.test(said) && /cannot be read/.test(said) && await t.isBad(), 'the photo memory fails right after the last photo: ' + said); check(a.app.photos.length === 5, 'both are stored');
    a.app.then = () => {}; a.app.info.store = 'ok'; await t.tab('photos'); await t.tab('frame'); await t.wait(() => /5 photos/.test(document.querySelector('#status-text').textContent), null, 8000); await t.close(); a.app.then = q => { if (q.type === CLEAR) a.app.info.store = 'error'; };
    await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); await t.yes(); said = await t.message(/cannot be read/); check(!/are deleted|no picture is left/i.test(said) && /cannot be read/.test(said) && await t.isBad(), 'and right after "Delete all": ' + said);
  },
  async 'S9 what was said about the connection ends with the next one'(on) {
    const a = frameOf(A, {}, 2), healthy = { ...a.app.info }, t = await on([a]), out = async () => { await t.ctl.unplug(0); await t.wait(() => /Not connected/.test(document.querySelector('#status-text').textContent)); }, back = async () => { await t.ctl.plug(0); await t.connected(); await t.quiet(300); return await t.page.isVisible('#notice') ? t.notice() : ''; }; await t.connect();
    await out(); check(/was disconnected/.test(await t.notice()), 'the cable is out: ' + await t.notice()); let n = await back(); check(!/disconnected/.test(n), `and in again, the frame is connected: ${n || 'no message'}`);
    a.app.info.interval = 17; n = await t.message(/cannot be right.* If this message stays/, 9000); check(/cannot be right.* If this message stays/.test(n), 'an answer makes no sense: ' + n); await out(); Object.assign(a.app.info, healthy); n = await back(); check(!/cannot be right/.test(n), `an answer made no sense, and after connecting it again all is well: ${n || 'no message'}`);
    // What was done stays, and what the frame complains about comes with it
    await t.add('one', 'two'); let k = 0; a.app.then = q => { if (q.type === BEGIN && ++k === 2) t.ctl.unplug(0); }; await t.page.click('#send'); n = await t.message(/1 photo .*disconnected/); check(/1 photo .*disconnected/.test(n) && await t.isBad(), 'cable out after the first of two photos: ' + n); a.app.then = () => {}; a.app.info.settings_ok = false;
    n = await back(); check(/1 photo sent/.test(n) && !/disconnected/.test(n) && /settings of the frame cannot be read/.test(n) && await t.isBad(), 'in again: ' + n);
  },
  async 'S9 the frame does not answer for a while, then it does again'(on) {
    const a = frameOf(A, {}, 2), t = await on([a]); await t.connect(); await t.tab('settings'); await t.quiet(); a.app.lose = () => true; await t.page.click('#show-info');
    let n = await t.message(/Unplug it/, 12000); check(/has not confirmed that it shows the info page\. The frame does not answer\. Unplug it/.test(n), 'no answer: ' + n); a.app.lose = () => false; n = await t.message(/for a moment/, 9000);
    check(/has not confirmed that it shows the info page\. It did not answer for a moment/.test(n) && !/Unplug it/.test(n) && await t.isBad(), 'it answers again, on the same connection: ' + n); check(/2 photos/.test(await t.page.textContent('#status-text')), 'and it is still connected');
    // The frame has started in safe mode, and the page asks for something before it knows: in the words of the page, not of the program
    await t.close(); a.app.info.safe_mode = true; await t.page.click('#show-info'); n = await t.message(/safe mode/); check(/started in safe mode/.test(n) && !/only info/.test(n), 'safe mode: ' + n);
    await t.wait(() => /safe mode/.test(document.querySelector('#status-text').textContent), null, 8000); n = await t.notice(); check(n.split('started in safe mode').length === 2 && !/only info/.test(n), 'said once: ' + n);
  },
  async 'S8 a change that ends with a flash error may have happened: the page shows what is on the frame'(on) {
    // Before version 1.5 the frame looked at its memory again only after some hours
    for (const [fw, helps] of [['1.4.0', 'leave it alone until tomorrow, and try once more.'], ['1.5.0', 'wait a minute, plug it in again, press its button once, and try once more.']]) {
      const a = frameOf(A, { fw }, 3), t = await on([a]), titles = () => t.page.$$eval('#gallery .name', l => l.map(x => x.textContent).join()), shows = async list => { await t.wait(l => [...document.querySelectorAll('#gallery .name')].map(x => x.textContent).join() === l, list, 9000).catch(() => {}); check(await titles() === list, 'the page shows what the frame has now: ' + (await titles() || 'nothing')); };
      await t.connect(); await t.tab('frame'); await shows('photo 1,photo 2,photo 3'); a.app.half = [0x31]; await t.page.click('#gallery .item:first-child button[title=Later]'); let n = await t.message(/confirmed/);
      check(/has not confirmed the new order\. It had a problem with its memory\. The page shows how it is now\. If this happens again, unplug the frame, /.test(n) && n.endsWith(helps) && await t.isBad(), `a new order, version ${fw}: ` + n); await shows('photo 2,photo 1,photo 3');
      await t.close(); a.app.half = [0x30]; await t.page.click('#gallery .item:first-child button.danger'); await t.yes(); n = await t.message(/confirmed/); check(/has not confirmed that the photo is deleted\./.test(n) && await t.isBad(), 'a deletion: ' + n); await shows('photo 1,photo 3');
      await t.close(); a.app.half = [CLEAR]; await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); await t.yes(); n = await t.message(/confirmed/); check(/has not confirmed that everything is deleted\./.test(n) && await t.isBad() && !/All photos/.test(n), 'all of them: ' + n); await shows(''); await t.browser.close();
    }
  },
  async 'S9 "Please try again" ends when that has worked'(on) {
    const a = frameOf(A, {}, 3), t = await on([a]); await t.connect(); await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 3); await t.quiet();
    for (const [what, says, act] of [['"Show next photo"', /has not confirmed that it shows the next photo\. It did not answer for a moment\./, () => t.page.click('#show-next')], ['another order', /has not confirmed the new order\. It did not answer for a moment\./, () => t.page.click('#gallery .item:first-child button[title=Later]')], ['the page "On the frame", which asks again by itself', null, async () => { await t.tab('photos'); await t.tab('frame'); }]]) {
      a.app.lose = () => true; await act(); await t.message(/does not answer/, 40000); a.app.lose = () => false; let n = says ? await t.message(says, 9000) : (await t.wait(() => document.querySelector('#notice').hidden, null, 9000), await t.notice()); check(says ? says.test(n) && !/Unplug/.test(n) : !n, `${what}, and the frame does not answer for a while: ${n || 'no message'}`);
      await t.quiet(); await act(); await t.quiet(); n = await t.notice(); check(!n, 'tried again, and it has worked: ' + (n || 'no message'));
    }
  },
  async 'S9 the list belongs to the job that sends it, from the click to the end'(on) {
    const a = frameOf(A), t = await on([a]), names = f => f.app.photos.map(p => new TextDecoder().decode(Uint8Array.from(p.title))).join(); await t.connect(); await t.add('a', 'b', 'c'); a.app.slow = q => (q.type === INFO ? 350 : 25);
    // Looked at all the time, and everything is clicked that would change the list: nothing of that may do anything, whatever the page is waiting for
    const r = await t.page.evaluate(async () => {
      const $ = s => document.querySelector(s), r = { looks: 0, open: 0, fewest: 99 }; $('#send').click();
      for (const end = Date.now() + 30000; Date.now() < end && ($('#notice').hidden || !/sent/.test($('#notice span').textContent)); await new Promise(r => setTimeout(r, 10))) { r.looks++; r.open += !$('#clear-queue').disabled || !$('#queue').inert || !$('#send').disabled; $('#clear-queue').click(); $('#send').click(); document.querySelectorAll('#queue .item .row button:last-child').forEach(b => b.click()); r.fewest = Math.min(r.fewest, document.querySelectorAll('#queue canvas').length); }
      return r;
    });
    check(r.looks > 50 && !r.open, `"Clear list", "Send" and the cards were off all the time (looked ${r.looks} times, ${r.open} times one of them was on)`); check(r.fewest === 3 && names(a) === 'a,b,c' && count(a, BEGIN) === 3 && (await t.cards()).map(c => c.name + c.ok).join() === 'atrue,btrue,ctrue', `and the list stayed as it was (${r.fewest}). On the frame, each once: ${names(a)}`);
    check(await t.page.isEnabled('#clear-queue') && !await t.page.$eval('#queue', q => q.inert), 'after that they work again'); await t.page.click('#clear-queue'); await t.quiet(); check(!(await t.cards()).length && count(a, BEGIN) === 3, 'the list is empty, and nothing more is sent');
  },
  async 'S9 two quick clicks on "Send"'(on) {
    const a = frameOf(A), t = await on([a]); await t.connect(); await t.add('one'); a.app.slow = q => (q.type === INFO ? 170 : 5);
    await t.page.evaluate(async () => { const s = document.querySelector('#send'); for (const ms of [25, 60, 200, 0]) { s.click(); await new Promise(r => setTimeout(r, ms)); } }); await t.quiet(); check(count(a, BEGIN) === 1 && a.app.photos.length === 1, `begun once (${count(a, BEGIN)}), stored once (${a.app.photos.length}): ` + await t.notice());
  },
  async 'S9 the frame is changed while it is asked'(on) {
    const a = frameOf(A), b = frameOf(B, { name: 'Ben' }), t = await on([a, b], { granted: [0, 1], present: [0] }); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), [A, B].join()); await t.page.click('#connect'); await t.connected(); await t.add('one', 'two');
    for (const [what, slow, ms] of [['before the first photo', q => (q.type === INFO ? 600 : 5), 100], ['in the middle of a photo', q => (q.type === 0x11 ? 100 : 5), 250]]) {
      a.app.slow = slow; await t.page.click('#send'); await t.page.waitForTimeout(ms); await t.ctl.unplug(0); await t.ctl.plug(1); await t.wait(() => /Ben/.test(document.querySelector('#status-text').textContent)); await t.quiet(1000);
      check(!b.app.photos.length && !count(b, BEGIN) && !(await t.cards()).some(c => c.ok), `${what}: nothing goes to the frame that is there now, nothing is marked as sent: ` + await t.notice()); check(await t.notice() === 'Nothing was sent.' && await t.isBad(), 'and that is said'); await t.ctl.unplug(1); a.app.slow = () => 0; await t.ctl.plug(0); await t.wait(() => /Frame/.test(document.querySelector('#status-text').textContent)); await t.close();
    }
    await t.page.click('#send'); await t.page.waitForSelector('#queue .item:last-child .state.ok'); check(a.app.photos.length === 2, 'and the first one gets them afterwards, each once');
  },
  async 'whatever was to be sent and is not on the frame is counted, with the reason'(on) {
    let k = 0; const at = (f, type, n, act) => { k = 0; f.app.then = q => { if (q.type === type && ++k === n) act(); }; };
    for (const [what, says, left, act] of [
      ['the cable comes out in the middle', /^1 photo sent and checked\. 2 photos were not sent\. .*disconnected/, 1, (t, f) => at(f, BEGIN, 2, () => t.ctl.unplug(0))], ['it comes out at the first one', /^Nothing was sent\. .*disconnected/, 0, (t, f) => at(f, BEGIN, 1, () => t.ctl.unplug(0))],
      ['the answer to the second one is lost with it', /^1 photo sent and checked\. 1 photo was not sent\. For 1 photo there is no clear answer yet\. .*not stored twice\. .*disconnected/, 2, (t, f) => { k = 0; f.app.lose = (q, when) => when === 'out' && q.type === END && ++k === 2 && (t.ctl.unplug(0), true); }],
      ['the frame becomes full', /^1 photo sent and checked\. 2 photos were not sent\. The frame is full\./, 1, (t, f) => at(f, END, 1, () => { f.app.room = 0; })], ['there is not enough room', /^There is room for 1 more photo on the frame, and you want to send 3\./, 0, (t, f) => { f.app.room = 1; }],
      ['the first one is there already', /^1 photo was on the frame already\. 2 photos were not sent\. .*disconnected/, 1, async (t, f) => { await t.page.click('#clear-queue'); await t.add('one'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); await t.quiet(300); await t.page.click('#clear-queue'); await t.add('one', 'two', 'three'); at(f, BEGIN, 1, () => t.ctl.unplug(0)); }]]) {
      const f = frameOf(A, { name: 'Anna' }), t = await on([f]); await t.connect(); await t.add('one', 'two', 'three'); await t.page.uncheck('#show-new'); await act(t, f); await t.close(); await t.page.click('#send');
      const n = await t.message(says, 9000); check(says.test(n) && await t.isBad() && f.app.photos.length === left, `${what}: ${n} On the frame: ${f.app.photos.length}`); await t.browser.close();
    }
  },
  async 'what was said about one frame goes when another one is connected'(on) {
    const cable = (t, f, type) => { let on = false; f.app.then = q => { if (on) { f.app.then = () => {}; t.ctl.unplug(0); } else on = q.type === type; }; };      // with the next command after that one
    for (const [what, says, act] of [
      ['a photo is sent', /^1 photo sent and checked/, async t => { await t.add('tree'); await t.page.click('#send'); }], ['a photo is sent, and right after that the cable comes out', /^1 photo sent and checked.*disconnected/, async (t, a) => { await t.add('tree'); await t.page.uncheck('#show-new'); cable(t, a, END); await t.page.click('#send'); }],
      ['the settings are saved', /^Saved on the frame/, async t => { await t.tab('settings'); await t.page.fill('[name=name]', 'Kitchen'); await t.page.click('#settings [type=submit]'); }], ['the settings are not confirmed', /has not confirmed the new settings.*disconnected/, async (t, a) => { await t.tab('settings'); await t.page.fill('[name=name]', 'Kitchen'); a.app.lose = (q, when) => q.type === SETTINGS && when === 'out' && (t.ctl.unplug(0), true); await t.page.click('#settings [type=submit]'); }],
      ['everything is deleted', /^All photos are (deleted|out of the list)/, async t => { await t.tab('frame'); await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); await t.yes(); }], ['the frame had a problem', /problem with its memory/, async (t, a) => { await t.add('tree'); a.app.twist = (q, x) => (q.type === END ? [6, 0x78] : x); await t.page.click('#send'); }]]) {
      const a = frameOf(A, { name: 'Anna' }, 2), b = frameOf(B, { name: 'Ben' }, 1), t = await on([a, b], { granted: [0, 1], present: [0] }); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), [A, B].join()); await t.page.click('#connect'); await t.connected(); await t.quiet(300);
      await act(t, a); const n = await t.message(says, 9000); check(says.test(n), `${what}: ${n}`); await t.ctl.unplug(0); await t.ctl.plug(1); await t.wait(() => /Ben/.test(document.querySelector('#status-text').textContent), null, 9000); const m = await t.notice();
      check(!m, `then another frame is connected: ${m || 'no message'}`); await t.browser.close();
    }
    // what is about the list on this page, and about no frame, stays
    const t = await on([frameOf(B, { name: 'Ben' }, 1)]); await t.page.setInputFiles('#files', Array.from({ length: 405 }, (_, k) => ({ name: `${k}.txt`, mimeType: 'text/plain', buffer: Buffer.from('no photo') }))); const n = await t.message(/no room/); await t.connect(); check(/^There was no room in this list for 1 photo\./.test(n) && await t.notice() === n, 'said before a frame was connected, and still there after that: ' + await t.notice());
  },
  async 'S9 a frame whose information cannot be right is not used'(on) {
    const a = frameOf(A), t = await on([a]), healthy = { ...a.app.info };
    for (const [what, says] of [['version 1.2.0 that says nothing about its photo memory', { fw: '1.2.0', store: undefined, update: undefined }], ['a time that nobody can choose', { interval: 17 }], ['more photos than places', { slots: 10 }]]) {
      a.app.info = { ...healthy, ...says }; a.app.changes = 0; await t.page.click('#connect'); await t.choose(); const n = await t.message(/cannot be right/); check(/cannot be right/.test(n) && await t.text('#status-text') === 'Not connected' && a.app.changes === 0, `${what}: ${n || 'it is used: ' + await t.text('#status-text')}`); await t.close();
    }
    a.app.info = { ...healthy }; await t.connect(); await t.add('one'); a.app.info.build = '0123456ab'; await t.page.click('#send'); const n = await t.message(/cannot be right/); check(/another build/.test(n) && !count(a, BEGIN) && await t.text('#status-text') === 'Not connected', 'another program in the middle of a connection: ' + n);
  },
  async 'S9 a photo counts before there is room for it'(on) {
    const a = frameOf(A), t = await on([a]); await t.connect(); await t.page.evaluate(() => { const real = Object.getOwnPropertyDescriptor(Blob.prototype, 'size').get; Object.defineProperty(Blob.prototype, 'size', { get() { return this instanceof File ? real.call(this) : 700e6; } }); });      // as if every photo in the list took 700 MB
    await t.add('one'); await t.page.setInputFiles('#files', ['face.png', 'plain.png'].map(f => new URL('../fixtures/' + f, import.meta.url).pathname)); await t.wait(() => !/Opening/.test(document.querySelector('#queue').textContent + document.querySelector('#send-text').textContent));
    const kept = await t.page.locator('#queue canvas').count(); check(kept * 700e6 <= 1.2e9, `what is kept stays below the limit of 1.2 GB (${kept * 0.7} GB)`); check((await t.cards()).length === 3 && /no room .* 2 photos/.test(await t.notice()), 'nothing is left out without a word: ' + await t.notice());
    await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'the photo that was there first is not lost');
  },
  async 'S8 nobody has heard that a photo arrived'(on) {
    const a = frameOf(A, { name: 'Anna' }), t = await on([a], { granted: [0] }), again = async () => { await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); await t.connected(); }; await t.connect();
    // What docs/USER_GUIDE.md says about what this page keeps in the browser: no photo, but which frames it knows. And a few numbers for a photo of which nobody has heard, until the frame has said what became of it.
    const kept = async () => { const all = await t.page.evaluate(async () => [...Object.entries(localStorage), ...Object.entries(sessionStorage), ...await indexedDB.databases()].map(String)); return { notes: all.filter(x => /^picpak\.sent\.[\dA-F:]{17}\.\d+\.\d+,\d+ [0-3]$/.test(x)), rest: all.filter(x => !x.startsWith('picpak.sent.')).sort().join(' ') }; }, FRAMES = `picpak.frames,${A} picpak.loader, picpak.names,{"${A}":"Anna"}`;      // (loader: those that an update has left in it, here none)
    let n = await unheard(t, a, 'plugged in again', async () => { const { notes, rest } = await kept(); check(notes.length === 1 && rest === FRAMES, `the browser keeps the number of the upload and no picture: ${notes} ${rest}`); }); check(n === 1, `once on the frame (${n}): ` + await t.notice()); { const { notes, rest } = await kept(); check(!notes.length && rest === FRAMES, `and that is gone as soon as the frame has said what became of it: ${notes} ${rest}`); }
    n = await unheard(t, a, 'taken out of the list and added again', async () => { await t.page.click('#queue .item:last-child .row button:last-child'); await t.add('taken out of the list and added again'); }); check(n === 1, `once on the frame (${n}): ` + await t.notice());
    n = await unheard(t, a, 'another title', async () => { await t.page.click('#queue .item:last-child .pic'); await t.page.fill('#title', 'Our new title'); await t.page.click('#done'); }); check(n === 1, `once on the frame (${n}): ` + await t.notice()); const title = /title there stays/.test(await t.notice());
    n = await unheard(t, a, 'the page was opened again', async () => { await again(); await t.add('the page was opened again'); }); check(n === 1 && (await t.cards()).every(c => c.ok), `once on the frame (${n}), and marked as sent: ` + await t.notice()); check(title && !/title/.test(await t.notice()), 'the page has said that the changed title is not on the frame');
  },
  async 'S8 the notes of the photo cannot be read when the frame is asked'(on) {
    const a = frameOf(A, { fw: '1.2.0' }), t = await on([a]); await t.connect(); let n = await unheard(t, a, 'one', async () => { a.app.photos[0].headless = true; }); let said = await t.notice();
    check(n === 1, `the frame says "no upload running", and that proves nothing: not sent a second time (${n}): ${said}`); check(/cannot say/.test(said) && await t.isBad(), 'the page says that nobody knows');
    await t.add('two'); await t.page.click('#send'); await t.quiet(); check(a.app.photos.length === 1 && (await t.cards()).every(c => !c.ok), 'nor another one meanwhile, because it could be that one as well');
    a.app.photos[0].headless = false; await t.close(); await t.page.click('#send'); await t.wait(() => document.querySelectorAll('#queue .state.ok').length === 2); check(a.app.photos.length === 2, 'and when they can be read again, both are there once: ' + await t.message(/sent/));
  },
  async 'S8 asking for a photo stores nothing'(on) {
    // All of it is in the frame's working memory, only the end never came. To the frame the question looks just like that end.
    const a = frameOf(A), t = await on([a]); await t.connect(); await t.add('one'); a.app.lose = (q, when) => when === 'in' && q.type === END && (t.ctl.unplug(0), true); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.bad'); a.app.lose = () => false;
    check(a.app.up?.got === 30000 && !a.app.photos.length, 'the photo is complete there, but not stored: ' + (await t.cards())[0].text); await t.page.click('#queue .item .row button:last-child'); await t.add('two'); await t.ctl.plug(0); await t.connected(); await t.close();
    await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); await t.quiet(); const there = a.app.photos.map(p => new TextDecoder().decode(Uint8Array.from(p.title))); check(there.join() === 'two', `it was taken out of the list, another one was sent. On the frame: ${there}. ` + await t.notice());
  },
  async 'S8 a photo without notes is on the frame: it could be any one'(on) {
    // Both frames get the same photo. Then the first one cannot tell any more which one it has.
    const a = frameOf(A), b = frameOf(B), t = await on([a, b], { present: [0] }); await t.connect(); await t.add('one'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); await t.quiet();
    await t.ctl.unplug(0); await t.ctl.plug(1); await t.connect(1); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); await t.quiet(); check(b.app.photos.length === 1, 'sent to both');
    a.app.photos[0].headless = true; await t.ctl.unplug(1); await t.ctl.pick(0); await t.ctl.plug(0); await t.connected(); await t.close(); await t.page.click('#send'); const said = await t.message(/cannot say/); check(a.app.photos.length === 1 && await t.isBad(), 'connected again, the first one gets no second copy: ' + said);
    // What the page says there leads out of it
    await t.tab('frame'); await t.page.waitForSelector('#gallery .state.bad'); check(true, 'the page shows which one it is: ' + await t.page.textContent('#gallery .state.bad')); await t.page.click('#gallery .danger'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.wait(() => !document.querySelector('#gallery .item'));
    await t.tab('photos'); await t.close(); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'then it is sent, and is there once: ' + await t.message(/sent/));
  },
  async 'S8 what is marked as sent is on the frame, whatever was done with it'(on) {
    const a = new SimFrame(A, ourImage(A, { both: true })), t = await on([a], { brings: '1.5.1' }), marked = async () => (await t.cards()).filter(c => c.ok).map(c => c.name).join() || 'none', until = async want => { await t.quiet(300); for (let k = 0; k < 50 && await marked() !== want; k++) await t.page.waitForTimeout(100); return await marked() === want; };
    await t.connect(); await t.add('tree', 'house'); await t.page.click('#send'); await t.message(/2 photos sent/, 20000); check(await until('tree,house'), 'marked as sent: ' + await marked());
    await t.tab('software'); a.after = app => { app.photos.pop(); a.after = null; }; await t.page.click('#sw-update'); const n = await t.message(/2 before/, 60000); check(/lists 1 photo, but it was 2 before/.test(n) && await until('tree'), `after an update: ${n} Marked as sent: ${await marked()}`);
    await t.ctl.unplug(0); a.app.photos = []; a.app.id = 0; a.app.addPhoto(1); a.app.addPhoto(2); await t.ctl.plug(0); await t.connected(); check(await until('none'), 'another computer has replaced them, and the numbers are the same again. Marked as sent: ' + await marked());
  },
  async 'S8 a photo that is on the frame, but cannot be read there now'(on) {
    const a = frameOf(A), t = await on([a]); await t.connect(); await t.add('one'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); await t.quiet(); a.app.photos[0].dead = true; await t.page.click('#clear-queue'); await t.ctl.unplug(0); await t.ctl.plug(0); await t.connected(); await t.close();
    await t.add('one'); await t.page.click('#send'); await t.quiet(); check(a.app.photos.length === 1, `it is not stored beside the damaged one (${a.app.photos.length}): ` + await t.notice()); check(/damaged there/.test(await t.notice()) && await t.isBad(), 'and the page says what to do: ' + (await t.cards())[0].text);
    a.app.photos[0].dead = false; await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'when it can be read again, it is there, once: ' + await t.notice());
  },
  async 'S8 the answer is heard, and then the cable is pulled'(on) {
    const a = frameOf(A), t = await on([a]); await t.connect(); let n = 0; const first = q => { if (q.type === END && ++n === 1) { a.app.then = r => { if (r.type === 0x20) { a.app.photos[0].dead = true; t.ctl.unplug(0); } }; } };      // the first question is answered with "stored"; at the next request it is over, and the photo cannot be read any more
    const k = await unheard(t, a, 'one', () => { a.app.then = first; }); check(k === 1, 'the frame has said that it is there: ' + await t.notice());
    a.app.then = () => {}; if (!(await t.cards())[0].ok) { await t.ctl.plug(0); await t.connected(); await t.close(); await t.page.click('#send'); await t.quiet(); } check(a.app.photos.length === 1, `the answer is not forgotten, it is not stored again (${a.app.photos.length}): ` + await t.notice());
  },
  async 'S8 the photo memory does not work when the frame is asked'(on) {
    for (const fw of ['1.2.0', '1.3.0', '1.4.0', '1.5.0']) {
      const a = frameOf(A, { fw }), t = await on([a]); await t.connect(); const mute = a.app.answer.bind(a.app); if (fw === '1.2.0') a.app.answer = q => (q.type === END && a.app.info.store === 'error' ? [7] : mute(q));      // "no upload running", because it knows of nothing
      // It fails with the first question after the click, not before: a page that knows of it does not offer "Send"
      const n = await unheard(t, a, 'version ' + fw, () => { a.app.lose = q => { if (q.type !== INFO) a.app.info.store = 'error'; return false; }; }); a.app.lose = () => false; check(n === 1 && !(await t.cards()).some(c => c.ok), 'nothing is concluded from that: ' + await t.notice());
      a.app.info.store = 'ok'; await t.wait(() => /1 photo/.test(document.querySelector('#status-text').textContent), null, 8000); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'when it works again: once on the frame: ' + await t.notice()); await t.browser.close();
    }
  },
  async 'S7 Delete all when the list is empty, but the memory is not'(on) {
    const a = frameOf(A, { foreign: 300 }), t = await on([a]); a.app.wipes = 300; a.app.up = { got: 30000 }; await t.connect(); await t.tab('frame'); check(await t.page.isEnabled('#clear'), 'Delete all is offered, for the old data of the original software'); let s = await told(t); check(/old data/.test(s) && !/no picture is left/.test(await t.text('#gallery')), 'it says why: ' + s);
    await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); s = await t.text('#ask p'); check(/list .* is empty, but .* old data/.test(s) && /screen stays until/.test(s), 'the question says what it does: ' + s); await t.yes(); s = await t.message(/./); check(count(a, CLEAR) === 1 && !/All photos are deleted/.test(s) && /still erasing .*300 to go/.test(s), 'not called erased before it is: ' + s); check(!a.app.up, 'an upload whose end never came is gone from its working memory');
    check(!/no picture is left/.test(await t.text('#gallery')), 'nor below'); await t.wait(() => /no picture is left/.test(document.querySelector('#gallery').textContent), null, 12000); check(!/old data|erasing/.test(await t.page.textContent('#notes')), 'only when the frame says so: ' + await t.text('#gallery'));
    await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); check(/says that no picture is left/.test(await t.text('#ask p')), 'it stays possible: ' + await t.text('#ask p')); await t.page.click('#ask [value=no]');
  },
  async 'S7 Delete all when the list of photos is lost'(on) {
    const a = frameOf(A, { store: 'error', lost: true }, 3), t = await on([a]); await t.ctl.pick(0); await t.page.click('#connect'); await t.choose(); await t.wait(() => /list of photos|cannot be read/.test(document.querySelector('#status-text').textContent)); await t.tab('frame'); check(await t.page.isEnabled('#clear'), 'the only way out is offered: ' + await t.notice());
    await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); check(/damaged or cannot be read now/.test(await t.text('#ask p')), await t.text('#ask p')); await t.yes(); const n = await t.message(/erasing/); check(!a.app.info.lost && /still erasing/.test(n), 'the frame starts over: ' + n);
    await t.add('one'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'and takes photos again: ' + await t.notice());
  },
  async 'S7 Delete all when the photo memory cannot be read, and the frame does not say that its list is lost'(on) {
    // The only way out for a list of which too many places are worn out (docs/DESIGN.md, section 10), and the wrong one for a fault that passes. The program from 1.3 on starts over then, whatever is there (cmd_clear in fw/main/commands.c)
    const asks = async t => { await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); return `${await t.text('#ask h2')} ${await t.text('#ask p')} [${await t.text('#ask [value=yes]')}]`; };
    for (const fw of ['1.3.0', '1.4.0', '1.5.0']) {
      const a = frameOf(A, { fw, store: 'error' }, 3), t = await on([a]), fails = async on => { a.app.info.store = on ? 'error' : 'ok'; await t.tab('photos'); await t.tab('frame'); await t.wait(re => new RegExp(re).test(document.querySelector('#status-text').textContent), on ? 'photos cannot be read' : '3 photos', 9000); await t.close(); };
      // A write that has failed: the program still counts its photos, and does not know whether they are there (`suspect` in fw/main/store_core.h)
      if (fw === '1.5.0') a.app.twist = (q, x) => (q.type !== INFO ? x : [0, ...Buffer.from(JSON.stringify({ ...JSON.parse(Buffer.from(x.slice(1))), photos: a.app.photos.length, slots: 404, free: 404 - a.app.photos.length }))]);
      await t.connect(); await t.tab('frame'); let n = await t.message(/cannot be read at the moment/); check(await t.page.isEnabled('#clear'), `${fw}: the last way out is offered: ${n}`);
      check(/cannot be read at the moment\. Nothing is deleted because of that.* Unplug the frame, wait a minute, plug it in again and press its button once\. .*another day\. Only if that does not help either: "Delete all" .*erased then, and you have to send your photos again\./.test(n), 'and named last, after what costs nothing');
      const q = await asks(t); check(/^Start over with an empty frame\? The photo memory of .* cannot be read at the moment\. That may pass, and then all photos are there again\. .*unplug the frame, wait a minute, plug it in again and press its button.*another day.* If you go on here, everything in its photo memory is erased, and you have to send your photos again\. .*\[Delete all\]$/.test(q), 'the question: ' + q);
      await t.page.click('#ask [value=no]'); await t.quiet(300); check(!count(a, CLEAR), 'no means no'); await t.close();
      // It passes while the question is open, or the frame begins to draw: a yes to the question as it was does not count any more
      await asks(t); a.app.info.store = 'ok'; await t.yes(); n = await t.message(/Nothing was deleted/); check(!count(a, CLEAR) && a.app.photos.length === 3 && /^The frame can read its photos again\. Nothing was deleted\.$/.test(n), 'it can read them again before the yes: ' + n); await fails(true);
      await asks(t); a.app.info.busy = true; await t.yes(); n = await t.message(/Nothing was deleted/); check(!count(a, CLEAR) && /^The frame is drawing just now\. Nothing was deleted\. Please try again in a minute\./.test(n), 'it draws when the yes comes: ' + n); a.app.info.busy = false; await fails(true);
      a.app.twist = (q, x) => x; await fails(true); await asks(t); await t.yes(); n = await t.message(/still erasing/); check(count(a, CLEAR) === 1 && !a.app.photos.length && a.app.info.store === 'ok' && !/no picture is left|cannot be read/.test(n), 'a yes: the frame starts over: ' + n);
      await t.add('one'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'and takes photos again: ' + await t.notice()); await t.browser.close();
    }
  },
  async 'S7 Delete all is no way out while the frame draws, where it would refuse, or as long as nobody knows its settings'(on) {
    const states = { 'it draws': { busy: true, pending: 2 }, 'it is in safe mode': { safe_mode: true, crashes: 4 }, 'its new version is on trial': { update: 'trial' }, 'nobody knows its settings': { settings_ok: false } };
    for (const fw of ['1.5.0', '1.2.0']) {
      const a = frameOf(A, { fw }, 3), t = await on([a], { fast: 8 }), fine = { ...a.app.info }, now = async (more, re) => { Object.assign(a.app.info, fine, more); for (let n = count(a, INFO); count(a, INFO) < n + 2;) await t.page.waitForTimeout(50); await t.wait(re => new RegExp(re).test(document.querySelector('#status-text').textContent), re, 9000); return t.page.isEnabled('#clear'); }; await t.connect(); await t.tab('frame');
      check(await now({ store: 'error' }, 'photos cannot be read') === (fw !== '1.2.0'), `${fw}: ${fw === '1.2.0' ? 'refuses it, so it is not offered, and not spoken of: ' : 'offered: '}${await t.notice()}`); if (fw === '1.2.0') { check(!/Delete all/.test(await t.notice()), 'nothing is promised'); continue; }
      for (const [what, more] of Object.entries(states)) check(!await now({ store: 'error', ...more }, 'cannot be read|safe mode'), `${what}: not offered: ${await t.notice()}`); check(await now({ store: 'error' }, 'photos cannot be read'), 'offered again'); check(await now({}, '3 photos') && !await t.page.isVisible('#notice'), 'and when it has passed, all is as before');
    }
  },
  async 'S9 the photo memory fails between two questions: that is said once, and not any more when it has passed'(on) {
    const a = frameOf(A, {}, 3), t = await on([a]); await t.connect(); await t.quiet(); a.app.lose = q => { if (q.type === 0x20) a.app.info.store = 'error'; return false; }; await t.tab('frame'); let n = await t.message(/cannot be read at the moment/); check(/cannot be read at the moment/.test(n), 'the list is refused: ' + n);
    n = await t.message(/"Delete all"/, 9000); check(/"Delete all"/.test(n) && n.split('cannot be read at the moment').length === 2 && await t.isBad(), 'and then the frame says so itself: ' + n);
    a.app.lose = () => false; a.app.info.store = 'ok'; await t.wait(() => document.querySelectorAll('#gallery .item').length === 3, null, 9000); check(!await t.page.isVisible('#notice'), 'it can read them again, and nothing is left to say: ' + await t.notice());
  },
  async 'S7 what was deleted stays on the screen until the next drawing'(on) {
    const a = frameOf(A, {}, 2), t = await on([a]); a.app.draw(1); a.app.holds = true; await t.connect(); await t.tab('frame'); await t.page.waitForSelector('#gallery .item.showing'); await t.page.click('#gallery .item.showing .danger'); await t.page.waitForSelector('#ask[open]'); check(/screen.* when the next picture is drawn/.test(await t.text('#ask p')), 'the question: ' + await t.text('#ask p'));
    await t.yes(); await t.wait(() => document.querySelectorAll('#gallery .item').length === 1); check(/being replaced on the screen/.test(await told(t)), 'after deleting it: ' + await told(t)); a.app.info.busy = false; a.app.info.stuck = 3;
    await t.wait(() => /may still be on the screen/.test(document.querySelector('#notes')?.textContent ?? ''), null, 8000); check(/Show next photo/.test(await told(t)) && await t.page.isEnabled('#show-next'), 'when the drawing failed: ' + await told(t));
    a.app.holds = false; await t.page.click('#show-next'); await t.wait(() => !/deleted photo/.test(document.querySelector('#notes').textContent), null, 8000); check(true, 'gone after the next one');
  },
  async 'every version of our software: send, look, delete'(on) {
    for (const fw of ['1.0.0', '1.1.0']) { const a = frameOf(A, { fw }), t = await on([a]); await t.page.click('#connect'); await t.choose(); const n = await t.message(/very old/, 20000); check(/very old version of Shoebox/.test(n) && /open install\.html/.test(n) && !a.app.changes && await t.text('#status-text') === 'Not connected', `${fw}: ${n}`); await t.browser.close(); }
    for (const fw of ['1.2.0', '1.3.0', '1.4.0', '1.5.0']) {
      const a = frameOf(A, { fw }), t = await on([a]); await t.connect(); await t.add('one', 'two', 'three'); await t.page.click('#send'); let s = await t.message(/3 photos/, 20000); check(/3 photos sent and checked/.test(s) && !await t.isBad() && a.app.photos.length === 3, `${fw}: ${s}`);
      await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 3); await t.page.click('#gallery .item:last-child .danger'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.wait(() => document.querySelectorAll('#gallery .item').length === 2); await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); s = await t.text('#ask p'); await t.yes(); s += ' -> ' + await t.message(/out of the list|erased/); check(!a.app.photos.length && !/All photos are deleted/.test(s) && !await t.isBad(), s); await t.browser.close();
    }
  },
};
await run(TESTS, 'PAGE AND FRAMES WITH PROBLEMS: PASSED');
