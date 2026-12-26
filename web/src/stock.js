// SPDX-License-Identifier: MIT
// What the memory of a frame looks like: how it is divided, whether a program in it is complete, and which one its loader starts next.
// Everything here fails closed: what is not understood is not accepted.
import { md5 } from './md5.js';
import { crc32 } from './protocol.js';

export const FLASH_LIMIT = 0x1000000, SECTOR = 0x1000, TABLE = 0x8000, TABLE_LEN = 0xC00, NVS = 0x9000, NVS_SIZE = 0x40000,
  OTADATA = 0x49000, PHY = 0x4B000, CFG = 0x4C000, CFG_SIZE = 0x3000, RECEIPT = 0x4F000, SLOTS = [0x50000, 0x1D0000], SLOT_SIZE = 0x180000, PHOTOS = 0x350000;
export const OUR_PROJECT = 'picpak_family', STOCK_PROJECT = 'PicPak';
/** The core of every division that is understood here: five rows byte for byte, and a 'storage' data row at PHOTOS whose size and subtype are the only things that may differ. Both factory variants seen differ only in the
 *  size (0x1CB0000 on the test frame, 0xC00000 on the new one) and mark it 6; our own table (fw/partitions.csv) has 0xCB0000, which ends exactly at 16 MiB, and marks it 'fat' (0x81). Anything else is not understood and
 *  is refused (fail closed). */
const CORE = JSON.stringify([['nvs', 1, 2, NVS, NVS_SIZE], ['otadata', 1, 0, OTADATA, 0x2000], ['phy_init', 1, 1, PHY, 0x1000], ['ota_0', 0, 0x10, SLOTS[0], SLOT_SIZE], ['ota_1', 0, 0x11, SLOTS[1], SLOT_SIZE]]);
const store = ([name, type, sub, at]) => name === 'storage' && type === 1 && (sub === 6 || sub === 0x81) && at === PHOTOS;
export const OUR_STORAGE = 0xCB0000;
export const view = b => new DataView(b.buffer, b.byteOffset, b.byteLength), str = b => new TextDecoder().decode(b).replace(/\0[^]*$/, '');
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
const core = rows => (rows?.length === 6 && JSON.stringify(rows.slice(0, 5)) === CORE && store(rows[5]) ? rows : null);
/** The rows of a partition table whose core is understood (see CORE), or null. */
export const coreLayout = tableArea => core(parseTable(tableArea));
/** Is this exactly our own table? Takes the rows from coreLayout, or the raw table area. */
export const ourLayout = t => core(Array.isArray(t) ? t : parseTable(t))?.[5][4] === OUR_STORAGE;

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

/** Whose program begins like this? '' if none does. */
export const nameOf = b => b[0] === 0xE9 && view(b).getUint32(32, true) === 0xABCD5432 ? str(b.subarray(80, 112)) : '';

export const NEW = 0, PENDING = 1, VALID = 2, INVALID = 3, ABORTED = 4;
/** No start record gets a number from here on. The loader takes the highest one, and the very last means "empty" to it. */
export const LAST = 0xFFFFFFE0;
export function otaRecord(seq, state) {
  const s = blank(SECTOR), v = view(s); v.setUint32(0, seq, true); v.setUint32(24, state, true);
  v.setUint32(28, crc32(s.subarray(0, 4), 0xFFFFFFFF), true);      // ESP-IDF starts this CRC with all ones already applied, unlike zlib
  return s;
}
/** What the two start records say: [{ sector, kind: 'blank' | 'damaged' | 'record', seq, state, slot }]. The checksum covers the number only. So the state proves
 *  nothing: one wrong bit, and a program that was never tried is "confirmed". It says what the loader will do, not what works. */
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
