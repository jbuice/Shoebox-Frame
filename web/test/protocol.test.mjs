// SPDX-License-Identifier: MIT
import test from 'node:test';
import assert from 'node:assert/strict';
import { crc32 as zcrc } from 'node:zlib';
import { crc32, buildFrame, FrameParser, FrameClient, FrameRefused, NoAnswer, BadAnswer, MAX_PAYLOAD, clipText, localTime } from '../src/protocol.js';
import { otaRecord, otaRecords, parseTable, layoutOf, verifyCopy, imageInfo, nvsValue, makeReceipt, readReceipt, NEW, VALID } from '../src/stock.js';
import { stockImage, record, STOCK_TABLE, nvs, program, MAC } from './helpers/sim.mjs';
import { infoOf } from './helpers/frame.mjs';
import { md5 } from '../src/md5.js';
import { createHash, randomBytes } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { readFileSync } from 'node:fs';
const here = f => new URL(f, import.meta.url).pathname;

test('CRC32 and MD5 agree with other implementations', () => {
  assert.equal(crc32(new TextEncoder().encode('123456789')), 0xCBF43926);
  for (const n of [0, 1, 55, 56, 63, 64, 65, 1000, 30000]) { const b = randomBytes(n); assert.equal(crc32(b), zcrc(b)); assert.equal(md5(b), createHash('md5').update(b).digest('hex')); }
});

test('frames equal those of the Python client', () => {
  const want = execFileSync('python3', ['-I', '-c', 'import sys;sys.path.insert(0,sys.argv[1]);import picpak;print(picpak.build(0x11,513,bytes(range(40))).hex())', here('../../tools')]).toString().trim();
  assert.equal(Buffer.from(buildFrame(0x11, 513, Uint8Array.from({ length: 40 }, (_, i) => i))).toString('hex'), want);
  assert.throws(() => buildFrame(1, 1, new Uint8Array(MAX_PAYLOAD + 1)));
});

test('parser: any split, log text in between, damaged frames', () => {
  const a = buildFrame(0x81, 1, Uint8Array.of(0, 0xA5, 0x5A, 7)), b = buildFrame(0x82, 2, new Uint8Array(300).fill(0xA5));
  const bad = Uint8Array.from(a); bad[9] ^= 1;
  const text = new TextEncoder().encode('I (12) log\n'), all = Uint8Array.from([...text, ...a, ...bad, 0xA5, ...text, ...b, 0xA5, 0x5A, 1, 1, 0, 0, 0xFF, 0xFF, ...a]);
  for (const step of [1, 2, 3, 7, 64, all.length]) {
    const p = new FrameParser(), got = [];
    for (let i = 0; i < all.length; i += step) got.push(...p.feed(all.subarray(i, i + step)));
    assert.deepEqual(got.map(f => f.seq), [1, 2, 1], `step ${step}`);
    assert.equal(got[1].payload.length, 300);
  }
  const p = new FrameParser(); for (let i = 0; i < 200; i++) p.feed(randomBytes(500)); assert.ok(p.buf.length <= MAX_PAYLOAD + 12);
});

// a small imitation of the frame, behaving like version `fw`; `lose(q, when)` decides whether a request ("in") or its answer ("out") gets lost, `twist`
// changes answers, `say` what it says about itself. A stored photo that is `headless` has lost its notes: the list shows it without them.
function fake({ lose = () => false, twist = (q, p) => p, fw = '1.3.0', say = {} } = {}) {
  const up = {}, store = new Map(), log = [], v13 = !/^1\.[012]\./.test(fw), legacy = /^1\.0\./.test(fw); let id = 0;
  const u32 = n => [n & 255, n >> 8 & 255, n >> 16 & 255, n >>> 24], u16 = n => [n & 255, n >> 8];
  const c = new FrameClient(async f => {
    const [q] = new FrameParser().feed(f), p = q.payload, v = new DataView(p.buffer); log.push(q.type); if (lose(q, 'in')) return;
    const answer = (...b) => { if (!lose(q, 'out')) setTimeout(() => c.receive(buildFrame(q.type | 0x80, q.seq, twist(q, Uint8Array.from(b))))); }, ok = (...b) => answer(0, ...b), no = (s, t) => answer(s, ...new TextEncoder().encode(t));
    if (q.type === 1) ok(...new TextEncoder().encode(JSON.stringify({ ...infoOf(fw, MAC), ...say })));
    else if (q.type === 0x10) { const n = 19 + p[18]; up.open = { buf: new Uint8Array(v.getUint32(0, true)), crc: v.getUint32(4, true), added: v.getUint32(12, true), title: new TextDecoder().decode(p.subarray(19, n)), tx: p.length > n ? v.getUint16(n, true) : 0 }; ok(); }
    else if (q.type === 0x11) { const o = v.getUint32(0, true); up.open.buf.set(p.subarray(4), o); ok(...u32(o + p.length - 4)); }
    else if (q.type === 0x12) {
      const same = x => x?.tx === v.getUint16(0, true) && x.crc === v.getUint32(2, true) && x.added === v.getUint32(6, true);
      if (p.length && !legacy) { for (const [i, x] of store) if (!x.headless && same(x)) return ok(...u32(i), ...u32(x.crc)); if (v13 && !same(up.open) && [...store.values()].some(x => x.headless)) return no(10, 'cannot say: a photo cannot be read'); }
      if (!up.open) return no(7, 'no upload running'); store.set(++id, up.open); up.open = null; ok(...u32(id), ...u32(store.get(id).crc));
    }
    else if (q.type === 0x13) { up.open = null; ok(); }
    else if (q.type === 0x20) { const s = v.getUint16(0, true), l = [...store].slice(s, s + 2); ok(...u16(store.size), ...u16(s), l.length, ...l.flatMap(([i, x]) => [...u32(i), ...u32(x.headless ? 0 : x.crc), 0, 0, 0, 0, ...u32(x.headless ? 0 : x.added), 0, 0, 1, 65])); }
    else if (q.type === 0x21) ok(...store.get(v.getUint32(0, true)).buf.subarray(v.getUint32(4, true), v.getUint32(4, true) + v.getUint16(8, true)));
    else if (q.type === 0x30) store.delete(v.getUint32(0, true)) ? ok() : no(3, 'no such photo');
    else if (q.type === 0x51) { up.time = p; ok(...u32(-5 >>> 0)); }
    else no(2, 'unknown command');
  });
  const wait = c._request.bind(c); c._request = (t, p, ms) => wait(t, p, Math.min(ms, 40));      // do not wait for seconds in a test
  return { c, up, store, log, say };
}
test('upload, read back, refusal, lost connection', async () => {
  const { c, store } = fake(), f = randomBytes(30000), steps = []; await c.info();
  const id = await c.upload(f, { title: 'Zoë "1"\n', taken: 5 }, p => steps.push(p));
  assert.equal(store.get(id).title, 'Zoë 1'); assert.equal(steps.at(-1), 1); assert.equal(steps.length, 8); assert.deepEqual(Buffer.from(await c.read(id)), f);
  await assert.rejects(c.remove(9), e => e instanceof FrameRefused && e.status === 3 && e.message === 'no such photo');
  const mute = n => fake({ lose: (q, w) => w === 'in' && n-- > 0 }).c;
  await assert.rejects(mute(2).request(0x51, new Uint8Array(12)), NoAnswer); assert.equal((await mute(1).request(0x51, new Uint8Array(12))).length, 4);      // a lost request is repeated
  await assert.rejects(mute(1).request(0x40, Uint8Array.of(1, 0, 0, 0, 0)), NoAnswer);                                                                       // but not one that would act twice
  const g = mute(9), s = g.request(1); setTimeout(() => g.close()); await assert.rejects(s, /disconnected/); await assert.rejects(g.request(1), /disconnected/);
});
test('M2 every photo arrives exactly once, whatever gets lost', async () => {
  for (const lost of ['in', 'out']) for (const type of [0x10, 0x11, 0x12]) for (const times of [1, 2]) {      // up to two in a row
    let n = 0; const { c, store } = fake({ lose: (q, w) => w === lost && q.type === type && ++n <= times }); await c.info();
    const f = randomBytes(30000);
    if (times === 2 && type !== 0x12) await assert.rejects(c.upload(f), NoAnswer); else { const id = await c.upload(f); assert.equal(store.size, 1, `${lost} ${type}`); assert.deepEqual(Buffer.from(store.get(id).buf), f); }
  }
  // version 1.0 cannot tell a repeated end from a new one, so there the end is sent only once
  const old = fake({ fw: '1.0.0', lose: (q, w) => w === 'out' && q.type === 0x12 }); await old.c.info(); await assert.rejects(old.c.upload(randomBytes(30000)), NoAnswer); assert.equal(old.log.filter(t => t === 0x12).length, 1);
});
test('R6 all answers lost: nobody knows, and the next attempt asks before it sends', async () => {
  // the review's case: three answers lost, then "Send" again
  let n = 0; const { c, store, log } = fake({ lose: (q, w) => w === 'out' && q.type === 0x12 && ++n <= 3 }), f = randomBytes(30000), t = c.ticket(); await c.info();
  await assert.rejects(c.upload(f, { ticket: t }), NoAnswer); assert.ok(t.sent); assert.equal(store.size, 1); log.length = 0;
  assert.equal(await c.upload(f, { ticket: t }), 1); assert.equal(store.size, 1); assert.deepEqual(log, [0x13, 0x12], 'only asked, nothing sent again'); assert.ok(!t.sent);
  await assert.rejects(c.upload(randomBytes(30000), { ticket: { ...t, sent: true } }), /still open/);                        // another picture never takes over a number in doubt
  // it had not arrived: then it is sent
  n = 0; const g = fake({ lose: (q, w) => w === 'in' && q.type === 0x12 && ++n <= 3 }), u = g.c.ticket(); await g.c.info(); await assert.rejects(g.c.upload(f, { ticket: u }), NoAnswer); assert.ok(u.sent); assert.equal(g.store.size, 0);
  assert.equal(await g.c.upload(f, { ticket: u }), 1); assert.equal(g.store.size, 1);
  // the frame cannot say (its memory cannot be read): still in doubt, nothing is sent
  const h = fake({ twist: (q, p) => (q.type === 0x12 ? Uint8Array.of(10, 65) : p) }), x = h.c.ticket(); await h.c.info(); await assert.rejects(h.c.upload(f, { ticket: x }), e => e.status === 10); assert.ok(x.sent); await assert.rejects(h.c.arrived(x), e => e.status === 10);
});
test('R6 the position in an upload has to be exact, and "done" has to be empty', async () => {
  const f = randomBytes(30000), u32 = n => [n & 255, n >> 8 & 255, n >> 16 & 255, n >>> 24];
  for (const at of [0xFFFFFFFF, 4097, 4095, 30000, 0]) { const { c, store } = fake({ twist: (q, p) => (q.type === 0x11 ? Uint8Array.of(0, ...u32(at)) : p) }); await c.info(); await assert.rejects(c.upload(f), BadAnswer); assert.equal(store.size, 0); }
  for (const [type, act] of [[0x10, c => c.upload(f)], [0x30, c => c.remove(1)]]) { let on = false; const { c } = fake({ twist: (q, p) => (on && q.type === type && !p[0] ? Uint8Array.of(0, 7) : p) }); await c.info(); await c.upload(f); on = true; await assert.rejects(act(c), BadAnswer); }
  const { c } = fake({ twist: (q, p) => (q.type === 0x12 && !p[0] ? Uint8Array.from([...p.slice(0, 5), 1, 2, 3, 4]) : p) }); await c.info(); await assert.rejects(c.upload(f), BadAnswer);
});
test('R6 information with a senseless field is refused, a list that never settles ends', async () => {
  for (const [k, v] of [['photos', -1], ['photos', '3'], ['free', 1e9], ['free', undefined], ['mac', 'x'], ['build', '<b>'], ['shown', 1.5], ['store', 'maybe'], ['update', undefined], ['safe_mode', 0], ['name', 5], ['partition', 'factory'], ['interval', null], ['battery_mv', 1e12]]) {
    const { c } = fake({ twist: (q, p) => (q.type === 1 ? Uint8Array.from([0, ...new TextEncoder().encode(JSON.stringify({ ...JSON.parse(new TextDecoder().decode(p.subarray(1))), [k]: v }))]) : p) }); await assert.rejects(c.info(), BadAnswer, k + ' ' + v);
  }
  let total = 3; const { c, log } = fake({ twist: (q, p) => { if (q.type === 0x20) { p[1] = ++total; } return p; } }); await c.info(); for (let i = 0; i < 3; i++) await c.upload(randomBytes(30000)); await assert.rejects(c.list(), /keeps changing/); assert.ok(log.filter(t => t === 0x20).length < 20);
});
test('S9 what a frame has to say follows from the version it reports, never from what it leaves out', async () => {
  const base = ['mac', 'fw', 'build', 'partition', 'width', 'height', 'frame_bytes', 'battery_mv', 'battery_pct', 'battery_low', 'battery_locked', 'slots', 'photos', 'free', 'shown', 'pending', 'busy', 'name', 'interval', 'daily_at', 'shuffle', 'battery_mark', 'next_change_s', 'safe_mode'],
    v11 = [...base, 'store', 'erasing', 'settings_ok', 'update', 'replacing'], v12 = [...v11, 'damaged'], v13 = [...v12, 'lost', 'foreign', 'unreadable', 'stuck', 'sleep'];
  // the review's case
  await assert.rejects(fake({ fw: '1.2.0', say: { store: undefined, update: undefined } }).c.info(), BadAnswer, 'version 1.2.0 without its fields "store" and "update" was taken for an old one, without protection against double storing');
  for (const [fw, fields, modern] of [['1.0.0', base, false], ['1.0.7', base, false], ['1.1.0', v11, true], ['1.2.0', v12, true], ['1.2.0-bench2', v12, true], ['1.3.0', v13, true], ['1.3.0-bench1', v13, true], ['1.4.2', v13, true], ['2.0.0', v13, true], ['1.10.0', v13, true]]) {
    const { c } = fake({ fw }); await c.info(); assert.equal(c.modern, modern, fw);
    for (const k of fields) { const g = fake({ fw, say: { [k]: undefined } }).c; await assert.rejects(g.info(), BadAnswer, `${fw} without ${k} was believed`); }
  }
  await assert.rejects(fake({ say: { sleep: {} } }).c.info(), BadAnswer);
  for (const fw of ['0.9.0', '1.2', '1.2.0 ', 'v1.2.0', '1.2.x', '', '1.2.0-<b>', 12, null]) await assert.rejects(fake({ say: { fw } }).c.info(), BadAnswer, `version ${fw}`);
});
test('S9 numbers that cannot be true, or not together, are refused', async () => {
  const good = [{}, { interval: 0, next_change_s: -1 }, { photos: 404, free: 0 }, { photos: 3, free: 390, damaged: 11 }, { battery_mv: -1, battery_pct: -1 }, { battery_mv: 3300, battery_pct: 2, battery_low: true }, { store: 'error', lost: true, photos: 0, slots: 0, free: 0 }, { foreign: 404 }, { photos: 9, free: 395, unreadable: 2, stuck: 7, erasing: 404 }, { shown: 0xFFFFFFFE, pending: 0xFFFFFFFC }, { crashes: 3 }, { panel: { ever: false, ok: false, count: 0 } }];
  for (const say of good) await fake({ say }).c.info();
  const bad = [{ interval: 17 }, { interval: 3601 }, { interval: '3600' }, { photos: 404, free: 404 }, { photos: 1, free: 404 }, { slots: 0 }, { erasing: 405 }, { foreign: 405 }, { unreadable: 405 }, { damaged: 405 }, { foreign: -1 }, { stuck: -1 }, { stuck: 1.5 }, { lost: true }, { lost: 1 }, { battery_mv: -1 }, { battery_pct: -1 },
    { battery_mv: -1, battery_pct: -1, battery_low: true }, { battery_pct: 101 }, { crashes: -1 }, { crashes: 'no' }, { panel: 'ok' }, { panel: { ever: true } }, { panel: { ever: 1, ok: 1 } }, { shown: 0xFFFFFFFF }, { pending: 0xFFFFFFFF }, { shown: -1 }, { width: 800 }, { frame_bytes: 60000 }, { sleep: { arm_fails: -1 } }, { sleep: null }, { update: 'maybe' }];
  for (const say of bad) await assert.rejects(fake({ say }).c.info(), BadAnswer, `${JSON.stringify(say)} was believed`);
  await assert.rejects(fake({ say: { product: 'something' } }).c.info(), /not one of our frames/); await assert.rejects(fake({ say: { proto: 2, store: undefined } }).c.info(), /does not match this page/);
});
test('S9 within one connection a frame stays the same frame with the same software', async () => {
  for (const other of [{ mac: '02:00:00:00:00:09' }, { build: 'fedcba9876' }, { fw: '1.2.0' }, { partition: 'ota_1' }, { product: 'x' }, { fw: '1.0.0', store: undefined, update: undefined }]) {
    const { c, say } = fake(); await c.info(); Object.assign(say, other); await assert.rejects(c.info(), BadAnswer, `${JSON.stringify(other)} was believed`); assert.ok(c.modern, 'the protection against double storing stays on');
  }
  const { c, say } = fake(); await c.info(); Object.assign(say, { photos: 7, free: 397, battery_mv: 3600, name: 'Anna', store: 'error', settings_ok: false }); assert.equal((await c.info()).name, 'Anna', 'everything else may change');
});
test('S8 when the frame cannot say whether an upload has arrived, the page keeps asking and stores nothing twice', async () => {
  for (const fw of ['1.3.0', '1.2.0', '1.1.0']) {
    // stored, every answer lost, and then the notes of that photo cannot be read for a while: 1.3 says so (if that was before its last eight uploads), the older ones say "no such upload"
    let mute = true; const { c, store, log } = fake({ fw, lose: (q, w) => mute && w === 'out' && q.type === 0x12 }), f = randomBytes(30000), ticket = c.ticket(); await c.info();
    await assert.rejects(c.upload(f, { ticket }), NoAnswer); assert.ok(ticket.sent && store.size === 1); mute = false; store.get(1).headless = true; log.length = 0;
    await assert.rejects(c.arrived(ticket), e => e.status === 10, `${fw}: taken for "not stored"`); await assert.rejects(c.upload(f, { ticket }), e => e.status === 10); assert.ok(ticket.sent, 'still open'); assert.ok(!log.includes(0x10), 'nothing is sent');
    store.get(1).headless = false; assert.equal(await c.upload(f, { ticket }), 1); assert.equal(store.size, 1, 'once on the frame'); assert.ok(!ticket.sent);
  }
});
test('S8 asking for an upload never stores it; a photo without notes is in the way of nothing but a clear answer', async () => {
  for (const fw of ['1.3.0', '1.2.0', '1.1.0']) for (const broken of [false, true]) {
    let deaf = false; const { c, store, up } = fake({ fw, lose: (q, w) => deaf && w === 'in' && q.type === 0x12 }), f = randomBytes(30000), ticket = c.ticket(); await c.info(); await c.upload(randomBytes(30000)); if (broken) store.get(1).headless = true;
    assert.equal(await c.upload(randomBytes(30000)), 2, 'other photos can be sent'); deaf = true; await assert.rejects(c.upload(f, { ticket }), NoAnswer); deaf = false; assert.ok(ticket.sent && up.open, 'the whole photo is in the working memory of the frame, only the end never came');
    if (broken) { await assert.rejects(c.arrived(ticket), e => e.status === 10); await c.remove(1); }        // it could be that one, until it was deleted
    const n = store.size; assert.equal(await c.arrived(ticket), 0, 'surely not there'); assert.equal(store.size, n, `${fw}: the question has stored it`); assert.equal(await c.upload(f, { ticket }), 3); assert.equal(store.size, n + 1);
  }
});
test('S8 a frame that does not know how to drop an upload is asked all the same; any other refusal of that counts', async () => {
  let refuse = 8, mute = true; const f = randomBytes(30000), { c, store, log } = fake({ lose: (q, w) => mute && w === 'out' && q.type === 0x12, twist: (q, p) => (q.type === 0x13 ? Uint8Array.of(refuse, 65) : q.type === 0x32 ? Uint8Array.of(0) : p) }), ticket = c.ticket();
  await c.info(); await assert.rejects(c.upload(f, { ticket }), NoAnswer); mute = false; log.length = 0;
  await assert.rejects(c.arrived(ticket), e => e.status === 8); await assert.rejects(c.clear(), e => e.status === 8); assert.ok(ticket.sent, 'still open'); assert.deepEqual(log, [0x13, 0x13], 'nothing else is done');
  refuse = 2; log.length = 0; assert.equal(await c.arrived(ticket), 1); await c.clear(); assert.deepEqual(log, [0x13, 0x12, 0x13, 0x32]); assert.equal(store.size, 1);
});
test('S8 "no such upload" proves nothing while the photo memory does not work', async () => {
  // the photo is stored, every answer got lost; then the frame knows of no upload, and its list is empty: it cannot read any of that just now
  for (const fw of ['1.3.0', '1.2.0', '1.1.0']) for (const ill of [{ store: 'error' }, { safe_mode: true }]) {
    let mute = true, sick = false; const u16 = n => [n & 255, n >> 8], { c, store, log, say } = fake({ fw, lose: (q, w) => mute && w === 'out' && q.type === 0x12, twist: (q, p) => (sick && q.type === 0x12 ? Uint8Array.of(7, 65) : sick && q.type === 0x20 ? Uint8Array.of(0, ...u16(0), 0, 0, 0) : p) });
    const f = randomBytes(30000), ticket = c.ticket(); await c.info(); await assert.rejects(c.upload(f, { ticket }), NoAnswer); assert.ok(ticket.sent && store.size === 1); mute = false; sick = true; Object.assign(say, ill); log.length = 0;
    await assert.rejects(c.arrived(ticket), e => e.status === 10, `${fw} ${JSON.stringify(ill)}: taken for "not stored"`); await assert.rejects(c.upload(f, { ticket }), e => e.status === 10); assert.ok(ticket.sent, 'still open'); assert.ok(!log.includes(0x10), 'nothing is sent');
    sick = false; Object.assign(say, { store: 'ok', safe_mode: false }); assert.equal(await c.upload(f, { ticket }), 1); assert.equal(store.size, 1, 'once on the frame'); assert.ok(!ticket.sent);
  }
  // "arrived damaged" and "full" at the end of an upload are looked up in the list, too
  for (const status of [5, 4]) { let once = true; const { c, store } = fake({ twist: (q, p) => (once && q.type === 0x12 && !(once = false) ? Uint8Array.of(status, 65) : p) }), ticket = c.ticket(); await c.info(); assert.equal(await c.upload(randomBytes(30000), { ticket }), 1, 'it was stored all the same'); assert.equal(store.size, 1); }
});
test('S8 version 1.0 cannot be asked for an upload, but its list tells', async () => {
  let mute = true; const { c, store, log, say } = fake({ fw: '1.0.0', lose: (q, w) => mute && w === 'out' && q.type === 0x12 }), f = randomBytes(30000), ticket = c.ticket(); await c.info(); await assert.rejects(c.upload(f, { ticket }), NoAnswer); assert.ok(ticket.sent); mute = false; log.length = 0;
  assert.equal(await c.arrived(ticket), 1, 'it is there'); assert.equal(await c.upload(f, { ticket }), 1); assert.equal(store.size, 1); assert.ok(!log.includes(0x10));
  // the same picture sent once more on purpose, in the same second, is another upload
  mute = true; const again = c.ticket(); assert.ok(again.added > ticket.added); await assert.rejects(c.upload(f, { ticket: again }), NoAnswer); mute = false; assert.equal(store.size, 2); assert.equal(await c.arrived(again), 2); store.delete(2); again.sent = true; assert.equal(await c.arrived(again), 0, 'surely not there');
  // sent to version 1.0 and asked after the frame got new software: that one does not know the number either
  const g = fake(); g.store.set(5, { crc: ticket.crc, added: ticket.added, tx: 0 }); await g.c.info(); ticket.sent = true; assert.equal(await g.c.arrived(ticket), 5); assert.deepEqual(say, {});
});
test('M2 a deletion whose answer got lost counts as done, a wrong id does not', async () => {
  let n = 0; const { c, store } = fake({ lose: (q, w) => w === 'out' && q.type === 0x30 && n++ < 1 }); await c.info(); const id = await c.upload(randomBytes(30000)); await c.remove(id); assert.equal(store.size, 0); await assert.rejects(c.remove(id), /no such photo/);
});
test('M2 answers that cannot be right are refused', async () => {
  const cases = [
    [0x20, p => p.slice(0, 4), c => c.list()], [0x20, p => { p[1] = p[2] = 0xFF; return p; }, c => c.list()], [0x20, p => p.slice(0, -1), c => c.list()], [0x20, p => { p[1] = 200; p[5] = 0; return p.slice(0, 6); }, c => c.list()], [0x20, p => { p[3] = 7; return p; }, c => c.list()], [0x20, p => Uint8Array.from([...p, 1]), c => c.list()],
    ...[0, 2, 0xFFFFFFFC].map(id => [0x20, p => { if (!p[3]) new DataView(p.buffer).setUint32(6, id, true); return p; }, c => c.list()]),      // no number, the one of another photo, one that is reserved
    [0x21, p => p.slice(0, -1), c => c.read(1)], [0x21, p => Uint8Array.from([...p, 0]), c => c.read(1)], [0x12, p => p.slice(0, 5), c => c.upload(randomBytes(30000))], [0x11, p => { p[1] = p[2] = 0; return p; }, c => c.upload(randomBytes(30000))],
    [0x51, p => p.slice(0, 2), c => c.setTime()], [1, p => p.slice(0, 20), c => c.info()], [1, () => Uint8Array.of(0, 0x34, 0x32), c => c.info()], [1, () => new Uint8Array(0), c => c.info()] ];
  for (const [i, [type, twist, act]] of cases.entries()) {
    let on = false; const { c } = fake({ twist: (q, p) => (on && q.type === type ? twist(p) : p) }); await c.info(); for (let k = 0; k < 3; k++) await c.upload(randomBytes(30000)); assert.equal((await c.list()).length, 3); on = true;
    await assert.rejects(act(c), BadAnswer, 'case ' + i);
  }
  const { c } = fake({ lose: () => true }), p = c.request(1); const w = c.waiting ?? await new Promise(r => setTimeout(() => r(c.waiting))); const other = buildFrame(0x81, w.seq, Uint8Array.of(0)); other[2] = 2; new DataView(other.buffer).setUint32(9, crc32(other.subarray(2, 9)), true); c.receive(other); await assert.rejects(p, /version 2/);
});
test('M2 half an answer does not swallow the next one', async () => {
  let n = 0; const { c } = fake({ lose: (q, w) => { if (w === 'out' && n++ === 0) { c.receive(Uint8Array.of(0xA5, 0x5A, 1, 0x81, 0, 0, 0, 16)); return true; } return false; } }); assert.equal((await c.info()).mac, MAC);
});

test('text is cut at whole characters', () => {
  assert.equal(clipText('äöü', 5), 'äö'); assert.equal(clipText('👨‍👩‍👧x', 4), '👨'); assert.equal(clipText('a"b\\c\u0007', 9), 'abc');
});

test('time zone and next daylight saving change', async () => {
  const zone = tz => d => { const p = Object.fromEntries(new Intl.DateTimeFormat('en-US', { timeZone: tz, hourCycle: 'h23', year: 'numeric', month: 'numeric', day: 'numeric', hour: 'numeric', minute: 'numeric', second: 'numeric' }).formatToParts(d).map(x => [x.type, +x.value]));
    return Math.round((Date.UTC(p.year, p.month - 1, p.day, p.hour, p.minute, p.second) - Math.floor(d / 1000) * 1000) / 60000); };
  const now = new Date('2026-12-24T12:00:00Z');
  assert.deepEqual(localTime(now, zone('America/New_York')), { utc: now / 1000, offset: -300, changes: ['2027-03-14T07:00:00Z', '2027-11-07T06:00:00Z', '2028-03-12T07:00:00Z', '2028-11-05T06:00:00Z', '2029-03-11T07:00:00Z', '2029-11-04T06:00:00Z', '2030-03-10T07:00:00Z', '2030-11-03T06:00:00Z'].map((t, i) => ({ at: Date.parse(t) / 1000, offset: i & 1 ? -300 : -240 })) });
  assert.deepEqual(localTime(now, zone('Asia/Kolkata')), { utc: now / 1000, offset: 330, changes: [] });
  const { c, up } = fake(); await c.info(); assert.equal(await c.setTime(now), -5); assert.ok(up.time.length >= 12 && up.time.length % 6 === 0);
  const old = fake({ fw: '1.0.0' }); await old.c.info(); await old.c.setTime(now); assert.equal(old.up.time.length, 12);
});

test('update records: the bytes the original software itself wrote, and the rules of the loader', () => {
  // taken from the settings of the test unit's original software (no private data): record 3 and record 2, both confirmed
  assert.equal(Buffer.from(otaRecord(3, VALID).subarray(0, 32)).toString('hex'), '03000000' + 'ff'.repeat(20) + '02000000' + '11504aed');
  assert.equal(Buffer.from(otaRecord(2, VALID).subarray(0, 32)).toString('hex'), '02000000' + 'ff'.repeat(20) + '02000000' + '7437f655');
  const area = (a, b) => Uint8Array.from([...a, ...b]), blank = new Uint8Array(4096).fill(0xFF), slots = x => otaRecords(x).map(r => [r.sector, r.seq, r.slot]);
  assert.deepEqual(slots(area(otaRecord(3, VALID), otaRecord(4, NEW))), [[1, 4, 1], [0, 3, 0]]); assert.deepEqual(slots(area(otaRecord(3, VALID), blank)), [[0, 3, 0]]); assert.deepEqual(slots(area(blank, blank)), []);
  const bad = otaRecord(9, VALID); bad[28] ^= 1; assert.deepEqual(slots(area(otaRecord(3, VALID), bad)), [[0, 3, 0]]); for (const st of [3, 4]) assert.deepEqual(slots(area(otaRecord(3, VALID), otaRecord(4, st))), [[0, 3, 0]]);
  assert.deepEqual(Buffer.from(otaRecord(77, NEW).subarray(0, 32)), record(77, 0));
});

test('partition table: only the two known ones, intact', () => {
  const t = new Uint8Array(STOCK_TABLE); assert.equal(layoutOf(t), 'stock'); assert.equal(parseTable(t).length, 6);
  for (let i = 0; i < 0xC0 + 64; i++) { const b = t.slice(); b[i] ^= 4; assert.equal(layoutOf(b), null, 'byte ' + i); }
  assert.equal(layoutOf(new Uint8Array(0xC00).fill(0xFF)), null); assert.equal(layoutOf(t.subarray(0, 0xC0)), null);
});

test('programs are checked like the chip does it', async () => {
  const p = new Uint8Array(program('PicPak', 'V1', 9000)), room = b => { const r = new Uint8Array(20000).fill(0xFF); r.set(b); return r; }; assert.equal((await imageInfo(room(p))).project, 'PicPak');
  for (const i of [0, 1, 12, 23, 29, 40, 5000, p.length - 33, p.length - 1]) { const b = room(p); b[i] ^= 1; assert.equal(await imageInfo(b), null, 'byte ' + i); } assert.equal(await imageInfo(p.subarray(0, 8000)), null);
});

test('B1 a saved copy: complete, startable, and of this very frame', async () => {
  const img = stockImage(), ok = await verifyCopy(img, MAC); assert.equal(ok.mac, MAC); assert.equal(ok.version, 'V9.9.0'); assert.equal(ok.sha256, createHash('sha256').update(img).digest('hex'));
  await assert.rejects(verifyCopy(img, '02:00:00:00:00:09'), /another frame/); await assert.rejects(verifyCopy(img.subarray(1), MAC), /wrong size/); await assert.rejects(verifyCopy(new Uint8Array(0x1000000).fill(0xFF), MAC), /start program/);
  const twist = async (o, n, re) => { const b = Buffer.from(img); b.fill(0, o, o + n); await assert.rejects(verifyCopy(b, MAC), re); };
  await twist(200, 1, /start program/); await twist(0x8000, 3, /layout/); await twist(0x9000 + 96, 60, /which frame/); await twist(0x49000, 0x2000, /which program/); await twist(0x50000 + 30000, 50, /missing or damaged/);
  // the address must be in its proper place: the same six bytes anywhere else prove nothing
  const b = Buffer.from(img); nvs('02:00:00:00:00:09').copy(b, 0x9000); Buffer.from(MAC.replace(/:/g, ''), 'hex').copy(b, 0x30000); await assert.rejects(verifyCopy(b, MAC), /another frame/);
  const ours = Buffer.from(img); program('picpak_family', '1', 60000, 3).copy(ours, 0x50000); await assert.rejects(verifyCopy(ours, MAC), /after our software/);
  assert.equal(nvsValue(nvs(MAC), 'phy', 'nothing'), null); assert.equal(nvsValue(nvs(MAC), 'other', 'cal_mac'), null);
});
test('the receipt on the frame', () => {
  const r = { mac: MAC, sha256: 'ab'.repeat(32), size: 1 << 24 }, s = makeReceipt(r); assert.deepEqual(readReceipt(s), r);
  for (const i of [0, 4, 8, 13, 60]) { const b = s.slice(); b[i] ^= 1; assert.equal(readReceipt(b), null); } assert.equal(readReceipt(new Uint8Array(4096).fill(0xFF)), null); assert.equal(readReceipt(new Uint8Array(4096)), null);
});
