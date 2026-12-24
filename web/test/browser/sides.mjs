// SPDX-License-Identifier: MIT
// Upright photos, and which side of the frame is up: sides.mjs [name...]
import { check } from './common.mjs';
import { A, B, frameOf, picture, run } from './frames.mjs';
const BEGIN = 0x10, END = 0x12, DELETE = 0x30, REORDER = 0x31, count = (f, type) => f.app.log.filter(x => x === type).length, txt = s => [...new TextEncoder().encode(s)];
const turns = f => f.app.photos.map(p => p.turns).join(), titles = f => f.app.photos.map(p => new TextDecoder().decode(Uint8Array.from(p.title))).join();
const until = async (f, ms = 8000) => { for (const end = Date.now() + ms; !await f() && Date.now() < end;) await new Promise(r => setTimeout(r, 100)); return f(); };
/** The dots of a picture as the screen shows them, one after the other. */
const dots = frame => [...frame].flatMap(b => [b >> 6 & 3, b >> 4 & 3, b >> 2 & 3, b & 3]).join('');
const chosen = t => t.page.$eval('[name=side]:checked', e => e.value), side = async (t, n) => { await t.tab('settings'); await t.page.check(`[name=side][value="${n}"]`); await t.tab('photos'); };
const sent = async (t, n) => { await t.page.click('#send'); await t.wait(n => document.querySelectorAll('#queue .state.ok').length === n, n); await t.quiet(300); };
const asked = async t => { await t.page.waitForSelector('#ask[open]', { timeout: 8000 }).catch(() => {}); return await t.page.isVisible('#ask') ? `${await t.text('#ask h2')} ${await t.text('#ask p')}` : `(nothing is asked. ${await t.notice()})`; };
/** The gallery: 1 for every photo of which it says that it stands on its head. */
const heads = async (t, n) => { await t.tab('frame'); await t.wait(n => document.querySelectorAll('#gallery .item').length === n, n, 9000).catch(() => {}); await t.quiet(300); return t.page.$$eval('#gallery .item', l => l.map(e => +/on its head/.test(e.innerText)).join('')); };
/** The next command of this type is refused. `happens`: it was carried out all the same. */
const refuses = (app, type, happens) => { const real = app.answer; app.answer = function (q) { if (q.type !== type) return real.call(this, q); app.answer = real; if (happens) real.call(this, q); return [6, ...txt('not confirmed: it could not be saved')]; }; };

const TESTS = {
  async 'sent again for the other side: the old ones are marked, and after a yes the new ones take their places'(on) {
    const f = frameOf(A), t = await on([f]); await t.connect(); await picture(t, true); await t.add('tree'); await picture(t, true, 1); await t.add('house'); await sent(t, 4); const was = f.app.photos.map(p => ({ ...p })), names = titles(f); check(turns(f) === '1,0,1,0', 'four photos, two of them upright: ' + turns(f));
    check(await heads(t, 4) === '0000', 'none of them stands on its head'); await side(t, 3); const marks = await heads(t, 4); check(marks === '1010', `the other side is chosen: the page "On the frame" marks those that stand on their heads now: ${marks}`);
    const steps = []; let least = 4; f.app.then = q => { least = Math.min(least, f.app.photos.length); if ([END, DELETE].includes(q.type)) steps.push(q.type === END ? 'new' : 'old'); if (q.type === REORDER) { const l = Array.from({ length: q.payload.length / 4 }, (_, i) => new DataView(q.payload.buffer).getUint32(4 * i, true)); steps.push(new Set(l).size === l.length && l.length === 4 ? 'order' : `bad order ${l}`); } };
    await t.tab('photos'); check((await t.cards()).map(c => +c.ok).join('') === '0101', 'the upright ones in the list are other ones now: ' + (await t.cards()).map(c => c.text).join('; ')); await t.page.click('#send'); const q = await asked(t);
    check(/2 of these photos are on .*the other way up/.test(q) && /new one is stored first\. Then the old one is deleted/.test(q) && !steps.length, 'before anything is sent, it asks: ' + q); await t.yes(); const n = await t.message(/deleted/, 9000); await t.quiet(300);
    check(/^2 photos sent and checked\. The 2 old ones are deleted\./.test(n) && !await t.isBad(), n); check(turns(f) === '3,0,3,0' && titles(f) === names, `on the frame they are where the old ones were: ${turns(f)} (${titles(f)})`);
    check([0, 2].every(k => dots(f.app.photos[k].data) === [...dots(was[k].data)].reverse().join('')), 'and every dot of them is in the opposite place'); check(steps.join() === 'new,old,new,old,order' && least === 4, `never was one of them missing: ${steps}`);
    check(await heads(t, 4) === '0000', 'no photo stands on its head any more');
  },
  async 'both are kept, or nobody answers: nothing is deleted'(on) {
    const f = frameOf(A), t = await on([f]); await t.connect(); await picture(t, true); await sent(t, 1); await side(t, 3); await t.page.click('#send'); const q = await asked(t); check(/^Replace the old one\?/.test(q), q); await t.page.click('#ask [value=no]'); let n = await t.message(/sent/); await t.quiet(300);
    check(/^1 photo sent and checked\./.test(n) && !/delete/.test(n) && turns(f) === '1,3' && !count(f, DELETE), `"Keep both": ${n} On the frame: ${turns(f)}`); check(await heads(t, 2) === '10', 'the old one stays marked');
    const again = async () => { await t.tab('photos'); await t.page.click('#clear-queue'); await picture(t, true); await t.close(); await t.page.click('#send'); return asked(t); }; const begun = count(f, BEGIN);
    check(/One of these photos is on /.test(await again()), 'both are there, and the same picture is sent once more: it asks again'); await t.page.keyboard.press('Escape'); n = await t.message(/Nothing/); check(/Nothing was sent/.test(n) && turns(f) === '1,3' && !count(f, DELETE), 'no answer: ' + n);
    await again(); await t.ctl.unplug(0); await t.wait(() => !document.querySelector('#ask').open); n = await t.message(/disconnected/); check(/disconnected/.test(n) && !/deleted|sent and/.test(n) && turns(f) === '1,3' && !count(f, DELETE), 'the cable comes out while it asks: ' + n); await t.ctl.plug(0); await t.connected();
    await again(); await t.yes(); n = await t.message(/deleted/); await t.quiet(300); check(/on the frame already\. The old one is deleted\./.test(n) && turns(f) === '3' && count(f, BEGIN) === begun, `yes: ${n} On the frame: ${turns(f)}. Nothing was sent for that`);
  },
  async 'the old one is deleted only when the new one is there, and nothing is claimed that the frame has not confirmed'(on) {
    for (const [what, sick, says, left, orders] of [
      ['the new one is not stored', app => refuses(app, END, false), /problem with its memory/, '1'], ['nobody knows whether the new one is stored', app => refuses(app, END, true), /problem with its memory/, '1,3'],
      ['the cable comes out right after it', (app, t) => { app.then = q => { if (q.type === END) { app.then = () => {}; t.ctl.unplug(0); } }; }, /disconnected/, '1,3'],
      ['the frame does not delete the old one', app => refuses(app, DELETE, false), /has not confirmed that an old photo is deleted/, '1,3'], ['it has deleted it, but cannot say so', app => refuses(app, DELETE, true), /has not confirmed that an old photo is deleted/, '3'],
      ['the new order is not stored', app => refuses(app, REORDER, false), /The old one is deleted\..*has not confirmed the new order/, '0,3', true]]) {
      const f = frameOf(A), t = await on([f]); await t.connect(); await picture(t, true); if (orders) await t.add('tree'); await sent(t, orders ? 2 : 1); await side(t, 3); sick(f.app, t); await t.close(); await t.page.click('#send'); const q = await asked(t); check(/^Replace the old one\?/.test(q), q); await t.yes(); const n = await t.message(says, 9000); await t.quiet(300);
      check(says.test(n) && await t.isBad() && (orders || !/The (old one is|\d+ old ones are) deleted/.test(n)), `${what}: ${n}`); check(turns(f) === left, `on the frame: ${turns(f)}`); await t.browser.close();
    }
  },
  async 'nobody has chosen a side in this browser: the photos on the frame say which one is up'(on) {
    for (const first of ['photos', 'settings', 'frame']) {
      const [f, g] = [A, B].map(m => frameOf(m)), t = await on([f, g], { granted: [0, 1], present: [0] }); for (const n of [1, 3, 0]) f.app.addPhoto(7, { turns: n }); g.app.addPhoto(7, { turns: 1 });
      await t.connect(); await t.tab(first); await t.quiet(300); if (first === 'settings') check(await chosen(t) === '3', `the Settings page shows the side of the newest upright photo on the frame: ${await chosen(t)}`); if (first === 'frame') check(await heads(t, 3) === '100', 'and an older one that was made for the other side is marked');
      await picture(t, true); await sent(t, 1); check(turns(f) === '1,3,0,3', `first on "${first}", then an upright photo is sent: ${turns(f)}`);
      await t.ctl.unplug(0); await t.ctl.plug(1); await t.connect(1); await t.wait(() => !document.querySelector('#send').disabled); await sent(t, 1); check(turns(g) === '1,1', `and the same one to another frame, where the other side is up: ${turns(g)}`); check(!await t.page.evaluate(() => localStorage.getItem('picpak.side')), 'nothing of that is kept as if somebody had chosen it'); await t.browser.close();
    }
  },
  async 'the side that is chosen here is not that of the photos on the frame: it says so before anything is sent'(on) {
    for (const [what, answer, left, marks, kept] of [['the side of the photos there', '[value=yes]', '3,3,0,3,3', '00000', '3'], ['the one that was chosen here', '[value=no]', '3,3,0,1,1', '11000', '1'], ['no answer', null, '3,3,0', '110', '1']]) {
      const f = frameOf(A), t = await on([f]); for (const n of [3, 3]) f.app.addPhoto(7, { turns: n }); await t.page.evaluate(() => localStorage.setItem('picpak.side', '1')); await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); await t.connect();
      await t.add('tree'); await sent(t, 1); check(turns(f) === '3,3,0', 'a wide photo is sent without a question'); await picture(t, true); await t.page.click('#send'); const q = await asked(t);
      check(/^Which side .*made for a frame with its left side up\. On this computer, the right side is chosen/.test(q) && turns(f) === '3,3,0', `${what}: ${q} On the frame: ${turns(f)}`); check(await t.text('#ask [value=yes]') === 'The left side' && await t.text('#ask [value=no]') === 'The right side', 'with both choices');
      if (answer) { await t.page.click('#ask ' + answer); await t.wait(() => document.querySelectorAll('#queue .state.ok').length === 2); await t.quiet(300); await picture(t, true, 1); await sent(t, 3); check(true, 'the next one is sent without a question'); } else { await t.page.keyboard.press('Escape'); const n = await t.message(/Nothing/); check(/Nothing was sent/.test(n), n); }
      check(turns(f) === left, `on the frame: ${turns(f)}`); const m = await heads(t, left.split(',').length); check(m === marks, `marked there: ${m}`); await t.tab('settings'); check(await chosen(t) === kept && await t.page.evaluate(() => localStorage.getItem('picpak.side')) === kept, `chosen on the Settings page: ${await chosen(t)}`); await t.browser.close();
    }
  },
};
await run(TESTS, 'UPRIGHT PHOTOS: OK');
