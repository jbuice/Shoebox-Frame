// SPDX-License-Identifier: MIT
// tools/ppflash.mjs without a frame: `SIM_FLASH=file node --import .../simport.mjs tools/ppflash.mjs ...` talks to a simulated one. Its memory is kept in the
// file from one run to the next, and file.held says that it waits in its loader. The module that opens the real serial port is replaced by this one, so it cannot be reached.
import { registerHooks } from 'node:module';
import { existsSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { constants, inflateSync } from 'node:zlib';
import { FakeApp, SimFrame } from './frame.mjs';
import { S, SLOTS, says, start } from './sim.mjs';
registerHooks({ resolve: (spec, ctx, next) => (spec === './serialport.mjs' ? { url: import.meta.url, shortCircuit: true } : next(spec, ctx)) });

const file = process.env.SIM_FLASH; let held = existsSync(file + '.held');
class Frame extends SimFrame {
  /** A program that does not work crashes at once, until the loader gives it up. */
  boot() {
    let p; if (held) { held = false; this.loader = true; return; } this.boots++; this.loader = false; this.app = null; this.log = '';
    for (let i = 0; i < 6 && !p?.works; i++) { p = start(this.flash); this.log += p ? `rst:0x1 (POWERON)\nI (52) boot: Loaded app from partition at offset 0x${SLOTS[p.slot].toString(16)}\nI (90) app_init: Project name:     ${p.project}\nI (95) app_init: App version:      ${p.version}\n${p.works ? '' : 'bench: a bad update\nabort() was called\n'}` : 'E (52) boot: No bootable app partitions in the partition table\n'; }
    p?.confirm(); if (p?.project === 'picpak_family') { const s = says(this.flash); this.app = new FakeApp(this.mac, { build: s.build, partition: 'ota_' + s.slot, update: s.confirmed ? 'confirmed' : 'trial' }); }
  }
  /** A hard reset right now. What is being erased or written stays half done. */
  cut() {
    const j = this.job, f = this.flash.b; this.job = null;
    if (j && !j.parts.length) f.fill(0xA5, j.at + 100, j.at + 1500); else if (j && j.parts.length < j.left) { f.fill(0xFF, j.at, j.at + Math.ceil(j.size / S) * S); inflateSync(Buffer.concat(j.parts), { finishFlush: constants.Z_SYNC_FLUSH }).copy(f, j.at); }
    this.boot();
  }
}
export class BridgePort extends EventTarget {
  constructor() {
    super(); this.readable = this.writable = null; const f = this.frame = new Frame(process.env.SIM_MAC || 'AA:BB:CC:DD:EE:FF', readFileSync(file)); process.on('exit', () => { writeFileSync(file, f.flash.b); f.loader ? writeFileSync(file + '.held', '') : rmSync(file + '.held', { force: true }); });
    this.bridge = { call: async op => { if (op === 'cut') { f.cut(); this.tap?.(Buffer.from(f.log)); } }, stop() {} };
  }
  getInfo() { return { usbVendorId: 0x303A, usbProductId: 0x1001 }; }
  async open() {
    this.readable = new ReadableStream({ start: c => { this.ctl = c; } });
    this.writable = new WritableStream({ write: async b => { const f = this.frame, out = f.handle(b), { boots } = f; if (f.loader && f.job && !f.job.parts.length) await new Promise(r => setTimeout(r, 40)); if (out.length && boots === f.boots) this.ctl.enqueue(Uint8Array.from(out)); } });      // erasing takes a moment
  }
  async close() { this.readable = this.writable = null; }
  async setSignals(s) { this.frame.signals({ dtr: s.dataTerminalReady, rts: s.requestToSend }); }
}
