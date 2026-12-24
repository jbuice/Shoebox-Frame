// SPDX-License-Identifier: MIT
// The owner clicks something at a moment that nobody has thought of (second review of round 3): clicks.mjs [name...]
import { check, log } from './common.mjs';
import { A, B, bin, frameOf, run } from './frames.mjs';
import { SimFrame, installed, ourImage, plugIn } from '../helpers/frame.mjs';
import { look, record, start, stockImage } from '../helpers/sim.mjs';
const said = (t, re, ms = 60000) => t.wait(s => { const n = document.querySelector('#notice'); return !n.hidden && new RegExp(s).test(n.textContent); }, re.source, ms);
const open = (t, id) => t.page.evaluate(id => document.querySelector(id).open, id);
const question = t => t.page.evaluate(() => { const d = document.querySelector('#ask'); return d.open ? d.querySelector('h2').textContent : ''; });
const titles = f => f.app.photos.map(p => new TextDecoder().decode(Uint8Array.from(p.title)).slice(6)).join('');
/** Each time this frame is taken into its loader: was it drawing? */
const watch = f => { const real = f.signals.bind(f), l = []; f.signals = s => { const was = f.loader, busy = !!f.app?.info.busy; real(s); if (f.loader && !was) l.push(busy); }; return l; };

const TESTS = {
  async 'a frame that the browser knows is plugged in with its button held, and chosen at once'(on) {
    const f = new SimFrame(A, stockImage({ mac: A })), t = await on([f], { granted: [0], present: [] }); await t.software();
    for (const ms of [500, 3000]) {              // meanwhile the page tries by itself whether our software answers
      await t.page.click('#sw-check'); await t.page.waitForSelector('#help[open]'); f.loader = true; f.slip = []; await t.ctl.plug(0); await t.page.waitForTimeout(ms); await t.page.click('#help-go');
      await t.page.waitForSelector('#sw-stock:not([hidden])', { timeout: 30000 }); await t.busy(); check(f.loader && !await t.page.isVisible('#notice'), `chosen ${ms} ms after plugging in: the original software is recognised at the first try`);
      await t.page.click('#sw-leave'); await said(t, /Nothing was changed/); await t.close(); await t.ctl.unplug(0); await t.page.waitForTimeout(300);
    }
  },
  async 'two lists of frames at the same time'(on) {
    const f = new SimFrame(A, stockImage({ mac: A })), t = await on([f], { granted: [], present: [0] }), { page } = t;
    await page.click('#connect'); await t.choose(); await said(t, /does not answer/, 15000); await t.close();
    await page.click('#connect'); await page.waitForTimeout(1000); await t.software(); await page.click('#sw-check'); await page.waitForSelector('#help[open], #sw-stock:not([hidden])', { timeout: 40000 }); if (await open(t, '#help')) await page.click('#help-go');
    await page.waitForSelector('#sw-stock:not([hidden])', { timeout: 40000 }); await t.busy(); check(!await open(t, '#help'), '"Connect frame" still tries, and "Check the frame" is clicked: it is recognised, and no list stays open'); await page.click('#sw-leave'); await said(t, /Nothing was changed/);
    for (const n of [1, 2]) { await t.close(); await page.waitForTimeout(500); await page.click('#sw-check'); await page.waitForSelector('#help[open], #sw-stock:not([hidden])', { timeout: 20000 }); if (await open(t, '#help')) await page.click('#help-cancel'); else { await t.busy(); await page.click('#sw-leave'); await said(t, /Nothing was changed/); } check(true, `the button still works, click ${n}`); }
  },
  async 'going back when nothing has to be written'(on) {
    const image = stockImage({ mac: A }), f = new SimFrame(A, Buffer.from(image)), t = await on([f]), { page } = t; await t.look(); const boots = f.boots;
    await page.evaluate(() => document.querySelectorAll('details').forEach(d => { d.open = true; })); await page.setInputFiles('#sw-restore', bin('copy.bin', image)); await page.waitForSelector('#ask[open]', { timeout: 60000 }); await t.yes(); await said(t, /original software again/); await t.busy(); await page.waitForTimeout(500);
    check(!f.touched && !f.loader && f.boots > boots, 'the frame has started again: ' + await t.notice()); check(await page.evaluate(() => !localStorage.getItem('picpak.loader')), 'and the page does not say that it still waits');
    await t.close(); await t.look(); check(true, '"Check the frame" works again');
  },
  async 'the copy that counts is not asked for a second time'(on) {
    const image = stockImage({ mac: A }), f = new SimFrame(A, Buffer.from(image)), t = await on([f]), { page } = t; await t.look(); check(await page.isVisible('#sw-backup'), 'the first time a copy is asked for');
    await page.click('#sw-backup'); await t.ready(); f.flash.left = 42; f.flash.alarm = f.flash.steps.length + 43; f.flash.ring = () => { t.ctl.unplug(0); }; await page.click('#sw-install'); await page.waitForSelector('#ask[open]'); await t.yes();      // cut off after the note is on it
    await t.wait(() => document.querySelector('#notice.bad:not([hidden])')); await t.busy(); f.flash.left = Infinity; f.flash.alarm = 0; f.boot(); await page.waitForTimeout(500); f.loader = true; f.slip = []; await t.ctl.plug(0); await t.close(); await t.look();
    check(/begun/.test(await t.text('#sw-state')) && !await page.isVisible('#sw-backup') && await page.isVisible('#sw-had'), 'an installation was begun: no new copy is offered, whose file would take the place of the only one that counts'); log(await t.text('#sw-had'));
    await page.setInputFiles('#sw-have', bin('copy.bin', image)); await said(t, /right copy/); check(await t.canInstall(), 'the first one still counts');
  },
  async 'a question does not become another one while somebody reads it'(on) {
    const f = frameOf(A, {}, 6), t = await on([f]), { page } = t; await t.connect(); await t.tab('frame'); await page.waitForSelector('#gallery .item:nth-child(6)'); await t.quiet();
    let lost = 1; f.app.lose = (r, way) => r.type === 1 && way === 'out' && lost-- > 0;            // one answer gets lost, so "Delete all" has to ask the frame again before it can ask its question
    await page.click('#clear'); await page.waitForTimeout(400); await page.click('#gallery .item:nth-child(2) .danger'); await page.waitForSelector('#ask[open]'); const was = await question(t); check(was === 'Delete this photo?', 'the first question: ' + was);
    for (let i = 0; i < 60; i++) { const now = await question(t); if (now !== was) check(false, 'it has become: ' + now); await page.waitForTimeout(100); }
    await t.yes(); await t.quiet(); check(f.app.photos.length === 5, 'after "yes" one photo is gone, not all of them'); await page.click('#gallery .item:nth-child(1) .danger'); await page.waitForSelector('#ask[open]'); await page.click('#ask [value=no]'); await t.quiet(); check(f.app.photos.length === 5, 'and the buttons still work');
  },
  async 'a frame is not taken into its loader while it draws'(on) {
    const f = new SimFrame(A, ourImage(A)); f.app.addPhoto(1); f.app.addPhoto(2); f.app.holds = true; const l = watch(f), t = await on([f]), { page } = t; await t.connect(); await t.tab('frame'); await page.waitForSelector('#gallery .item:nth-child(2)'); await page.click('#show-next'); await t.quiet(300); check(f.app.info.busy, 'it is drawing');
    f.after = a => { a.holds = true; a.draw(1); };       // the welcome page, or a picture that is drawn once more after the start
    await t.software(); await page.click('#sw-check'); await page.waitForTimeout(3000); check(!l.length && /still drawing/.test(await t.text('#sw-step')), '"Check the frame" waits: ' + await t.text('#sw-step')); f.app.finish();
    await page.waitForSelector('#sw-update:not([disabled])', { timeout: 60000 }); await t.wait(() => /photo/.test(document.querySelector('#status-text').textContent)); check(l.length === 1 && !l[0], 'then it goes on'); check(f.app.info.busy, 'after the start it draws again');
    f.after = null; await page.click('#sw-update'); await page.waitForTimeout(3000); check(l.length === 1 && /still drawing/.test(await t.text('#sw-step')), '"Update now" waits as well'); f.app.finish(); await said(t, /Updated/); check(l.length === 2 && !l[1], 'and then updates it');
  },
  async 'a frame that has just begun to draw'(on) {
    const f = new SimFrame(A, ourImage(A)); f.app.addPhoto(1); f.app.addPhoto(2); f.app.holds = true; const l = watch(f), t = await on([f]), { page } = t; await t.connect(); await t.software(); await t.quiet(300);
    f.app.draw(2); await page.click('#sw-check'); await page.waitForTimeout(3000); check(!l.length && /still drawing/.test(await t.text('#sw-step')), 'its button was pressed right before the click, and the page has not heard of it yet: it asks, and waits'); f.app.finish(); await page.waitForSelector('#sw-ours:not([hidden])', { timeout: 60000 }); check(l.length === 1 && !l[0], 'then it goes on');
  },
  async 'another frame is unplugged in the middle of an installation'(on) {
    const image = stockImage({ mac: A }), f = new SimFrame(A, Buffer.from(image)), t = await on([f, frameOf(B, { name: 'Ben' }, 3)], { granted: [1] }), { page } = t; await page.evaluate(b => localStorage.setItem('picpak.frames', b), B); await page.waitForTimeout(1000);
    await t.look(); await page.setInputFiles('#sw-have', bin('copy.bin', image)); await said(t, /right copy/); check(await t.canInstall(), 'one frame is ready to be installed'); await t.close(); await t.ctl.unplug(1); await page.waitForTimeout(500);
    check(await page.isVisible('#sw-stock') && await page.isEnabled('#sw-install') && !await page.isVisible('#notice'), 'the other one is unplugged: nothing changes'); await page.click('#sw-install'); await page.waitForSelector('#ask[open]'); await t.yes(); await said(t, /Installed/); check(f.running.project === 'picpak_family', await t.notice());
  },
  async 'two frames wait for the computer, one after the other'(on) {
    const l = [A, B].map(m => new SimFrame(m, stockImage({ mac: m }))), t = await on(l, { present: [0] }), { page } = t, note = () => page.evaluate(() => localStorage.getItem('picpak.loader') || ''), again = async () => { await page.reload(); await page.waitForSelector('body[data-ready]'); return (await page.isVisible('#notice') ? await t.notice() : '') + await t.left(); };
    await t.look(); await t.ctl.unplug(0); await t.close(); await t.ctl.plug(1); await t.ctl.pick(1); await t.look(); await t.ctl.unplug(1); let n = await again(); check(n.includes(A) && n.includes(B), 'both were unplugged while they waited, and the page has not forgotten either of them: ' + n);
    for (const [i, mac, other] of [[0, A, B], [1, B, A]]) { l[i].loader = true; l[i].slip = []; await t.ctl.plug(i); await t.ctl.pick(i); await t.close(); await t.look(); await page.click('#sw-leave'); await said(t, /has started again/); await t.ctl.unplug(i); check(!(await note()).includes(mac) && (await note()).includes(other) === !i, 'one has started again: ' + (await note() || 'none is left')); }
    n = await again(); check(!n, 'nothing to say any more ' + n);
  },
  async 'a frame that waits is not forgotten over another one'(on) {
    const a = new SimFrame(A, stockImage({ mac: A })), image = stockImage({ mac: B }), b = new SimFrame(B, image), t = await on([a, b], { present: [0] }), { page } = t, says = async () => (await t.left()).includes(A) || (/waiting for the computer/.test(await t.notice()) && await page.isVisible('#notice'));
    await t.look(); check(!await t.left(), 'the page has it in hand: nothing to say'); await t.ctl.unplug(0); await page.waitForTimeout(300); check(await says(), 'unplugged while it waits: ' + await t.notice() + await t.left());
    await t.close(); await t.ctl.plug(1); await t.ctl.pick(1); await t.look(); check(await says(), 'another one is checked: ' + await t.left()); await page.setInputFiles('#sw-have', bin('b.bin', image)); await t.ready(); check(await says(), 'its copy is right: ' + await t.left());
    await page.click('#sw-install'); await page.waitForSelector('#ask[open]'); await t.yes(); await page.waitForSelector('#sw-progress:not([hidden])'); check((await t.left()).includes(A) && !(await t.left()).includes(B), 'while the other one is written, only the first one waits');
    await said(t, /Installed/); check(await says() && !(await t.left()).includes(B), 'and it has our software: ' + await t.left()); await t.tab('photos'); check(await says(), 'on every page');
    await t.ctl.unplug(1); await t.ctl.plug(0); await t.ctl.pick(0); await t.close(); await t.look(); check(!await t.left(), 'in hand again'); await page.click('#sw-leave'); await said(t, /has started again/); check(!await says(), 'and started again: nothing left to say');
  },
  async 'a line that was read and closed comes back when the frame waits again'(on) {
    const a = new SimFrame(A, stockImage({ mac: A })), t = await on([a, new SimFrame(B, ourImage(B))], { present: [0] }), { page } = t, out = async () => { await t.look(); await t.ctl.unplug(0); await page.waitForTimeout(300); await t.close(); };
    await out(); check((await t.left()).includes(A), 'unplugged while it waits: ' + await t.left()); await page.click('#left button'); check(!await t.left(), 'read and closed'); await t.ctl.plug(1); await t.connect(1); await t.ours(); check(!await t.left(), 'it stays closed, whatever is done with another frame');
    await t.ctl.unplug(1); await t.ctl.plug(0); await t.ctl.pick(0); await t.look(); await page.click('#sw-leave'); await said(t, /has started again/); await out(); check(a.loader && (await t.left()).includes(A), 'the frame was started again, and later it waits again: ' + (await t.left() || 'nothing is said'));
  },
  async 'a message about one frame, and another one that waits'(on) {
    const a = new SimFrame(A, stockImage({ mac: A })), b = new SimFrame(B, ourImage(B)), t = await on([a, b], { present: [0] }), { page } = t; await t.look(); await t.ctl.unplug(0); await page.waitForTimeout(300); await t.close();
    b.command = () => []; await t.ctl.plug(1); await t.ctl.pick(1); await t.software(); await page.click('#sw-check'); await t.choose(); await said(t, /cannot be reached/); check((await t.left()).includes(A), 'another one cannot be reached, and the first one is not forgotten: ' + (await t.left() || await t.notice()));
  },
  async 'one instruction for one frame'(on) {
    const l = [A, B].map(m => new SimFrame(m, ourImage(m))), t = await on(l), { page } = t; await t.software();
    for (const [i, mac] of [A, B].entries()) {          // each is told to start, and the cable comes out before it has answered
      await t.close(); l[i].after = () => { l[i].after = null; setTimeout(() => t.ctl.unplug(i), 20); }; await t.ctl.pick(i); await page.click('#sw-check'); await t.choose(); await said(t, /press its button once and click "Connect frame"/); check(!(await t.left()).includes(mac), `what helps is said once: ${await t.notice()} | ${await t.left()}`);
    }
    check((await t.left()).includes(A), 'the other one has the line for itself'); await t.close(); check((await t.left()).includes(A) && (await t.left()).includes(B), 'when the message was read and closed, the line names both: ' + await t.left());
  },
  async 'a frame that waits is started again in another window'(on) {
    const a = new SimFrame(A, stockImage({ mac: A })), t = await on([a]), { page } = t, other = await page.context().newPage(); await t.look(); await t.ctl.unplug(0); await page.waitForTimeout(300); await t.close(); check((await t.left()).includes(A), 'it waits: ' + await t.left());
    await plugIn(other, [a]); await other.goto(page.url()); await other.click('nav [data-tab=software]'); const there = async () => { await other.click('#sw-check'); await other.waitForSelector('#help[open]'); await other.click('#help-go'); await other.waitForSelector('#sw-stock:not([hidden])', { timeout: 30000 }); };
    await there(); await other.click('#sw-leave'); await t.wait(() => document.querySelector('#left').hidden, null, 5000).catch(() => {}); check(!a.loader && !await t.left(), 'started again there, and this window does not go on saying that it waits ' + await t.left());
    await there(); await page.waitForTimeout(500); check(a.loader && !await t.left(), 'that window has it in hand: nothing to say here');
  },
  async 'a frame that waits is let go because another one was meant'(on) {
    const a = new SimFrame(A, stockImage({ mac: A })), t = await on([a]), { page } = t; await t.look(); await t.ctl.unplug(0); await page.waitForTimeout(300); await t.close(); await t.ctl.plug(0); await t.back(stockImage({ mac: B })); await t.choose(); await said(t, /different frame/); await t.busy();
    check(!a.loader, 'it has been started again: ' + await t.notice()); await t.close(); check(!await t.left(), 'and it is not said to wait ' + await t.left());
  },
  async 'the cable comes out before the wrong frame is let go'(on) {
    const a = new SimFrame(A, stockImage({ mac: A })), command = a.command.bind(a), t = await on([a]); a.command = p => { if (p[1] === 0x0A && p.readUInt32LE(8) === 0x60008848) setTimeout(() => t.ctl.unplug(0)); return command(p); };      // its address has just been read
    await t.back(stockImage({ mac: B })); await t.choose(); await said(t, /different frame/); await t.busy(); const n = await t.notice(); await t.close(); check(a.loader && /waiting for the computer/.test(n) && (await t.left()).includes(A), `it stays in its loader, and the page says so: ${n} | ${await t.left()}`);
  },
  async 'the cable comes out before the address is read'(on) {
    const f = new SimFrame(A, ourImage(A)), command = f.command.bind(f), t = await on([f]), { page } = t, fails = async () => { await said(t, /cannot be reached/); await t.busy(); await t.close(); }, connected = () => t.wait(() => /photo/.test(document.querySelector('#status-text').textContent)); await t.connect(); await t.software();
    let out = false; f.command = p => { if (!out && p[1] === 0x08) { out = true; t.ctl.unplug(0); } return out ? [] : command(p); }; await page.click('#sw-check'); await fails(); check(f.loader && (await t.left()).includes(A), 'it stays in its loader. It was connected before, so the page knows which one it is: ' + (await t.left() || 'nothing is said'));
    f.boot(); await t.ctl.plug(0); await connected(); const signals = f.signals.bind(f); let n = 0; f.command = command; f.signals = s => { signals(s); if (s.dtr && !n++) t.ctl.unplug(0); }; await page.click('#sw-check'); await fails(); check(!f.loader && !await t.left(), 'a moment before the reset: it is not said to wait ' + await t.left());
    delete f.signals; await t.ctl.plug(0); await connected(); f.app.holds = true; f.app.draw(0); await page.click('#sw-check'); await t.wait(() => /still drawing/.test(document.querySelector('#sw-step').textContent)); await t.ctl.unplug(0); await fails(); check(!f.loader && !await t.left(), 'while the page waits for a drawing to end: nor then ' + await t.left());
    f.app.finish(); await t.ctl.plug(0); await connected(); f.command = () => []; await page.click('#sw-check'); await fails(); check(!f.loader && !await t.left(), 'its loader does not answer, but it could be told to start: nor then ' + await t.left());
  },
  async 'the cable comes out while the page looks at the frame'(on) {
    for (const [what, op] of [['its table is read', 0x0E], ['its memory is asked for', 0x0B]]) {
      const f = new SimFrame(A, stockImage({ mac: A })), command = f.command.bind(f), t = await on([f]), { page } = t; let out = false; f.command = p => { if (!out && p[1] === op) { out = true; t.ctl.unplug(0); } return out ? [] : command(p); };
      await t.software(); await page.click('#sw-check'); await t.choose(); await said(t, /cannot be reached/); check(out && f.loader && /waiting for the computer/.test(await t.notice()), `${what}: it stays in its loader, and the page says so`);
      await t.close(); check((await t.left()).includes(A), 'the line about it stays: ' + await t.left()); await page.reload(); await page.waitForSelector('body[data-ready]'); check((await t.left()).includes(A), 'also when the page is opened again');
      f.command = command; f.slip = []; await t.ctl.plug(0); await t.look(); await page.click('#sw-leave'); await said(t, /has started again/); check(!await t.left() && !f.loader, 'then it is started again, and nothing is left to say'); await page.context().browser().close();
    }
  },
  async 'what was said about its loader ends when the frame is connected'(on) {
    const f = new SimFrame(A, ourImage(A)); f.app.addPhoto(1); const command = f.command.bind(f), t = await on([f]), { page } = t; await t.connect();
    for (const [what, op, job] of [['before its address is read', 0x08, '#sw-check'], ['when its table is read', 0x0E, '#sw-check'], ['in the middle of an update', 0x11, '#sw-update']]) {
      if (job === '#sw-update') await t.ours(); await t.software(); let out = false; f.command = p => { if (!out && p[1] === op) { out = true; t.ctl.unplug(0); } return out ? [] : command(p); };
      await page.click(job); await said(t, /cannot be reached|disconnected/); await t.busy(); const n = await t.notice(); f.command = command; f.boot(); await t.ctl.plug(0); await t.wait(() => /photo/.test(document.querySelector('#status-text').textContent)); await page.waitForTimeout(6000);      // it had lost its power, and starts when it is plugged in
      check(!/cannot be reached|waiting for the computer/.test(await t.notice()) && !await t.left(), `the cable came out ${what}: ${n} -> connected again: ${await t.notice() || 'no message'}`); await t.close();
    }
  },
  async 'what was said about one frame ends when another one is connected'(on) {
    for (const cable of [false, true]) {
      const a = new SimFrame(A, ourImage(A)), command = a.command.bind(a), t = await on([a, frameOf(B, {}, 2)], { present: [0] }), { page } = t; await t.connect(); await t.software();
      a.command = () => { if (cable) t.ctl.unplug(0); return []; }; await page.click('#sw-check'); await said(t, /cannot be reached/); await t.busy(); a.command = command; const n = await t.notice(); check(a.loader === cable, `the first one ${cable ? 'waits' : 'could be told to start'}: ${n}`);
      if (!cable) await t.ctl.unplug(0); await t.ctl.plug(1); await t.connect(1); const now = await t.notice(); check(cable ? now === n : !now, `another one is connected: ${now || 'no message'}`);
    }
  },
  async 'going back is chosen while the new software starts'(on) {
    const copy = stockImage({ mac: A }), f = installed(A, copy, 3), t = await on([f]), { page } = t, seen = new Set(); let until = Infinity; await t.connect(); await t.ours(); f.after = app => { app.lose = () => Date.now() < until; }; await page.click('#sw-update'); await t.wait(() => /starting again/.test(document.querySelector('#sw-state').textContent));      // it takes its time
    await t.back(copy); until = Date.now() + 8000; page.waitForSelector('#help[open]').then(() => page.click('#help-go')).catch(() => {}); await said(t, /original software again/); check(f.running.project === 'PicPak' && !f.loader, await t.notice()); await t.ctl.unplug(0);
    for (let i = 0; i < 60; i++) { seen.add(await t.notice()); await page.waitForTimeout(250); } check(![...seen].some(n => /not certain|new version/.test(n)), 'and nothing more is said about the update: ' + [...seen].filter(Boolean).join(' -> '));
  },
  async 'another frame connects while the list is open, and it draws'(on) {
    const a = frameOf(A, {}, 2), t = await on([a, new SimFrame(B, stockImage({ mac: B }))], { granted: [0], present: [1] }), { page } = t; await page.evaluate(m => localStorage.setItem('picpak.frames', m), A); a.app.holds = true; a.app.draw(1);
    await t.ctl.pick(1); await t.software(); await page.click('#sw-check'); await page.waitForSelector('#help[open]'); await t.ctl.plug(0); await t.wait(() => /2 photos/.test(document.querySelector('#status-text').textContent)); await page.click('#help-go');
    await page.waitForSelector('#sw-stock:not([hidden])', { timeout: 15000 }).catch(() => {}); check(await page.isVisible('#sw-stock'), 'the one that was chosen is not kept waiting for it: ' + (await page.isVisible('#sw-progress') ? await t.text('#sw-step') : await t.text('#sw-state')));
  },
  async 'a check that is cancelled'(on) {
    const f = new SimFrame(A, ourImage(A)), t = await on([f]), { page } = t; await t.software(); await page.click('#sw-check'); await t.choose(); await page.waitForSelector('#sw-update:not([disabled])', { timeout: 60000 }); await t.wait(() => /photo/.test(document.querySelector('#status-text').textContent));
    await t.ctl.unplug(0); await page.waitForTimeout(500); await page.click('#sw-check'); await page.waitForSelector('#help[open]'); await page.click('#help-cancel'); await page.waitForTimeout(300); check(!await page.isVisible('#sw-update') && await page.isVisible('#sw-check'), 'nothing is offered that would do nothing');
  },
  async 'the Tab key only passes the time'(on) {
    const f = frameOf(A, { interval: 3600 }, 2), t = await on([f]), { page } = t; await t.connect(); await t.tab('settings'); const chosen = () => page.$eval('#settings', x => x.elements.interval.value); await page.focus('#settings [name=interval]:checked');
    for (let i = 0; i < 8 && !await page.evaluate(() => document.activeElement?.name === 'daily_at'); i++) await page.keyboard.press('Tab'); check(await page.evaluate(() => document.activeElement?.name === 'daily_at') && await chosen() === '3600', 'every hour is still chosen');
    await page.keyboard.press('ArrowUp'); check(await chosen() === '86400', 'who changes the time wants "Daily"'); await page.check('#settings [name=interval][value="0"]'); await page.click('#settings [name=daily_at]'); check(await chosen() === '86400', 'and so does who clicks on it');
  },
  async 'two quick clicks move the same photo twice'(on) {
    const f = frameOf(A, {}, 5), t = await on([f]), { page } = t; await t.connect(); await t.tab('frame'); await page.waitForSelector('#gallery .item:nth-child(5)'); await t.quiet(); f.app.slow = q => (q.type === 0x20 ? 500 : 0);
    await page.click('#gallery .item:nth-child(1) [title=Later]'); await page.waitForTimeout(250); await page.click('#gallery .item:nth-child(1) [title=Later]').catch(() => {}); await t.quiet(1200); check(titles(f) === '23145', 'the first photo is the third one now: ' + titles(f));
  },
  async 'the new software did not work'(on) {
    const image = stockImage({ mac: A }), f = new SimFrame(A, Buffer.from(image)), t = await on([f]), { page } = t; await t.look(); await page.setInputFiles('#sw-have', bin('copy.bin', image)); await said(t, /right copy/); await t.two();
    f.boot = () => { f.boots++; let p = start(f.flash); while (p?.project === 'picpak_family') p = start(f.flash); f.loader = false; f.running = p; f.app = null; };      // it crashes at once, and the loader goes back
    await page.click('#sw-install'); await page.waitForSelector('#ask[open]'); await t.yes(); await said(t, /not certain/, 90000); await t.close(); await t.look(); const n = await t.text('#sw-state'); check(/tried on it and did not work/.test(n), n);
    await page.setInputFiles('#sw-have', bin('copy.bin', image)); await said(t, /right copy/); check(await t.canInstall(), 'and it can be tried once more');
    await page.click('#sw-leave'); await said(t, /has started again/); await t.close(); const b = f.flash.b; record(look(b, 1).seq, 3).copy(b, 0x4A000); f.boot(); await t.look(); check(await t.text('#sw-state') === n, 'the same when it has given itself up, instead of crashing: ' + await t.text('#sw-state'));
  },
};
await run(TESTS, 'CLICKS AT THE WRONG MOMENT, IN THE BROWSER: PASSED');
