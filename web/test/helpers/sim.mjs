// SPDX-License-Identifier: MIT
// A frame without hardware: flash memory that can lose power at any moment, the chip's start-up rules, and made-up "original
// software" (the real one is not ours to publish).
import { createHash } from 'node:crypto';
import { crc32 } from 'node:zlib';
export const MAC = '02:00:00:00:00:01', LIMIT = 0x1000000, S = 0x1000, SLOTS = [0x50000, 0x1D0000], SLOT_SIZE = 0x180000;
const sha = b => createHash('sha256').update(b).digest(), md5 = b => createHash('md5').update(b).digest(), u32 = n => { const b = Buffer.alloc(4); b.writeUInt32LE(n >>> 0); return b; };
const idfcrc = b => crc32(b, 0xFFFFFFFF);

/** A valid ESP32-C3 image. */
export function program(project, version, size = 20000, fill = 1) {
  const data = Buffer.alloc(size & ~3); let x = fill * 2654435761 >>> 0; for (let i = 0; i < data.length; i++) { x = Math.imul(x, 1103515245) + 12345 >>> 0; data[i] = x >>> 16; }
  if (project) { data.fill(0, 0, 256); u32(0xABCD5432).copy(data); data.write(version, 16); data.write(project, 48); sha(Buffer.from(project + version + fill)).copy(data, 144); }
  const head = Buffer.alloc(24); head[0] = 0xE9; head[1] = 1; head[12] = 5; head[23] = 1;
  let b = Buffer.concat([head, u32(0x3C000020), u32(data.length), data]), c = 0xEF; for (const v of data) c ^= v;
  b = Buffer.concat([b, Buffer.alloc(((b.length + 16) & ~15) - b.length)]); b[b.length - 1] = c;
  return Buffer.concat([b, sha(b)]);
}
export function validProgram(b) {
  if (b[0] !== 0xE9 || !b[1] || b[1] > 16 || b[12] !== 5) return null;
  let o = 24; for (let i = 0; i < b[1]; i++) { o += 8 + b.readUInt32LE(o + 4); if (o > b.length - 80) return null; }
  const end = (o + 16) & ~15;
  if (!sha(b.subarray(0, end)).equals(b.subarray(end, end + 32))) return null;
  const s = (o, l) => b.subarray(o, o + l).toString('latin1').replace(/\0[^]*$/, ''); return { project: s(80, 32), version: s(48, 32), size: end + 32 };
}
export function table(rows) {
  const t = Buffer.concat(rows.map(([name, type, sub, o, n]) => { const r = Buffer.alloc(32); r.set([0xAA, 0x50, type, sub]); u32(o).copy(r, 4); u32(n).copy(r, 8); r.write(name, 12); return r; }));
  const m = Buffer.alloc(32, 0xFF); m.set([0xEB, 0xEB]); md5(t).copy(m, 16); return Buffer.concat([t, m, Buffer.alloc(0xC00 - t.length - 32, 0xFF)]);
}
export const STOCK_TABLE = table([['nvs', 1, 2, 0x9000, 0x40000], ['otadata', 1, 0, 0x49000, 0x2000], ['phy_init', 1, 1, 0x4B000, 0x1000], ['ota_0', 0, 0x10, SLOTS[0], SLOT_SIZE], ['ota_1', 0, 0x11, SLOTS[1], SLOT_SIZE], ['storage', 1, 6, 0x350000, 0x1CB0000]]);
export function record(seq, state) { return Buffer.concat([u32(seq), Buffer.alloc(20, 0xFF), u32(state), u32(idfcrc(u32(seq)))]); }
/** Settings area with the frame's own address under phy/cal_mac, like the original. */
export function nvs(mac) {
  const page = Buffer.alloc(S, 0xFF); u32(0xFFFFFFFE).copy(page); u32(0).copy(page, 4); page[8] = 0xFE; u32(idfcrc(page.subarray(4, 28))).copy(page, 28);
  const entry = (i, ns, type, span, chunk, key, data) => { const e = Buffer.alloc(32); e.set([ns, type, span, chunk]); e.write(key, 8); data.copy(e, 24); u32(idfcrc(Buffer.concat([e.subarray(0, 4), e.subarray(8)]))).copy(e, 4); e.copy(page, 64 + 32 * i); for (let k = i; k < i + span; k++) page[32 + (k >> 2)] &= ~(1 << 2 * (k & 3)); };
  const m = Buffer.from(mac.replace(/:/g, ''), 'hex'), pad = Buffer.alloc(8, 0xFF);
  pad[0] = 4; entry(0, 0, 1, 1, 0xFF, 'phy', pad);
  entry(1, 4, 0x42, 2, 0, 'cal_mac', Buffer.concat([Buffer.from([6, 0, 0xFF, 0xFF]), u32(idfcrc(m))])); m.copy(page, 64 + 64);
  return Buffer.concat([page, Buffer.alloc(0x3F000, 0xFF)]);
}
/** 16 MiB of made-up original software. `active`: which half it runs from. */
export function stockImage({ mac = MAC, active = 0, other = true } = {}) {
  const f = Buffer.alloc(LIMIT, 0xFF); program('', '', 16000, 7).copy(f); STOCK_TABLE.copy(f, 0x8000); nvs(mac).copy(f, 0x9000);
  const seq = 3 - active; record(seq, 2).copy(f, 0x49000 + ((seq + 1) % 2) * S); if (other) record(seq - 1, 2).copy(f, 0x49000 + (seq % 2) * S);
  program('PicPak', 'V9.9.' + active, 60000, 11).copy(f, SLOTS[active]); if (other) program('PicPak', 'V9.9.' + (1 - active), 50000, 12).copy(f, SLOTS[1 - active]);
  program('', '', 9000, 5).copy(f, 0x350000); program('', '', 9000, 6).copy(f, 0xF00000);      // some photos
  return f;
}

export class Cut extends Error {}
/** Flash as the chip's ROM writes it: the whole area is erased first, then filled. Power fails after `left` steps. */
export class SimFlash {
  constructor(image) { this.b = Buffer.from(image); this.left = Infinity; this.steps = []; }
  _step(what, o) { this.steps.push([what, o]); if (this.steps.length === this.alarm) this.ring(); if (--this.left < 0) { if (what === 'erase') this.b.fill(0xA5, o + 100, o + 1500); throw new Cut(`power lost: ${what} at 0x${o.toString(16)}`); } }
  write(at, data) {
    if (at % S) throw new Error('not at a sector'); const n = Math.ceil(data.length / S);
    for (let i = 0; i < n; i++) { this._step('erase', at + i * S); this.b.fill(0xFF, at + i * S, at + (i + 1) * S); }
    for (let i = 0; i < n; i++) { const d = data.subarray(i * S, (i + 1) * S); if (this.left < 1) Buffer.from(d.subarray(0, d.length >> 1)).copy(this.b, at + i * S); this._step('write', at + i * S); Buffer.from(d).copy(this.b, at + i * S); }
  }
}
/** A Flasher (old or new) working on simulated flash. */
export async function flasherOn(mod, flash, pkg, mac = MAC) {
  const f = new mod.Flasher({}, pkg); f.mac = mac; f.readMac = async () => f.now || mac;
  f.sum = async (o, n) => md5(flash.b.subarray(o, o + n)).toString('hex'); f.read = async (o, n) => new Uint8Array(flash.b.subarray(o, o + n));
  f.loader = { writeFlash: async ({ fileArray, reportProgress }) => { for (const { data, address } of fileArray) flash.write(address, data); reportProgress?.(0, 1, 1); } };
  const k = await f.identify(); f.kind = k; return f;
}

/** One start of the chip by the rules of ESP-IDF's loader with rollback. Returns the program that runs, or null: dead. */
export function start(flash) {
  const f = flash.b; if (!validProgram(f.subarray(0, 0x8000))) return null;
  const t = f.subarray(0x8000, 0x8C00); let i = 0; while (i < 96 && t[32 * i] === 0xAA) i++; if (!i || t[32 * i] !== 0xEB || !md5(t.subarray(0, 32 * i)).equals(t.subarray(32 * i + 16, 32 * i + 32))) return null;
  const recs = () => [0, 1].map(s => { const r = f.subarray(0x49000 + s * S), seq = r.readUInt32LE(0), state = r.readUInt32LE(24); return { s, seq, state, ok: seq && seq !== 0xFFFFFFFF && state !== 3 && state !== 4 && r.readUInt32LE(28) === idfcrc(r.subarray(0, 4)) }; }).filter(r => r.ok).sort((a, b) => b.seq - a.seq);
  const mark = (r, state) => record(r.seq, state).copy(f, 0x49000 + r.s * S);
  let [r] = recs(); if (r?.state === 1) { mark(r, 4); [r] = recs(); }       // did not prove itself last time
  if (r?.state === 0) mark(r, 1);
  const first = r ? (r.seq - 1) % 2 : 0;
  for (const slot of [first, 1 - first]) { const p = validProgram(f.subarray(SLOTS[slot], SLOTS[slot] + SLOT_SIZE)); if (p) return { ...p, slot, confirm: () => r && mark(r, 2) }; }
  return null;
}
/** What our software says about itself over USB: { slot, build, confirmed }. Does not start anything. */
export function says(flash) {
  const f = new SimFlash(flash.b), p = start(f); if (p?.project !== 'picpak_family') return undefined;
  const same = [0, 1].map(s => flash.b.subarray(0x49000 + s * S, 0x49000 + s * S + 32)).filter(r => (r.readUInt32LE(0) - 1) % 2 === p.slot && r.readUInt32LE(24) === 2);
  return { slot: p.slot, build: flash.b.subarray(SLOTS[p.slot] + 176, SLOTS[p.slot] + 208).toString('hex').slice(0, 9), confirmed: same.length > 0 };
}
