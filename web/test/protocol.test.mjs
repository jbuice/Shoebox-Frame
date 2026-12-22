// SPDX-License-Identifier: MIT
import test from 'node:test';
import assert from 'node:assert/strict';
import { crc32 as zcrc } from 'node:zlib';
import { crc32, buildFrame, FrameParser, FrameClient, FrameRefused, NoAnswer, MAX_PAYLOAD, clipText, localTime } from '../src/protocol.js';
import { otaRecord, activeOta, parseTable, checkBackup } from '../src/flasher.js';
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

// a small imitation of the frame
function fake({ mute = 0 } = {}) {
  const up = {}, store = new Map(); let id = 0;
  const c = new FrameClient(async f => {
    const [q] = new FrameParser().feed(f), v = new DataView(q.payload.buffer), ok = (...b) => setTimeout(() => c.receive(buildFrame(q.type | 0x80, q.seq, Uint8Array.from([0, ...b]))));
    if (mute-- > 0) return;
    const u32 = n => [n & 255, n >> 8 & 255, n >> 16 & 255, n >>> 24];
    if (q.type === 0x10) { up.buf = new Uint8Array(v.getUint32(0, true)); up.crc = v.getUint32(4, true); up.title = new TextDecoder().decode(q.payload.subarray(19)); ok(); }
    else if (q.type === 0x11) { up.buf.set(q.payload.subarray(4), v.getUint32(0, true)); ok(...u32(0)); }
    else if (q.type === 0x12) { assert.equal(zcrc(up.buf), up.crc); store.set(++id, { ...up }); ok(...u32(id), ...u32(fake.lie ? 1 : up.crc)); }
    else if (q.type === 0x21) ok(...store.get(v.getUint32(0, true)).buf.subarray(v.getUint32(4, true), v.getUint32(4, true) + v.getUint16(8, true)));
    else if (q.type === 0x51) { up.time = q.payload; ok(...u32(-5 >>> 0)); }
    else setTimeout(() => c.receive(buildFrame(q.type | 0x80, q.seq, Uint8Array.from([3, ...new TextEncoder().encode('no such photo')]))));
  });
  return { c, up, store };
}
test('upload, read back, refusal, lost connection', async () => {
  const { c, up } = fake(), f = randomBytes(30000), steps = [];
  const id = await c.upload(f, { title: 'Zoë "1"\n', taken: 5 }, p => steps.push(p));
  assert.equal(up.title, 'Zoë 1'); assert.equal(steps.at(-1), 1); assert.equal(steps.length, 8);
  assert.deepEqual(Buffer.from(await c.read(id)), f);
  await assert.rejects(c.remove(9), e => e instanceof FrameRefused && e.status === 3 && e.message === 'no such photo');
  fake.lie = true; await assert.rejects(c.upload(f), /did not arrive correctly/); fake.lie = false;
  await assert.rejects(fake({ mute: 2 }).c.request(0x51, new Uint8Array(12), 50), NoAnswer);
  assert.equal((await fake({ mute: 1 }).c.request(0x51, new Uint8Array(12), 50)).length, 4);            // a lost request is repeated
  await assert.rejects(fake({ mute: 1 }).c.request(0x12, undefined, 50), NoAnswer);                       // but not one that would act twice
  const g = fake({ mute: 9 }).c, s = g.request(1); setTimeout(() => g.close()); await assert.rejects(s, /disconnected/); await assert.rejects(g.request(1), /disconnected/);
});

test('text is cut at whole characters', () => {
  assert.equal(clipText('äöü', 5), 'äö'); assert.equal(clipText('👨‍👩‍👧x', 4), '👨'); assert.equal(clipText('a"b\\c\u0007', 9), 'abc');
});

test('time zone and next daylight saving change', async () => {
  const zone = tz => d => { const p = Object.fromEntries(new Intl.DateTimeFormat('en-US', { timeZone: tz, hourCycle: 'h23', year: 'numeric', month: 'numeric', day: 'numeric', hour: 'numeric', minute: 'numeric', second: 'numeric' }).formatToParts(d).map(x => [x.type, +x.value]));
    return Math.round((Date.UTC(p.year, p.month - 1, p.day, p.hour, p.minute, p.second) - Math.floor(d / 1000) * 1000) / 60000); };
  const now = new Date('2026-12-24T12:00:00Z');
  assert.deepEqual(localTime(now, zone('America/New_York')), { utc: now / 1000, offset: -300, changeAt: Date.parse('2027-03-14T07:00:00Z') / 1000, offsetAfter: -240 });
  assert.deepEqual(localTime(now, zone('Asia/Kolkata')), { utc: now / 1000, offset: 330, changeAt: 0, offsetAfter: 330 });
  const { c, up } = fake(); assert.equal(await c.setTime(now), -5); assert.equal(up.time.length, 12);
});

test('update records equal those of the Python tool, and the bootloader rules', () => {
  const py = (seq, st) => execFileSync('python3', ['-I', '-c', 'import sys;sys.path.insert(0,sys.argv[1]);import otadata;sys.stdout.buffer.write(otadata.sector(int(sys.argv[2]),sys.argv[3]))', here('../../tools'), seq, st]);
  for (const [seq, v] of [[1, true], [2, false], [77, false]]) assert.deepEqual(Buffer.from(otaRecord(seq, v)), py(String(seq), v ? 'valid' : 'new'));
  const area = (a, b) => Uint8Array.from([...a, ...b]), blank = new Uint8Array(4096).fill(0xFF);
  assert.deepEqual(activeOta(area(otaRecord(3, true), otaRecord(4, false))), { sector: 1, seq: 4 });
  assert.deepEqual(activeOta(area(otaRecord(3, true), blank)), { sector: 0, seq: 3 });
  const bad = otaRecord(9, true); bad[28] ^= 1; assert.deepEqual(activeOta(area(otaRecord(3, true), bad)), { sector: 0, seq: 3 });
  assert.equal(activeOta(area(blank, blank)), null);
});

test('partition table and backup check', () => {
  const t = readFileSync(here('../../fw/prebuilt/partition-table.bin')), p = parseTable(t);
  assert.ok(p.some(x => x.name === 'photos' && x.offset === 0x350000 && x.size === 0xcb0000));
  const img = new Uint8Array(0x1000000).fill(0xFF); assert.match(checkBackup(img, ''), /not a complete/);
  img[0] = 0xE9; img.set(t, 0x8000); assert.match(checkBackup(img, 'AA:BB:CC:DD:EE:FF'), /another frame/);
  img.set([0x90, 0x64, 0x9B, 0x5B, 0xC6, 0xA0], 0x9100); assert.equal(checkBackup(img, 'AA:BB:CC:DD:EE:FF'), ''); assert.match(checkBackup(img, '90:64:9B:5B:C6:A1'), /another frame/);
  assert.match(checkBackup(img.subarray(1), ''), /not a complete/);
});
