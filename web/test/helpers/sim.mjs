// SPDX-License-Identifier: MIT
// A frame without hardware: flash memory that can lose power at any moment, the chip's start-up rules, made-up "original software" (the real one is not ours to publish), and
// what our programs leave in the memory and make of it. Written from docs/DESIGN.md and the sources of ESP-IDF. It imports nothing of the code that is tested with it.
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
/** Settings area with the frame's own address under phy/cal_mac, like the original writes it when its radio is on for the first time. mac: null = it has never been. */
export function nvs(mac) {
  const page = Buffer.alloc(S, 0xFF); u32(0xFFFFFFFE).copy(page); u32(0).copy(page, 4); page[8] = 0xFE; u32(idfcrc(page.subarray(4, 28))).copy(page, 28);
  const entry = (i, ns, type, span, chunk, key, data) => { const e = Buffer.alloc(32); e.set([ns, type, span, chunk]); e.write(key, 8); data.copy(e, 24); u32(idfcrc(Buffer.concat([e.subarray(0, 4), e.subarray(8)]))).copy(e, 4); e.copy(page, 64 + 32 * i); for (let k = i; k < i + span; k++) page[32 + (k >> 2)] &= ~(1 << 2 * (k & 3)); };
  const pad = Buffer.alloc(8, 0xFF); if (!mac) { pad[0] = 1; entry(0, 0, 1, 1, 0xFF, 'picpak', pad); return Buffer.concat([page, Buffer.alloc(0x3F000, 0xFF)]); } const m = Buffer.from(mac.replace(/:/g, ''), 'hex');
  pad[0] = 4; entry(0, 0, 1, 1, 0xFF, 'phy', pad);
  entry(1, 4, 0x42, 2, 0, 'cal_mac', Buffer.concat([Buffer.from([6, 0, 0xFF, 0xFF]), u32(idfcrc(m))])); m.copy(page, 64 + 64);
  return Buffer.concat([page, Buffer.alloc(0x3F000, 0xFF)]);
}
/** Its start program, as it fills the area before the table. */
export const LOADER = Buffer.alloc(0x8000, 0xFF); program('', '', 16000, 7).copy(LOADER);
/** 16 MiB of made-up original software. `active`: which half it runs from. `other`: is there one in the other half too, or its version. mac: null = it has never written down whose it is. */
export function stockImage({ mac = MAC, active = 0, other = true, size = 60000 } = {}) {
  const f = Buffer.alloc(LIMIT, 0xFF); LOADER.copy(f); STOCK_TABLE.copy(f, 0x8000); nvs(mac).copy(f, 0x9000);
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
/** The same memory with places that are worn out. bad: sector -> 'nothing' = whatever is written there, it stays as it is; 'erase' = no bit gets back to 1 any more, and a writing takes more of them away; a number = it takes nothing so many times, and then it does. */
export function wear(flash, bad) {
  const write = flash.write.bind(flash); flash.write = (at, data) => {
    const mine = [...bad].filter(([o]) => o >= at && o < at + data.length).map(([o, how]) => [o, how, Buffer.from(flash.b.subarray(o, o + S))]);
    try { write(at, data); } finally {
      for (const [o, how, was] of mine) {
        if (how === 'erase') { const now = flash.b.subarray(o, o + S); for (let i = 0; i < S; i++) now[i] &= was[i]; } else if (how === 'nothing' || how > 0) was.copy(flash.b, o);
        if (how > 0) bad.set(o, how - 1);
      }
    }
  }; return flash;
}
/** A Flasher or Installer working on simulated flash, without the serial line: as if open() had just found the frame. running: what the frame said before. */
export async function flasherOn(Class, flash, pkg, { mac = MAC, running = null } = {}) {
  const f = new Class({ readable: true, writable: true }, pkg); Object.assign(f, { mac, seen: mac, waiting: true, there: true, dog: true, calm: true, layout: true, running }); f.readMac = async () => f.now || mac;
  f.anew = async () => {}; f.sum = async (o, n) => md5(flash.b.subarray(o, o + n)).toString('hex'); f.read = async (o, n, progress) => { progress?.(0.5); progress?.(1); return new Uint8Array(flash.b.subarray(o, o + n)); };
  f.loader = { writeFlash: async ({ fileArray, reportProgress }) => { reportProgress?.(0, 1, 2); for (const { data, address } of fileArray) flash.write(address, data); reportProgress?.(0, 2, 2); } };
  return f;
}

/** A start record as the loader sees it. `bad`: given up or empty; `sum`: the checksum, which covers only the number, is right. */
export const look = (f, s) => { const r = f.subarray(0x49000 + s * S), seq = r.readUInt32LE(0), state = r.readUInt32LE(24); return { s, seq, state, slot: ((seq - 1) >>> 0) % 2, sum: r.readUInt32LE(28) === idfcrc(r.subarray(0, 4)), bad: seq === 0xFFFFFFFF || state === 3 || state === 4 }; };
const store = (f, s, bytes) => { f.fill(0xFF, 0x49000 + s * S, 0x49000 + (s + 1) * S); bytes.copy(f, 0x49000 + s * S); };
const mark = (f, s, state) => { const r = Buffer.from(f.subarray(0x49000 + s * S, 0x49000 + s * S + 32)); r.writeUInt32LE(state, 24); store(f, s, r); };
const active = f => { const [a, b] = [0, 1].map(s => look(f, s)), ok = r => !r.bad && r.sum; return ok(a) && ok(b) ? (Math.max(a.seq, b.seq) === a.seq ? a : b) : ok(a) ? a : ok(b) ? b : null; };
/** Versions with this in their name are sound images that do not work: they crash at once and never say that they are all right. */
export const DEAD = 'dead';
const sound = (flash, o, n) => { const k = flash.known; if (k?.has(o)) return k.get(o); const p = validProgram(flash.b.subarray(o, o + n)); k?.set(o, p); return p; };
/** One start of the chip, step by step like ESP-IDF's loader with rollback (bootloader_utility.c, bootloader_common_loader.c). Returns the
 *  program that was started, or null: nothing there. confirm(): what a program that works does (esp_ota_mark_app_valid_cancel_rollback).
 *  flash.known: a Map for a test that looks thousands of times and knows itself which programs have not changed since. */
export function start(flash) {
  const f = flash.b; if (!sound(flash, 0, 0x8000)) return null;
  const t = f.subarray(0x8000, 0x8C00); let i = 0; while (i < 96 && t[32 * i] === 0xAA) i++; if (!i || t[32 * i] !== 0xEB || !md5(t.subarray(0, 32 * i)).equals(t.subarray(32 * i + 16, 32 * i + 32))) return null;
  for (const s of [0, 1]) if (look(f, s).state === 1) mark(f, s, 4);         // did not prove itself last time
  const both = [look(f, 0), look(f, 1)]; let first = 0, lost = false;
  if (both.every(r => r.bad)) lost = both.every(r => r.seq === 0xFFFFFFFF || !r.sum);
  else { const r = active(f); if (r) { first = r.slot; if (r.state === 0) mark(f, r.s, 1); } }
  for (const slot of [first, 1 - first]) {
    const p = sound(flash, SLOTS[slot], SLOT_SIZE); if (!p) continue;
    if (lost) store(f, 0, record(slot + 1, 2));                              // the loader's own record: it vouches for whatever has just started
    return { ...p, slot, works: !p.version.includes(DEAD), confirm: () => { const r = active(f); if (r && r.state !== 2) mark(f, r.s, 2); } };
  }
  return null;
}
/** What somebody sees in the end: a program that does not work starts again and again until the loader gives it up, if it ever does.
 *  -> the programs in the order in which they start; the last one stays. gave, safe: see goesOn. The flash is left as it is. */
export function outcome(flash, mac = MAC) {
  const f = flash.b, was = Buffer.from(f.subarray(0x49000, 0x4B000)), list = [];
  try { for (let i = 0; i < 6 && !list.at(-1)?.works; i++) { const p = start(flash); if (!p) break; list.push(p); goesOn(flash, p, mac); } } finally { was.copy(f, 0x49000); }
  return list;
}

// ---- our programs: the note, the settings and the list of photos (docs/DESIGN.md, sections 3 to 5) ----
export const NOTE = 0x17F000, CFG = 0x4C000, LIST = 0x350000, buildOf = (f, slot) => f.subarray(SLOTS[slot] + 176, SLOTS[slot] + 208).toString('hex').slice(0, 9), release = version => { const [a, b] = version.split('.'); return a * 1000 + +b || 0; };
const sector = (f, i) => f.subarray(CFG + i * S, CFG + (i + 1) * S), macBytes = mac => Buffer.from(mac.replace(/:/g, ''), 'hex');
/** settings_t: { interval, shuffle, battery_mark, name, daily_at, zone: [minutes, at, minutes, ...] } as INFO gives them */
export const USUAL = { interval: 86400, shuffle: 0, battery_mark: 1, name: '', daily_at: 480, zone: [0] };
function packed(x) {
  const b = Buffer.alloc(104); b.writeUInt32LE(x.interval, 0); b[4] = x.shuffle; b[5] = x.battery_mark; b.write(x.name, 6, 31, 'utf8'); b.writeUInt16LE(x.daily_at, 38); b.writeInt16LE(x.zone[0], 40);
  x.zone.slice(1).forEach((v, i) => { const n = i >> 1, at = i % 2 === 0; if (!n) at ? b.writeUInt32LE(v, 44) : b.writeInt16LE(v, 42); else at ? b.writeUInt32LE(v, 40 + 8 * n) : b.writeInt16LE(v, 44 + 8 * n); }); return b;
}
export function unpacked(b) {
  const zone = [b.readInt16LE(40)]; if (b.readUInt32LE(44)) zone.push(b.readUInt32LE(44), b.readInt16LE(42)); for (let o = 48; o < 104 && b.readUInt32LE(o); o += 8) zone.push(b.readUInt32LE(o), b.readInt16LE(o + 4));
  return { interval: b.readUInt32LE(0), shuffle: b[4], battery_mark: b[5], name: b.subarray(6, 38).toString('utf8').replace(/\0[^]*$/, ''), daily_at: b.readUInt16LE(38), zone };
}
/** One sector in the format of 1.4. photos: 1 = NONE YET, 2 = IN USE */
export function settingsRecord(gen, photos, settings = USUAL, mark = [0, 0]) {
  const s = Buffer.alloc(S, 0xFF); s.fill(0, 0, 160); s.writeUInt32LE(0x54534150, 0); s.writeUInt32LE(0x31535050, 4); s.writeUInt32LE(gen, 8); s.writeUInt16LE(144, 12); packed(settings).copy(s, 16); s[120] = photos; mark.forEach((n, i) => s.writeUInt32LE(n, 144 + 4 * i)); s.writeUInt32LE(crc32(s.subarray(0, 160)), 160); return s;
}
/** The settings of 1.4 in force: of each two good copies with the same mark (where they come from) the newer one, unless both are as new and differ. -> { gen, photos, settings } or null */
export function settingsOf(f) {
  const good = [0, 1, 2].map(i => sector(f, i)).filter(s => s.readUInt32LE(0) === 0x54534150 && s.readUInt32LE(4) === 0x31535050 && s.readUInt32LE(8) && s.readUInt16LE(12) === 144 && s.readUInt32LE(160) === crc32(s.subarray(0, 160))), gen = s => s.readUInt32LE(8); let best = null, clash = 0;
  for (const [i, j] of [[0, 1], [0, 2], [1, 2]]) {
    const a = good[i], b = good[j]; if (!a || !b || !a.subarray(144, 152).equals(b.subarray(144, 152))) continue; if (gen(a) === gen(b) && !a.subarray(16, 160).equals(b.subarray(16, 160))) clash = Math.max(clash, gen(a));
    const newer = gen(a) > gen(b) ? a : b; if (!best || gen(newer) > gen(best)) best = newer;
  }
  return !best || clash === gen(best) ? null : { gen: gen(best), photos: best[120], settings: unpacked(best.subarray(16, 120)) };
}
/** What is in the settings besides settings_t: photos as above, crashes in a row of the program `app`, the mark that says where they come from, and from which number on a list of photos counts */
const content = (photos, settings, { mark = [0, 0], crashes = 0, app = '', list_from = 0 } = {}) => { const c = Buffer.alloc(144); packed(settings).copy(c); c[104] = photos; c[105] = crashes; c.write(app, 108); mark.forEach((n, i) => c.writeUInt32LE(n, 128 + 4 * i)); c.writeUInt32LE(list_from, 136); return c; };
/** One entry in the log of 1.5: a page of 256 bytes. given: with which generation the older content of each place was given up; tries: so often in a row its renewal has been begun; sole: the place that is enough alone, counted from 1. sealed: or it was only prepared */
const sheet = (gen, body, { sole = 0, given = [0, 0, 0], tries = [0, 0, 0], sealed = true } = {}) => {
  const b = Buffer.alloc(256, 0xFF).fill(0, 0, 32), put = (o, ...l) => l.forEach((n, i) => b.writeUInt32LE(n, o + 4 * i)); put(0, 0x54534150, 0x32535050, gen, 144); b[14] = sole; put(16, ...given); b.set(tries, 28); body.copy(b, 32); put(176, crc32(b.subarray(0, 176))); if (sealed) put(252, 0); return b; };
export const entry = (gen, photos, settings = USUAL, more = {}) => sheet(gen, content(photos, settings, more), more);
/** One place of it, a sector: its pages from the first one on, and in the last one the text by which the program sees that it can be read. A record of 1.4 at its beginning takes the first page. */
export function place(p, ...pages) { const s = Buffer.alloc(S, 0xFF); pages.forEach((b, i) => b.copy(s, 256 * i, 0, 256)); s.write(`This is place ${p + 1}.`, S - 16); return s; }
/** What each of the three places has, page by page up to the first blank one. null = no entry */
const pagesOf = f => [0, 1, 2].map(p => {
  const list = []; for (let i = 0; i < 15; i++) {
    const page = Buffer.from(sector(f, p).subarray(256 * i, 256 * i + 256)), u = o => page.readUInt32LE(o), old = !i && u(4) === 0x31535050, h = old ? 16 : 32, head = old ? Buffer.alloc(32) : page; if (page.every(v => v === 0xFF)) break; const body = page.subarray(h, h + 144);
    list.push(u(0) !== 0x54534150 || !(old || u(4) === 0x32535050) || u(h + 144) !== crc32(page.subarray(0, h + 144)) ? null
      : { p, page, old, body, gen: u(8), sole: head[14], given: [16, 20, 24].map(o => head.readUInt32LE(o)), tries: [...head.subarray(28, 31)], sealed: old || !u(252), all: u(8) + head.toString('hex', 14, 32) + body.toString('hex'), from: body.toString('hex', 128, 136) });
  } return list;
});
/** The entry in force: what two places say last, or the one place that it names itself; unless another one says something of the same origin that is newer, or as new. A record of 1.4 counts as an entry. This is enough for what simulated programs and installers
 *  leave. For places that are damaged the page is compared with the program itself, in note.test.mjs. */
function inLog(f) {
  const words = pagesOf(f).map(l => l.at(-1)).filter(e => e?.sealed), two = words.find(w => words.some(x => x !== w && x.all === w.all)), kin = words.filter(w => !two || w.from === two.from), top = Math.max(...kin.map(w => w.gen)), [w, ...more] = kin.filter(w => w.gen === top);
  return w && kin.every(x => x.from === w.from) && more.every(x => x.all === w.all) && (more.length || w.sole === w.p + 1) ? w : null;
}
/** The settings of 1.5 in force -> { gen, photos, settings } or null */
export const logOf = f => { const w = inLog(f); return w && { gen: w.gen, photos: w.body[104], settings: unpacked(w.body) }; };
// What the program of 1.5 does with its places, as long as nothing goes wrong: byte for byte the same as fw/main/three_core.c, see note.test.mjs
const erase = (f, p, ...pages) => place(p, ...pages).copy(f, CFG + p * S), next = all => 1 + Math.max(0, ...all.flat().map(e => e?.gen ?? 0)) + 256 * all.filter(l => !l.some(Boolean)).length;
/** One more entry, in each place that has one, and in `also`. change(its generation) -> what is different from the one in force */
function commit(f, change, also) { const all = pagesOf(f), w = inLog(f), gen = next(all), { body, ...more } = { ...w, sealed: true, sole: 0, ...change(gen) }; all.forEach((l, p) => { if (l.some(Boolean) || p === also) sheet(gen, body, more).copy(f, CFG + p * S + 256 * l.length); }); }
/** A place is given up, erased, and takes part again. If only one other shows the entry in force, that one is enough alone meanwhile. */
export function renew(f, p) {
  const w = inLog(f), put = (l, v) => l.map((x, i) => (i === p ? v : x)), rest = pagesOf(f).flatMap((l, q) => (q !== p && l.at(-1)?.all === w.all ? [q] : [])); let given;
  commit(f, gen => ({ sole: rest.length > 1 ? 0 : rest[0] + 1, given: given = put(w.given, gen), tries: put(w.tries, w.tries[p] + 1) })); erase(f, p); commit(f, () => ({ sole: 0, given, tries: put(w.tries, 0) }), p);
}
/** That is the turn of each place that still begins with a record of 1.4, or has only five free pages (four, if only two are there): the fullest first. And of one that has been given up before and not begun anew, but only at a
 *  start: it can wait. As long as only one place counts, first of the one that was given up last. So after an update from 1.3 the witness is the last one, but it does not wait for the next start */
export function tidy(f, start = false) {
  for (;;) {
    const all = pagesOf(f), { tries, given, sole, all: word } = inLog(f), has = all.map(l => l.at(-1)?.all === word), done = all.map((l, p) => has[p] && l[0]?.gen >= given[p]);
    // It is said that one place is enough alone, and two have it; or that one is given up, and it has been begun anew by a trial: this need not be said any more
    if ((sole && has.filter(Boolean).length > 1) || tries.some((n, p) => n && done[p])) { commit(f, () => ({ tries: tries.map((n, p) => (done[p] ? 0 : n)) })); continue; }
    const full = all.every(l => l.some(Boolean)) ? 9 : 10, [p] = [0, 1, 2].filter(p => all[p][0]?.old || all[p].length > full || (tries[p] && start)).sort((a, b) => (sole && given[b] - given[a]) || all[b].length - all[a].length); if (p === undefined) return; renew(f, p);
  }
}
/** After 1.2 and 1.3 only the note has the settings. A trial leaves nothing but a first entry, in the spare place: with more of that origin this version was confirmed before, and its places speak for themselves */
const byNote = (f, { spare = 255, own } = {}) => spare < 3 && !pagesOf(f).some((l, p) => l.some(e => e?.body.readUInt32LE(128) === own && (p !== spare || e.sole !== p + 1)));
/** On trial: the fullest place, but never one that is enough alone, is erased and gets the entry in force once more, as it stands in another one. From 1.2 or 1.3 the spare one gets the first entry of all, with what the note says, and gives up the two others: first the one that is not the witness. */
export function prove(f, note) {
  const all = pagesOf(f); if (byNote(f, note)) { const { spare, witness, settings, own } = note, third = 3 - spare - witness, gen = 769 + Math.max(0, ...all.flat().map(e => e?.gen ?? 0)), each = (a, b) => [0, 1, 2].map(p => (p === third ? a : p === witness ? b : 0)); erase(f, spare, sheet(gen, content(2, settings, { mark: [own, 0] }), { sole: spare + 1, given: each(gen, gen - 1), tries: each(1, 1) })); return; }
  const { all: word, sole } = inLog(f), [p] = [0, 1, 2].filter(p => p + 1 !== sole).sort((a, b) => (all[a].at(-1)?.all === word) - (all[b].at(-1)?.all === word) || all[b].length - all[a].length); erase(f, p, all.find((l, q) => q !== p && l.at(-1)?.all === word).at(-1).page);
}

/** One sector as 1.2 (ESP-IDF's NVS) and 1.3 write it: the header, the marks of its entries, and the values in our own shorthand. state: FFFFFFFE = in use, FFFFFFFC = full */
export function oldRecord(seq, settings = USUAL, { version = '1.3.0', state = 0xFFFFFFFE } = {}) {
  const s = Buffer.alloc(S, 0xFF); s.writeUInt32LE(state, 0); s.writeUInt32LE(seq, 4); s[8] = 0xFE; if (release(version) > 1002) s.writeUInt32LE(0x31435050, 12); s.writeUInt32LE(idfcrc(s.subarray(4, 28)), 28); s.fill(0xAA, 32, 38); packed(settings).copy(s, 128); return s;
}
/** What a program of 1.2 or 1.3 has in force: the highest number among those that it takes for its own. Nothing, if one of the others is neither blank nor given up. */
export function oldSettingsOf(f, version = '1.3.0') {
  const all = [0, 1, 2].map(i => sector(f, i)), used = s => [0xFFFFFFFE, 0xFFFFFFFC].includes(s.readUInt32LE(0)) && idfcrc(s.subarray(4, 28)) === s.readUInt32LE(28), free = s => s.readUInt32LE(0) === 0x54534150 || s.every(v => v === 0xFF) || release(version) < 1003;
  const mine = all.filter(used).sort((a, b) => b.readUInt32LE(4) - a.readUInt32LE(4)); return mine.length && all.every(s => used(s) || free(s)) ? { gen: 0, photos: 2, settings: unpacked(mine[0].subarray(128, 232)) } : null;
}
/** What a program of this version finds in force: each has its own format */
export const inForce = (f, version) => (release(version) > 1004 ? logOf(f) : release(version) > 1003 ? settingsOf(f) : oldSettingsOf(f, version));
/** The program saves something: this many photos (1 = NONE YET, 2 = IN USE), these settings. If nobody knows them, the owner starts over. -> the generation that is in force then */
export function save(f, version, { photos = 2, settings } = {}) {
  const v = release(version), now = inForce(f, version), its = settings ?? now?.settings ?? USUAL; if (v > 1004) {
    if (now) { commit(f, () => { const body = Buffer.from(inLog(f).body); packed(its).copy(body); body[104] = photos; return { body }; }); tidy(f); } else { const gen = next(pagesOf(f)), e = entry(gen, photos, its, { mark: [0, gen], given: [gen, gen, gen] }); for (let p = 0; p < 3; p++) erase(f, p, e); }
  } else if (v > 1003) for (let k = 0; k < 3; k++) settingsRecord((now?.gen ?? 0) + 1, photos, its).copy(f, CFG + k * S);
  else { const last = Math.max(0, ...[0, 1, 2].map(k => sector(f, k).readUInt32LE(4)).filter(n => n < 1e6)); f.fill(0xFF, CFG, CFG + 3 * S); oldRecord(last + 1, its, { version }).copy(f, CFG + (last + 1) % 3 * S); }
  return inForce(f, version).gen;
}
/** The list of photos: eight pairs of sectors, here all with the same number. The magic is the real one (PPI4), the rest is shorthand. It proves itself as in fw/main/store_core.c: no more than one pair may be silent.
 *  -> its generation, 0 = there is none that does. traces(): there is something of one, also with one or two wrong bits in its magic. If that does not prove itself it is LOST, whatever the settings say about it. */
const PAGES = Array.from({ length: 16 }, (_, i) => LIST + i * S), NIL = Buffer.alloc(2036), whole = (f, o) => f.toString('latin1', o, o + 4) === 'PPI4' && f.readUInt32LE(o + 8) === (~f.readUInt32LE(o + 4) >>> 0) && !f.compare(NIL, 0, 2036, o + 12, o + 2048);
export const LIST_SIZE = 16 * S, traces = f => PAGES.some(o => f.toString('latin1', o, o + 3) === 'PPI' || ['PPI3', 'PPI4'].some(m => [0, 1, 2, 3].map(i => (m.charCodeAt(i) ^ f[o + i]).toString(2).replace(/0/g, '')).join('').length < 3));
export const listOf = f => { const good = PAGES.filter(o => whole(f, o)); return new Set(good.map(o => (o - LIST) >> 13)).size > 6 ? f.readUInt32LE(good[0] + 4) : 0; };
export function writeList(f, records) { f.fill(0xFF, LIST, LIST + LIST_SIZE); for (const o of PAGES) { f.fill(0, o, o + 2048); f.write('PPI4', o); f.writeUInt32LE(records >>> 0, o + 4); f.writeUInt32LE(~records >>> 0, o + 8); } }
/** Gives the program in this half a note for this frame, as an installer has written it when that version came: from there on it has had this list and these settings, in the present format. */
export function writeNote(f, slot, { mac = MAC, kind = 2, records = 1, gen = 1, settings = USUAL } = {}) {
  const b = Buffer.alloc(S, 0xFF); b.fill(0, 0, 160); b.writeUInt32LE(0x31555050, 0); b.writeUInt16LE(160, 4); b.writeUInt16LE(kind, 6); macBytes(mac).copy(b, 8); b.write(buildOf(f, slot), 16); b.writeUInt32LE(kind === 2 ? records : 0, 32); b[44] = b[45] = 255; b.writeUInt32LE(gen, 52);
  packed(settings).copy(b, 56); b.writeUInt32LE(crc32(b.subarray(0, 160)), 160); b.copy(f, SLOTS[slot] + NOTE);
}
/** The note of the program in this half, for this frame and this program, or null. */
export function noteOf(f, slot, mac = MAC) {
  const b = f.subarray(SLOTS[slot] + NOTE, SLOTS[slot] + NOTE + 164), u = o => b.readUInt32LE(o);
  if (u(0) !== 0x31555050 || b.readUInt16LE(4) !== 160 || u(160) !== crc32(b.subarray(0, 160)) || !b.subarray(8, 14).equals(macBytes(mac)) || b.readUInt16LE(14) || b.toString('latin1', 16, 32).replace(/\0+$/, '') !== buildOf(f, slot)) return null;
  const n = { kind: b.readUInt16LE(6), records: u(32), photos: u(36), erasing: u(40), spare: b[44], witness: b[45], sum: u(48), gen: u(52), settings: unpacked(b.subarray(56, 160)), own: u(160) }, present = n.spare === 255 && n.witness === 255;
  return (present ? [1, 2].includes(n.kind) && n.gen : n.kind === 2 && n.spare < 3 && n.witness < 3 && n.spare !== n.witness && !n.gen) ? n : null;
}
/** The record in which the running program reads its own state: the first one that names its half (esp_ota_get_state_partition). */
const own = (f, slot) => [0, 1].map(s => look(f, s)).find(r => r.slot === slot && r.sum && r.seq !== 0xFFFFFFFF), ours = p => p.project === 'picpak_family';
/** Is it on trial? NEW, PENDING, and from 1.3 on also a state that nobody writes, in the record by which it was started (fw/main/guard.c). */
const onTrial = (f, p) => { const r = ours(p) && own(f, p.slot); return !!r && (r.state < 2 || (r.state > 4 && release(p.version) > 1002 && active(f)?.slot === p.slot)); };
/** A version on trial: does it keep itself? Older ones ask nothing of the installer. From 1.4 on it needs its note, and everything at least as new as that says. If only the note has the settings, 1.5 asks for nothing but the witness. */
export function keeps(f, p, mac = MAC) {
  if (p.version.includes(DEAD)) return false; const v = release(p.version), n = noteOf(f, p.slot, mac), now = inForce(f, p.version); if (v < 1004) return true; if (!n) return false;
  if (n.kind === 1) return now?.gen >= n.gen && (listOf(f) > 0 || (now.photos === 1 && !traces(f)));
  return listOf(f) >= n.records && n.records > 0 && (v > 1004 ? (byNote(f, n) ? witnessed(f, n) : now?.gen >= n.gen) : witnessed(f, n) || now?.gen >= n.gen);
}
/** Nothing has been saved since the update from an older format: the sector with the old values is still what the note says. */
const witnessed = (f, n) => n.witness !== 255 && crc32(sector(f, n.witness)) === n.sum && !sector(f, n.witness).every(v => v === 0xFF) && sector(f, n.witness).readUInt32LE(0) !== 0x54534150;
/** It goes back (esp_ota_mark_app_invalid_rollback_and_reboot): the record in use is INVALID then, if the other one names a complete program. If not, the loader decides at the next start. */
export function give_up(flash) { const f = flash.b, r = active(f), o = r && look(f, 1 - r.s); if (o && o.sum && !o.bad && sound(flash, SLOTS[o.slot], SLOT_SIZE)) mark(f, r.s, 3); }
/** What becomes of a program that was just started (guard.c)? One of ours that is sound works as soon as its record calls it valid, and it reads that back. On trial it gives up if it does not find what it needs, or
 *  the record does not take it (gave). And without a record that can ever say it, it cannot know that it may stay: it restarts itself until it is in its safe mode, and there it only talks (safe). */
function goesOn(flash, p, mac) {
  const f = flash.b; if (!ours(p) || !p.works) return; const trial = onTrial(f, p); if (trial && keeps(f, p, mac)) p.confirm(); if (own(f, p.slot)?.state === 2) return; p.works = false; if (trial) { p.gave = true; give_up(flash); } else p.safe = true;
}
/** The original starts: if no page of its settings is in order, ESP-IDF's NVS makes the first one anew (nvs_pagemanager.cpp, load). So whatever a cut has left there, it can go on. */
function original(f) { for (let o = 0x9000; o < 0x49000; o += S) if (f.readUInt32LE(o + 28) === idfcrc(f.subarray(o + 4, o + 28))) return; nvs(null).copy(f, 0x9000, 0, S); }
/** The frame starts, and runs until something stays: like outcome(), but for good. What a program of ours does as soon as it is confirmed is done: its settings in its own format, its first list. And what 1.5 does at each start. -> the program that works, or the one that is in its
 *  safe mode; or null */
export function run(flash, mac = MAC) {
  const f = flash.b;
  for (let i = 0; i < 5; i++) {
    const p = start(flash); if (!p) return null; const trial = onTrial(f, p), n = trial && noteOf(f, p.slot, mac); goesOn(flash, p, mac); if (p.safe) return p; if (!p.works) { if (ours(p)) continue; return null; } if (!ours(p)) { original(f); return p; }
    if (release(p.version) > 1004) {
      if (trial) prove(f, n); if (logOf(f)) tidy(f, true); if (trial && logOf(f).photos === 1) { if (!listOf(f)) writeList(f, 1); save(f, p.version); }
    } else if (release(p.version) === 1004 && trial) {
      const now = witnessed(f, n) ? { gen: 1, photos: 2, settings: n.settings } : settingsOf(f); if (now.photos === 1) { if (!listOf(f)) writeList(f, 1); now.photos = 2; now.gen++; }
      for (let i = 0; i < 3; i++) settingsRecord(now.gen, now.photos, now.settings).copy(f, CFG + i * S);
    } else if (trial && !listOf(f)) { writeList(f, 1); oldRecord(1, USUAL, p).copy(f, CFG); f.fill(0xFF, CFG + S, CFG + 3 * S); }
    return p;
  }
  return null;
}
/** What the program that stays says about itself over USB, as hold() (approach.js) hands it on; undefined: nothing. Does not start anything. */
export function says(flash, mac = MAC) {
  const f = flash.b, p = outcome(flash, mac).at(-1); if (!p || !ours(p) || !(p.works || p.safe)) return undefined; const v = release(p.version), now = inForce(f, p.version), records = listOf(f), o = SLOTS[1 - p.slot], name = f[o] === 0xE9 ? f.toString('latin1', o + 80, o + 112).replace(/\0[^]*$/, '') : '';
  return { mac, slot: p.slot, build: buildOf(f, p.slot), version: p.version, release: v, confirmed: own(f, p.slot)?.state === 2, safe: !!p.safe, records, photos: 0, erasing: 0, settings: now?.settings ?? null, settings_gen: now?.gen ?? 0, store: records ? 'ok' : 'error', lost: !records,
    other: { picpak_family: 'shoebox', PicPak: 'original' }[name] || (f.subarray(o, o + S).every(x => x === 0xFF) ? 'none' : 'unknown'), info: { fw: p.version }, until: Infinity };
}
