// SPDX-License-Identifier: MIT
// What an installer writes for our program, byte for byte: the note, and the first settings of a frame. And what it finds in the settings of a frame that is in use.
// The examples come from the tests of the firmware, those of 1.2.0 and 1.3.0 were written by the real code of these versions.
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { crc32 } from 'node:zlib';
import { NOTE, firstSettings, isNote, lived, makeNote, oldSettings, settingsIn } from '../src/note.js';
import { CFG, NOTE as PLACE, S, SLOTS, SLOT_SIZE, USUAL, buildOf, noteOf, oldRecord, oldSettingsOf, program, settingsOf, settingsRecord, writeNote } from './helpers/sim.mjs';

const sector = hex => { const s = Buffer.alloc(S, 0xFF); Buffer.from(hex, 'hex').copy(s); return s; };
/** The paragraphs of a file with examples: [the words that each begins with, { key: value }, its bytes; or those of each sector]. */
const examples = file => readFileSync(new URL('../../fw/test/' + file, import.meta.url), 'utf8').split(/\n{2,}/).map(p => p.split('\n').filter(l => l && l[0] !== '#')).filter(p => p.length).map(([title, ...lines]) => {
  const x = {}, bytes = ['']; for (const l of lines) { const [, k, v] = /^(\S+) ?(.*)$/.exec(l); if (k === 'bytes') bytes[bytes.length - 1] += v; else if (k === 'sector') bytes[+v] = '', bytes.length = +v + 1; else x[k] = v; } return [title, x, Array.from(bytes, b => sector(b ?? ''))];
});
const settings = x => ({ interval: +x.interval, shuffle: +x.shuffle, battery_mark: +x.battery_mark, name: x.name, daily_at: +x.daily_at, zone: x.zone.split(' ').map(Number) });

test('the note and the first settings are the bytes that the firmware is tested with', () => {
  const all = examples('formats.txt'), notes = all.filter(([t]) => t.startsWith('note ')), records = all.filter(([t]) => t.startsWith('settings ')); assert.ok(notes.length >= 3 && records.length >= 2);
  for (const [title, x, [want]] of notes) {
    const of = { kind: +x.kind, mac: x.mac, build: x.build, records: +x.records, photos: +x.photos, erasing: +x.erasing, spare: +x.spare, witness: +x.witness, sum: parseInt(x.witness_crc, 16), gen: +x.settings_gen, settings: settings(x) }, note = makeNote(of);
    assert.equal(Buffer.from(note).toString('hex'), want.toString('hex'), title); if (of.kind === 1) assert.deepEqual(makeNote({ kind: 1, mac: x.mac, build: x.build, gen: 1 }), note, 'the usual settings are the usual ones');
    assert.ok(isNote(note, x.mac)); assert.ok(!isNote(note, '02:00:00:00:00:09'), 'of another frame'); for (let bit = 0; bit < 164 * 8; bit++) { note[bit >> 3] ^= 1 << (bit & 7); assert.ok(!isNote(note, x.mac), `${title}: bit ${bit} is wrong`); note[bit >> 3] ^= 1 << (bit & 7); }
  }
  assert.equal(Buffer.from(firstSettings()).toString('hex'), records[0][2][0].toString('hex')); assert.deepEqual(settings(records[0][1]), USUAL);
  for (const [title, x, [one]] of records) { const area = new Uint8Array(Buffer.concat([one, one, one])), { gen, used } = settingsIn(area); assert.deepEqual([gen, used, lived(area)], [+x.generation, x.photos !== '1', x.photos !== '1'], title); }
});
test('the simulated programs read and write the same bytes', () => {      // otherwise the tests with them would prove nothing
  assert.equal(NOTE, PLACE); const f = Buffer.alloc(0x400000, 0xFF), mac = '02:00:00:12:34:56'; program('picpak_family', '1.4.0', 9000, 5).copy(f, SLOTS[1]); const its = { records: 77, gen: 9, settings: { ...USUAL, name: 'Flur', zone: [60, 1774746000, 120] } };
  writeNote(f, 1, { mac, ...its }); const one = Buffer.from(f.subarray(SLOTS[1] + NOTE, SLOTS[1] + SLOT_SIZE)); assert.equal(Buffer.from(makeNote({ kind: 2, mac, build: buildOf(f, 1), ...its })).toString('hex'), one.toString('hex')); assert.deepEqual({ ...noteOf(f, 1, mac) }, { ...noteOf(f, 1, mac), kind: 2, ...its });
  for (const [title, x, [want]] of examples('formats.txt')) if (title.startsWith('settings ') && !x.app && !+x.crashes) assert.equal(settingsRecord(+x.generation, +x.photos, settings(x)).toString('hex'), want.toString('hex'), title);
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
  three({ blank: sector(''), 'a 1': settingsRecord(1, 1, a), 'b 2': settingsRecord(2, 2, b), 'c 2': settingsRecord(2, 2, c), 'c 3': settingsRecord(3, 2, c), 'one bit is wrong': flip(settingsRecord(9, 2, c), 30), old: oldRecord(5, a), 'a 4, after a reset': settingsRecord(4, 2, a, [0, 7]), 'b 4, after a reset': settingsRecord(4, 2, b, [0, 7]), 'c 5, after a reset': settingsRecord(5, 2, c, [0, 7]) }, (m, area, what) => {
    const want = settingsOf(m), got = settingsIn(area); assert.deepEqual(got && [got.gen, got.used], want && [want.gen, want.photos !== 1], what.join());
  });
});
test('settings that the owner has reset, and one sector that takes nothing any more still shows a copy from before: that one says nothing, whatever its number is, so the update can begin', () => {
  const area = (...l) => new Uint8Array(Buffer.concat(l)), old = gen => settingsRecord(gen, 2, { ...USUAL, name: 'Old' }), now = gen => settingsRecord(gen, 2, USUAL, [0, 0x12345678]);
  for (const before of [1, 2, 3, 9]) for (const at of [0, 1, 2]) for (const [x, y, gen] of [[3, 3, 3], [4, 3, 4], [3, 4, 4]]) { const l = [now(x), now(y)]; l.splice(at, 0, old(before)); assert.equal(settingsIn(area(...l))?.gen, gen, `${before} in sector ${at}, beside ${x} and ${y}`); }
  assert.equal(settingsIn(area(old(1), old(2), now(3)))?.gen, 2, 'a reset that was cut off has not happened'); assert.equal(settingsIn(area(old(1), now(3), sector(''))), null, 'two that have nothing to do with each other');
});
test('a note that would make no sense is never written', () => {
  const ok = { kind: 2, mac: '02:00:00:00:00:01', build: '0123456789ab', records: 3, gen: 4, settings: USUAL }; makeNote(ok); for (const bad of [{ gen: 0 }, { spare: 1, witness: 2 }, { gen: 0, spare: 1 }, { gen: 0, witness: 1 }, { build: '' }, { build: 'x'.repeat(17) }]) assert.throws(() => makeNote({ ...ok, ...bad }), /makes no sense/);
  for (const name of ['a"b', 'ü'.repeat(16)]) assert.throws(() => makeNote({ ...ok, settings: { ...USUAL, name } }), e => e.code === 'settings' && /another name/.test(e.message)); makeNote({ ...ok, settings: { ...USUAL, name: 'ü'.repeat(15) + 'x' } });
});
