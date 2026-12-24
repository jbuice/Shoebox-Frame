// SPDX-License-Identifier: MIT
// What an installer writes for our program besides the program itself: the note that comes with it, and the first settings of a frame. Byte for byte as docs/DESIGN.md has
// it (sections 3 and 4); fw/main/note.c and three_core.c read it. And what an installer has to know about the settings that are on the frame already.
import { Stop, clipText, crc32 } from './protocol.js';
import { SECTOR, SLOT_SIZE, blank, isBlank, view } from './stock.js';

/** Where the note is in a half: its last sector. So a program must be shorter than this. */
export const NOTE = SLOT_SIZE - SECTOR;
const NOWHERE = 255, MARK = 0x31555050, PAST = 0x54534150, RECORD = 0x31535050, LEN = 144, u32 = (b, o) => view(b).getUint32(o, true), text = new TextEncoder();      // "PPU1", "PAST", "PPS1"
/** What a frame has before anybody has chosen anything (fw/main/settings.c, USUAL). */
const FIRST = { interval: 86400, shuffle: 0, battery_mark: 1, name: '', daily_at: 480, zone: [0] };

/** settings_t (fw/main/settings.h), 104 bytes, from the fields of INFO. */
function settingsBytes({ interval, shuffle, battery_mark, name, daily_at, zone }) {
  const b = new Uint8Array(104), v = view(b), n = text.encode(name);
  if (clipText(name, 31) !== name) throw new Stop('settings', 'The name of this frame has a character that cannot be taken over.', 'Let the frame start, give it another name on the photo page, then try again.');
  v.setUint32(0, interval, true); b[4] = shuffle; b[5] = battery_mark; b.set(n, 6); v.setUint16(38, daily_at, true); v.setInt16(40, zone[0], true);
  if (zone.length > 1) { v.setInt16(42, zone[2], true); v.setUint32(44, zone[1], true); }
  for (let k = 3, o = 48; k < zone.length; k += 2, o += 8) { v.setUint32(o, zone[k], true); v.setInt16(o + 4, zone[k + 1], true); }
  return b;
}

/** kind: 1 = first installation, 2 = update. build: of the program that it belongs to, as INFO gives it. records, photos, erasing, settings: from the last INFO of the version before.
 *  spare, witness, sum: see oldSettings(). gen: the generation of the settings, if they have the present format. */
export function makeNote({ kind, mac, build, records = 0, photos = 0, erasing = 0, spare = NOWHERE, witness = NOWHERE, sum = 0, gen = 0, settings = FIRST }) {
  const s = blank(SECTOR), b = s.subarray(0, 164).fill(0), v = view(b), name = text.encode(build); if (!name.length || name.length > 16 || (spare === NOWHERE) !== !!gen || (spare === NOWHERE) !== (witness === NOWHERE)) throw new Error('Internal safety check: this note makes no sense.');
  v.setUint32(0, MARK, true); v.setUint16(4, 160, true); v.setUint16(6, kind, true); b.set(mac.split(':').map(x => parseInt(x, 16)), 8); b.set(name, 16);
  [records, photos, erasing].forEach((n, i) => v.setUint32(32 + 4 * i, n, true)); b[44] = spare; b[45] = witness; v.setUint32(48, sum, true); v.setUint32(52, gen, true); b.set(settingsBytes(settings), 56);
  v.setUint32(160, crc32(b.subarray(0, 160)), true); return s;
}
/** Is this a note for the frame `mac`? Then an installer has begun to put a program of ours into this half, and nothing of the original is there any more that could start. */
export const isNote = (s, mac) => u32(s, 0) === MARK && u32(s, 160) === crc32(s.subarray(0, 160)) && Array.from(s.subarray(8, 14), x => x.toString(16).padStart(2, '0')).join(':').toUpperCase() === mac;

/** One sector with the settings of a frame that has never had any: "photos NONE YET", generation 1. All three sectors get it. */
export function firstSettings() {
  const s = blank(SECTOR), b = s.subarray(0, 20 + LEN).fill(0), v = view(b); v.setUint32(0, PAST, true); v.setUint32(4, RECORD, true); v.setUint32(8, 1, true); v.setUint16(12, LEN, true);
  b.set(settingsBytes(FIRST), 16); b[16 + 104] = 1; v.setUint32(16 + LEN, crc32(b.subarray(0, 16 + LEN)), true); return s;
}
/** The record in one sector: { gen, used: has there ever been a list of photos, bytes, mark: where these settings come from }, or null. */
function copyIn(s) {
  const end = 16 + (u32(s, 12) & 0xFFFF); if (u32(s, 0) !== PAST || u32(s, 4) !== RECORD || !u32(s, 8) || end < 16 + LEN || end > SECTOR - 260 || crc32(s.subarray(0, end)) !== u32(s, end)) return null;
  return { gen: u32(s, 8), used: s[16 + 104] !== 1, bytes: s.slice(16, 16 + LEN).join(), mark: s.slice(16 + 128, 16 + 136).join() };
}
const sectors = area => [0, 1, 2].map(i => area.subarray(i * SECTOR, (i + 1) * SECTOR));
/** The settings in force in the present format, by the rule of the frame (in_force in fw/main/three_core.c): two of three copies have to be good and have the same mark, and the newest of these must not contradict each other. One with another
 *  mark is from before a reset, or from an earlier trial, and says nothing. -> { gen, used } or null: nobody knows. */
export function settingsIn(area) {
  const good = sectors(area).map(copyIn).filter(Boolean), kin = (a, b) => a !== b && a.mark === b.mark, top = good.filter(a => good.some(b => kin(a, b))).sort((a, b) => b.gen - a.gen)[0];
  return !top || good.some(b => kin(top, b) && b.gen === top.gen && b.bytes !== top.bytes) ? null : top;
}
/** ESP-IDF's format, which versions 1.2 and 1.3 use: is this sector in use? Only with a right header and one of three states. */
const inUse = s => [0xFFFFFFFE, 0xFFFFFFFC, 0xFFFFFFF8].includes(u32(s, 0)) && crc32(s.subarray(4, 28), 0xFFFFFFFF) === u32(s, 28);
/** Has our software been at work on this frame? Positively: a record of ours that speaks of photos, or settings of an older version. The first settings alone come from an installer. */
export const lived = area => sectors(area).some(s => copyIn(s)?.used || inUse(s));
/** The new version does not read the settings of 1.2 and 1.3; it gets them with the note. But it needs a sector that the version before can do without (spare): a blank one, or one that says itself that it does not count
 *  any more. And one that shows that nothing has been saved since (witness): the one that was written last. -> { spare, witness, sum: CRC-32 of the witness }, or null: there are none. */
export function oldSettings(area) {
  const all = sectors(area).map((s, i) => ({ i, s, free: isBlank(s) || u32(s, 0) === PAST, used: inUse(s), seq: u32(s, 4) })), witness = all.filter(x => x.used).sort((a, b) => b.seq - a.seq)[0], spare = all.find(x => x.free);
  return witness && spare ? { spare: spare.i, witness: witness.i, sum: crc32(witness.s) } : null;
}
