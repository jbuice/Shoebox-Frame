// SPDX-License-Identifier: MIT
// The world around the installer page, for its tests: frames that sleep, each with a button and a cable; the windows of the browser itself (its list of ports, saving, choosing a file); a disk and
// a USB stick; and a person who knows nothing but what is on the screen. The times are shorter than on a real frame, but their order is the same.
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import os from 'node:os';
import { basename, join } from 'node:path';
import { gunzipSync, gzipSync } from 'node:zlib';
import { at, check, log, openPage } from '../common.mjs';
import { SimFrame, installed, plugIn, receipt } from '../../helpers/frame.mjs';
import { Cut, SLOTS, SLOT_SIZE, buildOf, outcome, program, stockImage, validProgram } from '../../helpers/sim.mjs';
export const A = '02:00:00:00:00:01', B = '02:00:00:00:00:02', sha = b => createHash('sha256').update(b).digest('hex'), nameOf = (mac, copy) => `picpak-original-${mac.replace(/:/g, '')}-${sha(copy).slice(0, 16)}.bin`;
export { program, stockImage };
const sleep = ms => new Promise(r => setTimeout(r, ms));

/** How long the original software draws after a press, and how long its socket works meanwhile. In reality 19 and some 5 seconds. */
const DRAWS = 6500, SOCKET = 3500, OURS = 1200, RECEIPT = 0x4F000;
/** A frame with a button, a cable and a battery. */
export class Unit extends SimFrame {
  cable = false; awake = false; until = 0; pressed = 0; harm = []; pace = 1;
  constructor(mac, image, more) {
    super(mac, image, more); this.set = true; const { flash } = this, write = flash.write.bind(flash);
    flash.write = (at, data) => { try { write(at, data); if (at <= this.worn && at + data.length > this.worn) flash.b[this.worn] ^= 1; } catch (e) { if (e instanceof Cut) { flash.left = Infinity; this.cut?.(); } throw e; } };
  }
  boot() { super.boot(); if (this.set) this.wakes(); }
  /** The program that starts draws its picture. The original one switches its socket off soon, ours stays awake as long as there is a computer; where nothing starts the chip tries for ever. */
  wakes() {
    clearTimeout(this.timer); this.awake = true; const { app } = this;
    if (app) { app.holds = true; app.draw(0xFFFFFFFE); this.timer = setTimeout(() => { app.holds = false; app.finish(); }, this.slow || OURS * this.pace); }
    else if (this.running) { this.until = Date.now() + DRAWS * this.pace; this.timer = setTimeout(() => { this.awake = false; this.show?.(); }, SOCKET * this.pace); }
    this.show?.();
  }
  get drawing() { return Date.now() < this.until || !!this.app?.info.busy; }
  /** Does a computer see it? */
  get there() { return this.cable && (this.loader || this.awake); }
  press() { if (this.loader || this.dark) return; this.pressed = Date.now(); this.boot(); }
  /** With the button held down it comes up in the loader in the chip, and no program runs. */
  plug({ button = false } = {}) { this.cable = true; if (button) this.enters(); else if (this.dark) this.boot(); this.dark = false; this.show?.(); }
  enters() { clearTimeout(this.timer); this.loader = true; this.slip = []; this.regs = {}; this.until = 0; }
  /** What waits in its loader goes on waiting, on battery. Ours goes to sleep. */
  pull() { this.cable = false; this.job = null; if (this.app && !this.loader) { clearTimeout(this.timer); this.awake = false; this.app.holds = false; this.app.finish(); } this.show?.(); }
  /** The battery is empty. As soon as it gets power again it starts. */
  dies() { this.pull(); clearTimeout(this.timer); this.dark = true; this.loader = this.awake = false; this.until = 0; this.show?.(); }
  /** noise: one answer of the loader in so many gets lost. worn: what is written there does not stay */
  handle(b) { const out = super.handle(b); return this.noise && this.loader && out.length > 20 && (this.answers = (this.answers || 0) + 1) % this.noise === 0 ? [] : out; }
  /** Never into the loader while the panel draws. Right after a press of the button there is no other way for the original software; then the panel has to be held in its reset. */
  signals(s) {
    const { loader, drawing } = this; super.signals(s); if (loader || !this.loader) return; clearTimeout(this.timer); const late = Date.now() - this.pressed;
    if (drawing && (this.app || late > 3000)) this.harm.push(`taken into its loader while it draws (${this.app ? 'Shoebox' : `the original, ${late} ms after the press`})`); this.until = 0;
  }
}
/** A frame that has just been unpacked: the original software, asleep, no cable. */
export const fresh = (mac = A, more) => new Unit(mac, stockImage({ mac, ...more }));
/** The same after the first moment of an installation: the note names this copy, and nothing else has been changed. */
export function begun(copy, mac = A) { const u = new Unit(mac, copy); receipt(mac, copy).copy(u.flash.b, RECEIPT); u.boot(); return u; }
/** A frame with Shoebox, installed after this copy was made. image: with everything of the original that this one has. both: see ourImage(); 'dead' = two versions that do not work */
export function withShoebox(copy, { mac = A, photos = 3, image, both, ...more } = {}) {
  const { flash: { b }, app } = installed(mac, copy, both === 'dead' ? 0 : photos, { both: !!both, ...more }); if (image) for (const [o, n] of [[0, 0x49000], ...(both ? [] : [[SLOTS[0], SLOT_SIZE]])]) image.copy(b, o, o, o + n); if (both === 'dead') { b.fill(0xFF, SLOTS[0], SLOTS[0] + SLOT_SIZE); program('picpak_family', '1.3.0 dead', 38000, 5).copy(b, SLOTS[0]); }
  const u = new Unit(mac, b); if (u.app && app) { u.app.photos = app.photos; u.app.id = app.id; u.app.finish(); } return u;
}

/** The page as it is built, with a small made-up Shoebox in it. fw: its version; with "dead" in its name it does not work. The start program of the simulated frames takes the place of the one that the page
 *  knows; strange: it does not, so the page has never met it. */
const built = mkdtempSync(join(os.tmpdir(), 'picpak-page-')), REAL = 'f2d1da4ca3351d4ffb64afa8b04a263da30f67a81f0f5826bccbef03699a4c48'; process.on('exit', () => rmSync(built, { recursive: true, force: true }));
export function pageWith({ fw = '1.4.0', size = 40000, strange = false } = {}) {
  const file = join(built, `install_${fw.replace(/\W/g, '_')}${strange ? '_strange' : ''}.html`); if (existsSync(file)) return file;
  if (!existsSync(join(built, 'install.html'))) execFileSync(process.execPath, [at('../../build.mjs'), built, 'install']);
  const app = program('picpak_family', fw, size, 9), manifest = { version: fw.replace(/ .*/, ''), app: { file: 'picpak_family.bin', sha256: sha(app), size: app.length, build: app.subarray(176, 208).toString('hex').slice(0, 9) } };
  const put = (html, id, s) => html.replace(new RegExp(`(<script type="text/plain" id="${id}">)[^<]*`), (_, a) => a + s), hash = t => `'sha256-${createHash('sha256').update(t).digest('base64')}'`;
  let html = put(put(readFileSync(join(built, 'install.html'), 'utf8'), 'fw-manifest', JSON.stringify(manifest)), 'fw-app', app.toString('base64')); const [, script] = html.match(/<script>([^]*)<\/script>\s*<\/body>/), known = script.replace(REAL, sha(stockImage().subarray(0, 0x8000)));
  if (known === script || !html.includes(hash(script))) throw new Error('the start program that the page knows is not in it any more'); if (!strange) html = html.split(script).join(known).replace(hash(script), hash(known)); writeFileSync(file, html); return file;
}

/** The browser's own windows, as far as the page sees them. They only open right after a click. */
const windows = () => {
  const enc = b => { let s = ''; for (let i = 0; i < b.length; i += 8192) s += String.fromCharCode(...b.subarray(i, i + 8192)); return btoa(s); }, dec = s => Uint8Array.from(atob(s), c => c.charCodeAt(0)), through = async (b, t) => new Uint8Array(await new Response(b.stream().pipeThrough(t)).arrayBuffer());
  const clicked = what => { if (!navigator.userActivation.isActive) throw new DOMException(`Must be handling a user gesture to show ${what}.`, 'SecurityError'); }, fail = why => { if (why) throw new DOMException(...why); };
  const { serial } = navigator, pick = serial.requestPort, list = serial.getPorts, once = new WeakSet(), wrap = p => { if (once.has(p)) return p; once.add(p); const { open } = p; p.open = async o => { if (await __taken()) throw new DOMException('Failed to open serial port.', 'NetworkError'); return open(o); }; const { setSignals } = p; p.setSignals = async s => { if (await __taken('lines')) throw new DOMException('Failed to set control signals.', 'NetworkError'); return setSignals(s); }; return p; };
  serial.getPorts = async () => (await list()).map(wrap); serial.requestPort = async o => { clicked('a permission request'); if (o?.filters?.[0]?.usbVendorId !== 0x303A) throw new Error('no filter'); window.__pick = await __list(); return wrap(await pick()); };
  const file = path => ({ kind: 'file', name: path.split('/').pop(), path, isSameEntry: async o => o.path === path,
    async createWritable() { const all = []; return { write: async b => { all.push(b); fail(await __disk('room', path)); }, close: async () => fail(await __disk('save', path, enc(await through(new Blob(all), new CompressionStream('gzip'))))), abort: async () => {} }; },
    async getFile() { const s = await __disk('open', path); if (typeof s !== 'string') fail(s); return new File([await through(new Blob([dec(s)]), new DecompressionStream('gzip'))], path.split('/').pop()); } });
  window.showSaveFilePicker = async ({ suggestedName }) => { clicked('a file picker'); const path = await __where(suggestedName); if (path === 'forbidden') throw new DOMException('The request is not allowed.', 'NotAllowedError'); if (!path) throw new DOMException('The user aborted a request.', 'AbortError'); return file(path); };
  window.__locks = 0; Object.defineProperty(navigator, 'wakeLock', { value: { request: async () => { window.__asked = (window.__asked || 0) + 1; window.__locks++; let on = true; return { release: async () => { if (on) window.__locks--; on = false; } }; } } });
};

/** What can be seen on the page now. */
const look = () => {
  const s = [...document.querySelectorAll('.screen')].find(x => !x.hidden), seen = e => e.checkVisibility(); if (!s) return null;
  return { id: s.id, title: s.querySelector('h2').textContent, text: s.innerText.replace(/\s+/g, ' '), focus: document.activeElement === s.querySelector('h2'), buttons: [...s.querySelectorAll('button, a.button')].filter(seen).map(b => ({ text: b.textContent.trim(), first: b.classList.contains('primary') })), leash: seen(document.querySelector('#leash')), locks: window.__locks };
};

export class World {
  /** frames: Units. fw: what the page brings along, see pageWith(). files: what is on the disk already. copy: the right copy, for the oracle. fast: the page's clock runs so many times faster where it waits */
  /** event(s): something happens as soon as the person sees this screen. -> true: then nothing else is done on it */
  static async make(frames, { files = [], fw = {}, plain = false, deaf = false, fast = 0, copy, view } = {}) {
    const w = Object.assign(new World(), { frames, fw, plain, deaf, fast, copy, dir: mkdtempSync(join(os.tmpdir(), 'picpak-world-')), granted: [], path: [], disk: {}, picks: [], dialogs: 0, keep: [] }); for (const d of ['Documents', 'Downloads', 'Stick']) mkdirSync(join(w.dir, d));
    for (const [name, b] of files) w.puts(name, b); for (const f of frames) { if (fast) f.pace = 0.4; w.guard(f, f === frames[0] ? copy : null); if (!f.running) f.worked = false; }
    process.env.PAGE = pageWith(fw); const o = await openPage(p => w.furnish(p), view && { viewport: view }); Object.assign(w, o); delete process.env.PAGE; return w;
  }
  /** A file, already on the disk. */
  puts(name, b) { const f = join(this.dir, 'Documents', name); writeFileSync(f, b); return f; }
  /** Everything outside of the page, for one tab. */
  async furnish(page) {
    this.page = page; if (this.deaf) return page.addInitScript(() => { Object.defineProperty(navigator, 'serial', { value: undefined }); }); const { frames } = this; this.ctl = await plugIn(page, frames, { granted: this.granted, present: frames.flatMap((f, i) => (f.there ? [i] : [])) }); this.seen = frames.map(f => f.there);
    frames.forEach((f, i) => { f.show = () => { if (f.there === this.seen[i]) return; this.seen[i] = f.there; this.ctl[f.there ? 'plug' : 'unplug'](i).catch(() => {}); }; });
    await page.exposeFunction('__list', async () => { const i = await this.lists(); if (i >= 0 && !this.granted.includes(i)) this.granted.push(i); return i; });
    await page.exposeFunction('__where', name => (this.disk.forbidden ? 'forbidden' : this.saves(name))); await page.exposeFunction('__disk', (...a) => this.stores(...a)); await page.exposeFunction('__taken', what => !!(what ? this.mute : this.taken));
    if (this.fast) await page.addInitScript(k => { const later = setTimeout, now = Date.now.bind(Date), t0 = now(); window.setTimeout = (f, n, ...a) => later(f, n > 200 ? Math.max(200, n / k) : n, ...a); Date.now = () => t0 + (now() - t0) * k; }, this.fast);
    await page.addInitScript(windows); if (this.plain) await page.addInitScript(() => { delete window.showSaveFilePicker; window.showSaveFilePicker = undefined; });
    page.on('filechooser', c => this.opens(c)); page.on('download', d => d.saveAs(join(this.dir, 'Downloads', d.suggestedFilename())).catch(() => {})); page.on('dialog', d => { this.dialogs++; (this.stays ? d.dismiss() : d.accept()).catch(() => {}); });
  }
  /** The window is closed, or the browser: whatever ran in it is gone at once. Then the page is opened anew, in the same browser. */
  async reopens() {
    const { context } = this.page, c = this.page.context(); await this.page.close({ runBeforeUnload: false }); void context; const page = await c.newPage(); page.on('pageerror', e => this.errors.push(String(e))); page.on('request', r => { if (!/^(data|blob):/.test(r.url())) this.requests.push(r.url()); });
    await this.furnish(page); await page.goto('file://' + pageWith(this.fw)); await page.waitForSelector('body[data-ready]'); this.last = '';
  }
  async close() { this.now = null; for (const f of this.frames) { clearTimeout(f.timer); f.show = null; } await this.browser.close().catch(() => {}); rmSync(this.dir, { recursive: true, force: true }); }

  // ---- the disk ----
  files() { return ['Documents', 'Downloads', 'Stick'].flatMap(d => readdirSync(join(this.dir, d)).map(n => join(this.dir, d, n))); }
  /** disk.full: no room; bad: something goes wrong while it writes, and nobody notices; pulled: the stick comes out before the file is opened again */
  stores(what, path, data) {
    const { disk } = this; if (what === 'room') return disk.full ? ['The operation failed because it would cause the application to exceed its storage quota.', 'QuotaExceededError'] : null;
    if (what === 'save') { const b = gunzipSync(Buffer.from(data, 'base64')); if (disk.bad) b[b.length >> 1] ^= 1; writeFileSync(path, disk.short ? b.subarray(0, b.length >> 1) : b); return null; }
    if (disk.pulled || !existsSync(path)) return ['A requested file or directory could not be found at the time an operation was processed.', 'NotFoundError']; return gzipSync(readFileSync(path), { level: 1 }).toString('base64');
  }

  // ---- the person ----
  /** hand: the one that the person takes for the right frame */
  hand = 0; get frame() { return this.frames[this.hand]; }
  /** Looks at every step in the memory of a frame before it happens, and knows nothing of the rules of the page: never the start program or the table, never another frame than the one that this is about; once something
   *  works on it, something works at every moment, should the power fail right then; and the original goes only if all of it is in a file that is really there. */
  guard(f, copy) {
    f.flash.watch = (what, at) => {
      const bad = t => f.harm.push(`${t} (step ${f.flash.steps.length}, ${what} at 0x${at.toString(16)})`), ok = !!outcome(f.flash, f.mac).at(-1)?.works; if (at < 0x9000) bad('its start program or its table is written to'); if (f !== this.frames[0]) bad('written to a frame that nobody has chosen');
      if (f.worked && !ok) bad('nothing on it would start now'); f.worked ||= ok; const slot = SLOTS.find(o => at >= o && at < o + SLOT_SIZE);
      if (copy && slot && what === 'erase' && f.flash.b.toString('latin1', slot + 80, slot + 86) === 'PicPak' && !this.saved(copy)) bad('the original goes, and there is no file with it');
    };
  }
  saved(copy) { return this.files().some(p => statSync(p).size === copy.length && readFileSync(p).equals(copy)); }
  see() { return this.page.evaluate(look).catch(() => null); }
  /** The list of ports that the browser shows. No frame in it? The page has said: press its button once. -> which one, or -1: Cancel */
  async lists() { const f = this.frame; this.path.push('(list of ports)'); if (!f.there) { if (!f.cable) f.plug(); f.press(); } for (let k = 0; k < 20 && !f.there; k++) await sleep(100); await sleep(150); return f.there ? this.hand : -1; }
  /** The window for saving. The first copy goes to the documents, the second one to the stick. */
  async saves(name) { this.path.push('(where to save)'); return join(this.dir, (await this.see())?.id === 'second' ? 'Stick' : 'Documents', name); }
  /** The copy with the name that the page has said, wherever it is. */
  finds(text) { const [name] = text.match(/picpak-original-[0-9A-F]{12}(-[0-9a-f]{16}\.bin)?/) || []; return name && this.files().find(f => basename(f).startsWith(name)); }
  async opens(chooser) { this.path.push('(which file)'); const f = this.picks.length ? this.picks.shift() : this.finds((await this.see()).text); if (f) await chooser.setFiles(f).catch(() => {}); }
  async click(label) {
    if (this.keys) for (let i = 0; i < 30; i++) { await this.page.keyboard.press('Tab'); if ((await this.page.evaluate(() => { const e = document.activeElement; return e.matches('.screen *, #leash *') ? e.textContent : ''; })).includes(label)) return this.page.keyboard.press('Enter'); }
    const b = this.page.locator('.screen:not([hidden]) button:visible, .screen:not([hidden]) a.button:visible, #leash:not([hidden]) button').filter({ hasText: label }).first(); await b.click({ timeout: 5000 }); }
  /** With the hands: what the screen says about the cable and the button. -> has anything been done? */
  async hands({ id, title, text }) {
    const f = this.frame, t = title + ' ' + text, still = async () => { while (f.drawing) await sleep(100); }, alone = () => { for (const o of this.frames) if (o !== f && o.cable) o.pull(); };
    if (/Unplug (the others|this one|it, and plug in your frame)/.test(t)) { alone(); if (/plug in/.test(t)) f.plug(); return true; }
    if (/Unplug the frame, and wait half a minute/.test(t)) { f.pull(); f.press(); await sleep(200); await still(); f.plug(); f.press(); await sleep(200); return true; }
    if (/Unplug the frame, plug it in again, press its button once/.test(t)) { f.pull(); f.plug(); f.press(); await sleep(200); return true; }
    if (/keep it pressed/.test(t)) { await still(); if (f.cable) f.pull(); await sleep(200); f.pressed = Date.now(); f.plug({ button: true }); await sleep(300); return true; }
    if (/Plug the frame into this computer/.test(t)) { if (!f.cable) f.plug(); await sleep(100); if (!f.there) f.press(); await sleep(300); return true; }
    if (/^Plug|plug the frame in again|Plug it in/i.test(t) && !f.cable && !['second', 'second-self'].includes(id)) { f.plug(); return true; }
    if (/press (the round|its|the) button/i.test(t) && !f.there && !f.loader) { if (!f.cable) f.plug(); f.press(); return true; } return false;
  }
  /** The next file that is chosen cannot be read, for example because it is only in the cloud. */
  unreadable() { return this.page.evaluate(() => { const { arrayBuffer } = Blob.prototype; Blob.prototype.arrayBuffer = async function () { Blob.prototype.arrayBuffer = arrayBuffer; throw new DOMException('The requested file could not be read.', 'NotReadableError'); }; }); }
  /** Which frames does the page remember as waiting? */
  remembers() { return this.page.evaluate(() => localStorage.getItem('picpak.install.waiting') || ''); }
  /** Were these screens there in this order? There may be others between them. */
  order(ids) { let i = 0; for (const p of this.path) if (p === ids[i]) i++; return i === ids.length; }
  /** Look at the screen, and do the one thing that it asks for. other: { screen: what to click instead of the recommended button, or a function }. there(s): this is the one to stop at. -> what was on the screen */
  async does(other = {}, there = () => false) {
    const s = await this.see(); if (!s) { await sleep(100); return null; } const now = [s.title, s.text, s.buttons.map(b => b.text)].join('|');
    if (now !== this.last) { this.last = now; this.since = Date.now(); this.acted = false; this.path.push(s.id); if (process.env.VERBOSE) log('     sees', s.id, '-', s.title); await this.checks(s); if (await this.event?.(s)) return s; }
    if (there(s)) return s;
    if (['looking', 'work', 'pick'].includes(s.id)) { await sleep(80); return s; }
    if (this.acted && Date.now() - this.since < (this.fast ? 1500 : 3000)) { await sleep(80); return s; } this.acted = true; this.since = Date.now();
    const o = other[s.id]; if (typeof o === 'function') { await o(s); return s; } if (o) { await this.click(o).catch(async e => { if ((await this.see())?.id === s.id) throw e; }); return s; }      // unless the screen has changed in this moment
    if (s.id === 'still') while (this.frame.drawing) await sleep(100);
    else if (s.id === 'starts') { if (!this.frame.there) this.frame.press(); await sleep(400); if (!this.frame.running) { await this.tries('No, nothing happens'); return s; } }
    else if (await this.hands(s) && !s.buttons.some(b => b.first)) return s;
    if (s.id === 'need-copy' && !this.picks.length && !this.finds(s.text)) { await this.tries('I cannot find'); return s; }
    const go = s.buttons.find(b => b.first) || s.buttons.find(b => /Find my frame/.test(b.text)); if (go) await this.tries(go.text); return s;
  }
  /** The screen may have changed in the moment of the click. */
  tries(label) { return this.click(label).catch(() => {}); }
  /** What has to be true of every screen: at most one recommended step, and exactly one where the person has to decide. And what it says about the frame. */
  async checks(s) {
    const no = t => { throw new Error(`${s.id}: ${t}. "${s.title}. ${s.text.slice(0, 400)}"`); }, first = s.buttons.filter(b => b.first), alone = ['looking', 'work', 'pick', 'again', 'hold', 'once', 'bye', 'browser'], f = this.frame, steps = f.flash.steps.length;
    if (first.length !== (alone.includes(s.id) ? 0 : 1)) no(`${first.length} recommended buttons (${first.map(b => b.text)})`); if (!s.focus) no('the heading does not have the focus'); if (/undefined|null|NaN|\[object/.test(s.title + s.text)) no('something is missing in its text');
    const p = outcome(f.flash, f.mac).at(-1), whole = o => validProgram(f.flash.b.subarray(o, o + SLOT_SIZE)); if (['welcome', 'waits', 'gift'].includes(s.id)) { this.before = steps; this.had = p && { o: SLOTS[p.slot], sum: sha(f.flash.b.subarray(SLOTS[p.slot], SLOTS[p.slot] + SLOT_SIZE)) }; }
    if (/Nothing was changed/.test(s.title + s.text) && steps !== this.before) no(`${steps - this.before} steps were written`); if (/Nothing is lost/.test(s.text) && this.copy && !this.kept(this.copy)) no('the original is neither on the frame nor in a file');
    if (/still has its original software, and works|went back to its original software/.test(s.title + s.text) && !(p?.works && p.project === 'PicPak')) no('the original does not start'); if (/original software is still on the frame/.test(s.text) && !SLOTS.some(o => whole(o)?.project === 'PicPak')) no('it is not');
    if (/Shoebox that was on the frame is still there/.test(s.text) && (!this.had || sha(f.flash.b.subarray(this.had.o, this.had.o + SLOT_SIZE)) !== this.had.sum)) no('it is not'); if (/Everything is written already/.test(s.text) && !p?.works) no('it is not');
    if (/goes on (with its original software|working as it is|as before)|frame goes on with the Shoebox/.test(s.text) && !p?.works) no('nothing starts'); if (/[Uu]nplug the frame and close this page/.test(s.text) && f.loader && f.cable) no('it still waits in its loader'); if (this.shots) await this.shots(s);
  }
  /** Follow the page until one of these screens is there, and stop before anything is done on it. fresh: the one that is there now does not count. till(): something else has ended it, then null */
  async follow(ids, { other, until = () => true, fresh = false, till = () => false, ms = 90000 } = {}) {
    const end = Date.now() + ms, want = [ids].flat(), was = fresh && this.last, there = s => want.includes(s.id) && until(s) && (!fresh || this.last !== was);
    for (;;) { if (till()) return null; const s = await this.does(other, there); if (s && there(s)) return s; if (Date.now() > end) throw new Error(`${want.join(' / ')} not reached; seen: ${this.path.slice(-14).join(', ')}; now: ${s?.title}: ${s?.text.slice(0, 300)}`); }
  }
  /** What starts on this frame, in the end? */
  runs(f = this.frame) { const p = outcome(f.flash, f.mac).at(-1); return p?.works ? { picpak_family: 'shoebox ' + buildOf(f.flash.b, p.slot), PicPak: 'original' }[p.project] : 'nothing'; }
  /** Is the original software safe: complete on the frame, or in a file that is really there? */
  kept(copy, f = this.frame) {
    const o = SLOTS.find(o => copy.subarray(o + 80, o + 86).toString() === 'PicPak' && copy[o] === 0xE9), part = copy.subarray(o, o + SLOT_SIZE); return SLOTS.some(o => f.flash.b.subarray(o, o + SLOT_SIZE).equals(part)) || this.saved(copy);
  }
  fine() { check(this.requests.every(u => u.startsWith('file://')), 'no network requests'); check(!this.errors.length, 'no script errors ' + this.errors.join()); for (const f of this.frames) check(!f.harm.length, 'the panel was left in peace ' + f.harm.join()); }
}

/** Run the tests that are named on the command line, or all, each in a world of its own. --list: only print their names, for run.sh. Exit code 2: the browser has failed, not the page. */
export async function run(tests, passed) {
  if (process.argv[2] === '--list') { console.log(Object.keys(tests).join('\n')); process.exit(0); }
  const want = process.argv.slice(2), names = Object.keys(tests).filter(n => !want.length || want.some(w => n.includes(w))); let failed = names.length ? 0 : 1, broken = 0; if (failed) console.log('FAILED: there is no such test');
  for (const name of names) {
    const all = []; log('== ' + name);
    try { await tests[name](async (...a) => { const w = await World.make(...a); all.push(w); return w; }); for (const w of all) w.fine(); }
    catch (e) {
      const why = all.find(w => w.broken)?.broken || (e.constructor.name === 'Infrastructure' && e.message); if (why) broken++; else failed++; console.log(why ? `NOT TESTED ${name}: ${why}` : `FAILED ${name}: ${e.message}`); if (process.env.VERBOSE) console.log(e.stack);
      const w = all.at(-1); if (w && !why) { log('seen:', w.path.join(', ')); if (process.env.KEEP) { mkdirSync(process.env.KEEP, { recursive: true }); await w.page.screenshot({ path: join(process.env.KEEP, name.replace(/\W+/g, '_').slice(0, 80) + '.png'), fullPage: true }).catch(() => {}); } }
    } finally { for (const w of all) await w.close(); }
  }
  console.log(failed ? `${failed} FAILED` : broken ? `${broken} NOT TESTED` : passed); process.exit(failed ? 1 : broken ? 2 : 0);
}
