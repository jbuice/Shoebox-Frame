// SPDX-License-Identifier: MIT
// What does the panel do while the chip is in its loader, and does the reset pin end it? (finding Q4 of the fourth review; docs/DESIGN.md, section 9)
//   node tests/measure/panel_in_loader.mjs TREE [drawing] [leave]
// Reads and writes registers of the chip only, nothing in the flash. TREE is a checkout of version 1.3.0: from 1.4 on the library holds the panel in its reset by itself, and refuses to go
// into the loader while something is being drawn. drawing: six seconds into a refresh. leave: the pins are left alone, as 1.3 did. Log: docs/evidence/measured/panel-in-loader.txt
const [tree, ...how] = process.argv.slice(2), P = tree.replace(/\/?$/, '/');
const { BridgePort } = await import(P + 'tools/serialport.mjs');
const { Flasher } = await import(P + 'web/src/flasher.js');
const { SerialLink } = await import(P + 'web/src/link.js');
const sleep = ms => new Promise(r => setTimeout(r, ms)), hex = v => '0x' + (v >>> 0).toString(16).padStart(8, '0');
const port = new BridgePort(), drawing = how.includes('drawing'), leave = how.includes('leave'); await port.open(); await port.close(); const ALLOWED = port.mac; if (!ALLOWED) throw new Error('REFUSED: the port does not say which frame this is');
const link = new SerialLink(port, () => {}), c = await link.open();
let i = await c.hello(8000); if (i.mac !== ALLOWED) throw new Error('REFUSED: other frame');
console.log('software', i.fw, i.build, 'photos', i.photos, 'busy', i.busy, 'pending', i.pending);
if (drawing) {
  await c.showInfo();
  for (let k = 0; k < 40 && !(await c.info()).busy; k++) await sleep(100);
  await sleep(6000); i = await c.info(); console.log('six seconds into the refresh: busy', i.busy, 'pending', i.pending);
}
await link.close();
const f = new Flasher(port, { manifest: { app: { file: 'x' } }, files: {} }), t0 = Date.now();
const o = await f.open(ALLOWED); console.log('in the loader after', Date.now() - t0, 'ms:', o.mac === ALLOWED, o.kind);
const l = f.loader, R = { OUT: 0x60004004, OUT_W1TC: 0x6000400C, ENABLE: 0x60004020, ENABLE_W1TS: 0x60004024, IN: 0x6000403C, FUNC10: 0x6000457C, MUX10: 0x6000902C, MUX20: 0x60009054 };
const look = async t => { const v = await l.readReg(R.IN); console.log(String(Date.now() - t0).padStart(6), 'ms', t.padEnd(34), 'IN', hex(v), 'RST(10)', v >>> 10 & 1, 'BUSY(20)', v >>> 20 & 1); };
console.log('before: MUX10', hex(await l.readReg(R.MUX10)), 'FUNC10', hex(await l.readReg(R.FUNC10)), 'ENABLE', hex(await l.readReg(R.ENABLE)), 'MUX20', hex(await l.readReg(R.MUX20)));
await l.writeReg(R.MUX20, (await l.readReg(R.MUX20)) | 1 << 9);            // input of BUSY on, to see it
for (let k = 0; k < 4; k++) { await look('loader, pins untouched'); await sleep(500); }
if (!leave) {
  await l.writeReg(R.OUT_W1TC, 1 << 10); await l.writeReg(R.FUNC10, 128);
  const m = await l.readReg(R.MUX10); await l.writeReg(R.MUX10, (m & ~(7 << 12)) | 1 << 12 | 1 << 9); await l.writeReg(R.ENABLE_W1TS, 1 << 10);
  console.log('after:  MUX10', hex(await l.readReg(R.MUX10)), 'FUNC10', hex(await l.readReg(R.FUNC10)), 'ENABLE', hex(await l.readReg(R.ENABLE)), 'OUT', hex(await l.readReg(R.OUT)));
}
for (let k = 0; k < 5; k++) { await look(leave ? 'pins still untouched' : 'reset pin held low'); await sleep(leave ? 4000 : 500); }
await f.finish(); console.log('restarted');
await sleep(1500);
const link2 = new SerialLink(port, () => {}), c2 = await link2.open(); i = await c2.hello(10000);
console.log('software again', i.fw, 'photos', i.photos, 'store', i.store, 'settings_ok', i.settings_ok, 'busy', i.busy, 'pending', i.pending, 'reset', i.reset);
for (let k = 0; k < 60 && (i.busy || i.pending); k++) { await sleep(1000); i = await c2.info(); }
console.log('at the end: busy', i.busy, 'pending', i.pending, 'shown', i.shown === 0xFFFFFFFE ? 'info page' : 'a photo', 'panel', JSON.stringify(i.panel), 'crashes', i.crashes);
await link2.close(); port.bridge.stop(); process.exit(0);
