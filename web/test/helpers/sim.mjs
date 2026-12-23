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
/** 16 MiB of made-up original software. `active`: which half it runs from. `other`: is there one in the other half too, or its version. */
export function stockImage({ mac = MAC, active = 0, other = true, size = 60000 } = {}) {
  const f = Buffer.alloc(LIMIT, 0xFF); program('', '', 16000, 7).copy(f); STOCK_TABLE.copy(f, 0x8000); nvs(mac).copy(f, 0x9000);
  const seq = 3 - active; record(seq, 2).copy(f, 0x49000 + ((seq + 1) % 2) * S); if (other) record(seq - 1, 2).copy(f, 0x49000 + (seq % 2) * S);
  program('PicPak', 'V9.9.' + active, size, 11).copy(f, SLOTS[active]); if (other) program('PicPak', other === true ? 'V9.9.' + (1 - active) : other, size - 10000, 12).copy(f, SLOTS[1 - active]);
  program('', '', 9000, 5).copy(f, 0x350000); program('', '', 9000, 6).copy(f, 0xF00000);      // some photos
  return f;
}

export class Cut extends Error {}
const RECORD = o => o === 0x49000 || o === 0x4A000;
/** Flash as the chip's ROM writes it: the whole area is erased first, then filled. Power fails after `left` steps; `torn` says which of the
 *  possible remains the step leaves that was cut off. `watch(what, at, remains)` sees every step before it happens. */
export class SimFlash {
  constructor(image) { this.b = Buffer.from(image); this.left = Infinity; this.steps = []; }
  /** Everything a cut can leave in one sector. An erase: all kinds of damage; nothing yet; already empty. A write goes from the front to the back, but
   *  the chip programs up to 256 bytes at once, and a bit that is not finished yet can read either way. So both can leave a start record that looks
   *  right, because its checksum covers only the number, with any state. */
  remains(what, o, data) {
    const old = Buffer.from(this.b.subarray(o, o + S)), none = Buffer.alloc(S, 0xFF), part = n => { const c = Buffer.from(none); data.copy(c, 0, 0, n); return c; };
    const states = b => (RECORD(o) && !b.equals(none) ? [0, 1, 2, 3, 4, 5, 0xFFFFFFFF].map(state => { const c = Buffer.from(b); c.writeUInt32LE(state, 24); return c; }) : []);
    if (what === 'write') { const all = part(data.length); return [part(data.length >> 1), none, part(16), part(256), ...states(all), all]; }
    const damaged = Buffer.from(old); damaged.fill(0xA5, 100, 1500); if (RECORD(o)) damaged[0] |= 0x55; return [damaged, old, ...states(old), none];
  }
  _step(what, o, data) {
    this.steps.push([what, o]); if (this.steps.length === this.alarm) this.ring(); this.watch?.(what, o, () => this.remains(what, o, data));
    if (--this.left < 0) { const r = this.remains(what, o, data); r[Math.min(this.torn || 0, r.length - 1)].copy(this.b, o); throw new Cut(`power lost: ${what} at 0x${o.toString(16)}${this.torn ? `, remains ${this.torn}` : ''}`); }
  }
  write(at, data) {
    if (at % S) throw new Error('not at a sector'); const n = Math.ceil(data.length / S);
    for (let i = 0; i < n; i++) { this._step('erase', at + i * S); this.b.fill(0xFF, at + i * S, at + (i + 1) * S); }
    for (let i = 0; i < n; i++) { const d = Buffer.from(data.subarray(i * S, (i + 1) * S)); this._step('write', at + i * S, d); d.copy(this.b, at + i * S); }
  }
}
/** A Flasher (old or new) working on simulated flash. */
export async function flasherOn(mod, flash, pkg, mac = MAC) {
  const f = new mod.Flasher({}, pkg); f.mac = mac; f.readMac = async () => f.now || mac;
  f.sum = async (o, n) => md5(flash.b.subarray(o, o + n)).toString('hex'); f.read = async (o, n) => new Uint8Array(flash.b.subarray(o, o + n));
  f.loader = { writeFlash: async ({ fileArray, reportProgress }) => { for (const { data, address } of fileArray) flash.write(address, data); reportProgress?.(0, 1, 1); } };
  const k = await f.identify(); f.kind = k; return f;
}

/** A start record as the loader sees it. `bad`: given up or empty; `sum`: the checksum, which covers only the number, is right. */
export const look = (f, s) => { const r = f.subarray(0x49000 + s * S), seq = r.readUInt32LE(0), state = r.readUInt32LE(24); return { s, seq, state, slot: ((seq - 1) >>> 0) % 2, sum: r.readUInt32LE(28) === idfcrc(r.subarray(0, 4)), bad: seq === 0xFFFFFFFF || state === 3 || state === 4 }; };
const store = (f, s, bytes) => { f.fill(0xFF, 0x49000 + s * S, 0x49000 + (s + 1) * S); bytes.copy(f, 0x49000 + s * S); };
const mark = (f, s, state) => { const r = Buffer.from(f.subarray(0x49000 + s * S, 0x49000 + s * S + 32)); r.writeUInt32LE(state, 24); store(f, s, r); };
const active = f => { const [a, b] = [0, 1].map(s => look(f, s)), ok = r => !r.bad && r.sum; return ok(a) && ok(b) ? (Math.max(a.seq, b.seq) === a.seq ? a : b) : ok(a) ? a : ok(b) ? b : null; };
/** Versions that begin like this are sound images that do not work: they crash at once and never say that they are all right. */
export const DEAD = 'dead';
/** One start of the chip, step by step like ESP-IDF's loader with rollback (bootloader_utility.c, bootloader_common_loader.c). Returns the
 *  program that was started, or null: nothing there. confirm(): what a program that works does (esp_ota_mark_app_valid_cancel_rollback).
 *  flash.known: a Map for a test that looks thousands of times and knows itself which programs have not changed since. */
export function start(flash) {
  const f = flash.b, sound = (o, n) => { const k = flash.known; if (k?.has(o)) return k.get(o); const p = validProgram(f.subarray(o, o + n)); k?.set(o, p); return p; }; if (!sound(0, 0x8000)) return null;
  const t = f.subarray(0x8000, 0x8C00); let i = 0; while (i < 96 && t[32 * i] === 0xAA) i++; if (!i || t[32 * i] !== 0xEB || !md5(t.subarray(0, 32 * i)).equals(t.subarray(32 * i + 16, 32 * i + 32))) return null;
  for (const s of [0, 1]) if (look(f, s).state === 1) mark(f, s, 4);         // did not prove itself last time
  const both = [look(f, 0), look(f, 1)]; let first = 0, lost = false;
  if (both.every(r => r.bad)) lost = both.every(r => r.seq === 0xFFFFFFFF || !r.sum);
  else { const r = active(f); if (r) { first = r.slot; if (r.state === 0) mark(f, r.s, 1); } }
  for (const slot of [first, 1 - first]) {
    const p = sound(SLOTS[slot], SLOT_SIZE); if (!p) continue;
    if (lost) store(f, 0, record(slot + 1, 2));                              // the loader's own record: it vouches for whatever has just started
    return { ...p, slot, works: !p.version.startsWith(DEAD), confirm: () => { const r = active(f); if (r && r.state !== 2) mark(f, r.s, 2); } };
  }
  return null;
}
/** What somebody sees in the end: a program that does not work starts again and again until the loader gives it up, if it ever does.
 *  -> the programs in the order in which they start; the last one stays. The flash is left as it is. */
export function outcome(flash) {
  const f = flash.b, was = Buffer.from(f.subarray(0x49000, 0x4B000)), list = [];
  try { for (let i = 0; i < 4 && !list.at(-1)?.works; i++) { const p = start(flash); if (!p) break; list.push(p); } } finally { was.copy(f, 0x49000); }
  return list;
}
/** What our software says about itself over USB: { slot, build, confirmed }. Does not start anything. */
export function says(flash) {
  const p = outcome(flash).at(-1); if (!p?.works || p.project !== 'picpak_family') return undefined;
  const mine = [0, 1].map(s => look(flash.b, s)).find(r => r.slot === p.slot && r.sum);      // esp_ota_get_state_partition
  return { slot: p.slot, build: flash.b.subarray(SLOTS[p.slot] + 176, SLOTS[p.slot] + 208).toString('hex').slice(0, 9), confirmed: mine?.state === 2 };
}
/** Everything that version 1.3.0 answers to INFO, with the values of a healthy frame (fw/main/commands.c, cmd_info). */
export const info = more => ({ product: 'picpak-family', proto: 1, fw: '1.3.0', build: '5171a7ed0', mac: MAC, width: 400, height: 300, frame_bytes: 30000, battery_mv: 3980, battery_pct: 80, battery_low: false, battery_locked: false,
  photos: 0, slots: 404, free: 404, damaged: 0, store: 'ok', erasing: 0, settings_ok: true, update: 'confirmed', lost: false, foreign: 0, unreadable: 0, stuck: 0, shown: 0, pending: 0, busy: false, replacing: false, deferred: 0, round: [0, 0], records: 1, zone: [0],
  name: '', interval: 86400, shuffle: 0, battery_mark: 1, daily_at: 480, next_change_s: 40000, time: 1766000000, uptime_s: 12, safe_mode: false, crashes: 0, reset: 'usb', wake: 'none', partition: 'ota_0', heap: 180000, bad_frames: 0,
  panel: { ever: false, ok: false, count: 0, power_on_ms: 0, refresh_ms: 0, total_ms: 0, rev: '000000' }, off: { panel: true, imu: true, imu_id: 5, wake: true },
  sleep: { lines: 0, lines_driven: 0, check_us: 0, boot_ms: 0, wakes: 0, arm_fails: 0, cal_sleep: 0, cal_cold: 0, fix_ms: 0, log: [] }, ...more });
