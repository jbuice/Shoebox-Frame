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

/** What went wrong. The pages act on `code`, never on the words. */
export class FrameRefused extends Error { code = 'refused'; constructor(status, text) { super(text); this.status = status; } }
export class NoAnswer extends Error { code = 'silent'; constructor() { super('The frame does not answer.'); } }
export class Gone extends Error { code = 'gone'; constructor() { super('The frame was disconnected. To connect again, plug it in and press its button once.'); } }
/** An answer that arrived whole but makes no sense. Never acted upon. */
export class BadAnswer extends Error { code = 'bad-answer'; constructor(what) { super(`The frame sent an answer that cannot be right (${what}). Unplug it, plug it in again and press its button once. If this message stays, ask for help where you got this page.`); } }
/** A job that was refused or cut off, in words for the owner of the frame: `why`, and `what` to do next. changed: has anything been written to the frame since
 *  it was opened? waiting: is it still in its loader? (Only the installer's side, flasher.js, ever sets these two.) */
export class Stop extends Error {
  changed = false; waiting = false;
  constructor(code, why, what = '', more = {}) { super([why, what].filter(Boolean).join(' ')); Object.assign(this, { code, why, what }, more); }
}
export const S = { UNKNOWN: 2, NOT_FOUND: 3, FULL: 4, CRC: 5, FLASH: 6, STATE: 7, SAFE_MODE: 8, VERSION: 9, STORE: 10 };

const C = { INFO: 1, BEGIN: 0x10, DATA: 0x11, END: 0x12, ABORT: 0x13, LIST: 0x20, READ: 0x21, DELETE: 0x30, REORDER: 0x31, CLEAR: 0x32, SHOW: 0x40,
  SETTINGS: 0x50, TIME: 0x51, RESET_SETTINGS: 0x52, REBOOT: 0x60, LOADER: 0x61 };
const bytes = (...parts) => {   // [value, size] pairs, strings and byte arrays
  const list = parts.map(p => { if (p instanceof Uint8Array) return p; if (typeof p === 'string') return new TextEncoder().encode(p);
    const a = new Uint8Array(p[1]); for (let i = 0, v = p[0]; i < p[1]; i++) { a[i] = v % 256; v = Math.floor(v / 256); } return a; });
  const o = new Uint8Array(list.reduce((n, a) => n + a.length, 0)); let i = 0; for (const a of list) { o.set(a, i); i += a.length; } return o;
};
/** Shorten text to at most n UTF-8 bytes without cutting a character. */
export function clipText(s, n) { let t = [...s.replace(/[\u0000-\u001f"\\\u007f]/g, '')]; while (new TextEncoder().encode(t.join('')).length > n) t.pop(); return t.join(''); }
const need = (r, n, what) => { if (r.length !== n) throw new BadAnswer(`${what}: ${r.length} instead of ${n} bytes`); return new DataView(r.buffer, r.byteOffset, r.byteLength); };

// Every field that the pages act upon, what it has to be, and the version that brought it (1.2.x = 1002). Which of them have to be there follows from the
// version the frame reports: one that leaves out a field of its own version is not an older frame, it is one that cannot be trusted. Versions newer than
// this page have to send what the newest known one sends.
const whole = (max, min = 0) => v => Number.isInteger(v) && v >= min && v <= max, one = (...list) => v => list.includes(v), text = re => v => typeof v === 'string' && re.test(v), flag = one(true, false), places = whole(1000), screen = whole(0xFFFFFFFE), number = whole(0xFFFFFFFA, 1), u32 = whole(0xFFFFFFFF);      // screen: what is on it, a photo by its number or a page; the pages have the highest numbers
export const OLDEST = 1002, HOLDS = 1004;      // the first version that this page still knows, and the first that lets itself be held (LOADER)
const FIELDS = [
  [1002, { mac: text(/^([0-9A-F]{2}:){5}[0-9A-F]{2}$/), build: text(/^[0-9a-f]{8,64}$/), partition: text(/^ota_[01]$/), width: one(400), height: one(300), frame_bytes: one(FRAME_BYTES), battery_mv: whole(6000, -1), battery_pct: whole(100, -1), battery_low: flag,
    battery_locked: flag, slots: places, photos: places, free: places, shown: screen, pending: screen, busy: flag, next_change_s: whole(0x7FFFFFFF, -1), safe_mode: flag, store: one('ok', 'error', 'new'), erasing: places, settings_ok: flag, update: one('confirmed', 'trial', 'unknown'),
    replacing: flag, damaged: places, records: u32 }],
  [1003, { lost: flag, foreign: places, unreadable: places, stuck: u32, sleep: v => u32(v?.arm_fails) }],
  [1004, { held: whole(60), other: one('shoebox', 'original', 'none', 'unknown'), blocked: screen, settings_gen: u32 }],
  [1005, { settings_places: whole(3), again_s: whole(0x7FFFFFFF, -1) }]];      // how many of the three places of the settings are in order; after a row of crashes: seconds until it tries a normal start by itself, -1 = there is none
/** The owner's settings. From 1.4 on a frame that does not know them (settings_ok: false) leaves them out: then nobody knows them, and nobody may fill in the usual ones. */
const SETTINGS = { name: v => typeof v === 'string' && v.length <= 64, interval: one(0, 3600, 7200, 14400, 21600, 86400), daily_at: whole(1439), shuffle: whole(1), battery_mark: whole(1),
  zone: v => Array.isArray(v) && v.length % 2 === 1 && v.length <= 17 && v.every((x, k) => (k % 2 ? u32(x) && x > (v[k - 2] && k > 1 ? v[k - 2] : 0) : whole(900, -900)(x))) };      // minutes east of UTC, then up to eight times: a clock change, minutes after it
// Every version sends these too, but they are only told to the owner, nothing is decided by them: they may be missing, not wrong.
const MORE = { crashes: u32, panel: v => flag(v?.ever) && flag(v.ok) };
/** Throws unless everything is there, possible, and possible together. -> the version as a number */
function checkInfo(i) {
  const m = /^(\d{1,3})\.(\d{1,3})\.\d{1,3}([-+][\w.+-]{1,20})?$/.exec(i.fw), version = m ? m[1] * 1000 + +m[2] : 0, bad = what => { throw new BadAnswer('information, ' + what); };
  if (version < 1000) bad('fw');
  if (version < OLDEST) throw new Stop('old', `This frame has version ${i.fw} of our software, which is too old for this page.`, 'With the installer page the frame gets its original software back, and after that the present version.');
  for (const [since, fields] of FIELDS) if (version >= since) for (const [k, ok] of Object.entries(fields)) if (!ok(i[k])) bad(k);
  for (const [k, ok] of Object.entries(SETTINGS)) if (version >= HOLDS && !i.settings_ok ? i[k] !== undefined : !ok(i[k])) bad(k);
  for (const [k, ok] of Object.entries(MORE)) if (i[k] !== undefined && !ok(i[k])) bad(k);
  if (i.photos + i.free > i.slots) bad('more photos than places'); for (const k of ['erasing', 'damaged', 'foreign', 'unreadable']) if (i[k] > i.slots) bad(k);
  if (i.lost && i.store !== 'error') bad('lost'); if (i.store === 'new' && (version < HOLDS || i.photos)) bad('store'); if (i.battery_mv < 0 !== i.battery_pct < 0 || (i.battery_low && i.battery_mv < 0)) bad('battery');
  return version;
}

/** A photo in the list whose notes cannot be read: it could be any one. */
export const nameless = p => !p.crc && !p.added;
/** The end of an upload was refused in a way that can mean: it is not stored. Everything else says nothing about that. */
const absent = e => e instanceof FrameRefused && [S.STATE, S.CRC, S.FULL].includes(e.status);
let lastAdded = 0;

export class FrameClient {
  constructor(write) { this.write = write; this.parser = new FrameParser(); this.seq = Math.random() * 65535 | 0; this.waiting = null; this.queue = Promise.resolve(); this.closed = null; }
  receive(data) {
    for (const f of this.parser.feed(data)) {
      const w = this.waiting; if (!w || f.type !== (w.type | 0x80) || f.seq !== w.seq) continue;
      this.waiting = null; if (f.version !== VERSION) w.fail(new BadAnswer('protocol version ' + f.version)); else if (!f.payload.length) w.fail(new BadAnswer('no status')); else w.done(f.payload);
    }
  }
  /** The connection is gone: fail the running and all later requests. */
  close(err = new Gone()) { this.closed = err; if (this.waiting) { this.waiting.fail(err); this.waiting = null; } }
  request(type, payload, timeout = 2500) {   // one at a time, in order
    // What may be repeated blindly when no answer came? Everything except "next photo", which would act twice, and a deletion
    // or the end of an upload, whose callers know how to find out what happened.
    const again = !(type === C.END || type === C.DELETE || (type === C.SHOW && payload[0]));
    const run = this.queue.then(() => this._request(type, payload, timeout).catch(e => { if (again && e instanceof NoAnswer) return this._request(type, payload, timeout); throw e; }));
    this.queue = run.catch(() => {});
    return run;
  }
  _request(type, payload, timeout) {
    if (this.closed) return Promise.reject(this.closed);
    const seq = this.seq = (this.seq + 1) & 0xFFFF;
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => { this.waiting = null; this.parser = new FrameParser(); reject(new NoAnswer()); }, timeout);   // half an answer must not swallow the next one
      this.waiting = { type, seq,
        done: p => { clearTimeout(timer); p[0] ? reject(new FrameRefused(p[0], new TextDecoder().decode(p.subarray(1)))) : resolve(p.slice(1)); },
        fail: e => { clearTimeout(timer); reject(e); } };
      Promise.resolve(this.write(buildFrame(type, seq, payload))).catch(e => { if (this.waiting?.seq === seq) { this.waiting = null; clearTimeout(timer); reject(e); } });
    });
  }
  /** What the frame says about itself. A client is one connection to one frame with one program: if any of these changes, nothing of it counts. */
  _json(r) {
    let i; try { i = JSON.parse(new TextDecoder().decode(r)); } catch { /* not even text */ } if (!i || typeof i !== 'object') throw new BadAnswer('information');
    for (const k of ['product', 'mac', 'fw', 'build', 'partition']) if (this.first && i[k] !== this.first[k]) throw new BadAnswer(`information, another ${k} than before`);
    if (i.product !== 'picpak-family') throw new Error('This device is not one of our frames.');
    if (i.proto !== VERSION) throw new Error('The software on this frame does not match this page. Please use the newest version of this page.');
    this.version = checkInfo(i); this.first ??= i; return i;
  }
  async info(timeout) { return this._json(await this.request(C.INFO, undefined, timeout)); }
  /** Try for `ms` milliseconds, by the clock that nobody can set: the frame may just be starting. Less often than once a second: a page that was closed while it sent something may have left half a request behind, and the frame
   *  drops that only when nothing has come for one second. Until then it takes every question for the rest of it. */
  async hello(ms = 5000) { const end = performance.now() + ms; for (;;) try { return await this.info(1100); } catch (e) { if (!(e instanceof NoAnswer) || performance.now() > end) throw e; } }
  /** A request whose answer has nothing in it but "done". */
  async _do(type, payload, timeout) { need(await this.request(type, payload, timeout), 0, 'answer'); }
  /** The number of one upload. It belongs to one picture, one frame and one attempt of the user's, and has to be kept until it is known what
   *  became of it: with it that upload is recognised again, after lost answers, a new connection or a restart. No two have the same time. turns: which way up the picture is;
   *  the same dots another way up are another photo. (undefined in a ticket that an older page has kept: then only the frame's list can tell.) */
  ticket() { return { tx: 1 + Math.floor(Math.random() * 65535), added: lastAdded = Math.max(lastAdded + 1, Math.floor(Date.now() / 1000)), crc: 0, turns: undefined, sent: false }; }
  /** Drop an upload whose end never came: it is only in the frame's working memory. */
  async drop() { await this._do(C.ABORT); }
  /** From 1.4 on: end what you are doing, and for so many seconds begin nothing; 0 = go on. Refused with S.STATE as long as a picture is being drawn. It may have to write something down first, so it gets more time. */
  async loader(seconds) { await this._do(C.LOADER, bytes([seconds, 1]), 12000); }
  /** Has this upload arrived? -> the id of the photo, or 0: surely not stored. Throws if the frame cannot say; then the ticket stays open. This is only a question.
   *  To the frame it looks like the end of the upload, and if that never came, the photo may still be complete in its working memory. It would be stored
   *  now, though perhaps nobody wants it any more. So that is dropped first. */
  async arrived(t) {
    if (!t.sent) return 0;
    try { await this.drop(); return await this._ended(t); } catch (e) { if (!absent(e)) throw e; }
    return this._listed(t);
  }
  /** "No such upload" alone is no proof, from no version: 1.2 passes over a photo whose notes cannot be read, and a
   *  frame whose photo memory does not work knows of nothing. The whole list has to say the same, with no photo in it that could be the one, and
   *  after that the frame has to say that its photo memory works. */
  async _listed(t) {
    const list = await this.list(), p = list.find(p => p.crc === t.crc && p.added === t.added && (t.turns === undefined || p.turns === t.turns)); if (p) return p.id;
    const i = await this.info(), unsure = i.safe_mode || i.store === 'error' ? 'the photo memory cannot be read' : list.some(nameless) && 'a photo cannot be read';
    if (unsure) throw new FrameRefused(S.STORE, 'cannot say: ' + unsure); return 0;
  }
  /** Store one photo, exactly once, even if answers get lost: the frame recognises a repeated end of the same upload. When this throws and
   *  ticket.sent is true, nobody knows whether the photo was stored: ask with arrived() before anything else. */
  async upload(frame, { title = '', taken = 0, turns = 0, ticket = this.ticket() } = {}, progress = () => {}) {
    if (frame.length !== FRAME_BYTES) throw new Error('wrong picture size');
    const crc = crc32(frame), t = new TextEncoder().encode(clipText(title, 63)); if (ticket.sent && (ticket.crc !== crc || ticket.turns !== turns)) throw new Error('Internal safety check: an upload is still open.');
    if (ticket.sent) { const id = await this.arrived(ticket); ticket.sent = false; if (id) return id; }
    Object.assign(ticket, { crc, turns });
    const begin = bytes([FRAME_BYTES, 4], [crc, 4], [Math.max(0, taken), 4], [ticket.added, 4], [turns, 1], [0, 1], [t.length, 1], t, [ticket.tx, 2]);
    for (let tries = 0; ; tries++) {
      await this._do(C.BEGIN, begin);
      for (let o = 0; o < FRAME_BYTES; o += 4096) {
        const to = Math.min(FRAME_BYTES, o + 4096), got = need(await this.request(C.DATA, bytes([o, 4], frame.subarray(o, to))), 4, 'upload').getUint32(0, true); if (got !== to) throw new BadAnswer(`upload position ${got} instead of ${to}`);
        progress(to / FRAME_BYTES);
      }
      ticket.sent = true;                                    // from here on it may be stored, whatever we hear
      try { const id = await this._ended(ticket); ticket.sent = false; return id; } catch (e) {
        if (!absent(e)) throw e;
        const id = await this._listed(ticket); ticket.sent = false; if (id) return id;
        if (e.status === S.FULL || tries === 2) throw e;     // it has surely not been stored: send it again
      }
    }
  }
  async _ended(t) {
    const end = bytes([t.tx, 2], [t.crc, 4], [t.added, 4]);
    for (let tries = 0; ; tries++) try {
      const v = need(await this.request(C.END, end, 6000), 8, 'end of upload'), id = v.getUint32(0, true);
      if (v.getUint32(4, true) !== t.crc || !number(id)) throw new BadAnswer('end of upload, another picture'); return id;
    } catch (e) { if (!(e instanceof NoAnswer) || tries === 2) throw e; }
  }
  async list() {
    const out = []; let again = 0;
    for (let total = 1; out.length < total;) {
      const r = await this.request(C.LIST, bytes([out.length, 2])), v = new DataView(r.buffer), bad = w => { throw new BadAnswer('list of photos, ' + w); };
      if (r.length < 5) bad('too short'); if (v.getUint16(2, true) !== out.length) bad('wrong part'); if (!places(v.getUint16(0, true))) bad('too long');
      if (out.length && total !== v.getUint16(0, true)) { if (++again > 5) bad('it keeps changing'); out.length = 0; total = 1; continue; }     // changed in between: once more from the start
      total = v.getUint16(0, true); let o = 5;
      for (let i = 0; i < r[4]; i++) {
        const n = r[o + 18]; if (n === undefined || o + 19 + n > r.length) bad('cut off');
        out.push({ id: v.getUint32(o, true), crc: v.getUint32(o + 4, true), taken: v.getUint32(o + 8, true), added: v.getUint32(o + 12, true), turns: r[o + 16] & 3, title: new TextDecoder().decode(r.subarray(o + 19, o + 19 + n)) });
        o += 19 + n;
      }
      if (o !== r.length || out.length > total || (!r[4] && out.length < total)) bad('incomplete');
    }
    if (!out.every(p => number(p.id)) || new Set(out.map(p => p.id)).size !== out.length) throw new BadAnswer('list of photos, their numbers');
    return out;
  }
  async read(id) {
    const f = new Uint8Array(FRAME_BYTES);
    for (let o = 0; o < FRAME_BYTES; o += 4096) { const n = Math.min(4096, FRAME_BYTES - o), r = await this.request(C.READ, bytes([id, 4], [o, 4], [n, 2])); need(r, n, 'photo'); f.set(r, o); }
    return f;
  }
  /** Ids are never used twice, so "no such photo" after a lost answer means that the deletion worked. */
  async remove(id) {
    for (let tries = 0; ; tries++) try { await this._do(C.DELETE, bytes([id, 4]), 5000); return; } catch (e) {
      if (tries && e instanceof FrameRefused && e.status === S.NOT_FOUND) return;
      if (!(e instanceof NoAnswer) || tries === 2) throw e;
    }
  }
  async reorder(ids) { await this._do(C.REORDER, bytes(...ids.map(i => [i, 4]))); }
  /** The frame begins a new list for that: up to 53 sectors to erase if one of them takes nothing any more, and the slowest flash needs 0.4 s for each (fw/test/board/test_promises.c slow_list: 23.7 s). */
  async clear() { await this.drop(); await this._do(C.CLEAR, bytes('ERASE-ALL-PHOTOS'), 40000); }
  async show(id) { await this._do(C.SHOW, bytes([0, 1], [id, 4])); }
  async showNext() { await this._do(C.SHOW, bytes([1, 1], [0, 4])); }
  async showInfo() { await this._do(C.SHOW, bytes([3, 1], [0, 4])); }
  async settings(s) { return this._json(await this.request(C.SETTINGS, bytes(Object.entries(s).map(([k, v]) => `${k}=${k === 'name' ? clipText(v, 31) : v}`).join('\n')))); }
  async resetSettings() { return this._json(await this.request(C.RESET_SETTINGS, bytes('RESET-SETTINGS'), 5000)); }
  /** Give the frame the computer's clock and the coming clock changes. Returns how many seconds the frame's own clock was off. */
  async setTime(now = new Date()) {
    const z = localTime(now), list = z.changes; if (!list.length) list.push({ at: 0, offset: z.offset });
    return need(await this.request(C.TIME, bytes([z.utc, 4], [z.offset & 0xFFFF, 2], ...list.flatMap(c => [[c.at, 4], [c.offset & 0xFFFF, 2]]))), 4, 'time').getInt32(0, true);
  }
}

/** Local time for the frame: minutes east of UTC now, and the clock changes that follow, at most eight (about four years). */
export function localTime(now = new Date(), offsetAt = d => -d.getTimezoneOffset()) {
  const t0 = Math.floor(now.getTime() / 1000), off = s => offsetAt(new Date(s * 1000)), offset = off(t0), changes = [];
  for (let d = 1, last = offset; d <= 4 * 366 && changes.length < 8; d++) {
    let hi = t0 + d * 86400, lo = hi - 86400; const next = off(hi); if (next === last) continue;
    while (hi - lo > 1) { const m = Math.floor((lo + hi) / 2); if (off(m) === last) lo = m; else hi = m; }
    changes.push({ at: hi, offset: last = next });
  }
  return { utc: t0, offset, changes };
}
