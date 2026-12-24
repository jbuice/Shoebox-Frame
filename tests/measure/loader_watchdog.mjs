// SPDX-License-Identifier: MIT
// How long does a frame that was taken into its loader stay there? (docs/DESIGN.md, section 8)
//   node tests/measure/loader_watchdog.mjs TREE bare [MINUTES]    this program does nothing to the watchdog of the chip. TREE: the checkout whose library is used
//   node tests/measure/loader_watchdog.mjs TREE feed [MINUTES]    it feeds it every 30 s
// Reads and writes registers of the chip only, nothing in the flash. The library of 1.4.0 sets the watchdog and feeds it by itself; the first log was made with the one of commit 1bd4589, which left it alone.
// Log: docs/evidence/measured/loader-left-alone.txt. The test for every version is tests/left_alone.py
const [tree, how, minutes = '14'] = process.argv.slice(2), P = tree.replace(/\/?$/, '/');
const { BridgePort } = await import(P + 'tools/serialport.mjs');
const { Installer } = await import(P + 'web/src/installer.js');
const { hold } = await import(P + 'web/src/approach.js');
const { SerialLink } = await import(P + 'web/src/link.js');
const sleep = ms => new Promise(r => setTimeout(r, ms)), hex = v => '0x' + (v >>> 0).toString(16).padStart(8, '0'), say = (...x) => console.log(((Date.now() - t0) / 1000).toFixed(1).padStart(7), ...x);
let t0 = Date.now();
const port = new BridgePort(); await port.open(); await port.close(); const expect = port.mac; if (!expect) throw new Error('REFUSED: the port does not say which frame this is');
const ask = async () => { const link = new SerialLink(port); try { const c = await link.open(), i = await c.hello(10000); return { link, c, i }; } catch (e) { await link.close(); throw e; } };
let { link, c, i } = await ask(); if (i.mac !== expect) throw new Error('REFUSED: another frame');
say('program', i.fw, i.build, 'crashes', i.crashes, 'reset', i.reset, 'store', i.store, 'photos', i.photos);
const running = await hold(c); await link.close();
const f = new Installer(port, { manifest: { app: { file: 'x' } }, files: {} }, () => {}); await f.open({ expect, running }); t0 = Date.now(); say('in the loader');
const l = f.loader, R = { CONFIG0: 0x60008090, CONFIG1: 0x60008094, FEED: 0x600080A4, KEY: 0x600080A8, SUPER: 0x600080AC, RESET: 0x60008038 };
for (const [n, a] of Object.entries(R)) if (n !== 'FEED') say('register', n.padEnd(8), hex(await l.readReg(a)));
let gone = 0;
for (let k = 1; Date.now() - t0 < +minutes * 60000; k++) {
  await sleep(5000);
  try { await l.readReg(0x6000403C); } catch (e) { gone = Date.now(); say('the loader does not answer any more:', e.message); break; }
  if (how === 'feed' && k % 6 === 0) { await l.writeReg(R.KEY, 0x50D83AA1); await l.writeReg(R.FEED, 0x80000000); await l.writeReg(R.KEY, 0); }
  if (k % 12 === 0) say('the loader answers', how === 'feed' ? '(fed every 30 s)' : '');
}
if (!gone) say('still in the loader after', minutes, 'minutes; now it is told to start');
await f.finish().catch(e => say('finish:', e.message));
for (const end = Date.now() + 40000; Date.now() < end; await sleep(1000)) try { ({ link, c, i } = await ask()); break; } catch { i = null; }
if (i) { say('program', i.fw, i.build, 'crashes', i.crashes, 'reset', i.reset, 'store', i.store, 'settings_ok', i.settings_ok, 'update', i.update, 'panel', JSON.stringify(i.panel)); await link.close(); } else say('no program answers');
port.bridge.stop(); process.exit(i ? 0 : 1);
