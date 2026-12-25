// SPDX-License-Identifier: MIT
// Shared parts of the browser tests. Playwright is taken from the directory in $PLAYWRIGHT_DIR (default ~/esp/pw).
import { createRequire } from 'node:module';
import { fileURLToPath } from 'node:url';
import os from 'node:os';
import { existsSync, mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { crc32 } from 'node:zlib';
import { bridge } from '../../../tools/serialport.mjs';
const { chromium } = createRequire((process.env.PLAYWRIGHT_DIR || os.homedir() + '/esp/pw') + '/x.js')('playwright');
// Chromium's system libraries, unpacked without administrator rights (docs/OWNER_GUIDE.md); not needed where they are installed
const lib = os.homedir() + '/esp/debs/root/usr/lib/x86_64-linux-gnu', LIBS = existsSync(lib) ? { LD_LIBRARY_PATH: [lib, process.env.LD_LIBRARY_PATH].filter(Boolean).join(':') } : {};
export const at = f => fileURLToPath(new URL(f, import.meta.url));
export const fixture = f => at('../fixtures/' + f);
const t0 = Date.now();
export const log = (...a) => console.log(((Date.now() - t0) / 1000).toFixed(1).padStart(6), ...a);
export const check = (ok, what) => { log(ok ? 'ok  ' : 'FAIL', what); if (!ok) throw new Error(what); };

/** The browser did not do its part, or ran out of memory: that says nothing about the page, good or bad. */
export class Infrastructure extends Error {}
/** file: which of the two pages. $PAGE takes any other file in its place. $SCALE, $SCHEME (dark) and $STILL (nothing moves): for pictures. edit(html): the page with something else in its data. inside: a browser that is open already; the page gets a memory of its own in it. `broken`: what the browser died of. */
export async function openPage(init, { file = 'picpak.html', edit, inside, ...opts } = {}) {
  const browser = inside ?? await chromium.launch({ env: { ...process.env, ...LIBS } }).catch(e => { throw new Infrastructure('the browser does not start: ' + e.message.split('\n')[0]); });
  const context = await browser.newContext({ viewport: { width: 1280, height: 900 }, deviceScaleFactor: +process.env.SCALE || 1, colorScheme: process.env.SCHEME || 'light', reducedMotion: process.env.STILL ? 'reduce' : 'no-preference', acceptDownloads: true, ...opts }), page = await context.newPage();
  const requests = [], errors = [], o = { browser, page, requests, errors, broken: '' };
  page.on('crash', () => { o.broken = 'the page crashed'; }); browser.on('disconnected', () => { o.broken ||= 'the browser ended'; });
  page.on('request', r => { if (!/^(data|blob):/.test(r.url())) requests.push(r.url()); });
  page.on('pageerror', e => errors.push(String(e))); page.on('console', m => { if (m.type() === 'error' || process.env.VERBOSE) { log('console', m.type(), m.text().slice(0, 300)); if (m.type() === 'error') errors.push(m.text()); } });
  if (init) await init(page);
  let path = process.env.PAGE || at('../../' + file); if (edit) { const dir = mkdtempSync(os.tmpdir() + '/picpak-page.'); browser.on('disconnected', () => rmSync(dir, { recursive: true, force: true })); writeFileSync(dir + '/picpak.html', edit(readFileSync(path, 'utf8'))); path = dir + '/picpak.html'; }
  await page.goto('file://' + path); await page.waitForSelector('body[data-ready]');
  return o;
}

/** In a window of 1280 x 640, not scrolled: is the warning `care` in `box` seen, whole and above the ring, all the time that the ring is there? And what is the most that the ring or the title of the window has said? -> look() gives { n, hidden, most } */
export const watchRing = async (page, box, care) => {
  await page.setViewportSize({ width: 1280, height: 640 });
  await page.evaluate(([box, care]) => {
    const w = window.__ring = { n: 0, hidden: '', most: 0, low: 0 }, at = e => e.getBoundingClientRect(); setInterval(() => {
      const b = document.querySelector(box), ring = b.querySelector('.ring'), c = at(b.querySelector(care)), r = at(ring); if (!r.height) return; w.n++; w.low = Math.max(w.low, Math.round(r.bottom));
      if (scrollY || c.top < at(document.querySelector('header')).bottom || c.bottom > innerHeight || c.bottom > r.top) w.hidden = `the warning from ${c.top} to ${c.bottom}, the ring from ${r.top}, scrolled by ${scrollY}`;
      w.most = Math.max(w.most, +getComputedStyle(ring).getPropertyValue('--pct'), 100 * ring.querySelector('progress').getAttribute('value'), parseInt(document.title) || 0);
    }, 20);
  }, [box, care]);
  return () => page.evaluate(() => window.__ring);
};

/** navigator.serial backed by the real unit (tools/bridge.py). */
export async function realSerial(page) {
  const traffic = { out: [], in: [] };
  const { call, stop } = bridge(m => { if (m.event === 'data') traffic.in.push(Buffer.from(m.data, 'base64')); page.evaluate(m => window.__serial(m), m).catch(() => {}); });
  call('present').catch(e => { if (/exit code 2$/.test(e.message)) process.exit(2); });      // NOT RUN, and it has said why
  await page.exposeFunction('__bridge', (op, more) => { if (op === 'write') traffic.out.push(Buffer.from(more.data, 'base64')); return call(op, more); });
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
  return { call, stop, traffic };
}
/** The photos that went over the cable, put together from the packets themselves: sent[crc] and read[id], 30,000 bytes each. */
export function photosOnTheWire({ out, in: back }) {
  const packets = chunks => { const b = Buffer.concat(chunks), r = []; for (let i = 0; (i = b.indexOf('a55a', i, 'hex')) >= 0;) { const n = i + 8 <= b.length ? b.readUInt16LE(i + 6) : 1 << 16; if (n <= 4200 && i + 12 + n <= b.length && crc32(b.subarray(i + 2, i + 8 + n)) === b.readUInt32LE(i + 8 + n)) { r.push({ type: b[i + 3], seq: b.readUInt16LE(i + 4), data: b.subarray(i + 8, i + 8 + n) }); i += 12 + n; } else i++; } return r; };
  const sent = new Map(), read = new Map(), asked = new Map(); let now;
  for (const p of packets(out)) { if (p.type === 0x10) sent.set(p.data.readUInt32LE(4), now = Buffer.alloc(30000)); if (p.type === 0x11) p.data.copy(now, p.data.readUInt32LE(0), 4); if (p.type === 0x21) asked.set(p.seq, [p.data.readUInt32LE(0), p.data.readUInt32LE(4)]); }
  for (const p of packets(back)) if (p.type === 0xA1 && p.data[0] === 0 && asked.has(p.seq)) { const [id, o] = asked.get(p.seq); if (!read.has(id)) read.set(id, Buffer.alloc(30000)); p.data.copy(read.get(id), o, 1); }
  return { sent, read };
}
/** Memory that the browser uses, all its processes together, in MB; what they share is counted once (PSS). Looks every 50 ms. -> { now(), peak() }; peak() begins anew */
export function memory() {
  const look = () => {
    const parent = new Map(); for (const d of readdirSync('/proc').filter(d => +d)) try { const s = readFileSync(`/proc/${d}/stat`, 'latin1'); parent.set(+d, +s.slice(s.lastIndexOf(')') + 2).split(' ')[1]); } catch { /* ended */ }
    let sum = 0; for (let [pid] of parent) { const me = pid; while (pid && pid !== process.pid) pid = parent.get(pid); if (pid && me !== pid) try { sum += +/^Pss:\s+(\d+)/m.exec(readFileSync(`/proc/${me}/smaps_rollup`, 'latin1'))[1]; } catch { /* ended */ } } return sum / 1024;
  };
  let most = 0; const t = setInterval(() => { most = Math.max(most, look()); }, 50); t.unref(); return { now: look, peak: () => { const p = Math.max(most, look()); most = 0; return p; } };
}
/** Colours of a canvas as counts per colour, and its size. */
export const canvasStats = (page, sel) => page.$eval(sel, c => { const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data, n = {}; for (let i = 0; i < d.length; i += 4) { const k = d[i] + ',' + d[i + 1] + ',' + d[i + 2]; n[k] = (n[k] || 0) + 1; } return { w: c.width, h: c.height, colours: n }; });
