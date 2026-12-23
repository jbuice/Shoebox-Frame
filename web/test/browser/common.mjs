// SPDX-License-Identifier: MIT
// Shared parts of the browser tests. Playwright is taken from the directory in $PLAYWRIGHT_DIR (default ~/esp/pw).
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';
import os from 'node:os';
import { existsSync } from 'node:fs';
import { bridge } from '../../../tools/serialport.mjs';
const { chromium } = createRequire((process.env.PLAYWRIGHT_DIR || os.homedir() + '/esp/pw') + '/x.js')('playwright');
// Chromium's system libraries, unpacked without administrator rights (docs/DEVELOPER.md); not needed where they are installed
const lib = os.homedir() + '/esp/debs/root/usr/lib/x86_64-linux-gnu', LIBS = existsSync(lib) ? { LD_LIBRARY_PATH: [lib, process.env.LD_LIBRARY_PATH].filter(Boolean).join(':') } : {};
export const at = f => fileURLToPath(new URL(f, import.meta.url));
export const fixture = f => at('../fixtures/' + f);
const t0 = Date.now();
export const log = (...a) => console.log(((Date.now() - t0) / 1000).toFixed(1).padStart(6), ...a);
export const check = (ok, what) => { log(ok ? 'ok  ' : 'FAIL', what); if (!ok) throw new Error(what); };

export async function openPage(init, opts = {}) {
  const browser = await chromium.launch({ env: { ...process.env, ...LIBS } }), context = await browser.newContext({ viewport: { width: 1280, height: 900 }, acceptDownloads: true, ...opts }), page = await context.newPage();
  const requests = [], errors = [];
  page.on('request', r => { if (!/^(data|blob):/.test(r.url())) requests.push(r.url()); });
  page.on('pageerror', e => errors.push(String(e))); page.on('console', m => { if (m.type() === 'error' || process.env.VERBOSE) { log('console', m.type(), m.text().slice(0, 300)); if (m.type() === 'error') errors.push(m.text()); } });
  if (init) await init(page);
  await page.goto('file://' + (process.env.PAGE || at('../../picpak.html'))); await page.waitForSelector('body[data-ready]');
  return { browser, page, requests, errors };
}

/** navigator.serial backed by the real unit (tools/bridge.py). */
export async function realSerial(page) {
  const { call, stop } = bridge(m => { page.evaluate(m => window.__serial(m), m).catch(() => {}); });
  await page.exposeFunction('__bridge', (op, more) => call(op, more));
  await page.addInitScript(() => {
    const enc = b => { let s = ''; for (let i = 0; i < b.length; i += 8192) s += String.fromCharCode(...b.subarray(i, i + 8192)); return btoa(s); }, dec = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));
    let ctl; const port = Object.assign(new EventTarget(), {
      readable: null, writable: null, getInfo: () => ({ usbVendorId: 0x303A, usbProductId: 0x1001 }),
      async open() { if (port.readable) throw new DOMException('The port is already open.', 'InvalidStateError'); await __bridge('open', {}); port.readable = new ReadableStream({ start(c) { ctl = c; } }); port.writable = new WritableStream({ write: b => __bridge('write', { data: enc(b) }) }); },
      async close() { if (port.readable?.locked || port.writable?.locked) throw new TypeError('Cannot close a locked port'); port.readable = port.writable = null; await __bridge('close', {}); },
      async setSignals(s) { await __bridge('signals', { dtr: s.dataTerminalReady, rts: s.requestToSend }); } });
    window.__serial = m => { try { if (m.event === 'data') ctl.enqueue(dec(m.data)); else { const c = ctl; port.readable = port.writable = null; c.error(new DOMException('The device has been lost.', 'NetworkError')); } } catch { /* closed */ } };
    let allowed = !!window.__knownPort; const serial = Object.assign(new EventTarget(), { getPorts: async () => (allowed && await __bridge('present', {}) ? [port] : []), requestPort: async () => { if (!await __bridge('present', {})) throw new DOMException('No port selected by the user.', 'NotFoundError'); allowed = true; return port; } });
    Object.defineProperty(navigator, 'serial', { value: serial });
  });
  return { call, stop };
}
/** Colours of a canvas as counts per colour, and its size. */
export const canvasStats = (page, sel) => page.$eval(sel, c => { const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data, n = {}; for (let i = 0; i < d.length; i += 4) { const k = d[i] + ',' + d[i + 1] + ',' + d[i + 2]; n[k] = (n[k] || 0) + 1; } return { w: c.width, h: c.height, colours: n }; });
