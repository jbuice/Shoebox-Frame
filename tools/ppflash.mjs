#!/usr/bin/env node
// SPDX-License-Identifier: MIT
const HELP = `Flash access to the test unit, with the very same code as the page (web/src/flasher.js).

  ppflash.mjs info                         what is on the frame; it starts again afterwards
  ppflash.mjs read ADDR SIZE FILE          read flash (checked)
  ppflash.mjs backup FILE                  copy of all 16 MiB
  ppflash.mjs compare BACKUP.bin           is the flash identical to this copy?
  ppflash.mjs install BACKUP.bin           first installation next to the original software
  ppflash.mjs update                       new program into the unused half. The running software is asked first; without its answer,
                                           or in the loader (--stay), nothing is written
  ppflash.mjs restore-stock BACKUP.bin     everything back to the copy, byte for byte
  ppflash.mjs clear-receipt                remove a damaged note (its writing was cut off), if nothing else of ours is on the frame
  ppflash.mjs rescue BACKUP.bin 0|1|none   only for the supervised rescue (docs/RESTORE.md): restore-stock for a frame whose start records are of no use.
                                           You have seen for yourself that the program in this half works, or that none does
  ppflash.mjs bootlog [SECONDS]            restart, print the log (2 s), then hold the frame in the loader
  ppflash.mjs run                          restart

  --app FILE   another program than fw/prebuilt/ (bench builds)       --stay   hold the frame in the loader at the end
  --cut ADDR:PART   bench: hard reset while ADDR is written; then prints the start-up log. PART = 0..1 of the data (of a program: without its first
                    sector, which is written last), "erase" = in the first erase there, "start" = in that last write, which lets a program in
"install" and "update" end when the program is written, checked and selected. That it works only the frame can say: tools/picpak.py info, or bootlog.
There is no command that writes or erases an arbitrary area. Only the unit named in ttycheck.py is ever opened: its USB serial
number is checked on the open port, and its address (MAC) is read from the chip before every write.`;
import { readFileSync, writeFileSync } from 'node:fs';
import { createHash } from 'node:crypto';
import { fileURLToPath } from 'node:url';
import { BridgePort } from './serialport.mjs';
import { Flasher } from '../web/src/flasher.js';
import { SerialLink } from '../web/src/link.js';
import { imageInfo, FLASH_LIMIT, SECTOR, SLOTS } from '../web/src/stock.js';
import { md5 } from '../web/src/md5.js';
for (const s of [process.stdout, process.stderr]) s.on('error', () => {});      // whoever read the output has gone: finish properly all the same
const at = f => fileURLToPath(new URL(f, import.meta.url)), ALLOWED = /ALLOWED_MAC = "([0-9A-F:]{17})"/.exec(readFileSync(at('ttycheck.py'), 'utf8'))[1];
const a = process.argv.slice(2), flag = (n, value) => { const i = a.indexOf('--' + n); return i < 0 ? undefined : a.splice(i, value ? 2 : 1)[value ? 1 : 0]; };
const appFile = flag('app', true), stay = flag('stay'), cut = flag('cut', true), [cmd, ...args] = a, say = (...x) => console.log(...x), sleep = ms => new Promise(r => setTimeout(r, ms));
const COMMANDS = { info: 0, read: 3, backup: 1, compare: 1, install: 1, update: 0, 'restore-stock': 1, 'clear-receipt': 0, rescue: 2, bootlog: -1, run: 0 };
if (!(cmd in COMMANDS) || (COMMANDS[cmd] >= 0 && args.length !== COMMANDS[cmd]) || (cmd === 'rescue' && !['0', '1', 'none'].includes(args[1]))) { say(HELP); process.exit(2); }

const manifest = JSON.parse(readFileSync(at('../fw/prebuilt/manifest.json'))), app = new Uint8Array(readFileSync(appFile || at('../fw/prebuilt/' + manifest.app.file)));
if (!appFile && createHash('sha256').update(app).digest('hex') !== manifest.app.sha256) throw new Error('REFUSED: fw/prebuilt does not match its manifest');
const padded = new Uint8Array(app.length + 4096).fill(0xFF); padded.set(app); const info = await imageInfo(padded);
if (info?.project !== 'picpak_family') throw new Error('REFUSED: not a program of ours');
const port = new BridgePort(), f = new Flasher(port, { manifest: { ...manifest, version: info.version }, files: { [manifest.app.file]: app } }, t => process.env.VERBOSE && say('  ', t.trim())), t0 = Date.now(), secs = () => ((Date.now() - t0) / 1000).toFixed(1) + ' s';
let shown = 0; const progress = p => { if (p === 1 || Date.now() - shown > 10000) { shown = Date.now(); say(`  ${(100 * p).toFixed(0)} %  ${secs()}`); } };
const state = () => ({ mac: f.mac, kind: f.kind, layout: f.layout, records: f.records, receipt: f.receipt, receiptDamaged: f.receiptDamaged });

const listen = () => { let text = ''; port.tap = b => { text += b.toString('latin1'); }; return () => { port.tap = null; say('---- start-up log\n' + text.replace(/[^\x20-\x7e\n]/g, '').replace(/\n+/g, '\n').trim() + '\n----'); }; };
/** Take the frame into the loader and leave it there. Quickly: the original software switches USB off after a few seconds, and
 *  then only its button brings it back. */
async function hold() {
  for (let i = 0; ; i++) try { const g = new Flasher(port, f.pkg); await g.open(ALLOWED); say('USB and loader reachable:', JSON.stringify({ kind: g.kind, layout: g.layout, records: g.records })); await g.transport.disconnect(); return; } catch (e) { await port.close().catch(() => {}); if (i === 40) throw e; await sleep(100); }
}
/** What the running software says about itself, on the connection of the allowed unit. */
async function identity() {
  const link = new SerialLink(port, () => {}), c = await link.open();
  try {
    let i = await c.hello(8000).catch(e => { throw new Error(`${e.message} Its software has to say first that it works. If it waits in its loader: ppflash.mjs run. Nothing was changed.`); });
    for (let k = 0; k < 15 && i.update === 'trial'; k++) { await sleep(1000); i = await c.info(); }
    if (i.mac !== ALLOWED) throw new Error('REFUSED: ' + i.mac + ' answered, not ' + ALLOWED);
    return { slot: Number(i.partition.slice(-1)), build: i.build, confirmed: i.update === 'confirmed', version: i.fw };
  } finally { await link.close(); }
}
let failed = 0;
try {
  if (cmd === 'bootlog') { await port.open(); const end = listen(); await port.bridge.call('cut'); await sleep(Number(args[0] || 2) * 1000); end(); await port.close(); await hold(); }
  else {
    const running = cmd === 'update' ? await identity() : null; if (running) say('running now:', JSON.stringify(running));
    await f.open(ALLOWED); say('MAC checked:', f.mac, '·', f.kind, '·', f.layout);
    let hit = false, end;
    if (cut) {
      const [where, part] = cut.split(':'), timed = part === 'erase' || part === 'start', write = f.loader.writeFlash.bind(f.loader);
      const there = Number(where), rest = !timed && SLOTS.includes(there), meant = ({ address, data }) => (rest ? data.length > SECTOR && (address === there || address === there + SECTOR) : address === there && (part !== 'start' || (data.length === SECTOR && data[0] === 0xE9)));
      f.loader.writeFlash = o => {
        if (!meant(o.fileArray[0]) || hit) return write(o);
        return new Promise((yes, no) => {
          const now = async () => { if (hit) return; hit = true; say(`  RESET while 0x${there.toString(16)} is written (${part}), ${secs()}`); end = listen(); await port.bridge.call('cut'); no(new Error('cut')); };
          if (timed) setTimeout(now, 25);
          write({ ...o, reportProgress: (i, done, total) => { o.reportProgress?.(i, done, total); if (!timed && total && done / total >= Number(part)) now(); } }).then(yes, e => hit || no(e));
        });
      };
    }
    try {
      if (cmd === 'info') say(JSON.stringify(state(), null, 1));
      if (cmd === 'read') writeFileSync(args[2], await f.read(Number(args[0]), Number(args[1]), progress), { flag: 'wx', mode: 0o600 });
      if (cmd === 'backup') { const b = await f.backup(progress); writeFileSync(args[0], b, { flag: 'wx', mode: 0o600 }); say('sha256', createHash('sha256').update(b).digest('hex'), secs()); }
      if (cmd === 'compare') { const b = new Uint8Array(readFileSync(args[0])), diff = []; for (let o = 0; o < FLASH_LIMIT; o += 65536) if (await f.sum(o, 65536) !== md5(b.subarray(o, o + 65536))) diff.push('0x' + o.toString(16)); say(diff.length ? 'DIFFERENT in the 64 KiB blocks ' + diff.join(' ') : 'IDENTICAL, all 16 MiB', secs()); failed = diff.length ? 1 : 0; }
      const next = cmd === 'install' ? await f.install(new Uint8Array(readFileSync(args[0])), progress) : cmd === 'update' ? await f.update(progress, running) : null;
      if (next) say(`written, checked and selected: ${info.version} ${next.build} in half ${next.slot}. At its next start the frame tries it once. Whether it works only the frame can say (tools/picpak.py info, or bootlog)`);
      if (cmd === 'restore-stock' || cmd === 'rescue') { await f.restore(new Uint8Array(readFileSync(args[0])), progress, cmd === 'rescue' ? { keep: args[1] === 'none' ? 'none' : Number(args[1]) } : {}); say('written and compared: the memory is the same as the copy, byte for byte'); }
      if (cmd === 'clear-receipt') { await f.clearReceipt(); say('written: the damaged note is gone, nothing else was touched'); }
      if (cut) { say('the cut did not happen: nothing was written there'); failed = 1; } else say(`${cmd}: finished, ${secs()}`);
    } catch (e) {
      if (!hit) throw e;
      await sleep(cmd === 'update' ? 2500 : 1500); end(); await f.transport.disconnect().catch(() => {}); await port.close().catch(() => {});
      await hold(); port.bridge.stop(); process.exit(0);
    }
    if (stay) await f.transport.disconnect(); else await f.finish();
  }
} catch (e) { say('FAILED:', e.message); failed = 1; if (process.env.VERBOSE) console.error(e); if (f.transport) await (f.mac && !stay ? f.finish() : f.transport.disconnect()).catch(() => {}); }
port.bridge.stop(); process.exit(failed);
