// SPDX-License-Identifier: MIT
// What an installer writes for our program, byte for byte: the note, and the first settings of a frame. And what it finds in the settings of a frame that is in use.
// The examples come from the tests of the firmware, those of 1.2.0 and 1.3.0 were written by the real code of these versions.
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

import { crc32 } from 'node:zlib';
import { firstSettings, isNote, lived, makeNote, settingsIn } from '../src/note.js';
import { S, USUAL, entry, place, program, settingsRecord } from './helpers/sim.mjs';

const sector = (bytes, end = '') => { const s = Buffer.alloc(S, 0xFF); Buffer.from(bytes, 'hex').copy(s); s.write(end, S - 16); return s; }, whole = places => new Uint8Array(Buffer.concat(places)), hex = b => Buffer.from(b).toString('hex');
/** The paragraphs of a file with examples: [the words that each begins with, { key: value }, its bytes; or those of each sector]. */
const examples = file => readFileSync(new URL('../../fw/test/' + file, import.meta.url), 'utf8').split(/\n{2,}/).map(p => p.split('\n').filter(l => l && l[0] !== '#')).filter(p => p.length).map(([title, ...lines]) => {
  const x = {}, bytes = [''], end = []; for (const l of lines) { const [, k, v] = /^(\S+) ?(.*)$/.exec(l); if (k === 'bytes') bytes[bytes.length - 1] += v; else if (k === 'sector') bytes[+v] = '', bytes.length = +v + 1; else if (k === 'end') end[bytes.length - 1] = v; else x[k] = v; } return [title, x, Array.from(bytes, (b, i) => sector(b ?? '', end[i]))];
});
const settings = x => ({ interval: +x.interval, shuffle: +x.shuffle, battery_mark: +x.battery_mark, name: x.name, daily_at: +x.daily_at, zone: x.zone.split(' ').map(Number) });

test('the note and the first settings are the bytes that the firmware is tested with', () => {
  const all = examples('formats.txt'), notes = all.filter(([t]) => t.startsWith('note ')), records = all.filter(([t]) => t.startsWith('settings ')); assert.ok(notes.length >= 3 && records.length);
  for (const [title, x, [want]] of notes) {
    const of = { kind: +x.kind, mac: x.mac, build: x.build, records: +x.records, photos: +x.photos, erasing: +x.erasing, spare: +x.spare, witness: +x.witness, sum: parseInt(x.witness_crc, 16), gen: +x.settings_gen, settings: settings(x) }, note = makeNote(of);
    assert.equal(Buffer.from(note).toString('hex'), want.toString('hex'), title); if (of.kind === 1) assert.deepEqual(makeNote({ kind: 1, mac: x.mac, build: x.build, gen: 1 }), note, 'the usual settings are the usual ones');
    assert.ok(isNote(note, x.mac)); assert.ok(!isNote(note, '02:00:00:00:00:09'), 'of another frame'); for (let bit = 0; bit < 164 * 8; bit++) { note[bit >> 3] ^= 1 << (bit & 7); assert.ok(!isNote(note, x.mac), `${title}: bit ${bit} is wrong`); note[bit >> 3] ^= 1 << (bit & 7); }
  }
  assert.equal(hex(firstSettings()), hex(whole(all.find(([t]) => t === 'area after a first installation')[2]))); 
  for (const [title, x, [one]] of records) { const area = new Uint8Array(Buffer.concat([one, one, one])), { gen, used } = settingsIn(area); assert.deepEqual([gen, used, lived(area)], [+x.generation, x.photos !== '1', x.photos !== '1'], title); }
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
};
const cases = Object.entries(CASES).map(([title, text]) => [title, text.trim().split('\n').map(line => { const [a, b, c, want, why] = line.split('|').map(s => s.trim()); return { line: line.trim(), why, want: want === '-' ? null : page(want), area: whole([a, b, c].map((l, p) => place(p, ...l.split(/\s+/).filter(Boolean).map(page)))) }; })]);
/** Its generation and its content, or null */
const says = b => { if (!b) return null; const h = b.readUInt32LE(4) === 0x31535050 ? 16 : 32; return [b.readUInt32LE(8), hex(b.subarray(h, h + 144))]; }, read = area => { const s = settingsIn(area); return s && [s.gen, hex(s.content)]; };
for (const [title, list] of cases) test(title, () => { assert.ok(list.length > 5); assert.deepEqual(list.filter(c => JSON.stringify(read(c.area)) !== JSON.stringify(says(c.want))).map(c => `${c.line}  -> ${read(c.area)?.[0] ?? null}`), []); });

test('a note that would make no sense is never written', () => {
  const ok = { kind: 2, mac: '02:00:00:00:00:01', build: '0123456789ab', records: 3, gen: 4, settings: USUAL }; makeNote(ok); for (const bad of [{ gen: 0 }, { spare: 1, witness: 2 }, { gen: 0, spare: 1 }, { gen: 0, witness: 1 }, { build: '' }, { build: 'x'.repeat(17) }]) assert.throws(() => makeNote({ ...ok, ...bad }), /makes no sense/);
  for (const name of ['a"b', 'ü'.repeat(16)]) assert.throws(() => makeNote({ ...ok, settings: { ...USUAL, name } }), e => e.code === 'settings' && /another name/.test(e.message)); makeNote({ ...ok, settings: { ...USUAL, name: 'ü'.repeat(15) + 'x' } });
});
