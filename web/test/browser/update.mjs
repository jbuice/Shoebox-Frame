// SPDX-License-Identifier: MIT
// The only thing that this page does with the software of a frame: an update. When may the frame be reset for that, how has it ended, and what is left to the installer page: update.mjs [name...]
import { check, log } from './common.mjs';
import { A, B, frameOf, resets, run } from './frames.mjs';
import { SimFrame, givesUp, ourImage, plugIn } from '../helpers/frame.mjs';
import { stockImage } from '../helpers/sim.mjs';
const INFO = 1, LOADER = 0x61, BRINGS = '1.5.1', FAST = { brings: BRINGS, fast: 8 }, old = !!process.env.PAGE;      // $PAGE: a page that was reviewed before. It does not know frames of 1.4
const until = async (f, ms = 20000) => { for (const end = Date.now() + ms; !await f() && Date.now() < end;) await new Promise(r => setTimeout(r, 50)); return f(); };
/** A frame with Shoebox of this version in both halves, and so many photos. */
const shoebox = (mac = A, fw = '1.5.0', photos = 3, more) => { const f = new SimFrame(mac, ourImage(mac, { fw, both: true, ...more })); for (let i = 1; i <= photos; i++) f.app.addPhoto(i); return f; };
/** Somebody presses the button of the frame: the next photo, unless it is held, or has said that it begins nothing now. It takes so long. (A real drawing takes 20 s. With an older page it must not be over before that page pulls the line, also on a busy computer.) */
const press = (app, ms = old ? 8000 : 1500) => { if (Date.now() < Math.max(app.held, app.calm) || app.info.busy) return; app.holds = true; app.draw(2); setTimeout(() => app.finish(), ms); };
/** Until the page has just asked the frame how it is, as it does every few seconds. Then the next question is the one that comes with the click, also on a busy computer. */
const polled = async app => { const n = () => app.log.filter(x => x === INFO).length, was = n(); await until(() => n() > was); };
/** What takes a frame into its loader: "Update now". Older pages do that before, with "Check the frame". */
const go = async t => { await t.tab('software'); if (await t.page.locator('#sw-check').count()) await t.page.click('#sw-check'); else await t.page.click('#sw-update', { timeout: 5000 }); };
/** The job has ended, and something is said about it; or the frame was reset. */
const ended = (t, l, n = l.length) => until(async () => l.length > n || (!await t.page.isVisible('#sw-progress') && await t.notice()), 60000);
const FRAMES = old ? ['1.3.0'] : ['1.3.0', '1.4.0', '1.5.0'];
/** The frames of which the page has noted that an update has left them in their loader: only those may be told to start. */
const noted = t => t.page.evaluate(() => localStorage.getItem('picpak.loader') || '');

/** Why it has not begun: the frame draws, or cannot finish its picture, or only the time that it had allowed was used up. That cannot always be told apart: so what the page says has to be true for all of them, and to help in each */
const BUSY = /^The update could not begin in time\. Perhaps .*still drawing.*cannot finish its picture\. Or another tab or window was in front of this page, or the computer fell asleep\. Please try again .*leave this page in front until the update is done\. Nothing was changed\./;
const TESTS = {
  async 'Q4 a frame that draws, or does not say that it has finished, is not reset'(on) {
    const MODES = {
      'the drawing ends': [a => { setTimeout(() => a.finish(), 1700); }],
      'its answers get lost': [a => { a.lose = (q, when) => q.type === INFO && when === 'out'; }, /does not answer/],
      'it says nothing at all': [a => { a.lose = () => true; }, /does not answer/],
      'it goes on drawing': [() => {}, BUSY],
      'the cable comes out': [(a, t) => { setTimeout(() => t.ctl.unplug(0), 400); }, /disconnected/] };
    for (const fw of FRAMES) for (const [what, [act, says]] of Object.entries(MODES)) {
      const f = shoebox(A, fw), { app } = f, t = await on([f], FAST), l = resets(f), where = `${fw}, ${what}`; await t.connect(); app.holds = true; app.draw(2); act(app, t); await go(t); await ended(t, l);
      check(!l.some(r => r.busy), `${where}: it is not reset while it draws (${l.length ? `reset ${l.length} times` : 'not at all'}): ${await t.notice()}`); if (old) { await t.browser.close(); continue; }
      if (says) {
        check(!l.length && says.test(await t.notice()) && await t.isBad(), `${where}: the job ends, and says why: ${await t.notice()}`); await t.page.waitForTimeout(1500); check(!l.length, 'and nothing is done to it later');
        app.lose = () => false; app.finish(); app.held = 0; if (what === 'the cable comes out') { await t.ctl.plug(0); await t.connected(); } await t.close(); await t.wait(() => document.querySelector('#sw-ours:not([hidden]) #sw-update:not([disabled])'), null, 9000); await go(t); await ended(t, [], 1);
      }
      const n = await t.message(/Updated/, 20000); check(/^Updated\./.test(n) && !l.some(r => r.busy), `${where}: ${says ? 'and later it works' : 'then it goes on'}: ${n}`); await t.browser.close();
    }
  },
  async 'Q4 a drawing that begins right after an idle answer'(on) {
    for (const fw of FRAMES) for (const k of fw === '1.3.0' ? [1, 2, 3] : [1, 2, 3, 4, 5]) {
      const f = shoebox(A, fw), { app } = f, t = await on([f], FAST), l = resets(f); await t.connect(); await t.quiet(300); await t.tab('software'); await polled(app); let n = 0, on1 = 0; app.then = q => { if ([INFO, LOADER].includes(q.type) && ++n === k) { press(app); on1 = +app.info.busy; } };
      await go(t); await ended(t, l); if (old) { check(!l.some(r => r.busy), `${fw}: its button is pressed after answer ${k}: it is not reset while it draws`); await t.browser.close(); continue; }
      const said = await t.message(/Updated/, 20000); check(l.length > 0 && !l.some(r => r.busy) && /^Updated\./.test(said), `${fw}: its button is pressed after answer ${k}${on1 ? ', and it draws' : ', but it is held'}: it is not reset while it draws, and then: ${said}`); await t.browser.close();
    }
  },
  async 'Q4 an answer that comes late is an old one'(on) {
    for (const fw of FRAMES) for (const k of [1, 2, 3, 4]) {
      const f = shoebox(A, fw), { app } = f, t = await on([f], { brings: BRINGS }), l = resets(f); await t.connect(); await t.quiet(300); let n = 0; const late = q => [INFO, LOADER].includes(q.type) && n === k; app.slow = q => { n += [INFO, LOADER].includes(q.type); return late(q) ? 1400 : 0; }; app.then = q => { if (late(q)) setTimeout(() => press(app, old ? 8000 : 3000), 200); };
      await go(t); await ended(t, l); check(!l.some(r => r.busy), `${fw}: answer ${k} takes 1.4 s, and its button is pressed meanwhile: it is not reset while it draws`); if (!old) { const m = await t.message(/Updated/, 30000); check(/^Updated\./.test(m) && !l.some(r => r.busy), m); } await t.browser.close();
    }
  },
  async 'Q4 a frame that says nothing is only asked'(on) {
    // the original software, and one that has crashed
    for (const [what, make, says] of [['original software', () => new SimFrame(A, stockImage({ mac: A })), /does not answer.*never installed.*open install\.html/], ['a program that hangs', () => { const f = shoebox(); f.app.lose = () => true; return f; }, /does not answer.*open install\.html/]]) {
      const f = make(), t = await on([f], FAST); let touched = 0; const real = f.signals.bind(f); f.signals = s => { touched++; real(s); }; const { loader } = f; await t.page.click('#connect'); await t.choose(); const n = await t.message(/does not answer|waiting/, 30000);
      check(!touched && f.loader === loader && !f.touched, `${what}: no line of it was touched (${touched}): ${n}`); if (!old) check(says.test(n) && await t.isBad() && await t.page.getAttribute('#notice a', 'href') === 'install.html', 'what helps is said, with the way there'); await t.browser.close();
    }
  },
  async 'a frame waits in its loader, but not because of an update from here: a click on "Connect frame" lets it start, and without a click this page only asks'(on) {
    // Its button was held down while it was plugged in, by mistake; or a job of the installer page was cut off, and what starts then is the original software
    // strapped: the chip has seen the button when it got its power. Then only its watchdog brings it out of the loader, 5 s after it was told to
    for (const strapped of [false, true]) for (const [what, make, ours] of [['Shoebox', shoebox, true], ['the original software', () => new SimFrame(A, stockImage({ mac: A })), false]]) {
      const f = make(), where = `${what}${strapped ? ', and its button was down when it got its power' : ''}`; f.loader = true; f.strapped = strapped; f.dog.speed = FAST.fast; const t = await on([f], FAST); await t.page.click('#connect'); await t.choose();
      if (ours) { if (strapped) { const n = await t.message(/./, 30000); check(/^The frame is just starting\. This page connects to it by itself\./.test(n), `${where}: ${n}`); } await t.connected(30000); check(await until(async () => !await t.notice(), 9000), `${where}: and then nothing is said about it any more: ${await t.notice()}`); }
      else { if (strapped) { await t.message(/just starting/, 30000); await until(() => !f.loader); const there = () => t.page.evaluate(async () => (await navigator.serial.getPorts()).length === 1); check(await until(there, 5000), `${where}: its port is back`); await t.page.click('#connect'); await t.choose(); } const n = await t.message(/does not answer/, 30000); check(/never installed on it, or its installation was not finished, open install\.html/.test(n) && await t.isBad() && await t.page.getAttribute('#notice a', 'href') === 'install.html', `${where}: ${n}`); }
      check(!f.loader && f.bitten === (strapped ? 1 : 0) && !f.touched && !await noted(t), `${where}: it was told to start, and nothing was written`); await t.browser.close();
    }
    const f = shoebox(); f.loader = true; const t = await on([f], FAST), l = resets(f); await t.page.evaluate(m => { localStorage.setItem('picpak.loader', m); }, B); await t.ctl.unplug(0); await t.ctl.plug(0); await t.page.waitForTimeout(3000);
    check(f.loader && !l.length && !f.touched && await noted(t) === B, 'plugged in while another frame is known to wait: nobody has clicked, so it is left as it is'); await t.connect(); check(!f.loader && !f.touched, 'and then somebody clicks'); await t.browser.close();
  },
  async 'the frame is chosen before its port is back: the page says that nothing was chosen, and the next click finds it'(on) {
    const f = new SimFrame(A, stockImage({ mac: A })), t = await on([f], FAST), { page } = t; await t.ctl.unplug(0); await page.click('#connect'); await t.choose(); check(await until(() => page.isVisible('#help'), 5000) && /Nothing chosen/i.test(await page.textContent('#help')), 'nothing chosen');
    await t.ctl.plug(0); await t.choose(); const n = await t.message(/does not answer/, 30000); check(/open install\.html/.test(n) && !f.touched, 'then: ' + n); await t.browser.close();
  },
  async 'an update writes the other half and its start record, and nothing else'(on) {
    for (const fw of FRAMES) {
      const f = shoebox(A, fw), t = await on([f], FAST), l = resets(f), was = Buffer.from(f.flash.b), from = f.running.slot, there = f.app.photos.map(p => p.id).join(); await t.connect(); f.app.info.name = 'Anna'; f.app.saved(); await t.tab('software'); check(/has Shoebox 1\.\d\.0\. This page brings version 1\.5\.1\./.test(await t.text('#sw-state')), await t.text('#sw-state'));
      await go(t); const n = await t.message(/Updated/, 30000), half = 0x50000 + (1 - from) * 0x180000; check(n === 'Updated. The frame lists 3 photos, as before.' && !await t.isBad(), n); check(f.running.version === BRINGS && f.running.slot === 1 - from && f.app.photos.map(p => p.id).join() === there && f.app.info.name === 'Anna', 'the new version runs, with the photos and the name that it had');
      check(f.written.every(([o, n]) => (o >= half && o + n <= half + 0x180000) || (o >= 0x49000 && o + n <= 0x4B000)), 'written: ' + f.written.map(([o, n]) => `${o.toString(16)}+${n.toString(16)}`).join(' ')); check(f.flash.b.subarray(0, 0x9000).equals(was.subarray(0, 0x9000)), 'loader and partition table are as before'); check(l.length === 2 && l[1].loader, 'it was reset twice: into its loader, and out of it');
      await t.wait(() => /nothing to update/.test(document.querySelector('#sw-state').textContent), null, 9000); check(!await t.page.isVisible('#sw-ours'), await t.text('#sw-state')); await t.browser.close();
    }
  },
  async 'which frame can be updated from here'(on) {
    const LIST = [      // what it says about itself, what the page says, and is "Update now" offered?
      [{}, /1\.5\.0\. This page brings version 1\.5\.1\.$/, true], [{ fw: '1.4.0', settings_places: undefined, again_s: undefined }, /1\.4\.0\. This page brings version 1\.5\.1\.$/, true], [{ other: 'none' }, /This page brings/, true], [{ other: 'unknown' }, /This page brings/, true], [{ fw: '1.5.1' }, /This page brings/, true], [{ fw: '1.5.2' }, /newer than this page/], [{ fw: '1.10.0' }, /newer than this page/], [{ fw: '2.0.0' }, /newer than this page/],
      [{ other: 'original' }, /original software is still on this frame.*open install\.html/], [{ update: 'trial' }, /not finished checking/], [{ safe_mode: true }, /safe mode/], [{ settings_ok: false }, /first it has to be able to read/], [{ store: 'error' }, /first it has to be able to read/], [{ store: 'new' }, /first it has to be able to read/]];
    const f = frameOf(A), t = await on([f], { brings: BRINGS, fast: 4 }), healthy = { ...f.app.info };
    for (const [says, tells, yes] of LIST) {
      Object.assign(f.app.info, healthy, says); await t.page.click('#connect'); await t.choose(); await t.wait(() => !/Not connected|Connecting/.test(document.querySelector('#status-text').textContent), null, 30000); await t.tab('software'); const n = await t.text('#sw-state'), offered = await t.page.isVisible('#sw-update');
      check(tells.test(n) && offered === !!yes, `${JSON.stringify(says)}: ${n} ${offered ? '["Update now"]' : '[nothing is offered]'}`); if (/install\.html/.test(n)) check(await t.page.getAttribute('#sw-state a', 'href') === 'install.html', 'with the way there'); await t.ctl.unplug(0); await t.wait(() => document.querySelector('#status-text').textContent === 'Not connected'); check(!await t.page.isVisible('#sw-update'), 'without a frame: ' + await t.text('#sw-state')); await t.ctl.plug(0); await t.page.reload(); await t.page.waitForSelector('body[data-ready]');
    }
    f.app.info.build = await t.page.evaluate(() => JSON.parse(document.querySelector('#fw-manifest').textContent).app.build); Object.assign(f.app.info, healthy, { fw: BRINGS, build: f.app.info.build }); await t.page.click('#connect'); await t.choose(); await t.connected(20000); await t.tab('software'); check(/same version as this page/.test(await t.text('#sw-state')) && !await t.page.isVisible('#sw-update'), await t.text('#sw-state'));
  },
  async 'the frame does not say it, but its other half is not ours'(on) {
    for (const [what, image, tells] of [['the original software', b => b, /original software is still on this frame.*Nothing was changed/], ['an installation that was not finished', b => { b.fill(0xFF, 0x50000, 0x1D0000); return b; }, /was not finished on this frame.*Nothing was changed/], ['something else', b => { b.fill(0x5A, 0x50000, 0x51000); return b; }, /was not finished on this frame.*Nothing was changed/]]) {
      const f = new SimFrame(A, image(ourImage(A, { fw: '1.3.0' }))), t = await on([f], FAST); f.app.addPhoto(1); await t.connect(); await go(t); const n = await t.message(/Nothing was changed/, 30000); check(tells.test(n) && /open install\.html/i.test(n) && await t.isBad() && !f.touched, `${what}: ${n}`);
      await t.connected(20000); check(!f.loader && f.running.version === '1.3.0' && !await noted(t) && await t.notice() === n, 'it has started again, is connected, and the message is still there'); await t.browser.close();
    }
  },
  async 'one of the three places for the settings is out of order: that is said before the update, and it is the reason if the new version does not stay'(on) {
    const f = shoebox(A, '1.5.0'), sick = { settings_places: 2 }; f.says = sick; f.boot(); let t = await on([f], { brings: '1.5.1-dead', fast: 8 }); await t.connect(); check(!await t.notice(), 'it is no complaint: ' + await t.notice()); await t.tab('software');
    const s = await t.text('#sw-state'); check(/three places, and one of them is out of order just now\. Everything works all the same.*an update may fail.*goes back by itself to the version that it has now/.test(s) && await t.page.isEnabled('#sw-update'), 'said before: ' + s);
    await go(t); const n = await t.message(/went back/, 60000); check(/went back to the one it had before\. It keeps its settings in three places, and not all of them are in order\. A new version only stays if it can use them all\. With the version that it has the frame goes on as before.*another day\. The frame lists 3 photos, as before\.$/.test(n) && !/unplugged too early/.test(n) && await t.isBad() && f.running.version === '1.5.0', 'and that is the reason: ' + n); await t.browser.close();
    const g = shoebox(A, '1.5.0'); t = await on([g], { brings: '1.5.1', fast: 8 }); await t.connect(); await t.tab('software'); check(!/three places/.test(await t.text('#sw-state')), 'all three are in order: not a word'); await go(t); check(/^Updated\. The frame lists 3 photos, as before\.$/.test(await t.message(/Updated/, 60000)), await t.notice()); await t.browser.close();
    // The update that everybody does: 1.4 knows nothing about its places. Only the new version has said it, while it was on trial
    const h = shoebox(A, '1.4.0'); t = await on([h], { brings: '1.5.1', fast: 8 }); await t.connect(); givesUp(h, { settings_places: 2 }, 3000); await go(t); const m = await t.message(/went back/, 60000);
    check(/went back to the one it had before\. It keeps its settings in three places, and not all of them are in order\. A new version only stays if it can use them all/.test(m) && !/unplugged too early/.test(m) && h.running.version === '1.4.0' && h.app.info.settings_places === undefined, 'from 1.4: ' + m);
  },
  async 'R8 an update that does not work'(on) {
    const f = shoebox(), t = await on([f], { brings: '1.5.1-dead', fast: 8 }); await t.connect(); await go(t); let n = await t.message(/went back/, 60000); check(/^The new version did not work on the frame .*02:00:00:00:00:01.* went back to the one it had before\. Was it unplugged too early\? Then try the update once more\. If it goes back again, leave it with the version that it has\. A new version only stays if it can use all three places where the frame keeps its settings: perhaps one of them is out of order\. The frame lists 3 photos, as before\.$/.test(n) && await t.isBad() && f.running.version === '1.5.0', 'it crashes: ' + n);
    await t.close(); await t.wait(() => !document.querySelector('#sw-ours').hidden); f.after = app => { app.info.build = '0123456ab'; }; await go(t); n = await t.message(/went back/, 60000); check(/did not work/.test(n) && !/Updated/.test(n), 'the frame says that another build runs: ' + n); f.after = null;
    for (const [what, says, tells] of [['safe mode', { safe_mode: true }, /does not work properly.*started in safe mode/], ['its check does not end', { update: 'trial' }, /Leave it plugged in.*not certain.*not finished checking/]]) {
      const f = shoebox(), t = await on([f], FAST); await t.connect(); f.says = says; await go(t); n = await t.message(tells, 60000); check(tells.test(n) && await t.isBad() && !/Updated/.test(n), `${what}: ${n}`); await t.page.waitForTimeout(1500); check(!/Updated/.test(await t.notice()), 'and it stays so'); await t.browser.close();
    }
  },
  async 'R8 another frame that is known here is plugged in when the updated one starts'(on) {
    const f = shoebox(), b = frameOf(B, { name: 'Ben' }), t = await on([b, f], { ...FAST, granted: [0, 1], present: [1] }); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), [A, B].join()); await t.page.click('#connect'); await t.connected(); f.after = () => { f.after = null; t.ctl.plug(0); };
    await go(t); const n = await t.message(/Updated/, 60000); check(/^Updated\./.test(n) && (await t.text('#frame-id')).includes(A), 'the one that was updated is connected again: ' + n); check(!b.app.log.some(x => x !== INFO), 'the other one was asked who it is, nothing else');
  },
  async 'S9 after an update something is not as it was'(on) {
    const f = shoebox(), t = await on([f], FAST), image = Buffer.from(f.flash.b), { photos } = f.app; await t.connect();
    for (const [what, says, after, ...tells] of [['photos and settings cannot be read', { store: 'error', settings_ok: false }, () => {}, /photo memory of the frame cannot be read/, /settings/], ['the list of photos is lost', { store: 'error', lost: true }, () => {}, /list of photos on the frame is damaged/, /Delete all/],
      ['one cannot be read, and the screen hangs', { unreadable: 1, stuck: 3 }, () => {}, /cannot read 1 photo/, /screen/], ['fewer photos', {}, a => { a.photos.pop(); }, /lists 2 photos, but it was 3 before/], ['more photos', {}, a => { a.addPhoto(9); }, /lists 4 photos, but it was 3 before/], ['another name', { name: 'Ben' }, () => {}, /settings are not the same as before/], ['another time', { daily_at: 481 }, () => {}, /settings are not the same as before/]]) {
      f.says = says; f.after = after; await t.close(); await go(t); const n = await t.message(/^Updated|^The new version/, 60000); check(!/Updated\./.test(n) && tells.every(re => re.test(n)) && await t.isBad(), `${what}: ${n}`);
      f.flash.b.set(image); f.says = f.after = undefined; await t.ctl.unplug(0); f.app = null; f.boot(); f.app.photos = photos.slice(0, 3); await t.ctl.plug(0); await t.connected(20000); await t.close();      // everything as before
    }
  },
  async 'S9 what somebody has deleted right before the update is no loss'(on) {
    const f = shoebox(), t = await on([f], FAST); await t.connect(); await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 3); await t.quiet(300); await t.page.click('#gallery .danger'); await t.page.waitForSelector('#ask[open]'); f.app.slow = q => (q.type === INFO ? 60 : 0);
    await t.page.evaluate(() => { for (const s of ['#ask [value=yes]', 'nav [data-tab=software]', '#sw-update']) document.querySelector(s).click(); }); const n = await t.message(/lists \d/, 60000); check(f.app.photos.length === 2 && n === 'Updated. The frame lists 2 photos, as before.' && !await t.isBad(), 'the update waits for it, and then: ' + n);
  },
  async 'S9 how an update ended is told when the frame comes back late'(on) {
    for (const [what, says, tells, bad] of [['with the new version', undefined, /^Updated\. The frame lists 3 photos, as before\.$/, false], ['with the old one', { build: '0123456ab' }, /went back to the one it had before/, true]]) {
      const f = shoebox(), t = await on([f], { ...FAST, granted: [0] }); await t.connect(); f.says = says; f.after = () => { f.after = null; setTimeout(() => t.ctl.unplug(0), 20); }; await go(t); let n = await t.message(/not been seen again/, 60000); check(/not certain/.test(n) && await t.isBad() && !/waiting/.test(n), 'the cable came out when the frame started: ' + n);
      await t.ctl.plug(0); await t.connected(20000); n = await t.message(tells); check(tells.test(n) && await t.isBad() === bad, `plugged in again, ${what}: ${n || 'no message'}`); await t.browser.close();
    }
    const f = shoebox(), t = await on([f], FAST); await t.connect(); f.says = { update: 'trial' }; await go(t); let n = await t.message(/not finished checking/, 60000); check(/not certain/.test(n), 'still checking: ' + n); f.app.info.update = 'confirmed'; n = await t.message(/Updated/, 12000); check(/^Updated\. The frame lists 3 photos, as before\.$/.test(n), 'the check has ended: ' + n);
  },
  async 'S9 two frames are updated, and how the first one ended is told when it is back'(on) {
    for (const both of [false, true]) {
      const a = shoebox(A, '1.5.0', 10), b = shoebox(B), t = await on([a, b], { ...FAST, present: [0] }); await t.connect(0); a.after = app => { app.photos.length = 3; a.after = null; setTimeout(() => t.ctl.unplug(0), 20); }; await go(t); await t.message(/not been seen again/, 60000); await t.close();
      await t.ctl.plug(1); await t.connect(1); if (both) { await go(t); check(/^Updated\./.test(await t.message(/Updated/, 60000)), 'the second one: ' + await t.notice()); } await t.ctl.unplug(1); await t.wait(() => document.querySelector('#status-text').textContent === 'Not connected'); await t.close();
      await t.ctl.plug(0); await t.connected(20000); const n = await t.message(/frame lists/); check(/lists 3 photos, but it was 10 before/.test(n) && await t.isBad(), `the cable came out when the first one started. Meanwhile another one with 3 photos was ${both ? 'updated' : 'connected'}: ${n || 'nothing is said'}`); await t.browser.close();
    }
  },
  async 'an update that is cut off can be done again, wherever that was'(on) {
    // in the note of the new version, when its first sector has gone, in the middle of it, in its start record, and when only its first sector is missing
    for (const power of [false, true]) for (const n of [0, 2, 3, 9, 22, 23, 24, 25]) {
      const f = shoebox(), { flash } = f, t = await on([f], { ...FAST, granted: [0] }), l = resets(f); await t.connect(); let at = ''; flash.alarm = flash.steps.length + n + 1;
      flash.ring = () => { const [what, where] = flash.steps.at(-1); at = `${what} at ${where.toString(16)}`; if (power) { flash.left = 0; f.loader = false; f.app.lose = () => true; } t.ctl.unplug(0); };      // on its battery it stays in its loader. Without any power that step is not finished, and it starts when it is plugged in
      await go(t); let m = await t.message(/not certain/, 60000); const waits = f.loader; check(/^The update was not finished, and the frame .* has not been seen again yet, so it is not certain/.test(m) && /plug it in again,? and click "Connect frame"|Unplug it, plug it in again/i.test(m) && await t.isBad() && waits === !power, `step ${n} (${at}), ${power ? 'no power' : 'cable'}: ${m}`);
      flash.left = Infinity; flash.alarm = 0; if (power) f.boot(); await t.ctl.plug(0); await t.connected(20000); m = await t.message(/finished\. The frame|Updated/); const now = f.running.version; check(now === BRINGS ? /^Updated\. The frame lists 3 photos, as before\.$/.test(m) : now === '1.5.0' && /^The update was not finished\. The frame .* has the version it had before\. The frame lists 3 photos, as before\.$/.test(m) && await t.isBad(), `${waits ? 'it waited, and was told to start' : 'it has started'}, and has ${now}: ${m}`);
      check(!await noted(t), 'it is not noted as waiting any more'); if (now !== BRINGS) { await t.close(); await t.wait(() => !document.querySelector('#sw-ours').hidden); await go(t); m = await t.message(/Updated/, 30000); check(/^Updated\. The frame lists 3 photos, as before\.$/.test(m) && f.running.version === BRINGS, 'and the second time: ' + m); } check(!l.some(r => r.busy), 'never reset while it drew'); await t.browser.close();
    }
  },
  async 'a frame that is left in its loader: what helps is said once, it starts when it is plugged in, or by itself'(on) {
    for (const [what, start] of [['It is plugged in again', async (t, f) => { await t.ctl.plug(0); await t.connected(30000); check(!f.loader && !f.bitten, 'and told to start at once'); }],
      ['Nobody does anything', async (t, f) => { f.dog.speed = 6000; f.dog.count(); check(await until(() => !f.loader, 5000) && f.bitten === 1, 'and its watchdog ends that stay'); await t.ctl.plug(0); await t.connected(30000); }]]) {
      const f = shoebox(), t = await on([f], FAST), { page } = t; await t.connect(); f.flash.alarm = f.flash.steps.length + 9; f.flash.ring = () => { t.ctl.unplug(0); }; await go(t); let n = await t.message(/not certain/, 60000); f.flash.alarm = 0;
      check(f.loader && f.dog.seconds === 720 && /^The update was not finished.* may still be waiting for the computer, and then its button does nothing\. Plug it in again, and click "Connect frame": this page looks for it, and lets it start again\.$/.test(n) && !/battery/.test(n), `the cable comes out in the middle of an update: ${n}`);
      await t.close(); for (const tab of ['photos', 'frame', 'settings', 'software']) { await t.tab(tab); check(!/waiting/.test(await page.innerText('body')), `read and closed, it is not said again on "${tab}"`); }
      log(what); await start(t, f); n = await t.message(/not finished/, 20000); check(/^The update was not finished\. The frame .* has the version it had before\. The frame lists 3 photos, as before\.$/.test(n) && !await noted(t), `then the page says how it ended: ${n}`); await t.browser.close();
    }
  },
  async 'F2 the cable comes out before a watchdog runs in the loader: what helps is said, and it is so'(on) {
    // From 1.4 on they have one of their own that runs already. Older versions have none, and then nothing but this page ends that stay
    const tells = /may still be waiting for the computer, and then its button does nothing\. Plug it in again, and click "Connect frame": this page looks for it, and lets it start again\.$/;
    for (const [fw, seconds] of [['1.5.0', 720], ['1.4.0', 720], ['1.3.0', 0]]) for (const closed of [false, true]) {
      const f = shoebox(A, fw), t = await on([f], FAST), { command } = f, { page } = t; await t.connect(); let gone; f.command = p => { if (gone) return []; gone = closed ? page.reload() : t.ctl.unplug(0); return []; };
      await go(t); if (!closed) { const n = await t.message(/Nothing was changed/, 60000); check(/^The frame was unplugged\. Plug it in again, then try again\. Nothing was changed\. /.test(n) && tells.test(n) && await t.isBad(), `${fw}: ${n}`); } await until(() => !!gone); await gone; await page.waitForSelector('body[data-ready]'); check(f.loader && f.dog.seconds === seconds && (await noted(t)).includes(A), `${fw}, ${closed ? 'the page is closed' : 'the cable comes out'}: it waits, ${seconds ? 'and its own watchdog runs' : 'and nothing ends that by itself'}. The page has noted which one it is`);
      f.command = command; if (!closed) { await page.reload(); await page.waitForSelector('body[data-ready]'); } await t.connect(); check(!f.loader && f.running.version === fw && !f.touched && !await noted(t), 'plugged in again and connected, also with a new page: it is told to start'); await t.browser.close();
    }
  },
  async 'F2 the watchdog or the panel of a frame cannot be made sure of: nothing is written, and it starts again'(on) {
    for (const fw of FRAMES) for (const [what, spoil, tells] of [['watchdog', f => { f.dog.takes = () => 0; }, /^This page could not make sure that the frame starts again by itself if the cable comes out\. Without that it does not write anything\..*Nothing was changed\.$/], ['panel', f => { f.stuckPin = true; }, /^This page could not make sure that the screen of the frame stays at rest while it works on the frame\. Without that it does not write anything\..*Nothing was changed\.$/]]) {
      const f = shoebox(A, fw), { takes } = f.dog, t = await on([f], FAST); await t.connect(); spoil(f); await go(t); let n = await t.message(/Nothing was changed/, 60000); await t.connected(20000); check(tells.test(n) && await t.isBad() && !f.touched && !f.loader && !await noted(t), `${fw}, ${what}: ${n}`);
      f.dog.takes = takes; f.stuckPin = false; await t.close(); await t.wait(() => !document.querySelector('#sw-ours').hidden); await go(t); n = await t.message(/Updated/, 60000); check(/^Updated\./.test(n), 'and the next time: ' + n); await t.browser.close();
    }
  },
  async 'F3 the computer falls asleep between the last answer of the frame and the reset: it is asked anew'(on) {
    for (const fw of FRAMES) for (const times of [1, 3]) {
      // The last answer: the one right after it was told to hold still; an older one is only asked, and has to say twice that nothing is going on
      // (Only once, or at each of them, until the page gives up. On a busy computer it may ask more often than that: an answer that takes long is an old one)
      const f = shoebox(A, fw), { app } = f, t = await on([f], FAST), l = resets(f); await t.connect(); await t.quiet(300); await t.tab('software'); let slept = 0, before = 0;
      app.slow = q => { const last = q.type === INFO && before === (fw > '1.4' ? LOADER : INFO); before = last ? 0 : q.type; if (!last || (times === 1 && slept)) return 0; slept++; t.page.evaluate(() => { const now = Date.now; Date.now = () => now() + 45000; }); return 50; };
      await go(t); const n = await t.message(times === 1 ? /Updated/ : /Nothing was changed/, 60000); check(slept >= times && !l.some(r => r.busy) && (times === 1 ? /^Updated\./.test(n) && l.length === 2 : BUSY.test(n) && !l.length), `${fw}, ${times === 1 ? 'once' : 'each time'}: ${l.length ? `reset ${l.length} times, into its loader and out of it` : 'it is not reset'}: ${n}`); await t.browser.close();
    }
  },
  async 'a frame that waits can be started from another window'(on) {
    const f = shoebox(), t = await on([f], FAST), { page } = t, other = await page.context().newPage(); await t.connect(); f.flash.alarm = f.flash.steps.length + 9; f.flash.ring = () => { t.ctl.unplug(0); }; await go(t); await t.message(/not certain/, 60000); f.flash.alarm = 0; await t.close(); check(f.loader && (await noted(t)).includes(A), 'it waits');
    await plugIn(other, [f]); await other.goto(page.url()); await other.waitForSelector('body[data-ready]'); await other.click('#connect'); await other.click('#help-go'); await other.waitForFunction(() => /3 photos/.test(document.querySelector('#status-text').textContent), null, { timeout: 30000 }); check(!f.loader && !f.bitten && !await noted(t), 'told to start there');
  },
  async 'a frame that could not be told to start'(on) {
    // The way in works, and on the way out the lines of the port do nothing any more. Its watchdog lets it start then, after 5 seconds; or only after 12 minutes, if that short time could not be set
    for (const short of [true, false]) {
      const f = shoebox(), t = await on([f], FAST); await t.connect(); await t.page.evaluate(async () => { const [p] = await navigator.serial.getPorts(), real = p.setSignals; p.setSignals = async s => { if (window.__stuck) throw new DOMException('The device has been lost.', 'NetworkError'); return real(s); }; });
      const { command, dog } = f, { takes } = dog; f.command = p => { f.command = command; t.page.evaluate(() => { window.__stuck = true; }); return command.call(f, p); }; if (!short) dog.takes = (at, value) => (at === 0x60008094 && value < 1e6 ? dog.time : value);
      f.flash.b.fill(0x5A, 0x50000, 0x51000); await go(t); const n = await t.message(/Nothing was changed/, 60000); check(await t.isBad() && /may still be waiting for the computer/.test(n) === !short, `${short ? 'it starts by itself in a moment, so nothing is said about that' : 'the page does not say that it has started'}: ${n}`);
      if (short) { check(await until(() => !f.loader, 40000) && f.bitten === 1, 'and so it is, 5 s after the page has tried it for the last time'); await t.page.click('#connect'); await t.connected(30000); check(!await noted(t), 'then it is connected again'); await t.browser.close(); continue; }
      check(f.loader && Math.round(dog.seconds) === 720, 'it waits, and its watchdog runs'); await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); check((await noted(t)).includes(A), 'the page has noted which one it is'); dog.takes = takes; await t.connect(); check(!f.loader && !await noted(t), 'and the next time it can be told to start'); await t.browser.close();
    }
  },
  async 'the cable comes out before the page has read its address in the loader'(on) {
    const f = shoebox(), command = f.command.bind(f), signals = f.signals.bind(f), t = await on([f], { ...FAST, granted: [0] }), said = async () => { const n = await t.message(/Nothing was changed/, 60000); await t.close(); await t.page.waitForTimeout(2500); return n; }; await t.connect();      // the page tries for a while to reach it
    let out = false; f.command = p => { if (!out && p[1] === 0x08) { out = true; t.ctl.unplug(0); } return out ? [] : command(p); }; await go(t); let n = await said(); check(f.loader && (await noted(t)).includes(A), `it stays in its loader. It was connected before, so the page knows which one it is: ${n} | noted: ${await noted(t)}`);
    f.command = command; await t.ctl.plug(0); await t.connected(30000); check(!f.loader && !await noted(t), 'plugged in, it is told to start'); let k = 0; f.signals = s => { signals(s); if (s.dtr && !k++) t.ctl.unplug(0); }; await t.tab('software'); await t.wait(() => !document.querySelector('#sw-ours').hidden); await go(t); n = await said(); check(!f.loader && !await noted(t), `a moment before the reset: it is not noted as waiting: ${n} | ${await noted(t)}`);
    delete f.signals; f.app.held = 0; await t.ctl.plug(0); await t.connected(20000); await t.wait(() => !document.querySelector('#sw-ours').hidden); f.command = () => []; await go(t); n = await said(); check(!f.loader && !await noted(t), `its loader does not answer, but it could be told to start: ${n} | ${await noted(t)}`); f.command = command; await t.connected(20000); check(true, 'and it is connected again');
  },
  async 'what was said about one frame ends when that one is connected, and not with another one'(on) {
    const f = shoebox(), b = frameOf(B, { name: 'Ben' }, 2), t = await on([f, b], { ...FAST, granted: [0, 1], present: [0] }); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), [A, B].join()); await t.page.click('#connect'); await t.connected(); f.flash.alarm = f.flash.steps.length + 9; f.flash.ring = () => { t.ctl.unplug(0); }; await go(t); const n = await t.message(/not certain/, 60000);
    await t.ctl.plug(1); await t.connected(20000); await t.quiet(300); check(await t.notice() === n && await t.isBad(), 'another one is connected, and it still stands: ' + await t.notice()); await t.ctl.unplug(1); await t.ctl.plug(0); await t.connected(30000); const m = await t.message(/^The update was not finished\. /); check(!/not certain|waiting for the computer/.test(m) && !await noted(t), 'the first one is back: ' + m);
  },
  async 'the way to the installer page lets go of the frame'(on) {
    const f = frameOf(A, { other: 'original' }, 2), t = await on([f], { brings: BRINGS }); await t.connect(); await t.tab('software'); const [p] = await Promise.all([t.page.context().waitForEvent('page'), t.page.click('#sw-state a')]); check(/\/install\.html$/.test(p.url()) || p.url() === 'about:blank' || /^chrome-error/.test(p.url()), 'it opens beside this page: ' + p.url());
    await t.wait(() => document.querySelector('#status-text').textContent === 'Not connected', null, 5000); check(!await t.notice(), 'and this page has let go of the frame, without a complaint'); await t.page.bringToFront(); await t.page.click('#connect'); await t.connected(); check(true, 'it can be connected here again');
  },
};
await run(TESTS, 'UPDATES: PASSED');
