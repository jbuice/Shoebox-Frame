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
import { SimFrame, installed, plugIn } from '../../helpers/frame.mjs';
import { SLOTS, SLOT_SIZE, buildOf, outcome, program, stockImage } from '../../helpers/sim.mjs';
export const A = '02:00:00:00:00:01', B = '02:00:00:00:00:02', sha = b => createHash('sha256').update(b).digest('hex'), nameOf = (mac, copy) => `picpak-original-${mac.replace(/:/g, '')}-${sha(copy).slice(0, 16)}.bin`;
export { SimFrame, installed, stockImage };
const sleep = ms => new Promise(r => setTimeout(r, ms));

/** How long the original software draws after a press, and how long its socket works meanwhile. In reality 19 and some 5 seconds. */
const DRAWS = 6500, SOCKET = 3500, OURS = 1200;
/** A frame with a button, a cable and a battery. */
export class Unit extends SimFrame {
  cable = false; awake = false; until = 0; pressed = 0; harm = [];
  constructor(mac, image, more) { super(mac, image, more); this.set = true; }
  boot() { super.boot(); if (this.set) this.wakes(); }
  /** The program that starts draws its picture. The original one switches its socket off soon, ours stays awake as long as there is a computer; where nothing starts the chip tries for ever. */
  wakes() {
    clearTimeout(this.timer); this.awake = true; const { app } = this;
    if (app) { app.holds = true; app.draw(0xFFFFFFFE); this.timer = setTimeout(() => { app.holds = false; app.finish(); }, OURS); }
    else if (this.running) { this.until = Date.now() + DRAWS; this.timer = setTimeout(() => { this.awake = false; this.show?.(); }, SOCKET); }
    this.show?.();
  }
  get drawing() { return Date.now() < this.until || !!this.app?.info.busy; }
  /** Does a computer see it? */
  get there() { return this.cable && (this.loader || this.awake); }
  press() { if (this.loader) return; this.pressed = Date.now(); this.boot(); }
  /** With the button held down it comes up in the loader in the chip, and no program runs. */
  plug({ button = false } = {}) { this.cable = true; if (button) this.enters(); this.show?.(); }
  enters() { clearTimeout(this.timer); this.loader = true; this.slip = []; this.regs = {}; this.until = 0; }
  /** What waits in its loader goes on waiting, on battery. Ours goes to sleep. */
  pull() { this.cable = false; this.job = null; if (this.app && !this.loader) { clearTimeout(this.timer); this.awake = false; this.app.holds = false; this.app.finish(); } this.show?.(); }
  /** The battery is empty, or somebody takes it out. */
  dies() { clearTimeout(this.timer); this.loader = this.awake = false; this.until = 0; this.job = null; this.show?.(); }
  /** Never into the loader while the panel draws. Right after a press of the button there is no other way for the original software; then the panel has to be held in its reset. */
  signals(s) {
    const { loader, drawing } = this; super.signals(s); if (loader || !this.loader) return; clearTimeout(this.timer); const late = Date.now() - this.pressed;
    if (drawing && (this.app || late > 3000)) this.harm.push(`taken into its loader while it draws (${this.app ? 'Shoebox' : `the original, ${late} ms after the press`})`); this.until = 0;
  }
}
/** A frame that has just been unpacked: the original software, asleep, no cable. */
export const fresh = (mac = A, more) => new Unit(mac, stockImage({ mac, ...more }));
/** A frame with Shoebox and the copy from before that. more: see ourImage() */
export function withShoebox(copy, { mac = A, photos = 3, ...more } = {}) {
  const f = installed(mac, copy, photos, more), u = new Unit(mac, f.flash.b); u.app.photos = f.app.photos; u.app.id = f.app.id; u.app.finish(); return u;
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
  const { serial } = navigator, pick = serial.requestPort; serial.requestPort = async o => { clicked('a permission request'); if (o?.filters?.[0]?.usbVendorId !== 0x303A) throw new Error('no filter'); window.__pick = await __list(); return pick(); };
  const file = path => ({ kind: 'file', name: path.split('/').pop(), path, isSameEntry: async o => o.path === path,
    async createWritable() { const all = []; return { write: async b => { all.push(b); fail(await __disk('room', path)); }, close: async () => fail(await __disk('save', path, enc(await through(new Blob(all), new CompressionStream('gzip'))))), abort: async () => {} }; },
    async getFile() { const s = await __disk('open', path); if (typeof s !== 'string') fail(s); return new File([await through(new Blob([dec(s)]), new DecompressionStream('gzip'))], path.split('/').pop()); } });
  window.showSaveFilePicker = async ({ suggestedName }) => { clicked('a file picker'); const path = await __where(suggestedName); if (path === 'forbidden') throw new DOMException('The request is not allowed.', 'NotAllowedError'); if (!path) throw new DOMException('The user aborted a request.', 'AbortError'); return file(path); };
  window.__locks = 0; Object.defineProperty(navigator, 'wakeLock', { value: { request: async () => { window.__locks++; let on = true; return { release: async () => { if (on) window.__locks--; on = false; } }; } } });
};

/** What can be seen on the page now. */
const look = () => {
  const s = [...document.querySelectorAll('.screen')].find(x => !x.hidden), seen = e => e.checkVisibility(); if (!s) return null;
  return { id: s.id, title: s.querySelector('h2').textContent, text: s.innerText.replace(/\s+/g, ' '), focus: document.activeElement === s.querySelector('h2'), buttons: [...s.querySelectorAll('button, a.button')].filter(seen).map(b => ({ text: b.textContent.trim(), first: b.classList.contains('primary') })), leash: seen(document.querySelector('#leash')) };
};

export class World {
  /** frames: Units. fw: what the page brings along. files: copies that are on the disk already */
  static async make(frames, { files = [], fw, plain = false } = {}) {
    const w = Object.assign(new World(), { frames, fw, plain, dir: mkdtempSync(join(os.tmpdir(), 'picpak-world-')), granted: [], path: [], shots: null, disk: {}, dialogs: 0 }); for (const d of ['Documents', 'Downloads', 'Stick']) mkdirSync(join(w.dir, d));
    for (const [name, b] of files) writeFileSync(join(w.dir, 'Documents', name), b);
    process.env.PAGE = pageWith(fw); const o = await openPage(p => w.furnish(p)); Object.assign(w, o); delete process.env.PAGE; return w;
  }
  /** Everything outside of the page, for one tab. */
  async furnish(page) {
    this.page = page; const { frames } = this; this.ctl = await plugIn(page, frames, { granted: this.granted, present: frames.flatMap((f, i) => (f.there ? [i] : [])) }); this.seen = frames.map(f => f.there);
    frames.forEach((f, i) => { f.show = () => { if (f.there === this.seen[i]) return; this.seen[i] = f.there; this.ctl[f.there ? 'plug' : 'unplug'](i).catch(() => {}); }; });
    await page.exposeFunction('__list', async () => { const i = await this.lists(); if (i >= 0 && !this.granted.includes(i)) this.granted.push(i); return i; });
    await page.exposeFunction('__where', name => (this.disk.forbidden ? 'forbidden' : this.saves(name))); await page.exposeFunction('__disk', (...a) => this.stores(...a));
    if (this.plain) await page.addInitScript(() => { window.__plain = true; }); await page.addInitScript(windows); if (this.plain) await page.addInitScript(() => { delete window.showSaveFilePicker; window.showSaveFilePicker = undefined; });
    page.on('filechooser', c => this.opens(c)); page.on('download', d => d.saveAs(join(this.dir, 'Downloads', d.suggestedFilename())).catch(() => {})); page.on('dialog', d => { this.dialogs++; d.accept().catch(() => {}); });
  }
  /** The window is closed, or the browser: whatever ran in it is gone at once. Then the page is opened anew, in the same browser. */
  async reopens() {
    const { context } = this.page, c = this.page.context(); await this.page.close({ runBeforeUnload: false }); void context; const page = await c.newPage(); page.on('pageerror', e => this.errors.push(String(e))); page.on('request', r => { if (!/^(data|blob):/.test(r.url())) this.requests.push(r.url()); });
    await this.furnish(page); await page.goto('file://' + pageWith(this.fw)); await page.waitForSelector('body[data-ready]'); this.last = '';
  }
  async close() { for (const f of this.frames) { clearTimeout(f.timer); f.show = null; } await this.browser.close().catch(() => {}); rmSync(this.dir, { recursive: true, force: true }); }

  // ---- the disk ----
  files() { return ['Documents', 'Downloads', 'Stick'].flatMap(d => readdirSync(join(this.dir, d)).map(n => join(this.dir, d, n))); }
  /** disk.full: no room; bad: something goes wrong while it writes, and nobody notices; pulled: the stick comes out before the file is opened again */
  stores(what, path, data) {
    const { disk } = this; if (what === 'room') return disk.full ? ['The operation failed because it would cause the application to exceed its storage quota.', 'QuotaExceededError'] : null;
    if (what === 'save') { const b = gunzipSync(Buffer.from(data, 'base64')); if (disk.bad) b[b.length >> 1] ^= 1; writeFileSync(path, disk.short ? b.subarray(0, b.length >> 1) : b); return null; }
    if (disk.pulled || !existsSync(path)) return ['A requested file or directory could not be found at the time an operation was processed.', 'NotFoundError']; return gzipSync(readFileSync(path), { level: 1 }).toString('base64');
  }

  // ---- the person ----
  get frame() { return this.frames[0]; }
  see() { return this.page.evaluate(look).catch(() => null); }
  /** The list of ports that the browser shows. No frame in it? The page has said: press its button once. -> which one, or -1: Cancel */
  async lists() { const f = this.frame, i = this.frames.indexOf(f); this.path.push('(list of ports)'); if (!f.there) { if (!f.cable) f.plug(); f.press(); } for (let k = 0; k < 20 && !f.there; k++) await sleep(100); await sleep(150); return f.there ? i : -1; }
  /** The window for saving. The first copy goes to the documents, the second one to the stick. */
  saves(name) { this.path.push('(where to save)'); return join(this.dir, existsSync(join(this.dir, 'Documents', name)) ? 'Stick' : 'Documents', name); }
  /** The copy with the name that the page has said, wherever it is. */
  finds(text) { const [name] = text.match(/picpak-original-[0-9A-F]{12}(-[0-9a-f]{16}\.bin)?/) || []; return name && this.files().find(f => basename(f).startsWith(name)); }
  async opens(chooser) { this.path.push('(which file)'); const f = this.finds((await this.see()).text); if (f) await chooser.setFiles(f); }
  async click(label) { const b = this.page.locator('.screen:not([hidden]) button:visible, .screen:not([hidden]) a.button:visible, #leash:not([hidden]) button').filter({ hasText: label }).first(); await b.click({ timeout: 5000 }); }
  /** With the hands: what the screen says about the cable and the button. -> has anything been done? */
  async hands(s) {
    const f = this.frame, still = async () => { while (f.drawing) await sleep(100); };
    if (/keep it pressed/.test(s.text)) { await still(); if (f.cable) f.pull(); await sleep(200); f.pressed = Date.now(); f.plug({ button: true }); await sleep(300); return true; }
    if (/Plug the frame into this computer/.test(s.text)) { if (!f.cable) f.plug(); await sleep(100); if (!f.there) f.press(); await sleep(300); return true; }
    if (/^Plug|plug the frame in again/i.test(s.title + s.text) && !f.cable) { f.plug(); return true; }
    if (/press (the round|its|the) button/i.test(s.title + s.text) && !f.there && !f.loader) { if (!f.cable) f.plug(); f.press(); return true; } return false;
  }
  /** Look at the screen, and do the one thing that it asks for. other: { screen: what to click instead of the recommended button, or a function }. -> what was on the screen */
  async does(other = {}) {
    const s = await this.see(); if (!s) { await sleep(100); return null; } const now = [s.title, s.text, s.buttons.map(b => b.text)].join('|');
    if (now !== this.last) { this.last = now; this.since = Date.now(); this.acted = false; this.path.push(s.id); if (process.env.VERBOSE) log('     sees', s.id, '-', s.title); await this.checks(s); }
    if (s.id === 'looking' || s.id === 'work' || s.id === 'pick') { await sleep(80); return s; }
    if (this.acted && Date.now() - this.since < 9000) { await sleep(80); return s; } this.acted = true; this.since = Date.now();
    const o = other[s.id]; if (typeof o === 'function') { await o(s); return s; } if (o) { await this.click(o); return s; }
    if (s.id === 'still' || s.id === 'starts') { if (s.id === 'starts') { if (!this.frame.there) this.frame.press(); await sleep(400); } else while (this.frame.drawing) await sleep(100); }
    else if (await this.hands(s) && !s.buttons.some(b => b.first)) return s;
    if (s.id === 'starts' && !(this.frame.running && (this.frame.app || this.frame.until))) { await this.click('No, nothing happens').catch(() => {}); return s; }
    if (s.id === 'need-copy' && !this.finds(s.text)) { await this.click('I cannot find').catch(() => {}); return s; }
    const go = s.buttons.find(b => b.first) || s.buttons.find(b => /Find my frame/.test(b.text)); if (go) await this.click(go.text).catch(() => {}); return s;
  }
  /** What has to be true of every screen: at most one recommended step, and exactly one where the person has to decide. */
  async checks(s) {
    const first = s.buttons.filter(b => b.first), alone = ['looking', 'work', 'pick', 'again', 'hold', 'once', 'bye', 'browser']; if (first.length !== (alone.includes(s.id) ? 0 : 1)) throw new Error(`${s.id}: ${first.length} recommended buttons (${first.map(b => b.text)})`);
    if (!s.focus) throw new Error(`${s.id}: the heading does not have the focus`); if (/undefined|null|NaN|\[object/.test(s.title + s.text)) throw new Error(`${s.id}: ${s.text}`); if (this.shots) await this.shots(s);
  }
  /** Follow the page until one of these screens is there. */
  async follow(ids, { other, ms = 90000 } = {}) {
    const end = Date.now() + ms, want = [ids].flat(); for (;;) { const s = await this.does(want.length ? { ...other, ...Object.fromEntries(want.map(i => [i, () => {}])) } : other); if (s && want.includes(s.id)) return s; if (Date.now() > end) throw new Error(`${want.join(' / ')} not reached; seen: ${this.path.slice(-14).join(', ')}; now: ${s?.title}: ${s?.text.slice(0, 300)}`); }
  }
  /** What starts on this frame, in the end? */
  runs(f = this.frame) { const p = outcome(f.flash, f.mac).at(-1); return p?.works ? { picpak_family: 'shoebox ' + buildOf(f.flash.b, p.slot), PicPak: 'original' }[p.project] : 'nothing'; }
  /** Is the original software safe: complete on the frame, or in a file that is really there? */
  kept(copy, f = this.frame) {
    const o = SLOTS.find(o => copy.subarray(o + 80, o + 86).toString() === 'PicPak' && copy[o] === 0xE9), part = copy.subarray(o, o + SLOT_SIZE); return SLOTS.some(o => f.flash.b.subarray(o, o + SLOT_SIZE).equals(part)) || this.files().some(p => statSync(p).size === copy.length && readFileSync(p).equals(copy));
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
