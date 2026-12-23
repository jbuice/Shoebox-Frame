// SPDX-License-Identifier: MIT
// What a frame's flash looks like, and the check whether a file really is a complete, startable copy of one particular frame.
// Everything here fails closed: what is not understood is not accepted.
import { md5 } from './md5.js';
import { crc32 } from './protocol.js';

export const FLASH_LIMIT = 0x1000000, SECTOR = 0x1000, TABLE = 0x8000, TABLE_LEN = 0xC00, NVS = 0x9000, NVS_SIZE = 0x40000,
  OTADATA = 0x49000, PHY = 0x4B000, CFG = 0x4C000, CFG_SIZE = 0x3000, RECEIPT = 0x4F000, SLOTS = [0x50000, 0x1D0000], SLOT_SIZE = 0x180000, PHOTOS = 0x350000;
export const OUR_PROJECT = 'picpak_family', STOCK_PROJECT = 'PicPak';
const SAME = [['nvs', 1, 2, NVS, NVS_SIZE], ['otadata', 1, 0, OTADATA, 0x2000], ['phy_init', 1, 1, 0x4B000, 0x1000], ['ota_0', 0, 0x10, SLOTS[0], SLOT_SIZE], ['ota_1', 0, 0x11, SLOTS[1], SLOT_SIZE]];
const LAYOUTS = {
  stock: [...SAME, ['storage', 1, 6, PHOTOS, 0x1CB0000]],
  v1: [['stocknvs', 0x40, 0, NVS, NVS_SIZE], SAME[1], ['stockphy', 0x40, 1, 0x4B000, 0x1000], ['cfg', 1, 2, CFG, 0x4000], SAME[3], SAME[4], ['photos', 0x41, 0, PHOTOS, 0xCB0000]],   // version 1.0 of our software
};
const view = b => new DataView(b.buffer, b.byteOffset, b.byteLength), str = b => new TextDecoder().decode(b).replace(/\0[^]*$/, '');
export const blank = n => new Uint8Array(n).fill(0xFF), isBlank = b => b.every(v => v === 0xFF), hex = b => Array.from(b, v => v.toString(16).padStart(2, '0')).join('');
export const sha256 = async b => hex(new Uint8Array(await crypto.subtle.digest('SHA-256', b)));

/** Rows of a partition table with a correct checksum row, or null. */
export function parseTable(b) {
  const v = view(b), rows = [];
  for (let o = 0; o + 32 <= b.length; o += 32) {
    if (b[o] === 0xEB && b[o + 1] === 0xEB) return rows.length && isBlank(b.subarray(o + 2, o + 16)) && hex(b.subarray(o + 16, o + 32)) === md5(b.subarray(0, o)) && isBlank(b.subarray(o + 32)) ? rows : null;
    if (b[o] !== 0xAA || b[o + 1] !== 0x50 || v.getUint32(o + 28, true)) return null;
    rows.push([str(b.subarray(o + 12, o + 28)), b[o + 2], b[o + 3], v.getUint32(o + 4, true), v.getUint32(o + 8, true)]);
  }
  return null;
}
/** 'stock', 'v1' (written by version 1.0 of our installer) or null */
export function layoutOf(tableArea) { const s = JSON.stringify(parseTable(tableArea)); return Object.keys(LAYOUTS).find(k => JSON.stringify(LAYOUTS[k]) === s) || null; }

/** Check an ESP32-C3 program or loader like the chip does: segments, checksum, SHA-256. -> { size, project, version, build } or null */
export async function imageInfo(b) {
  if (b.length < 64 || b[0] !== 0xE9 || !b[1] || b[1] > 16 || b[12] !== 5 || b[13] || b[23] !== 1) return null;
  const v = view(b); let o = 24, x = 0xEF;
  for (let i = 0; i < b[1]; i++) {
    if (o + 8 > b.length) return null;
    const n = v.getUint32(o + 4, true), end = o + 8 + n; if (n % 4 || end + 64 > b.length) return null;
    for (o += 8; o < end; o++) x ^= b[o];
  }
  const end = (o + 16) & ~15; if (b[end - 1] !== x || await sha256(b.subarray(0, end)) !== hex(b.subarray(end, end + 32))) return null;
  const app = v.getUint32(32, true) === 0xABCD5432;
  return { size: end + 32, project: app ? str(b.subarray(80, 112)) : '', version: app ? str(b.subarray(48, 80)) : '', build: app ? hex(b.subarray(176, 208)).slice(0, 9) : '' };
}

/** Whose program is this, by its first bytes? '' if there is none. */
export const nameOf = b => b[0] === 0xE9 ? str(b.subarray(80, 112)) : '';

export const NEW = 0, PENDING = 1, VALID = 2, INVALID = 3, ABORTED = 4;
/** No start record gets a number from here on. The loader takes the highest one, and the very last means "empty" to it. */
export const LAST = 0xFFFFFFE0;
export function otaRecord(seq, state) {
  const s = blank(SECTOR), v = view(s); v.setUint32(0, seq, true); v.setUint32(24, state, true);
  v.setUint32(28, crc32(s.subarray(0, 4), 0xFFFFFFFF), true);      // ESP-IDF starts this CRC with all ones already applied, unlike zlib
  return s;
}
/** What the two start records say: [{ sector, kind: 'blank' | 'damaged' | 'record', seq, state, slot }]. The checksum covers the number only. */
export function otaSectors(area) {
  const v = view(area);
  return [0, 1].map(sector => {
    const o = sector * SECTOR, seq = v.getUint32(o, true), state = v.getUint32(o + 24, true); if (isBlank(area.subarray(o, o + 32))) return { sector, kind: 'blank' };
    if (seq === 0xFFFFFFFF || v.getUint32(o + 28, true) !== crc32(area.subarray(o, o + 4), 0xFFFFFFFF)) return { sector, kind: 'damaged' };
    return { sector, kind: 'record', seq, state, slot: (seq + 1) % 2 };
  });
}
/** The ones the loader can use, in its order: the highest number first, the first sector if both have the same. */
export const otaRecords = area => otaSectors(area).filter(r => r.kind === 'record' && r.state !== INVALID && r.state !== ABORTED).sort((a, b) => b.seq - a.seq);
/** The one it goes by at its next start (ESP-IDF: bootloader_common_get_active_otadata), or undefined. One on trial has had its turn by then. */
export const chosen = area => otaRecords(area).find(r => r.state !== PENDING);

export const HELP = 'Please ask for help (docs/RESTORE.md).', AGAIN = 'Let the frame start, wait a minute, then try again.';
/** Nobody can say which program works. The message is for the owner of the frame: what is wrong, and what to do. */
export class Unclear extends Error { constructor(why, what) { super(`${why} ${what} Nothing was changed.`); } }
/** Which half holds the program that is known to work, so that it must not be touched? Only the one that the loader starts now, only if its
 *  record says "confirmed", and only if nothing contradicts that. Throws Unclear instead of guessing. -> that record
 *  whole(slot): is a complete program there? The loader passes over a half without one, and whatever the record of such a half says means
 *  nothing: a job that was cut off leaves that behind. A program that is complete but has no such record is never good enough.
 *  damaged: may the other record be unreadable, although there is a second program? own: may this one be of the loader's own making? When both
 *  were lost it writes "confirmed" for whatever it starts, always first sector, number 1 or 2; a new frame looks the same. Yes only if somebody
 *  else knows the answer too. help, repair: what the owner can do in general, and when only one record is lost. */
export async function confirmedSlot(area, { whole = async () => true, damaged = false, own = damaged, help = HELP, repair = help } = {}) {
  const no = (why, what = help) => { throw new Unclear(`The frame does not say clearly which of its programs works (${why}).`, what); }, all = otaSectors(area);
  let use = otaRecords(area).filter(r => r.state !== PENDING); const named = use.length, again = `${AGAIN} Does that change nothing? ${help}`;
  while (use.length && !await whole(use[0].slot)) use = use.filter(r => r.slot !== use[0].slot);
  const good = use[0], other = all.find(r => r.sector !== good?.sector);
  for (const r of all) if (r.kind === 'record' && ![VALID, INVALID, ABORTED].includes(r.state) && await whole(r.slot)) {
    if (r.state === PENDING || (r.state === NEW && r.sector === good?.sector)) throw new Unclear('An update has not finished yet.', AGAIN);
    no(r.state === NEW ? 'one of them was never tried' : `one of its two start records has the unknown state ${r.state}`, again);
  }
  if (all.every(r => r.kind !== 'record')) no('both start records are lost', again);          // the loader makes a new one at the next start
  if (!good) no(named ? 'the one that it should start is damaged' : 'no start record says that one of them has proved itself');
  if (other.slot === good.slot) no(`both start records ${other.seq === good.seq ? 'have the same number' : 'name the same one'}`);
  if (other.kind === 'damaged' && !damaged && await whole(1 - good.slot)) no('one of its two start records is damaged', repair);
  if (other.kind !== 'record' && !own && good.sector === 0 && good.seq <= 2) no('its start records were lost once, and the new one proves nothing', repair);
  if (good.seq >= LAST) no('the numbers of its start records are used up');
  return good;
}

/** The value of one key in the settings of the original software (ESP-IDF "NVS", version 2). */
export function nvsValue(area, space, key) {
  const v = view(area), all = [];
  for (let p = 0; p + SECTOR <= area.length; p += SECTOR) {
    if (crc32(area.subarray(p + 4, p + 28), 0xFFFFFFFF) !== v.getUint32(p + 28, true)) continue;
    for (let i = 0; i < 126;) {
      const o = p + 64 + 32 * i, e = area.subarray(o, o + 32), span = Math.max(1, e[2]), used = (area[p + 32 + (i >> 2)] >> 2 * (i & 3) & 3) === 2; i += used ? span : 1;
      if (!used || i > 126 || crc32(Uint8Array.from([...e.subarray(0, 4), ...e.subarray(8, 32)]), 0xFFFFFFFF) !== v.getUint32(o + 4, true)) continue;
      all.push({ ns: e[0], type: e[1], key: str(e.subarray(8, 24)), num: e[24], size: v.getUint16(o + 24, true), sum: v.getUint32(o + 28, true), data: area.subarray(o + 32, o + 32 * span) });
    }
  }
  const spaces = all.filter(e => e.ns === 0 && e.type === 1 && e.key === space).map(e => e.num);
  const hit = all.filter(e => spaces.includes(e.ns) && e.key === key && (e.type === 0x42 || e.type === 0x41) && e.size <= e.data.length && crc32(e.data.subarray(0, e.size), 0xFFFFFFFF) === e.sum);
  return hit.length ? hit[hit.length - 1].data.slice(0, hit[hit.length - 1].size) : null;
}

export class NotACopy extends Error {}
/** Is this a complete, startable copy of the original software of the frame `mac`? Throws NotACopy, or returns the facts. */
export async function verifyCopy(image, mac) {
  const no = t => { throw new NotACopy(t); }, part = 'This file is not a complete copy of a frame\'s original software';
  if (image.length !== FLASH_LIMIT) no(`${part} (wrong size).`);
  if (!await imageInfo(image.subarray(0, TABLE))) no(`${part} (the start program is damaged).`);
  if (layoutOf(image.subarray(TABLE, TABLE + TABLE_LEN)) !== 'stock') no(`${part} (unknown or damaged layout).`);
  const own = nvsValue(image.subarray(NVS, NVS + NVS_SIZE), 'phy', 'cal_mac');
  if (!own || own.length !== 6) no(`${part} (it does not say which frame it is from).`);
  const from = hex(own).toUpperCase().match(/../g).join(':');
  if (mac && from !== mac) no(`This copy belongs to another frame (${from}). Restoring it would mix up the frames, so nothing was changed.`);
  let first; try { first = await confirmedSlot(image.subarray(OTADATA, OTADATA + 2 * SECTOR), { damaged: true }); } catch (e) { no(`${part} (nothing says clearly which program to start). ${e.message}`); }
  // Made after an installation was begun? Then it is no copy of the original state, whatever else is in it.
  if (!isBlank(image.subarray(CFG, SLOTS[0])) || SLOTS.some(o => str(image.subarray(o + 80, o + 112)) === OUR_PROJECT)) no('This copy was made after our software had been on the frame, or after its installation had begun. Please use the one from before that.');
  const app = await imageInfo(image.subarray(SLOTS[first.slot], SLOTS[first.slot] + SLOT_SIZE));
  if (!app || app.project !== STOCK_PROJECT) no(`${part} (the original program is missing or damaged).`);
  return { mac: from, sha256: await sha256(image), slot: first.slot, sector: first.sector, size: app.size, version: app.version };
}

/** The receipt: a note on the frame itself, next to our settings, saying which copy was saved and checked before installing. Written once,
 *  before anything else, and never replaced: from then on only that copy counts. */
export function makeReceipt(r) {
  const s = blank(SECTOR), t = new TextEncoder().encode(JSON.stringify(r)); if (t.length > 1000) throw new Error('receipt too long');
  s.set([0x50, 0x50, 0x52, 0x31]); view(s).setUint32(4, t.length, true); view(s).setUint32(8, crc32(t), true); s.set(t, 12); return s;
}
/** -> the receipt; null: there is no complete one; {}: a complete one that this version does not understand. No copy fits that one, and it stays. */
export function readReceipt(s) {
  const v = view(s), n = v.getUint32(4, true); if (str(s.subarray(0, 4)) !== 'PPR1' || !n || n > 1000 || crc32(s.subarray(12, 12 + n)) !== v.getUint32(8, true)) return null;
  try { const r = JSON.parse(new TextDecoder().decode(s.subarray(12, 12 + n))); return /^[0-9a-f]{64}$/.test(r.sha256) && /^([0-9A-F]{2}:){5}[0-9A-F]{2}$/.test(r.mac) ? r : {}; } catch { return {}; }
}
