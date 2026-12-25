// SPDX-License-Identifier: MIT
// Upright photos, and which side of the frame is up: sides.mjs [name...]
import { check } from './common.mjs';
import { A, B, frameOf, picture, run } from './frames.mjs';
import { crc32 } from 'node:zlib';
const BEGIN = 0x10, END = 0x12, DELETE = 0x30, REORDER = 0x31, count = (f, type) => f.app.log.filter(x => x === type).length, txt = s => [...new TextEncoder().encode(s)];
const turns = f => f.app.photos.map(p => p.turns).join(), titles = f => f.app.photos.map(p => new TextDecoder().decode(Uint8Array.from(p.title))).join();
const until = async (f, ms = 8000) => { for (const end = Date.now() + ms; !await f() && Date.now() < end;) await new Promise(r => setTimeout(r, 100)); return f(); };
/** The dots of a picture as the screen shows them, one after the other. */
const dots = frame => [...frame].flatMap(b => [b >> 6 & 3, b >> 4 & 3, b >> 2 & 3, b & 3]).join('');
const chosen = t => t.page.$eval('[name=side]:checked', e => e.value), kept = (t, mac = A) => t.page.evaluate(m => localStorage.getItem('picpak.side') && `${localStorage.getItem('picpak.side')},${JSON.parse(localStorage.getItem('picpak.sides') || '{}')[m] ?? 'nothing'}`, mac), side = async (t, n) => { await t.tab('settings'); await t.page.check(`[name=side][value="${n}"]`); await t.tab('photos'); };
const sent = async (t, n) => { await t.page.click('#send'); await t.wait(n => document.querySelectorAll('#queue .state.ok').length === n, n); await t.quiet(300); };
const asked = async t => { await t.page.waitForSelector('#ask[open]', { timeout: 8000 }).catch(() => {}); return await t.page.isVisible('#ask') ? `${await t.text('#ask h2')} ${await t.text('#ask p')}` : `(nothing is asked. ${await t.notice()})`; };
/** The gallery: 1 for every photo of which it says that it stands on its head. */
const heads = async (t, n) => { await t.tab('frame'); await t.wait(n => document.querySelectorAll('#gallery .item').length === n, n, 9000).catch(() => {}); await t.quiet(300); return t.page.$$eval('#gallery .item', l => l.map(e => +/on its head/.test(e.innerText)).join('')); };
/** What the marked photos in the gallery say, each once. */
const advice = t => t.page.$$eval('#gallery .head', l => [...new Set(l.map(e => e.textContent))].join(' | '));
/** The next command of this type is refused. `happens`: it was carried out all the same. */
const refuses = (app, type, happens) => { const real = app.answer; app.answer = function (q) { if (q.type !== type) return real.call(this, q); app.answer = real; if (happens) real.call(this, q); return [6, ...txt('not confirmed: it could not be saved')]; }; };

const TESTS = {
  async 'sent again for the other side: the old ones are marked, and after a yes the new ones take their places'(on) {
    const f = frameOf(A), t = await on([f]); await t.connect(); await picture(t, true); await t.add('tree'); await picture(t, true, 1); await t.add('house'); await sent(t, 4); const was = f.app.photos.map(p => ({ ...p })), names = titles(f); check(turns(f) === '1,0,1,0', 'four photos, two of them upright: ' + turns(f));
    check(await heads(t, 4) === '0000', 'none of them stands on its head'); await side(t, 3); const marks = await heads(t, 4); check(marks === '1010', `the other side is chosen: the page "On the frame" marks those that stand on their heads now: ${marks}`); check(/^Stands on its head, if the setting for upright photos is right\. Send it again to replace it\.$/.test(await advice(t)), await advice(t));
    const steps = []; let least = 4; f.app.then = q => { least = Math.min(least, f.app.photos.length); if ([END, DELETE].includes(q.type)) steps.push(q.type === END ? 'new' : 'old'); if (q.type === REORDER) { const l = Array.from({ length: q.payload.length / 4 }, (_, i) => new DataView(q.payload.buffer).getUint32(4 * i, true)); steps.push(new Set(l).size === l.length && l.length === 4 ? 'order' : `bad order ${l}`); } };
    await t.tab('photos'); check((await t.cards()).map(c => +c.ok).join('') === '0101', 'the upright ones in the list are other ones now: ' + (await t.cards()).map(c => c.text).join('; ')); await t.page.click('#send'); const q = await asked(t);
    check(/2 of these photos are on .*the other way up/.test(q) && /new one is stored first\. Then the old one is deleted/.test(q) && !steps.length, 'before anything is sent, it asks: ' + q); await t.yes(); const n = await t.message(/deleted/, 9000); await t.quiet(300);
    check(/^2 photos sent and checked\. The 2 old ones are deleted\./.test(n) && !await t.isBad(), n); check(turns(f) === '3,0,3,0' && titles(f) === names, `on the frame they are where the old ones were: ${turns(f)} (${titles(f)})`);
    check([0, 2].every(k => dots(f.app.photos[k].data) === [...dots(was[k].data)].reverse().join('')), 'and every dot of them is in the opposite place'); check(steps.join() === 'new,old,new,old,order' && least === 4, `never was one of them missing: ${steps}`);
    check(await heads(t, 4) === '0000', 'no photo stands on its head any more');
  },
  async 'both are kept, or nobody answers: nothing is deleted'(on) {
    const f = frameOf(A), t = await on([f]); await t.connect(); await picture(t, true); await sent(t, 1); await side(t, 3); await t.page.click('#send'); const q = await asked(t); check(/^Replace the old one\?/.test(q), q); await t.page.click('#ask [value=no]'); let n = await t.message(/sent/); await t.quiet(300);
    check(/^1 photo sent and checked\./.test(n) && !/delete/.test(n) && turns(f) === '1,3' && !count(f, DELETE), `"Keep both": ${n} On the frame: ${turns(f)}`); check(await heads(t, 2) === '10' && /The right one is on the frame too: delete this one here\.$/.test(await advice(t)), 'the old one stays marked: ' + await advice(t));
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
      const [f, g] = [A, B].map(m => frameOf(m)), t = await on([f, g], { granted: [0, 1], present: [0] }); for (const n of [3, 3, 0]) f.app.addPhoto(7, { turns: n }); g.app.addPhoto(7, { turns: 1 });
      await t.connect(); await t.tab(first); await t.quiet(300); if (first === 'settings') check(await chosen(t) === '3', `the Settings page shows the side of the upright photos on the frame: ${await chosen(t)}`); if (first === 'frame') check(await heads(t, 3) === '000', 'none of them is called wrong');
      await picture(t, true); await sent(t, 1); check(turns(f) === '3,3,0,3', `first on "${first}", then an upright photo is sent: ${turns(f)}`);
      await t.ctl.unplug(0); await t.ctl.plug(1); await t.connect(1); await t.wait(() => !document.querySelector('#send').disabled); await sent(t, 1); check(turns(g) === '1,1', `and the same one to another frame, where the other side is up: ${turns(g)}`); check(!await kept(t), 'nothing of that is kept as if somebody had chosen it'); await t.browser.close();
    }
  },
  async 'two computers of one family: the second one does not call right photos wrong'(on) {
    const f = frameOf(A), one = await on([f]); await one.connect(); await side(one, 3); await picture(one, true); await picture(one, true, 1); await sent(one, 2); check(turns(f) === '3,3' && await heads(one, 2) === '00', `on the first one the left side was chosen: ${turns(f)}`); await one.browser.close();
    const t = await on([f]); await t.connect(); const marks = await heads(t, 2); check(marks === '00', `on the second one nobody has chosen a side: ${marks}`); await picture(t, true); await picture(t, true, 1); await t.page.click('#send'); await t.quiet(300); const q = await t.page.isVisible('#ask') ? await asked(t) : ''; if (q) await t.yes(); await t.quiet(300);
    check(!q && turns(f) === '3,3' && /^2 photos were on the frame already\./.test(await t.notice()), `the same photos are sent from there: ${q}${await t.notice()} On the frame: ${turns(f)}`);
  },
  async 'upright photos of both kinds, and nobody has chosen: nothing is marked, and before sending it asks'(on) {
    for (const [what, answer] of [['the right side', 'The right side'], ['the left side', 'The left side']]) {
      const f = frameOf(A), t = await on([f]); await t.connect(); await picture(t, true); await sent(t, 1); const [p] = f.app.photos; f.app.photos.push({ ...p, id: ++f.app.id, turns: 0 }, { ...p, id: ++f.app.id, turns: 3, data: Uint8Array.from(p.data).fill(5), crc: 1 }); await t.page.evaluate(() => localStorage.clear()); await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); await t.connect();
      if (what === 'the left side') f.app.photos.pop(), f.app.photos.unshift({ ...p, id: ++f.app.id, turns: 3, data: Uint8Array.from([...p.data].reverse().map(b => (b & 3) << 6 | (b & 12) << 2 | (b & 48) >> 2 | b >> 6)) }), f.app.photos[0].crc = crc32(f.app.photos[0].data);
      const n = f.app.photos.length, m = await heads(t, n); check(!/1/.test(m), `made for these sides: ${turns(f)}. Nothing is marked: ${m}`); await picture(t, true); await t.page.click('#send'); const q = await asked(t); check(/^Which side of the frame is up\? Some upright photos on .* right side up, and some for one with its left side up\./.test(q), q); check(await t.text('#ask [value=yes]') === 'The left side', 'the newest one says left');
      const made = turns(f); await t.page.click(`#ask button:text-is("${answer}")`); await t.page.waitForSelector('#queue .state.ok'); if (what === 'the left side') { const more = await asked(t); check(/^Replace the old one\? One of these photos is on .* already, but the other way up\./.test(more), more); await t.page.click('#ask [value=no]'); }
      const said = await t.message(/already/); check(turns(f) === made && /^1 photo was on the frame already\./.test(said), `${answer}: for that one it is there, and is not stored twice: ${turns(f)}. ${said}`); await t.browser.close();
    }
    // the big button stands for most of them. Here the last one was sent from another computer, for the wrong side
    const f = frameOf(A), t = await on([f]); for (const n of [3, 3, 1]) f.app.addPhoto(7, { turns: n }); await t.connect(); check(await heads(t, 3) === '000', 'nothing is marked'); await picture(t, true); await t.page.click('#send'); const q = await asked(t); check(/^Which side/.test(q) && await t.text('#ask [value=yes]') === 'The left side', `made for these sides: ${turns(f)}. The big button says "${await t.text('#ask [value=yes]')}"`);
    await t.yes(); await t.wait(() => document.querySelector('#queue .state.ok')); await t.quiet(300); check(turns(f) === '3,3,1,3' && await heads(t, 4) === '0010', `sent for that side, and now the other one is marked: ${turns(f)}`);
  },
  async 'a side that was chosen for one frame says nothing about the photos on another one'(on) {
    const [f, g] = [A, B].map(m => frameOf(m)), t = await on([f, g], { granted: [0, 1], present: [0] }); g.app.addPhoto(7, { turns: 1 }); g.app.addPhoto(8, { turns: 1 }); await t.connect(); await side(t, 3); await picture(t, true); await sent(t, 1); check(turns(f) === '3' && await kept(t) === '3,3', 'the left side is chosen for the first one');
    await t.ctl.unplug(0); await t.ctl.plug(1); await t.connect(1); const m = await heads(t, 2); check(m === '00', `the other one has photos for the right side, and none is marked: ${m}`); await t.tab('settings'); await t.quiet(300); check(await chosen(t) === '1', 'its Settings page shows that side');
    await t.tab('photos'); await t.page.click('#send'); const q = await asked(t); check(/made for a frame with its right side up\. On this computer, the left side is chosen/.test(q), `before sending it asks: ${q}`); await t.page.click('#ask [value=yes]'); await t.wait(() => document.querySelector('#queue .state.ok')); await t.quiet(300); check(turns(g) === '1,1,1' && await kept(t, B) === '1,1' && await kept(t) === '1,3', `on the other frame: ${turns(g)}. Each has its own side now`);
    await t.ctl.unplug(1); await t.ctl.plug(0); await t.wait(m => document.querySelector('#frame-id').textContent.includes(m), A); await picture(t, true, 1); await sent(t, 2); check(turns(f) === '3,3', `and the first one still has its own, without a question: ${turns(f)}`);
  },
  async 'a side that is chosen while no frame is connected: for the frame that comes then, unless its photos say something else. Then it asks'(on) {
    const noted = t => t.page.evaluate(() => JSON.parse(localStorage.getItem('picpak.sides') || '{}')), out = async (t, i) => { await t.ctl.unplug(i); await t.wait(() => /Not connected/.test(document.querySelector('#status-text').textContent)); }, on1 = async (t, i, mac) => { await t.ctl.plug(i); await t.wait(m => document.querySelector('#frame-id').textContent.includes(m), mac, 9000); await t.quiet(300); };
    const start = async () => {      // Anna stands on her right side, which somebody has chosen here. Then she is unplugged, and "The left side" is chosen
      const [f, g] = [A, B].map(m => frameOf(m)), t = await on([f, g], { granted: [0, 1], present: [0] }); await t.page.evaluate(m => localStorage.setItem('picpak.frames', m), [A, B].join()); await t.page.click('#connect'); await t.connected(); await t.tab('settings'); await t.page.click('[name=side][value="1"]'); await picture(t, true); await sent(t, 1); check(turns(f) === '1' && (await noted(t))[A] === 1, 'the first frame stands on its right side');
      await out(t, 0); await side(t, 3); check((await noted(t))[A] === 1, `no frame is connected, and the left side is chosen: nothing changes for the first one ${JSON.stringify(await noted(t))}`); return [t, f, g];
    };
    let [t, f, g] = await start(); await on1(t, 1, B); check(await until(async () => (await noted(t))[B] === 3) && (await noted(t))[A] === 1 && await chosen(t) === '3', `another frame comes, without upright photos: the left side is for this one ${JSON.stringify(await noted(t))}`); await t.page.click('#clear-queue'); await picture(t, true); await sent(t, 1); check(turns(g) === '3', `a photo for it: ${turns(g)}`);
    await out(t, 1); await on1(t, 0, A); let m = await heads(t, 1); check(m === '0', `the first one again: its photo is not called wrong (${m})`); await picture(t, true, 1); await sent(t, 2); check(turns(f) === '1,1', `and the next one goes to it the same way round, without a question: ${turns(f)}`); await t.browser.close();
    // It was meant for another frame than the one that is plugged in first, or for this one: nobody but the person can know that
    for (const [what, mac, answer, left] of [['another frame comes first, and its photos are right', B, 'The right side', '1,1,1'], ['the frame comes for which it was meant, and its photos stand on their heads', A, 'The left side', '1,3']]) {
      [t, f, g] = await start(); if (mac === B) for (const k of [7, 9]) g.app.addPhoto(k, { turns: 1 }); const x = mac === A ? f : g, n = x.app.photos.length; await on1(t, +(mac === B), mac); m = await heads(t, n); check(!/1/.test(m) && (await noted(t))[mac] === (mac === A ? 1 : undefined), `${what}: made for these sides: ${turns(x)}. Nothing is marked (${m}), and nothing noted for it: ${JSON.stringify(await noted(t))}`);
      await t.tab('photos'); await t.page.click('#clear-queue'); await picture(t, true, 1); await t.page.click('#send'); const q = await asked(t); check(/^Which side .*made for a frame with its right side up\. On this computer, the left side is chosen/.test(q) && x.app.photos.length === n, `before an upright photo is sent: ${q}`); if (!/^Which/.test(q)) continue;
      await t.page.click(`#ask button:text-is("${answer}")`); await t.wait(() => document.querySelector('#queue .state.ok')); await t.quiet(300); const s = answer === 'The left side' ? 3 : 1; check(turns(x) === left && (await noted(t))[mac] === s && (mac === A || (await noted(t))[A] === 1), `${answer}: ${turns(x)}, noted ${JSON.stringify(await noted(t))}`); m = await heads(t, n + 1); check(m === (s === 3 ? '10' : '000'), `marked now: ${m}`); await t.browser.close();
    }
    // No upright photo is there that could say anything, but another side was chosen for this very frame
    for (const [answer, n] of [['The right side', 1], ['The left side', 3]]) {
      f = frameOf(A); t = await on([f]); await t.connect(); await t.tab('settings'); await t.page.click('[name=side][value="1"]'); await t.quiet(300); await out(t, 0); await side(t, 3); await on1(t, 0, A); check((await noted(t))[A] === 1, `the right side was chosen for this frame, then the left one without a frame, and it comes again: noted is ${JSON.stringify(await noted(t))}`);
      await picture(t, true); await t.page.click('#send'); const q = await asked(t); check(/^Which side of the frame is up\? On this computer, the right side was chosen for .*, and after that the left side while no frame was connected\. Which side is up/.test(q) && !f.app.photos.length, `before an upright photo is sent: ${q}`);
      await t.page.click(`#ask button:text-is("${answer}")`); await t.wait(() => document.querySelector('#queue .state.ok')); await t.quiet(300); check(turns(f) === `${n}` && (await noted(t))[A] === n, `${answer}: ${turns(f)}, noted ${JSON.stringify(await noted(t))}`); await t.browser.close();
    }
  },
  async 'photos that were added before any frame was connected are made for the one that is connected then'(on) {
    // two frames of one house, one standing on each side, and both sides were chosen in this browser: the cards are made for the one that was chosen last
    for (const [what, wide, there] of [['a wide and two upright ones', 1, 0], ['only upright ones', 0, 0], ['an upright photo is on the frame already', 1, 1]]) {
      const [f, g] = [A, B].map(m => frameOf(m)), t = await on([f, g]); await t.page.evaluate(([a, b]) => { localStorage.setItem('picpak.sides', JSON.stringify({ [a]: 3, [b]: 1 })); localStorage.setItem('picpak.side', '1'); }, [A, B]); await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); if (there) f.app.addPhoto(7, { turns: 3 });
      if (wide) await picture(t, false); await picture(t, true); await picture(t, true, 1); check(await chosen(t) === '1', 'the cards are made for the right side'); const n = 2 + wide, want = [...(there ? [3] : []), ...(wide ? [0] : []), 3, 3].join(); await t.ctl.pick(0); await t.page.click('#send'); await t.choose(); const m = await t.message(/sent/, 20000); await t.quiet(300);
      check(turns(f) === want && m.startsWith(`${n} photos sent and checked.`) && (await t.cards()).every(c => c.ok), `${what}: "${m}" On the frame, which stands on its left side: ${turns(f) || 'nothing'}. The cards: ${(await t.cards()).map(c => c.text).join('; ')}`); await t.browser.close();
    }
  },
  async 'several identical old copies are all replaced, and a full frame names the ones to delete'(on) {
    const f = frameOf(A), t = await on([f]); await t.connect(); await picture(t, true); await t.add('tree'); await sent(t, 2); f.app.photos.push({ ...f.app.photos[0], id: ++f.app.id }); await side(t, 3); f.app.room = 3; await t.page.click('#send'); let n = await t.message(/There is room/);
    check(/^There is room for 0 more photos .*Upright photos that stand on their heads are marked there\./.test(n) && turns(f) === '1,0,1', `no room for the new one: ${n}`); check(await heads(t, 3) === '101', 'and there they are'); await t.tab('photos'); f.app.room = 9; await t.page.click('#send'); const q = await asked(t); check(/One of these photos is on .* the other way up, in 2 copies\..* all old copies of it are deleted/.test(q), q);
    await t.yes(); n = await t.message(/deleted/); await t.quiet(300); check(/^1 photo sent and checked\. The 2 old ones are deleted\./.test(n) && turns(f) === '3,0', `${n} On the frame: ${turns(f)}`); check(await heads(t, 2) === '00', 'nothing is marked any more');
  },
  async 'the side that is chosen here is not that of the photos on the frame: it says so before anything is sent'(on) {
    for (const [what, answer, left, marks, keeps] of [['the side of the photos there', '[value=yes]', '3,3,0,3,3', '00000', '3,3'], ['the one that was chosen here', '[value=no]', '3,3,0,1,1', '11000', '1,1'], ['no answer', null, '3,3,0', '000', '1,nothing']]) {
      const f = frameOf(A), t = await on([f]); for (const n of [3, 3]) f.app.addPhoto(7, { turns: n }); await t.page.evaluate(() => localStorage.setItem('picpak.side', '1')); await t.page.reload(); await t.page.waitForSelector('body[data-ready]'); await t.connect();
      await t.add('tree'); await sent(t, 1); check(turns(f) === '3,3,0', 'a wide photo is sent without a question'); await picture(t, true); await t.page.click('#send'); const q = await asked(t);
      check(/^Which side .*made for a frame with its left side up\. On this computer, the right side is chosen/.test(q) && turns(f) === '3,3,0', `${what}: ${q} On the frame: ${turns(f)}`); check(await t.text('#ask [value=yes]') === 'The left side' && await t.text('#ask [value=no]') === 'The right side', 'with both choices');
      if (answer) { await t.page.click('#ask ' + answer); await t.wait(() => document.querySelectorAll('#queue .state.ok').length === 2); await t.quiet(300); await picture(t, true, 1); await sent(t, 3); check(true, 'the next one is sent without a question'); } else { await t.page.keyboard.press('Escape'); const n = await t.message(/Nothing/); check(/Nothing was sent/.test(n), n); }
      check(turns(f) === left, `on the frame: ${turns(f)}`); const m = await heads(t, left.split(',').length); check(m === marks, `marked there: ${m}`); check(await kept(t) === keeps, `kept as chosen in this browser, and for this frame: ${await kept(t)}`); if (answer) { await t.tab('settings'); check(await chosen(t) === keeps[0], `on the Settings page: ${await chosen(t)}`); } await t.browser.close();
    }
  },
};
await run(TESTS, 'UPRIGHT PHOTOS: OK');
