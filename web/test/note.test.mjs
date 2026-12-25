// SPDX-License-Identifier: MIT
// What an installer writes for our program, byte for byte: the note, and the first settings of a frame. And what it finds in the settings of a frame that is in use.
// The examples come from the tests of the firmware, those of 1.2.0 and 1.3.0 were written by the real code of these versions.
import test from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { fileURLToPath } from 'node:url';
import { crc32 } from 'node:zlib';
import { NOTE, firstSettings, isNote, lived, makeNote, oldSettings, settingsIn } from '../src/note.js';
import { CFG, NOTE as PLACE, S, SLOTS, SLOT_SIZE, USUAL, buildOf, entry, logOf, noteOf, oldRecord, oldSettingsOf, place, program, prove, save, settingsOf, settingsRecord, tidy, writeNote } from './helpers/sim.mjs';

const sector = (bytes, end = '') => { const s = Buffer.alloc(S, 0xFF); Buffer.from(bytes, 'hex').copy(s); s.write(end, S - 16); return s; }, whole = places => new Uint8Array(Buffer.concat(places)), hex = b => Buffer.from(b).toString('hex');
/** The paragraphs of a file with examples: [the words that each begins with, { key: value }, its bytes; or those of each sector]. */
const examples = file => readFileSync(new URL('../../fw/test/' + file, import.meta.url), 'utf8').split(/\n{2,}/).map(p => p.split('\n').filter(l => l && l[0] !== '#')).filter(p => p.length).map(([title, ...lines]) => {
  const x = {}, bytes = [''], end = []; for (const l of lines) { const [, k, v] = /^(\S+) ?(.*)$/.exec(l); if (k === 'bytes') bytes[bytes.length - 1] += v; else if (k === 'sector') bytes[+v] = '', bytes.length = +v + 1; else if (k === 'end') end[bytes.length - 1] = v; else x[k] = v; } return [title, x, Array.from(bytes, (b, i) => sector(b ?? '', end[i]))];
});
/** Random numbers from a seed, so that everything can be repeated. */
const dice = seed => { let x = Math.imul(seed + 1, 2654435761) >>> 0 || 1; return n => { x ^= x << 13; x ^= x >>> 17; x ^= x << 5; x >>>= 0; return x % n; }; };
const settings = x => ({ interval: +x.interval, shuffle: +x.shuffle, battery_mark: +x.battery_mark, name: x.name, daily_at: +x.daily_at, zone: x.zone.split(' ').map(Number) });

test('the note and the first settings are the bytes that the firmware is tested with', () => {
  const all = examples('formats.txt'), notes = all.filter(([t]) => t.startsWith('note ')), records = all.filter(([t]) => t.startsWith('settings ')); assert.ok(notes.length >= 3 && records.length >= 2);
  for (const [title, x, [want]] of notes) {
    const of = { kind: +x.kind, mac: x.mac, build: x.build, records: +x.records, photos: +x.photos, erasing: +x.erasing, spare: +x.spare, witness: +x.witness, sum: parseInt(x.witness_crc, 16), gen: +x.settings_gen, settings: settings(x) }, note = makeNote(of);
    assert.equal(Buffer.from(note).toString('hex'), want.toString('hex'), title); if (of.kind === 1) assert.deepEqual(makeNote({ kind: 1, mac: x.mac, build: x.build, gen: 1 }), note, 'the usual settings are the usual ones');
    assert.ok(isNote(note, x.mac)); assert.ok(!isNote(note, '02:00:00:00:00:09'), 'of another frame'); for (let bit = 0; bit < 164 * 8; bit++) { note[bit >> 3] ^= 1 << (bit & 7); assert.ok(!isNote(note, x.mac), `${title}: bit ${bit} is wrong`); note[bit >> 3] ^= 1 << (bit & 7); }
  }
  assert.equal(hex(firstSettings()), hex(whole(all.find(([t]) => t === 'area after a first installation')[2]))); assert.deepEqual(settings(records[0][1]), USUAL);
  for (const [title, x, [one]] of records) { const area = new Uint8Array(Buffer.concat([one, one, one])), { gen, used } = settingsIn(area); assert.deepEqual([gen, used, lived(area)], [+x.generation, x.photos !== '1', x.photos !== '1'], title); }
});
test('the present format: what the program of the frame has written is read as it says itself', () => {
  const all = examples('formats.txt'), entries = all.filter(([t]) => t.startsWith('entry ')), areas = all.filter(([t]) => t.startsWith('area ')); assert.ok(entries.length >= 6 && areas.length >= 3 && areas.some(([, x]) => x.settled === '0') && areas.some(([, x]) => x.settled !== '0'));
  for (const [title, x, places] of areas) {
    const now = settingsIn(whole(places)), says = (entries.find(([, y]) => y.generation === x.settled)?.[2] ?? places)[0]; assert.equal(places.length, 3); if (x.settled === '0') { assert.equal(now, null, title); continue; }
    assert.equal(now?.gen, +x.settled, title); assert.equal(hex(now.content), hex(says.subarray(32, 176)), title);
  }
  // One entry alone in all three places, in one that it names itself, and in one that it does not name
  for (const [title, x, [one]] of entries) {
    const page = one.subarray(0, 256), alone = +x.sole - 1, now = settingsIn(whole([0, 1, 2].map(p => place(p, page)))); if (x.sealed === '0') { assert.equal(now, null, title); continue; }
    assert.equal(now?.gen, +x.generation, title); assert.equal(now.used, x.photos !== '1', title); assert.equal(hex(now.content), hex(page.subarray(32, 176)), title); for (const p of [0, 1, 2]) assert.equal(settingsIn(whole([0, 1, 2].map(q => place(q, ...(p === q ? [page] : [])))))?.gen, p === alone ? +x.generation : undefined, `${title}, only in place ${p + 1}`);
  }
});
test('the simulated programs read and write the same bytes', () => {      // otherwise the tests with them would prove nothing
  assert.equal(NOTE, PLACE); const f = Buffer.alloc(0x400000, 0xFF), mac = '02:00:00:12:34:56'; program('picpak_family', '1.4.0', 9000, 5).copy(f, SLOTS[1]); const its = { records: 77, gen: 9, settings: { ...USUAL, name: 'Flur', zone: [60, 1774746000, 120] } };
  writeNote(f, 1, { mac, ...its }); const one = Buffer.from(f.subarray(SLOTS[1] + NOTE, SLOTS[1] + SLOT_SIZE)); assert.equal(Buffer.from(makeNote({ kind: 2, mac, build: buildOf(f, 1), ...its })).toString('hex'), one.toString('hex')); assert.deepEqual({ ...noteOf(f, 1, mac) }, { ...noteOf(f, 1, mac), kind: 2, ...its });
  const all = examples('formats.txt'), of = (what, f) => { for (const [title, x, places] of all) if (title.startsWith(what + ' ')) f(x, places, title); }, three = s => s.split(' ').map(Number);
  of('settings', (x, [want], title) => { if (!x.app && !+x.crashes) assert.equal(hex(settingsRecord(+x.generation, +x.photos, settings(x))), hex(want), title); });
  of('entry', (x, [want], title) => assert.equal(hex(entry(+x.generation, +x.photos, settings(x), { mark: three(x.mark), sole: +x.sole, given: three(x.given), tries: three(x.tries), crashes: +x.crashes, app: x.app, list_from: +x.list_from, sealed: x.sealed === '1' })), hex(want.subarray(0, 256)), title));
  of('area', (x, places, title) => { const f = Buffer.alloc(CFG + 3 * S), now = settingsIn(whole(places)); places.forEach((s, p) => { s.copy(f, CFG + p * S); const pages = []; for (let o = 0; o < S - 256 && s[o] !== 0xFF; o += 256) pages.push(s.subarray(o, o + 256)); assert.equal(hex(place(p, ...pages)), hex(s), title); }); assert.equal(logOf(f)?.gen, now?.gen, title); });
});
test('the settings of 1.2.0 and 1.3.0: which sector the new version may use, and which one shows that nothing was saved since', () => {
  const all = examples('old_settings.txt'); assert.ok(all.length >= 10); for (const v of ['1.2.0', '1.3.0']) assert.ok(all.some(([, x]) => x.version === v));
  for (const [title, x, sectors] of all) {
    const area = new Uint8Array(Buffer.concat([0, 1, 2].map(i => sectors[i] ?? sector('')))), got = oldSettings(area); if (x.spare === 'none') { assert.equal(got, null, title); continue; }
    assert.ok(x.spare.split(' ').map(Number).includes(got.spare), `${title}: sector ${got.spare} is in use`); assert.equal(got.witness, +x.witness, title); assert.equal(got.sum, crc32(area.subarray(got.witness * S, (got.witness + 1) * S)), title); assert.ok(lived(area)); assert.equal(settingsIn(area), null);
  }
});
test('every arrangement of three sectors: the old version still knows its settings when the spare one has been written to; and what is in force in the present format', () => {
  const [a, b, c] = ['A', 'B', 'C'].map(name => ({ ...USUAL, name })), flip = (s, o) => { const x = Buffer.from(s); x[o] ^= 1; return x; };
  const past = sector(''), broken = sector('33'.repeat(200)); past.write('PAST'); const old = version => ({ blank: sector(''), past, broken, 'in use 1': oldRecord(1, a, { version }), 'in use 2': oldRecord(2, b, { version }), 'full 3': oldRecord(3, c, { version, state: 0xFFFFFFFC }), 'its header is wrong': flip(oldRecord(7, c, { version }), 5), 'the new version has begun': settingsRecord(1, 2, c) });
  const three = (kinds, f) => { const k = Object.keys(kinds); for (const x of k) for (const y of k) for (const z of k) { const m = Buffer.alloc(CFG + 3 * S); [x, y, z].forEach((n, i) => kinds[n].copy(m, CFG + i * S)); f(m, new Uint8Array(m.subarray(CFG)), [x, y, z]); } }; let some = 0;
  for (const version of ['1.2.0', '1.3.0']) three(old(version), (m, area, what) => {
    const known = oldSettingsOf(m, version), got = oldSettings(area); if (!got) return assert.ok(!what.some(w => /in use|full/.test(w)) || !what.some(w => /blank|past|begun/.test(w)), `${version}, ${what}: refused`);
    some++; assert.ok(/blank|past|begun/.test(what[got.spare]), what.join()); assert.equal(what[got.witness].slice(-1), String(Math.max(...what.map(w => +/(?:in use|full) (\d)/.exec(w)?.[1] || 0))), what.join()); settingsRecord(1, 2, c).copy(m, CFG + got.spare * S); if (known) assert.deepEqual(oldSettingsOf(m, version), known, `${version}, ${what}: the old version has lost its settings`);
  });
  assert.ok(some > 100);
  three({ blank: sector(''), 'a 1': settingsRecord(1, 1, a), 'b 2': settingsRecord(2, 2, b), 'c 2': settingsRecord(2, 2, c), 'c 3': settingsRecord(3, 2, c), 'c 3 in the log': place(0, entry(3, 2, c)), 'b 4 in the log': place(1, entry(1, 1), entry(4, 2, b)), 'one bit is wrong': flip(settingsRecord(9, 2, c), 30), old: oldRecord(5, a), 'a 4, after a reset': settingsRecord(4, 2, a, [0, 7]), 'b 4, after a reset': place(2, entry(4, 2, b, { mark: [0, 7] })), 'c 5, after a reset': settingsRecord(5, 2, c, [0, 7]) }, (m, area, what) => {
    const want = logOf(m), got = settingsIn(area); assert.deepEqual(got && [got.gen, got.used], want && [want.gen, want.photos !== 1], what.join());
  });
});

// ---- the settings of a frame in use ----

/** One page of the cases below. A number is an entry of this generation, with settings that no other one has. r: a record of 1.4; b: with other settings than the same number without it; m: of another origin. /1 = place 1 alone is enough; -1 = the older content of
 *  place 1 is given up with this entry, -1@3 = it was with 3. +60 = its content is so many bytes longer. ? = only prepared; ' = 8 of the 32 bits of its seal are missing, " = 9. _ = blank, ~ = as good as blank: 64 zeros, x = one zero more, 0 = zeros, o = 64 ones among them, X = one more. */
function page(word) {
  const some = (fill, bits) => { const p = Buffer.alloc(256, fill); for (let i = 0; i < bits; i++) p[i >> 3] ^= 1 << (i & 7); return p; }, odd = { _: [255, 0], '~': [255, 64], x: [255, 65], 0: [0, 0], o: [0, 64], X: [0, 65] }[word]; if (odd) return some(...odd);
  const [, m, b, r, gen, sole, list, more, seal] = /^(m?)(b?)(r?)(\d+)(?:\/(\d))?((?:-\d(?:@\d+)?)*)(?:\+(-?\d+))?(['"?]?)$/.exec(word), its = { ...USUAL, name: (b ? 'Other ' : 'Set ') + gen }, mark = [0, m ? 7 : 0], given = [0, 0, 0]; if (r) return settingsRecord(+gen, 2, its, mark);
  for (const [, p, at] of list.matchAll(/-(\d)(?:@(\d+))?/g)) given[p - 1] = +(at ?? gen); const e = entry(+gen, 2, its, { mark, sole: +(sole ?? 0), given, sealed: seal !== '?' }); if (/['"]/.test(seal)) e.writeUInt32LE(seal === '"' ? 0x1FF : 0xFF, 252);
  if (more) { const end = 176 + +more; e.fill(0x55, 176, Math.max(end, 180)); e.writeUInt16LE(144 + +more, 12); e.writeUInt32LE(crc32(e.subarray(0, end)), end); } return e;
}
/** place 1 | place 2 | place 3 | what is in force, - = nobody knows it, or the frame has to settle it first | why */
const CASES = {
  'the settings in force: what two places say last, or the one place that is enough alone': `
    1 2 3        | 1 2 3        | 1 2 3        | 3 | all three
    1 2 3        | 1 2 3        | 1 2          | 3 | one has not taken the newest one
    1 2 3        | 1 2 3        |              | 3 | one is blank
    1 2 3        | 1 2          | 1 2          | - | only one has the newest one: older ones are not told, and this one has to be settled
    1 2 3        | 1 2          |              | - |
    1            |              |              | - |
                 |              |              | - |
    1 2 3/1      | 1 2          | 1 2          | 3 | place 1 says that it is enough alone
    1 2          | 1 2          | 1 2 3/3      | 3 |
    3/1          | 3/1          | 2            | 3 |
    1 2 3/2      | 1 2          | 1 2          | - | that is another place
    1 2 3/4      | 1 2 3/4      | 1 2          | - | there is no place 4, so this is no entry
    1 2 3/1 x    | 1 2          | 1 2          | - | something is behind it
    1 2 3/1      | 1 2 4-1      | 1 2 4-1      | 4 | it was given up later
    1 2 3/1      | 1 2 4-1      |              | - |
    4            | 4 5-1?       | 4            | 4 | given up by an entry that was never sealed: that has not happened
    4            | 4 7-1@5?     | 4            | - | by an older one: it has
    7-1@5?       | 4            | 4            | - | and place 1 was begun anew after that. So something newer than 4 was in force
    7-1?         | 4            | 4            | 4 |
    7-1? 8-1@5?  | 4            | 4            | 4 |
    4            | b4           | 4            | - | two that say something else with the same number
    3/2-1        | 3/2-1 4/2-1  | 4-1@3-3      | 4 | the same settings twice with the same number: the power failed while place 1 was renewed, and the number was worked out again from the same places
    3/2-1        | 3/2-1 4/2-1  | b4-1@3-3     | - | other settings: nobody knows which
    4            | 4            | 4/3-1@2      | 4 | as long as they are the same, the one counts that is settled by itself, wherever it is: two places say it
    4/3          | 4            | 4            | 4 |
    4/2          | 4            | 4/2          | 4 |
    4/3          | 4/3          | 4/3-1        | 4 |
    4            | 3            | 4/3-1        | 4 | or the place that is enough alone
    4/1          | 4/2          |              | 4 | either of them
    4/2          | 4/1          |              | - | neither
    4/3          | 4            | 4 x          | - |
    3 4-3        | 4/2          | 3            | 4 |
    3 4-3        | 4/2 x        | 3            | - |
    5+60         | 5+60         |              | 5 | a later version may have more to say
    5+61         | 5+61         |              | - | but not so much, and not less
    5+-1         | 5+-1         |              | - |`,
  'a power cut in the middle of a saving: what is only prepared has not happened, and as long as something newer may be in force nothing older is told': `
    1 2 3?       | 1 2          | 1 2          | 2 | prepared in one place
    1 2 3?       | 1 2 3?       | 1 2          | - | in two: no two places are left that have the older one as their last word
    1 2 3        | 1 2 3?       | 1 2          | - | the first seal
    1 2 3        | 1 2 3        | 1 2          | 3 | the second one: now it has happened
    1 2 3        | 1 2 3        | 1 2 3?       | 3 |
    1 2 3'       | 1 2          | 1 2          | - | 24 of the 32 bits of a seal are enough for that
    1 2 3"       | 1 2          | 1 2          | 2 | 23 are not
    1 2 3'       | 1 2 3        | 1 2          | - | but such a place is not in order
    1 2 3'       | 1 2 3        | 1 2 3        | 3 |`,
  'places that are damaged: they say nothing, but what they may have known is not passed over': `
    1 2 x        | 1 2          | 1 2          | 2 | there may have been something, but two others say the same
    1 2 x        | 1 2          | 1            | - |
    1 x 2        | 1 2          | 1            | 2 | that was before it
    1 _ 2        | 1 2          | 1 2          | 2 |
    1 _ 2        | 1 2          | 1            | 2 | a page is missing before it: whatever that was, it was older
    1 x _ 2      | 1 2          | 1            | 2 |
    1 _ _ 2/1    | 1            | 1            | 2 |
    1 2 _ x      | 1 2          | 1            | - | behind it: that may have been something newer
    1 2 _ 3?     | 1 2          | 1            | - |
    1 2 _ 3?     | 1 2          | 1 2          | 2 |
    1 _ 3        | 1 2          | 1 2          | - | and what is behind a gap counts like anything else
    1 ~ 2        | 1 2          | 1            | 2 | some cells that do not hold are no entry
    1 2 ~        | 1 2          | 1            | 2 |
    1 2 0        | 1 2          | 1 2          | 2 | zeros: it was about to be erased, and nothing in it counts
    1 2 0        | 1 2          | 1            | - |
    1 2 3 0      | 1 2          | 1 2          | - | but something newer was sealed there
    b2 o         | 1 2          | 1 2          | 2 | some cells that take no zeros
    b2 X         | 1 2          | 1 2          | - | too many of them: damaged, and nothing else
    0            | 0            | 0            | - |
    x            | x            | 1            | - |`,
  'records of 1.4 beside entries: every moment of the first seconds after an update, one place after the other': `
    r2                       | r2                       | r2                       | 2     | before
    r2 3-1                   | r2                       | r2                       | -     | place 1 is given up, but only one says so
    r2 3-1                   | r2 3-1                   | r2                       | 3     |
    r2 3-1                   | r2 3-1                   | r2 3-1                   | 3     |
    0 3-1                    | r2 3-1                   | r2 3-1                   | 3     | it is erased
    _ 3-1                    | r2 3-1                   | r2 3-1                   | 3     |
                             | r2 3-1                   | r2 3-1                   | 3     |
    260-1@3?                 | r2 3-1                   | r2 3-1                   | 3     | it takes part again
    260-1@3?                 | r2 3-1 260-1@3?          | r2 3-1                   | -     |
    260-1@3                  | r2 3-1 260-1@3           | r2 3-1                   | 260-1@3 |
    260-1@3 261-1@3-2        | r2 3-1 260-1@3 261-1@3-2 | r2 3-1 260-1@3           | 261-1@3-2 | place 2
    260-1@3 261-1@3-2        | 0 3-1                    | r2 3-1 260-1@3 261-1@3-2 | 261-1@3-2 |
    518                      | 518                      | r2 3 260 261 518 519-3   | -     | place 3
    776                      | 776                      | 776                      | 776   | done
    r5                       | r5                       | r4                       | 5     | copies of 1.4 as they may be before that: a cut in the middle of a saving
    r5                       | r4                       | r4                       | -     | 1.4 itself would say 5 here. A new version on trial says nothing, and so the update would go back
    r5                       | r5                       |                          | 5     |
    r5                       | br5                      | br5                      | -     |
    5                        | r5                       | r4                       | 5     | the same settings in both formats are the same
    6                        | r5                       | r5                       | -     |`,
  'settings of different origin, as after the owner has started over: two places that agree win, whatever the number of the third one is, for it may take nothing any more': `
    1            | m3           | m3           | m3 |
    9            | m3           | m3           | m3 |
    m3           | r9           | m3           | m3 |
    mr3          | mr3          | r9           | mr3 |
    9 0          | m3           | m3           | m3 |
    10-2         | m3           | m3           | m3 | also what that one says about them
    m3 m4        | m3 m4        | 9            | m4 |
    8 9 m3       | m3           | m3           | m3 | it has got its copy: what was there before says nothing any more
    9-1@7-2@6 m3 | m3           | m3           | m3 | nor who was given up then, and when
    9 m3?        | m3           | m3           | m3 | and it does not count again because of a copy that never got its seal
    9 m3 m10?    | m3 m10?      | m3           | -  | a saving was cut off: this has to be settled first
    2            | 2            | m3           | 2 | starting over was cut off, so it has not happened
    1            | 2            | m3           | - | without two that agree nobody knows
    1            | m3           |              | - |
    3/1          | m2           |              | - | not even with one that says it is enough alone
    3/1          | 2 m4?        |              | 3 | where a place belongs is what its last sealed entry says: starting over was cut off, so it has not happened
    m3/1         | m3/1 x       | 9            | - | nor with two of which one is damaged
    r1           | r2           | mr3          | - |`,
};
const cases = Object.entries(CASES).map(([title, text]) => [title, text.trim().split('\n').map(line => { const [a, b, c, want, why] = line.split('|').map(s => s.trim()); return { line: line.trim(), why, want: want === '-' ? null : page(want), area: whole([a, b, c].map((l, p) => place(p, ...l.split(/\s+/).filter(Boolean).map(page)))) }; })]);
/** Its generation and its content, or null */
const says = b => { if (!b) return null; const h = b.readUInt32LE(4) === 0x31535050 ? 16 : 32; return [b.readUInt32LE(8), hex(b.subarray(h, h + 144))]; }, read = area => { const s = settingsIn(area); return s && [s.gen, hex(s.content)]; };
for (const [title, list] of cases) test(title, () => { assert.ok(list.length > 5); assert.deepEqual(list.filter(c => JSON.stringify(read(c.area)) !== JSON.stringify(says(c.want))).map(c => `${c.line}  -> ${read(c.area)?.[0] ?? null}`), []); });

test('an entry with one wrong bit, wherever it is, is not told, and nothing older either', () => {
  const area = whole([place(0, page('1'), page('2')), place(1, page('1'), page('2')), place(2, page('1'))]), full = whole([place(0, page('1'), page('2')), place(1, page('1'), page('2')), place(2, page('1'), page('2'))]); assert.equal(settingsIn(area)?.gen, 2);
  for (let bit = 0; bit < 2048; bit++) { const o = 256 + (bit >> 3), free = o >= 256 + 180 && o < 256 + 252; for (const [a, want] of [[area, free ? 2 : undefined], [full, 2]]) { a[o] ^= 1 << (bit & 7); assert.equal(settingsIn(a)?.gen, want, `bit ${bit}`); a[o] ^= 1 << (bit & 7); } }
});
test('has our software been at work here? Only what speaks of photos says so, also if it was never sealed or was about to be erased; the first settings are from an installer', () => {
  const none = entry(1, 1), used = entry(2, 2), at = (...l) => whole(l.map((pages, p) => place(p, ...pages))); assert.ok(!lived(firstSettings())); assert.ok(!lived(at([none], [none], [none]))); assert.ok(!lived(at([], [], [])));
  assert.ok(lived(at([none, used], [none, used], [none, used]))); assert.ok(lived(at([none], [none, entry(2, 2, USUAL, { sealed: false })], [none]))); assert.ok(lived(at([], [], [used, page('0')]))); assert.ok(lived(at([], [page('x'), page('_'), used], []))); assert.ok(!lived(at([page('x')], [page('0')], [none])));
  assert.ok(lived(at([settingsRecord(1, 2)], [], []))); assert.ok(!lived(at([settingsRecord(1, 1)], [settingsRecord(1, 1), none], [none])));
});
// All this says what somebody has understood of the program. So here the program itself is asked (helpers/places.c)
const CORE = fileURLToPath(new URL('../../fw/main/', import.meta.url)), THERE = /three_kept_t/.test(readFileSync(CORE + 'three_core.h', 'utf8')), AREA = 3 * S, { LIVES = 40, FROM = 1 } = process.env; let bin;
/** helpers/places.c with these words */
function places(args, input) {
  if (!bin) { const dir = mkdtempSync(tmpdir() + '/picpak-'); process.on('exit', () => rmSync(dir, { recursive: true, force: true })); execFileSync('gcc', ['-std=gnu11', '-O2', '-w', '-I' + CORE, fileURLToPath(new URL('helpers/places.c', import.meta.url)), CORE + 'three_core.c', CORE + 'proto_core.c', '-o', bin = dir + '/places']); }
  return execFileSync(bin, args.map(String), { input, maxBuffer: 1 << 30 });
}
const asked = areas => { const out = places(['read'], Buffer.concat(areas)); return areas.map((_, i) => out.subarray(16 * i, 16 * i + 16)); };
/** Does the page say what the program says? 0 = nobody knows it, 1 = it has to be settled first: both are nothing for the page */
const agree = (reader, area, said) => { const [known, gen, photos, sum] = [0, 4, 8, 12].map(o => said.readUInt32LE(o)), s = reader(area); return known === 2 ? !!s && s.gen === gen && s.used === (photos !== 1) && crc32(s.content) === sum : !s; };
/** What may go wrong in a memory, and more: a bit, a page or a place is another one, and entries have a right checksum that no program would write. d: dice */
function damage(b, d) {
  const any = () => S * d(3) + 256 * d(16), used = () => { for (let i = 0; i < 60; i++) { const o = S * d(3) + 256 * d(15); if (b.subarray(o, o + 256).some(v => v !== 255)) return o; } return 0; }, bits = (o, n) => { while (n--) b[o + d(256)] ^= 1 << d(8); };
  for (let i = 1 + d(4); i--;) { const o = used(), to = any(), p = S * d(3), what = d(13); switch (what) {
    case 0: bits(o, 1); break; case 1: b.fill(0, o, o + 256); break; case 2: b.fill(255, o, o + 256); break; case 3: b.copyWithin(to, o, o + 256); break; case 4: b.fill(255, o + 252, o + 256); break; case 5: b.writeUInt32LE((0xFFFFFFFF << d(32)) >>> 0, o + 252); break;
    case 6: b.copyWithin(p, S * d(3), S * d(3) + S); break; case 7: b.fill(255, p, p + S); break; case 8: b.fill(255, to, to + 256); bits(to, d(90)); break; case 9: b.fill(0, o, o + 256); bits(o, d(90)); break;
    default: {
      const u = i => b.readUInt32LE(o + i), old = u(4) === 0x31535050, h = old ? 16 : 32, end = h + b.readUInt16LE(o + 12), near = Math.max(0, u(8) + d(5) - 2); if (u(0) !== 0x54534150 || end > 236) break;
      switch (d(old ? 3 : 7)) { case 0: b.writeUInt32LE(near, o + 8); break; case 1: b[o + h + 128 + d(8)] ^= 1; break; case 2: b[o + h + d(144)] ^= 1; break; case 3: b[o + 14] = d(5); break; case 4: b.writeUInt32LE(near, o + 16 + 4 * d(3)); break; case 5: b[o + 28 + d(3)] = d(3); break; case 6: b.writeUInt32LE(u(8), o + 16 + 4 * d(3)); }
      b.writeUInt32LE(crc32(b.subarray(o, o + end)), o + end); }
  } }
}
test(`the page says the same as the program of the frame: in all these cases, in ${LIVES} lives with power cuts and places in trouble, and as many in which the owner starts over, from ${FROM} on, and after damage by chance`, { skip: !THERE && 'needs the settings program of version 1.5' }, t => {
  const list = cases.flatMap(([, l]) => l); asked(list.map(c => c.area)).forEach((said, i) => assert.ok(agree(settingsIn, list[i].area, said), `the program says something else: ${list[i].line}  -> ${[0, 4].map(o => said.readUInt32LE(o))}`));
  const seen = [0, 0, 0], wrong = [], simple = area => { for (let i = 14; i >= 0; i--) for (const [p, q] of [[0, 1], [0, 2], [1, 2]]) { const [a, b] = [p, q].map(p => Buffer.from(area.subarray(S * p + 256 * i, S * p + 256 * i + 256))); if (a.equals(b) && a.readUInt32LE(4) === 0x32535050) return { gen: a.readUInt32LE(8), used: a[136] !== 1, content: a.subarray(32, 176) }; } return null; }; let n = 0, missed = 0;
  const look = (area, said, what) => { n++; seen[said.readUInt32LE(0)]++; if (!agree(settingsIn, area, said)) wrong.push(what); if (!agree(simple, area, said)) missed++; };
  for (let from = +FROM; from < +FROM + +LIVES; from += 20) for (const word of ['lives', 'over']) {
    const out = places([word, from, Math.min(20, +FROM + +LIVES - from)]), d = dice(from), areas = []; for (let o = 0; o < out.length; o += AREA + 16) { const area = out.subarray(o + 16, o + 16 + AREA); look(area, out.subarray(o, o + 16), `${word} from ${from}, moment ${areas.length}`); areas.push(area); }
    for (const area of areas) damage(area, d); asked(areas).forEach((said, i) => look(areas[i], said, `${word} from ${from}, moment ${i}, damaged`));
  }
  assert.deepEqual(wrong.slice(0, 5), []); t.diagnostic(`${n} areas compared: ${seen[2]} settled, ${seen[1]} that have to be settled first, ${seen[0]} that nobody knows`); assert.ok(seen.every(k => k > n / 20)); assert.ok(missed > n / 20, 'a reader that only looks for two that are the same would do as well');
});
// A life seldom gets to what makes the difference between two rules. Pages by chance do, because all their numbers are small ones: two entries out of three have something to do with each other
test(`the page says the same as the program of the frame, whatever is in the pages: ${50 * LIVES} times words by chance, from ${FROM} on`, { skip: !THERE && 'needs the settings program of version 1.5' }, t => {
  const d = dice(+FROM), any = l => l[d(l.length)], list = Array.from({ length: 50 * LIVES }, () => {
    const top = 2 + d(6), marks = d(4), given = p => (d(7) ? '' : `-${p}` + (d(2) ? `@${1 + d(top + 1)}` : '')), word = first => (d(7) ? (d(4) < marks ? 'm' : '') + (d(12) ? '' : 'b') + (first && !d(6) ? `r${1 + d(top)}` : 1 + d(top) + (d(6) ? '' : `/${1 + d(3)}`) + [1, 2, 3].map(given).join('') + any(['', '', '', '', '', '', '?', '?', "'", '"'])) : any(['_', '~', 'x', '0', 'o', 'X']));
    const both = Array.from({ length: d(4) }, (_, i) => word(!i)); return [0, 1, 2].map(() => { const l = d(3) ? both.slice(0, d(4) ? 9 : d(4)) : []; for (let i = d(4); i--;) l.push(word(!l.length)); return l; });
  });
  const areas = list.map(l => whole(l.map((words, p) => place(p, ...words.map(page))))), seen = [0, 0, 0], wrong = []; asked(areas).forEach((said, i) => { seen[said.readUInt32LE(0)]++; if (!agree(settingsIn, areas[i], said)) wrong.push(`${list[i].map(l => l.join(' ')).join(' | ')}  -> ${settingsIn(areas[i])?.gen ?? null}, the program ${[0, 4].map(o => said.readUInt32LE(o))}`); });
  assert.deepEqual(wrong.slice(0, 5), []); t.diagnostic(`${areas.length} areas compared: ${seen[2]} settled, ${seen[1]} that have to be settled first, ${seen[0]} that nobody knows`); assert.ok(seen.every(k => k > areas.length / 50));
});
test('the simulated frames of version 1.5 do with their places what its program does, byte for byte: on trial, when they are confirmed, at each saving, with the next start, and when that looks like a trial once more', { skip: !THERE && 'needs the settings program of version 1.5' }, () => {
  const all = f => Buffer.from(f.subarray(CFG, CFG + AREA)), body = (photos, its, mark) => entry(1, photos, its, { mark }).subarray(32, 176), its = i => ({ ...USUAL, interval: 60 * i, name: 'number ' + i }), SAVED = 40;
  const old = [['copies of 1.4', [0, 1, 2].map(() => settingsRecord(5, 2, its(0)))], ['the first settings', [0, 1, 2].map(p => place(p, entry(1, 1, USUAL)))], ['a frame in use', [0, 1, 2].map(p => place(p, ...[3, 4, 5, 6, 7, 8, 9].slice(p).map(i => entry(i, 2, its(i)))))],
    ['one place took nothing for a while', [place(0, entry(3, 2, its(3)), entry(4, 2, its(4))), place(1, entry(3, 2, its(3))), place(2, entry(2, 2, its(2)), entry(3, 2, its(3)), entry(4, 2, its(4)))]],
    ['the fullest place is enough alone', [0, 1, 2].map(p => place(p, ...[3, 4, 5].slice(p).map(i => entry(i, 2, its(i))), entry(9, 2, its(9), { sole: 1 })))],
    ...[[0, 1], [2, 0], [1, 2]].map(([spare, witness]) => [`version 1.3, sector ${spare} is spare`, [0, 1, 2].map(i => (i === witness ? oldRecord(9, its(0)) : i === spare ? sector('50415354') : oldRecord(8, its(1)))), { spare, witness, settings: its(0), own: 0x12345678 }]),
    ['version 1.3 that has saved only once', [oldRecord(1, its(0)), sector(''), sector('')], { spare: 1, witness: 0, settings: its(0), own: 0x12345678 }]];
  // t = on trial, c = confirmed, s = something is saved, n = the next start; T, N = the same for the version after that, whose note says nothing of 1.2 or 1.3
  for (const [what, places3, note] of old) for (const steps of ['tc' + 's'.repeat(SAVED) + 'ntn', 'tcTNssTN']) {
    const f = Buffer.alloc(CFG + AREA), mark = [note?.own ?? 0, 0], before = Buffer.concat(places3), saved = []; before.copy(f, CFG);
    const mine = Array.from(steps, l => { if (/t/i.test(l)) prove(f, l === 't' ? note : undefined); else if (l === 's') { const it = its(10 + saved.length); saved.push(body(2, it, mark)); save(f, '1.5.0', { settings: it }); } else tidy(f, true); return all(f); });
    const real = places(['keep', steps, ...(note ? [note.spare, note.witness] : [])], Buffer.concat([before, ...(note ? [body(2, note.settings, mark)] : []), ...saved])); assert.equal(real.length, steps.length * AREA);
    mine.forEach((area, i) => {
      const is = real.subarray(AREA * i, AREA * (i + 1)), when = `${what}, after ${steps.slice(0, i + 1).replace(/s{4,}/, a => `${a.length} times s `)}`, gens = a => [0, 1, 2].map(p => Array.from({ length: 15 }, (_, k) => a.readUInt32LE(S * p + 256 * k + 8)).filter(n => n !== 0xFFFFFFFF).join(' ')).join(' | ');
      if (!area.equals(is)) assert.fail(`${when}: ${gens(area)}, and the program has ${gens(is)}`); if (!(note && !i)) assert.equal(settingsIn(new Uint8Array(area))?.gen, logOf(Buffer.concat([Buffer.alloc(CFG), area]))?.gen, when);
    });
  }
});
test('a note that would make no sense is never written', () => {
  const ok = { kind: 2, mac: '02:00:00:00:00:01', build: '0123456789ab', records: 3, gen: 4, settings: USUAL }; makeNote(ok); for (const bad of [{ gen: 0 }, { spare: 1, witness: 2 }, { gen: 0, spare: 1 }, { gen: 0, witness: 1 }, { build: '' }, { build: 'x'.repeat(17) }]) assert.throws(() => makeNote({ ...ok, ...bad }), /makes no sense/);
  for (const name of ['a"b', 'ü'.repeat(16)]) assert.throws(() => makeNote({ ...ok, settings: { ...USUAL, name } }), e => e.code === 'settings' && /another name/.test(e.message)); makeNote({ ...ok, settings: { ...USUAL, name: 'ü'.repeat(15) + 'x' } });
});
