// SPDX-License-Identifier: MIT
import nodetest from 'node:test';
import assert from 'node:assert/strict';
import { crc32 as zcrc } from 'node:zlib';
import { crc32, buildFrame, FrameParser, FrameClient, FrameRefused, NoAnswer, MAX_PAYLOAD, clipText, localTime } from '../src/protocol.js';
import { otaRecord, otaRecords, parseTable, coreLayout, ourLayout, imageInfo, NEW, VALID } from '../src/stock.js';
import { verifyCopy, nvsValue, makeReceipt, readReceipt } from '../src/installer.js';
import { stockImage, record, NEW_TABLE, STOCK_TABLE, nvs, program, table, MAC, SLOTS } from './helpers/sim.mjs';
import { infoOf } from './helpers/frame.mjs';
import { timeless } from './helpers/clock.mjs';
import { md5 } from '../src/md5.js';
import { createHash, randomBytes } from 'node:crypto';
import { execFileSync } from 'node:child_process';

const here = f => new URL(f, import.meta.url).pathname;
/** In simulated time: what a client waits for goes by at once, and no answer comes too late because the computer has something else to do. */
const test = (name, job) => nodetest(name, () => timeless(job));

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
function fake({ lose = () => false, twist = (q, p) => p, fw = '1.4.0', say = {} } = {}) {
  const up = {}, store = new Map(), log = [], v13 = !/^1\.[012]\./.test(fw); let id = 0;
  const u32 = n => [n & 255, n >> 8 & 255, n >> 16 & 255, n >>> 24], u16 = n => [n & 255, n >> 8];
  const c = new FrameClient(async f => {
    const [q] = new FrameParser().feed(f), p = q.payload, v = new DataView(p.buffer); log.push(q.type); if (lose(q, 'in')) return;
    const answer = (...b) => { if (!lose(q, 'out')) setTimeout(() => c.receive(buildFrame(q.type | 0x80, q.seq, twist(q, Uint8Array.from(b))))); }, ok = (...b) => answer(0, ...b), no = (s, t) => answer(s, ...new TextEncoder().encode(t));
    if (q.type === 1) ok(...new TextEncoder().encode(JSON.stringify({ ...infoOf(fw, MAC), ...say })));
    else if (q.type === 0x10) { const n = 19 + p[18]; up.open = { buf: new Uint8Array(v.getUint32(0, true)), crc: v.getUint32(4, true), added: v.getUint32(12, true), turns: p[16], title: new TextDecoder().decode(p.subarray(19, n)), tx: p.length > n ? v.getUint16(n, true) : 0 }; ok(); }
    else if (q.type === 0x11) { const o = v.getUint32(0, true); up.open.buf.set(p.subarray(4), o); ok(...u32(o + p.length - 4)); }
    else if (q.type === 0x12) {
      const same = x => x?.tx === v.getUint16(0, true) && x.crc === v.getUint32(2, true) && x.added === v.getUint32(6, true);
      if (p.length) { for (const [i, x] of store) if (!x.headless && same(x)) return ok(...u32(i), ...u32(x.crc)); if (v13 && !same(up.open) && [...store.values()].some(x => x.headless)) return no(10, 'cannot say: a photo cannot be read'); }
      if (!up.open) return no(7, 'no upload running'); store.set(++id, up.open); up.open = null; ok(...u32(id), ...u32(store.get(id).crc));
    }
    else if (q.type === 0x13) { up.open = null; ok(); }
    else if (q.type === 0x20) { const s = v.getUint16(0, true), l = [...store].slice(s, s + 2); ok(...u16(store.size), ...u16(s), l.length, ...l.flatMap(([i, x]) => [...u32(i), ...u32(x.headless ? 0 : x.crc), 0, 0, 0, 0, ...u32(x.headless ? 0 : x.added), x.headless ? 0 : x.turns ?? 0, 0, 1, 65])); }
    else if (q.type === 0x21) ok(...store.get(v.getUint32(0, true)).buf.subarray(v.getUint32(4, true), v.getUint32(4, true) + v.getUint16(8, true)));
    else if (q.type === 0x30) store.delete(v.getUint32(0, true)) ? ok() : no(3, 'no such photo');
    else if (q.type === 0x51) { up.time = p; ok(...u32(-5 >>> 0)); }
    else if (q.type === 0x61 && fw !== '1.3.0') { up.held = [...p]; ok(); }
    else no(2, 'unknown command');
  });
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
test('a page that was closed in the middle of a block and is there again at once is heard', async () => {
  // As the frame does it (fw/main/transport.c, proto_core.c): what has come of a request is only dropped when nothing at all has come for one second. Until then a question counts as the rest of it
  for (const half of [3000, 9]) {
    let asked = 0, last = Date.now(), parser = new FrameParser(); parser.feed(buildFrame(0x11, 7, new Uint8Array(4100)).subarray(0, half));
    const c = new FrameClient(async f => { const now = Date.now(); if (now - last > 1000) parser = new FrameParser(); last = now; asked++; for (const q of parser.feed(f)) c.receive(buildFrame(q.type | 0x80, q.seq, Uint8Array.from([0, ...new TextEncoder().encode(JSON.stringify(infoOf('1.4.0', MAC)))]))); });
    assert.equal((await c.hello(6000)).mac, MAC); assert.equal(asked, 2);
  }
});
test('M2 every photo arrives exactly once, whatever gets lost', async () => {
  for (const lost of ['in', 'out']) for (const type of [0x10, 0x11, 0x12]) for (const times of [1, 2]) {      // up to two in a row
    let n = 0; const { c, store } = fake({ lose: (q, w) => w === lost && q.type === type && ++n <= times }); await c.info();
    const f = randomBytes(30000);
    if (times === 2 && type !== 0x12) await assert.rejects(c.upload(f), NoAnswer); else { const id = await c.upload(f); assert.equal(store.size, 1, `${lost} ${type}`); assert.deepEqual(Buffer.from(store.get(id).buf), f); }
  }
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
test('"delete all" is given the time that the slowest frame needs for it: 24 s', async () => {
  for (const [ms, comes] of [[24000, true], [60000, false]]) {
    let n = 0; const c = new FrameClient(async f => { const [q] = new FrameParser().feed(f); n += q.type === 0x32; setTimeout(() => c.receive(buildFrame(q.type | 0x80, q.seq, Uint8Array.of(0))), q.type === 0x32 ? ms : 1); });
    await (comes ? c.clear() : assert.rejects(c.clear(), NoAnswer)); assert.equal(n, comes ? 1 : 2, 'asked for once, and once more only if no answer came');
  }
});
test('M2 a deletion whose answer got lost counts as done, a wrong id does not', async () => {
  let n = 0; const { c, store } = fake({ lose: (q, w) => w === 'out' && q.type === 0x30 && n++ < 1 }); await c.info(); const id = await c.upload(randomBytes(30000)); await c.remove(id); assert.equal(store.size, 0); await assert.rejects(c.remove(id), /no such photo/);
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

test('partition table: both factory variants and our own are understood, intact, and anything else fails closed', () => {
  const CORE = [['nvs', 1, 2, 0x9000, 0x40000], ['otadata', 1, 0, 0x49000, 0x2000], ['phy_init', 1, 1, 0x4B000, 0x1000], ['ota_0', 0, 0x10, SLOTS[0], 0x180000], ['ota_1', 0, 0x11, SLOTS[1], 0x180000]];
  const OURS = table([...CORE, ['storage', 1, 0x81, 0x350000, 0xCB0000]]);
  // the one fact that matters: both factory variants pass coreLayout, only our own table passes ourLayout — and ourLayout takes the rows or the raw area
  for (const [t, core, ours] of [[STOCK_TABLE, true, false], [NEW_TABLE, true, false], [OURS, true, true]]) {
    const b = new Uint8Array(t); assert.equal(!!coreLayout(b), core); assert.equal(ourLayout(b), ours); assert.equal(ourLayout(coreLayout(b)), ours);
  }
  assert.equal(parseTable(new Uint8Array(STOCK_TABLE)).length, 6);
  const t = new Uint8Array(OURS); for (let i = 0; i < 0xC0 + 64; i++) { const b = t.slice(); b[i] ^= 4; assert.equal(coreLayout(b), null, 'byte ' + i); assert.equal(ourLayout(b), false, 'byte ' + i); }
  for (const bad of [table(CORE), table([...CORE, ['storage', 1, 6, 0x350000, 0xCB0000], ['extra', 1, 6, 0xF80000, 0x1000]]), table([...CORE, ['storage', 1, 0x82, 0x350000, 0xCB0000]]), table([...CORE, ['storage', 0, 6, 0x350000, 0xCB0000]]),
    table([...CORE, ['storage', 1, 6, 0x360000, 0xCB0000]]), table([['nvs', 1, 2, 0xA000, 0x40000], ...CORE.slice(1), ['storage', 1, 6, 0x350000, 0xCB0000]]), table([...[...CORE].reverse(), ['storage', 1, 6, 0x350000, 0xCB0000]])])
    assert.equal(coreLayout(new Uint8Array(bad)), null, 'five rows, seven rows, a wrong row and alien offsets are not understood');
  assert.equal(ourLayout(new Uint8Array(table([...CORE, ['storage', 1, 6, 0x350000, 0xC00000]]))), false, 'a factory storage size is not ours');
  assert.equal(coreLayout(new Uint8Array(0xC00).fill(0xFF)), null); assert.equal(coreLayout(new Uint8Array(STOCK_TABLE).subarray(0, 0xC0)), null); assert.equal(ourLayout(new Uint8Array(0xC00).fill(0xFF)), false);
});

test('programs are checked like the chip does it', async () => {
  const p = new Uint8Array(program('PicPak', 'V1', 9000)), room = b => { const r = new Uint8Array(20000).fill(0xFF); r.set(b); return r; }; assert.equal((await imageInfo(room(p))).project, 'PicPak');
  for (const i of [0, 1, 12, 23, 29, 40, 5000, p.length - 33, p.length - 1]) { const b = room(p); b[i] ^= 1; assert.equal(await imageInfo(b), null, 'byte ' + i); } assert.equal(await imageInfo(p.subarray(0, 8000)), null);
});

test('B1 a saved copy: complete, startable, and of this very frame', async () => {
  // since 1.6.0 the facts carry the chain the frame came with, for the receipt: the sha256 of its start program region and the rows of its table
  const img = stockImage(), ok = await verifyCopy(img, MAC); assert.deepEqual(ok, { mac: MAC, sha256: createHash('sha256').update(img).digest('hex'), slot: 0, size: ok.size, version: 'V9.9.0',
    loader: createHash('sha256').update(img.subarray(0, 0x8000)).digest('hex'), table: parseTable(new Uint8Array(STOCK_TABLE)) }); const no = async (b, kind, re, mac = MAC) => assert.rejects(verifyCopy(b, mac), e => e.code === 'copy' && e.kind === kind && re.test(e.message));
  await no(img, 'other-frame', /another frame/, '02:00:00:00:00:09'); await no(img.subarray(1), 'damaged', /wrong size/); await no(new Uint8Array(0x1000000).fill(0xFF), 'damaged', /start program/);
  const twist = (...spots) => { const b = Buffer.from(img); for (const [o, n] of spots) b.fill(0, o, o + n); return b; };
  await no(twist([200, 1]), 'damaged', /start program/); await no(twist([0x8000, 3]), 'damaged', /layout/); await no(twist([0x9000, 0x40000]), 'damaged', /settings are damaged/); await no(twist([SLOTS[0] + 30000, 50], [SLOTS[1] + 30000, 50]), 'damaged', /missing or damaged/);
  // its loader goes on to the other half if one is damaged, and so does this. What a start record says about the program is no reason to refuse a frame that works, except "in the middle of an update"
  assert.deepEqual([(await verifyCopy(twist([SLOTS[0] + 30000, 50]), MAC)).slot, (await verifyCopy(twist([0x49000, 0x2000]), MAC)).slot], [1, 0]); for (const [state, fine] of [[0, false], [1, false], [2, true], [3, true], [4, true], [5, true], [0xFFFFFFFF, true]]) { const b = Buffer.from(img); b.writeUInt32LE(state, 0x49000 + 24); fine ? await verifyCopy(b, MAC) : await no(b, 'damaged', /in the middle of an update/); }
  // the address must be in its proper place: the same six bytes anywhere else prove nothing. If it is not there at all, the copy just does not say whose it is
  const b = Buffer.from(img); nvs('02:00:00:00:00:09').copy(b, 0x9000); Buffer.from(MAC.replace(/:/g, ''), 'hex').copy(b, 0x30000); await no(b, 'other-frame', /another frame/); assert.equal((await verifyCopy(stockImage({ mac: null }), MAC)).mac, null); assert.equal((await verifyCopy(twist([0x9000 + 96, 60]), MAC)).mac, null);
  for (const half of [0, 1]) { const ours = Buffer.from(img); program('picpak_family', '1', 60000, 3).copy(ours, SLOTS[half]); await no(ours, 'damaged', /when Shoebox was on the frame already/); } const begun = Buffer.from(img); begun[0x4F000] = 0x50; await no(begun, 'damaged', /installation had begun/);
  assert.equal(nvsValue(nvs(MAC), 'phy', 'nothing'), null); assert.equal(nvsValue(nvs(MAC), 'other', 'cal_mac'), null);
});
test('the receipt on the frame', () => {
  const r = { mac: MAC, sha256: 'ab'.repeat(32), size: 1 << 24 }, s = makeReceipt(r); assert.deepEqual(readReceipt(s), r); assert.deepEqual(readReceipt(makeReceipt({ something: 'newer than this page' })), {}, 'complete, but not understood: no copy fits it');
  for (const i of [0, 4, 8, 13, 60]) { const b = s.slice(); b[i] ^= 1; assert.equal(readReceipt(b), null); } assert.equal(readReceipt(new Uint8Array(4096).fill(0xFF)), null); assert.equal(readReceipt(new Uint8Array(4096)), null);
});
