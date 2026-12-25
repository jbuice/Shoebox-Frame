// SPDX-License-Identifier: MIT
// What an installer writes for our program besides the program itself: the note that comes with it, and the first settings of a frame. Byte for byte as docs/DESIGN.md has
// it (sections 3 and 4); fw/main/note.c and three_core.c read it. And what an installer has to know about the settings that are on the frame already.
import { Stop, clipText, crc32 } from './protocol.js';
import { SECTOR, SLOT_SIZE, blank, isBlank, view } from './stock.js';

/** Where the note is in a half: its last sector. So a program must be shorter than this. */
export const NOTE = SLOT_SIZE - SECTOR;
const NOWHERE = 255, MARK = 0x31555050, PAST = 0x54534150, RECORD = 0x31535050, ENTRY = 0x32535050, LEN = 144, PAGE = 256, u32 = (b, o) => view(b).getUint32(o, true), text = new TextEncoder();      // "PPU1", "PAST", "PPS1", "PPS2"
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

const sectors = area => [0, 1, 2].map(i => area.subarray(i * SECTOR, (i + 1) * SECTOR)), ones = b => b.reduce((n, x) => { for (; x; x &= x - 1) n++; return n; }, 0);
/** The settings of a frame that has never had any, in each of its three places: "photos NONE YET", generation 1. Nobody knows of a list of photos, so the number from which on one counts (list_from, bytes 136 to 139 of the content) is 0: the
 *  frame writes that down itself. And at the end the text by which the frame sees that a place can be read. */
export function firstSettings() {
  const area = blank(3 * SECTOR); sectors(area).forEach((s, p) => {
    const v = view(s.fill(0, 0, 180)); [PAST, ENTRY, 1, LEN].forEach((n, i) => v.setUint32(4 * i, n, true)); s.set(settingsBytes(FIRST), 32); s[136] = 1; v.setUint32(176, crc32(s.subarray(0, 176)), true); s.fill(0, PAGE - 4, PAGE); s.set(text.encode(`This is place ${p + 1}.`), SECTOR - 16); });
  return area;
}
/** What one page says, by the rules of the frame (understand in fw/main/three_core.c): an entry of the log, or the record of 1.4, which counts as one at the beginning of its sector. null: neither. used: has there ever been a list of photos;
 *  mark: where these settings come from; is: another one with the same is the same entry; sealed: for that 24 of the 32 bits are enough, firm: all of them. */
function entryIn(b, first) {
  const old = first && u32(b, 4) === RECORD, head = old ? 16 : 32, end = head + (u32(b, 12) & 0xFFFF), left = ones(b.subarray(PAGE - 4));
  if (u32(b, 0) !== PAST || !(old || u32(b, 4) === ENTRY) || !u32(b, 8) || end < head + LEN || end > 236 || crc32(b.subarray(0, end)) !== u32(b, end) || !(old || b[14] < 4)) return null;
  const c = b.subarray(head, head + LEN), of = old ? new Uint8Array(32) : b, gen = u32(b, 8);
  return { gen, content: c, sole: of[14], given: [16, 20, 24].map(o => u32(of, o)), used: c[104] !== 1, mark: c.subarray(128, 136).join(), is: [gen, of[14], ...of.subarray(16, 31), ...c].join(), sealed: old || left < 9, firm: old || !left };
}
/** What one of the three places says (look, there). all: every entry in it, in the order of time. word: the last one with its seal; clean: nothing is behind it. (If something is missing before it, that was older); mark: that of the word. top: the newest one with a seal; since: with which generation the
 *  older content of each place was given up. A page with only a few zeros is as good as blank, and one with only a few ones says that all of this place was about to be erased: then nothing in it counts, only `top` still shows what there was. */
function placeIn(s, p) {
  const all = [], most = l => Math.max(0, ...l); let zeros = false, last;
  for (let i = 0; i < 15; i++) {
    const b = s.subarray(i * PAGE, (i + 1) * PAGE), n = ones(b), e = entryIn(b, !i); if (n > 1983) continue;
    zeros ||= n < 65; last = e; if (e) all.push({ ...e, i });
  }
  // What an entry announces itself has only happened if it was sealed. And where the mark changes the owner has started over, and the numbers began anew: what was said before that is nothing to those of now
  let from = 0; all.forEach((e, k) => { const before = all.slice(0, k), was = before.filter(x => x.sealed).at(-1) ?? before.at(-1); if (e.sealed && was && was.mark !== e.mark) from = k; });
  const now = all.slice(from), sealed = now.filter(e => e.sealed), given = (q, own) => most(now.filter(e => e.sealed || e.given[q] !== e.gen || (own && !e.i)).map(e => e.given[q])), top = sealed.reduce((a, e) => (a?.gen >= e.gen ? a : e), null), mine = given(p, true);
  if (zeros) return { p, all, top, since: [0, 0, 0] }; return { p, all, top, word: sealed.at(-1), mark: sealed.at(-1)?.mark, clean: !!last?.firm, since: [0, 1, 2].map(q => given(q)), anew: all[0]?.i === 0 && mine !== all[0].gen ? mine : 0 };
}
/** The settings in force, if the frame itself would tell them: by its own rule (weigh, there). Two places have them as their last word, or the one that they name themselves, and nothing anywhere speaks of anything later. -> { gen, used, content }, or null: nobody
 *  knows them, or, as after a power cut in the middle of a saving, the frame has to settle them first. The copies of 1.4 count in the same way, also beside entries: in its first seconds 1.5 renews one place after the other. */
export function settingsIn(area) {
  const v = sectors(area).map(placeIn), words = v.filter(x => x.word), two = words.find((a, k) => a.clean && words.some((b, i) => i > k && b.clean && b.word.is === a.word.is))?.word;
  // With another mark they are from before a reset, or from an earlier trial. Then two that agree win, and without two nobody knows
  if (!two && words.some(x => x.mark !== words[0].mark)) return null; const ours = e => !two || e.mark === two.mark, kin = v.filter(x => !x.word || ours(x)), since = q => Math.max(...kin.map(x => x.since[q]));
  // The highest number counts. If it is there twice, and with the same settings, it was only worked out twice, after a power cut: then one of the two has to be settled by itself. With other settings nobody knows
  const live = kin.filter(x => x.word?.gen >= since(x.p)), gen = Math.max(...live.map(x => x.word.gen)), last = live.filter(x => x.word.gen === gen), w = last[0]?.word;
  if (!w || last.some(x => x.word.content.join() !== w.content.join()) || v.some(x => x.top?.gen > gen && ours(x.top)) || kin.some(x => x.anew > gen)) return null;
  const told = last.filter(x => x.clean); return told.some((x, k) => x.p === x.word.sole - 1 || told.some((y, i) => i > k && y.word.is === x.word.is)) ? w : null;
}
/** ESP-IDF's format, which versions 1.2 and 1.3 use: is this sector in use? Only with a right header and one of three states. */
const inUse = s => [0xFFFFFFFE, 0xFFFFFFFC, 0xFFFFFFF8].includes(u32(s, 0)) && crc32(s.subarray(4, 28), 0xFFFFFFFF) === u32(s, 28);
/** Has our software been at work on this frame? Positively: a record of ours that speaks of photos, or settings of an older version. The first settings alone come from an installer. */
export const lived = area => sectors(area).some((s, p) => inUse(s) || placeIn(s, p).all.some(e => e.used));
/** The new version does not read the settings of 1.2 and 1.3; it gets them with the note. But it needs a sector that the version before can do without (spare): a blank one, or one that says itself that it does not count
 *  any more. And one that shows that nothing has been saved since (witness): the one that was written last. -> { spare, witness, sum: CRC-32 of the witness }, or null: there are none. */
export function oldSettings(area) {
  const all = sectors(area).map((s, i) => ({ i, s, free: isBlank(s) || u32(s, 0) === PAST, used: inUse(s), seq: u32(s, 4) })), witness = all.filter(x => x.used).sort((a, b) => b.seq - a.seq)[0], spare = all.find(x => x.free);
  return witness && spare ? { spare: spare.i, witness: witness.i, sum: crc32(witness.s) } : null;
}
