#!/usr/bin/env node
// SPDX-License-Identifier: MIT
const HELP = `Flash access to the test frame, with the very same code as the pages (web/src/installer.js and approach.js).

  ppflash.mjs info                       what is on the frame, and what can be done with it; it starts again afterwards
  ppflash.mjs read ADDR SIZE FILE        read flash (checked)
  ppflash.mjs backup FILE                copy of all 16 MiB
  ppflash.mjs compare BACKUP.bin         is the flash identical to this copy?
  ppflash.mjs install BACKUP.bin         first installation next to the original software
  ppflash.mjs update [BACKUP.bin]        new program into the half that is not running. As long as the original software is in there the copy is needed: from then on it is the only one
  ppflash.mjs restore-stock BACKUP.bin   everything back to the copy, byte for byte
  ppflash.mjs rescue BACKUP.bin --dead   the same for a frame that does not start any more, or does nothing: you have seen that (docs/RESTORE.md)
  ppflash.mjs repair [--dead]            our program once more into its own half, without a copy: only next to the complete original, which stays as it is. --dead: ours would still start, and you have seen that the frame does nothing
  ppflash.mjs clear-receipt              remove a damaged note (its writing was cut off), if nothing else of ours is on the frame
  ppflash.mjs bootlog [SECONDS]          restart, print the log (2 s), then hold the frame in the loader, if it lets itself be held then
  ppflash.mjs run                        restart

The program on the frame is asked first: it has to hold still, and to say whether it works. A frame that waits in its loader already is taken as it is.
  --still            the frame says nothing (the original software, or a program that does not work), and you have seen that its picture stands still, right now: that is good for one minute. Without
                     this it is not restarted
  --stay             hold the frame in the loader at the end
  --app FILE         another program than fw/prebuilt/ (bench builds)
  --vouched          nothing on the frame says any more which copy belongs to it, and you are sure that it is this one. Or its note names another copy of this frame, and that file is lost:
                     then an older one will do, for restore-stock and rescue only
  --untried-loader   go on although nobody has tried our software with the start program of this frame yet
  --wait SECONDS     bench: hold the frame for so long before the end, as a page does that waits for its person; then it has to be in its loader still
  --limit SECONDS    bench: how long a frame stays in its loader when nobody asks it anything (720); then it starts by itself
  --cut ADDR:PART    for the simulated chip only, a real frame is refused: hard reset while ADDR is written; then prints the start-up log. PART = 0..1 of the data (of a program: without its first
                     sector, which is written last), "erase" = in the first erase there, "start" = in that last write, which lets a program in
"install" and "update" end when the program is written, checked and selected. That it works only the frame can say: tools/picpak.py info, or bootlog.
After --cut the simulated chip is taken into its loader at once, whatever it does. There is no command that writes or erases an arbitrary area. Only the frame that
test-frame.local names is ever opened (ttycheck.py): its USB serial number is checked on the open port, and its address (MAC) is read from the chip before every write.`;
import { readFileSync, writeFileSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { fileURLToPath } from 'node:url';
import { BridgePort } from './serialport.mjs';
import { Installer } from '../web/src/installer.js';
import { clock, enter } from '../web/src/approach.js';
import { Stop } from '../web/src/protocol.js';
import { imageInfo, otaSectors, FLASH_LIMIT, SECTOR, SLOTS } from '../web/src/stock.js';
import { md5 } from '../web/src/md5.js';
for (const s of [process.stdout, process.stderr]) s.on('error', () => {});      // whoever read the output has gone: finish properly all the same
const at = f => fileURLToPath(new URL(f, import.meta.url)), a = process.argv.slice(2), flag = (n, value) => { const i = a.indexOf('--' + n); return i < 0 ? undefined : a.splice(i, value ? 2 : 1)[value ? 1 : 0]; };
const appFile = flag('app', true), cut = flag('cut', true), wait = Number(flag('wait', true) ?? 0), limit = Number(flag('limit', true) ?? 720), [stay, still, dead, vouched, loader] = ['stay', 'still', 'dead', 'vouched', 'untried-loader'].map(n => !!flag(n)), [cmd, ...args] = a, say = (...x) => console.log(...x), sleep = ms => new Promise(r => setTimeout(r, ms));
const COMMANDS = { info: [0], read: [3], backup: [1], compare: [1], install: [1], update: [0, 1], 'restore-stock': [1], rescue: [1], repair: [0], 'clear-receipt': [0], bootlog: [0, 1], run: [0] };
if (!COMMANDS[cmd]?.includes(args.length) || args.some(x => x.startsWith('--')) || (cmd !== 'repair' && dead !== (cmd === 'rescue')) || !(wait >= 0) || !(limit >= 5 && limit <= 720)) { say(HELP); process.exit(2); }

const manifest = JSON.parse(readFileSync(at('../fw/prebuilt/manifest.json'))), app = new Uint8Array(readFileSync(appFile || at('../fw/prebuilt/' + manifest.app.file)));
if (!appFile && createHash('sha256').update(app).digest('hex') !== manifest.app.sha256) throw new Error('REFUSED: fw/prebuilt does not match its manifest');
const padded = new Uint8Array(app.length + 4096).fill(0xFF); padded.set(app); const info = await imageInfo(padded);
if (info?.project !== 'picpak_family') throw new Error('REFUSED: not a program of ours');
let f; const port = new BridgePort(), seen = still && clock(), make = () => (f = Object.assign(new Installer(port, { manifest: { ...manifest, version: info.version }, files: { [manifest.app.file]: app } }, t => process.env.VERBOSE && say('  ', t.trim())), { limit })), t0 = Date.now(), secs = () => ((Date.now() - t0) / 1000).toFixed(1) + ' s'; make();
let shown = 0; const now_and_then = text => { if (Date.now() - shown > 10000) { shown = Date.now(); say('  ' + text); } }, progress = p => { if (p === 1) shown = 0; now_and_then(`${(100 * p).toFixed(0)} %  ${secs()}`); }, copy = () => (args[0] ? new Uint8Array(readFileSync(args[0])) : undefined);

const listen = () => { let text = ''; port.tap = b => { text += b.toString('latin1'); }; return () => { port.tap = null; say('---- start-up log\n' + text.replace(/[^\x20-\x7e\n]/g, '').replace(/\n+/g, '\n').trim() + '\n----'); }; };
/** Into the loader, the way of the pages: it may wait there already. Otherwise the program on the frame has to hold still and say whether it works. If nothing answers at all, somebody has to have seen that the picture stands
 *  still: `word`, a clock since then. Then it is quick: the original software switches USB off a few seconds after its start, and only its button brings it back. */
async function take(word) {
  await enter(port, make, { expect: port.mac, still: word, hello: 3000, busy: () => now_and_then('waiting: the frame is busy'), met: said => { if (said.mac !== port.mac) throw new Error(`REFUSED: ${said.mac} answered, not ${port.mac}.`); },
    look: running => { if (cmd !== 'info') say('running now:', JSON.stringify(brief(running))); } });
}
async function begin() {
  await port.open(); await port.close(); if (!port.mac) throw new Error('REFUSED: the port does not say which frame this is.');
  if (cut && !SIMULATED()) throw new Error('REFUSED: --cut is for the simulated chip only, never for a real frame (docs/DEVELOPER.md, "The test frame").');
  try { await take(seen); } catch (e) { throw e.code === 'silent' && !e.again ? new Stop('silent', 'The frame says nothing.', 'If it has the original software, or a program that does not work: look whether its picture stands still, then the same command with --still.') : e; }
}
/** No maker gives an address that begins like this. */
const SIMULATED = () => /^02:/.test(port.mac);
const records = async g => otaSectors(await g.records()).map(r => ({ state: null, ...r })), brief = r => r && { slot: r.slot, build: r.build, confirmed: r.confirmed, safe: r.safe, version: r.version };
/** For the bench: into the loader again, and it stays there. The simulated chip at once, whatever it does. A real frame has just started: nobody knows what it does, so it is asked, and one that says nothing is left alone. */
async function seize() {
  if (SIMULATED()) for (const end = Date.now() + 10000; ; await sleep(100)) try { await make().open({ expect: port.mac, still: true }); break; } catch (e) { if (Date.now() > end || e.code === 'wrong-frame') throw e; }
  else try { await take(); } catch (e) { if (e.code !== 'silent' || e.waiting) throw e; return say('It says nothing now, so it was left alone. Into the loader: look whether its picture stands still, then ppflash.mjs info --still --stay.'); }
  say('USB and loader reachable:', JSON.stringify({ records: await records(f) })); await f.leave();
}
/** --cut: the next write that is meant is cut off by a hard reset. -> { hit(): has that happened, end(): prints the log of the start after it } */
function scissors() {
  const [where, part] = cut.split(':'), timed = part === 'erase' || part === 'start', write = f.loader.writeFlash.bind(f.loader), there = Number(where), rest = !timed && SLOTS.includes(there); let hit = false, end;
  const meant = ({ address, data }) => (rest ? data.length > SECTOR && address === there + SECTOR : address === there && (part !== 'start' || (data.length === SECTOR && data[0] === 0xE9)));
  f.loader.writeFlash = o => (!meant(o.fileArray[0]) || hit ? write(o) : new Promise((yes, no) => {
    const now = async () => { if (hit) return; hit = true; f.waiting = false; say(`  RESET while 0x${there.toString(16)} is written (${part}), ${secs()}`); end = listen(); await port.bridge.call('cut'); no(new Error('cut')); };
    if (timed) setTimeout(now, 25); write({ ...o, reportProgress: (i, done, total) => { o.reportProgress?.(i, done, total); if (!timed && total && done / total >= Number(part)) now(); } }).then(yes, e => hit || no(e));
  }));
  return { hit: () => hit, end: () => end() };
}
const JOBS = {
  async info() {
    const s = await f.situation(), { state, actions, running, ...facts } = s; say(JSON.stringify({ situation: { state, actions }, ...facts, running: brief(running), records: await records(f) }, null, 1));
  },
  async read() { writeFileSync(args[2], await f.read(Number(args[0]), Number(args[1]), progress), { flag: 'wx', mode: 0o600 }); },
  async backup() { const b = await f.backup(progress); writeFileSync(args[0], b, { flag: 'wx', mode: 0o600 }); say('sha256', createHash('sha256').update(b).digest('hex'), secs()); },
  async compare() { const b = copy(), diff = []; for (let o = 0; o < FLASH_LIMIT; o += 65536) if (await f.sum(o, 65536) !== md5(b.subarray(o, o + 65536))) diff.push('0x' + o.toString(16)); say(diff.length ? 'DIFFERENT in the 64 KiB blocks ' + diff.join(' ') : 'IDENTICAL, all 16 MiB', secs()); if (diff.length) failed = 1; },
  install: async () => written(await f.install(copy(), progress, { loader })), update: async () => written(await f.update(progress, copy(), { loader })),
  'restore-stock': async () => back(await f.restore(copy(), progress, { vouched })), rescue: async () => back(await f.rescue(copy(), progress, { dead, vouched })),
  repair: async () => written(await f.repair(progress, { dead, loader })),
  'clear-receipt': async () => { await f.clearReceipt(); say('written: the damaged note is gone, nothing else was touched'); }, async run() {},
}, written = next => say(`written, checked and selected: ${info.version} ${next.build} in half ${next.slot}. At its next start the frame tries it once. Whether it works only the frame can say (tools/picpak.py info, or bootlog)`);
const names = l => l.map(o => '0x' + o.toString(16)).join(' '), back = ({ worn, left }) => { say(`written and compared: the memory is the same as the copy, byte for byte${worn.length + left.length ? ', except where it is worn out' : ''}`);
  if (worn.length) say(`worn out, 4 KiB each: ${names(worn)}. The original needs none of them to start. One of its pictures may be damaged, and what was there before may still be there`); if (left.length) say(`could not be erased: ${names(left)}. It is ours, and the original does not use it`); };
/** What the page asks its person, or does by itself, is said to this tool like this. */
const HERE = { silent: 'ppflash.mjs run', 'other-half': 'update BACKUP.bin', loader: '--untried-loader', vouch: '--vouched' }; let failed = 0;
try {
  await begin(); if (cmd !== 'info') say('MAC checked:', f.mac);
  if (cmd === 'bootlog') { await f.leave(); await port.open(); const end = listen(); await port.bridge.call('cut'); await sleep(Number(args[0] || 2) * 1000); end(); await port.close(); await seize(); }
  else {
    const c = cut && scissors();
    try { await JOBS[cmd](); if (cut) { say('the cut did not happen: nothing was written there'); failed = 1; } else if (cmd !== 'info') say(`${cmd}: finished, ${secs()}`); } catch (e) {
      if (!c?.hit()) throw e;
      await sleep(cmd === 'update' ? 2500 : 1500); c.end(); await f.leave(); await port.close().catch(() => {}); await seize(); port.bridge.stop(); process.exit(0);
    }
    if (wait) { await sleep(1000 * wait); if (await f._ask(() => f.readMac()) !== f.mac) throw new Error('The frame is not there any more.'); say(`still in its loader after ${wait} s of waiting, ${secs()}`); }
    if (stay) await f.leave(); else await f.finish();
  }
} catch (e) { say('FAILED:', e.message.replace(/[^.!?]$/, '$&.') + (f.mac && HERE[e.code] ? ` (Here: ${HERE[e.code]})` : ''), f.changed ? 'Something was written before that: do the same once more, or go back to the original software with your copy.' : 'Nothing was changed.'); failed = 1; if (process.env.VERBOSE) console.error(e);
  const held = !!f.transport, left = held ? f : e; if (held) await (stay ? f.leave() : f.finish()).catch(() => {});
  if (left.waiting && !(held && stay)) say(`The frame may still wait in its loader${left.leash ? `. It starts by itself after ${left.leash} s, or` : ', and nothing ends that by itself. It starts'} with: ppflash.mjs run`); }
port.bridge.stop(); process.exit(failed);
