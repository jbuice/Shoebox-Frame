// SPDX-License-Identifier: MIT
// USB protocol of the family firmware (docs/PROTOCOL.md): framing and commands. The transport only has to offer
// write(bytes) and call client.receive(bytes); it can be a serial port or, later, something else.
import { FRAME_BYTES } from './pixels.js';

const CRC = new Uint32Array(256).map((_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xEDB88320 ^ n >>> 1 : n >>> 1; return n; });
export function crc32(b, crc = 0) { crc = ~crc; for (let i = 0; i < b.length; i++) crc = CRC[(crc ^ b[i]) & 255] ^ crc >>> 8; return ~crc >>> 0; }

export const MAX_PAYLOAD = 4200, VERSION = 1;
export function buildFrame(type, seq, payload = new Uint8Array(0)) {
  if (payload.length > MAX_PAYLOAD) throw new Error('payload too long');
  const f = new Uint8Array(12 + payload.length), v = new DataView(f.buffer);
  f.set([0xA5, 0x5A, VERSION, type]);
  v.setUint16(4, seq, true); v.setUint16(6, payload.length, true);
  f.set(payload, 8);
  v.setUint32(8 + payload.length, crc32(f.subarray(2, 8 + payload.length)), true);
  return f;
}
export class FrameParser {
  constructor() { this.buf = new Uint8Array(0); }
  /** Returns the complete valid frames; everything else (log text, damaged frames) is skipped. */
  feed(bytes) {
    const b = new Uint8Array(this.buf.length + bytes.length), out = [];
    b.set(this.buf); b.set(bytes, this.buf.length);
    let i = 0;
    for (;; ) {
      while (i < b.length && !(b[i] === 0xA5 && (i + 1 === b.length || b[i + 1] === 0x5A))) i++;
      if (b.length - i < 8) break;
      const len = b[i + 6] | b[i + 7] << 8;
      if (len > MAX_PAYLOAD) { i++; continue; }
      if (b.length - i < 12 + len) break;
      const crc = new DataView(b.buffer, i + 8 + len, 4).getUint32(0, true);
      if (crc32(b.subarray(i + 2, i + 8 + len)) !== crc) { i++; continue; }
      out.push({ version: b[i + 2], type: b[i + 3], seq: b[i + 4] | b[i + 5] << 8, payload: b.slice(i + 8, i + 8 + len) });
      i += 12 + len;
    }
    this.buf = b.slice(i);
    return out;
  }
}

export class FrameRefused extends Error { constructor(status, text) { super(text); this.status = status; } }
export class NoAnswer extends Error { constructor() { super('The frame does not answer.'); } }

const C = { INFO: 1, BEGIN: 0x10, DATA: 0x11, END: 0x12, ABORT: 0x13, LIST: 0x20, READ: 0x21, DELETE: 0x30, REORDER: 0x31, CLEAR: 0x32, SHOW: 0x40,
  SETTINGS: 0x50, TIME: 0x51, REBOOT: 0x60 };
const bytes = (...parts) => {   // [value, size] pairs, strings and byte arrays
  const list = parts.map(p => { if (p instanceof Uint8Array) return p; if (typeof p === 'string') return new TextEncoder().encode(p);
    const a = new Uint8Array(p[1]); for (let i = 0, v = p[0]; i < p[1]; i++) { a[i] = v % 256; v = Math.floor(v / 256); } return a; });
  const o = new Uint8Array(list.reduce((n, a) => n + a.length, 0)); let i = 0; for (const a of list) { o.set(a, i); i += a.length; } return o;
};
/** Shorten text to at most n UTF-8 bytes without cutting a character. */
export function clipText(s, n) { let t = [...s.replace(/[\u0000-\u001f"\\\u007f]/g, '')]; while (new TextEncoder().encode(t.join('')).length > n) t.pop(); return t.join(''); }

export class FrameClient {
  constructor(write) { this.write = write; this.parser = new FrameParser(); this.seq = Math.random() * 65535 | 0; this.waiting = null; this.queue = Promise.resolve(); this.closed = null; }
  receive(data) {
    for (const f of this.parser.feed(data)) { const w = this.waiting; if (w && f.type === (w.type | 0x80) && f.seq === w.seq) { this.waiting = null; w.done(f.payload); } }
  }
  /** The connection is gone: fail the running and all later requests. */
  close(err = new Error('The frame was disconnected.')) { this.closed = err; if (this.waiting) { this.waiting.fail(err); this.waiting = null; } }
  request(type, payload, timeout = 2500) {   // one at a time, in order
    const again = !(type === C.END || type === C.DELETE || (type === C.SHOW && payload[0]));   // doing it twice changes nothing
    const run = this.queue.then(() => this._request(type, payload, timeout).catch(e => { if (again && e instanceof NoAnswer) return this._request(type, payload, timeout); throw e; }));
    this.queue = run.catch(() => {});
    return run;
  }
  _request(type, payload, timeout) {
    if (this.closed) return Promise.reject(this.closed);
    const seq = this.seq = (this.seq + 1) & 0xFFFF;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => { this.waiting = null; reject(new NoAnswer()); }, timeout);
      this.waiting = { type, seq,
        done: p => { clearTimeout(timer); p[0] ? reject(new FrameRefused(p[0], new TextDecoder().decode(p.subarray(1)))) : resolve(p.slice(1)); },
        fail: e => { clearTimeout(timer); reject(e); } };
      Promise.resolve(this.write(buildFrame(type, seq, payload))).catch(e => { if (this.waiting?.seq === seq) { this.waiting = null; clearTimeout(timer); reject(e); } });
    });
  }
  async info(timeout) { return JSON.parse(new TextDecoder().decode(await this.request(C.INFO, undefined, timeout))); }
  /** Try for `ms` milliseconds: the frame may just be starting. */
  async hello(ms = 5000) { const end = Date.now() + ms; for (;;) try { return await this.info(700); } catch (e) { if (!(e instanceof NoAnswer) || Date.now() > end) throw e; } }
  async upload(frame, { title = '', taken = 0, turns = 0 } = {}, progress = () => {}) {
    if (frame.length !== FRAME_BYTES) throw new Error('wrong picture size');
    const crc = crc32(frame), t = new TextEncoder().encode(clipText(title, 63));
    await this.request(C.BEGIN, bytes([FRAME_BYTES, 4], [crc, 4], [Math.max(0, taken), 4], [Math.floor(Date.now() / 1000), 4], [turns, 1], [0, 1], [t.length, 1], t));
    for (let o = 0; o < FRAME_BYTES; o += 4096) { await this.request(C.DATA, bytes([o, 4], frame.subarray(o, o + 4096))); progress(Math.min(1, (o + 4096) / FRAME_BYTES)); }
    const r = await this.request(C.END, undefined, 15000), v = new DataView(r.buffer);
    if (v.getUint32(4, true) !== crc) throw new Error('The photo did not arrive correctly.');
    return v.getUint32(0, true);
  }
  async list() {
    const out = [];
    for (let total = 1; out.length < total;) {
      const r = await this.request(C.LIST, bytes([out.length, 2])), v = new DataView(r.buffer);
      total = v.getUint16(0, true);
      let o = 5;
      for (let i = 0; i < r[4]; i++) {
        const n = r[o + 18];
        out.push({ id: v.getUint32(o, true), crc: v.getUint32(o + 4, true), taken: v.getUint32(o + 8, true), added: v.getUint32(o + 12, true), turns: r[o + 16], title: new TextDecoder().decode(r.subarray(o + 19, o + 19 + n)) });
        o += 19 + n;
      }
      if (!r[4]) break;
    }
    return out;
  }
  async read(id) {
    const f = new Uint8Array(FRAME_BYTES);
    for (let o = 0; o < FRAME_BYTES; o += 4096) f.set(await this.request(C.READ, bytes([id, 4], [o, 4], [Math.min(4096, FRAME_BYTES - o), 2])), o);
    return f;
  }
  remove(id) { return this.request(C.DELETE, bytes([id, 4])); }
  reorder(ids) { return this.request(C.REORDER, bytes(...ids.map(i => [i, 4]))); }
  clear() { return this.request(C.CLEAR, bytes('ERASE-ALL-PHOTOS'), 15000); }
  show(id) { return this.request(C.SHOW, bytes([0, 1], [id, 4])); }
  showNext() { return this.request(C.SHOW, bytes([1, 1], [0, 4])); }
  showInfo() { return this.request(C.SHOW, bytes([3, 1], [0, 4])); }
  async settings(s) { return JSON.parse(new TextDecoder().decode(await this.request(C.SETTINGS, bytes(Object.entries(s).map(([k, v]) => `${k}=${k === 'name' ? clipText(v, 31) : v}`).join('\n'))))); }
  /** Give the frame the computer's clock. Returns how many seconds the frame's own clock was off. */
  async setTime(now = new Date()) {
    const z = localTime(now), r = await this.request(C.TIME, bytes([z.utc, 4], [z.offset & 0xFFFF, 2], [z.changeAt, 4], [z.offsetAfter & 0xFFFF, 2]));
    return new DataView(r.buffer).getInt32(0, true);
  }
}

/** Local time for the frame: minutes east of UTC now, and the next daylight saving change within a year. */
export function localTime(now = new Date(), offsetAt = d => -d.getTimezoneOffset()) {
  const t0 = Math.floor(now.getTime() / 1000), off = s => offsetAt(new Date(s * 1000)), offset = off(t0);
  for (let d = 1; d <= 366; d++) {
    let hi = t0 + d * 86400, lo = hi - 86400;
    if (off(hi) === offset) continue;
    while (hi - lo > 1) { const m = Math.floor((lo + hi) / 2); if (off(m) === offset) lo = m; else hi = m; }
    return { utc: t0, offset, changeAt: hi, offsetAfter: off(hi) };
  }
  return { utc: t0, offset, changeAt: 0, offsetAfter: offset };
}
