// SPDX-License-Identifier: MIT
const HELP = `The installer page in a real browser, connected to the real test frame (tools/bridge.py opens no other one), with a person who only does what is on the screen (install/person.mjs):
  install_device.mjs read               looks what is on the frame. Nothing is written, and the frame goes on; also one that waits in its loader because something was stopped before
  install_device.mjs update COPY.bin    an older Shoebox: to the version in the page
That is all that a real frame gets, once for each version. The others are for the rehearsal below (until 2026-12-24 they ran on the real frame, too):
  install_device.mjs again COPY.bin     the same version once more, "for someone else": afterwards both halves hold Shoebox
  install_device.mjs back COPY.bin --erase-everything-on-the-frame
      back to the original software. Only without photos on the frame: they would be lost. The bridge ignores the restart at the end, because the original would switch USB off after some seconds, and only its
      button brings it back. So afterwards the frame waits in its loader for the next step
  install_device.mjs first COPY.bin --erase-everything-on-the-frame
      from there: the page makes its own copy, twice, both compared with COPY.bin, and installs Shoebox
COPY.bin: the copy of the original software from before Shoebox. It is chosen when the page asks for it.
When another screen comes than the expected ones, its title and text are printed, and nothing is clicked any more. Exit code 0 only if all of it is as it should be. PAGE: another page than web/install.html (node web/build.mjs makes that one).
Without a frame:
  install_device.mjs rehearsal                                 all of this with a simulated chip, one after the other
  PY=tests/simulated_bridge.py install_device.mjs read         against the whole firmware on the simulated board, until the loader is needed, which that one does not have`;
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import os from 'node:os';
import { fileURLToPath } from 'node:url';
import { SerialLink } from '../../src/link.js';
import { BridgePort } from '../../../tools/serialport.mjs';
import { at, check, log, openPage, realSerial } from './common.mjs';
import { Person } from './install/person.mjs';
const [part, file, ok] = process.argv.slice(2), ERASE = '--erase-everything-on-the-frame', sleep = ms => new Promise(r => setTimeout(r, ms)), sha = b => createHash('sha256').update(b).digest('hex');
if (part === '--list') { console.log('rehearsal'); process.exit(0); }
/** part: other = what is clicked where it is not the recommended button, only = the screens on which something may be done, end = where it ends, may = which parts of the memory may be written to (other half: the one that does not run) */
const OWNER = { welcome: 'Update it' }, WAY = ['welcome', 'press-once'], SHOEBOX = ['older', 'newest', 'newer', 'unwell'], PARTS = {
  read: { other: OWNER, only: WAY, end: [...SHOEBOX, 'original', 'begun', 'gave-up', 'going-back', 'torn', 'no-note', 'dead', 'unknown'], may: [] },
  update: { other: OWNER, only: [...WAY, 'older', 'need-copy'], end: ['ready'], may: ['start records', 'other half'] },
  again: { other: { ...OWNER, newest: 'Install Shoebox again' }, only: [...WAY, 'newest', 'need-copy'], end: ['ready'], may: ['start records', 'other half'] },
  back: { other: { ...OWNER, older: 'Bring the original', newest: 'Bring the original', newer: 'Bring the original' }, only: [...WAY, 'older', 'newest', 'newer', 'need-copy', 'sure-back'], end: ['restored'], may: ['its settings', 'start records', 'radio', 'our settings', 'our note', 'half 0', 'half 1', 'photos'] },
  first: { other: {}, only: ['welcome', 'held', 'original', 'why', 'save', 'second', 'sure', 'installed', 'gift'], end: ['ready'], may: ['start records', 'our settings', 'our note', 'other half'] },
};
if (part === 'rehearsal') await rehearsal(); const job = PARTS[part];
if (!job || (part !== 'read' && !file) || (['back', 'first'].includes(part) && ok !== ERASE)) { console.log(HELP); process.exit(2); }
if (!process.env.PY?.includes('simulated') && !['read', 'update'].includes(part)) { console.log(`REFUSED: ${part} is for the simulated chip only, never for a real frame (docs/DEVELOPER.md, "The test frame")`); process.exit(2); }
process.umask(0o077);                                    // what is saved here is everything that was on the frame: only this user may read it, and it goes at the end
const print = console.log; console.log = (...a) => print(...a.map(s => String(s).replace(/picpak-original-[0-9A-F]{12}(-[0-9a-f]{16})?/g, 'picpak-original-(address and sum)').replace(/([0-9A-F]{2}:){5}[0-9A-F]{2}/gi, '(address)')));      // logs are kept, and shown to others

const SIMULATED = !!process.env.PY?.includes('simulated'), BOARD = /simulated_bridge\.py$/.test(process.env.PY || ''); if (SIMULATED) { log('SIMULATED FRAME, no hardware'); process.env.PAGE ||= (await import('./install/world.mjs')).pageWith(); }
const PAGE = process.env.PAGE || at('../../install.html'), copy = file && readFileSync(file); log(`${part}. Page SHA-256`, sha(readFileSync(PAGE)), new Date().toISOString());
/** What the frame says about itself, asked without the page. null: nothing */
async function asks(ms) {
  const port = new BridgePort(); try { for (const end = Date.now() + ms; Date.now() < end; await sleep(500)) { const link = new SerialLink(port); try { return await (await link.open()).hello(3000); } catch { /* not yet */ } finally { await link.close(); } } return null; } finally { port.bridge.stop(); }
}
const half = i => +i.partition.slice(-1), about = i => (i ? `Shoebox ${i.fw} (${i.build}) in half ${half(i)}, ${i.update}, ${i.photos} photos, store ${i.store}${i.other ? `, other half: ${i.other}` : ''}` : 'nothing: it waits in its loader, sleeps, or has its original software');
const SETTINGS = ['interval', 'shuffle', 'battery_mark', 'name', 'daily_at', 'zone'], kept = i => JSON.stringify([i.photos, ...SETTINGS.map(k => i[k])]);
/** Everything that went to the loader: the areas that were written to, by their names. Whatever it is, it is counted on the way out, not asked of the page. */
const AREAS = [[0x9000, 'its start program or table'], [0x49000, 'its settings'], [0x4B000, 'start records'], [0x4C000, 'radio'], [0x4F000, 'our settings'], [0x50000, 'our note'], [0x1D0000, 'half 0'], [0x350000, 'half 1'], [0x1000000, 'photos']], READS = [0x08, 0x09, 0x0A, 0x0B, 0x0D, 0x0E, 0x13, 0x14];
function written(out) {
  const all = Buffer.concat(out), sums = {}; for (let i = 0; (i = all.indexOf(0xC0, i)) >= 0;) {
    const end = all.indexOf(0xC0, i + 1); if (end < 0) break; if (all[i + 1] !== 0 || end - i < 9) { i = end; continue; }
    // What is said to Shoebox itself went out here, too, and a number in it can look like the beginning of a command (one run in 256). But a command says how long it is, and the loader takes no other
    const p = []; for (let k = i + 1; k < end; k++) p.push(all[k] === 0xDB ? (all[++k] === 0xDC ? 0xC0 : 0xDB) : all[k]); const b = Buffer.from(p), op = b[1]; if (b.length < 8 || b.readUInt16LE(2) !== b.length - 8) { i = end; continue; }
    i = end + 1; if (READS.includes(op) || op === 0x11 || op === 0x12) continue;
    if (op !== 0x10) { sums[`unknown command ${op.toString(16)}`] = 1; continue; } const size = b.readUInt32LE(8), from = b.readUInt32LE(20); for (let o = from; o < from + size; o += 4096) { const [, name] = AREAS.find(([e]) => o < e) || [0, 'beyond its memory']; sums[name] = (sums[name] || 0) + 4096; }
  } return sums;
}

const person = new Person(); let browser, bridge, before = null; const bye = () => { person.leaves(); }; process.on('exit', bye); for (const s of ['SIGINT', 'SIGTERM']) process.on(s, () => process.exit(1));
try {
  if (part !== 'first') { before = await asks(BOARD ? 30000 : 8000); log('the frame says before:', about(before)); if (part !== 'read') check(before, before ? 'Shoebox runs on it' : 'Shoebox runs on it. If something was stopped before, it waits in its loader: the part "read" lets it start again'); if (part === 'back') check(!before.photos, 'no photos on it that would be lost (tests/owner.py save, empty)'); }
  const o = await openPage(async p => { bridge = await realSerial(p); await person.sits(p); }, { file: 'install.html' }); ({ browser } = o); const brings = await o.page.evaluate(() => JSON.parse(document.querySelector('#fw-manifest').textContent)); log(`the page brings Shoebox ${brings.version} (${brings.app.build})`);
  if (file) person.picks.push(file); if (part === 'first') person.picks.length = 0;
  let last = '', since = 0, bar = ''; const steps = [], ends = () => { if (last) { steps.push([last, (Date.now() - since) / 1000]); log(`     ${((Date.now() - since) / 1000).toFixed(1)} s`); } };
  person.event = async s => {
    const name = `${s.id}: ${s.title}`; if (name !== last) { ends(); last = name; since = Date.now(); bar = ''; log(`screen ${name}`); if ((part === 'read' && job.end.includes(s.id) && !SHOEBOX.includes(s.id)) || s.id === 'sure-back') await bridge.call('hold', { on: true }); }
    const [left] = s.text.match(/(This takes about|About|Less than|Checking everything)[^.…]*[.…]/) || []; if (s.id === 'work' && left && left !== bar) log(`     after ${((Date.now() - since) / 1000).toFixed(0)} s it says: ${bar = left}`); return false;
  };
  let s; try { s = await person.follow(job.end, { other: job.other, only: job.only, ms: 1800000 }); } catch (e) {
    if (!BOARD || !/\(still\)/.test(e.message)) throw e;      // the board has restarted, but it has no loader
    const held = Buffer.concat(bridge.traffic.in).includes(Buffer.from('a55a01e1', 'hex')) && /"held":[1-9]/.test(Buffer.concat(bridge.traffic.in).toString('latin1')); check(held, 'the whole firmware was held (LOADER), and the page has gone on to its loader. The simulated board has none, so that is all that can be seen here');
    console.log('INSTALLER PAGE WITH THE SIMULATED BOARD: PASSED (as far as its loader)'); process.exit(0);
  }
  ends(); check(true, `${s.title}. ${s.text.slice(0, 500)}`); last = '';
  if (part === 'read') { const found = s.id; if (!SHOEBOX.includes(found)) log('its button would have to be pressed after a start, so it stays in its loader'); await person.click('Stop here, and let'); s = await person.follow('bye', { only: [s.id], other: { [s.id]: () => {} }, ms: 60000 }); s.found = found; check(/Nothing was changed/.test(s.title), s.title); }
  if (part === 'first') { const all = person.files(); check(all.length === 2 && all.every(f => readFileSync(f).equals(copy)), `the page has saved ${all.length} copies, and both are COPY.bin, byte for byte`); }
  if (part === 'back') check(/byte for byte/.test(s.text), 'the page has compared all of it with the copy; the restart was held back by this test');
  const sums = written(bridge.traffic.out), other = before ? `half ${1 - half(before)}` : ['half 0', 'half 1'].find(h => sums[h]), may = job.may.map(a => (a === 'other half' ? other : a)), odd = Object.keys(sums).filter(a => !may.includes(a));
  check(!odd.length, `what went over the cable: ${Object.entries(sums).map(([a, n]) => `${a} ${n >> 10} KB`).join(', ') || 'nothing was written'}${odd.length ? `. NOT ALLOWED: ${odd.join(', ')}` : ''}`);
  check(o.requests.every(u => u.startsWith('file://')), 'no network requests'); check(!o.errors.length, 'no script errors ' + o.errors.join());
  log('screens:', person.path.filter((p, i, l) => p !== l[i - 1]).join(' > ')); log('seconds:', steps.map(([n, t]) => `${n.split(':')[0]} ${t.toFixed(1)}`).join(', '));
  await browser.close(); bridge.stop(); await sleep(500); const waits = part === 'back' || (part === 'read' && !SHOEBOX.includes(s.found)), after = await asks(waits ? 3000 : 60000); log('the frame says after:', about(after));
  if (waits) check(!after, 'it waits in its loader'); else if (part === 'read') check(after && (!before || (after.build === before.build && half(after) === half(before) && kept(after) === kept(before))), before ? 'it runs as before, with the same photos and settings' : 'it runs again');
  else { check(after?.build === brings.app.build && after.update === 'confirmed' && !after.safe_mode, 'the version of the page runs, and is confirmed'); if (before) check(half(after) !== half(before) && kept(after) === kept(before), 'from the other half, with the same photos and settings'); if (after.other) check(after.other === (part === 'first' ? 'original' : 'shoebox'), `the other half: ${after.other}`); }
  console.log(`INSTALLER PAGE WITH ${SIMULATED ? 'A SIMULATED FRAME, no hardware' : 'THE REAL FRAME'}: PASSED (${part})`);
} catch (e) { console.log(`STOPPED (${part}): ${e.message}`); const said = await person.page?.evaluate(() => document.querySelector('[data-fill=log]').textContent).catch(() => ''); if (said) console.log(said); console.log('Nothing was clicked after that. If the frame was in its loader it still waits there, on battery, too: any part can be begun again and finds that out.'); process.exitCode = 1; } finally { await browser?.close().catch(() => {}); bridge?.stop(); }

/** Everything against a simulated chip: from 1.3.0 next to the original to 1.4.0, the same once more, back, and the first installation. And that it stops where it should. */
async function rehearsal() {
  const { A, outcomeOf, stockImage, withShoebox } = await import('./install/world.mjs'), dir = mkdtempSync(os.tmpdir() + '/picpak-rehearsal-'), flash = dir + '/flash', image = dir + '/copy.bin', orig = stockImage({ mac: A }); process.on('exit', () => rmSync(dir, { recursive: true, force: true }));
  writeFileSync(image, orig); writeFileSync(flash, withShoebox(orig, { fw: '1.3.0' }).flash.b); const now = () => readFileSync(flash), runs = () => outcomeOf(now());
  const go = (photos, ...args) => { console.log(`\n== ${args.join(' ').replace(dir, '...')}`); const r = spawnSync(process.execPath, [fileURLToPath(import.meta.url), ...args], { env: { ...process.env, PAGE: '', PY: at('install/simulated_bridge.mjs'), SIM_FLASH: flash, SIM_PHOTOS: String(photos) }, encoding: 'utf8', maxBuffer: 1 << 26 }); process.stdout.write(r.stdout.replace(/^.*console log TRACE.*\n/gm, '') + r.stderr); return r; };
  const works = (photos, ...args) => check(go(photos, ...args).status === 0, `${args[0]} works: it runs ${runs()}`), stops = (re, photos, ...args) => { const was = now(), r = go(photos, ...args); check(r.status === 1 && re.test(r.stdout), `${args[0]} stops, and says why`); check(now().equals(was), 'and nothing was written'); };
  works(3, 'read'); works(3, 'update', image); stops(/another screen than expected \(newest\)/, 3, 'update', image); stops(/it waits in its loader: the part "read" lets it start/, 3, 'again', image); works(3, 'read'); works(3, 'again', image); stops(/no photos on it that would be lost/, 3, 'back', image, ERASE);
  works(0, 'back', image, ERASE); const held = () => check(now().equals(orig) && existsSync(flash + '.held'), 'its memory is the copy, and it waits in its loader'); held(); works(0, 'read'); held(); works(0, 'first', image, ERASE); check(runs().startsWith('shoebox 1.4.0'), runs()); check(now().subarray(0x50000, 0x1D0000).equals(orig.subarray(0x50000, 0x1D0000)), 'next to the original');
  console.log('REHEARSAL PASSED, no hardware'); process.exit(0);
}
