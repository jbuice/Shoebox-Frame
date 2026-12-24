// SPDX-License-Identifier: MIT
// Updating a frame over USB with Espressif's esptool-js (Apache-2.0). This class is all that the photo page can do. Everything else is in installer.js, and only the installer has that.
//
// Safety rules, enforced here and nowhere bypassed (what must always hold: docs/DESIGN.md, sections 1, 7 and 9):
//  * a program works if it has just said so itself, over USB, held for its loader (approach.js): this frame, this half of the memory, this build, confirmed, not in safe mode. The records
//    of the loader prove nothing. Without that nothing is written;
//  * that program is not touched. The new one goes into the other half, and its very first sector is written last, after its note and its start record: until then nothing can start in
//    that half. So a start record is only ever changed while its half is empty, and it does not matter what a power cut leaves of it;
//  * the other half is only written to if a program of ours is there, positively, or if an installer has given it up for one. The original software is never that;
//  * nothing but a program of ours, its note and its start record is ever written by this class;
//  * the original loader (0x0) and partition table (0x8000) are never written, by no job at all, and there is no way to erase the whole chip;
//  * each job may only write the areas it names, nothing at or above 16 MiB, and asks the chip for its address (MAC) again on the same connection before every single write;
//  * every write is checked with an MD5 sum calculated by the chip itself, and in the end the loader has to choose, by its own rules, what was meant;
//  * a frame is only taken into its loader while it is held, or after a person has said that its picture stands still. There the panel is held in its reset at once;
//  * no frame stays in its loader for good, whatever is on it: 12 minutes after it has heard from here for the last time it starts by itself;
//  * the ROM loader is used, not the faster "stub", which is known to corrupt large transfers on this flash.
import { ESPLoader } from 'esptool-js/lib/esploader.js';
import { Transport } from 'esptool-js/lib/webserial.js';
import { UsbJtagSerialReset } from 'esptool-js/lib/reset.js';
import { ESPError } from 'esptool-js/lib/types/error.js';
import { md5 } from './md5.js';
import { HOLDS, Stop } from './protocol.js';
import { NOTE, isNote, makeNote, oldSettings, settingsIn } from './note.js';
import { FLASH_LIMIT, SECTOR, TABLE, TABLE_LEN, OTADATA, CFG, CFG_SIZE, SLOTS, SLOT_SIZE, OUR_PROJECT, STOCK_PROJECT, NEW, PENDING, VALID, LAST, blank, isBlank, knownLayout, imageInfo, nameOf, otaRecord, otaRecords, otaSectors, chosen } from './stock.js';

const M = 1 << 20, sleep = ms => new Promise(r => setTimeout(r, ms));
const failed = () => new Stop('write', 'The check after writing failed.', 'Please try again.');
export const WAIT = 'Let the frame start, wait a minute, then try again.', PAGE = 'the installer page can bring the original software back';
/** The watchdog in the chip that runs on a slow clock of its own (RWDT). Registers and bits as in ESP-IDF v5.5.7 for the ESP32-C3 (rtc_cntl_reg.h, rwdt_ll.h, wdt_hal_iram.c): on, and its first stage resets the system and the RTC part. After that it is off again. */
const DOG = { set: 0x60008090, time: 0x60008094, feed: 0x600080A4, lock: 0x600080A8, clock: 0x60008070, fuses: 0x60008834 }, KEY = 0x50D83AA1, ON = 0xC007EA00, FEED = 0x80000000;

/** esptool-js looks for new data with 1 ms timers, which browsers slow down to 4 ms, or to a second and more when the
 *  window is in the background. This version is woken by the data itself. */
class EventTransport extends Transport {
  get buffer() { return this._buf; }
  set buffer(b) { this._buf = b; if (b.length && this._wake) { const w = this._wake; this._wake = null; w(); } }
  _data(ms) {
    if (this._buf.length) return Promise.resolve(true);
    return new Promise(resolve => { const t = setTimeout(() => { this._wake = null; resolve(false); }, ms); this._wake = () => { clearTimeout(t); resolve(true); }; });
  }
  /** The library keeps its hold on the port when a write fails, and then waits for itself forever. */
  async write(data) {
    if (!this.device.writable) throw new ESPError('The frame was disconnected.'); const w = this.device.writable.getWriter();
    try { await w.write(this.slipWriter(data)); } finally { w.releaseLock(); }
  }
  /** RTS without DTR starts the chip again; Flasher.open() has said before that it is to stay in its loader then. */
  async setRTS(on) { await super.setRTS(on); if (on && !this._DTR_state) this.restarted?.(); }
  /** Never waits longer than two seconds, whatever state the port is in. */
  async disconnect() {
    const d = this.device; try { await Promise.race([this.reader?.cancel(), sleep(1000)]); } catch { /* gone */ }
    for (let i = 0; i < 20 && (d.readable?.locked || d.writable?.locked); i++) await sleep(50);
    try { await d.close(); } finally { this.reader = undefined; }
  }
  /** One SLIP packet. */
  async read(timeout) {
    const out = []; let open = false, esc = false;
    for (;;) {
      if (!await this._data(timeout)) throw new ESPError('The frame does not answer.');
      const b = this._buf; let i = 0;
      for (; i < b.length; i++) {
        const c = b[i];
        if (!open) { if (c === 0xC0) open = true; continue; }                     // skip log text in front of a packet
        if (esc) { out.push(c === 0xDC ? 0xC0 : c === 0xDD ? 0xDB : c); esc = false; }
        else if (c === 0xDB) esc = true;
        else if (c === 0xC0) { if (out.length) { i++; break; } }                  // two in a row: end and start
        else out.push(c);
        if (out.length > 65536) throw new ESPError('Unexpected data from the frame.');
      }
      const done = open && i > 0 && b[i - 1] === 0xC0 && out.length && !esc;
      this._buf = b.slice(i);
      if (done) return Uint8Array.from(out);
    }
  }
}

/** Can a frame that says this about itself be updated? Throws a Stop if not. A page can ask this before it takes the frame into its loader. */
export function mayUpdate(r) {
  if (!r) throw new Stop('silent', 'The frame has not said whether its program works.', WAIT);
  if (r.safe) throw new Stop('safe-mode', 'The frame has stopped its normal work after several crashes.', `Unplug it, plug it in again, press its button once and wait a minute. If that changes nothing, ${PAGE}.`);
  if (!r.confirmed) throw new Stop('trial', 'The last update of this frame has not finished yet.', WAIT);
  if (r.store === 'new' || (r.store === 'ok' && !r.records)) throw new Stop('store', 'This frame has not begun its list of photos yet.', 'Let it start and send it a photo, then try again.');
  if (r.store !== 'ok') throw new Stop('store', 'The frame cannot read its list of photos at the moment, and an update must not go on without it.', 'Connect the frame on the photo page: it says what helps.');
  if (!r.settings) throw new Stop('settings', 'The frame does not know its settings at the moment, and an update must not go on without them.', 'Connect the frame on the photo page and choose the settings once more, then try again.');
}

export class Flasher {
  mac = ''; seen = ''; changed = false; waiting = false; running = null; zones = []; whole = []; asks = 0;
  /** So many seconds without a word from here, and the frame leaves its loader by itself; so often (ms) it is told that somebody is still there; and so long (ms) it takes before it is looked for something once more. */
  limit = 720; pulse = 30000; pause = 3000;
  /** port: a Web Serial port, closed. pkg: { manifest, files: { name: Uint8Array } }, the program that the page brings along. met(mac), if set, is called as soon as it is known which
   *  frame waits in its loader now: the cable may come out any moment. */
  constructor(port, pkg, log = () => {}) { Object.assign(this, { port, pkg, log }); }

  /** Takes the frame into the loader in its chip, or finds it there. -> { mac }
   *  expect: the address of the frame that was chosen before. Any other one is let go, untouched.
   *  running: what hold() has brought (approach.js). The frame is restarted at once, while it is still held.
   *  still: a person has said that the picture on the frame stands still. Only then may one that says nothing be restarted.
   *  Without these two it is only asked whether it waits in its loader already, for example because somebody has held its button. No line is touched for that.
   *  When this fails the port is closed again, and the frame has been told to start (if not: e.waiting). */
  async open({ expect, running = null, still = false } = {}) {
    try { await this._enter(expect, running, still); return { mac: this.mac }; } catch (e) { const s = this._told(e); await this.finish(); s.waiting = this.waiting; throw s; }
  }
  async _enter(expect, running, still) {
    if (running && !(Date.now() < running.until)) throw new Stop('busy', 'This took too long, and the frame has gone on with its own work.', 'Please try again.');
    const t = this.transport = new EventTransport(this.port, false), l = this.loader = new ESPLoader({ transport: t, baudrate: 115200, romBaudrate: 115200, terminal: { clean() {}, writeLine: s => this.log(s), write: s => this.log(s) } });
    try { await t.connect(115200); } catch (e) { this.transport = null; throw new Stop('in-use', 'The frame cannot be opened.', 'Another window or program is using it: close that. Or plug the frame in again.', { cause: e }); }
    t.readLoop(); t.restarted = () => { this.waiting = true; if (running) this.met?.(this.seen = running.mac); };
    let there = !running && await l._connectAttempt('no_reset', null) === 'success';
    // Each further try comes within a second: too early for a program that has started instead to begin a drawing
    for (let i = 0; i < 3 && !there && (running || still); i++) there = await l._connectAttempt('default_reset', new UsbJtagSerialReset(t)) === 'success';
    if (!there) throw new Stop('silent', 'The frame does not answer.', 'Unplug it, plug it in again and press its button once.');
    this.waiting = true; l.applyDetectedChip(await l.identifyChip());
    const other = why => { throw new Stop('not-a-frame', `This is not a PICPAK frame (${why}).`, 'Unplug it, and connect the frame.'); };
    if (l.chip.CHIP_NAME !== 'ESP32-C3') other(l.chip.CHIP_NAME);
    // From here on it starts by itself if nobody comes back to it, whatever is on it and whatever goes wrong next. Only if the cable comes out in the first tenths of a second after the reset, before the chip has said anything, it waits until it is plugged in again and told to start, or until its battery is empty: its button does nothing there
    const mac = this.seen = await this.readMac(); this.met?.(mac); await this._leash(); if ([expect, running?.mac].some(m => m && m !== mac)) throw new Stop('wrong-frame', `This is another frame (${mac}) than the one chosen before (${expect || running.mac}).`, 'Unplug it, and connect the right one.');
    l.FLASH_WRITE_SIZE = l.chip.FLASH_WRITE_SIZE;   // 1 KiB blocks for the ROM loader
    await l.flashSpiAttach(0); const size = await l.readFlashId() >>> 16 & 0xFF; if (size < 24 || size > 26) other('its memory is too small');
    await this._size(); this.layout = await this.find(async () => knownLayout(await this.read(TABLE, TABLE_LEN))); if (this.layout) await this._quiet();
    this.mac = mac; this.running = running;         // from here on it is known to be the right device
  }
  /** The loader in the chip has to know how large the memory is. */
  _size() { const p = new Uint8Array(24); [0, FLASH_LIMIT, 65536, SECTOR, 256, 0xFFFF].forEach((n, i) => new DataView(p.buffer).setUint32(4 * i, n, true)); return this.loader.checkCommand('set flash size', 0x0B, p); }
  async readMac() { return (await this.loader.chip.readMac(this.loader)).toUpperCase(); }
  /** Holds the panel in its reset, by the pin (GPIO10, RST in fw/main/board.h), until the frame starts again. Whatever a program had begun to draw, nothing drives the picture any more.
   *  For a frame with the original software this is the only protection there is: that one cannot be asked. First the level, then the way to the pin, then the pin itself. */
  async _quiet() {
    const l = this.loader, OUT = 0x60004004, OUT_CLEAR = 0x6000400C, ENABLE = 0x60004020, ENABLE_SET = 0x60004024, IN = 0x6000403C, MATRIX = 0x6000457C, MUX = 0x6000902C, pin = 1 << 10, reg = async a => await l.readReg(a) >>> 0;
    const held = await this._twice(async () => {
      const mux = (await reg(MUX) & ~(7 << 12) | 1 << 12 | 1 << 9) >>> 0;      // plain input and output, and the input switched on, to see what the pin really does
      await l.writeReg(OUT_CLEAR, pin); await l.writeReg(MATRIX, 128); await l.writeReg(MUX, mux); await l.writeReg(ENABLE_SET, pin);
      return await reg(MATRIX) === 128 && await reg(MUX) === mux && !!(await reg(ENABLE) & pin) && !(await reg(OUT) & pin) && !(await reg(IN) & pin);
    });
    this.log(held ? 'The panel is held in its reset.' : 'The panel could not be held in its reset. Going on.');
  }

  /** An answer can get lost, and then nobody knows whether the chip has done what it was told. So all of it is done once more. -> what came out, or undefined: it failed twice */
  async _twice(run) { for (let i = 0; i < 2; i++) try { return await run(); } catch (e) { this.log(e.message); } }

  /** A reset over USB does not touch the watchdog of the chip (esptool: esp32c3.py, disable_watchdogs). One that the program had running, as version 1.4 does, would restart the frame in the middle of a job. So it is set anew,
   *  whatever was there before, and put to use: as long as this page holds the frame it is fed, with everything that is read, summed or written, and by a timer while the frame only waits for somebody. When the page is closed,
   *  the cable comes out or the computer goes to sleep, nobody feeds it any more, and after 12 minutes the frame starts by itself. Nothing else would ever end that stay, and the battery would pay for it. */
  async _leash() {
    const on = await this._on(); this.log(on ? `If nobody asks it anything for ${this.limit} seconds, the frame starts by itself.` : await this._off() ? 'The watchdog of the chip could not be set. It is off. Going on.' : 'Nobody can say what the watchdog of the chip does. Going on.');
    // Whatever has come out of this, it is fed as long as this page holds the frame. After an error it may run all the same, this one or the one of the program. Feeding one that is off does no harm
    this.fed = on ? Date.now() : 0; this.dog = on; this.pulse = Math.min(this.pulse, this.limit * 250);
    this.timer = setInterval(() => { if (this.waiting && !this.asks && !this.feeding) this.feeding = this._feed().finally(() => { this.feeding = null; }); }, this.pulse); this.timer.unref?.();
  }
  /** Its registers have a lock of their own. */
  async _dog(...writes) { for (const [at, value] of [[DOG.lock, KEY], ...writes, [DOG.lock, 0]]) await this.loader.writeReg(at, value); }
  /** Sets it anew. -> it says itself that it runs */
  _on() { return this._twice(async () => {
    // The time is counted in ticks of the slow clock that the program has chosen, and the chip doubles it, or more, as its fuses say
    const reg = async a => await this.loader.readReg(a) >>> 0, time = Math.floor(this.limit * ([136000, 32768, 68359][await reg(DOG.clock) >>> 30] ?? 136000) / 2 ** (1 + (await reg(DOG.fuses) >>> 16 & 3)));
    await this._dog([DOG.set, 0], [DOG.time, time], [DOG.feed, FEED], [DOG.set, ON]); return await reg(DOG.set) === ON && await reg(DOG.time) === time;
  }); }
  /** Switches it off. -> it says itself that it is off */
  _off() { return this._twice(async () => { await this._dog([DOG.set, 0]); return !(await this.loader.readReg(DOG.set) >>> 31); }); }
  /** Never stops a job. If it fails, the next question or the timer feeds. */
  async _feed() { if (await this._twice(async () => { await this._dog([DOG.feed, FEED]); return true; })) this.fed = Date.now(); }
  /** Nobody has fed it for so long that the frame may have started by itself: the computer was asleep. From then on it does what it wants, and perhaps it draws. The slow clock of a chip is not exact (a real frame took 38 s for 40, and
   *  a warm one may be faster still), so that is said from two thirds of the time on. The timer feeds much more often. */
  get away() { return !!this.dog && Date.now() - this.fed > this.limit * 1000 * 2 / 3; }
  /** Whatever asks the chip for something does it in here. So the timer never comes between a question and its answer. */
  async _ask(run) { this.asks++; try { await this.feeding; return await run(); } finally { this.asks--; } }

  /** One job. Whatever ends it says whether anything on the frame was changed, and whether the frame still waits in its loader: then finish() lets it start. */
  async _job(run) { try { return await run(); } catch (e) { throw this._told(e); } finally { this.reading = undefined; } }
  _told(e) {
    const s = e instanceof Stop ? e : this.away ? new Stop('gone', 'The computer was asleep for so long that the frame has started by itself, or is about to.', 'Plug it in again, then try again.', { cause: e }) : !this.port.readable || !this.port.writable || e.name === 'NetworkError' ? new Stop('gone', 'The frame was unplugged.', 'Plug it in again, then try again.', { cause: e })
      : e instanceof ESPError || e.name === 'DOMException' ? new Stop('cable', 'The connection to the frame is not reliable.', 'Try another USB cable or another socket.', { cause: e })
        : new Stop('internal', e.message, 'Please try again. If this happens again, please ask for help.', { cause: e });
    return Object.assign(s, { changed: this.changed, waiting: this.waiting });
  }

  /** What is found on a frame is a proof. That something is not there is none: a memory chip that does not answer for a moment reads as blank, everywhere, without any error, and the sum that the chip calculates of it is wrong in the
   *  same way. So nothing follows from "not there" before it is still so some seconds later, when the memory was attached anew. look(): what it finds, or something falsy. */
  async find(look) { return await look() || (await this.anew(), await look()); }
  async anew() { await sleep(this.pause); await this._ask(async () => { await this.loader.flashSpiAttach(0); await this._size(); }); }
  /** Are these bytes there? No sum is ever kept, the chip calculates it each time. */
  like(at, bytes) { return this.find(async () => await this.sum(at, bytes.length) === md5(bytes)); }

  /** Does the memory answer at all just now? Its partition table is never blank, and nobody writes to it. While a chip does not answer, whatever it is told to erase or to write is lost, too, without any error. So that an area is blank now is only
   *  believed after this. */
  answers() { return this.find(async () => knownLayout(await this.read(TABLE, TABLE_LEN))); }

  /** Read flash, checked with the chip's own MD5 sum. */
  async read(offset, size, progress) {
    for (let tries = 0; ; tries++) {
      const want = await this.sum(offset, size); let data;
      try { data = await this._read(offset, size, progress); } catch (e) { if (tries === 2) throw e; await this.transport.drainInput(); continue; }
      if (md5(data) === want) return data;
      if (tries === 2) throw new ESPError('Reading the frame failed several times.');
    }
  }
  _read(offset, size, progress) { return this._ask(async () => {      // the ROM gives 64 bytes per request, so many requests are sent at once
    const out = new Uint8Array(size), t = this.transport, BATCH = 64;
    await t.flushInput();
    for (let o = 0; o < size;) {
      const parts = [], start = o;
      for (; parts.length < BATCH && o < size; o += 64) {
        const c = new Uint8Array(16), v = new DataView(c.buffer);
        c[1] = 0x0E; v.setUint16(2, 8, true); v.setUint32(8, offset + o, true); v.setUint32(12, Math.min(64, size - o), true);
        parts.push(t.slipWriter(c));
      }
      const all = new Uint8Array(parts.reduce((n, p) => n + p.length, 0)); let i = 0; for (const p of parts) { all.set(p, i); i += p.length; }
      const w = this.port.writable.getWriter(); try { await w.write(all); } finally { w.releaseLock(); }
      for (let k = 0; k < parts.length; k++) {
        const [, d] = await this.loader.readPacket(0x0E, 3000), n = Math.min(64, size - start - 64 * k);
        if (d.length < 66 || d[64]) throw new ESPError('Reading the frame failed.');
        out.set(d.subarray(0, n), start + 64 * k);
      }
      if (progress) progress(Math.min(1, o / size));
    }
    return out;
  }); }
  /** MD5 of a flash area, calculated by the chip. The ROM answers with 32 hexadecimal characters. Nothing is read or written without this, and never more than 1 MiB at a time: so the watchdog gets its food here. */
  sum(offset, size) { return this._ask(async () => {
    if (this.timer && Date.now() - this.fed > this.pulse / 3) await this._feed();
    const p = new Uint8Array(16), v = new DataView(p.buffer); v.setUint32(0, offset, true); v.setUint32(4, size, true);
    const s = new TextDecoder().decode(await this.loader.checkCommand('check flash', 0x13, p, 0, 32, 10000 + size / 100)).toLowerCase();
    if (!/^[0-9a-f]{32}$/.test(s)) throw new ESPError('Reading the frame failed.');
    return s;
  }); }

  /** Every write goes through here. What is there already is not written again, but the frame has to be the right one for that too. That something is blank already is not believed: a chip that does not answer for a moment
   *  reads like that, without any error. So it is erased, once more if need be. Only whole MiB are left out if they read as blank: they only occur when going back, and that compares everything at its end. */
  async write(offset, data, progress = () => {}) {
    if (offset % SECTOR || !data.length || offset + data.length > FLASH_LIMIT || !this.zones.some(([o, n]) => offset >= o && offset + data.length <= o + n)) throw new Error('Internal safety check: write refused.');
    SLOTS.forEach((o, slot) => { if (offset < o + SLOT_SIZE && offset + data.length > o) this.whole[slot] = null; });
    for (let o = 0; o < data.length; o += M) {
      const part = data.subarray(o, o + M), want = md5(part), at = offset + o, there = (part.length === M || !isBlank(part)) && await this.sum(at, part.length) === want, mac = await this._ask(() => this.readMac());
      if (!this.mac || mac !== this.mac) throw new Stop('wrong-frame', 'This is not the frame that was chosen.', 'Unplug it, and connect the right one.');
      if (!there) {
        this.changed = true;
        await this._ask(() => this.loader.writeFlash({ fileArray: [{ data: part, address: at }], flashMode: 'keep', flashFreq: 'keep', flashSize: 'keep', eraseAll: false,
          compress: true, reportProgress: (_, done, total) => progress((o + part.length * done / total) / data.length) }));
        if ((isBlank(part) && !await this.answers()) || !await this.like(at, part)) throw failed();
      }
      progress((o + part.length) / data.length);
    }
  }

  // ---- what is on the frame. Reads only ----

  /** The complete, undamaged program in one half, or null. Reads and checks all of it. Its checksum cannot come out right by mistake, so what was found is kept until this half is written to. The original one takes more than a minute:
   *  a job that has a bar to show sets `reading`, which hears how far it is. */
  async program(slot) {
    if (this.whole[slot]) return this.whole[slot];
    let n = 24; const head = await this.read(SLOTS[slot], 24); if (head[0] !== 0xE9 || head[1] > 16) return null;
    for (let i = 0; i < head[1]; i++) { const h = await this.read(SLOTS[slot] + n, 8); n += 8 + new DataView(h.buffer).getUint32(4, true); if (n > SLOT_SIZE - 64) return null; }
    const size = Math.min(SLOT_SIZE, ((n + 16) & ~15) + 32 + 64); return this.whole[slot] = await imageInfo(await this.read(SLOTS[slot], size, this.reading));
  }
  /** What does this half hold? 'shoebox': a program of ours, or an installer has given the half up for one: its note is there, and no complete program. Otherwise 'original', 'empty', or
   *  'unknown'. Whatever cannot be told is not 'shoebox'. */
  async holds(slot) {
    const head = await this.read(SLOTS[slot], 128), name = nameOf(head); if (name === OUR_PROJECT) return 'shoebox'; if (name === STOCK_PROJECT) return 'original';
    if (isNote(await this.read(SLOTS[slot] + NOTE, SECTOR), this.mac) && !await this.program(slot)) return 'shoebox'; return isBlank(head) ? 'empty' : 'unknown';
  }
  records() { return this.read(OTADATA, 2 * SECTOR); }
  /** What the loader does if the frame starts now: it goes by the highest record that is not on trial (that one has had its turn), and passes over a half without a complete program. -> that half, and its record
   *  if there is one that it can use; undefined: nothing can start. */
  async starts() {
    const area = await this.records(), first = chosen(area)?.slot ?? 0;
    for (const slot of [first, 1 - first]) if (await this.program(slot)) return { slot, ...otaRecords(area).find(r => r.slot === slot && r.state !== PENDING) };
  }
  /** The record by which the loader starts this half, if it is in order: it calls the program valid, higher numbers are left, and it is the only one that names this half (a program of ours goes by the first of two, the
   *  loader by the higher one). -> the record, or undefined */
  async orderly(slot) { const now = await this.starts(); if (now?.slot === slot && now.state === VALID && now.seq < LAST && otaSectors(await this.records())[1 - now.sector].slot !== slot) return now; }
  /** Is the program that has just spoken the one that is in its half? */
  async fits() { const r = this.running, p = r && await this.program(r.slot); return p?.project === OUR_PROJECT && p.build === r.build; }
  /** The program that has just spoken, and the record by which the loader starts it. All has to agree: what the program has said while it was held, what is in its half, and what the loader will do
   *  if the power fails from now on. -> that record */
  async proven() {
    const r = this.running; if (!r || r.safe || !r.confirmed || r.mac !== this.mac) throw new Stop('silent', 'Nobody can say whether the program on this frame works: it has not said so itself.', WAIT);
    const now = await this.find(async () => await this.fits() && this.orderly(r.slot)); if (!now) throw new Stop('unclear', 'What the frame says about its program and what is in its memory do not agree.', `${WAIT} If that changes nothing, ${PAGE}.`);
    return now;
  }

  // ---- writing a program ----

  /** From now on a job may write to the half that is not the proven one, to the start record that is not in use, and to `more`. */
  allow(now, ...more) { this.zones = [[SLOTS[1 - now.slot], SLOT_SIZE], [OTADATA + (1 - now.sector) * SECTOR, SECTOR], ...more]; }
  /** Read both start records back: by its own rules the loader now has to go by the one that is meant. -> that one */
  async chooses(want) { const now = await this.find(async () => { const now = chosen(await this.records()); return now && Object.keys(want).every(k => now[k] === want[k]) && now; }); if (!now) throw failed(); return now; }
  /** Let the loader go by a new record, for the half that is not the proven one. The record in use stays until the new one is complete. One that was cut off can look right and have any state. So this is only
   *  done while nothing can start in the half that it names. */
  async point(now, state) { const sector = 1 - now.sector, seq = now.seq + 1; await this.write(OTADATA + sector * SECTOR, otaRecord(seq, state)); return this.chooses({ sector, seq, state, slot: 1 - now.slot }); }
  /** A program into the half that is not the proven one. The note comes first: from then on it says that an installer has given this half up, wherever the power fails. Then the first sector goes, and it
   *  comes last: in between that half has nothing that can start, so the loader passes over it, whatever the record says. Only that last write lets the program in, and then its note and its record
   *  are complete. state: NEW = something for the loader to try once. -> the new record */
  async load(now, app, state, progress, note) {
    const slot = 1 - now.slot, at = SLOTS[slot]; if (note) await this.write(at + NOTE, note);
    await this.write(at, blank(SECTOR)); await this.write(at + SECTOR, app.subarray(SECTOR), progress);
    const next = await this.point(now, state); await this.write(at, app.subarray(0, SECTOR));
    if (!await this.like(at, app) || (note && !await this.like(at + NOTE, note))) throw failed(); return this.chooses(next);
  }
  /** The program that this page brings along: complete, and ours. */
  async fresh() {
    const app = this.pkg.files[this.pkg.manifest.app.file], room = blank(SLOT_SIZE); if (!(app?.length > SECTOR) || app.length > NOTE) throw new Error('Internal safety check: wrong program size.');
    room.set(app); const p = await imageInfo(room); if (p?.project !== OUR_PROJECT) throw new Error('Internal safety check: this is not a program of ours.'); return { app, build: p.build, version: p.version };
  }
  /** What the note of the new version has to say: what the present one has said last. The new version keeps itself only if it finds everything at least as new (DESIGN, section 4). */
  async carry(r) {
    const area = await this.read(CFG, CFG_SIZE), more = r.release < HOLDS ? oldSettings(area) : settingsIn(area)?.gen === r.settings_gen && { gen: r.settings_gen };
    if (!more) throw new Stop('settings', 'The settings on the frame cannot be taken over as they are now.', `Let the frame start, wait a minute, save its settings once on the photo page, then try again. If that changes nothing, ${PAGE}; after that the newest version can be installed.`);
    return { kind: 2, mac: this.mac, records: r.records, photos: r.photos, erasing: r.erasing, settings: r.settings, ...more };
  }
  /** May the program in this half be given up for a new one? */
  async spare(slot) {
    const half = await this.holds(slot); if (half === 'shoebox') return;
    throw new Stop('other-half', half === 'original' ? 'The original software is still on this frame, next to Shoebox. Only the installer page may replace it, because it checks your saved copy first.'
      : 'A part of the memory of this frame does not hold what this page expects.', 'Please use the installer page for this update.', { half });
  }
  /** Puts the program that the page brings along into the half that is not running, whatever version that is, also the same one again. Afterwards: finish(). At its next start the frame tries it once; whether it works
   *  only the frame can say (comesBack() in approach.js). -> { slot, build }: what has to be running then */
  update(progress = () => {}) { return this._job(() => this._update(progress)); }
  async _update(progress, ...more) {
    const ours = await this.fresh(); mayUpdate(this.running); if (!this.layout) throw new Stop('unclear', 'The memory of this frame is not divided as expected.', 'Please ask for help.');
    const now = await this.proven(), note = makeNote({ ...await this.carry(this.running), build: ours.build }); await this.spare(1 - now.slot, ...more); this.allow(now);
    const { slot } = await this.load(now, ours.app, NEW, p => progress(p * 0.98, 'write'), note); this.running = null; progress(1, 'check'); return { slot, build: ours.build };
  }

  /** Let the frame start, and release the port. -> was it told to start? false: it was unplugged, or it has started by itself already */
  async finish() {
    const t = this.transport; if (!t) return !this.waiting; let told = !this.waiting; this.transport = this.running = null; const dog = await this._unleash();
    if (this.waiting) try {
      if (this.mac) try { await this.loader.writeReg(0x600080F4, 0, 1); } catch { /* clears "always start the loader", normally not set */ }
      // After a long sleep of the computer only an answer says that the frame is in its loader still. Without one no line is touched, and its watchdog is left alone, too: if the frame has not started yet, that is what lets it start
      if (!this.away || await this._twice(async () => { await this.loader.readReg(DOG.set); return true; })) {
        // The watchdog goes off last of all. ESP-IDF sets it anew in the loader and switches it off before a program begins (bootloader_config_wdt, init_disable_rtc_wdt), but both can be left out, and nobody knows how the original software was built
        if (dog) await this._off(); t.restarted = null; await t.setDTR(false); await t.setRTS(true); await sleep(100); await t.setRTS(false); await sleep(50); told = true;
      }
      this.waiting = false;
    } catch { if (dog) await this._on(); /* unplugged; or only the lines of the port fail, and then nothing else would end its stay */ }
    try { await t.disconnect(); } catch { /* unplugged */ }
    return told;
  }
  /** The timer ends. -> was the watchdog set here? */
  async _unleash() { const was = !!this.timer; clearInterval(this.timer); this.timer = undefined; await this.feeding; return was; }
  /** Release the port, and nothing else: no line is touched. A frame that open({}) has found in its loader stays there. Somebody else's job may have left it so, and only that one knows what comes next. Its 12 minutes begin anew. */
  async leave() { const t = this.transport; this.transport = this.running = null; if (await this._unleash() && this.waiting) await this._feed(); try { await t?.disconnect(); } catch { /* unplugged */ } }
}
