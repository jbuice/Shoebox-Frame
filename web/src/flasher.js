// SPDX-License-Identifier: MIT
// Installing, updating and going back over USB with Espressif's esptool-js (Apache-2.0).
//
// Safety rules, enforced here and nowhere bypassed:
//  * there is no way to erase the whole chip (it fails halfway on this flash and leaves the frame half wiped);
//  * the original loader (0x0) and partition table (0x8000) are never written, by no job at all;
//  * a first installation begins only when all 16 MiB on the frame equal the saved copy. The receipt written then names that copy
//    for good, and going back accepts no other;
//  * which program works is never guessed: one function decides it before the first write of every job. The loader's records must say so
//    without any contradiction, and for an update the running program as well. A program that merely looks complete proves nothing;
//  * that program is not touched before another proven one can start. Every program, a new one and the original, goes into the other half, and
//    its very first sector is written last, after its start record: until then nothing can start in that half. So a start record is only ever
//    changed while its half is empty, or while nothing but the original can start, and it does not matter what a power cut leaves of it;
//  * after every start record both are read back, and by the loader's own rules it now has to choose what was meant;
//  * each job may only write the areas it names, nothing at or above 16 MiB, and asks the chip for its address (MAC) again on
//    the same connection before every single write;
//  * the chip must be an ESP32-C3 with one of the two known, intact partition tables, otherwise nothing is installed;
//  * every write is checked with an MD5 sum calculated by the chip itself;
//  * the ROM loader is used, not the faster "stub", which is known to corrupt large transfers on this flash.
import { ESPLoader } from 'esptool-js/lib/esploader.js';
import { Transport } from 'esptool-js/lib/webserial.js';
import { ESPError } from 'esptool-js/lib/types/error.js';
import { md5 } from './md5.js';
import { FLASH_LIMIT, SECTOR, TABLE, TABLE_LEN, NVS, NVS_SIZE, OTADATA, PHY, CFG, CFG_SIZE, RECEIPT, SLOTS, SLOT_SIZE, PHOTOS, OUR_PROJECT, STOCK_PROJECT,
  NEW, PENDING, VALID, INVALID, ABORTED, LAST, HELP, AGAIN, Unclear, blank, isBlank, layoutOf, imageInfo, nameOf, otaRecord, otaRecords, otaSectors, chosen, confirmedSlot, verifyCopy, makeReceipt, readReceipt } from './stock.js';

const M = 1 << 20, sleep = ms => new Promise(r => setTimeout(r, ms));
const failed = () => new Error('The check after writing failed. The frame still has a program that works. Please try again.');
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

export class Flasher {
  /** pkg: { manifest, files: { name: Uint8Array } }, port: Web Serial port (closed) */
  constructor(port, pkg, log = () => {}) { this.port = port; this.pkg = pkg; this.log = log; this.zones = []; this.sums = new Map(); }

  /** `expect`: the address of the frame that was chosen before. Any other frame is let go untouched. `was`: the address of the one that was connected at this port until now, if any.
   *  seen, met(): the frame that is in its loader now, from the first moment that this is known: the cable may come out any moment. */
  async open(expect, was) {
    this.transport = new EventTransport(this.port, false); this.transport.restarted = () => { if (was) this.met?.(this.seen = was); };
    const l = this.loader = new ESPLoader({ transport: this.transport, baudrate: 115200, romBaudrate: 115200,
      terminal: { clean() {}, writeLine: s => this.log(s), write: s => this.log(s) } });
    await l.detectChip('default_reset');
    if (l.chip.CHIP_NAME !== 'ESP32-C3') throw new WrongFrame(`This is not a PICPAK frame (chip: ${l.chip.CHIP_NAME}). Nothing was changed.`);
    const mac = this.seen = await this.readMac(); this.met?.(mac);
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

  /** Sets kind: 'ours', 'stock' (whose program starts next) or 'unknown'; gaveUp; layout; records; receipt, or that there is only the rest of one. Reads only. */
  async identify() {
    this.layout = layoutOf(await this.read(TABLE, TABLE_LEN)); const note = await this.read(RECEIPT, SECTOR); this.receipt = readReceipt(note); this.receiptDamaged = !this.receipt && !isBlank(note);
    const use = await this.look(), first = use?.slot ?? 0, a = nameOf(await this.read(SLOTS[first], 128)), b = nameOf(await this.read(SLOTS[1 - first], 128));
    // The loader takes the other half if the chosen one is empty or damaged. Reading a whole program takes up to half a minute, so only where it decides something
    // and a program may really have been cut off. An original is not that if ours has been given up: it is only written while ours has a confirmed record.
    const alone = use && this.records.every(r => r === use || r.state === PENDING), name = a && (!b || a === b || (a === STOCK_PROJECT && alone) || await this.program(first)) ? a : b;
    this.kind = (this.layout && { [OUR_PROJECT]: 'ours', [STOCK_PROJECT]: 'stock' }[name]) || 'unknown';
    this.gaveUp = this.kind === 'stock' && [a, b].includes(OUR_PROJECT) && otaSectors(this.ota).some(r => r.kind === 'record' && [ABORTED, INVALID].includes(r.state));      // ours was started once, and the loader (ABORTED) or ours itself (INVALID) has given it up
    this.canClearReceipt = this.receiptDamaged && this.kind === 'stock' && this.layout === 'stock';      // worth trying; clearReceipt() looks at everything
    return this.kind;
  }
  /** Read both start records. -> the one that the loader goes by */
  async look() { this.ota = await this.read(OTADATA, 2 * SECTOR); this.records = otaRecords(this.ota); return chosen(this.ota); }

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
        if (await this.sum(at, part.length) !== want) throw failed();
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
  /** The one decision before anything is written, the same for every job: the start record of the program that is proven to work, and that program.
   *  same(slot): does this half hold the program of the copy, byte for byte? Then it need not be read. The rest: see confirmedSlot(). */
  async proven({ same = async () => false, ...how }) {
    const seen = {}, whole = async slot => (seen[slot] ??= await same(slot) || await this.program(slot) || false);
    await this.look(); const good = await confirmedSlot(this.ota, { ...how, whole }); return { ...good, program: seen[good.slot] };
  }
  /** From now on a job may write to the half that is not the proven one, to the start record that is not in use, and to `more`. */
  allow(now, ...more) { this.zones = [[SLOTS[1 - now.slot], SLOT_SIZE], [OTADATA + (1 - now.sector) * SECTOR, SECTOR], ...more]; }
  /** Read both start records back: by its own rules the loader now has to go by the one that is meant. -> that one */
  async chooses(want) {
    const now = await this.look(); if (!now || Object.keys(want).some(k => now[k] !== want[k])) throw new Error('The check after writing failed: the frame would not start the right program. Please check the frame, then try again.');
    return now;
  }
  /** Every start record is written here. One that was cut off can look right and have any state. So it is only written while nothing can start in the half
   *  that it names, or while the original is the only program that can start at all. */
  async record(sector, data, want) { await this.write(OTADATA + sector * SECTOR, data); return this.chooses(want); }
  /** Let the loader go by a new record for this half. The one in use stays until the new one is complete. */
  async point(now, slot, state) {
    const sector = 1 - now.sector, seq = now.seq + (slot === now.slot ? 2 : 1); if (seq >= LAST + 16) throw new Error('Internal safety check: no number left.');
    return this.record(sector, otaRecord(seq, state), { sector, seq, state, slot });
  }
  /** A program into the half that is not the proven one. state: NEW = something for the loader to try once, VALID = the original. Its first sector goes first
   *  and comes last: in between that half has nothing that can start, so the loader passes over it, whatever the record says. Only that last write lets the
   *  program in, and then its record is complete. -> that record */
  async load(now, app, state, progress) {
    const slot = 1 - now.slot, at = SLOTS[slot]; await this.write(at, blank(SECTOR)); await this.write(at + SECTOR, app.subarray(SECTOR), progress);
    const next = await this.point(now, slot, state); await this.write(at, app.subarray(0, SECTOR));
    if (await this.sum(at, app.length) !== md5(app)) throw failed(); return this.chooses(next);
  }
  /** The program that this page brings along: complete, and ours. */
  async fresh() {
    const app = this.pkg.files[this.pkg.manifest.app.file], room = blank(SLOT_SIZE); if (!(app?.length > SECTOR) || app.length > SLOT_SIZE) throw new Error('Internal safety check: wrong program size.');
    room.set(app); const p = await imageInfo(room); if (p?.project !== OUR_PROJECT) throw new Error('Internal safety check: this is not a program of ours.'); return { app, build: p.build };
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
   *  installation was begun before and its receipt names exactly this copy. -> the facts about it, and `now`: the proven program on the frame */
  async matches(image, progress = () => {}) {
    const copy = await verifyCopy(image, this.mac), same = this.holds(image, copy), begun = !!this.receipt, first = 'Please go back to the original software with this copy first, then install.';
    if (this.kind !== 'stock' || this.layout !== 'stock') throw new Error('This frame does not have its original software. Nothing was changed.');
    if (begun && (this.receipt.mac !== this.mac || this.receipt.sha256 !== copy.sha256)) throw new Error('This is not the copy that was saved before the installation was begun on this frame. Please choose that one. Nothing was changed.');
    const now = await this.proven({ same, damaged: begun, own: true, ...begun && { help: first } });
    if (begun) {
      if (await this.sum(0, NVS) !== md5(image.subarray(0, NVS)) || now.slot !== copy.slot || !await same(now.slot, SLOT_SIZE)) throw new Error(`The software on the frame is not where the copy has it. ${first} Nothing was changed.`);
    // A receipt that was cut off while it was written: nothing else can have been changed yet, and that is checked.
    } else if (!await this.equals(image, this.receiptDamaged ? [RECEIPT] : [], progress))
      throw new Error(`The copy is not the same as the memory of the frame now. ${this.receiptDamaged ? 'First remove the damaged note from the frame, then save a new copy' : 'Save a new copy first'}. Nothing was changed.`);
    return { ...copy, now };
  }
  /** (slot, size) -> does this half begin with the original program of the copy? */
  holds(image, copy) { return async (slot, size = copy.size) => await this.sum(SLOTS[slot], size) === md5(image.subarray(SLOTS[copy.slot], SLOTS[copy.slot] + size)); }
  /** First installation. `image`: the saved copy, read back from where it was saved. The original program stays in its half and
   *  starts again by itself if ours does not prove itself. -> { slot, build }: what has to be running afterwards */
  async install(image, progress = () => {}) {
    const ours = await this.fresh(), { now, ...copy } = await this.matches(image, p => progress(p * 0.2));
    if (!this.receipt) {
      this.allow(now, [RECEIPT, SECTOR]);
      await this.write(RECEIPT, makeReceipt({ mac: this.mac, sha256: copy.sha256, size: FLASH_LIMIT, original: copy.version, installed: this.pkg.manifest.version, at: Math.floor(Date.now() / 1000) }));
      this.receipt = readReceipt(await this.read(RECEIPT, SECTOR)); if (this.receipt?.sha256 !== copy.sha256) throw failed();
    }
    this.allow(now, [CFG, CFG_SIZE]); await this.write(CFG, blank(CFG_SIZE));
    const { slot } = await this.load(now, ours.app, NEW, p => progress(0.22 + p * 0.76)); progress(1); return { slot, build: ours.build };
  }
  /** Update: only the program, and only in the half that is not in use. `running`: what the frame itself said just before, over USB:
   *  { slot, build, confirmed }. Without that, or when it does not agree with the loader's records and the program there, nothing is written. */
  async update(progress = () => {}, running) {
    const ours = await this.fresh(); if (this.kind !== 'ours') throw new Error('Our software is not on this frame yet. Use "Install". Nothing was changed.');
    if (this.layout !== 'stock') throw new Error('This frame has a very early version that cannot be updated here (see docs/RESTORE.md). Nothing was changed.');
    if (!running) throw new Error('The frame has to say first which of its programs is running. Connect it, then try again. Nothing was changed.');
    const now = await this.proven({ damaged: true });
    if (!running.confirmed) throw new Error(`The frame says that its last update has not finished yet. ${AGAIN} Nothing was changed.`);
    if (running.slot !== now.slot || now.program.project !== OUR_PROJECT || now.program.build !== running.build)
      throw new Error(`What the frame says about its program and what is in its memory do not agree. Connect the frame again, then try again. Does that change nothing? ${HELP} Nothing was changed.`);
    this.allow(now); const { slot } = await this.load(now, ours.app, NEW, p => progress(p * 0.98)); progress(1); return { slot, build: ours.build };
  }

  /** Everything back to the saved copy, byte for byte. Only the copy named by the receipt is accepted, and the loader and table, which nothing of
   *  ours ever changes, are compared and not written. Cut off at any moment, a proven program starts: the one that was there, until the
   *  original is complete in the other half and has the loader's record; from then on the original.
   *  keep: only for the supervised rescue (docs/RESTORE.md; the page cannot ask for it). Somebody has seen for themselves that the program in this half
   *  works, or that none does ('none'), and also answers for the copy if the frame has lost its receipt. When the command is repeated after a cut, that half
   *  may hold something else by then, so the original, once it is complete, counts more than the number. */
  async restore(image, progress = () => {}, { keep } = {}) {
    const copy = await verifyCopy(image, this.mac), home = copy.slot, same = this.holds(image, copy), part = (o, n) => image.subarray(o, o + n), original = !this.receipt && keep === undefined;
    if (this.receipt && (this.receipt.mac !== this.mac || this.receipt.sha256 !== copy.sha256)) throw new Error('This is not the copy that was saved before our software was installed on this frame. Please choose that one. Nothing was changed.');
    if (original && !await this.equals(image, this.receiptDamaged ? [RECEIPT] : [], progress)) throw new Error(this.kind === 'stock'
      ? 'This frame has its original software already, so nothing has to be taken back. It has changed since this copy was made, and without a complete note on the frame nobody can say whether the copy is the right one. Nothing was changed.'
      : `The note on the frame that names its copy is missing, so nobody can say whether this copy is the right one. ${HELP} Nothing was changed.`);
    if (await this.sum(0, NVS) !== md5(part(0, NVS))) throw new Error('The start program of this frame is not the one in the copy. It is never replaced here (see docs/RESTORE.md). Nothing was changed.');
    // The same as the copy in every byte: what verifyCopy() has decided about the copy's records is decided for the frame too. Only the rest of a note may go.
    if (original) { this.zones = [[RECEIPT, SECTOR]]; await this.write(RECEIPT, part(RECEIPT, SECTOR)); this.changed = true; return progress(1); }      // done, whether something had to be written or not: it may start
    const app = part(SLOTS[home], SLOT_SIZE), rest = [[NVS, NVS_SIZE], [PHY, SLOTS[0] - PHY], [PHOTOS, FLASH_LIMIT - PHOTOS]]; let now, half;
    // Going back may have been cut off before. The original program, byte for byte, needs no record to vouch for it, wherever it is.
    const there = async () => (await same(home) ? home : await same(1 - home) ? 1 - home : undefined);
    if (keep === undefined) try { now = await this.proven({ same, ...this.kind === 'ours' && { repair: `Connect the frame and click "Update now", which repairs this. Then go back. Is that not possible? ${HELP}` } }); } catch (e) {
      if (!(e instanceof Unclear) || (half = await there()) === undefined) throw e;
    } else if ((half = await there()) === undefined) {
      if (keep !== 'none' && !await this.program(keep)) throw new Error(`There is no complete program in half ${keep}. Nothing was changed.`); half = keep === 'none' ? 1 - home : keep;
    }
    this.kind = 'unknown'; now ??= await this.settle(half); this.allow(now, ...rest);      // from here on nobody can say what starts when this is cut off
    let done = 0; const total = FLASH_LIMIT - NVS + SLOT_SIZE, shown = n => p => progress(Math.min(0.99, (done + p * n) / total)), put = async (o, data) => { await this.write(o, data, shown(data.length)); done += data.length; };
    const move = async () => { now = await this.load(now, app, VALID, shown(SLOT_SIZE)); this.allow(now, ...rest); done += SLOT_SIZE; };
    // What belongs to the original comes before it can start again, so that it never sees half of its settings. Ours does not use them.
    for (let o = PHOTOS; o < FLASH_LIMIT; o = (o + M) & -M) await put(o, part(o, Math.min(M - o % M, FLASH_LIMIT - o)));
    await put(NVS, part(NVS, NVS_SIZE)); await put(PHY, part(PHY, SECTOR));
    if (!await same(now.slot, now.slot === home ? SLOT_SIZE : copy.size)) await move();        // if ours is where the original belongs, the original steps aside first
    if (now.slot !== home) await move();
    await put(CFG, part(CFG, CFG_SIZE));
    if (md5(this.ota) !== md5(part(OTADATA, 2 * SECTOR))) {
      // The copy's own records. Both name the original's half until the last one is replaced, and nothing can start in the other half meanwhile.
      await this.write(SLOTS[1 - home], blank(SECTOR)); if (now.sector === copy.sector) { now = await this.point(now, home, VALID); this.allow(now, ...rest); }
      now = await this.record(copy.sector, part(OTADATA + copy.sector * SECTOR, SECTOR), { slot: home, state: VALID }); this.zones.push([OTADATA, 2 * SECTOR]);
      now = await this.record(1 - copy.sector, part(OTADATA + (1 - copy.sector) * SECTOR, SECTOR), { slot: home, state: VALID, sector: copy.sector });
    }
    await put(SLOTS[1 - home], part(SLOTS[1 - home], SLOT_SIZE));
    if (!await this.equals(image, [RECEIPT])) throw new Error('The final check failed. Please go back to the original software once more.');
    await this.write(RECEIPT, part(RECEIPT, SECTOR));                          // last: until here the copy can be recognised again
    progress(1);
  }
  /** Only for going back: this half holds the original program (or the one to keep), but the start records are of no use. First nothing in the other half
   *  can start any more, so from there on the records do not matter. Then they are made new, like the loader does it on a new frame. */
  async settle(slot) {
    this.zones = [[SLOTS[1 - slot], SLOT_SIZE], [OTADATA, 2 * SECTOR]];
    await this.write(SLOTS[1 - slot], blank(SECTOR)); await this.write(OTADATA + SECTOR, blank(SECTOR));
    return this.point({ sector: 1, seq: 0, slot: 1 }, slot, VALID);
  }

  /** An installation that is cut off while it writes its note, the very first thing it does, leaves the rest of a note that names no copy; so does going
   *  back, which erases the note as the very last thing. The original software runs then and changes its own data, so no copy fits any more. This takes the
   *  rest away, and a new copy can be made. Only if everything shows that it is one of these two moments: the original program starts, and there is
   *  no trace of ours, neither its program (or the rest of one) nor its settings. A complete note is never touched. */
  async clearReceipt() {
    const no = t => { throw new Error(`The note on the frame cannot be removed: ${t}. ${HELP} Nothing was changed.`); };
    if (!this.receiptDamaged) no(this.receipt ? 'it is complete, and it names the copy that belongs to this frame' : 'there is none');
    if (this.layout !== 'stock') no('the memory of the frame is not divided like the original');
    const now = await this.proven({ own: true }), other = await this.program(1 - now.slot);
    if (now.program.project !== STOCK_PROJECT) no('the program that starts is not the original one');
    if (!isBlank(await this.read(CFG, CFG_SIZE))) no('there are settings of our software on the frame');
    if (other ? other.project === OUR_PROJECT : await this.sum(SLOTS[1 - now.slot], SLOT_SIZE) !== md5(blank(SLOT_SIZE))) no(`the other half of the memory holds ${other ? 'our program' : 'the rest of a program'}`);
    this.zones = [[RECEIPT, SECTOR]]; await this.write(RECEIPT, blank(SECTOR)); this.zones = [];
    this.changed = false; await this.identify();                               // now it is as if nothing had been begun
  }

  /** Start the software and release the port. Registers are only touched on a frame that was recognised. -> was it told to start? */
  async finish() {
    let ok = true;
    if (this.mac) try { await this.loader.writeReg(0x600080F4, 0, 1); } catch { /* clears "always start the loader", normally not set */ }
    try { this.transport.restarted = null; await this.transport.setDTR(false); await this.transport.setRTS(true); await sleep(100); await this.transport.setRTS(false); await sleep(50); } catch { ok = false; /* unplugged */ }
    try { await this.transport.disconnect(); } catch { /* unplugged */ }
    return ok;
  }
}
