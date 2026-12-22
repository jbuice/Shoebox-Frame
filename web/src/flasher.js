// SPDX-License-Identifier: MIT
// Installing and updating the firmware over USB with Espressif's esptool-js (Apache-2.0).
//
// Safety rules, enforced here and nowhere bypassed:
//  * there is no way to erase the whole chip (it fails halfway on this flash and leaves the frame half wiped);
//  * nothing outside the areas named in the firmware package is written, nothing at or above 16 MiB;
//  * the chip must be an ESP32-C3 with one of the two known partition tables, otherwise nothing is written;
//  * every write is checked with an MD5 sum calculated by the chip itself;
//  * the ROM loader is used, not the faster "stub", which is known to corrupt large transfers on this flash.
import { ESPLoader } from 'esptool-js/lib/esploader.js';
import { Transport } from 'esptool-js/lib/webserial.js';
import { ESPError } from 'esptool-js/lib/types/error.js';
import { md5 } from './md5.js';
import { crc32 } from './protocol.js';

export const FLASH_LIMIT = 0x1000000, SECTOR = 0x1000;
const TABLE = 0x8000, TABLE_LEN = 0xC00;
const same = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);
const sleep = ms => new Promise(r => setTimeout(r, ms));
const blank = n => new Uint8Array(n).fill(0xFF);

/** Names, offsets and sizes from a partition table image. */
export function parseTable(b) {
  const v = new DataView(b.buffer, b.byteOffset, b.byteLength), out = [];
  for (let o = 0; o + 32 <= b.length && b[o] === 0xAA && b[o + 1] === 0x50; o += 32)
    out.push({ name: new TextDecoder().decode(b.subarray(o + 12, o + 28)).replace(/\0.*$/, ''), offset: v.getUint32(o + 4, true), size: v.getUint32(o + 8, true) });
  return out;
}
export function otaRecord(seq, valid) {
  const s = blank(SECTOR), v = new DataView(s.buffer);
  v.setUint32(0, seq, true); v.setUint32(24, valid ? 2 : 0, true);
  // ESP-IDF starts this CRC with all ones already applied, unlike zlib.
  v.setUint32(28, crc32(s.subarray(0, 4), 0xFFFFFFFF), true);
  return s;
}
/** Which record does the bootloader use? -> { sector, seq } */
export function activeOta(area) {
  const v = new DataView(area.buffer, area.byteOffset, area.byteLength);
  let best = null;
  for (let i = 0; i < 2; i++) {
    const o = i * SECTOR, seq = v.getUint32(o, true), state = v.getUint32(o + 24, true);
    if (!seq || seq === 0xFFFFFFFF || state === 3 || state === 4 || v.getUint32(o + 28, true) !== crc32(area.subarray(o, o + 4), 0xFFFFFFFF)) continue;
    if (!best || seq > best.seq) best = { sector: i, seq };
  }
  return best;
}

/** esptool-js looks for new data with 1 ms timers, which browsers slow down to 4 ms, or to a second and more when the
 *  window is in the background. This version is woken by the data itself. */
class EventTransport extends Transport {
  get buffer() { return this._buf; }
  set buffer(b) { this._buf = b; if (b.length && this._wake) { const w = this._wake; this._wake = null; w(); } }
  _data(ms) {
    if (this._buf.length) return Promise.resolve(true);
    return new Promise(resolve => { const t = setTimeout(() => { this._wake = null; resolve(false); }, ms); this._wake = () => { clearTimeout(t); resolve(true); }; });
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
  constructor(port, pkg, log = () => {}) { this.port = port; this.pkg = pkg; this.log = log; }

  async open() {
    this.transport = new EventTransport(this.port, false);
    const l = this.loader = new ESPLoader({ transport: this.transport, baudrate: 115200, romBaudrate: 115200,
      terminal: { clean() {}, writeLine: s => this.log(s), write: s => this.log(s) } });
    await l.detectChip('default_reset');
    if (l.chip.CHIP_NAME !== 'ESP32-C3') throw new Error(`This is not a PICPAK frame (chip: ${l.chip.CHIP_NAME}). Nothing was changed.`);
    l.FLASH_WRITE_SIZE = l.chip.FLASH_WRITE_SIZE;   // 1 KiB blocks for the ROM loader
    this.mac = (await l.chip.readMac(l)).toUpperCase();
    await l.flashSpiAttach(0);
    const p = new Uint8Array(24);
    [0, FLASH_LIMIT, 65536, SECTOR, 256, 0xFFFF].forEach((n, i) => new DataView(p.buffer).setUint32(4 * i, n, true));
    await l.checkCommand('set flash size', 0x0B, p);
    this.kind = await this.identify();
    return { mac: this.mac, kind: this.kind };
  }
  /** 'ours', 'stock' or 'unknown' */
  async identify() {
    const table = await this.read(TABLE, TABLE_LEN), mine = this.pkg.files[this.pkg.manifest.partition_table.file];
    if (same(table, mine.subarray(0, TABLE_LEN))) return 'ours';
    const t = parseTable(table), has = (n, o) => t.some(p => p.name === n && p.offset === o);
    return has('nvs', 0x9000) && has('ota_0', 0x50000) && has('ota_1', 0x1d0000) && has('storage', 0x350000) ? 'stock' : 'unknown';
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

  _allowed(offset, size) {
    const m = this.pkg.manifest, inside = (o, s) => offset >= o && offset + size <= o + s;
    return offset % SECTOR === 0 && size > 0 && offset + size <= FLASH_LIMIT
      && (inside(0, TABLE) || inside(TABLE, SECTOR) || inside(m.otadata.offset, m.otadata.size) || inside(m.settings.offset, m.settings.size)
        || m.app.slots.some(s => inside(s, m.app.slot_size)));
  }
  async write(offset, data, progress = () => {}) {
    if (!this._allowed(offset, data.length)) throw new Error('Internal safety check: write refused.');
    await this._write(offset, data, progress);
  }
  async _write(offset, data, progress) {
    this.changed = true;
    if (await this.sum(offset, data.length) === md5(data)) { progress(1); return; }   // already there
    await this.loader.writeFlash({ fileArray: [{ data, address: offset }], flashMode: 'keep', flashFreq: 'keep', flashSize: 'keep', eraseAll: false,
      compress: true, reportProgress: (_, done, total) => progress(done / total) });
    if (await this.sum(offset, data.length) !== md5(data)) throw new Error('The check after writing failed. Please try again; nothing is lost.');
  }

  /** Save all 16 MiB, checked 1 MiB at a time. */
  async backup(progress) {
    const out = new Uint8Array(FLASH_LIMIT), M = 1 << 20;
    for (let o = 0; o < FLASH_LIMIT; o += M) {
      const want = await this.sum(o, M);
      if (want === (this.blankSum ??= md5(blank(M)))) { out.fill(0xFF, o, o + M); progress((o + M) / FLASH_LIMIT); continue; }   // empty area
      out.set(await this.read(o, M, p => progress((o + p * M) / FLASH_LIMIT)), o);
    }
    progress(1);
    return out;
  }
  /** Write a complete backup of this frame back. */
  async restore(image, progress) {
    const problem = checkBackup(image, this.mac);
    if (problem) throw new Error(problem);
    const M = 1 << 20, order = [...Array(16).keys()].slice(1).concat(0);   // start-up area last
    for (let i = 0; i < 16; i++) { const o = order[i] * M; await this._write(o, image.subarray(o, o + M), p => progress((i + p) / 16)); }
  }

  /** First installation. The old software keeps working until the last, short step. */
  async install(progress) {
    const { manifest: m, files } = this.pkg, app = files[m.app.file];
    if (this.kind === 'unknown') throw new Error('This device does not look like a PICPAK frame. Nothing was changed.');
    await this.write(m.app.slots[0], app, p => progress(p * 0.45));
    await this.write(m.app.slots[1], app, p => progress(0.45 + p * 0.45));
    await this.write(m.settings.offset, blank(m.settings.size));
    const ota = blank(m.otadata.size); ota.set(otaRecord(1, true));
    await this.write(m.otadata.offset, ota);
    await this.write(m.partition_table.offset, files[m.partition_table.file], p => progress(0.92 + p * 0.03));
    await this.write(m.bootloader.offset, files[m.bootloader.file], p => progress(0.95 + p * 0.05));
  }
  /** Update: the new version goes into the unused half; the old one stays as a fallback. Photos and settings are not touched. */
  async update(progress) {
    const { manifest: m, files } = this.pkg;
    if (this.kind !== 'ours') throw new Error('Our software is not on this frame yet. Use "Install".');
    const active = activeOta(await this.read(m.otadata.offset, m.otadata.size)) || { sector: 1, seq: 1 };
    await this.write(m.app.slots[active.seq % 2], files[m.app.file], p => progress(p * 0.9));
    await this.write(m.bootloader.offset, files[m.bootloader.file], p => progress(0.9 + p * 0.05));
    await this.write(m.otadata.offset + (1 - active.sector) * SECTOR, otaRecord(active.seq + 1, false), p => progress(0.95 + p * 0.05));
  }

  /** Start the firmware and release the port. */
  async finish() {
    try { await this.loader.writeReg(0x600080F4, 0, 1); } catch { /* clears "always start the loader", normally not set */ }
    try { await this.transport.setDTR(false); await this.transport.setRTS(true); await sleep(100); await this.transport.setRTS(false); await sleep(50); } catch { /* unplugged */ }
    try { await this.transport.disconnect(); } catch { /* unplugged */ }
  }
}

/** Is this file a complete backup, and of this very frame? Returns a problem text or ''. */
export function checkBackup(image, mac) {
  if (image.length !== FLASH_LIMIT || image[0] !== 0xE9 || image[TABLE] !== 0xAA || image[TABLE + 1] !== 0x50) return 'This file is not a complete frame backup.';
  if (mac) {
    // Stock keeps the frame's own address next to the key "cal_mac" in its settings.
    const want = mac.split(':').map(h => parseInt(h, 16)), nvs = image.subarray(0x9000, 0x49000);
    let found = false;
    for (let i = 0; !found && i + 6 <= nvs.length; i++) found = want.every((v, k) => nvs[i + k] === v);
    if (!found) return 'This backup belongs to another frame. Restoring it would mix up the frames, so nothing was changed.';
  }
  return '';
}
