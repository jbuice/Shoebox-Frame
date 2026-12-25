// SPDX-License-Identifier: MIT
// Simulated frames for the browser tests: the chip's ROM loader (esptool protocol) on simulated flash, and our firmware's USB
// protocol. Several can be plugged in at once; each counts what was written to it.
import { createHash } from 'node:crypto';
import { inflateSync } from 'node:zlib';
import { FrameParser, buildFrame, crc32 } from '../../src/protocol.js';
import { CFG, S, SimFlash, SLOTS, USUAL, buildOf, entry, listOf, look, oldRecord, place, program, record, release, run, save, says, settingsRecord, start, stockImage, writeList } from './sim.mjs';
/** The time in which the frames live. It goes on while the computer sleeps, and nobody can set it. A test that has a clock of its own puts it in here (clock.mjs). */
export const world = { now: () => Date.now(), set: (run, ms) => setTimeout(run, ms), clear: t => clearTimeout(t) };
const le = (v, n) => Array.from({ length: n }, (_, i) => Math.floor(v / 256 ** i) & 255), txt = s => [...new TextEncoder().encode(s)];

/** What a version of our software says about itself: every field of it that the pages look at (fw/main/commands.c of that version). */
export const infoOf = (fw, mac) => { const v = release(fw); return { product: 'picpak-family', proto: 1, fw, build: '5171a7ed0', mac, width: 400, height: 300, frame_bytes: 30000, battery_mv: 3980, battery_pct: 80, battery_low: false, battery_locked: false, photos: 0, slots: 404, free: 404,
  shown: 0, pending: 0, busy: false, ...USUAL, next_change_s: 40000, safe_mode: false, crashes: 0, partition: 'ota_0', panel: { ever: true, ok: true }, sleep: { wakes: 0, ...(v > 1002 && { arm_fails: 0 }) },
  store: 'ok', erasing: 0, settings_ok: true, update: 'confirmed', replacing: false, damaged: 0, round: [0, 0], records: 1, ...(v > 1002 && { lost: false, foreign: 0, unreadable: 0, stuck: 0 }), ...(v > 1003 && { held: 0, other: 'shoebox', blocked: 0, settings_gen: 2 }), ...(v > 1004 && { settings_places: 3, again_s: -1 }) }; };

/** Our firmware as seen over USB. info: what it says differently, `fw` chooses the version it behaves like (1.5.0, 1.4.0, 1.3.0 or 1.2.0).
 *  lose(q, 'in' | 'out'): this request or its answer gets lost. slow(q): so many ms until the answer. twist(q, answer): another answer. then(q): something happens
 *  right after this request was answered. holds: a drawing goes on until finish(). wipes: so many slots are erased between two answers to INFO.
 *  noSave: a saving fails. 'kept': what was sent is in force all the same, 'lost': the old values are, and the frame says so (1.4); true: like 1.3, which knows nothing any more.
 *  held: until then (ms) nothing begins on the frame, see LOADER; letGo() ends that early. calm: until then nothing new begins, because somebody has asked in vain.
 *  other(): what the other half of the memory holds. saved(): the settings have changed.
 *  A photo with `dead` cannot be read, one with `headless` has lost its notes; `aside`: 1.3 has given up reading it. restart(): what only the running program knew is gone. */
export class FakeApp {
  constructor(mac, info = {}) {
    this.info = { ...infoOf(info.fw || '1.5.0', mac), ...info }; this.version = release(this.info.fw); this.room = 404; this.photos = []; this.id = 0; this.parser = new FrameParser(); this.log = [];
    this.lose = () => false; this.slow = () => 0; this.twist = (q, a) => a; this.then = () => {}; this.saved = () => {}; this.lost = 0; this.changes = 0; this.holds = false; this.wipes = 8; this.done = []; this.held = this.calm = 0; this.restart();
  }
  restart() { this.up = null; this.doubts = []; this.held = this.calm = 0; }
  letGo() { this.held = 0; }
  handle(bytes) {
    const out = []; this.wait = 0;
    for (const q of this.parser.feed(bytes)) {
      this.log.push(q.type); this.wait += this.slow(q); if (this.lose(q, 'in')) { this.lost++; continue; }
      const a = this.twist(q, this.answer(q)); this.then(q); if (this.lose(q, 'out')) { this.lost++; continue; } out.push(...buildFrame(q.type | 0x80, q.seq, Uint8Array.from(a)));
    }
    return out;
  }
  /** Only a completed drawing changes the screen, and only that ends "a deleted photo may still be on it". */
  draw(id) { Object.assign(this.info, { pending: id, busy: true }); if (!this.holds) this.finish(); }
  finish() { const i = this.info; if (!i.busy) return; Object.assign(i, { shown: i.pending, pending: 0, busy: false, replacing: false }); }
  /** `n` places are to be erased; `on`: one of them is on the screen. */
  _gone(n, on) { this.info.erasing += n; if (on) { this.info.replacing = true; this.draw(this.photos[0]?.id ?? 0xFFFFFFFD); } }
  /** What it says about itself now. What cannot be read cannot be counted. */
  says() {
    const f = this, i = f.info, now = { ...i, photos: f.photos.length, free: Math.max(0, f.room - f.photos.length) }, count = k => f.photos.filter(x => x[k]).length;
    now.damaged += count('headless'); if (i.unreadable !== undefined) now.unreadable += count('aside'); if (i.safe_mode) now.store = 'error';
    if (f.version > 1003) { now.held = Math.max(0, Math.ceil((f.held - world.now()) / 1000)); now.other = f.other?.() ?? i.other; if (!i.settings_ok) { for (const k of Object.keys(USUAL)) delete now[k]; now.settings_gen = 0; } }
    if (now.store !== 'error') { if (i.erasing) i.erasing = Math.max(0, i.erasing - f.wipes); return now; }
    for (const k of ['photos', 'slots', 'free', 'erasing', 'damaged', 'foreign', 'unreadable']) if (k in now) now[k] = 0; return now;
  }
  /** Is this upload stored? -> the photo, undefined, or null: cannot say. Like st_find_upload(): 1.3 knows the last eight by their numbers, whatever has become of their notes. Any other photo without
   *  notes may be the one, unless it was there before the running upload began. Older versions pass over it without a word. */
  find(t) {
    const f = this, v3 = f.version > 1002, same = y => y && t.every((x, i) => x === [y.tx, y.crc, y.added][i]), known = y => v3 && f.done.includes(y.id);
    return f.photos.find(y => same(y) && (known(y) || !y.headless)) || (v3 && f.photos.some(y => y.headless && !known(y) && !(same(f.up) && y.id < f.up.next)) ? null : undefined);
  }
  answer(q) {
    const f = this, i = f.info, p = q.payload, v = new DataView(p.buffer), no = (s, t) => [s, ...txt(t)], json = () => [0, ...txt(JSON.stringify(f.says()))], v3 = f.version > 1002, v4 = f.version > 1003;
    if (v4 && q.type === 0x61) {
      if (p.length !== 1 || p[0] > 60) return no(1, 'bad loader request'); f.held = 0; if (!p[0]) return [0]; if (i.update === 'trial') return no(7, 'still starting, try again in a few seconds');
      if (i.busy) { f.calm = world.now() + 10000; return no(7, 'picture change in progress'); } f.held = world.now() + 1000 * p[0]; f.up = null; return [0];
    }
    if (i.safe_mode && q.type !== 1) return no(8, 'safe mode: only info and reboot'); if (f.held > world.now() && ![1, 0x20, 0x21].includes(q.type)) return no(7, 'held for the loader');
    if ([0x12, 0x30, 0x31, 0x32, 0x50, 0x51, 0x52].includes(q.type)) f.changes++;
    if (i.update !== 'confirmed' && [0x10, 0x30, 0x31, 0x32, 0x50, 0x51, 0x52, ...(v3 ? [0x40] : [])].includes(q.type)) return no(7, 'still starting, try again in a few seconds');
    if (i.store === 'new' && [0x10, 0x12, 0x30, 0x31, 0x32].includes(q.type)) return no(7, 'still starting, try again in a few seconds');
    if (v3 && i.store === 'error' && q.type === 0x32) { Object.assign(i, { lost: false, store: 'ok', foreign: 0, erasing: 0 }); f.photos = []; f._gone(404, true); return [0]; }      // it starts over, whatever is there, also when it does not call its list lost. 1.2 refuses that
    if (f.half?.includes(q.type)) { f.half = f.half.filter(x => x !== q.type); f.answer(q); return no(6, 'flash error'); }      // the list has been taken in one of its two places
    if (i.store === 'error' && [0x10, 0x12, 0x20, 0x21, 0x30, 0x31, 0x32].includes(q.type)) return no(10, i.lost ? 'the list of photos is damaged' : 'photo memory cannot be read');
    switch (q.type) {
      case 1: return json();
      case 0x51: { const zone = [v.getInt16(4, true)]; for (let o = 6; o + 6 <= p.length; o += 6) if (v.getUint32(o, true)) zone.push(v.getUint32(o, true), v.getInt16(o + 4, true)); return f._save({ zone }, 'clock set, time zone not confirmed: it could not be saved') || [0, 0, 0, 0, 0]; }
      case 0x10: {
        if (f.photos.length >= f.room) return no(4, 'frame is full'); const n = 19 + p[18], t = [p.length > n ? v.getUint16(n, true) : 0, v.getUint32(4, true), v.getUint32(12, true)]; f.up = null;
        if (t[0] && f.doubts.includes(t.join()) && f.find(t) === null) return no(10, 'cannot say: a photo cannot be read');
        f.up = { data: new Uint8Array(30000), tx: t[0], crc: t[1], added: t[2], taken: v.getUint32(8, true), turns: p[16], title: [...p.subarray(19, n)], next: f.id + 1, got: 0 }; return [0]; }
      case 0x11: { const o = v.getUint32(0, true), u = f.up; if (!u) return no(7, 'no upload running'); if (o > u.got) return no(1, 'block out of place'); u.data.set(p.subarray(4), o); u.got = Math.max(u.got, o + p.length - 4); return [0, ...le(u.got, 4)]; }
      case 0x12: {
        const t = p.length && [v.getUint16(0, true), v.getUint32(2, true), v.getUint32(6, true)], u = f.up;
        if (t) {
          const x = f.find(t); f.doubts = f.doubts.filter(d => d !== t.join()).slice(-3); if (x) return [0, ...le(x.id, 4), ...le(x.crc, 4)];
          if (x === null) { f.doubts.push(t.join()); return no(10, 'cannot say: a photo cannot be read'); }
        }
        if (!u) return no(7, 'no upload running'); if (t ? t.join() !== [u.tx, u.crc, u.added].join() : u.tx) return no(7, 'another upload is running'); if (u.got < 30000) return no(7, 'upload incomplete');
        f.up = null; if (crc32(u.data) !== u.crc) return no(5, 'picture arrived damaged');
        if (f.photos.length >= f.room) return no(4, 'frame is full'); f.photos.push({ ...u, id: ++f.id }); f.done = [...f.done, f.id].slice(-8); return [0, ...le(f.id, 4), ...le(u.crc, 4)]; }
      case 0x13: f.up = null; return [0];
      case 0x20: { const s = v.getUint16(0, true), l = f.photos.slice(s, s + 40).map(x => (x.headless ? { id: x.id, crc: 0, taken: 0, added: 0, turns: 0, title: [] } : x)); return [0, ...le(f.photos.length, 2), ...le(s, 2), l.length, ...l.flatMap(x => [...le(x.id, 4), ...le(x.crc, 4), ...le(x.taken, 4), ...le(x.added, 4), x.turns, 0, x.title.length, ...x.title])]; }
      case 0x21: { const x = f.photos.find(y => y.id === v.getUint32(0, true)), o = v.getUint32(4, true); return !x ? no(3, 'no such photo') : x.dead ? no(6, 'flash error') : [0, ...x.data.subarray(o, o + v.getUint16(8, true))]; }
      case 0x30: { const id = v.getUint32(0, true), k = f.photos.findIndex(x => x.id === id); if (k < 0) return no(3, 'no such photo'); f.photos.splice(k, 1); f._gone(1, i.shown === id); return [0]; }
      case 0x31: f.photos = Array.from({ length: p.length / 4 }, (_, i) => f.photos.find(x => x.id === v.getUint32(4 * i, true))); return [0];
      case 0x32: { const n = f.photos.length + (i.foreign || 0), on = f.photos.some(x => x.id === i.shown); f.photos = []; if (i.foreign) i.foreign = 0; f._gone(n, on); return [0]; }
      case 0x40: { const k = f.photos.findIndex(x => x.id === i.shown); if (p[0] === 0 && !f.photos.some(x => x.id === v.getUint32(1, true))) return no(3, 'no such photo');
        f.draw(p[0] === 0 ? v.getUint32(1, true) : p[0] === 3 ? 0xFFFFFFFE : f.photos[(k + 1) % (f.photos.length || 1)]?.id ?? 0xFFFFFFFD); return [0]; }
      case 0x50: {
        if (!i.settings_ok) return v4 ? no(7, 'the settings cannot be read') : no(6, 'settings could not be saved');
        return f._save(Object.fromEntries(new TextDecoder().decode(p).split('\n').map(l => l.split('=')).map(([k, w]) => [k, k === 'name' ? w : +w])), 'not confirmed: the settings could not be saved') || json(); }
      case 0x52: return f._save({ ...USUAL, zone: i.zone || [0] }, 'not confirmed: the settings could not be saved', true) || json();
      default: return no(2, 'unknown command');
    }
  }
  /** Changes settings. -> the answer if that fails. Until 1.3 a failure meant that the frame did not know its settings any more; from 1.4 on it reads again what is in force. */
  _save(values, why, reset) {
    const f = this, i = f.info; if (f.noSave && f.version < 1004) { if (!reset) i.settings_ok = false; return [6, ...txt('settings could not be saved')]; }
    if (i.settings_ok || reset) if (f.noSave !== 'lost') { Object.assign(i, values, { settings_ok: true }); if (f.version > 1003) i.settings_gen = (i.settings_gen || 0) + 1; f.saved(); } if (f.noSave || !i.settings_ok) return [6, ...txt(why)];
  }
  addPhoto(fill = 0x55, more = {}) { const data = new Uint8Array(30000).fill(fill); this.photos.push({ id: ++this.id, data, crc: crc32(data), taken: 0, added: 1700000000 + this.id, turns: 0, title: txt('photo ' + this.id), ...more }); }
}

const SET = 0x60008090, TIME = 0x60008094, FEED = 0x600080A4, LOCK = 0x600080A8;
/** The watchdog of the chip that runs on its slow clock (RWDT): a lock, the time in ticks that the chip multiplies as its fuses say, and what its first stage does (rtc_cntl_reg.h and rwdt_ll.h of ESP-IDF for the C3). A reset over
 *  USB does not touch it, and it goes on until its time is over, whatever runs then. speed: so much faster than a real one does it run. clock: which slow clock there is (that register says much more, as ESP-IDF leaves it); delay: what the fuses say. takes(at, value): what a register makes of what is written to it.
 *  Its time goes by itself, until a test takes it into its hands: still(). From then on it only goes on in pass(ms). So a job takes no time for it, however busy the computer is that these tests run on. */
class Watchdog {
  speed = 1; clock = 0; delay = 0; takes = (at, value) => value; fed = -Infinity;
  constructor(bites) { this.bites = bites; this.reset(); }
  reset() { this.set = 0x13214; this.time = 200000; this.key = 0x50D83AA1; this.count(); }
  /** After so many seconds without food it restarts the system and the RTC part; 0: it does not. */
  get seconds() { return this.set >>> 31 && (this.set >>> 28 & 7) === 4 ? this.time * 2 ** (1 + this.delay) / [136000, 32768, 68359][this.clock] : 0; }
  get now() { return this.own ?? world.now(); }
  still() { this.own = this.now; this.count(); }
  async pass(ms) { const step = this.own ? 5 : ms; for (let t = 0; t < ms; t += step) { await new Promise(r => setTimeout(r, step)); if (this.own) { this.own += step; if (this.left <= 0) this.bite(); } } }
  /** So many ms until it bites, if nobody feeds it. */
  get left() { return this.seconds ? this.fed + this.seconds * 1000 / this.speed - this.now : Infinity; }
  bite() { this.reset(); this.bites(); }
  count() { world.clear(this.timer); if (this.seconds && !this.own) { this.timer = world.set(() => this.bite(), Math.max(0, this.left)); this.timer.unref?.(); } }
  feed() { this.fed = this.now; this.count(); }
  /** What a program does that knows it: version 1.4. */
  arm(seconds) { this.time = seconds * [136000, 32768, 68359][this.clock] / 2 ** (1 + this.delay); this.set = 0xC007E800; this.feed(); }
  write(at, value) {
    if (at === LOCK) this.key = value; else if (this.key !== 0x50D83AA1) return; else if (at === FEED) { if (value >>> 31) this.feed(); } else { this[at === SET ? 'set' : 'time'] = this.takes(at, value) >>> 0; this.count(); }
  }
  read(at) { return { [SET]: this.set, [TIME]: this.time, [LOCK]: this.key, 0x60008070: this.clock * 2 ** 30 + 0xC93218, 0x60008834: this.delay << 16 }[at]; }
}

/** What the loader in the chip prints with a reset over USB, before anything else (docs/evidence/recovery-stock-boot.txt; the one of the loader as esptool-js looks for it, _connectAttempt in esploader.js). */
const ROM = loader => `ESP-ROM:esp32c3-api1-20210207\r\nBuild:Feb  7 2021\r\nrst:0x15 (USB_UART_CHIP_RESET),boot:${loader ? '0x5 (DOWNLOAD(USB/UART0/1))\r\nwaiting for download' : '0xd (SPI_FAST_FLASH_BOOT)'}\r\n`;

/** A whole frame on a USB port. `says`: what its program answers differently after the next start; `after(app)`: what else is different then. Photos survive a new version, and what our programs keep in the memory is
 *  really there: their settings, the generation of the list. So an update of 1.4 finds what its note says, or goes back.
 *  image: its flash; without one it is just the app. chip: 'c3' or something else. build: what its program says, if not the truth. pin: what the loader has made of the panel's reset line, see quiet.
 *  dog: its watchdog. bitten: so often that one has ended a stay in the loader.
 *  strapped: its button was held when it got its power, so it is in its loader, and a reset over USB leads there again: only a reset of the whole chip looks at the button once more. finger: it is held down right now.
 *  tells(text): the port hears what the loader in the chip prints with a reset over USB. restarted(): the whole chip was reset, so its USB is gone for a moment.
 *  Its loader refuses what the real one does, as far as anybody has written that down: an erase that does not begin at a sector, and data whose length is no multiple of four (ESP-IDF v5.5.7 has the code of an older chip of the family,
 *  components/esp_rom/patches/esp_rom_spiflash.c, lines 647 and 186). And it does not answer a packet in which 0xDB is followed by anything but 0xDC or 0xDD. */
export class SimFrame {
  constructor(mac, image, { chip = 'c3', app } = {}) {
    this.mac = mac; this.chip = chip; this.flash = image && (image instanceof SimFlash ? image : new SimFlash(image)); this.app = app || null; this.loader = false; this.slip = []; this.regWrites = 0; this.boots = 0; this.bitten = 0; this.lines = { dtr: true, rts: true }; this.regs = {};
    this.dog = new Watchdog(() => { if (!this.loader && !this.starts) { this.guard(); return; } this.bitten++; this.job = null; this.starts = false; if ((this.strapped = !!this.finger)) { this.loader = true; this.regs = {}; this.slip = []; } else this.boot(); this.restarted?.(); });
    if (!this.app && image) this.boot();
  }
  /** What every start makes of it: the loader in the flash sets it for 9 s, that of the original software, too (ESP-IDF, bootloader_init.c), and it is switched off before a program begins (startup_funcs.c). From 1.4 on ours has it running as
   *  long as it is awake. */
  guard() { if (this.app?.version > 1003) this.dog.arm(720); else { this.dog.set = 0; this.dog.count(); } }
  boot() {
    this.boots++; this.loader = this.strapped = false; this.regs = {}; const was = this.app, f = this.flash.b, open = this.says?.update === 'trial';      // it has not decided yet, and its record says so
    const p = this.running = open ? start(this.flash) : run(this.flash, this.mac); if (p?.project !== 'picpak_family') { this.app = null; this.guard(); return; }            // the original does not talk
    const now = open ? { records: listOf(f), settings: USUAL, settings_gen: 1 } : says(this.flash, this.mac), v = release(p.version), app = this.app = new FakeApp(this.mac, { fw: v ? p.version.replace(/ .*/, '') : '1.3.0', build: this.build || buildOf(f, p.slot), partition: 'ota_' + p.slot,
      records: now.records, ...(now.settings ? { ...now.settings, ...(v > 1003 && { settings_gen: now.settings_gen }) } : { settings_ok: false }), ...(now.lost && { store: 'error', lost: true }), ...(now.safe && { safe_mode: true, update: 'unknown' }), ...this.says });
    app.other = () => says(this.flash, this.mac)?.other ?? 'unknown'; app.saved = () => this.keep(); this.guard(); if (was && !now.lost) Object.assign(app, { photos: was.photos, id: was.id, done: was.done }); this.after?.(app);
  }
  /** The settings of the program that runs, into the memory: as its version does it. */
  keep() { const i = this.app.info, gen = save(this.flash.b, i.fw, { settings: Object.fromEntries(Object.keys(USUAL).map(k => [k, i[k]])) }); if (this.app.version > 1003) i.settings_gen = gen; }
  /** Is the panel held in its reset? By the pin: plain output, low, connected. */
  get quiet() { const r = this.regs, bit = 1 << 10; return r[0x6000457C] === 128 && (r[0x6000902C] >> 12 & 7) === 1 && !!(r.enable & bit) && !(r.out & bit); }
  /** The manual of the chip, tables 30.3-2 and 30.4: without RTS, DTR says whether the loader is wanted; RTS alone is a reset, into the loader if that was wanted; otherwise the program starts when RTS ends. */
  signals({ dtr, rts }) {
    const l = this.lines, was = l.rts && !l.dtr; l.dtr = dtr ?? l.dtr; l.rts = rts ?? l.rts; const reset = l.rts && !l.dtr; if (!l.rts) this.wantLoader = l.dtr;
    if (reset && !was) { if (this.wantLoader || this.strapped) { if (!this.loader) this.guard(); this.loader = true; this.slip = []; this.tells?.(ROM(true)); } else this.starts = true; } else if (!l.rts && this.starts) { this.starts = false; if (this.flash) { this.boot(); this.tells?.(ROM(false)); } }
  }
  handle(bytes) {
    if (!this.loader) return this.app ? this.app.handle(Uint8Array.from(bytes)) : [];
    const out = [];
    for (const b of bytes) {
      if (b === 0xC0) { const s = this.slip.splice(0), p = []; for (let i = 0; i < s.length; i++) p.push(s[i] === 0xDB ? { 0xDC: 0xC0, 0xDD: 0xDB }[s[++i]] : s[i]); if (s.length && !p.includes(undefined)) out.push(...this.command(Buffer.from(p))); }
      else this.slip.push(b);
    }
    return out;
  }
  command(p) {
    if (p.length < 8 || p[0] !== 0) return []; const op = p[1], d = p.subarray(8), u = i => d.readUInt32LE(4 * i), f = this.flash;
    const reply = (data = [], value = 0, error = 0) => { const r = [1, op, ...le(data.length + 4, 2), ...le(value, 4), ...data, error && 1, error, 0, 0], o = [0xC0]; for (const b of r) b === 0xC0 ? o.push(0xDB, 0xDC) : b === 0xDB ? o.push(0xDB, 0xDD) : o.push(b); o.push(0xC0); return o; };
    switch (op) {
      case 0x08: return Array.from({ length: 8 }, () => reply()).flat();
      case 0x0A: return reply([], this.register(u(0)));
      case 0x09: {
        const [at, value, mask] = [u(0), u(1), u(2)], r = this.regs; if (at >= 0x60002000 && at < 0x60003000) return reply();   // the memory controller: needed to ask for the chip's size
        if ([SET, TIME, FEED, LOCK].includes(at)) this.dog.write(at, value); else if (at === 0x6000400C) r.out = (r.out ?? 0xFFFFFFFF) & ~value; else if (at === 0x60004024) r.enable = (r.enable ?? 0) | value; else if (at === 0x6000457C || at === 0x6000902C) r[at] = value; else this.regWrites++;
        if (mask !== 0xFFFFFFFF && at !== 0x600080F4) throw new Error('register written in part: ' + at.toString(16)); return reply(); }
      case 0x14: return reply([0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, ...le(this.chip === 'c3' ? 5 : 9, 4), 0, 0, 0, 0]);
      case 0x0D: case 0x0B: return reply();
      case 0x13: return reply(txt(createHash('md5').update(f.b.subarray(u(0), u(0) + u(1))).digest('hex')));
      case 0x0E: { const o = Buffer.alloc(64); f.b.copy(o, 0, u(0), u(0) + u(1)); return reply([...o]); }
      case 0x10: this.job = u(3) % S ? null : { size: u(0), at: u(3), parts: [], left: u(1) }; return reply([], 0, this.job ? 0 : 6);
      case 0x11: { const j = this.job; if (!j) return reply([], 0, 6); j.parts.push(d.subarray(16, 16 + u(0))); if (j.parts.length === j.left) { const data = inflateSync(Buffer.concat(j.parts)); if (data.length % 4) { this.job = null; return reply([], 0, 6); } this.written = (this.written || []).concat([[j.at, data.length]]); try { f.write(j.at, data); } catch { return []; } } return reply(); }
      default: return reply();
    }
  }
  register(a) {
    const m = Buffer.from(this.mac.replace(/:/g, ''), 'hex');
    if (a === 0x40001000) return this.chip === 'c3' ? 0x1B31506F : 0x9;
    if (a === 0x60008844) return m.readUInt32BE(2); if (a === 0x60008848) return m.readUInt16BE(0);
    if (a === 0x60002058) return 0x001920C2;                   // the memory chip of the real frame
    const dog = this.dog.read(a); if (dog !== undefined) return dog >>> 0;
    const r = this.regs; if (a === 0x6000902C) return r[a] ?? 0x0A00; if (a === 0x6000457C) return r[a] ?? 0x80; if (a === 0x60004020) return r.enable ?? 0; if (a === 0x60004004) return r.out ?? 0; if (a === 0x6000403C) return this.quiet && !this.stuckPin ? 0 : 1 << 10;
    return 0;
  }
  get touched() { return !!this.written?.length; }
}

/** A Web Serial port for Node.js with a simulated frame at it. unplug(), plug(frame): the cable. pace(frame): ms to wait after bytes from the computer, for tests that need time to pass.
 *  silent: nothing comes back for what was written last, and nothing will. Opening raises both lines of the port at once, and closing or unplugging drops them: that restarts nothing, but it ends a reset that was begun. */
export class SimPort extends EventTarget {
  constructor(frame) { super(); this.frame = frame; this.readable = this.writable = null; }
  getInfo() { return { usbVendorId: 0x303A, usbProductId: 0x1001 }; }
  /** Something from the chip arrives. If nobody reads any more, because the page is just closing the port, it is lost. */
  says(bytes, ctl = this.ctl) { try { ctl.enqueue(bytes); } catch { /* closed */ } }
  async open() {
    if (!this.frame) throw new DOMException('Failed to open serial port.', 'NetworkError'); if (this.readable) throw new DOMException('The port is already open.', 'InvalidStateError');
    this.readable = new ReadableStream({ start: c => { this.ctl = c; } }); this.frame.tells = text => { if (this.readable) this.says(new TextEncoder().encode(text)); }; this.frame.signals({ dtr: true, rts: true }); const mine = this.writable = new WritableStream({ write: async b => {
      const f = this.frame; if (!f || this.writable !== mine) throw new DOMException('The device has been lost.', 'NetworkError'); const out = f.handle(b), { boots } = f, ms = (this.pace?.(f) ?? 0) + (!f.loader && f.app?.wait || 0);
      this.silent = !out.length; if (ms) await f.dog.pass(ms); if (out.length && boots === f.boots && this.writable === mine) this.says(Uint8Array.from(out)); } });
  }
  async close() { if (this.readable) this.frame?.signals({ dtr: false, rts: false }); this.readable = this.writable = null; }
  async setSignals(s) { if (!this.frame) throw new DOMException('gone', 'NetworkError'); if (!this.writable) throw new DOMException('The port is closed.', 'InvalidStateError'); this.frame.signals({ dtr: s.dataTerminalReady, rts: s.requestToSend }); }
  unplug() { const c = this.ctl; if (this.readable) this.frame?.signals({ dtr: false, rts: false }); this.frame = null; this.readable = this.writable = null; try { c.error(new DOMException('The device has been lost.', 'NetworkError')); } catch { /* closed */ } }
  plug(frame) { this.frame = frame; }
}

/** The next new version on this frame says these things while it is on trial, for so many ms. Then it gives itself up, and the one from before starts again */
export function givesUp(f, says, ms) {
  const { boot } = f; f.boot = function () { const first = [0, 1].some(s => look(this.flash.b, s).state === 0); this.says = first ? { update: 'trial', ...says } : undefined; boot.call(this); if (first) setTimeout(() => { this.boot(); this.restarted?.(); }, ms); };
}
/** The flash of a frame that has our software already, in the second half, beside its original one. both: also in the first half, so the original is gone. */
export function ourImage(mac, { fw = '1.5.0', both = false } = {}) {
  const b = stockImage({ mac }); b.fill(0xFF, SLOTS[1], SLOTS[1] + 0x180000); program('picpak_family', fw, 40000, 3).copy(b, SLOTS[1]); record(4, 2).copy(b, 0x4A000); if (both) { b.fill(0xFF, SLOTS[0], SLOTS[0] + 0x180000); program('picpak_family', '1.2.0', 38000, 4).copy(b, SLOTS[0]); }
  writeList(b, 1); const v = release(fw); if (v > 1003) for (let k = 0; k < 3; k++) (v > 1004 ? place(k, entry(1, 1), entry(2, 2)) : settingsRecord(2, 2)).copy(b, CFG + k * S); else oldRecord(1, USUAL, { version: fw }).copy(b, CFG + S); return b;
}
/** The note that an installation writes: from which copy the frame can get its original software back. In the words of version 1.3.0, which has written it on the frames that are out there. */
export function receipt(mac, copy) {
  const t = Buffer.from(JSON.stringify({ mac, sha256: createHash('sha256').update(copy).digest('hex'), size: 0x1000000, original: 'V9.9.0', installed: '1.3.0', at: 1766000000 })), s = Buffer.alloc(S, 0xFF);
  s.write('PPR1'); s.writeUInt32LE(t.length, 4); s.writeUInt32LE(crc32(t), 8); t.copy(s, 12); return s;
}
/** A frame on which our software was installed after this copy of the original one was made, and with so many photos: going back is possible with the copy. more: see ourImage */
export function installed(mac, copy, photos = 0, more) { const f = new SimFrame(mac, ourImage(mac, more)); receipt(mac, copy).copy(f.flash.b, 0x4F000); for (let i = 1; i <= photos; i++) f.app.addPhoto(i); return f; }

/** Puts the frames on the page's navigator.serial. Returns control over plugging and choosing. */
export async function plugIn(page, frames, { granted = [], present = frames.map((_, i) => i) } = {}) {
  const push = async (i, out) => { if (out.length) await page.evaluate(([i, s]) => window.__rx(i, s), [i, Buffer.from(out).toString('base64')]).catch(() => {}); };
  frames.forEach((f, i) => { f.tells = text => push(i, text); f.restarted = () => { page.evaluate(i => window.__blink(i), i).catch(() => {}); }; });
  await page.exposeFunction('__tx', async (i, s) => { const f = frames[i], out = f.handle(Buffer.from(s, 'base64')), ms = !f.loader && f.app?.wait; if (ms) await new Promise(r => setTimeout(r, ms)); await push(i, out); }); await page.exposeFunction('__sig', (i, s, ms) => { frames[i].signals(s, ms); });
  await page.addInitScript(([n, granted, present]) => {
    const enc = b => { let s = ''; for (let i = 0; i < b.length; i += 8192) s += String.fromCharCode(...b.subarray(i, i + 8192)); return btoa(s); }, dec = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));
    const came = [], ctl = [], here = new Set(present), ok = new Set(granted), serial = new EventTarget();
    const ports = Array.from({ length: n }, (_, i) => { const p = Object.assign(new EventTarget(), { readable: null, writable: null, getInfo: () => ({ usbVendorId: 0x303A, usbProductId: 0x1001 }),
      async open() { if (!here.has(i)) throw new DOMException('Failed to open serial port.', 'NetworkError'); if (p.readable) throw new DOMException('The port is already open.', 'InvalidStateError'); p.readable = new ReadableStream({ start(c) { ctl[i] = c; } });
        const mine = p.writable = new WritableStream({ write: b => { if (p.writable !== mine) throw new DOMException('The device has been lost.', 'NetworkError'); return __tx(i, enc(b)); } }); },      // what still waits when the cable is pulled is lost
      async close() { if (p.readable?.locked || p.writable?.locked) throw new TypeError('Cannot close a locked port'); p.readable = p.writable = null; },
      async setSignals(s) { window.__signals = true; if (!here.has(i)) throw new DOMException('gone', 'NetworkError'); if (!p.writable) throw new DOMException('The port is closed.', 'InvalidStateError'); await __sig(i, { dtr: s.dataTerminalReady, rts: s.requestToSend }, performance.now() - (came[i] || 0)); } }); return p; });
    window.__rx = (i, s) => { try { ctl[i].enqueue(dec(s)); } catch { /* closed */ } }; window.__pick = 0;
    const blinks = []; window.__blink = i => { if (!here.has(i)) return; __unplug(i); blinks[i] = setTimeout(() => __plug(i), 100); };      // the whole chip was reset, and its USB with it
    window.__unplug = i => { clearTimeout(blinks[i]); here.delete(i); const p = ports[i], c = ctl[i]; if (p.readable) { p.readable = p.writable = null; try { c.error(new DOMException('The device has been lost.', 'NetworkError')); } catch { /* closed */ } } const e = new Event('disconnect'); Object.defineProperty(e, 'target', { value: p }); serial.dispatchEvent(e); };
    window.__plug = i => { clearTimeout(blinks[i]); here.add(i); came[i] = performance.now(); if (ok.has(i)) { const e = new Event('connect'); Object.defineProperty(e, 'target', { value: ports[i] }); serial.dispatchEvent(e); } };
    serial.getPorts = async () => ports.filter((_, i) => ok.has(i) && here.has(i)); serial.requestPort = async () => { const i = window.__pick; if (!here.has(i)) throw new DOMException('No port selected by the user.', 'NotFoundError'); ok.add(i); return ports[i]; };
    Object.defineProperty(navigator, 'serial', { value: serial });
  }, [frames.length, granted, present]);
  return { unplug: i => page.evaluate(i => window.__unplug(i), i), plug: i => page.evaluate(i => window.__plug(i), i), pick: i => page.evaluate(i => { window.__pick = i; }, i) };
}
