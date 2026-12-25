// SPDX-License-Identifier: MIT
// A person in front of the installer page, who knows nothing but what is on the screen: reads it, clicks its recommended button, saves and chooses files. The windows of the browser itself (where to save, which file) are
// played by this, with real files in a private folder. What is plugged in is somebody else's business: simulated frames in world.mjs, a real one in ../install_device.mjs.
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import os from 'node:os';
import { basename, join } from 'node:path';
import { gunzipSync, gzipSync } from 'node:zlib';
import { log } from '../common.mjs';
const sleep = ms => new Promise(r => setTimeout(r, ms));

/** The browser's own windows, as far as the page sees them. They only open right after a click. Needs navigator.serial, whoever plays that. */
const windows = () => {
  const enc = b => { let s = ''; for (let i = 0; i < b.length; i += 8192) s += String.fromCharCode(...b.subarray(i, i + 8192)); return btoa(s); }, dec = s => Uint8Array.from(atob(s), c => c.charCodeAt(0)), through = async (b, t) => new Uint8Array(await new Response(b.stream().pipeThrough(t)).arrayBuffer());
  const clicked = what => { if (!navigator.userActivation.isActive) throw new DOMException(`Must be handling a user gesture to show ${what}.`, 'SecurityError'); }, fail = why => { if (why) throw new DOMException(...why); };
  const { serial } = navigator, pick = serial.requestPort, list = serial.getPorts, once = new WeakSet(), wrap = p => { if (once.has(p)) return p; once.add(p); const { open } = p; p.open = async o => { if (await __taken()) throw new DOMException('Failed to open serial port.', 'NetworkError'); return open(o); }; const { setSignals } = p; p.setSignals = async s => { if (await __taken('lines')) throw new DOMException('Failed to set control signals.', 'NetworkError'); return setSignals(s); }; return p; };
  serial.getPorts = async () => (await list()).map(wrap); serial.requestPort = async o => { clicked('a permission request'); if (o?.filters?.[0]?.usbVendorId !== 0x303A) throw new Error('no filter'); window.__pick = await __list(); return wrap(await pick()); };
  const file = path => ({ kind: 'file', name: path.split('/').pop(), path, isSameEntry: async o => o.path === path,
    remove: async () => fail(await __disk('remove', path)), requestPermission: async () => { clicked('a permission request'); return __disk('ask', path); },
    // What is written goes into a file of the browser's own first; only the end of the writing puts it in the place of the chosen one
    async createWritable() { const all = []; let dead = false; return { write: async b => { all.push(b); const no = await __disk('room', path); dead = !!no; fail(no); }, close: async () => { if (dead) throw new TypeError('Cannot close an errored writable stream.'); dead = true; fail(await __disk('save', path, enc(await through(new Blob(all), new CompressionStream('gzip'))))); }, abort: async () => { dead = true; } }; },
    async getFile() { const s = await __disk('open', path); if (typeof s !== 'string') fail(s); return new File([await through(new Blob([dec(s)]), new DecompressionStream('gzip'))], path.split('/').pop()); } });
  window.showSaveFilePicker = async ({ suggestedName }) => { clicked('a file picker'); const path = await __where(suggestedName); if (path === 'forbidden') throw new DOMException('The request is not allowed.', 'NotAllowedError'); if (!path) throw new DOMException('The user aborted a request.', 'AbortError'); return file(path); };
  // Did the heading have the focus when this screen came up? A click moves it to the button, and can come before the first look: the button that was seen has gone, the click waits, and the same button comes back.
  const head = () => document.querySelector('.screen:not([hidden]) h2'); window.__shown = 0; addEventListener('click', e => { if (e.isTrusted) window.__clicked = window.__shown; }, true);
  new MutationObserver(all => { if (all.some(m => m.target.matches('.screen'))) { window.__shown++; window.__headed = document.activeElement === head(); } }).observe(document, { subtree: true, attributeFilter: ['hidden'] });
  // Every new heading is told at once, before anything that the page asks of a frame or of a file after that. Whoever only looks now and then can miss a short one
  let last = ''; new MutationObserver(() => { const h = head(), t = h?.textContent; if (t && t !== last) __heads(last = t, h.closest('.screen').id); }).observe(document, { subtree: true, childList: true, attributeFilter: ['hidden'] });
  window.__locks = 0; Object.defineProperty(navigator, 'wakeLock', { value: { request: async () => { window.__asked = (window.__asked || 0) + 1; window.__locks++; let on = true; return { release: async () => { if (on) window.__locks--; on = false; } }; } } });
};
/** What can be seen on the page now. n: how often a screen was put up so far, for the same one can come twice. text: also what stands above every screen as long as a frame may still be waiting; an older page does not have that. */
const look = () => {
  const s = [...document.querySelectorAll('.screen')].find(x => !x.hidden), seen = e => !!e?.checkVisibility(), waits = document.querySelector('#waits'); if (!s) return null;
  return { n: window.__shown, id: s.id, title: s.querySelector('h2').textContent, text: (s.innerText + (seen(waits) ? ' ' + waits.innerText : '')).replace(/\s+/g, ' '), focus: window.__clicked && window.__clicked === window.__shown ? window.__headed : document.activeElement === s.querySelector('h2'), buttons: [...s.querySelectorAll('button, a.button')].filter(seen).map(b => ({ text: b.textContent.trim(), first: b.classList.contains('primary') })), leash: seen(document.querySelector('#leash')) };
};

export class Person {
  /** path: the screens that were seen, by their names in the page. words: their titles, and the buttons that were clicked, as they are called on the screen */
  path = []; words = []; disk = {}; picks = []; dialogs = 0; dir = mkdtempSync(join(os.tmpdir(), 'picpak-person-')); page = null;
  constructor() { for (const d of ['Documents', 'Downloads', 'Stick']) mkdirSync(join(this.dir, d)); }
  /** The browser's windows for one tab. plain: a browser without a window for saving. */
  async sits(page) {
    this.page = page; await page.exposeFunction('__list', () => this.lists()); await page.exposeFunction('__where', name => this.chooses(name)); await page.exposeFunction('__disk', (...a) => this.stores(...a)); await page.exposeFunction('__taken', what => !!(what ? this.mute : this.taken)); await page.exposeFunction('__heads', (t, id) => { this.shows?.(id); this.heads?.(t); });
    await page.addInitScript(windows); if (this.plain) await page.addInitScript(() => { window.showSaveFilePicker = undefined; });
    page.on('filechooser', c => this.opens(c)); page.on('download', d => d.saveAs(join(this.dir, 'Downloads', d.suggestedFilename())).catch(() => {})); page.on('dialog', d => { this.dialogs++; (this.stays ? d.dismiss() : d.accept()).catch(() => {}); });
  }
  leaves() { rmSync(this.dir, { recursive: true, force: true }); }

  // ---- files ----
  /** A file, already on the disk. */
  puts(name, b) { const f = join(this.dir, 'Documents', name); writeFileSync(f, b); return f; }
  files() { return ['Documents', 'Downloads', 'Stick'].flatMap(d => readdirSync(join(this.dir, d)).map(n => join(this.dir, d, n))); }
  saved(copy) { return this.files().some(p => statSync(p).size === copy.length && readFileSync(p).equals(copy)); }
  /** What the page has done to a file that it should not have done: no file of a person is ever deleted, emptied or replaced by it. */
  spoiled = [];
  /** disk.full: no room; bad: something goes wrong while it writes, and nobody notices; short: only half of it arrives; pulled: the stick comes out before the file is opened again; torn: while it is written; denied: the browser does not let the page
   *  open again what it has written, until the person allows it (disk.never: does not); keeps: a browser that does not empty a file that somebody agrees to replace */
  stores(what, path, data) {
    const { disk } = this, written = !!statSync(path, { throwIfNoEntry: false })?.size, gone = ['A requested file or directory could not be found at the time an operation was processed.', 'NotFoundError']; if (what === 'room') return disk.torn ? gone : disk.full ? ['The operation failed because it would cause the application to exceed its storage quota.', 'QuotaExceededError'] : null;
    if (what === 'ask') { this.path.push('(may it read the file?)'); if (!disk.never) disk.denied = false; return disk.denied ? 'denied' : 'granted'; } if (what === 'open' && disk.denied && written) return ['The request is not allowed by the user agent or the platform in the current context.', 'NotAllowedError'];
    if (what === 'remove') { this.spoiled.push(`"${basename(path)}" was deleted`); rmSync(path, { force: true }); return null; }
    if (what === 'save') { const b = gunzipSync(Buffer.from(data, 'base64')); if (written) this.spoiled.push(`"${basename(path)}" was written over`); if (disk.bad) b[b.length >> 1] ^= 1; writeFileSync(path, disk.short ? b.subarray(0, b.length >> 1) : b); return null; }
    if ((disk.pulled && written) || !existsSync(path)) return gone; return gzipSync(readFileSync(path), { level: 1 }).toString('base64');
  }
  /** As in Chrome: a file that is chosen as the place for saving is there from this moment on, and empty, whatever was in it before. The page hears of it only after that. */
  async chooses(name) { const path = this.disk.forbidden ? 'forbidden' : await this.saves(name); if (path && path !== 'forbidden' && !(this.disk.keeps && existsSync(path))) writeFileSync(path, ''); return path; }
  /** The window for saving. The first copy goes to the documents, the second one to the stick. -> null: closed without a choice; 'forbidden': no file can be made there */
  async saves(name) { this.path.push('(where to save)'); return join(this.dir, (await this.see())?.id === 'second' ? 'Stick' : 'Documents', name); }
  /** The copy with the name that the page has said: in the downloads if it says that, otherwise wherever it is. */
  finds(text) { const down = this.files().filter(f => f.includes('/Downloads/') && text.includes(basename(f))).at(-1); if (down) return down; const [name] = text.match(/picpak-original-[0-9A-F]{12}(-[0-9a-f]{16})?/) || [], all = name ? this.files().filter(f => basename(f).startsWith(name)) : []; return (/folder Downloads/.test(text) && all.find(f => f.includes('/Downloads/'))) || all[0]; }
  async opens(chooser) { this.path.push('(which file)'); const f = this.picks.length ? this.picks.shift() : this.finds((await this.see()).text); if (f) await chooser.setFiles(f).catch(() => {}); }
  /** The next file that is chosen cannot be read, for example because it is only in the cloud. */
  unreadable() { return this.page.evaluate(() => { const { arrayBuffer } = Blob.prototype; Blob.prototype.arrayBuffer = async function () { Blob.prototype.arrayBuffer = arrayBuffer; throw new DOMException('The requested file could not be read.', 'NotReadableError'); }; }); }

  // ---- eyes and hands ----
  see() { return this.page.evaluate(look).catch(() => null); }
  /** The list of ports that the browser shows. -> which one, or -1: Cancel */
  lists() { this.path.push('(list of ports)'); return 0; }
  /** What the screen says about cable and button, and about what the frame looks like. -> true: there is nothing to click now */
  hands() { return false; }
  /** What has to be true of a screen. */
  checks() {}
  /** Were these screens there in this order? There may be others between them. */
  order(ids) { let i = 0; for (const p of this.path) if (p === ids[i]) i++; return i === ids.length; }
  async click(label) {
    this.words.push(label);
    if (this.keys) for (let i = 0; i < 30; i++) { await this.page.keyboard.press('Tab'); if ((await this.page.evaluate(() => { const e = document.activeElement; return e.matches('.screen *, #leash *') ? e.textContent : ''; })).includes(label)) return this.page.keyboard.press('Enter'); }
    await this.page.locator('.screen:not([hidden]) button:visible, .screen:not([hidden]) a.button:visible, #leash:not([hidden]) button').filter({ hasText: label }).first().click({ timeout: 5000 });
  }
  /** The screen may have changed in the moment of the click. */
  tries(label) { return this.click(label).catch(() => {}); }
  /** Look at the screen, and do the one thing that it asks for. other: { screen: what to click instead of the recommended button, or a function }. there(s): this is the one to stop at. -> what was on the screen
   *  event(s): something happens as soon as a new screen is seen. -> true: then nothing else is done on it. That can be too late for a short one. heads(title): in the moment in which a new heading comes, however short it is there */
  async does(other = {}, there = () => false) {
    const s = await this.see(); if (!s) { await sleep(100); return null; } const now = [s.n, s.title, s.text, s.buttons.map(b => b.text)].join('|');
    if (now !== this.last) { this.last = now; this.since = Date.now(); this.acted = false; this.path.push(s.id); this.words.push(s.title); if (process.env.VERBOSE) log('     sees', s.id, '-', s.title); await this.checks(s); if (await this.event?.(s)) return s; }
    if (there(s)) return s;
    if (['looking', 'work', 'pick'].includes(s.id)) { await sleep(80); return s; }
    if (this.acted && Date.now() - this.since < (this.fast ? 1500 : 3000)) { await sleep(80); return s; } this.acted = true; this.since = Date.now();
    const o = other[s.id]; if (typeof o === 'function') { await o(s); return s; } if (o) { await this.click(o).catch(async e => { if ((await this.see())?.id === s.id) throw e; }); return s; }      // unless the screen has changed in this moment
    if (await this.hands(s)) return s; if (s.id === 'need-copy' && !this.picks.length && !this.finds(s.text)) { await this.tries('I cannot find'); return s; }
    const go = s.buttons.find(b => b.first) || s.buttons.find(b => /Find my frame/.test(b.text)); if (go) await this.tries(go.text); return s;
  }
  /** Follow the page until one of these screens is there, and stop before anything is done on it. fresh: the one that is there now does not count, only when it comes again. till(): something else has ended it, then null.
   *  only: the screens on which something may be done on the way. Any other one, or none for so long (ms), ends it with what is on the screen, and nothing is clicked any more */
  async follow(ids, { other, until = () => true, fresh = false, till = () => false, only, ms = 90000 } = {}) {
    const end = Date.now() + ms, want = [ids].flat(), was = this.last; let moved = !fresh; const there = s => { moved ||= this.last !== was; return moved && want.includes(s.id) && until(s); }, shows = s => (s ? `"${s.title}" ${s.text}` : 'nothing');
    const strange = s => only && !want.includes(s.id) && ![...only, 'looking', 'work', 'pick'].includes(s.id);
    for (;;) {
      if (till()) return null; const s = await this.does(other, x => there(x) || strange(x)); if (s && there(s)) return s; if (s && strange(s)) throw new Error(`another screen than expected (${s.id}): ${shows(s)}`);
      if (Date.now() > end) throw new Error(`${want.join(' / ')} not reached; seen: ${this.path.slice(-14).join(', ')}; now: ${only ? shows(s) : shows(s).slice(0, 400)}`);
    }
  }
}
