// SPDX-License-Identifier: MIT
// tools/ppflash.mjs without a frame: `SIM_FLASH=file node --import .../simport.mjs tools/ppflash.mjs ...` talks to a simulated one. Its memory is kept in the
// file from one run to the next, and file.held says that it waits in its loader, how long its watchdog lets it, and for how long that has not been fed. The module that opens the real serial port is replaced by this one, so it cannot be reached.
// SIM_MAC: the address of the frame at the port, if it is not the one that may be opened. SIM_PORT: the address of the one that may be opened, if it is to look like a real one. SIM_BUSY: so many ms our program draws from now on. SIM_LOADER=new: nobody has tried our software with its start program.
// SIM_WORN=0x3a0000,0x4c000: these places of its memory take nothing any more.
// SIM_CLOCK=1: time only goes on when nothing else is left to do, so what has to go by goes by at once, and nothing depends on what else this computer has to do.
// SIM_BAD=dog: its loader refuses every question about its watchdog. SIM_BAD=dog,lines: and in its loader it does not notice any more what the lines of the port do.
import { registerHooks } from 'node:module';
import { createHash } from 'node:crypto';
import { existsSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { constants, inflateSync } from 'node:zlib';
import { Clock } from './clock.mjs';
import { SimFrame, SimPort } from './frame.mjs';
import { LOADER, MAC, S, SLOTS, outcome, wear } from './sim.mjs';
import { KNOWN_LOADERS } from '../../src/installer.js';
registerHooks({ resolve: (spec, ctx, next) => (spec === './serialport.mjs' ? { url: import.meta.url, shortCircuit: true } : next(spec, ctx)) });
if (process.env.SIM_CLOCK) new Clock().install().goes();
if (process.env.SIM_LOADER !== 'new') KNOWN_LOADERS.add(createHash('sha256').update(LOADER).digest('hex'));

const BAD = (process.env.SIM_BAD || '').split(','), file = process.env.SIM_FLASH; let held = existsSync(file + '.held');
class Frame extends SimFrame {
  /** Every start is in the log, also those of a program that does not work, until the loader gives it up. */
  boot() {
    if (held) { held = false; this.loader = true; return; }
    this.log = outcome(this.flash, this.mac).map(p => `rst:0x1 (POWERON)\nI (52) boot: Loaded app from partition at offset 0x${SLOTS[p.slot].toString(16)}\nI (90) app_init: Project name:     ${p.project}\nI (95) app_init: App version:      ${p.version}\n${p.works ? '' : 'bench: a bad update\nabort() was called\n'}`).join('')
      || 'E (52) boot: No bootable app partitions in the partition table\n'; super.boot();
  }
  /** Our program never has to be restarted while it draws. */
  signals(s) { const was = this.loader; if (was && BAD.includes('lines')) { Object.assign(this.lines, { dtr: s.dtr ?? this.lines.dtr, rts: s.rts ?? this.lines.rts }); return; } super.signals(s); if (this.loader && !was && this.app?.info.busy) console.log('TORN: restarted while it draws'); }
  /** A hard reset right now. What is being erased or written stays half done. */
  cut() {
    const j = this.job, f = this.flash.b; this.job = null;
    if (j && !j.parts.length) f.fill(0xA5, j.at + 100, j.at + 1500); else if (j && j.parts.length < j.left) { f.fill(0xFF, j.at, j.at + Math.ceil(j.size / S) * S); inflateSync(Buffer.concat(j.parts), { finishFlush: constants.Z_SYNC_FLUSH }).copy(f, j.at); }
    this.boot();
  }
}
/** mac: the frame that may be opened. */
export class BridgePort extends SimPort {
  constructor() {
    super(new Frame(process.env.SIM_MAC || MAC, readFileSync(file))); const f = this.frame; process.on('exit', () => { const ago = Date.now() - f.dog.fed; writeFileSync(file, f.flash.b); f.loader ? writeFileSync(file + '.held', JSON.stringify({ seconds: f.dog.seconds, ago })) : rmSync(file + '.held', { force: true }); });
    if (process.env.SIM_WORN) wear(f.flash, new Map(process.env.SIM_WORN.split(',').map(o => [Number(o), 'nothing'])));
    if (BAD.includes('dog')) { const { command } = f; f.command = p => (p[1] > 0x08 && p[1] < 0x0B && [0x60008090, 0x60008094, 0x600080A4, 0x600080A8].includes(p.readUInt32LE(8)) ? [0xC0, 1, p[1], 4, 0, 0, 0, 0, 0, 1, 5, 0, 0, 0xC0] : command.call(f, p)); }
    if (process.env.SIM_BUSY && f.app) { f.app.holds = true; f.app.draw(7); setTimeout(() => f.app.finish(), +process.env.SIM_BUSY).unref(); }
    this.bridge = { call: async op => { if (op === 'cut') { f.cut(); this.tap?.(Buffer.from(f.log)); } }, stop() {} };
  }
  pace(f) { return f.loader && f.job && !f.job.parts.length ? 40 : 0; }      // erasing takes a moment
  async open() { await super.open(); this.mac = process.env.SIM_PORT || MAC; }
}
