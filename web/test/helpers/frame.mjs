// SPDX-License-Identifier: MIT
// Simulated frames for the browser tests: the chip's ROM loader (esptool protocol) on simulated flash, and our firmware's USB
// protocol. Several can be plugged in at once; each counts what was written to it.
import { createHash } from 'node:crypto';
import { inflateSync } from 'node:zlib';
import { FrameParser, buildFrame, crc32 } from '../../src/protocol.js';
import { SimFlash, start } from './sim.mjs';
const le = (v, n) => Array.from({ length: n }, (_, i) => Math.floor(v / 256 ** i) & 255), txt = s => [...new TextEncoder().encode(s)];

/** What a version of our software says about itself, every field of it (fw/main/commands.c of that version). */
export const version = fw => { const [a, b] = fw.split('.'); return a * 1000 + +b; };
export const infoOf = (fw, mac) => { const v = version(fw); return { product: 'picpak-family', proto: 1, fw, build: '5171a7ed0', mac, width: 400, height: 300, frame_bytes: 30000, battery_mv: 3980, battery_pct: 80, battery_low: false, battery_locked: false, photos: 0, slots: 404, free: 404,
  shown: 0, pending: 0, busy: false, name: '', interval: 86400, daily_at: 480, shuffle: 0, battery_mark: 1, next_change_s: 40000, safe_mode: false, partition: 'ota_0', sleep: { wakes: 0, ...(v > 1002 && { arm_fails: 0 }) },
  ...(v > 1000 && { store: 'ok', erasing: 0, settings_ok: true, update: 'confirmed', replacing: false }), ...(v > 1001 && { damaged: 0 }), ...(v > 1002 && { lost: false, foreign: 0, unreadable: 0, stuck: 0 }) }; };

/** Our firmware as seen over USB. info: what it says differently, `fw` chooses the version it behaves like.
 *  lose(q, 'in' | 'out'): this request or its answer gets lost. slow(q): so many ms until the answer. twist(q, answer): another answer.
 *  A photo with `dead` cannot be read, one with `headless` has lost its notes; `aside` counts it as unreadable. */
export class FakeApp {
  constructor(mac, info = {}) {
    this.info = { ...infoOf(info.fw || '1.3.0', mac), ...info }; this.version = version(this.info.fw);
    this.room = 404; this.photos = []; this.id = 0; this.parser = new FrameParser(); this.log = []; this.lose = () => false; this.slow = () => 0; this.twist = (q, a) => a; this.lost = 0; this.changes = 0;
  }
  handle(bytes) {
    const out = []; this.wait = 0;
    for (const q of this.parser.feed(bytes)) {
      this.log.push(q.type); this.wait += this.slow(q); if (this.lose(q, 'in')) { this.lost++; continue; }
      const a = this.twist(q, this.answer(q)); if (this.lose(q, 'out')) { this.lost++; continue; } out.push(...buildFrame(q.type | 0x80, q.seq, Uint8Array.from(a)));
    }
    return out;
  }
  answer(q) {
    const f = this, i = f.info, p = q.payload, v = new DataView(p.buffer), no = (s, t) => [s, ...txt(t)], shut = i.store === 'error';
    const json = () => {
      i.photos = f.photos.length; i.free = f.room - f.photos.length; if (f.version > 1002) i.unreadable = f.photos.filter(x => x.aside).length;
      const closed = ['photos', 'slots', 'free', 'erasing', 'damaged', 'foreign', 'unreadable']; return [0, ...txt(JSON.stringify(i, (k, x) => (shut && closed.includes(k) ? 0 : x)))];       // what cannot be read cannot be counted
    };
    if ([0x12, 0x30, 0x31, 0x32, 0x50, 0x51, 0x52].includes(q.type)) f.changes++;
    if (i.lost && q.type === 0x32) { i.lost = false; i.store = 'ok'; f.photos = []; return [0]; }
    if (shut && [0x10, 0x12, 0x20, 0x21, 0x30, 0x31, 0x32].includes(q.type)) return no(10, i.lost ? 'the list of photos is damaged' : 'photo memory cannot be read');
    if (i.update && i.update !== 'confirmed' && [0x10, 0x30, 0x31, 0x32, 0x50, 0x51, 0x52].includes(q.type)) return no(7, 'still starting, try again in a few seconds');
    switch (q.type) {
      case 1: return json();
      case 0x51: return [0, 0, 0, 0, 0];
      case 0x10: { if (f.photos.length >= f.room) return no(4, 'frame is full'); const n = 19 + p[18]; f.up = { data: new Uint8Array(30000), crc: v.getUint32(4, true), taken: v.getUint32(8, true), added: v.getUint32(12, true), turns: p[16], title: [...p.subarray(19, n)], tx: p.length > n ? v.getUint16(n, true) : 0 }; return [0]; }
      case 0x11: { const o = v.getUint32(0, true); if (!f.up) return no(7, 'no upload running'); f.up.data.set(p.subarray(4), o); return [0, ...le(o + p.length - 4, 4)]; }
      case 0x12: {
        if (f.version > 1000 && p.length) {
          const x = f.photos.find(y => !y.headless && y.tx === v.getUint16(0, true) && y.crc === v.getUint32(2, true) && y.added === v.getUint32(6, true)); if (x) return [0, ...le(x.id, 4), ...le(x.crc, 4)];
          if (f.version > 1002 && f.photos.some(y => y.headless)) return no(10, 'cannot say: a photo cannot be read');      // 1.1 and 1.2 pass over it without a word
        }
        const u = f.up; f.up = null; if (!u) return no(7, 'no upload running'); if (crc32(u.data) !== u.crc) return no(5, 'picture arrived damaged');
        if (f.photos.length >= f.room) return no(4, 'frame is full'); f.photos.push({ ...u, id: ++f.id }); return [0, ...le(f.id, 4), ...le(u.crc, 4)]; }
      case 0x20: { const s = v.getUint16(0, true), l = f.photos.slice(s, s + 40).map(x => (x.headless ? { id: x.id, crc: 0, taken: 0, added: 0, turns: 0, title: [] } : x)); return [0, ...le(f.photos.length, 2), ...le(s, 2), l.length, ...l.flatMap(x => [...le(x.id, 4), ...le(x.crc, 4), ...le(x.taken, 4), ...le(x.added, 4), x.turns, 0, x.title.length, ...x.title])]; }
      case 0x21: { const x = f.photos.find(y => y.id === v.getUint32(0, true)), o = v.getUint32(4, true); return !x ? no(3, 'no such photo') : x.dead ? no(6, 'flash error') : [0, ...x.data.subarray(o, o + v.getUint16(8, true))]; }
      case 0x30: { const n = f.photos.length; f.photos = f.photos.filter(x => x.id !== v.getUint32(0, true)); return f.photos.length < n ? [0] : no(3, 'no such photo'); }
      case 0x31: f.photos = Array.from({ length: p.length / 4 }, (_, i) => f.photos.find(x => x.id === v.getUint32(4 * i, true))); return [0];
      case 0x32: f.photos = []; if (i.foreign) { i.erasing = i.foreign; i.foreign = 0; } return [0];
      case 0x40: if (p[0] === 0) i.shown = v.getUint32(1, true); return [0];
      case 0x50: if (f.noSave) return no(6, 'settings could not be saved'); for (const l of new TextDecoder().decode(p).split('\n')) { const [k, w] = l.split('='); i[k] = k === 'name' ? w : +w; } return json();
      case 0x52: i.settings_ok = true; i.name = ''; return json();
      default: return no(2, 'unknown command');
    }
  }
  addPhoto(fill = 0x55, more = {}) { const data = new Uint8Array(30000).fill(fill); this.photos.push({ id: ++this.id, data, crc: crc32(data), taken: 0, added: 1700000000 + this.id, turns: 0, title: txt('photo ' + this.id), ...more }); }
}

/** A whole frame on a USB port. `says`: what its program answers differently after the next start; `after(app)`: what else is different then. Photos survive
 *  a new version. image: its flash; without one it is just the app. chip: 'c3' or something else. */
export class SimFrame {
  constructor(mac, image, { chip = 'c3', app } = {}) {
    this.mac = mac; this.chip = chip; this.flash = image && new SimFlash(image); this.app = app || null; this.loader = false; this.slip = []; this.regWrites = 0; this.boots = 0; this.lines = { dtr: true, rts: true };
    if (!this.app && image) this.boot();
  }
  boot() {
    this.boots++; this.loader = false; const p = start(this.flash);
    const was = this.app; this.running = p; if (p?.project !== 'picpak_family') { this.app = null; return; }                                            // the original does not talk
    if (this.says?.update !== 'trial') p.confirm(); this.app = new FakeApp(this.mac, { build: this.build || '5171a7ed0', partition: 'ota_' + p.slot, ...this.says }); if (was) Object.assign(this.app, { photos: was.photos, id: was.id }); this.after?.(this.app);
  }
  signals({ dtr, rts }) {
    const was = { ...this.lines }; if (dtr !== undefined && dtr !== null) this.lines.dtr = dtr; if (rts !== undefined && rts !== null) this.lines.rts = rts;
    if (was.rts && !this.lines.rts) { if (this.lines.dtr || this.wantLoader) { this.loader = true; this.slip = []; } else if (this.flash) this.boot(); this.wantLoader = false; }
    if (this.lines.dtr && !this.lines.rts) this.wantLoader = true; else if (!this.lines.dtr && !this.lines.rts) this.wantLoader = false;
  }
  handle(bytes) {
    if (!this.loader) return this.app ? this.app.handle(Uint8Array.from(bytes)) : [];
    const out = [];
    for (const b of bytes) {
      if (b === 0xC0) { if (this.slip.length) { const p = []; for (let i = 0; i < this.slip.length; i++) p.push(this.slip[i] === 0xDB ? (this.slip[++i] === 0xDC ? 0xC0 : 0xDB) : this.slip[i]); this.slip = []; out.push(...this.command(Buffer.from(p))); } }
      else this.slip.push(b);
    }
    return out;
  }
  command(p) {
    if (p.length < 8 || p[0] !== 0) return []; const op = p[1], d = p.subarray(8), u = i => d.readUInt32LE(4 * i), f = this.flash;
    const reply = (data = [], value = 0) => { const r = [1, op, ...le(data.length + 4, 2), ...le(value, 4), ...data, 0, 0, 0, 0], o = [0xC0]; for (const b of r) b === 0xC0 ? o.push(0xDB, 0xDC) : b === 0xDB ? o.push(0xDB, 0xDD) : o.push(b); o.push(0xC0); return o; };
    switch (op) {
      case 0x08: return Array.from({ length: 8 }, () => reply()).flat();
      case 0x0A: return reply([], this.register(u(0)));
      case 0x09: if (u(0) >= 0x60002000 && u(0) < 0x60003000) return reply(); this.regWrites++; return reply();   // the memory controller: needed to ask for the chip's size
      case 0x14: return reply([0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, ...le(this.chip === 'c3' ? 5 : 9, 4), 0, 0, 0, 0]);
      case 0x0D: case 0x0B: return reply();
      case 0x13: return reply(txt(createHash('md5').update(f.b.subarray(u(0), u(0) + u(1))).digest('hex')));
      case 0x0E: { const o = Buffer.alloc(64); f.b.copy(o, 0, u(0), u(0) + u(1)); return reply([...o]); }
      case 0x10: this.job = { size: u(0), at: u(3), parts: [], left: u(1) }; return reply();
      case 0x11: { const j = this.job; j.parts.push(d.subarray(16, 16 + u(0))); if (j.parts.length === j.left) { const data = inflateSync(Buffer.concat(j.parts)); this.written = (this.written || []).concat([[j.at, data.length]]); try { f.write(j.at, data); } catch { return []; } } return reply(); }
      default: return reply();
    }
  }
  register(a) {
    const m = Buffer.from(this.mac.replace(/:/g, ''), 'hex');
    if (a === 0x40001000) return this.chip === 'c3' ? 0x1B31506F : 0x9;
    if (a === 0x60008844) return m.readUInt32BE(2); if (a === 0x60008848) return m.readUInt16BE(0);
    if (a === 0x60002058) return 0x001920C2;                   // the memory chip of the real frame
    return 0;
  }
  get touched() { return !!this.written?.length; }
}

/** Puts the frames on the page's navigator.serial. Returns control over plugging and choosing. */
export async function plugIn(page, frames, { granted = [], present = frames.map((_, i) => i) } = {}) {
  const push = async (i, out) => { if (out.length) await page.evaluate(([i, s]) => window.__rx(i, s), [i, Buffer.from(out).toString('base64')]).catch(() => {}); };
  await page.exposeFunction('__tx', async (i, s) => { const f = frames[i], out = f.handle(Buffer.from(s, 'base64')), ms = !f.loader && f.app?.wait; if (ms) await new Promise(r => setTimeout(r, ms)); await push(i, out); }); await page.exposeFunction('__sig', (i, s) => { frames[i].signals(s); });
  await page.addInitScript(([n, granted, present]) => {
    const enc = b => { let s = ''; for (let i = 0; i < b.length; i += 8192) s += String.fromCharCode(...b.subarray(i, i + 8192)); return btoa(s); }, dec = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));
    const ctl = [], here = new Set(present), ok = new Set(granted), serial = new EventTarget();
    const ports = Array.from({ length: n }, (_, i) => { const p = Object.assign(new EventTarget(), { readable: null, writable: null, getInfo: () => ({ usbVendorId: 0x303A, usbProductId: 0x1001 }),
      async open() { if (!here.has(i)) throw new DOMException('Failed to open serial port.', 'NetworkError'); if (p.readable) throw new DOMException('The port is already open.', 'InvalidStateError'); p.readable = new ReadableStream({ start(c) { ctl[i] = c; } }); p.writable = new WritableStream({ write: b => __tx(i, enc(b)) }); },
      async close() { if (p.readable?.locked || p.writable?.locked) throw new TypeError('Cannot close a locked port'); p.readable = p.writable = null; },
      async setSignals(s) { window.__signals = true; if (!here.has(i)) throw new DOMException('gone', 'NetworkError'); await __sig(i, { dtr: s.dataTerminalReady, rts: s.requestToSend }); } }); return p; });
    window.__rx = (i, s) => { try { ctl[i].enqueue(dec(s)); } catch { /* closed */ } }; window.__pick = 0;
    window.__unplug = i => { here.delete(i); const p = ports[i], c = ctl[i]; if (p.readable) { p.readable = p.writable = null; try { c.error(new DOMException('The device has been lost.', 'NetworkError')); } catch { /* closed */ } } const e = new Event('disconnect'); Object.defineProperty(e, 'target', { value: p }); serial.dispatchEvent(e); };
    window.__plug = i => { here.add(i); if (ok.has(i)) { const e = new Event('connect'); Object.defineProperty(e, 'target', { value: ports[i] }); serial.dispatchEvent(e); } };
    serial.getPorts = async () => ports.filter((_, i) => ok.has(i) && here.has(i)); serial.requestPort = async () => { const i = window.__pick; if (!here.has(i)) throw new DOMException('No port selected by the user.', 'NotFoundError'); ok.add(i); return ports[i]; };
    Object.defineProperty(navigator, 'serial', { value: serial });
  }, [frames.length, granted, present]);
  return { unplug: i => page.evaluate(i => window.__unplug(i), i), plug: i => page.evaluate(i => window.__plug(i), i), pick: i => page.evaluate(i => { window.__pick = i; }, i) };
}
