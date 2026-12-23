// SPDX-License-Identifier: MIT
// The Software page and everything that could hit the wrong frame, in a real browser with simulated frames: installer.mjs [name...]
// PAGE selects another page: tests/on_old_code.sh runs the tests marked B1/B2 on the reviewed page, where they must fail.
import { readFileSync } from 'node:fs';
import { openPage, check, log } from './common.mjs';
import { FakeApp, SimFrame, plugIn } from '../helpers/frame.mjs';
import { program, stockImage } from '../helpers/sim.mjs';
const A = '02:00:00:00:00:01', B = '02:00:00:00:00:02', bin = (name, buffer) => ({ name, mimeType: 'application/octet-stream', buffer });

/** Open the page with these frames. save: how the browser's "save as" behaves. */
async function setup(frames, { save = 'works', granted } = {}) {
  let ctl; const o = await openPage(async p => {
    ctl = await plugIn(p, frames, { granted });
    await p.addInitScript(save => {
      window.__files = {}; window.__save = save;
      if (save === 'none') { delete window.showSaveFilePicker; window.showSaveFilePicker = undefined; HTMLAnchorElement.prototype.click = function () { window.__download = this.download; }; return; }   // a browser that blocks downloads without a word
      window.showSaveFilePicker = async ({ suggestedName: name }) => {
        const how = window.__save; if (how === 'cancel') throw new DOMException('The user aborted a request.', 'AbortError'); if (how === 'refused') { HTMLAnchorElement.prototype.click = () => {}; throw new DOMException('Not allowed here.', 'SecurityError'); }
        const parts = []; return { name, async createWritable() { return { async write(b) { if (how === 'full') throw new DOMException('No space left.', 'QuotaExceededError'); parts.push(how === 'short' ? b.subarray(0, 5e6) : b); }, async close() { window.__files[name] = new Blob(parts); }, async abort() {} }; }, async getFile() { return new File(parts, name); } };
      };
    }, save);
  });
  const { page } = o, text = s => page.textContent(s), notice = () => text('#notice span');
  const wait = (f, a, t = 60000) => page.waitForFunction(f, a, { timeout: t }), busy = () => wait(() => document.querySelector('#sw-progress').hidden);
  const choose = async () => { await page.waitForSelector('#help[open]'); await page.click('#help-go'); };
  const software = () => page.click('nav [data-tab=software]');
  /** "Check the frame", until its original software was recognised and it waits in the loader */
  const look = async () => { await software(); await page.click('#sw-check'); await choose(); await page.waitForSelector('#sw-stock:not([hidden])', { timeout: 30000 }); await busy(); };
  /** Tick "I have two copies" where that is possible (the page of the first review does not ask). */
  const two = async () => { if (await page.locator('#sw-two').count() && await page.isEnabled('#sw-two')) await page.check('#sw-two'); };
  const canInstall = async () => { await two(); return page.isEnabled('#sw-install'); };
  const ready = async () => { await wait(() => !(document.querySelector('#sw-two') || document.querySelector('#sw-install')).disabled); if (await page.locator('#sw-two').count()) { check(await page.isDisabled('#sw-install'), 'without the tick for the second copy nothing can be installed'); await two(); } await page.waitForSelector('#sw-install:not([disabled])'); };
  /** Say yes if the question is still there. */
  const yes = async () => { if (await page.isVisible('#ask')) await page.evaluate(() => document.querySelector('#ask [value=yes]').click()); };
  return { ...o, ctl, text, notice, wait, busy, choose, look, software, canInstall, ready, two, yes };
}
const connect = async (t, i = 0) => { await t.ctl.pick(i); await t.page.click('#connect'); await t.choose(); await t.wait(() => /photo/.test(document.querySelector('#status-text').textContent)); };
/** A copy as the reviewed page wanted it: 16 MiB, the right first bytes, and the frame's address somewhere. */
const junk = mac => { const b = Buffer.alloc(0x1000000, 0xFF); b[0] = 0xE9; b[0x8000] = 0xAA; b[0x8001] = 0x50; Buffer.from(mac.replace(/:/g, ''), 'hex').copy(b, 0x9100); return b; };

/** Install through the page, then update; `says`: what the frame answers differently after the update. */
async function afterUpdate(on, says, re, what, other = false) {
  const image = stockImage({ mac: A }), a = new SimFrame(A, image), b = new SimFrame(B, null, { app: new FakeApp(B, { name: 'Ben' }) }), t = await on([b, a], { granted: [0, 1] });
  a.build = await t.page.evaluate(() => JSON.parse(document.querySelector('#fw-manifest').textContent).app.build); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), B); await t.ctl.unplug(0); await t.ctl.pick(1);
  await t.look(); await t.page.setInputFiles('#sw-have', bin('x.bin', image)); await t.ready(); await t.page.click('#sw-install'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.wait(() => /Installed/.test(document.querySelector('#notice span').textContent)); check(true, 'installed: ' + await t.notice());
  await t.software(); await t.page.click('#sw-check'); await t.page.waitForSelector('#sw-ours:not([hidden])', { timeout: 30000 }); await t.page.evaluate(() => { document.querySelector('#notice span').textContent = ''; });
  a.says = says?.(a); const n = b.app.log.length; await t.page.click('#sw-update'); if (other) { await t.wait(() => !document.querySelector('#sw-progress').hidden); await t.busy(); await t.ctl.plug(0); }      // just when the first one starts again
  await t.wait(s => new RegExp(s).test(document.querySelector('#notice span').textContent), re, 45000); check(true, what + ': ' + await t.notice()); if (says) { check(!/Updated/.test(await t.notice()), 'not called a success'); return; }
  check((await t.text('#frame-id')).includes(A), 'the frame that was updated is connected again, not the other known one'); check(!b.app.log.slice(n).some(x => x !== 1), 'the other frame was asked who it is, nothing else');
}

const TESTS = {
  async 'B1 the save dialog fails'(on) {
    const f = new SimFrame(A, stockImage({ mac: A })), t = await on([f], { save: 'refused' }); await t.look(); await t.page.click('#sw-backup'); await t.page.waitForTimeout(300); await t.busy(); await t.page.waitForTimeout(300);
    check(!await t.canInstall(), 'no file was saved, so nothing can be installed: ' + await t.notice()); check(!f.touched, 'the frame is untouched');
  },
  async 'B1 the browser blocks the download'(on) {
    const f = new SimFrame(A, stockImage({ mac: A })), t = await on([f], { save: 'none' }); await t.look(); await t.page.click('#sw-backup'); await t.wait(() => window.__download); await t.busy(); await t.page.waitForTimeout(300);
    check(!await t.canInstall(), 'a download that nobody has checked does not count: ' + await t.notice());
    const good = stockImage({ mac: A }), changed = Buffer.from(good); changed[0x360000] ^= 1;
    await t.page.setInputFiles('#sw-have', bin('x.bin', good.subarray(0, 9e6))); await t.wait(() => /not a complete/.test(document.querySelector('#notice span').textContent)); check(!await t.canInstall(), 'half a file does not count');
    await t.page.setInputFiles('#sw-have', bin('x.bin', changed)); await t.wait(() => /not the copy that was just made/.test(document.querySelector('#notice span').textContent)); check(!await t.canInstall(), 'one changed byte is noticed');
    await t.page.setInputFiles('#sw-have', bin('x.bin', good)); await t.ready(); check(!f.touched, 'the right file, chosen again, counts: ' + await t.notice());
  },
  async 'B1 a file that only looks like a copy'(on) {
    const f = new SimFrame(A, stockImage({ mac: A })), t = await on([f]); await t.look();
    for (const [what, b] of [['blank with the right first bytes', junk(A)], ['damaged program', (() => { const b = stockImage({ mac: A }); b[0x50000 + 20000] ^= 1; return b; })()], ['copy of another frame', stockImage({ mac: B })]]) { await t.page.evaluate(() => { document.querySelector('#notice span').textContent = ''; }); await t.page.setInputFiles('#sw-have', bin('x.bin', b)); await t.wait(() => document.querySelector('#notice span').textContent); await t.busy(); check(!await t.canInstall(), what + ': ' + await t.notice()); }
  },
  async 'B1 cancelled, disk full, cut short, then saved twice'(on) {
    const image = stockImage({ mac: A }), f = new SimFrame(A, image), t = await on([f], { save: 'cancel' }); await t.look(); await t.page.click('#sw-backup'); await t.page.waitForTimeout(300); check(!await t.canInstall(), 'cancelled');
    await t.page.evaluate(() => { window.__save = 'full'; }); await t.page.click('#sw-backup'); await t.wait(() => /was not saved/.test(document.querySelector('#notice span').textContent)); check(!await t.canInstall(), 'disk full: ' + await t.notice());
    await t.page.evaluate(() => { window.__save = 'short'; }); await t.page.click('#sw-again'); await t.wait(() => /not complete/.test(document.querySelector('#notice span').textContent)); check(!await t.canInstall(), 'cut short');
    await t.page.evaluate(() => { window.__save = 'works'; }); await t.page.click('#sw-again'); await t.ready(); check((await t.notice()).includes('second one'), await t.notice());
    await t.page.click('#sw-again'); await t.wait(() => /second copy was saved/.test(document.querySelector('#notice span').textContent)); const sum = await t.page.evaluate(async () => { const [b] = Object.values(window.__files); return Object.keys(window.__files) + ' ' + [...new Uint8Array(await crypto.subtle.digest('SHA-256', await b.arrayBuffer()))].slice(0, 8).map(x => x.toString(16).padStart(2, '0')).join(''); }); check(/picpak-original-020000000001-([0-9a-f]{16})\.bin \1$/.test(sum), 'the file name carries its checksum: ' + sum); check(!f.touched, 'the frame is untouched');
  },
  async 'B2 unplugged while the question is open, then another frame'(on) {
    const a = new SimFrame(A, stockImage({ mac: A })), b = new SimFrame(B, stockImage({ mac: B })), was = Buffer.from(b.flash.b), t = await on([a, b]); await t.look(); await t.page.click('#sw-backup'); await t.ready();
    await t.page.click('#sw-install'); await t.page.waitForSelector('#ask[open]'); check((await t.text('#ask p')).includes(A), 'the question names the frame'); await t.ctl.unplug(0); await t.page.waitForTimeout(200); await t.ctl.pick(1); await t.yes();
    for (let i = 0; i < 20; i++) { if (await t.page.isVisible('#help')) await t.page.click('#help-go'); await t.page.waitForTimeout(150); } await t.busy();
    check(!b.touched && b.flash.b.equals(was), 'nothing was written to the other frame'); check(!a.touched, 'nor to the first'); check(!await t.canInstall(), 'and nothing can be installed until a frame is checked again: ' + await t.notice());
  },
  async 'B2 delete all, while the frames change places'(on) {
    const a = new SimFrame(A, null, { app: new FakeApp(A, { name: 'Anna' }) }), b = new SimFrame(B, null, { app: new FakeApp(B, { name: 'Ben' }) }); for (const f of [a, b]) for (let i = 1; i < 4; i++) f.app.addPhoto(i); const t = await on([a, b]);
    await connect(t, 1); await t.ctl.unplug(1); await t.page.waitForTimeout(100); await connect(t, 0); await t.page.click('nav [data-tab=frame]'); await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); const q = await t.text('#ask p');
    await t.ctl.unplug(0); await t.ctl.plug(1); await t.page.waitForTimeout(1500); await t.yes(); await t.page.waitForTimeout(500);
    check(b.app.photos.length === 3, `the other frame keeps its photos (${b.app.photos.length})`); check(a.app.photos.length === 3, 'the first one too'); check(q.includes('Anna') && q.includes(A), 'the question names the frame: ' + q);
  },
  async 'B2 not an ESP32-C3'(on) {
    const f = new SimFrame('02:00:00:00:00:09', stockImage({ mac: A }), { chip: 's3' }), t = await on([f]); await t.software(); await t.page.click('#sw-check'); await t.choose(); await t.wait(() => !document.querySelector('#notice').hidden && document.querySelector('#notice span').textContent); await t.busy();
    check(!f.touched && f.regWrites === 0, `nothing written, no register touched (${f.regWrites}): ` + await t.notice()); check(!f.loader, 'it was started again');
  },
  async 'B2 what is remembered about one frame is not shown for another'(on) {
    const a = new SimFrame(A, null, { app: new FakeApp(A) }), b = new SimFrame(B, null, { app: new FakeApp(B) }), t = await on([a, b]); await connect(t, 0);
    await t.page.evaluate(async () => { const c = document.createElement('canvas'); c.width = 400; c.height = 300; c.getContext('2d').fillRect(0, 0, 200, 300); const d = new DataTransfer(); d.items.add(new File([await new Promise(r => c.toBlob(r))], 'one.png')); const i = document.querySelector('#files'); i.files = d.files; i.dispatchEvent(new Event('change')); });
    await t.page.waitForSelector('#send:not([disabled])'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(a.app.photos.length === 1, 'sent to the first frame');
    await t.ctl.unplug(0); await t.page.waitForTimeout(100); await connect(t, 1); check(await t.page.isEnabled('#send') && !await t.page.isVisible('#queue .state.ok'), 'for the second frame the photo is not marked as sent');
  },
  async 'B2 an unknown frame is not touched without a click'(on) {
    const a = new SimFrame(A, null, { app: new FakeApp(A) }), t = await on([a], { granted: [0] }); await t.page.waitForTimeout(1500); check(a.app.changes === 0, `nothing was changed on it, not even its clock (${a.app.changes})`);
    await connect(t); check(a.app.changes > 0, 'after a click it is set'); await t.ctl.unplug(0); const n = a.app.changes; await t.ctl.plug(0); await t.wait(() => /photo/.test(document.querySelector('#status-text').textContent)); await t.page.waitForTimeout(300); check(a.app.changes > n, 'and later it connects by itself');
  },
  async 'whole way: copy, install, update, back'(on) {
    const image = stockImage({ mac: A }), f = new SimFrame(A, image), b = new SimFrame(B, stockImage({ mac: B })), t = await on([f, b], { granted: [1] }); f.build = await t.page.evaluate(() => JSON.parse(document.querySelector('#fw-manifest').textContent).app.build);
    await t.look(); await t.page.click('#sw-backup'); await t.ready();
    // unplugged in the middle of the installation
    f.flash.left = 100; f.flash.alarm = f.flash.steps.length + 101; f.flash.ring = () => { t.ctl.unplug(0); }; await t.page.click('#sw-install'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.wait(() => document.querySelector('#notice.bad:not([hidden])')); await t.busy(); f.flash.left = Infinity; f.flash.alarm = 0;
    const n1 = await t.notice(); check(/original software/.test(n1), 'cable pulled in the middle of the installation: ' + n1); f.boot(); check(f.running.project === 'PicPak', 'the original software still starts'); await t.ctl.plug(0);
    await t.look(); check((await t.text('#sw-state')).includes('begun'), await t.text('#sw-state')); await t.page.setInputFiles('#sw-have', bin('x.bin', image)); await t.ready();
    await t.page.click('#sw-install'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.wait(() => /photo/.test(document.querySelector('#status-text').textContent)); check(f.running.project === 'picpak_family', 'installed, running and connected: ' + await t.notice()); check(f.flash.b.subarray(0, 0x9000).equals(image.subarray(0, 0x9000)), 'loader and partition table untouched');
    await t.software(); await t.page.click('#sw-check'); await t.page.waitForSelector('#sw-ours:not([hidden])', { timeout: 30000 }); check(/photo/.test(await t.text('#status-text')), 'the update is offered only when the frame is connected again'); f.written = [];
    await t.page.click('#sw-update'); await t.wait(() => /Updated/.test(document.querySelector('#notice span').textContent)); check(!f.written.some(([o]) => o < 0x49000 || o >= 0x350000), 'updated, only program and record written: ' + f.written.map(w => w[0].toString(16)).join(' '));
    // the copy of another frame, then the right one
    await t.page.evaluate(() => document.querySelectorAll('details').forEach(d => { d.open = true; })); f.written = [];
    await t.page.setInputFiles('#sw-restore', bin('x.bin', stockImage({ mac: B }))); await t.wait(() => /belongs to the frame/.test(document.querySelector('#notice span').textContent)); check(!f.touched, 'copy of another frame: ' + await t.notice());
    await t.page.setInputFiles('#sw-restore', bin('x.bin', image)); await t.page.waitForSelector('#ask[open]'); check((await t.text('#ask p')).includes(A), 'the question names the frame'); await t.yes(); await t.wait(() => /byte for byte/.test(document.querySelector('#notice span').textContent), null, 120000);
    check(f.running.project === 'PicPak', await t.notice()); const d = Buffer.from(f.flash.b); check(d.equals(image), 'the memory is byte for byte the copy'); check(!b.touched, 'the other frame that was plugged in was never written to');
  },
  async 'R8 after an update, another known frame is there first'(on) { await afterUpdate(on, undefined, 'Updated', 'another known frame is plugged in and comes first in the list', true); },
  async 'R8 after an update the frame runs another build'(on) { await afterUpdate(on, () => ({ build: '0123456ab' }), 'went back', 'another build than the one just written'); },
  async 'R8 after an update the frame runs from the slot it had'(on) { await afterUpdate(on, a => ({ partition: 'ota_' + a.running.slot }), 'went back', 'the same build as before, from the slot it had before'); },
  async 'R8 after an update the frame is in safe mode'(on) { await afterUpdate(on, () => ({ safe_mode: true }), 'safe mode', 'safe mode after the update'); },
  async 'R8 after an update the check does not end'(on) { await afterUpdate(on, () => ({ update: 'trial' }), 'not finished checking', 'the check of the new version does not end'); },
  async 'R6 the last free place, the answer gets lost, "Send" again'(on) {
    const f = new FakeApp(A); f.room = 1; const t = await on([new SimFrame(A, null, { app: f })]); await connect(t);
    await t.page.evaluate(async () => { const c = document.createElement('canvas'); c.width = 400; c.height = 300; c.getContext('2d').fillRect(0, 0, 200, 300); const d = new DataTransfer(); d.items.add(new File([await new Promise(r => c.toBlob(r))], 'one.png')); const i = document.querySelector('#files'); i.files = d.files; i.dispatchEvent(new Event('change')); });
    await t.page.waitForSelector('#send:not([disabled])'); f.lose = (q, when) => when === 'out' && q.type === 0x12; await t.page.click('#send'); await t.wait(() => /Not sent|answer/i.test(document.querySelector('#queue .state').textContent) && document.querySelector('#queue .state.bad')); check(f.photos.length === 1, 'stored, but every answer was lost: ' + await t.text('#queue .state'));
    f.lose = () => false; await t.page.waitForSelector('#send:not([disabled])'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok', { timeout: 20000 }).catch(() => {}); check(f.photos.length === 1 && await t.page.isVisible('#queue .state.ok'), `sent again by hand on the full frame: once on the frame (${f.photos.length}), and the page knows it: ` + await t.notice());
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
  async 'messages: memory, settings and safe mode'(on) {
    const a = new SimFrame(A, null, { app: new FakeApp(A, { store: 'error' }) }), t = await on([a]); a.app.addPhoto(); await connect(t).catch(() => {}); await t.wait(() => /cannot be read/.test(document.querySelector('#status-text').textContent));
    check((await t.notice()).includes('Nothing is deleted'), await t.notice()); await t.page.click('nav [data-tab=frame]'); await t.page.waitForTimeout(200); check((await t.text('#gallery')).includes('cannot be read') && !(await t.text('#gallery')).includes('no photos'), 'never "no photos"'); check(await t.page.isDisabled('#clear'), 'deleting is not offered');
    a.app.info.store = 'ok'; a.app.info.settings_ok = false; await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); await connect(t); await t.page.click('nav [data-tab=settings]'); check(await t.page.isVisible('#settings-reset') && await t.page.isDisabled('#settings [type=submit]'), 'settings cannot be read: ' + await t.notice());
    await t.page.click('#settings-reset'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.wait(() => /were reset/.test(document.querySelector('#notice span').textContent)); check(await t.page.isEnabled('#settings [type=submit]'), 'reset');
    a.app.noSave = true; await t.page.click('#settings [type=submit]'); await t.wait(() => document.querySelector('#notice.bad:not([hidden])')); check(!/Saved/.test(await t.notice()), 'a failed save is not called saved: ' + await t.notice());
  },
  async 'M9 the source text of the MPL files comes out of the page'(on) {
    const t = await on([]); await t.software(); await t.page.evaluate(() => document.querySelectorAll('details').forEach(d => { d.open = true; }));
    for (const n of ['epd.c', 'epd.h']) { const dl = t.page.waitForEvent('download'); await t.page.click(`[data-name="${n}"]`); const d = await dl; check(d.suggestedFilename() === n && readFileSync(await d.path()).equals(readFileSync(new URL('../../../fw/main/' + n, import.meta.url))), n + ' is byte for byte the compiled file'); }
    const l = await t.text('#licences'); for (const x of ['Matthew Conte', 'Amazon.com', 'Shiqi Yu', 'Vitaly Puzrin', 'Jean-loup Gailly', 'Espressif', 'heifer', 'Unicode', 'Mozilla Public License Version 2.0', 'Red Hat']) check(l.includes(x), 'notice: ' + x);
  },
};
let failed = 0; const want = process.argv.slice(2);
for (const name of Object.keys(TESTS).filter(n => !want.length || want.some(w => n.includes(w)))) {
  let t; log('== ' + name);
  try { await TESTS[name](async (...a) => (t = await setup(...a))); check(t.requests.every(u => u.startsWith('file://')), 'no network requests'); if (!process.env.PAGE) check(!t.errors.length, 'no script errors ' + t.errors.join()); }
  catch (e) { failed++; console.log(`FAILED ${name}: ${e.message.split('\n')[0]}`); if (t) log('notice:', await t.notice().catch(() => '')); } finally { await t?.browser.close(); }
}
console.log(failed ? `${failed} FAILED` : 'INSTALLER PAGE TESTS PASSED'); process.exit(failed ? 1 : 0);
