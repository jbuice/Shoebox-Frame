// SPDX-License-Identifier: MIT
// Installing, updating and going back over USB with Espressif's esptool-js (Apache-2.0).
//
// Safety rules, enforced here and nowhere bypassed:
//  * there is no way to erase the whole chip (it fails halfway on this flash and leaves the frame half wiped);
//  * the original loader (0x0) and partition table (0x8000) are never written, by no job at all;
//  * a first installation begins only when all 16 MiB on the frame equal the saved copy. The receipt written then names that copy
//    for good, and going back accepts no other;
//  * which program works is never guessed: the loader's records must say so, and for an update the running program as well;
//  * the program that is known to work is never overwritten: the new one goes into the other half, and one small record then
//    switches over. Cut off at any moment, the frame still starts one of the two;
//  * each job may only write the areas it names, nothing at or above 16 MiB, and asks the chip for its address (MAC) again on
//    the same connection before every single write;
//  * the chip must be an ESP32-C3 with one of the two known, intact partition tables, otherwise nothing is installed;
//  * every write is checked with an MD5 sum calculated by the chip itself;
//  * the ROM loader is used, not the faster "stub", which is known to corrupt large transfers on this flash.
import { ESPLoader } from 'esptool-js/lib/esploader.js';
import { Transport } from 'esptool-js/lib/webserial.js';
import { ESPError } from 'esptool-js/lib/types/error.js';
import { md5 } from './md5.js';
import { FLASH_LIMIT, SECTOR, TABLE, TABLE_LEN, NVS, NVS_SIZE, OTADATA, CFG, CFG_SIZE, RECEIPT, SLOTS, SLOT_SIZE, PHOTOS, OUR_PROJECT, STOCK_PROJECT,
  NEW, PENDING, VALID, blank, isBlank, layoutOf, imageInfo, otaRecord, otaRecords, confirmedSlot, verifyCopy, makeReceipt, readReceipt } from './stock.js';

const M = 1 << 20, sleep = ms => new Promise(r => setTimeout(r, ms));
export class WrongFrame extends Error {}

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

export class Flasher {
  /** pkg: { manifest, files: { name: Uint8Array } }, port: Web Serial port (closed) */
  constructor(port, pkg, log = () => {}) { this.port = port; this.pkg = pkg; this.log = log; this.zones = []; this.sums = new Map(); }

  /** `expect`: the address of the frame that was chosen before. Any other frame is let go untouched. */
  async open(expect) {
    this.transport = new EventTransport(this.port, false);
    const l = this.loader = new ESPLoader({ transport: this.transport, baudrate: 115200, romBaudrate: 115200,
      terminal: { clean() {}, writeLine: s => this.log(s), write: s => this.log(s) } });
    await l.detectChip('default_reset');
    if (l.chip.CHIP_NAME !== 'ESP32-C3') throw new WrongFrame(`This is not a PICPAK frame (chip: ${l.chip.CHIP_NAME}). Nothing was changed.`);
    const mac = await this.readMac();
    if (expect && mac !== expect) throw new WrongFrame(`This is a different frame (${mac}) than the one chosen before (${expect}). Nothing was changed.`);
    this.mac = mac;                                 // from here on it is known to be the right device
    l.FLASH_WRITE_SIZE = l.chip.FLASH_WRITE_SIZE;   // 1 KiB blocks for the ROM loader
    await l.flashSpiAttach(0);
    const size = await l.readFlashId() >>> 16 & 0xFF;
    if (size < 24 || size > 26) throw new WrongFrame('This device does not have the memory of a PICPAK frame. Nothing was changed.');
    const p = new Uint8Array(24);
    [0, FLASH_LIMIT, 65536, SECTOR, 256, 0xFFFF].forEach((n, i) => new DataView(p.buffer).setUint32(4 * i, n, true));
    await l.checkCommand('set flash size', 0x0B, p);
    await this.identify();
    return { mac: this.mac, kind: this.kind, receipt: this.receipt };
  }
  async readMac() { return (await this.loader.chip.readMac(this.loader)).toUpperCase(); }

  /** Sets kind: 'ours', 'stock' (whose program starts) or 'unknown'; layout; records; receipt. Reads only. */
  async identify() {
    this.layout = layoutOf(await this.read(TABLE, TABLE_LEN)); const note = await this.read(RECEIPT, SECTOR); this.receipt = readReceipt(note); this.receiptDamaged = !this.receipt && !isBlank(note);
    this.ota = await this.read(OTADATA, 2 * SECTOR); this.records = otaRecords(this.ota); this.kind = 'unknown'; if (!this.layout) return this.kind;
    const first = this.records[0]?.slot ?? 0;
    for (const slot of [first, 1 - first]) {        // the loader takes the other half if the chosen one is empty or damaged
      const h = await this.read(SLOTS[slot], 128), name = h[0] === 0xE9 ? new TextDecoder().decode(h.subarray(80, 112)).replace(/\0[^]*$/, '') : '';
      if (name) { this.kind = { [OUR_PROJECT]: 'ours', [STOCK_PROJECT]: 'stock' }[name] || 'unknown'; break; }
    }
    return this.kind;
  }

  /** Read flash, checked with the chip's own MD5 sum. */
  async read(offset, size, progress) {
    for (let tries = 0; ; tries++) {
      const want = await this.sum(offset, size);
      let data;
      try { data = await this._read(offset, size, progress); } catch (e) { if (tries === 2) throw e; await this.transport.drainInput(); continue; }
      if (md5(data) === want) return data;
      if (tries === 2) throw new Error('Reading the frame failed several times. Try another USB cable or port.');
    }
  }
  async _read(offset, size, progress) {   // the ROM gives 64 bytes per request, so many requests are sent at once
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
        if (d.length < 66 || d[64]) throw new Error('Reading the frame failed.');
        out.set(d.subarray(0, n), start + 64 * k);
      }
      if (progress) progress(Math.min(1, o / size));
    }
    return out;
  }
  /** MD5 of a flash area, calculated by the chip. The ROM answers with 32 hexadecimal characters. */
  async sum(offset, size) {
    const p = new Uint8Array(16), v = new DataView(p.buffer); v.setUint32(0, offset, true); v.setUint32(4, size, true);
    const s = new TextDecoder().decode(await this.loader.checkCommand('check flash', 0x13, p, 0, 32, 10000 + size / 100)).toLowerCase();
    if (!/^[0-9a-f]{32}$/.test(s)) throw new Error('Reading the frame failed.');
    return s;
  }

  /** Every write goes through here. */
  async write(offset, data, progress = () => {}) {
    if (offset % SECTOR || !data.length || offset + data.length > FLASH_LIMIT || !this.zones.some(([o, n]) => offset >= o && offset + data.length <= o + n)) throw new Error('Internal safety check: write refused.');
    for (let o = 0; o < data.length; o += M) {
      const part = data.subarray(o, o + M), want = md5(part), at = offset + o;
      if (await this.sum(at, part.length) !== want) {
        const mac = await this.readMac(); if (!this.mac || mac !== this.mac) throw new WrongFrame('This is not the frame that was chosen. Nothing was written to it.');
        this.changed = true; this.sums.clear();
        await this.loader.writeFlash({ fileArray: [{ data: part, address: at }], flashMode: 'keep', flashFreq: 'keep', flashSize: 'keep', eraseAll: false,
          compress: true, reportProgress: (_, done, total) => progress((o + part.length * done / total) / data.length) });
        if (await this.sum(at, part.length) !== want) throw new Error('The check after writing failed. The frame still starts with the software it had. Please try again.');
      }
      progress((o + part.length) / data.length);
    }
  }
  /** The complete, undamaged program in one half, or null. Reads and checks all of it. */
  async program(slot) {
    let n = 24; const head = await this.read(SLOTS[slot], 24); if (head[0] !== 0xE9 || head[1] > 16) return null;
    for (let i = 0; i < head[1]; i++) { const h = await this.read(SLOTS[slot] + n, 8); n += 8 + new DataView(h.buffer).getUint32(4, true); if (n > SLOT_SIZE - 64) return null; }
    return imageInfo(await this.read(SLOTS[slot], ((n + 16) & ~15) + 32 + 64));
  }
  /** Going back only: the half that the loader starts now, or falls back to when a trial fails, with its record. It is not touched before the
   *  original program is complete in the other half. */
  async startable(same = async () => false) {
    const top = Math.max(0, ...this.records.map(r => r.seq)), usable = this.records.filter(r => r.state !== NEW && r.state !== PENDING), tried = new Set();
    for (const r of [...usable, { slot: 0, sector: -1 }, { slot: 1, sector: -1 }]) {
      if (tried.has(r.slot)) continue; tried.add(r.slot);
      if (r.sector < 0 && this.records.some(q => q.slot === r.slot)) continue;      // only a trial or a broken program there
      if (await same(r.slot) || await this.program(r.slot)) return { slot: r.slot, sector: r.sector, top };
    }
    return null;
  }
  /** Let the loader start this half from now on. The record in use stays until the new one is complete. */
  async point(good, slot, state) {
    const sector = good.sector < 0 ? 1 - (this.records.find(r => r.slot === good.slot)?.sector ?? 1) : 1 - good.sector; let seq = good.top + 1; if ((seq - 1) % 2 !== slot) seq++;
    await this.write(OTADATA + sector * SECTOR, otaRecord(seq, state));
    return { slot, sector, top: seq };
  }

  /** The chip's own MD5 sum of each MiB. While the frame stays in the loader only this program changes the memory, so they are kept. */
  async mib(o) { if (!this.sums.has(o)) this.sums.set(o, await this.sum(o, M)); return this.sums.get(o); }
  /** Save all 16 MiB, checked 1 MiB at a time. */
  async backup(progress) {
    const out = new Uint8Array(FLASH_LIMIT);
    for (let o = 0; o < FLASH_LIMIT; o += M) {
      const want = await this.mib(o);
      if (want === (this.blankSum ??= md5(blank(M)))) { out.fill(0xFF, o, o + M); progress((o + M) / FLASH_LIMIT); continue; }   // empty area
      const part = await this.read(o, M, p => progress((o + p * M) / FLASH_LIMIT)); if (md5(part) !== want) throw new Error('The memory of the frame changed while it was read. Please start again.'); out.set(part, o);
    }
    progress(1);
    return out;
  }
  /** Is everything on the frame as in the image, except in the sectors named? */
  async equals(image, except = [], progress = () => {}) {
    for (let o = 0; o < FLASH_LIMIT; o += M) {
      const cuts = except.filter(e => e >= o && e < o + M).sort((a, b) => a - b); let from = o;
      if (!cuts.length) { if (await this.mib(o) !== md5(image.subarray(o, o + M))) return false; }
      else for (const c of [...cuts, o + M]) { if (c > from && await this.sum(from, c - from) !== md5(image.subarray(from, c))) return false; from = c + SECTOR; }
      progress((o + M) / FLASH_LIMIT);
    }
    return true;
  }

  /** Is `image` the copy that belongs to this frame, before a first installation? Reads only. Either every single byte is the same, or an
   *  installation was begun before and its receipt names exactly this copy. */
  async matches(image, progress = () => {}) {
    const copy = await verifyCopy(image, this.mac);
    if (this.kind !== 'stock' || this.layout !== 'stock') throw new Error('This frame does not have its original software. Nothing was changed.');
    if (this.receipt) {
      if (this.receipt.mac !== this.mac || this.receipt.sha256 !== copy.sha256) throw new Error('This is not the copy that was saved before the installation was begun on this frame. Please choose that one. Nothing was changed.');
      const now = confirmedSlot(this.ota, { damaged: true });
      for (const [o, n] of [[0, TABLE], [TABLE, SECTOR], [SLOTS[now.slot], SLOT_SIZE]])
        if (await this.sum(o, n) !== md5(image.subarray(o, o + n))) throw new Error('The copy does not match the software that is on the frame now. Nothing was changed.');
      return { ...copy, now };
    }
    const now = confirmedSlot(this.ota, { damaged: this.receiptDamaged });
    // A receipt that was cut off while it was written: nothing else can have been changed yet, and that is checked.
    if (!await this.equals(image, this.receiptDamaged ? [RECEIPT] : [], progress)) throw new Error('The copy is not the same as the memory of the frame now. Save a new copy first. Nothing was changed.');
    return { ...copy, now };
  }
  /** First installation. `image`: the saved copy, read back from where it was saved. The original program stays in its half and
   *  starts again by itself if ours does not prove itself. -> { slot, build }: what has to be running afterwards */
  async install(image, progress = () => {}) {
    const { manifest: m, files } = this.pkg, app = files[m.app.file]; this._fits(app);
    const copy = await this.matches(image, p => progress(p * 0.2)), now = copy.now, slot = 1 - now.slot;
    this.zones = [[CFG, CFG_SIZE], [SLOTS[slot], SLOT_SIZE], [OTADATA + (1 - now.sector) * SECTOR, SECTOR]];
    if (!this.receipt) {
      this.zones.push([RECEIPT, SECTOR]);
      await this.write(RECEIPT, makeReceipt({ mac: this.mac, sha256: copy.sha256, size: FLASH_LIMIT, original: copy.version, installed: m.version, at: Math.floor(Date.now() / 1000) }));
      this.zones.pop(); this.receipt = readReceipt(await this.read(RECEIPT, SECTOR)); if (this.receipt?.sha256 !== copy.sha256) throw new Error('The check after writing failed. The frame still starts with the software it had. Please try again.');
    }
    await this.write(CFG, blank(CFG_SIZE));
    await this.write(SLOTS[slot], app, p => progress(0.22 + p * 0.76));
    await this.point(now, slot, NEW);
    progress(1); return { slot, build: await this.buildOf(slot) };
  }
  async buildOf(slot) { return (await this.program(slot))?.build; }
  /** Update: only the program, and only in the half that is not in use. `running`: what the frame itself said just before, over USB:
   *  { slot, build, confirmed }. Without that, or when it does not agree with the loader's records and the program there, nothing is written. */
  async update(progress = () => {}, running) {
    const { manifest: m, files } = this.pkg, app = files[m.app.file]; this._fits(app);
    if (this.kind !== 'ours') throw new Error('Our software is not on this frame yet. Use "Install".');
    if (this.layout !== 'stock') throw new Error('This frame has a very early version that cannot be updated here (see docs/RESTORE.md). Nothing was changed.');
    if (!running) throw new Error('The frame has to say first which of its programs is running. Connect it, then try again. Nothing was changed.');
    if (!running.confirmed) throw new Error('The last update has not finished yet. Let the frame start, wait a minute, then try again. Nothing was changed.');
    const good = confirmedSlot(this.ota, { damaged: true }), program = await this.program(good.slot);
    if (running.slot !== good.slot || !program || program.project !== OUR_PROJECT || program.build !== running.build) throw new Error('What the frame says about its program and what is in its memory do not agree. Nothing was changed.');
    const slot = 1 - good.slot; this.zones = [[SLOTS[slot], SLOT_SIZE], [OTADATA + (1 - good.sector) * SECTOR, SECTOR]];
    await this.write(SLOTS[slot], app, p => progress(p * 0.98));
    await this.point(good, slot, NEW);
    progress(1); return { slot, build: await this.buildOf(slot) };
  }
  _fits(app) { if (!app?.length || app.length > SLOT_SIZE) throw new Error('Internal safety check: wrong program size.'); }

  /** Everything back to the saved copy, byte for byte. At every moment one complete program can start. Only the copy named by the receipt is
   *  accepted, and the loader and table, which nothing of ours ever changes, are compared and not written. */
  async restore(image, progress = () => {}) {
    const copy = await verifyCopy(image, this.mac), part = (o, n) => image.subarray(o, o + n);
    if (this.receipt ? this.receipt.mac !== this.mac || this.receipt.sha256 !== copy.sha256 : !await this.equals(image, this.receiptDamaged ? [RECEIPT] : []))
      throw new Error(this.receipt ? 'This is not the copy that was saved before our software was installed on this frame. Nothing was changed.' : 'The note on the frame that names its copy is missing, so nobody can say whether this copy is the right one. Nothing was changed.');
    if (await this.sum(0, NVS) !== md5(part(0, NVS))) throw new Error('The start program of this frame is not the one in the copy. It is never replaced here (see docs/RESTORE.md). Nothing was changed.');
    this.zones = [[NVS, FLASH_LIMIT - NVS]];
    let done = 0; const total = FLASH_LIMIT + 2 * SLOT_SIZE, put = async (o, data) => { await this.write(o, data, p => progress((done + p * data.length) / total)); done += data.length; };
    const app = part(SLOTS[copy.slot], SLOT_SIZE), sum = md5(app), same = async slot => await this.sum(SLOTS[slot], SLOT_SIZE) === sum;
    let good = await this.startable(same) || { slot: 1 - copy.slot, sector: -1, top: Math.max(0, ...this.records.map(r => r.seq)) };
    if (this.records[0] && good.top !== this.records.find(r => r.slot === good.slot && r.sector === good.sector)?.seq) good = await this.point(good, good.slot, VALID);   // a version on trial gives way
    for (let o = PHOTOS; o < FLASH_LIMIT; o = (o + M) & -M) await put(o, part(o, Math.min(M - o % M, FLASH_LIMIT - o)));
    if (!(good.slot === copy.slot && await same(copy.slot))) {
      if (good.slot === copy.slot) { await put(SLOTS[1 - copy.slot], app); good = await this.point(good, 1 - copy.slot, VALID); }     // ours is where the original belongs: step aside first
      await put(SLOTS[copy.slot], app); good = await this.point(good, copy.slot, VALID);
    }
    await put(SLOTS[1 - copy.slot], part(SLOTS[1 - copy.slot], SLOT_SIZE));
    await put(NVS, part(NVS, NVS_SIZE)); await put(0x4B000, part(0x4B000, RECEIPT - 0x4B000));
    const last = good.sector < 0 ? 0 : good.sector; for (const s of [1 - last, last]) await put(OTADATA + s * SECTOR, part(OTADATA + s * SECTOR, SECTOR));
    if (!await this.equals(image, [RECEIPT])) throw new Error('The final check failed. Please go back to the original software once more.');
    await put(RECEIPT, part(RECEIPT, SECTOR));                                 // last: until here the copy can be recognised again
    progress(1);
  }

  /** Start the software and release the port. Registers are only touched on a frame that was recognised. */
  async finish() {
    if (this.mac) try { await this.loader.writeReg(0x600080F4, 0, 1); } catch { /* clears "always start the loader", normally not set */ }
    try { await this.transport.setDTR(false); await this.transport.setRTS(true); await sleep(100); await this.transport.setRTS(false); await sleep(50); } catch { /* unplugged */ }
    try { await this.transport.disconnect(); } catch { /* unplugged */ }
  }
}
