// SPDX-License-Identifier: MIT
// The only thing that this page does with the software of a frame: an update. When may the frame be reset for that, how has it ended, and what is left to the installer page: update.mjs [name...]
import { check, watchRing } from './common.mjs';
import { A, resets, run } from './frames.mjs';
import { SimFrame, ourImage } from '../helpers/frame.mjs';
import { stockImage } from '../helpers/sim.mjs';
const INFO = 1, LOADER = 0x61, BRINGS = '1.5.2', FAST = { brings: BRINGS, fast: 8 };
const until = async (f, ms = 20000) => { for (const end = Date.now() + ms; !await f() && Date.now() < end;) await new Promise(r => setTimeout(r, 50)); return f(); };
/** A frame with Shoebox of this version in both halves, and so many photos. */
const shoebox = (mac = A, fw = '1.5.0', photos = 3, more) => { const f = new SimFrame(mac, ourImage(mac, { fw, both: true, ...more })); for (let i = 1; i <= photos; i++) f.app.addPhoto(i); return f; };
/** What takes a frame into its loader: "Update now" */
const go = async t => { await t.tab('software'); await t.page.click('#sw-update', { timeout: 5000 }); };
/** The job has ended, and something is said about it; or the frame was reset. */
const ended = (t, l, n = l.length) => until(async () => l.length > n || (!await t.page.isVisible('#sw-progress') && await t.notice()), 60000);
const FRAMES = ['1.3.0', '1.4.0', '1.5.0'];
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
      check(!l.some(r => r.busy), `${where}: it is not reset while it draws (${l.length ? `reset ${l.length} times` : 'not at all'}): ${await t.notice()}`);
      if (says) {
        check(!l.length && says.test(await t.notice()) && await t.isBad(), `${where}: the job ends, and says why: ${await t.notice()}`); await t.page.waitForTimeout(1500); check(!l.length, 'and nothing is done to it later');
        app.lose = () => false; app.finish(); app.held = 0; if (what === 'the cable comes out') { await t.ctl.plug(0); await t.connected(); } await t.close(); await t.wait(() => document.querySelector('#sw-ours:not([hidden]) #sw-update:not([disabled])'), null, 9000); await go(t); await ended(t, [], 1);
      }
      const n = await t.message(/Updated/, 20000); check(/^Updated\./.test(n) && !l.some(r => r.busy), `${where}: ${says ? 'and later it works' : 'then it goes on'}: ${n}`); await t.browser.close();
    }
  },
  async 'the frame is chosen before its port is back: the page says that nothing was chosen, and the next click finds it'(on) {
    const f = new SimFrame(A, stockImage({ mac: A })), t = await on([f], FAST), { page } = t; await t.ctl.unplug(0); await page.click('#connect'); await t.choose(); check(await until(() => page.isVisible('#help'), 5000) && /Nothing chosen/i.test(await page.textContent('#help')), 'nothing chosen');
    await t.ctl.plug(0); await t.choose(); const n = await t.message(/does not answer/, 30000); check(/open install\.html/.test(n) && !f.touched, 'then: ' + n); await t.browser.close();
  },
  async 'in a low window the warning is seen above the ring, and the ring never says 100 %'(on) {
    const f = shoebox(), t = await on([f], { brings: BRINGS }); await t.connect(); const look = await watchRing(t.page, '#sw-progress', '.hint'); await go(t); check(/^Updated\./.test(await t.message(/Updated/, 60000)), 'updated');
    const { n, hidden, most, low } = await look(); check(n > 10 && !hidden, `seen every time (${n}), the ring ends at ${low}. ${hidden}`); check(most > 90 && most < 100, `at most ${most} %`); await t.browser.close();
  },
  async 'an update writes the other half and its start record, and nothing else'(on) {
    for (const fw of FRAMES) {
      const f = shoebox(A, fw), t = await on([f], FAST), l = resets(f), was = Buffer.from(f.flash.b), from = f.running.slot, there = f.app.photos.map(p => p.id).join(); await t.connect(); f.app.info.name = 'Anna'; f.app.saved(); await t.tab('software'); check(/has Shoebox 1\.\d\.0\. This page brings version 1\.5\.2\./.test(await t.text('#sw-state')), await t.text('#sw-state'));
      await go(t); const n = await t.message(/Updated/, 30000), half = 0x50000 + (1 - from) * 0x180000; check(n === 'Updated. The frame lists 3 photos, as before.' && !await t.isBad(), n); check(f.running.version === BRINGS && f.running.slot === 1 - from && f.app.photos.map(p => p.id).join() === there && f.app.info.name === 'Anna', 'the new version runs, with the photos and the name that it had');
      check(f.written.every(([o, n]) => (o >= half && o + n <= half + 0x180000) || (o >= 0x49000 && o + n <= 0x4B000)), 'written: ' + f.written.map(([o, n]) => `${o.toString(16)}+${n.toString(16)}`).join(' ')); check(f.flash.b.subarray(0, 0x9000).equals(was.subarray(0, 0x9000)), 'loader and partition table are as before'); check(l.length === 2 && l[1].loader, 'it was reset twice: into its loader, and out of it');
      await t.wait(() => /nothing to update/.test(document.querySelector('#sw-state').textContent), null, 9000); check(!await t.page.isVisible('#sw-ours'), await t.text('#sw-state')); await t.browser.close();
    }
  },
  async 'R8 an update that does not work'(on) {
    const f = shoebox(), t = await on([f], { brings: '1.5.2-dead', fast: 8 }); await t.connect(); await go(t); let n = await t.message(/went back/, 60000); check(/^The new version did not work on the frame .*02:00:00:00:00:01.* went back to the one it had before\. Was it unplugged too early\? Then try the update once more\. If it goes back again, leave it with the version that it has\. A new version only stays if it can use all three places where the frame keeps its settings: perhaps one of them is out of order\. The frame lists 3 photos, as before\.$/.test(n) && await t.isBad() && f.running.version === '1.5.0', 'it crashes: ' + n);
    await t.close(); await t.wait(() => !document.querySelector('#sw-ours').hidden); f.after = app => { app.info.build = '0123456ab'; }; await go(t); n = await t.message(/went back/, 60000); check(/did not work/.test(n) && !/Updated/.test(n), 'the frame says that another build runs: ' + n); f.after = null;
    for (const [what, says, tells] of [['safe mode', { safe_mode: true }, /does not work properly.*started in safe mode/], ['its check does not end', { update: 'trial' }, /Leave it plugged in.*not certain.*not finished checking/]]) {
      const f = shoebox(), t = await on([f], FAST); await t.connect(); f.says = says; await go(t); n = await t.message(tells, 60000); check(tells.test(n) && await t.isBad() && !/Updated/.test(n), `${what}: ${n}`); await t.page.waitForTimeout(1500); check(!/Updated/.test(await t.notice()), 'and it stays so'); await t.browser.close();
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
  async 'F2 the cable comes out before a watchdog runs in the loader: what helps is said, and it is so'(on) {
    // From 1.4 on they have one of their own that runs already. Older versions have none, and then nothing but this page ends that stay
    const tells = /may still be waiting for the computer, and then its button does nothing\. Plug it in again, and click "Connect frame": this page looks for it, and lets it start again\.$/;
    for (const [fw, seconds] of [['1.5.0', 720], ['1.4.0', 720], ['1.3.0', 0]]) for (const closed of [false, true]) {
      const f = shoebox(A, fw), t = await on([f], FAST), { command } = f, { page } = t; await t.connect(); let gone; f.command = p => { if (gone) return []; gone = closed ? page.reload() : t.ctl.unplug(0); return []; };
      await go(t); if (!closed) { const n = await t.message(/Nothing was changed/, 60000); check(/^The frame was unplugged\. Plug it in again, then try again\. Nothing was changed\. /.test(n) && tells.test(n) && await t.isBad(), `${fw}: ${n}`); } await until(() => !!gone); await gone; await page.waitForSelector('body[data-ready]'); check(f.loader && f.dog.seconds === seconds && (await noted(t)).includes(A), `${fw}, ${closed ? 'the page is closed' : 'the cable comes out'}: it waits, ${seconds ? 'and its own watchdog runs' : 'and nothing ends that by itself'}. The page has noted which one it is`);
      f.command = command; if (!closed) { await page.reload(); await page.waitForSelector('body[data-ready]'); } await t.connect(); check(!f.loader && f.running.version === fw && !f.touched && !await noted(t), 'plugged in again and connected, also with a new page: it is told to start'); await t.browser.close();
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
};
await run(TESTS, 'UPDATES: PASSED');
