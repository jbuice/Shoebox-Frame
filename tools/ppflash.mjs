#!/usr/bin/env node
// SPDX-License-Identifier: MIT
const HELP = `Flash access to the test unit, with the very same code as the page (web/src/flasher.js).

  ppflash.mjs info                         what is on the frame; it starts again afterwards
  ppflash.mjs read ADDR SIZE FILE          read flash (checked)
  ppflash.mjs backup FILE                  copy of all 16 MiB
  ppflash.mjs compare BACKUP.bin           is the flash identical to this copy?
  ppflash.mjs install BACKUP.bin           first installation next to the original software
  ppflash.mjs update                       new program into the unused half
  ppflash.mjs restore-stock BACKUP.bin     everything back to the copy, byte for byte
  ppflash.mjs bootlog [SECONDS]            restart, print the log, then hold the frame in the loader
  ppflash.mjs run                          restart

  --app FILE   another program than fw/prebuilt/ (bench builds)       --stay   hold the frame in the loader at the end
  --cut ADDR:PART   bench: hard reset while ADDR is written, PART = 0..1 of the data, or "erase"; then prints the start-up log
There is no command that writes or erases an arbitrary area. Only the unit named in ttycheck.py is ever opened: its USB serial
number is checked on the open port, and its address (MAC) is read from the chip before every write.`;
import { readFileSync, writeFileSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { fileURLToPath } from 'node:url';
import { BridgePort } from './serialport.mjs';
import { Flasher } from '../web/src/flasher.js';
import { imageInfo, FLASH_LIMIT } from '../web/src/stock.js';
import { md5 } from '../web/src/md5.js';
const at = f => fileURLToPath(new URL(f, import.meta.url)), ALLOWED = /ALLOWED_MAC = "([0-9A-F:]{17})"/.exec(readFileSync(at('ttycheck.py'), 'utf8'))[1];
const a = process.argv.slice(2), flag = (n, value) => { const i = a.indexOf('--' + n); return i < 0 ? undefined : a.splice(i, value ? 2 : 1)[value ? 1 : 0]; };
const appFile = flag('app', true), stay = flag('stay'), cut = flag('cut', true), [cmd, ...args] = a, say = (...x) => console.log(...x), sleep = ms => new Promise(r => setTimeout(r, ms));
const COMMANDS = { info: 0, read: 3, backup: 1, compare: 1, install: 1, update: 0, 'restore-stock': 1, bootlog: -1, run: 0 };
if (!(cmd in COMMANDS) || (COMMANDS[cmd] >= 0 && args.length !== COMMANDS[cmd])) { say(HELP); process.exit(2); }

const manifest = JSON.parse(readFileSync(at('../fw/prebuilt/manifest.json'))), app = new Uint8Array(readFileSync(appFile || at('../fw/prebuilt/' + manifest.app.file)));
if (!appFile && createHash('sha256').update(app).digest('hex') !== manifest.app.sha256) throw new Error('REFUSED: fw/prebuilt does not match its manifest');
const padded = new Uint8Array(app.length + 4096).fill(0xFF); padded.set(app); const info = await imageInfo(padded);
if (info?.project !== 'picpak_family') throw new Error('REFUSED: not a program of ours');
const port = new BridgePort(), f = new Flasher(port, { manifest: { ...manifest, version: info.version }, files: { [manifest.app.file]: app } }, t => process.env.VERBOSE && say('  ', t.trim())), t0 = Date.now(), secs = () => ((Date.now() - t0) / 1000).toFixed(1) + ' s';
let shown = 0; const progress = p => { if (p === 1 || Date.now() - shown > 10000) { shown = Date.now(); say(`  ${(100 * p).toFixed(0)} %  ${secs()}`); } };
const state = () => ({ mac: f.mac, kind: f.kind, layout: f.layout, records: f.records, receipt: f.receipt });

/** Restart and listen; then hold the frame in the loader before the original software switches USB off. */
async function bootlog(seconds) {
  let text = ''; port.tap = b => { text += b.toString('latin1'); }; if (!port.readable) await port.open(); await port.bridge.call('cut'); await sleep(seconds * 1000); port.tap = null; await port.close().catch(() => {});
  say('---- start-up log\n' + text.replace(/[^\x20-\x7e\n]/g, '').replace(/\n+/g, '\n').trim() + '\n----');
  return text;
}
async function hold() {   // the port may be away for a moment
  for (let i = 0; ; i++) try { const g = new Flasher(port, f.pkg); await g.open(ALLOWED); return g; } catch (e) { await port.close().catch(() => {}); if (i === 15) throw e; await sleep(200); }
}
let failed = 0;
try {
  if (cmd === 'bootlog') { await bootlog(Number(args[0] || 3)); const g = await hold(); say('held in the loader:', JSON.stringify({ mac: g.mac, kind: g.kind })); await g.transport.disconnect(); }
  else {
    await f.open(ALLOWED); say('MAC checked:', f.mac, '·', f.kind, '·', f.layout);
    let hit = false;
    if (cut) {
      const [where, part] = cut.split(':'), write = f.loader.writeFlash.bind(f.loader);
      f.loader.writeFlash = o => {
        if (o.fileArray[0].address !== Number(where) || hit) return write(o);
        const now = () => { if (!hit) { hit = true; say(`  RESET while 0x${Number(where).toString(16)} is written (${part}), ${secs()}`); port.bridge.call('cut'); } };
        if (part === 'erase') setTimeout(now, 25);
        return write({ ...o, reportProgress: (i, done, total) => { o.reportProgress?.(i, done, total); if (part !== 'erase' && total && done / total >= Number(part)) now(); } });
      };
    }
    try {
      if (cmd === 'info') say(JSON.stringify(state(), null, 1));
      if (cmd === 'read') writeFileSync(args[2], await f.read(Number(args[0]), Number(args[1]), progress));
      if (cmd === 'backup') { const b = await f.backup(progress); writeFileSync(args[0], b, { flag: 'wx' }); say('sha256', createHash('sha256').update(b).digest('hex'), secs()); }
      if (cmd === 'compare') { const b = new Uint8Array(readFileSync(args[0])), diff = []; for (let o = 0; o < FLASH_LIMIT; o += 65536) if (await f.sum(o, 65536) !== md5(b.subarray(o, o + 65536))) diff.push('0x' + o.toString(16)); say(diff.length ? 'DIFFERENT in the 64 KiB blocks ' + diff.join(' ') : 'IDENTICAL, all 16 MiB', secs()); failed = diff.length ? 1 : 0; }
      if (cmd === 'install') await f.install(new Uint8Array(readFileSync(args[0])), progress);
      if (cmd === 'update') await f.update(progress);
      if (cmd === 'restore-stock') await f.restore(new Uint8Array(readFileSync(args[0])), progress);
      if (cut) { say('the cut did not happen: nothing was written there'); failed = 1; } else say(`${cmd} done${cmd === "install" || cmd === "update" ? `, ${info.version} ${info.build}` : ""}, ${secs()}`);
    } catch (e) {
      if (!hit) throw e;
      say(`  stopped as intended (${e.message})`); await sleep(300); await f.transport.disconnect().catch(() => {}); await port.close().catch(() => {});
      await bootlog(3); const g = await hold(); say('USB and loader reachable:', JSON.stringify({ kind: g.kind, layout: g.layout, records: g.records })); await g.transport.disconnect(); process.exitCode = 0; port.bridge.stop(); process.exit(0);
    }
    if (stay) await f.transport.disconnect(); else await f.finish();
  }
} catch (e) { say('FAILED:', e.message); failed = 1; if (process.env.VERBOSE) console.error(e); if (f.transport) await (f.mac && !stay ? f.finish() : f.transport.disconnect()).catch(() => {}); }
port.bridge.stop(); process.exit(failed);
