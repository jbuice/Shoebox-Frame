// SPDX-License-Identifier: MIT
// The page and a frame that has a problem, is slow, or cannot say what became of a photo (third review, S6 to S9): trouble.mjs [name...]
import { check, log } from './common.mjs';
import { A, B, bin, frameOf, run } from './frames.mjs';
import { SimFrame, installed, ourImage } from '../helpers/frame.mjs';
import { stockImage } from '../helpers/sim.mjs';
const BEGIN = 0x10, END = 0x12, CLEAR = 0x32, INFO = 1, count = (f, type) => f.app.log.filter(x => x === type).length;
/** Everything that the page says about the frame: the message on top, and what stands on the page "On the frame". */
const told = t => t.page.evaluate(() => ['#notice:not([hidden]) span', '#complaints', '#notes'].map(s => document.querySelector(s)?.textContent || '').join(' ').trim());
const message = async (t, re, ms = 6000) => { await t.wait(s => { const n = document.querySelector('#notice'); return !n.hidden && new RegExp(s).test(n.textContent); }, re.source, ms).catch(() => {}); return await t.page.isVisible('#notice') ? t.notice() : ''; };
const isBad = t => t.page.$eval('#notice', n => !n.hidden && n.classList.contains('bad'));
const PROBLEMS = {
  'its settings cannot be read': [{ settings_ok: false }, /settings of the frame cannot be read/], 'two photos cannot be read': [{ unreadable: 2 }, /cannot read 2 photos/], 'the notes of a photo cannot be read': [{ damaged: 1 }, /cannot read 1 photo/],
  'its screen hangs': [{ stuck: 3 }, /screen of the frame has not answered/], 'the last drawing failed': [{ panel: { ever: true, ok: false } }, /did not finish its last picture/], 'it has crashed': [{ crashes: 2 }, /started again by itself/],
  'its button does not wake it': [{ sleep: { wakes: 3, arm_fails: 1 } }, /switch on its button/], 'its battery was empty': [{ battery_locked: true }, /nearly empty/] };

/** Update a frame that has our software and three photos, once for each entry. says: what it answers after that; photos: how many are left; tells: what the page has to say. */
async function updates(on, list) {
  const a = new SimFrame(A, ourImage(A)); for (let i = 1; i < 4; i++) a.app.addPhoto(i); const t = await on([a]); await t.connect(); await t.software();
  for (const [what, { says, photos = 3, tells }] of Object.entries(list)) {
    a.says = undefined; a.after = null; await t.page.click('#sw-check'); await t.page.waitForSelector('#sw-ours:not([hidden])', { timeout: 30000 });
    a.says = says; a.after = app => { app.photos.length = photos; }; await t.close(); await t.page.click('#sw-update'); await t.wait(() => !document.querySelector('#sw-progress').hidden); await t.busy(); await t.wait(() => !document.querySelector('#notice').hidden && document.querySelector('#notice span').textContent);
    const n = await t.notice(); check(!/Updated|still on the frame/.test(n), `${what}: neither "Updated" nor a promise about photos: ${n}`); check(tells.every(re => re.test(n)) && await isBad(t), 'the problem is told, and marked as one');
    a.app.photos = []; for (let i = 1; i < 4; i++) a.app.addPhoto(i);
  }
}
const connected = t => t.wait(() => /photo/.test(document.querySelector('#status-text').textContent), null, 8000);
/** One photo is sent, it arrives, and the cable is pulled before anybody hears of it. It is plugged in again, `then` something happens, and "Send" is clicked again.
 *  -> how many copies of it are on the frame */
async function unheard(t, a, what, then = () => {}) {
  const n = a.app.photos.length; await t.add(what); a.app.lose = (q, when) => when === 'out' && q.type === END; a.app.then = q => { if (q.type === END) t.ctl.unplug(0); }; await t.page.click('#send'); await t.wait(() => document.querySelector('#queue .item:last-child .state.bad')); a.app.lose = () => false; a.app.then = () => {};
  check(a.app.photos.length === n + 1, `${what}: stored, but no answer came: ` + (await t.cards()).at(-1).text); a.app.up = null; await t.ctl.plug(0); await connected(t); await t.close(); await t.quiet(300); await then();
  await t.page.waitForSelector('#send:not([disabled])'); await t.page.click('#send'); await t.quiet(); return a.app.photos.length - n;
}

const TESTS = {
  async 'S9 after an update the frame cannot read its photos'(on) {
    await updates(on, { 'photos and settings cannot be read': { says: { store: 'error', settings_ok: false }, tells: [/photo memory of the frame cannot be read/, /settings/] }, 'the list of photos is lost': { says: { store: 'error', lost: true }, tells: [/list of photos on the frame is damaged/, /Delete all/] } });
  },
  async 'S9 after an update something else is wrong'(on) {
    await updates(on, { 'photos set aside, and the screen hangs': { says: { unreadable: 1, stuck: 3 }, tells: [/cannot read 1 photo/, /screen/] }, 'fewer photos than before': { says: {}, photos: 2, tells: [/lists 2 photos, but it was 3 before/] } });
  },
  async 'S9 whatever is done, a problem of the frame is told with it'(on) {
    const a = frameOf(A, {}, 4), t = await on([a]), healthy = { ...a.app.info }; await t.connect(); let k = 0;
    const DO = {      // each with what the page says when it has worked
      sent: [/photo was sent/, async () => { await t.add('photo ' + ++k); await t.page.click('#send'); }], saved: [/Saved/, async () => { await t.tab('settings'); await t.page.fill('[name=name]', 'Kitchen ' + ++k); await t.page.click('#settings [type=submit]'); }],
      shown: [/20 seconds/, async () => { await t.tab('photos'); await t.tab('frame'); await t.page.waitForSelector('#gallery .item'); await t.page.click('#gallery .item:not(.showing) .row button:not([disabled])'); }],
      'info page': [/20 seconds/, async () => { await t.tab('settings'); await t.page.click('#show-info'); }] };
    for (const [what, [says, tells]] of Object.entries(PROBLEMS)) for (const [done, [good, act]] of Object.entries(DO)) {
      if (says.settings_ok === false && done !== 'sent' && done !== 'shown') continue;                       // not offered then
      Object.assign(a.app.info, healthy, { shown: a.app.info.shown, name: a.app.info.name }); await t.page.waitForTimeout(20); Object.assign(a.app.info, says); if (says.panel) a.app.holds = true; await t.close(); await act();
      await message(t, good); const n = await t.notice(); check(good.test(n) && !/sent and checked/.test(n) && tells.test(n) && await isBad(t), `${what}, ${done}: ${n}`); a.app.holds = false; a.app.finish();
    }
  },
  async 'S9 a problem that begins while photos are sent or deleted'(on) {
    const a = frameOf(A, {}, 3), t = await on([a]); await t.connect(); await t.add('one', 'two'); let n = 0;
    a.app.then = q => { if (q.type === END && ++n === 2) a.app.info.store = 'error'; }; await t.page.click('#send'); await message(t, /./); await t.quiet(); let said = await t.notice();
    check(!/sent and checked/.test(said) && /cannot be read/.test(said) && await isBad(t), 'the photo memory fails right after the last photo: ' + said); check(a.app.photos.length === 5, 'both are stored');
    a.app.then = () => {}; a.app.info.store = 'ok'; await t.tab('photos'); await t.tab('frame'); await t.wait(() => /5 photos/.test(document.querySelector('#status-text').textContent), null, 8000); await t.close(); a.app.then = q => { if (q.type === CLEAR) a.app.info.store = 'error'; };
    await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); await t.yes(); said = await message(t, /cannot be read/); check(!/erased/i.test(said) && /cannot be read/.test(said) && await isBad(t), 'and right after "Delete all": ' + said);
  },
  async 'S9 what was said about the connection ends with the next one'(on) {
    const a = frameOf(A, {}, 2), healthy = { ...a.app.info }, t = await on([a]), out = async () => { await t.ctl.unplug(0); await t.wait(() => /Not connected/.test(document.querySelector('#status-text').textContent)); }, back = async () => { await t.ctl.plug(0); await connected(t); await t.quiet(300); return await t.page.isVisible('#notice') ? t.notice() : ''; }; await t.connect();
    await out(); check(/was disconnected/.test(await t.notice()), 'the cable is out: ' + await t.notice()); let n = await back(); check(!/disconnected/.test(n), `and in again, the frame is connected: ${n || 'no message'}`);
    a.app.info.interval = 17; await message(t, /cannot be right.* If this message stays/, 9000); await out(); Object.assign(a.app.info, healthy); n = await back(); check(!/cannot be right/.test(n), `an answer made no sense, and after connecting it again all is well: ${n || 'no message'}`);
    // What was done stays, and what the frame complains about comes with it
    await t.add('one', 'two'); let k = 0; a.app.then = q => { if (q.type === BEGIN && ++k === 2) t.ctl.unplug(0); }; await t.page.click('#send'); n = await message(t, /1 photo .*disconnected/); check(/1 photo .*disconnected/.test(n) && await isBad(t), 'cable out after the first of two photos: ' + n); a.app.then = () => {}; a.app.info.settings_ok = false;
    n = await back(); check(/1 photo sent/.test(n) && !/disconnected/.test(n) && /settings of the frame cannot be read/.test(n) && await isBad(t), 'in again: ' + n);
  },
  async 'S9 the frame does not answer for a while, then it does again'(on) {
    const a = frameOf(A, {}, 2), t = await on([a]); await t.connect(); await t.tab('settings'); await t.quiet(); a.app.lose = () => true; await t.page.click('#show-info');
    let n = await message(t, /Unplug it/, 12000); check(/does not answer\. Unplug it/.test(n), 'no answer: ' + n); a.app.lose = () => false; n = await message(t, /for a moment/, 9000);
    check(/did not answer for a moment/.test(n) && !/Unplug it/.test(n) && await isBad(t), 'it answers again, on the same connection: ' + n); check(/2 photos/.test(await t.page.textContent('#status-text')), 'and it is still connected');
    // The frame has started in safe mode, and the page asks for something before it knows: in the words of the page, not of the program
    await t.close(); a.app.info.safe_mode = true; await t.page.click('#show-info'); n = await message(t, /safe mode/); check(/started in safe mode/.test(n) && !/only info/.test(n), 'safe mode: ' + n);
    await t.wait(() => /safe mode/.test(document.querySelector('#status-text').textContent), null, 8000); n = await t.notice(); check(n.split('started in safe mode').length === 2 && !/only info/.test(n), 'said once: ' + n);
  },
  async 'S8 a change that ends with a flash error may have happened: the page shows what is on the frame'(on) {
    const a = frameOf(A, {}, 3), t = await on([a]), titles = () => t.page.$$eval('#gallery .name', l => l.map(x => x.textContent).join()); await t.connect(); await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 3);
    check(await titles() === 'photo 1,photo 2,photo 3', 'three photos'); a.app.half = [0x31]; await t.page.click('#gallery .item:first-child button[title=Later]'); let n = await message(t, /could not write/);
    check(/could not write to its memory/.test(n) && await isBad(t), 'a new order: ' + n); await t.wait(() => [...document.querySelectorAll('#gallery .name')].map(x => x.textContent).join() === 'photo 2,photo 1,photo 3').catch(() => {}); check(await titles() === 'photo 2,photo 1,photo 3', 'the order that the frame has now: ' + await titles());
    await t.close(); a.app.half = [0x30]; await t.page.click('#gallery .item:first-child button.danger'); await t.yes(); n = await message(t, /could not write/); check(/look at the photos before trying again/.test(n), 'a deletion: ' + n);
    await t.wait(() => document.querySelectorAll('#gallery .item').length === 2).catch(() => {}); check(await titles() === 'photo 1,photo 3', 'and the photo is gone from the page, too: ' + await titles());
  },
  async 'S9 how an update ended is told when the frame comes back late'(on) {
    const a = new SimFrame(A, ourImage(A)); for (let i = 1; i < 4; i++) a.app.addPhoto(i); const t = await on([a], { granted: [0] }); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), A); await t.page.click('#connect'); await connected(t); await t.software();
    for (const [what, says, tells] of [['with the new version', undefined, /^Updated\. The frame lists 3 photos, as before\./], ['with the old one', { build: '0123456ab' }, /went back to the software it had before/]]) {
      a.says = undefined; a.after = null; await t.page.click('#sw-check'); await t.page.waitForSelector('#sw-ours:not([hidden])', { timeout: 30000 }); await t.close(); a.says = says; a.after = () => { a.after = null; setTimeout(() => t.ctl.unplug(0), 20); };
      await t.page.click('#sw-update'); let n = await message(t, /not been seen again/, 60000); check(/not certain/.test(n), 'the cable came out when the frame started: ' + n); await t.ctl.plug(0); await connected(t); n = await message(t, tells, 8000); check(tells.test(n), `plugged in again, ${what}: ${n || 'no message'}`);
    }
  },
  async 'S9 how an update ended is told when its check took long'(on) {
    const a = new SimFrame(A, ourImage(A)); for (let i = 1; i < 4; i++) a.app.addPhoto(i); const t = await on([a]); await t.connect(); await t.software(); await t.page.click('#sw-check'); await t.page.waitForSelector('#sw-ours:not([hidden])', { timeout: 30000 }); await t.close();
    a.says = { update: 'trial' }; await t.page.click('#sw-update'); let n = await message(t, /not finished checking/, 60000); check(/not certain/.test(n), 'still checking: ' + n); a.app.info.update = 'confirmed'; n = await message(t, /Updated/, 12000); check(/^Updated\. The frame lists 3 photos, as before\.$/.test(n), 'the check has ended: ' + n);
  },
  async 'S9 two frames are updated, and how the first one ended is told when it is back'(on) {
    for (const [what, job] of [['looked at', async () => {}], ['updated, too', async t => { await t.page.click('#sw-update'); await message(t, /^Updated/, 60000); }]]) {
      const [a, b] = [A, B].map(m => new SimFrame(m, ourImage(m))); for (let i = 0; i < 10; i++) { a.app.addPhoto(i); if (i < 3) b.app.addPhoto(i); } const t = await on([a, b], { present: [0] }); await t.connect(0); await t.ours();
      a.after = app => { app.photos.length = 3; a.after = null; setTimeout(() => t.ctl.unplug(0), 20); }; await t.page.click('#sw-update'); await message(t, /not been seen again/, 60000); await t.close(); await t.ctl.plug(1); await t.connect(1); await t.ours(); await job(t); await t.ctl.unplug(1); await t.page.waitForTimeout(300); await t.close();
      await t.ctl.plug(0); await connected(t); const n = await message(t, /frame lists/, 8000); check(/lists 3 photos, but it was 10 before/.test(n) && await isBad(t), `the cable came out when the first one started. Meanwhile another one with 3 photos was ${what}: ${n || 'nothing is said'}`); await t.browser.close();
    }
  },
  async 'S9 "Please try again" ends when that has worked'(on) {
    const a = frameOf(A, {}, 3), t = await on([a]); await t.connect(); await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 3); await t.quiet();
    for (const [what, act] of [['"Show next photo"', () => t.page.click('#show-next')], ['another order', () => t.page.click('#gallery .item:first-child button[title=Later]')], ['the page "On the frame"', async () => { await t.tab('photos'); await t.tab('frame'); }]]) {
      a.app.lose = () => true; await act(); await message(t, /does not answer/, 40000); a.app.lose = () => false; let n = await message(t, /try again/, 9000); check(/for a moment\. Please try again\.$/.test(n), `${what}, and the frame does not answer for a while: ${n}`);
      await t.quiet(); await act(); await t.quiet(); n = await t.notice(); check(!/try again/.test(n), 'tried again, and it has worked: ' + (n || 'no message'));
    }
  },
  async 'S9 the list is cleared while a slow frame is asked'(on) {
    const a = frameOf(A), t = await on([a]); await t.connect();
    for (const [what, sel] of [['"Clear list"', '#clear-queue'], ['"Remove"', '#queue .item .row button:last-child']]) {
      await t.add('one ' + what); a.app.slow = q => (q.type === INFO ? 350 : 20); const n = a.app.photos.length; await t.page.evaluate(async s => { document.querySelector('#send').click(); await new Promise(r => setTimeout(r, 40)); document.querySelector(s)?.click(); }, sel); await t.quiet(1000); a.app.slow = () => 0;
      const c = await t.cards(), ok = c.filter(x => x.ok).length; check(a.app.photos.length - n === ok, `${what}: what is stored on the frame (${a.app.photos.length - n}) is what is marked as sent in the list (${ok}): ` + await t.notice()); await t.page.click('#clear-queue');
    }
    // clicked all the time, whatever the page is waiting for: once a photo is out of the list, it is not sent
    await t.add('a', 'b', 'c'); a.app.slow = () => 25; await t.page.click('#send'); let begun = -1; for (let i = 0; i < 400 && begun < 0; i++) { if (!await t.page.evaluate(() => { document.querySelector('#clear-queue').click(); return document.querySelectorAll('#queue canvas').length; })) begun = count(a, BEGIN); await t.page.waitForTimeout(10); }
    await t.quiet(); check(begun >= 0 && count(a, BEGIN) === begun, `nothing is sent after the list was cleared (${begun}, ${count(a, BEGIN)})`);
  },
  async 'S9 two quick clicks on "Send"'(on) {
    const a = frameOf(A), t = await on([a]); await t.connect(); await t.add('one'); a.app.slow = q => (q.type === INFO ? 170 : 5);
    await t.page.evaluate(async () => { const s = document.querySelector('#send'); for (const ms of [25, 60, 200, 0]) { s.click(); await new Promise(r => setTimeout(r, ms)); } }); await t.quiet(); check(count(a, BEGIN) === 1 && a.app.photos.length === 1, `begun once (${count(a, BEGIN)}), stored once (${a.app.photos.length}): ` + await t.notice());
  },
  async 'S9 the frame is changed while it is asked'(on) {
    const a = frameOf(A), b = frameOf(B, { name: 'Ben' }), t = await on([a, b], { granted: [0, 1], present: [0] }); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), [A, B].join()); await t.page.click('#connect'); await connected(t); await t.add('one', 'two');
    for (const [what, slow, ms] of [['before the first photo', q => (q.type === INFO ? 600 : 5), 100], ['in the middle of a photo', q => (q.type === 0x11 ? 100 : 5), 250]]) {
      a.app.slow = slow; await t.page.click('#send'); await t.page.waitForTimeout(ms); await t.ctl.unplug(0); await t.ctl.plug(1); await t.wait(() => /Ben/.test(document.querySelector('#status-text').textContent)); await t.quiet(1000);
      check(!b.app.photos.length && !count(b, BEGIN) && !(await t.cards()).some(c => c.ok), `${what}: nothing goes to the frame that is there now, nothing is marked as sent: ` + await t.notice()); await t.ctl.unplug(1); a.app.slow = () => 0; await t.ctl.plug(0); await t.wait(() => /Frame/.test(document.querySelector('#status-text').textContent)); await t.close();
    }
    await t.page.click('#send'); await t.page.waitForSelector('#queue .item:last-child .state.ok'); check(a.app.photos.length === 2, 'and the first one gets them afterwards, each once');
  },
  async 'S9 a frame whose information cannot be right is not used'(on) {
    const a = frameOf(A), t = await on([a]), healthy = { ...a.app.info };
    for (const [what, says] of [['version 1.2.0 that says nothing about its photo memory', { fw: '1.2.0', store: undefined, update: undefined }], ['a time that nobody can choose', { interval: 17 }], ['more photos than places', { slots: 10 }]]) {
      a.app.info = { ...healthy, ...says }; a.app.changes = 0; await t.page.click('#connect'); await t.choose(); const n = await message(t, /cannot be right/); check(/cannot be right/.test(n) && await t.text('#status-text') === 'Not connected' && a.app.changes === 0, `${what}: ${n || 'it is used: ' + await t.text('#status-text')}`); await t.close();
    }
    a.app.info = { ...healthy }; await t.connect(); await t.add('one'); a.app.info.build = '0123456ab'; await t.page.click('#send'); const n = await message(t, /cannot be right/); check(/another build/.test(n) && !count(a, BEGIN) && await t.text('#status-text') === 'Not connected', 'another program in the middle of a connection: ' + n);
  },
  async 'S9 a photo counts before there is room for it'(on) {
    const a = frameOf(A), t = await on([a]); await t.connect(); await t.page.evaluate(() => { const real = Object.getOwnPropertyDescriptor(Blob.prototype, 'size').get; Object.defineProperty(Blob.prototype, 'size', { get() { return this instanceof File ? real.call(this) : 700e6; } }); });      // as if every photo in the list took 700 MB
    await t.add('one'); await t.page.setInputFiles('#files', ['face.png', 'plain.png'].map(f => new URL('../fixtures/' + f, import.meta.url).pathname)); await t.wait(() => !/Opening/.test(document.querySelector('#queue').textContent + document.querySelector('#send-text').textContent));
    const kept = await t.page.locator('#queue canvas').count(); check(kept * 700e6 <= 1.2e9, `what is kept stays below the limit of 1.2 GB (${kept * 0.7} GB)`); check((await t.cards()).length === 3 && /no room .* 2 photos/.test(await t.notice()), 'nothing is left out without a word: ' + await t.notice());
    await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'the photo that was there first is not lost');
  },
  async 'S8 nobody has heard that a photo arrived'(on) {
    const a = frameOf(A), t = await on([a], { granted: [0] }), again = async () => { await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); await connected(t); }; await t.connect();
    let n = await unheard(t, a, 'plugged in again'); check(n === 1, `once on the frame (${n}): ` + await t.notice());
    n = await unheard(t, a, 'taken out of the list and added again', async () => { await t.page.click('#queue .item:last-child .row button:last-child'); await t.add('taken out of the list and added again'); }); check(n === 1, `once on the frame (${n}): ` + await t.notice());
    n = await unheard(t, a, 'another title', async () => { await t.page.click('#queue .item:last-child .pic'); await t.page.fill('#title', 'Our new title'); await t.page.click('#done'); }); check(n === 1, `once on the frame (${n}): ` + await t.notice()); const title = /title there stays/.test(await t.notice());
    n = await unheard(t, a, 'the page was opened again', async () => { await again(); await t.add('the page was opened again'); }); check(n === 1 && (await t.cards()).every(c => c.ok), `once on the frame (${n}), and marked as sent: ` + await t.notice()); check(title && !/title/.test(await t.notice()), 'the page has said that the changed title is not on the frame');
  },
  async 'S8 the notes of the photo cannot be read when the frame is asked'(on) {
    const a = frameOf(A, { fw: '1.2.0' }), t = await on([a]); await t.connect(); let n = await unheard(t, a, 'one', async () => { a.app.photos[0].headless = true; }); let said = await t.notice();
    check(n === 1, `the frame says "no upload running", and that proves nothing: not sent a second time (${n}): ${said}`); check(/cannot say/.test(said) && await isBad(t), 'the page says that nobody knows');
    await t.add('two'); await t.page.click('#send'); await t.quiet(); check(a.app.photos.length === 1 && (await t.cards()).every(c => !c.ok), 'nor another one meanwhile, because it could be that one as well');
    a.app.photos[0].headless = false; await t.close(); await t.page.click('#send'); await t.wait(() => document.querySelectorAll('#queue .state.ok').length === 2); check(a.app.photos.length === 2, 'and when they can be read again, both are there once: ' + await message(t, /sent/));
  },
  async 'S8 asking for a photo stores nothing'(on) {
    // All of it is in the frame's working memory, only the end never came. To the frame the question looks just like that end.
    const a = frameOf(A), t = await on([a]); await t.connect(); await t.add('one'); a.app.lose = (q, when) => when === 'in' && q.type === END && (t.ctl.unplug(0), true); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.bad'); a.app.lose = () => false;
    check(a.app.up?.got === 30000 && !a.app.photos.length, 'the photo is complete there, but not stored: ' + (await t.cards())[0].text); await t.page.click('#queue .item .row button:last-child'); await t.add('two'); await t.ctl.plug(0); await connected(t); await t.close();
    await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); await t.quiet(); const there = a.app.photos.map(p => new TextDecoder().decode(Uint8Array.from(p.title))); check(there.join() === 'two', `it was taken out of the list, another one was sent. On the frame: ${there}. ` + await t.notice());
  },
  async 'S8 a photo without notes is on the frame: it could be any one'(on) {
    // Both frames get the same photo. Then the first one cannot tell any more which one it has.
    const a = frameOf(A), b = frameOf(B), t = await on([a, b], { present: [0] }); await t.connect(); await t.add('one'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); await t.quiet();
    await t.ctl.unplug(0); await t.ctl.plug(1); await t.connect(1); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); await t.quiet(); check(b.app.photos.length === 1, 'sent to both');
    a.app.photos[0].headless = true; await t.ctl.unplug(1); await t.ctl.pick(0); await t.ctl.plug(0); await connected(t); await t.close(); await t.page.click('#send'); const said = await message(t, /cannot say/); check(a.app.photos.length === 1 && await isBad(t), 'connected again, the first one gets no second copy: ' + said);
    // What the page says there leads out of it
    await t.tab('frame'); await t.page.waitForSelector('#gallery .state.bad'); check(true, 'the page shows which one it is: ' + await t.page.textContent('#gallery .state.bad')); await t.page.click('#gallery .danger'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.wait(() => !document.querySelector('#gallery .item'));
    await t.tab('photos'); await t.close(); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'then it is sent, and is there once: ' + await message(t, /sent/));
  },
  async 'S8 what is marked as sent is on the frame, whatever was done with it'(on) {
    const copy = stockImage({ mac: A }), a = installed(A, copy), t = await on([a]), { page } = t, marked = async () => (await t.cards()).filter(c => c.ok).map(c => c.name).join() || 'none', send = async () => { await t.tab('photos'); await t.close(); await page.click('#send'); await message(t, /2 photos sent/, 20000); check(await marked() === 'tree,house', 'marked as sent: ' + await marked()); }; await t.connect(); await t.add('tree', 'house'); await send();
    await t.back(copy); await message(t, /original software again/, 90000); check(await marked() === 'none' && !/were sent/.test(await t.text('#send-text')), 'it has its original software again, which has none of them. Marked as sent: ' + await marked());
    a.after = app => { app.photos = []; app.id = 0; a.after = null; }; await t.look(); await page.setInputFiles('#sw-have', bin('copy.bin', copy)); await t.ready(); await page.click('#sw-install'); await page.waitForSelector('#ask[open]'); await t.yes(); await message(t, /Installed/, 60000); await send();
    await t.ours(); a.after = app => { app.photos.pop(); a.after = null; }; await page.click('#sw-update'); const n = await message(t, /2 before/, 60000); check(/lists 1 photo, but it was 2 before/.test(n) && await marked() === 'tree', `after an update: ${n} Marked as sent: ${await marked()}`);
    await t.ctl.unplug(0); a.app.photos = []; a.app.id = 0; a.app.addPhoto(1); a.app.addPhoto(2); await t.ctl.plug(0); await connected(t); await t.quiet(300); check(await marked() === 'none', 'another computer has replaced them, and the numbers are the same again. Marked as sent: ' + await marked());
  },
  async 'S8 a photo that is on the frame, but cannot be read there now'(on) {
    const a = frameOf(A), t = await on([a]); await t.connect(); await t.add('one'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); await t.quiet(); a.app.photos[0].dead = true; await t.page.click('#clear-queue'); await t.ctl.unplug(0); await t.ctl.plug(0); await connected(t); await t.close();
    await t.add('one'); await t.page.click('#send'); await t.quiet(); check(a.app.photos.length === 1, `it is not stored beside the damaged one (${a.app.photos.length}): ` + await t.notice()); check(/damaged there/.test(await t.notice()) && await isBad(t), 'and the page says what to do: ' + (await t.cards())[0].text);
    a.app.photos[0].dead = false; await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'when it can be read again, it is there, once: ' + await t.notice());
  },
  async 'S8 the answer is heard, and then the cable is pulled'(on) {
    const a = frameOf(A), t = await on([a]); await t.connect(); let n = 0; const first = q => { if (q.type === END && ++n === 1) { a.app.then = r => { if (r.type === 0x20) { a.app.photos[0].dead = true; t.ctl.unplug(0); } }; } };      // the first question is answered with "stored"; at the next request it is over, and the photo cannot be read any more
    const k = await unheard(t, a, 'one', () => { a.app.then = first; }); check(k === 1, 'the frame has said that it is there: ' + await t.notice());
    a.app.then = () => {}; if (!(await t.cards())[0].ok) { await t.ctl.plug(0); await connected(t); await t.close(); await t.page.click('#send'); await t.quiet(); } check(a.app.photos.length === 1, `the answer is not forgotten, it is not stored again (${a.app.photos.length}): ` + await t.notice());
  },
  async 'S8 the photo memory does not work when the frame is asked'(on) {
    for (const fw of ['1.1.0', '1.3.0']) {
      const a = frameOf(A, { fw }), t = await on([a]); await t.connect(); const mute = a.app.answer.bind(a.app); if (fw === '1.1.0') a.app.answer = q => (q.type === END && a.app.info.store === 'error' ? [7] : mute(q));      // "no upload running", because it knows of nothing
      // It fails with the first question after the click, not before: a page that knows of it does not offer "Send"
      const n = await unheard(t, a, 'version ' + fw, () => { a.app.lose = q => { if (q.type !== INFO) a.app.info.store = 'error'; return false; }; }); a.app.lose = () => false; check(n === 1 && !(await t.cards()).some(c => c.ok), 'nothing is concluded from that: ' + await t.notice());
      a.app.info.store = 'ok'; await t.wait(() => /1 photo/.test(document.querySelector('#status-text').textContent), null, 8000); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'when it works again: once on the frame: ' + await t.notice()); await t.browser.close();
    }
  },
  async 'S7 Delete all when the list is empty, but the memory is not'(on) {
    const a = frameOf(A, { foreign: 300 }), t = await on([a]); a.app.wipes = 300; a.app.up = { got: 30000 }; await t.connect(); await t.tab('frame'); check(await t.page.isEnabled('#clear'), 'Delete all is offered, for the old data of the original software'); let s = await told(t); check(/old data/.test(s) && !/no picture is left/.test(await t.text('#gallery')), 'it says why: ' + s);
    await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); s = await t.text('#ask p'); check(/list .* is empty, but .* old data/.test(s) && /screen stays until/.test(s), 'the question says what it does: ' + s); await t.yes(); s = await message(t, /./); check(count(a, CLEAR) === 1 && !/All photos are deleted/.test(s) && /still erasing .*300 to go/.test(s), 'not called erased before it is: ' + s); check(!a.app.up, 'an upload whose end never came is gone from its working memory');
    check(!/no picture is left/.test(await t.text('#gallery')), 'nor below'); await t.wait(() => /no picture is left/.test(document.querySelector('#gallery').textContent), null, 12000); check(!/old data|erasing/.test(await t.page.textContent('#notes')), 'only when the frame says so: ' + await t.text('#gallery'));
    await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); check(/says that no picture is left/.test(await t.text('#ask p')), 'it stays possible: ' + await t.text('#ask p')); await t.page.click('#ask [value=no]');
  },
  async 'S7 Delete all when the list of photos is lost'(on) {
    const a = frameOf(A, { store: 'error', lost: true }, 3), t = await on([a]); await t.ctl.pick(0); await t.page.click('#connect'); await t.choose(); await t.wait(() => /list of photos|cannot be read/.test(document.querySelector('#status-text').textContent)); await t.tab('frame'); check(await t.page.isEnabled('#clear'), 'the only way out is offered: ' + await t.notice());
    await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); check(/damaged and cannot be repaired/.test(await t.text('#ask p')), await t.text('#ask p')); await t.yes(); const n = await message(t, /erasing/); check(!a.app.info.lost && /still erasing/.test(n), 'the frame starts over: ' + n);
    await t.add('one'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'and takes photos again: ' + await t.notice());
  },
  async 'S7 what was deleted stays on the screen until the next drawing'(on) {
    const a = frameOf(A, {}, 2), t = await on([a]); a.app.draw(1); a.app.holds = true; await t.connect(); await t.tab('frame'); await t.page.waitForSelector('#gallery .item.showing'); await t.page.click('#gallery .item.showing .danger'); await t.page.waitForSelector('#ask[open]'); check(/screen.* when the next picture is drawn/.test(await t.text('#ask p')), 'the question: ' + await t.text('#ask p'));
    await t.yes(); await t.wait(() => document.querySelectorAll('#gallery .item').length === 1); check(/being replaced on the screen/.test(await told(t)), 'after deleting it: ' + await told(t)); a.app.info.busy = false; a.app.info.stuck = 3;
    await t.wait(() => /may still be on the screen/.test(document.querySelector('#notes')?.textContent ?? ''), null, 8000); check(/Show next photo/.test(await told(t)) && await t.page.isEnabled('#show-next'), 'when the drawing failed: ' + await told(t));
    a.app.holds = false; await t.page.click('#show-next'); await t.wait(() => !/deleted photo/.test(document.querySelector('#notes').textContent), null, 8000); check(true, 'gone after the next one');
  },
  async 'S6 the damaged note of an installation that was cut off'(on) {
    const image = stockImage({ mac: A }), f = new SimFrame(A, image), t = await on([f]); f.flash.b.fill(0x50, 0x4F000, 0x4F100); f.flash.b.fill(0x33, 0x360000, 0x360100);      // half a note, and the original software has changed its data since
    await t.look(); if (await t.page.locator('#sw-clear-note').count()) { check(await t.page.isVisible('#sw-clear-note') && !await t.page.isVisible('#sw-backup'), 'the way on is shown, the useless one is not: ' + await t.page.innerText('#sw-note')); await t.page.click('#sw-clear-note'); await t.busy(); log(await message(t, /note is gone/)); check(!await t.page.isVisible('#sw-note'), 'the note is gone'); }
    await t.page.click('#sw-backup'); await t.wait(() => !document.querySelector('#notice').hidden && /copy/i.test(document.querySelector('#notice span').textContent) && document.querySelector('#sw-progress').hidden); log(await t.notice()); check(await t.canInstall(), 'a new copy can be made and is accepted'); f.build = await t.page.evaluate(() => JSON.parse(document.querySelector('#fw-manifest').textContent).app.build);
    await t.close(); await t.page.click('#sw-install'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.wait(() => !document.querySelector('#notice').hidden && document.querySelector('#sw-progress').hidden && !/starting again/.test(document.querySelector('#sw-state').textContent)); check(f.running?.project === 'picpak_family', 'and the new software can be installed: ' + await t.notice());
  },
  async 'S9 a frame that could not be told to start'(on) {
    const f = new SimFrame(A, stockImage({ mac: A })), t = await on([f]); await t.look(); await t.page.evaluate(async () => { (await navigator.serial.getPorts())[0].setSignals = async () => { throw new DOMException('The device has been lost.', 'NetworkError'); }; });
    await t.page.click('#sw-leave'); const n = await message(t, /./); check(!/has started again/.test(n) && /still be waiting/.test(n) && await isBad(t), 'the page does not say that it has started: ' + n);
    await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); const m = await t.notice() + await t.left(); check(/last seen waiting/.test(m), 'and remembers it: ' + m);
  },
  async 'every version of our software: send, look, delete'(on) {
    for (const fw of ['1.0.0', '1.1.0', '1.2.0', '1.3.0']) {
      const a = frameOf(A, { fw }), t = await on([a]); await t.connect(); await t.add('one', 'two', 'three'); await t.page.click('#send'); let s = await message(t, /3 photos/, 20000); check(/3 photos sent and checked/.test(s) && !await isBad(t) && a.app.photos.length === 3, `${fw}: ${s}`);
      await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 3); await t.page.click('#gallery .item:last-child .danger'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.wait(() => document.querySelectorAll('#gallery .item').length === 2); await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); s = await t.text('#ask p'); await t.yes(); s += ' -> ' + await message(t, /out of the list|erased/); check(!a.app.photos.length && !/All photos are deleted/.test(s) && !await isBad(t), s); await t.browser.close();
    }
  },
};
await run(TESTS, 'PAGE AND FRAMES WITH PROBLEMS: PASSED');
