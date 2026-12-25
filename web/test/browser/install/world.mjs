// SPDX-License-Identifier: MIT
// The world around the installer page, for its tests: frames that sleep, each with a button and a cable, and a person (person.mjs) who plugs them in and presses their buttons as the screen says. The times are shorter than
// on a real frame, but their order is the same. Whatever happens, an observer looks at the memory of the frames: guard(), checks().
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import os from 'node:os';
import { join } from 'node:path';
import { at, check, log, openPage } from '../common.mjs';
import { Person } from './person.mjs';
import { SimFrame, installed, plugIn, receipt } from '../../helpers/frame.mjs';
import { Cut, LIST, LIST_SIZE, SLOTS, SLOT_SIZE, SimFlash, buildOf, outcome, program, stockImage, traces, validProgram } from '../../helpers/sim.mjs';
export const A = '02:00:00:00:00:01', B = '02:00:00:00:00:02', sha = b => createHash('sha256').update(b).digest('hex'), nameOf = (mac, copy) => `picpak-original-${mac.replace(/:/g, '')}-${sha(copy).slice(0, 16)}.bin`;
export { program, stockImage };
/** What runs on a frame with this memory, in the end? */
export const outcomeOf = b => { const p = outcome(new SimFlash(b), A).at(-1); return p?.works ? `${{ picpak_family: 'shoebox', PicPak: 'original' }[p.project]} ${p.version}` : 'nothing'; };
const sleep = ms => new Promise(r => setTimeout(r, ms));

/** What docs/DESIGN.md (section 9) allows on the last way to a frame with the original software: a picture is interrupted at most so many ms after the port has appeared, and at most so often until the page stops. */
const DESIGN = readFileSync(at('../../../docs/DESIGN.md'), 'utf8'), [, SECONDS, OFTEN] = DESIGN.match(/at most (\d+) s after its port has appeared[^]{0,400}?after (one|two|three) of them/) || [], ONCE = { ms: 1000 * SECONDS, often: ['one', 'two', 'three'].indexOf(OFTEN) + 1 }; if (!ONCE.ms || !ONCE.often) throw new Error('docs/DESIGN.md does not say what bounds the one exception from F-D');
/** The screens on which this page looks for a frame. */
const LOOKS = ['held', 'press-once', 'again', 'pick', 'none', 'two', 'looking', 'still', 'hold', 'once'];
/** How long the original software draws after a press, and how long its socket works meanwhile. In reality 19 and some 5 seconds. */
const DRAWS = 6500, SOCKET = 3500, OURS = 1200, RECEIPT = 0x4F000;
/** A frame with a button, a cable and a battery. */
export class Unit extends SimFrame {
  cable = false; awake = false; until = 0; harm = []; pace = 1;
  /** So often was it taken into its loader while the original software was drawing; so many ms after its port had appeared, by the clock of the page. lets(ms): was that allowed? See World */
  cuts = []; lets = null;
  constructor(mac, image, more) {
    super(mac, image, more); this.set = true; this.dog.speed = 4; const { flash } = this, write = flash.write.bind(flash);
    flash.write = (at, data) => { try { write(at, data); if (at <= this.worn && at + data.length > this.worn) flash.b[this.worn] ^= 1; } catch (e) { if (e instanceof Cut) { flash.left = Infinity; this.cut?.(); } throw e; } };
  }
  boot() { super.boot(); this.met = false; if (this.set) this.wakes(); }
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
  press() { if (this.loader || this.dark) return; this.boot(); }
  /** With the button held down it comes up in the loader in the chip, and no program runs. The lines of the port do not lead out of there any more: only its watchdog does. */
  plug({ button = false } = {}) { this.cable = true; if (button) this.enters(); else if (this.dark) this.boot(); this.dark = false; this.show?.(); }
  enters() { clearTimeout(this.timer); this.met = false; this.loader = this.strapped = true; this.slip = []; this.regs = {}; this.until = 0; }
  /** What waits in its loader goes on waiting, on battery. Ours goes to sleep. The next connection finds the two lines of the cable as every new one does. */
  pull() { this.pulled = true; this.cable = false; this.job = null; this.lines = { dtr: true, rts: true }; if (this.app && !this.loader) { clearTimeout(this.timer); this.awake = false; this.app.holds = false; this.app.finish(); } this.show?.(); }
  /** More than 12 minutes without a word from the page: the watchdog that the page has set lets it start. One that was put into its loader with the button, and that no page has met yet, waits on. */
  alone() { if (this.loader && this.dog.seconds) { this.dog.reset(); this.dog.bites(); } }
  /** The battery is empty. As soon as it gets power again it starts. */
  dies() { this.pull(); clearTimeout(this.timer); this.dark = true; this.loader = this.awake = false; this.until = 0; this.show?.(); }
  /** noise: one answer of the loader in so many gets lost. worn: what is written there does not stay */
  handle(b) { const out = super.handle(b), lost = this.noise && this.loader && out.length > 20 && (this.answers = (this.answers || 0) + 1) % this.noise === 0; if (this.loader && out.length && !lost) this.met = true; return lost ? [] : out; }
  /** Has its loader answered the page that is open now, in this stay? Then the page knows that it is there. */
  met = false;
  /** Never into the loader while the panel draws, but for one exception. ms: how long its port has been there */
  signals(s, ms) {
    const { loader, drawing } = this; super.signals(s); if (loader || !this.loader) return; clearTimeout(this.timer); this.until = 0; if (!drawing) return;
    if (!this.app) this.cuts.push(Math.round(ms)); const no = this.app ? 'Shoebox' : this.lets ? this.lets(ms) : 'the original'; if (no) this.harm.push(`taken into its loader while it draws (${no})`);
  }
}
/** A frame that has just been unpacked: the original software, asleep, no cable. */
export const fresh = (mac = A, more) => new Unit(mac, stockImage({ mac, ...more }));
/** The same after the first moment of an installation: the note names this copy, and nothing else has been changed. */
export function begun(copy, mac = A) { const u = new Unit(mac, copy); receipt(mac, copy).copy(u.flash.b, RECEIPT); u.boot(); return u; }
/** Nothing starts on it any more. */
export function dead(copy) { const u = begun(copy); for (const o of SLOTS) u.flash.b.fill(0xFF, o, o + 0x1000); u.boot(); return u; }
/** A frame with Shoebox, installed after this copy was made. image: with everything of the original that this one has. both: see ourImage(); 'dead' = two versions that do not work */
export function withShoebox(copy, { mac = A, photos = 3, image, both, ...more } = {}) {
  const { flash: { b }, app } = installed(mac, copy, both === 'dead' ? 0 : photos, { both: !!both, ...more }); if (image) for (const [o, n] of [[0, 0x49000], ...(both ? [] : [[SLOTS[0], SLOT_SIZE]])]) image.copy(b, o, o, o + n); if (both === 'dead') { b.fill(0xFF, SLOTS[0], SLOTS[0] + SLOT_SIZE); program('picpak_family', '1.3.0 dead', 38000, 5).copy(b, SLOTS[0]); }
  const u = new Unit(mac, b); if (u.app && app) { u.app.photos = app.photos; u.app.id = app.id; u.app.finish(); } return u;
}

/** The page as it is built, with a small made-up Shoebox in it. fw: its version; with "dead" in its name it does not work. The start program of the simulated frames takes the place of the one that the page
 *  knows; strange: it does not, so the page has never met it. */
const built = mkdtempSync(join(os.tmpdir(), 'picpak-page-')), REAL = 'f2d1da4ca3351d4ffb64afa8b04a263da30f67a81f0f5826bccbef03699a4c48'; process.on('exit', () => rmSync(built, { recursive: true, force: true }));
export function pageWith({ fw = '1.5.0', size = 40000, strange = false } = {}) {
  const file = join(built, `install_${fw.replace(/\W/g, '_')}${strange ? '_strange' : ''}.html`); if (existsSync(file)) return file;
  if (!existsSync(join(built, 'install.html'))) execFileSync(process.execPath, [at('../../build.mjs'), built, 'install']);
  const app = program('picpak_family', fw, size, 9), manifest = { version: fw.replace(/ .*/, ''), app: { file: 'picpak_family.bin', sha256: sha(app), size: app.length, build: app.subarray(176, 208).toString('hex').slice(0, 9) } };
  const put = (html, id, s) => html.replace(new RegExp(`(<script type="text/plain" id="${id}">)[^<]*`), (_, a) => a + s), hash = t => `'sha256-${createHash('sha256').update(t).digest('base64')}'`;
  let html = put(put(readFileSync(join(built, 'install.html'), 'utf8'), 'fw-manifest', JSON.stringify(manifest)), 'fw-app', app.toString('base64')); const [, script] = html.match(/<script>([^]*)<\/script>\s*<\/body>/), known = script.replace(REAL, sha(stockImage().subarray(0, 0x8000)));
  if (known === script || !html.includes(hash(script))) throw new Error('the start program that the page knows is not in it any more'); if (!strange) html = html.split(script).join(known).replace(hash(script), hash(known)); writeFileSync(file, html); return file;
}

export class World extends Person {
  /** frames: Units. fw: what the page brings along, see pageWith(). files: what is on the disk already. copy: the right copy, for the oracle. fast: the page's clock runs so many times faster where it waits */
  static async make(frames, { files = [], fw = {}, plain = false, deaf = false, fast = 0, copy, view } = {}) {
    const w = Object.assign(new World(), { frames, fw, plain, deaf, fast, copy, granted: [] });
    for (const [name, b] of files) w.puts(name, b); for (const f of frames) { if (fast) f.pace = 0.4; w.guard(f, f === frames[0] ? copy : null); if (!f.running) f.worked = false; }
    process.env.PAGE = pageWith(fw); const o = await openPage(p => w.furnish(p), view && { viewport: view }); Object.assign(w, o); delete process.env.PAGE; return w;
  }
  /** Everything outside of the page, for one tab. */
  async furnish(page) {
    this.page = page; for (const f of this.frames) f.met = false; if (this.deaf) return page.addInitScript(() => { Object.defineProperty(navigator, 'serial', { value: undefined }); }); const { frames } = this; this.ctl = await plugIn(page, frames, { granted: this.granted, present: frames.flatMap((f, i) => (f.there ? [i] : [])) }); this.seen = frames.map(f => f.there);
    frames.forEach((f, i) => { f.show = () => { if (f.there === this.seen[i]) return; this.seen[i] = f.there; this.ctl[f.there ? 'plug' : 'unplug'](i).catch(() => {}); }; });
    if (this.fast) await page.addInitScript(k => { const later = setTimeout; window.setTimeout = (f, n, ...a) => later(f, n > 200 ? Math.max(200, n / k) : n, ...a); for (const c of [Date, performance]) { const now = c.now.bind(c), t0 = now(); c.now = () => t0 + (now() - t0) * k; } }, this.fast);
    await this.sits(page);
  }
  /** The window is closed, or the browser: whatever ran in it is gone at once. Then the page is opened anew, in the same browser. */
  async reopens() {
    const c = this.page.context(); await this.page.close({ runBeforeUnload: false }); const page = await c.newPage(); page.on('pageerror', e => this.errors.push(String(e))); page.on('request', r => { if (!/^(data|blob):/.test(r.url())) this.requests.push(r.url()); });
    await this.furnish(page); await page.goto('file://' + pageWith(this.fw)); await page.waitForSelector('body[data-ready]'); this.last = '';
  }
  /** The computer sleeps for a quarter of an hour: the page stands still meanwhile, and afterwards the clock shows another time. */
  async sleeps() { for (const f of this.frames) f.alone(); await this.page.evaluate(() => { const now = Date.now; Date.now = () => now() + 9e5; }); }
  async close() { for (const f of this.frames) { clearTimeout(f.timer); f.show = null; } await this.browser.close().catch(() => {}); this.leaves(); }

  // ---- the person ----
  /** misses: does not notice that the light of the frame flashes */
  misses = false;
  /** hand: the one that the person takes for the right frame */
  hand = 0; get frame() { return this.frames[this.hand]; }
  /** The screens of the page in their order, all of them; and how many pictures it has interrupted since it began to look for this frame. */
  screens = []; cut = 0;
  /** What a screen should have said, and did not. That fails at the end of the story, not in the middle of it: an older page says less, and has to get as far as the trouble that a story is about. */
  unsaid = [];
  shows(id) { this.screens.push(id); if (!LOOKS.includes(id)) this.cut = 0; }
  /** The one exception from the rule that no picture is interrupted (docs/DESIGN.md, F-D): the original software, after a press on the screen "once", so long after its port has appeared, and so often until the page stops. A reset takes a moment on its
   *  way to a simulated frame, and longer on a busy computer. -> what was wrong this time, or '' */
  lets(ms) { const way = this.screens.filter(id => !['looking', 'pick', 'two'].includes(id)).at(-1); this.cut++; return way !== 'once' ? `the original, from the screen "${way}"` : ms > ONCE.ms + 500 ? `the original, ${Math.round(ms)} ms after its port has appeared` : this.cut > ONCE.often ? `the original, ${this.cut} times` : ''; }
  /** Looks at every step in the memory of a frame before it happens, and knows nothing of the rules of the page: never the start program or the table, never another frame than the one that this is about; once something
   *  works on it, something works at every moment, should the power fail right then; and the original goes only if all of it is in a file that is really there. The same for the first step on a frame that is still as in
   *  the copy, and for its own settings and pictures, which only going back writes: that comes from the copy. Only the place of our list of photos may be made empty without it: what the original had there has been gone
   *  since that list came. And no list of ours is touched before a screen has said that the photos go. */
  guard(f, copy) {
    f.lets = ms => this.lets(ms);
    f.flash.watch = (what, at, remains) => {
      const bad = t => f.harm.push(`${t} (step ${f.flash.steps.length}, ${what} at 0x${at.toString(16)})`), ok = !!outcome(f.flash, f.mac).at(-1)?.works; if (at < 0x9000) bad('its start program or its table is written to'); if (f !== this.frames[0]) bad('written to a frame that nobody has chosen');
      if (f.worked && !ok) bad('nothing on it would start now'); f.worked ||= ok; const slot = SLOTS.find(o => at >= o && at < o + SLOT_SIZE), now = Date.now();
      const b = f.flash.b.subarray(at, at + 4096), empty = x => x.every(y => y === 0xFF), list = copy && at >= 0x350000 && at < 0x360000 && (what === 'erase' || empty(remains().at(-1))) && (empty(b) || !b.equals(copy.subarray(at, at + 4096)));
      if (copy && !list && now - (f.looked || 0) > 1000 && (at < 0x49000 || at >= 0x350000 || (f.flash.steps.length === 1 && f.flash.b.equals(copy)))) { f.looked = now; if (!this.saved(copy)) bad('it is written to, and there is no file with the original'); }
      if (copy && slot && what === 'erase' && f.flash.b.toString('latin1', slot + 80, slot + 86) === 'PicPak' && !this.saved(copy)) bad('the original goes, and there is no file with it');
      if (f.loader && at >= LIST && at < LIST + LIST_SIZE && traces(f.flash.b)) { this.gone = true; if (!this.told) { this.told = true; bad('the photos of the owner go, and no screen has said so'); } }
    };
  }
  /** No frame in the list? The page has said: press its button once. */
  async lists() {
    const f = this.frame; super.lists(); if (!f.there) { if (!f.cable) f.plug(); f.press(); } for (let k = 0; k < 20 && !f.there; k++) await sleep(100); await sleep(150); if (!f.there) return -1; if (!this.granted.includes(this.hand)) this.granted.push(this.hand); return this.hand;
  }
  /** With the hands and the eyes: what the screen says about cable, button and picture. five: after a row of crashes the light of a frame flashes five times at a press */
  async hands(s) {
    if (s.id === 'starts') {      // what can be seen from outside: the light flashes at every press if Shoebox works, but only briefly. The picture changes if there is another one
      const f = this.frame; if (!f.there) f.press(); await sleep(400); const five = f.five && s.buttons.find(b => /flashes five times/.test(b.text)); if (five) { await this.tries(five.text); return true; }
      if (f.app ? !this.misses || f.app.photos.length > 1 : f.running) return false; await this.tries('No, nothing at all'); return true;
    } if (s.id === 'still') { while (this.frame.drawing) await sleep(100); return false; }
    return await this.moves(s) && !s.buttons.some(b => b.first);
  }
  /** -> has anything been done? */
  async moves({ id, title, text }) {
    const f = this.frame, t = title + ' ' + text, still = async () => { while (f.drawing) await sleep(100); }, alone = () => { for (const o of this.frames) if (o !== f && o.cable) o.pull(); };
    if (/Unplug (the others|this one|it, and plug in your frame)/.test(t)) { alone(); if (/plug in/.test(t)) f.plug(); return true; }
    if (/Unplug the frame, and wait half a minute/.test(t)) { f.pull(); f.press(); await sleep(200); await still(); f.plug(); f.press(); await sleep(200); return true; }
    if (/Unplug the frame, plug it in again, press its button once|Unplug it\. Plug it in again with another/.test(t)) { f.pull(); f.plug(); f.press(); await sleep(200); return true; }
    if (/keep it pressed/.test(t)) { await still(); if (f.cable) f.pull(); await sleep(200); f.plug({ button: true }); await sleep(300); return true; }
    if (/Plug the frame into this computer/.test(t)) { if (!f.cable) f.plug(); await sleep(100); if (!f.there) f.press(); await sleep(300); return true; }
    if (/^Plug|plug the frame in again|Plug it in/i.test(t) && !f.cable && !['second', 'second-self', 'need-copy'].includes(id)) { f.plug(); return true; }
    if (/press (the round|its|the) button/i.test(t) && !f.there && !f.loader) { if (!f.cable) f.plug(); f.press(); return true; } return false;
  }
  /** What has to be true of every screen: at most one recommended step, and exactly one where the person has to decide. And what it says about the frame. */
  async checks(s) {
    const no = t => { throw new Error(`${s.id}: ${t}. "${s.title}. ${s.text.slice(0, 400)}"`); }, first = s.buttons.filter(b => b.first), alone = ['looking', 'work', 'pick', 'again', 'hold', 'once', 'bye', 'browser'], f = this.frame;
    if (first.length !== (alone.includes(s.id) ? 0 : 1)) no(`${first.length} recommended buttons (${first.map(b => b.text)})`); if (!s.focus) no('the heading does not have the focus'); if (/undefined|null|NaN|\[object/.test(s.title + s.text)) no('something is missing in its text'); if (!f) return;
    // The page holds the frame: then there is a button that lets it go, on every screen where somebody can stop to think. (On the first ones it has not looked for a frame yet: if one waits in its loader there, another page has left it so.)
    // If it says that it cannot reach the frame any more, it had it in its hands, and the watchdog has to be set, unless a test has spoiled that (loose). Whose cable comes out in the first moment has none, either; everywhere the page only says what
    // helps. That waiting helps is not promised to anybody
    const lost = /cannot reach your frame any more/.test(s.text), waits = f.loader && !(f.dog.seconds && f.dog.seconds < 6); if (lost && f.loader && !f.dog.seconds && !this.loose) no('nothing lets it start');
    // On the way on which a picture is interrupted that has to be said, before anybody presses the button; and nowhere that it does no harm
    if (s.id === 'once' && !/begins to change its picture.*this page stops that, in the middle of the picture.*half changed, until the next one is drawn/.test(s.text)) this.unsaid.push('once: it does not say what happens'); if (/(no|any) harm|harmless/.test(s.text.replace('Nobody has measured whether that does the screen any harm', ''))) no('nobody has measured that');
    // Its button was held down, and the cable carries no data: this page cannot see it, and nothing but a page lets it start. Whoever gives up here has to know that
    if (s.id === 'none' && f.loader && !f.dog.seconds && !/may be waiting for this page now, and as long as it does that its button does nothing/.test(s.text)) this.unsaid.push('none: the frame waits for good, and that is not said');
    // Its loader has answered this page, and no watchdog runs: whatever has gone wrong, and wherever somebody goes from there, also back to the first screen, it says so. (While it is still looking or writing it has the frame in its hands.)
    if (f.loader && f.met && !f.dog.seconds && !['looking', 'work', 'pick'].includes(s.id) && !/Perhaps the frame is still waiting for this page, and then its button does nothing\./.test(s.text)) this.unsaid.push(`${s.id}: the frame waits for good, and that is not said`);
    if (/quarter of an hour|(starts?|stops? waiting) by itself in|does not end by itself/.test(s.text)) no('it promises that waiting helps, or that it does not');
    // Told to start, one whose button was held when it was plugged in does so a moment later, by its watchdog
    if (waits && f.cable && !f.pulled && !s.leash && !lost && !['welcome', 'nothing', 'held', 'press-once', 'hold', 'once', 'none', 'still', 'two', 'again', 'pick', 'looking', 'work', 'starts', 'trouble'].includes(s.id)) no('no way to stop');
    const steps = f.flash.steps.length, p = outcome(f.flash, f.mac).at(-1), whole = o => validProgram(f.flash.b.subarray(o, o + SLOT_SIZE)); if (['welcome', 'gift'].includes(s.id)) { this.before = steps; this.had = p && { o: SLOTS[p.slot], sum: sha(f.flash.b.subarray(SLOTS[p.slot], SLOTS[p.slot] + SLOT_SIZE)) }; }
    if (s.id === 'welcome') this.told = false; if (/(photos|pictures)\b.{0,90}go away|also its photos/.test(s.text)) this.told = true;
    if (/Nothing was changed/.test(s.title + s.text) && steps !== this.before) no(`${steps - this.before} steps were written`); if (/[Nn]othing is lost/.test(s.text) && this.gone) no('the photos that were on the frame are gone'); if (/[Nn]othing is lost|original software is not lost/.test(s.text) && this.copy && !this.kept(this.copy)) no('the original is neither on the frame nor in a file');
    if (/went back to its original software|gone back to it again/.test(s.title + s.text) && !(p?.works && p.project === 'PicPak')) no('the original does not start'); if (new Set(s.buttons.map(b => b.text)).size < s.buttons.length) no('two buttons with the same name'); if (/original software is still on the frame/.test(s.text) && !SLOTS.some(o => whole(o)?.project === 'PicPak')) no('it is not');
    if (/Shoebox that was on the frame is still there/.test(s.text) && (!this.had || sha(f.flash.b.subarray(this.had.o, this.had.o + SLOT_SIZE)) !== this.had.sum)) no('it is not'); if (/Everything is written already/.test(s.text) && !p?.works) no('it is not');
    if (/it is what starts (on the frame|there)/.test(s.text) && p?.project !== 'PicPak') no('it is not');
    if (/original software is only in your copy/.test(s.text) && SLOTS.some(o => whole(o)?.project === 'PicPak')) no('it is on the frame, too'); if (/original software itself is still on your frame/.test(s.text) && !SLOTS.some(o => whole(o)?.project === 'PicPak')) no('it is not');
    if (/goes on (with its original software|working as it is|as before)|frame goes on with the Shoebox/.test(s.text) && !p?.works) no('nothing starts'); if (/[Uu]nplug the frame and close this page/.test(s.text) && waits && f.cable) no('it still waits in its loader');
    // It waits for good, as far as it knows: only this page, or the next one, leads it out of there. Its button does nothing, and whoever unplugs it and goes away leaves it so until its battery is empty
    if (f.loader && !f.dog.seconds && /[Uu]nplug the frame and close this page|ten seconds\? Then press the round button/.test(s.text)) no('nothing but this page lets it start');
  }
  /** It was told to start, and does. One whose button was held when it was plugged in needs a moment for that: only its watchdog leads out of its loader. */
  async started(f = this.frame) { for (let i = 0; i < 60 && f.loader; i++) await sleep(50); return !f.loader; }
  /** What starts on this frame, in the end? */
  runs(f = this.frame) { const p = outcome(f.flash, f.mac).at(-1); return p?.works ? { picpak_family: 'shoebox ' + buildOf(f.flash.b, p.slot), PicPak: 'original' }[p.project] : 'nothing'; }
  /** Is the original software safe: complete on the frame, or in a file that is really there? */
  kept(copy, f = this.frame) {
    const o = SLOTS.find(o => copy.subarray(o + 80, o + 86).toString() === 'PicPak' && copy[o] === 0xE9), part = copy.subarray(o, o + SLOT_SIZE); return SLOTS.some(o => f.flash.b.subarray(o, o + SLOT_SIZE).equals(part)) || this.saved(copy);
  }
  fine() { check(!this.unsaid.length, 'every screen has said what it has to say ' + this.unsaid.join('; ')); check(!this.spoiled.length, 'the page has not deleted, emptied or replaced a file ' + this.spoiled.join()); check(this.requests.every(u => u.startsWith('file://')), 'no network requests'); check(!this.errors.length, 'no script errors ' + this.errors.join()); for (const f of this.frames) check(!f.harm.length, 'the panel was left in peace ' + f.harm.join()); }
}

/** Somebody who presses the button only when the cable is in already, so many times: then the frame wakes up in the usual way, and runs its own program. After that they do it right. */
export function pressesLate(w, times = Infinity) {
  const { moves } = w; let n = 0;
  w.moves = async s => { const f = w.frame; if (!['held', 'hold'].includes(s.id) || n++ >= times) return moves.call(w, s); while (f.drawing) await sleep(100); if (f.cable) f.pull(); await sleep(200); f.plug(); f.press(); await sleep(300); return true; };
}

/** While one of the first `times` screens with such a heading is there, the memory does not answer from there to there. */
export const gap = (w, f, from, to, title, times = 1) => {
  const { command } = f, { heads } = w; let dark = false, n = 0; w.heads = t => { dark = title.test(t) && n++ < times; heads?.(t); };
  f.command = function (p) { const { b } = this.flash, at = p.length >= 16 ? p.readUInt32LE(8) : 0; if (!dark || ![0x13, 0x0E].includes(p[1]) || at >= to || at + p.readUInt32LE(12) <= from) return command.call(this, p); const was = Buffer.from(b.subarray(from, to)); b.fill(0xFF, from, to); try { return command.call(this, p); } finally { was.copy(b, from); } };
};

/** This place in the memory reads differently each time, as long as f.restless is set. */
export function restless(f, place) {
  const { command } = f; let n = 0; f.restless = true;
  f.command = function (p) { const { b } = this.flash, at = p.length >= 16 ? p.readUInt32LE(8) : 0; if (!this.restless || ![0x13, 0x0E].includes(p[1]) || at > place || at + p.readUInt32LE(12) <= place) return command.call(this, p); const was = b[place]; b[place] = n++; try { return command.call(this, p); } finally { b[place] = was; } };
}

/** Run the tests that are named on the command line, or all, each in a world of its own. --list: only print their names, for run.sh. Exit code 2: the browser has failed, not the page. */
export async function run(tests, passed) {
  if (process.argv[2] === '--list') { console.log(Object.keys(tests).join('\n')); process.exit(0); }
  const want = process.argv.slice(2), every = Object.keys(tests), none = want.filter(w => !every.some(n => n.includes(w))), names = every.filter(n => !want.length || want.some(w => n.includes(w))); let failed = 0, broken = 0;
  if (none.length || !names.length) { console.log('FAILED: there is no such test: ' + none.join(', ')); process.exit(1); }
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
