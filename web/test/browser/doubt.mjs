// SPDX-License-Identifier: MIT
// What the page says when it cannot know: a change that the frame has not confirmed, settings that nobody knows, a photo that may be another one (fourth review, Q7 and Q9): doubt.mjs [name...]
import { check } from './common.mjs';
import { A, B, frameOf, picture, run } from './frames.mjs';
import { crc32 } from 'node:zlib';
const BEGIN = 0x10, END = 0x12, LIST = 0x20, REORDER = 0x31, SETTINGS = 0x50, TIME = 0x51, RESET = 0x52, INFO = 1, count = (f, type) => f.app.log.filter(x => x === type).length, txt = s => [...new TextEncoder().encode(s)];
/** The next command of this type is carried out, or not, and the frame says that it had a problem with its memory. What it says about itself after that is how it is. */
const fails = (app, type, happens) => { const real = app.answer; app.answer = function (q) { if (q.type !== type) return real.call(this, q); app.answer = real; if (happens) real.call(this, q); return [6, ...txt('not confirmed: it could not be saved')]; }; };
/** The three ways in which a command can stay without a confirmation: an error, no answer, the cable. `now` is called when the frame can be asked again. */
const WAYS = {
  'the frame reports an error': async (t, f, type, happens, act) => { fails(f.app, type, happens); await act(); },
  'no answer comes': async (t, f, type, happens, act) => { f.app.lose = (q, when) => q.type === type && when === (happens ? 'out' : 'in'); await act(); await t.message(/confirmed|does not answer/, 9000); f.app.lose = () => false; },
  'the frame says nothing at all for a while': async (t, f, type, happens, act) => { let on = false; f.app.lose = (q, when) => (on ||= q.type === type) && when === (happens && q.type === type ? 'out' : 'in'); await act(); await t.message(/does not answer/, 15000); f.app.lose = () => false; },
  'the cable comes out': async (t, f, type, happens, act, meanwhile) => {
    f.app.lose = (q, when) => q.type === type && when === (happens ? 'out' : 'in') && (t.ctl.unplug(0), true); await act(); await t.wait(() => document.querySelector('#status-text').textContent === 'Not connected'); f.app.lose = () => false;
    await meanwhile(); await t.ctl.plug(0); await t.connected();
  } };
/** The settings as they stand in the form; null: nothing. */
const form = t => t.page.evaluate(() => { const f = document.querySelector('#settings').elements, r = [...f.interval].find(x => x.checked), tick = x => (x.indeterminate ? null : +x.checked); return { name: f.name.value, interval: r ? +r.value : null, daily_at: f.daily_at.value || null, shuffle: tick(f.shuffle), battery_mark: tick(f.battery_mark), on: !f.name.disabled }; });
const clock = m => `${String(Math.floor(m / 60)).padStart(2, '0')}:${String(m % 60).padStart(2, '0')}`, has = f => { const i = f.app.info; return { name: i.name, interval: i.interval, daily_at: clock(i.daily_at), shuffle: i.shuffle, battery_mark: i.battery_mark, on: true }; }, same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
const until = async (f, ms = 8000) => { for (const end = Date.now() + ms; !await f() && Date.now() < end;) await new Promise(r => setTimeout(r, 100)); return f(); };
const stored = f => f.app.photos.map(p => p.turns).join(), again = async t => { await t.ctl.unplug(0); await t.page.waitForTimeout(200); await t.ctl.plug(0); await t.connected(); };
/** Everything that the page says from now on, also what it says only for a moment. */
const listen = t => t.page.evaluate(() => { const n = document.querySelector('#notice'), l = window.__said = []; new MutationObserver(() => { const s = n.hidden ? '' : n.querySelector('span').textContent; if (s && s !== l.at(-1)) l.push(s); }).observe(n, { attributes: true, childList: true, subtree: true, characterData: true }); }), heard = t => t.page.evaluate(() => window.__said);
/** Another picture with the same CRC-32: some bytes are changed, and four others put that right. */
function twin(data) {
  const b = Buffer.from(data), want = crc32(b); for (let i = 100; i < 140; i++) b[i] ^= 0x55; const table = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xEDB88320 ^ n >>> 1 : n >>> 1; return n >>> 0; });
  let c = ~want >>> 0; for (let i = b.length - 1; i >= 204; i--) { const k = table.findIndex(x => x >>> 24 === c >>> 24); c = ((c ^ table[k]) << 8 | k ^ b[i]) >>> 0; }       // back from the end to right behind the four bytes
  const before = ~crc32(b.subarray(0, 200)) >>> 0; for (let i = 3; i >= 0; i--) { const k = table.findIndex(x => x >>> 24 === c >>> 24); c = ((c ^ table[k]) << 8 | k) >>> 0; } b.writeUInt32LE((c ^ before) >>> 0, 200); check(crc32(b) === want && !b.equals(Buffer.from(data)), 'another picture with the same checksum'); return Uint8Array.from(b);
}

const TESTS = {
  async 'Q9 nobody has heard that a photo arrived, then the same picture is sent upright'(on) {
    for (const lost of [false, true]) {
      const f = frameOf(A), t = await on([f]); await t.connect(); await picture(t, false); if (lost) { f.app.lose = (q, when) => when === 'out' && q.type === END; f.app.then = q => { if (q.type === END) t.ctl.unplug(0); }; }
      await t.page.click('#send'); if (lost) { await t.page.waitForSelector('#queue .state.bad'); f.app.lose = () => false; f.app.then = () => {}; await t.ctl.plug(0); await t.connected(); } else await t.page.waitForSelector('#queue .state.ok');
      await t.quiet(300); await t.close(); await t.page.click('#clear-queue'); await picture(t, true); await t.page.click('#send'); await t.quiet(); const [c] = await t.cards(), up = f.app.photos.filter(p => p.turns % 2);
      check(!c.ok || up.length === 1, `${lost ? 'the first answer got lost' : 'as usual'}: the upright one is called "${c.text}". On the frame, by the side that is up: ${stored(f)}`); check(c.ok && f.app.photos.length === 2 && count(f, BEGIN) === 2, `both are there, each once: ${await t.notice()}`); await t.browser.close();
    }
  },
  async 'Q9 what is marked as sent is looked at on the frame itself when it is connected again'(on) {
    const f = frameOf(A), t = await on([f]); await t.connect(); await picture(t, false); await t.add('tree'); await t.page.click('#send'); await t.wait(() => document.querySelectorAll('#queue .state.ok').length === 2); await t.quiet(); const mine = f.app.photos.map(p => ({ ...p })), marks = async () => (await t.cards()).filter(c => c.ok).map(c => c.name).join() || 'none';
    await again(t); check(await until(async () => await marks() === 'wide,tree'), 'nothing has changed. Marked as sent: ' + await marks()); check(count(f, BEGIN) === 2, 'and nothing was sent again');
    const put = async change => { await t.ctl.unplug(0); f.app.photos = mine.map(p => ({ ...p })); change(f.app.photos); await t.ctl.plug(0); await t.connected(); await t.quiet(300); };
    const other = async (what, change, left) => {
      if (await marks() !== 'wide,tree') { await put(() => {}); await t.page.click('#send'); check(await until(async () => await marks() === 'wide,tree') && count(f, BEGIN) === 2, 'the old ones are there again, and "Send" finds them'); await t.quiet(300); }
      await put(change); check(await until(async () => await marks() === left), `${what}. Marked as sent: ${await marks()}`);
    };
    await other('Another computer has replaced the first one by the same picture upright, and it has the same number', l => { l[0].turns = 1; }, 'tree');
    await other('or by another picture with the same checksum', l => { l[0].data = twin(l[0].data); }, 'tree');
    await other('or it has sent the same two again, and they have other numbers', l => { l.forEach(p => { p.id += 7; }); l.reverse(); }, 'wide,tree');
  },
  async 'Q9 nobody can say whether a photo that was sent is still there'(on) {
    for (const [what, sick, well] of [['the photo cannot be read', p => { p.dead = true; }, p => { p.dead = false; }], ['its notes cannot be read', p => { p.headless = true; }, p => { p.headless = false; }]]) {
      const f = frameOf(A), t = await on([f]), card = async () => (await t.cards())[0]; await t.connect(); await t.add('tree'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); await t.quiet(); await t.ctl.unplug(0); check((await card()).ok, 'without the frame it stays what it was: sent to that frame'); sick(f.app.photos[0]); await t.ctl.plug(0); await t.connected(); await t.quiet(300);
      let c = await card(); check(!c.ok && c.bad && /cannot say/.test(c.text), `${what}, and the page does not call it sent: ${c.text}`); await t.page.click('#send'); const n = await t.message(/cannot say/); check(/cannot say/.test(n) && await t.isBad() && f.app.photos.length === 1 && count(f, BEGIN) === 1, `"Send": it is not stored a second time (${f.app.photos.length}): ${n}`);
      well(f.app.photos[0]); await t.close(); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(f.app.photos.length === 1 && count(f, BEGIN) === 1, 'and when it can be read again, it is found there: ' + await t.notice()); await t.browser.close();
    }
  },
  async 'Q9 deleted on the page "On the frame", and quickly back to the list'(on) {
    const f = frameOf(A), t = await on([f]); await t.connect(); await t.add('tree', 'house'); await t.page.click('#send'); await t.wait(() => document.querySelectorAll('#queue .state.ok').length === 2); await t.quiet(); await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 2); await t.quiet(300);
    f.app.slow = q => (q.type === INFO || q.type === LIST ? 300 : 0); await t.page.click('#gallery .item:first-child .danger'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.tab('photos'); await t.quiet(1200); f.app.slow = () => 0; const l = (await t.cards()).map(c => c.ok).join();
    check(f.app.photos.length === 1 && l === 'false,true', 'one is on the frame, and that one is marked as sent: ' + (await t.cards()).map(c => c.name + ' ' + c.text).join('; '));
  },
  async 'Q7 the frame does not confirm new settings'(on) {
    for (const [what, way] of Object.entries(WAYS)) for (const happens of [false, true]) {
      const f = frameOf(A, { name: 'Anna', interval: 3600, shuffle: 0 }, 2), t = await on([f]), where = `${what}, and the change ${happens ? 'has happened' : 'has not happened'}`; await t.connect(); await t.tab('settings'); await t.quiet(300); check(same(await form(t), has(f)), 'the form shows what the frame has');
      await way(t, f, SETTINGS, happens, async () => { await t.page.fill('[name=name]', 'Kitchen'); await t.page.check('[name=interval][value="14400"]'); await t.page.check('[name=shuffle]'); await t.page.click('#settings [type=submit]'); }, async () => {
        const x = await form(t), n = await t.notice(); check(!x.on && !x.name && x.interval === null && x.shuffle === null, `${where}: no frame, so the form shows nothing: ${JSON.stringify(x)}`); check(/has not confirmed the new settings/.test(n) && /disconnected/.test(n) && await t.isBad(), 'the page says so: ' + n); });
      check((f.app.info.name === 'Kitchen') === happens, 'so it is on the frame'); check(await until(async () => same(await form(t), has(f))), `${where}: the form shows what the frame has now: ${JSON.stringify(await form(t))}`);
      const n = await t.message(/has not confirmed .*how it is now/, 9000); check(/has not confirmed the new settings/.test(n) && /how it is now/.test(n) && await t.isBad() && !/could not save|Saved|disconnected|Unplug/.test(n), 'and the message is: ' + n);
      check(/ problem with its memory\. .* leave it alone until tomorrow, and try once more\.$/.test(n) === (what === 'the frame reports an error') && !(what !== 'the frame reports an error' && /tomorrow/.test(n)), 'to wait until tomorrow is only said if its memory had a problem');
      if (!happens) { await t.page.fill('[name=name]', 'Kitchen'); await t.page.click('#settings [type=submit]'); check(/^Saved/.test(await t.message(/Saved/)) && f.app.info.name === 'Kitchen', 'tried again: ' + await t.notice()); } await t.browser.close();
    }
  },
  async 'Q7 the frame does not confirm a new order'(on) {
    const titles = t => t.page.$$eval('#gallery .name', l => l.map(x => x.textContent.slice(6)).join('')), order = f => f.app.photos.map(p => p.id).join('');
    for (const [what, way] of Object.entries(WAYS)) for (const happens of [false, true]) {
      const f = frameOf(A, {}, 3), t = await on([f]), where = `${what}, and the change ${happens ? 'has happened' : 'has not happened'}`; await t.connect(); await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 3); await t.quiet(300);
      await way(t, f, REORDER, happens, () => t.page.click('#gallery .item:first-child button[title=Later]'), async () => check(!await titles(t), 'no frame, no photos shown'));
      check(order(f) === (happens ? '213' : '123'), 'so it is on the frame'); check(await until(async () => await titles(t) === order(f), 12000), `${where}: the page shows the order that the frame has: ${await titles(t)}`);
      const n = await t.message(/has not confirmed .*how it is now/, 9000); check(/has not confirmed the new order/.test(n) && await t.isBad() && !/disconnected|Unplug/.test(n), 'and the message is: ' + n); check(await titles(t) === order(f), 'which is still so: ' + await titles(t)); await t.browser.close();
    }
  },
  async 'what was typed in the settings comes back with the frame, and is not taken for saved'(on) {
    const unsaved = t => t.page.isVisible('#unsaved'), blank = x => !x.on && !x.name && x.interval === null; let n = '';
    for (const [what, away, back] of [
      ['the cable comes out and goes in again', async t => { await t.ctl.unplug(0); await t.wait(() => /Not connected/.test(document.querySelector('#status-text').textContent)); }, async t => { await t.ctl.plug(0); await t.connected(); }],
      ['the frame does not answer for a while', async (t, f) => { f.app.lose = () => true; await t.page.click('#show-info'); await t.message(/does not answer/, 15000); }, async (t, f) => { f.app.lose = () => false; await t.message(/how it is now/, 9000); }],
      ['another frame is connected meanwhile', async t => { await t.ctl.unplug(0); await t.ctl.plug(1); await t.wait(() => /Ben/.test(document.querySelector('#status-text').textContent), null, 9000); await t.quiet(300); const x = await form(t); check(x.name === 'Ben' && x.interval === 86400 && !await unsaved(t), `the other one has its own settings: ${JSON.stringify(x)}`); await t.ctl.unplug(1); await t.wait(() => /Not connected/.test(document.querySelector('#status-text').textContent)); }, async t => { await t.ctl.plug(0); await t.connected(); }]]) {
      const f = frameOf(A, { name: 'Anna', interval: 86400 }, 2), g = frameOf(B, { name: 'Ben', interval: 86400 }, 1), t = await on([f, g], { granted: [0, 1], present: [0] }); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), [A, B].join()); await t.page.click('#connect'); await t.connected(); await t.tab('settings'); await t.quiet(300);
      await t.page.fill('[name=name]', 'Kitchen'); await t.page.check('[name=interval][value="3600"]'); await t.page.check('[name=shuffle]'); check(await unsaved(t), 'three things are typed, and not saved'); await away(t, f); const x = await form(t); check(blank(x), `${what}: nobody knows its settings now, so none are shown: ${JSON.stringify(x)}`); await back(t, f); await t.quiet(300);
      const y = await form(t); check(y.name === 'Kitchen' && y.interval === 3600 && y.shuffle === 1 && await unsaved(t) && f.app.info.name === 'Anna', `and then what was typed is there again: ${JSON.stringify(y)}, "Not saved yet": ${await unsaved(t)}`); await t.close(); await t.page.click('#settings [type=submit]'); n = await t.message(/Saved/); const i = f.app.info;
      check(/^Saved on the frame\.$/.test(n) && i.name === 'Kitchen' && i.interval === 3600 && i.shuffle === 1 && !await unsaved(t) && g.app.info.name === 'Ben', `"Save": ${n} The frame has ${i.name}, ${i.interval}, ${i.shuffle}`); await t.browser.close();
    }
    const f = frameOf(A, { name: 'Anna' }, 2), t = await on([f]); await t.connect(); await t.tab('settings'); await t.page.fill('[name=name]', 'Kitchen'); await t.ctl.unplug(0); await t.wait(() => /Not connected/.test(document.querySelector('#status-text').textContent)); f.app.info.name = 'Hall'; await t.ctl.plug(0); await t.connected(); n = await t.message(/have changed/);
    check(/^The settings of the frame have changed since you typed yours, which were not saved\./.test(n) && await t.isBad() && (await form(t)).name === 'Hall' && !await unsaved(t), `another computer has changed them meanwhile: ${n} The form: ${(await form(t)).name}`);
  },
  async 'the frame is connected by itself while the window "Connect the frame" is open: the window goes, and whoever waited for it goes on'(on) {
    const start = async () => { const f = frameOf(A), t = await on([f]); await t.connect(); await t.add('one'); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); return [t, f]; }, out = async t => { await t.quiet(300); await t.ctl.unplug(0); await t.wait(() => /Not connected/.test(document.querySelector('#status-text').textContent)); await t.close(); };
    const open = t => t.page.evaluate(() => document.querySelector('#help').open), gone = t => until(async () => !await open(t), 9000), said = async t => (await t.cards()).map(c => c.text).join('; ');
    let [t, f] = await start(); await out(t); await t.page.click('#connect'); await t.page.waitForSelector('#help[open]'); await t.ctl.plug(0); await t.connected(); check(await gone(t), '"Connect frame" waits for a frame, and then it is plugged in: the window is gone');
    await out(t); await t.add('two'); await t.page.click('#send'); await t.page.waitForSelector('#help[open]'); await t.ctl.plug(0); await t.connected(); check(await gone(t), '"Send" waits for one: the window is gone'); await until(async () => (await t.cards()).every(c => c.ok), 9000); check(f.app.photos.length === 2 && (await t.cards()).every(c => c.ok), `and it goes on: ${f.app.photos.length} photos on the frame. ${await said(t)}`);
    // The browser's own list is open when that happens: somebody is choosing there. So the window stays, and what is chosen counts, also if it is another frame than the one that has come by itself
    const list = (t, i = 0) => t.ctl.pick(i).then(() => t.page.evaluate(() => { const real = navigator.serial.requestPort; navigator.serial.requestPort = () => new Promise((yes, no) => { window.__list = { chosen: () => real().then(yes, no), closed: () => no(new DOMException('No port selected by the user.', 'NotFoundError')) }; navigator.serial.requestPort = real; }); })), ends = (t, how) => t.page.evaluate(k => window.__list[k](), how);
    for (const how of ['closed', 'chosen']) {
      const n = f.app.photos.length; await out(t); await t.add(how); await list(t); await t.page.click('#send'); await t.choose(); await t.ctl.plug(0); await t.connected(); await t.page.waitForTimeout(500); check(await open(t) && f.app.photos.length === n, 'the frame is connected while the list of the browser is open: the window stays, and nothing is sent yet');
      await ends(t, how); check(await gone(t), `the list is closed, ${how === 'closed' ? 'and nothing was chosen' : 'and this frame was chosen'}: the window goes`); await until(async () => (await t.cards()).every(c => c.ok), 9000); check(f.app.photos.length === n + 1 && (await t.cards()).every(c => c.ok), `and it goes on: ${await said(t)}`);
    }
    // A list that belongs to a window which is not there any more
    for (const how of ['chosen', 'closed']) { await out(t); await list(t); await t.page.click('#connect'); await t.choose(); await t.page.click('#help-cancel'); await t.page.click('#connect'); await t.page.waitForSelector('#help[open]'); await ends(t, how); await t.page.waitForTimeout(300); check(await open(t) && !await t.text('#help-more') && !await t.notice(), `it is ${how} late: the window that is open now stays as it is`); await t.ctl.plug(0); await t.connected(); check(await gone(t), 'and goes as usual'); }
    await t.browser.close();
    for (const slow of [0, 900]) {
      const anna = frameOf(A, { name: 'Anna' }), ben = frameOf(B, { name: 'Ben' }); t = await on([anna, ben], { granted: [0], present: [1] }); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), A); await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); await t.add('one', 'two'); await list(t, 1); await t.page.click('#send'); await t.choose();
      anna.app.slow = q => (q.type === INFO ? slow : 0); await t.ctl.plug(0); await (slow ? t.page.waitForTimeout(700) : t.connected()); await ends(t, 'chosen'); await until(async () => (await t.cards()).every(c => c.ok), 15000);
      check(!anna.app.photos.length && ben.app.photos.length === 2 && /Ben/.test(await t.text('#status-text')), `Ben is chosen, and ${slow ? 'Anna is just being connected' : 'Anna has been connected'} by herself meanwhile: Anna has ${anna.app.photos.length} photos, Ben ${ben.app.photos.length}. "${await t.text('#status-text')}", "${await t.notice()}"`); await t.browser.close();
    }
    // "Cancel" is "Cancel", also in the moment in which the frame is connected already and only gets the time. What was sent before is looked at all the same
    [t, f] = await start(); await out(t); await t.add('two'); await t.page.click('#send'); await t.page.waitForSelector('#help[open]'); f.app.slow = q => (q.type === TIME ? 1200 : 0); await t.ctl.plug(0); await t.wait(() => !/Not connected|Connecting/.test(document.querySelector('#status-text').textContent), null, 9000); check(await open(t), 'the frame is just being connected'); await t.page.click('#help-cancel');
    await until(async () => (await t.cards())[0].ok, 9000); await t.quiet(300); check(f.app.photos.length === 1 && await said(t) === '✓ Sent to the frame; Ready to send', `"Cancel": nothing is sent. ${await said(t)}`);
  },
  async 'a name that the frame cannot have as it was typed: the page says how it is there, and why'(on) {
    const f = frameOf(A, { name: 'Anna' }), t = await on([f]); await t.connect(); await t.tab('settings');
    for (const [name, there, why] of [['Kitchen', 'Kitchen', /^Saved on the frame\.$/], ['Oma "Lisl" & Opa', 'Oma Lisl & Opa', /^Saved on the frame\. Its name there is "Oma Lisl & Opa": the signs " and \\ cannot be in it\.$/], ['Кухня нашей бабушки', 'Кухня нашей бабу', /^Saved on the frame\. Its name there is "Кухня нашей бабу": there is no room for a longer one\.$/], ['"', '', /^Saved on the frame\. Its name there is empty: the signs/]]) {
      await t.close(); await t.page.fill('[name=name]', name); await t.page.click('#settings [type=submit]'); const n = await t.message(/Saved/); check(why.test(n) && !await t.isBad() && f.app.info.name === there && (await form(t)).name === there, `typed ${name}: ${n} On the frame: "${f.app.info.name}", in the form: "${(await form(t)).name}"`);
    }
  },
  async 'the clock of the computer is wrong: the page says what it shows, and what to do'(on) {
    const f = frameOf(A), t = await on([f]), real = f.app.answer; let bad = 0; f.app.answer = function (q) { return q.type === TIME && new DataView(q.payload.buffer, q.payload.byteOffset).getUint32(0, true) < 1735689600 ? (bad++, [1, ...txt('bad time')]) : real.call(this, q); };      // as the frame does: schedule_core.h, CLOCK_MIN_S
    await t.page.addInitScript(() => { const D = Date, off = D.UTC(2021, 5, 1, 12) - D.now(); window.Date = class extends D { constructor(...a) { if (a.length) super(...a); else super(D.now() + off); } static now() { return D.now() + off; } }; }); await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); await t.connect(); const n = await t.message(/confirmed/); await t.quiet(300);
    check(bad === 1 && /has not confirmed the time of this computer\. The clock of this computer says .*2021/.test(n) && /set its date, time and time zone right/.test(n) && !/bad time/.test(n) && await t.isBad(), n);
  },
  async 'Q7 the frame does not confirm the time'(on) {
    const f = frameOf(A), t = await on([f]); fails(f.app, TIME, true); const n0 = () => count(f, INFO); await t.connect(); const n = await t.message(/confirmed/); await t.quiet(300); check(!/could not be set|cannot be set/.test(n), 'nobody knows whether it was set: ' + n); check(/has not confirmed the time/.test(n) && /Next change/.test(n) && await t.isBad(), 'the page says that, and where to look');
    check(f.app.log.lastIndexOf(INFO) > f.app.log.indexOf(TIME), `the frame was asked afterwards how it is (${n0()})`); check(count(f, TIME) === 1, 'it is not tried again every few seconds'); await again(t); await t.quiet(300); check(count(f, TIME) === 2 && !/confirmed/.test(await t.notice()), 'but with the next connection, and then it is confirmed: ' + (await t.notice() || 'no message'));
  },
  async 'Q7 settings that nobody knows are not shown as the usual ones'(on) {
    for (const [what, info] of [['a frame of 1.3, which sends the usual ones in their place', { fw: '1.3.0', settings_ok: false }], ['a frame of 1.4, which leaves them out', { settings_ok: false }]]) {
      if (process.env.PAGE && !info.fw) continue;                                // older pages do not know such a frame
      const f = frameOf(A, info, 2), t = await on([f]); await t.connect(); await t.tab('settings'); await t.quiet(300); const x = await form(t); check(!x.on && !x.name && [x.interval, x.daily_at, x.shuffle, x.battery_mark].every(v => v === null), `${what}: the form shows none: ${JSON.stringify(x)}`);
      check(/settings of the frame cannot be read/.test(await t.notice()) && /nobody knows them/.test(await t.page.innerText('#settings-broken')), 'and says why: ' + await t.page.innerText('#settings-broken')); check(!count(f, TIME), 'its clock is left alone');
      // The way out, with its consequences. What the frame can read again before that is not thrown away
      await t.page.click('#settings-reset'); await t.page.waitForSelector('#ask[open]'); check(/no name, a new photo every day at 08:00, in order/.test(await t.text('#ask p')), 'the question: ' + await t.text('#ask p')); const found = { settings_ok: true, name: 'Anna', interval: 7200, daily_at: 480, shuffle: 1, battery_mark: 1 };
      Object.assign(f.app.info, found); await t.yes(); let n = await t.message(/Nothing was reset/); check(/can read its settings again/.test(n) && !count(f, RESET) && f.app.info.name === 'Anna', 'meanwhile they can be read again: ' + n); check(await until(async () => same(await form(t), has(f))), 'and the form shows them');
      Object.assign(f.app.info, info); await t.wait(() => !document.querySelector('#settings-broken').hidden, null, 9000);
      const k = count(f, TIME); await t.page.click('#settings-reset'); await t.page.waitForSelector('#ask[open]'); await t.yes(); n = await t.message(/were reset/); check(/were reset/.test(n) && count(f, RESET) === 1 && has(f).name === '' && has(f).interval === 86400 && same(await form(t), has(f)), 'reset: ' + n); check(count(f, TIME) === k + 1, 'and the frame gets the time and the hours of this place again, which were among them'); await t.browser.close();
    }
  },
  async 'Q7 a reset that is not confirmed, and what only stands in the form'(on) {
    const f = frameOf(A, { settings_ok: false }, 1), t = await on([f]), unsaved = () => t.page.isVisible('#unsaved'); await t.connect(); await t.tab('settings'); await t.quiet(300); check(!await unsaved(), 'nobody knows the settings, so nothing is called "not saved"'); fails(f.app, RESET, false); await t.page.click('#settings-reset'); await t.page.waitForSelector('#ask[open]'); await t.yes(); let n = await t.message(/confirmed/, 9000);
    check(/has not confirmed the reset of its settings/.test(n) && await t.isBad() && !(await form(t)).on && await t.page.isVisible('#settings-broken'), 'the reset is not confirmed, and the form shows still none: ' + n); await t.page.click('#settings-reset'); await t.page.waitForSelector('#ask[open]'); await t.yes(); n = await t.message(/were reset/); check(/were reset/.test(n) && same(await form(t), has(f)), 'once more: ' + n);
    await t.page.fill('[name=name]', 'Anna'); check(await unsaved(), 'something is typed: "Not saved yet"'); await t.page.waitForTimeout(6000); check((await form(t)).name === 'Anna' && await unsaved(), 'it stays while the frame says the same as before'); await t.page.fill('[name=name]', ''); check(!await unsaved(), 'typed back: it is what the frame has');
    await t.page.fill('[name=name]', 'Anna'); f.app.info.interval = 3600; f.app.info.name = 'Ben'; check(await until(async () => same(await form(t), has(f)), 9000) && !await unsaved(), 'another computer has changed them: the form shows that, and not half of each');
    await t.page.fill('[name=name]', 'Kitchen'); await t.page.click('#settings [type=submit]'); n = await t.message(/Saved/); check(/^Saved on the frame\.$/.test(n) && !await unsaved() && f.app.info.name === 'Kitchen' && f.app.info.interval === 3600, n);
    await t.page.fill('[name=name]', 'Bath'); await t.ctl.unplug(0); await t.wait(() => document.querySelector('#status-text').textContent === 'Not connected'); check(!(await form(t)).on && !(await form(t)).name && !await unsaved(), 'without the frame nothing is shown as its settings');
  },
  async 'Q7 the frame has not kept all of it'(on) {
    const f = frameOf(A, {}, 1), t = await on([f]); await t.connect(); await t.tab('settings'); f.app.saved = () => { f.app.info.interval = 86400; }; await t.page.check('[name=interval][value="3600"]'); await t.page.click('#settings [type=submit]'); const n = await t.message(/not kept|Saved/); check(/has not kept all of it/.test(n) && await t.isBad() && same(await form(t), has(f)), `its answer says something else than what was sent: ${n} The form: ${JSON.stringify(await form(t))}`);
  },
  async 'a photo that cannot be read, and the round waits for it'(on) {
    const f = frameOf(A, { blocked: 2, unreadable: 1 }, 3), t = await on([f]); f.app.photos[1].dead = true; await t.connect(); await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 3); await t.quiet(500); const cards = () => t.page.$$eval('#gallery .item', l => l.map(e => ({ text: e.querySelector('.state').textContent, bad: e.querySelector('.state').classList.contains('bad') }))), [one, two, three] = await cards();
    check(two.bad && /^Photo 2 of 3\. .*cannot read it now, and waits with the next photo because of it\./.test(two.text) && /Delete it here/.test(two.text) && /send it again/.test(two.text), 'its card says what is the matter, and what to do: ' + two.text); check(![one, three].some(c => c.bad), 'the others do not'); let n = await t.notice(); check(/waits with the next photo/.test(n) && /marked there/.test(n) && await t.isBad() && !/leaves/.test(n), 'on top: ' + n);
    await t.tab('photos'); await t.add('tree'); await t.close(); await t.page.click('#send'); n = await t.message(/sent/); check(/^1 photo was sent\./.test(n) && /waits with the next photo/.test(n) && await t.isBad(), 'something else has worked, and it is still told: ' + n);
    await t.close(); await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 4); check((await cards())[1].bad, 'it stays marked while it can be deleted'); f.app.then = q => { if (q.type === 0x30) Object.assign(f.app.info, { blocked: 0, unreadable: 0 }); }; await t.page.click('#gallery .item:nth-child(2) .danger'); await t.page.waitForSelector('#ask[open]'); await t.yes(); await t.wait(() => document.querySelectorAll('#gallery .item').length === 3); await t.quiet(300); check(!(await cards()).some(c => c.bad) && !await t.notice(), 'deleted, and nothing is left to say ' + await t.notice());
    // it can be read again
    f.app.photos[0].dead = true; Object.assign(f.app.info, { blocked: f.app.photos[0].id, unreadable: 1 }); check(await until(async () => (await cards())[0]?.bad), 'another one: ' + (await cards())[0].text); f.app.photos[0].dead = false; Object.assign(f.app.info, { blocked: 0, unreadable: 0 }); check(await until(async () => !(await cards())[0]?.bad && !await t.notice()), 'and it can be read again: ' + ((await cards())[0].text || 'nothing on its card'));
  },
  async 'the answer with the list, or with a picture, gets lost: it is asked for again without a click'(on) {
    for (const [what, type] of [['the list', LIST], ['a picture', 0x21]]) {
      const f = frameOf(A, {}, 3), t = await on([f]); await t.connect(); await t.quiet(300); let n = 0; f.app.lose = (q, when) => when === 'out' && q.type === type && ++n <= 2; await listen(t); await t.tab('frame'); await until(async () => (await heard(t)).some(s => /not answer/.test(s)), 15000);      // twice: then the page gives up
      const said = (await heard(t)).join(' -> '); check(/does not answer/.test(said) && !/try again/.test(said), `${what} does not come: ${said}`); const there = () => t.page.$$eval('#gallery canvas', l => l.filter(c => c.getContext('2d').getImageData(200, 150, 1, 1).data[3]).length);
      check(await until(async () => await there() === 3, 12000), `then the frame answers again, and the page shows its photos, with their pictures: ${await there()}`); check(await until(async () => !await t.notice()), 'and has nothing to complain about: ' + (await t.notice() || 'no message')); await t.browser.close();
    }
  },
  async 'the frame has confirmed it, and only the question after that gets no answer: nobody is told to do it once more'(on) {
    const [SHOW, DELETE, CLEAR] = [0x40, 0x30, 0x32], again = /try again|once more|for a moment/, yes = async t => { await t.page.waitForSelector('#ask[open]'); await t.yes(); }, titles = t => t.page.$$eval('#gallery .name', l => l.map(e => e.textContent).join()), gallery = async t => { await t.tab('frame'); await t.wait(() => document.querySelectorAll('#gallery .item').length === 3); await t.quiet(300); };
    for (const [what, type, says, act, shows] of [
      ['"Show next photo"', SHOW, 'that it shows the next photo', t => t.page.click('#show-next')], ['"Show now"', SHOW, 'that it shows this photo', t => t.page.click('#gallery .item:not(.showing) .row button:not([disabled])')], ['another order', REORDER, 'the new order', t => t.page.click('#gallery .item:first-child button[title=Later]'), async t => await titles(t) === 'photo 2,photo 1,photo 3'],
      ['"Delete"', DELETE, 'that the photo is deleted', async t => { await t.page.click('#gallery .item:first-child .danger'); await yes(t); }, async t => await titles(t) === 'photo 2,photo 3'], ['"Delete all"', CLEAR, 'that everything is deleted', async t => { await t.page.click('#clear'); await yes(t); }, async t => !await titles(t)],
      ['the info page', SHOW, 'that it shows the info page', async t => { await t.tab('settings'); await t.page.click('#show-info'); }], ['"Save"', SETTINGS, 'the new settings', async t => { await t.tab('settings'); await t.page.fill('[name=name]', 'Kitchen'); await t.page.click('#settings [type=submit]'); }, async (t, f) => (await form(t)).name === 'Kitchen' && f.app.info.name === 'Kitchen'],
      ['"Reset"', RESET, 'the reset of its settings', async t => { await t.tab('settings'); await t.page.click('#settings-reset'); await yes(t); }, async (t, f) => same(await form(t), has(f)) && !f.app.info.name],
      ['a photo is sent', END, null, async t => { await t.add('tree'); await t.page.click('#send'); }, async t => (await t.cards())[0].ok]]) {
      const f = frameOf(A, { name: 'Anna', ...(type === RESET && { settings_ok: false }) }, 3), t = await on([f]); await t.connect(); if (says && ![SETTINGS, RESET].includes(type)) await gallery(t); await t.quiet(300); await t.close(); let after = false, n = 0; const was = count(f, type), done = says ? `The frame has confirmed ${says}.` : '1 photo sent and checked.';
      f.app.then = q => { after ||= q.type === type; }; f.app.lose = (q, when) => when === 'out' && after && q.type === INFO && n++ < 2; await listen(t); await act(t); await t.wait(d => { const l = window.__said, k = l.findIndex(s => /not answer/.test(s)); return k >= 0 && l.length > k + 1; }, null, 20000).catch(() => {}); await t.quiet(300);
      const all = await heard(t), one = all.find(s => /not answer/.test(s)) ?? '', two = await t.notice(); check(n >= 2 && one.startsWith(done) && /does not answer/.test(one) && !all.some(s => again.test(s)), `${what}, and the next answer does not come: ${all.join(' -> ')}`);
      check(two.startsWith(done) && !/not answer/.test(two) && !await t.isBad(), `then the frame answers: ${two}`); check(count(f, type) === was + 1, 'it was told so once');
      if (shows) check(await until(() => shows(t, f)), 'and the page shows how it is now'); await t.browser.close();
    }
    // Nobody has clicked for this: the time is set as soon as the frame is connected
    const f = frameOf(A, {}, 1), t = await on([f]); let n = 0; f.app.lose = (q, when) => when === 'out' && q.type === INFO && f.app.log.includes(TIME) && n++ < 2; await listen(t); await t.page.click('#connect'); await t.choose(); await until(async () => n >= 2 && !await t.notice() && (await heard(t)).length, 15000); await t.quiet(300); const all = await heard(t);
    check(n >= 2 && all.every(s => /^The frame does not answer/.test(s)) && !await t.notice() && count(f, TIME) === 1, `the time is set, and the next answer does not come: ${all.join(' -> ')}. Then the frame answers: ${await t.notice() || 'no message'}`);
  },
  async 'connected is connected: while the frame is still given the time, the gallery does not ask for a frame'(on) {
    const f = frameOf(A, {}, 3), t = await on([f]); let asked = 0; f.app.slow = q => (q.type === TIME ? (asked++, 1500) : 0); await t.tab('frame'); check(/^Connect the frame/.test(await t.text('#gallery')), 'before: ' + await t.text('#gallery')); await t.page.click('#connect'); await t.choose(); await t.connected(); await until(() => asked);
    check(asked === 1 && /^Reading the photos/.test(await t.text('#gallery')), `the frame has not answered to the time yet: ${await t.text('#status-text')} | ${await t.text('#gallery')}`); check(await until(async () => await t.page.locator('#gallery .item').count() === 3), 'and then its photos are there');
  },
  async 'the list of photos is lost: first what helps, and "Delete all" after that'(on) {
    const f = frameOf(A, { store: 'error', lost: true }, 3), t = await on([f]); await t.page.click('#connect'); await t.choose(); const n = await t.message(/list of photos/), where = ['Nothing is deleted', 'Unplug it, wait a minute', 'press its button', 'connect it again', 'Only if this message is still there', '"Delete all"', 'Everything in its photo memory is erased'].map(x => n.indexOf(x)); check(where.every((x, k) => x > (where[k - 1] ?? 0)) && await t.isBad(), n);
    await t.tab('frame'); check(await t.page.isEnabled('#clear') && /damaged or cannot be read now/.test(await t.text('#gallery')), 'the way out is there: ' + await t.text('#gallery')); await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); const q = await t.text('#ask p'); check(/Have you unplugged the frame, waited a minute/.test(q) && /send your photos again/.test(q) && /cannot be undone/.test(q), 'the question: ' + q); await t.page.click('#ask [value=no]');
    // unplugged, and it can read its list again: nothing is erased, not even with a question that was asked before
    await t.page.click('#clear'); await t.page.waitForSelector('#ask[open]'); Object.assign(f.app.info, { store: 'ok', lost: false }); await t.yes(); const m = await t.message(/have changed/); check(/Nothing was deleted/.test(m) && f.app.photos.length === 3 && !count(f, 0x32), 'meanwhile it can read them again: ' + m); check(await until(async () => await t.page.locator('#gallery .item').count() === 3), 'and there they are');
  },
  async 'no photo is sent to a frame that does not take any now'(on) {
    for (const [what, says, tells, later] of [['it is getting ready', { store: 'new' }, /getting ready for its first photos/, { store: 'ok' }], ['nobody knows its settings', { settings_ok: false }, /settings of the frame cannot be read.*takes no new photos/, { settings_ok: true }], ['its new version is still checking itself', { update: 'trial' }, /not finished checking/, { update: 'confirmed' }]]) {
      const f = frameOf(A), t = await on([f]); await t.connect(); await t.add('tree'); await t.quiet(300); Object.assign(f.app.info, says); await t.page.evaluate(() => document.querySelector('#send').click()); const n = await t.message(tells);      // the page has not heard of it when "Send" is clicked
      check(!count(f, BEGIN) && /^Nothing was sent\./.test(n) && tells.test(n) && await t.isBad() && (await t.cards())[0].text === 'Ready to send', `${what}: ${n}`); check(!/sent and checked/.test(n), 'nothing is called sent'); await t.quiet(300); check(!count(f, BEGIN) && (await t.page.isDisabled('#send') || says.settings_ok === false || says.update), '"Send" is not offered now, or says so again'); Object.assign(f.app.info, later); await t.wait(() => !document.querySelector('#send').disabled, null, 9000); await t.close(); await t.page.click('#send'); await t.page.waitForSelector('#queue .state.ok'); check(f.app.photos.length === 1, 'and later it is sent: ' + await t.notice()); await t.browser.close();
    }
  },
};
await run(TESTS, 'PAGE IN DOUBT: PASSED');
