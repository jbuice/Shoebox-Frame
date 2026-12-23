#!/usr/bin/env node
// SPDX-License-Identifier: MIT
// tools/bridge.py with a simulated chip in the place of the frame: its loader, its flash in the file $SIM_FLASH, and what our software says about itself (no photos). For the
// parts of web/test/browser/device.mjs that write programs; tests/simulated_cycle.sh runs them. No port is opened. What it cannot show: times, and how the real loader behaves.
import { createInterface } from 'node:readline';
import { BridgePort } from '../web/test/helpers/simport.mjs';
const port = new BridgePort(), say = m => process.stdout.write(JSON.stringify(m) + '\n'); let hold = false, open = null;
process.on('SIGTERM', () => process.exit(0));                                             // the simulated port writes its flash into the file at the end
const OPS = {
  present: () => true,
  open: async () => {
    await port.open(); const reader = port.readable.getReader(); open = { reader, writer: port.writable.getWriter() };
    (async () => { for (;;) { const { value, done } = await reader.read(); if (done) return; say({ event: 'data', data: Buffer.from(value).toString('base64') }); } })().catch(() => {});
  },
  write: m => open.writer.write(Buffer.from(m.data, 'base64')),
  hold: m => { hold = m.on; },                                                            // the reset lines do nothing for a while, as in bridge.py
  signals: m => (hold ? undefined : port.setSignals({ dataTerminalReady: m.dtr, requestToSend: m.rts })),
  cut: () => port.bridge.call('cut'),
  close: async () => { const o = open; open = null; if (o) { await o.reader.cancel().catch(() => {}); o.reader.releaseLock(); o.writer.releaseLock(); await port.close(); } },
};
let last = Promise.resolve();                                                             // one after the other, like the real one
createInterface({ input: process.stdin }).on('line', l => { last = last.then(async () => { const m = JSON.parse(l), r = { id: m.id }; try { r.ok = await OPS[m.op](m) ?? null; } catch (e) { r.error = String(e.message || e); } say(r); }); }).on('close', () => process.exit(0));
