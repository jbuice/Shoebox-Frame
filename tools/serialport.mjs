// SPDX-License-Identifier: MIT
// A Web Serial port for Node.js on top of bridge.py, so that tools use exactly the code of the page.
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { fileURLToPath } from 'node:url';
import os from 'node:os';

/** Starts bridge.py: call(op, more) -> promise with its answer; onEvent({ event, data }) */
export function bridge(onEvent) {
  const py = spawn(process.env.PY || os.homedir() + '/.local/share/espenv/bin/python', [fileURLToPath(new URL('bridge.py', import.meta.url))], { stdio: ['pipe', 'pipe', 'inherit'] }), open = new Map(); let n = 0;
  createInterface({ input: py.stdout }).on('line', l => { const m = JSON.parse(l); if (m.event) return onEvent(m); const j = open.get(m.id); open.delete(m.id); m.error ? j.no(new Error(m.error)) : j.yes(m.ok ?? m); });
  let gone = null; const end = why => { gone ??= new Error('bridge.py has ended: ' + why); for (const j of open.values()) j.no(gone); open.clear(); };       // nobody waits for it forever
  py.on('error', e => end(e.message)); py.on('exit', (code, signal) => end(signal || 'exit code ' + code)); py.stdin.on('error', () => {});
  return { call: (op, more = {}) => new Promise((yes, no) => { if (gone) return no(gone); open.set(++n, { yes, no }); py.stdin.write(JSON.stringify({ id: n, op, ...more }) + '\n'); }), stop: () => py.kill() };
}
/** mac: the address of the frame whose port is open. bridge.py opens no other one, and nothing here can say otherwise. */
export class BridgePort extends EventTarget {
  constructor() { super(); this.readable = this.writable = null; this.bridge = bridge(m => { try { if (m.event === 'data') { this.tap?.(Buffer.from(m.data, 'base64')); this.ctl.enqueue(new Uint8Array(Buffer.from(m.data, 'base64'))); } else { const c = this.ctl; this.readable = this.writable = null; c.error(new Error('The device has been lost.')); } } catch { /* closed */ } }); }
  getInfo() { return { usbVendorId: 0x303A, usbProductId: 0x1001 }; }
  async open() { this.mac = (await this.bridge.call('open')).mac; this.readable = new ReadableStream({ start: c => { this.ctl = c; } }); this.writable = new WritableStream({ write: b => this.bridge.call('write', { data: Buffer.from(b).toString('base64') }) }); }
  async close() { this.readable = this.writable = null; await this.bridge.call('close'); }
  async setSignals(s) { await this.bridge.call('signals', { dtr: s.dataTerminalReady, rts: s.requestToSend }); }
}
