// SPDX-License-Identifier: MIT
// Every proof in installer.test.mjs rests on the simulated loader (start() in helpers/sim.mjs). Here it is compared with the original: the functions of ESP-IDF that choose
// a program, give a new one its one try, pass over a half without one, and let a program confirm itself or give itself up, compiled for this computer. Both get the same records.
import test from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { homedir, tmpdir } from 'node:os';
import { fileURLToPath } from 'node:url';
import { SLOTS, give_up, look, record, start, stockImage } from './helpers/sim.mjs';
import { chosen } from '../src/stock.js';
const IDF = (process.env.IDF_PATH || homedir() + '/esp/esp-idf-v5.5.7') + '/components/', NOTHING = 255, NO_RECORD = 254, PARTS = {
  'bootloader_support/src/bootloader_common_loader.c': ['bootloader_common_ota_select_crc', 'bootloader_common_ota_select_invalid', 'bootloader_common_ota_select_valid', 'bootloader_common_select_otadata', 'bootloader_common_get_active_otadata'],
  'bootloader_support/src/bootloader_utility.c': ['bootloader_common_read_otadata', 'index_to_partition', 'log_invalid_app_partition', 'write_otadata', 'check_anti_rollback', 'bootloader_utility_get_selected_boot_partition', 'try_load_partition', 'set_actual_ota_seq', 'bootloader_utility_load_boot_image'],
  'app_update/esp_ota_ops.c': ['rewrite_ota_seq', 'esp_ota_check_rollback_is_possible', 'esp_ota_current_ota_is_workable', 'esp_ota_mark_app_valid_cancel_rollback', 'esp_ota_mark_app_invalid_rollback', 'esp_ota_get_state_partition'] };
/** The original functions as a program. change: what a control alters in them. -> (input) => output, see helpers/loader.c */
function build(change = t => t) {
  const dir = mkdtempSync(tmpdir() + '/picpak-'); process.on('exit', () => rmSync(dir, { recursive: true, force: true }));
  const cut = (text, name) => { const m = new RegExp(`^(static )?\\w+ ${name}\\([^;{]*\\)\\s*\\{[^]*?^\\}`, 'm').exec(text); assert.ok(m, name + ' not found'); return m[0] + '\n'; };
  writeFileSync(dir + '/idf.inc', change('static bool ota_has_initial_contents;\n' + Object.entries(PARTS).map(([file, names]) => { const text = readFileSync(IDF + file, 'utf8'); return names.map(n => cut(text, n)).join(''); }).join('')));
  execFileSync('gcc', ['-std=gnu11', '-O1', '-w', '-I' + dir, fileURLToPath(new URL('helpers/loader.c', import.meta.url)), '-o', dir + '/loader']); return input => execFileSync(dir + '/loader', { input, maxBuffer: 1 << 28 });
}
const wrong = r => { const c = Buffer.from(r); c[28] ^= 1; return c; }, RECORDS = [0xFF, 0xA5, 0].map(v => Buffer.alloc(32, v));
for (const seq of [0, 1, 2, 3, 4, 0x80000000, 0x80000001, 0xFFFFFFE0, 0xFFFFFFFE, 0xFFFFFFFF]) for (const state of [0, 1, 2, 3, 4, 5, 0x80000002, 0xFFFFFFFF]) RECORDS.push(record(seq, state), wrong(record(seq, state)));
const CASES = RECORDS.flatMap(a => RECORDS.flatMap(b => [0, 1, 2, 3].map(k => Buffer.concat([a, b, Buffer.from([k & 1, k >> 1])]))));

test('the simulated loader does what the original one does, for all kinds of start records', { skip: !existsSync(IDF) && 'needs the sources of ESP-IDF, see fw/build.sh' }, t => {
  const flash = { b: Buffer.from(stockImage().subarray(0, SLOTS[1])), known: new Map([[0, {}]]) }, f = flash.b, two = () => Buffer.concat([0x49000, 0x4A000].map(o => f.subarray(o, o + 32))), seen = {}; let gone = 0;
  const count = (loader, each) => { const out = loader(Buffer.concat(CASES)); assert.equal(out.length, 194 * CASES.length); return CASES.filter((c, i) => !each(c, out.subarray(194 * i, 194 * i + 194))); };
  const same = (c, want) => {
    f.fill(0xFF, 0x49000, 0x4B000); c.copy(f, 0x49000, 0, 32); c.copy(f, 0x4A000, 32, 64); for (const s of [0, 1]) flash.known.set(SLOTS[s], c[64 + s] ? { version: 'works' } : null);
    const use = chosen(f.subarray(0x49000, 0x4B000)), p = start(flash), mine = p && [0, 1].map(s => look(f, s)).find(r => r.slot === p.slot && r.sum), after = two(); p?.confirm(); const kept = two(); after.copy(f, 0x49000, 0, 32); after.copy(f, 0x4A000, 32, 64); if (p) give_up(flash); if (!two().equals(after)) gone++;
    const what = !p ? 'nothing starts' : !use ? (after.equals(c.subarray(0, 64)) ? 'no record is of use' : 'the loader makes a record') : p.slot === use.slot ? 'the chosen one' : 'the other one, because the chosen half is empty'; seen[what] = (seen[what] || 0) + 1;
    if (use && c[64 + use.slot]) assert.equal(want[0], use.slot, 'chosen() in stock.js names another half than the loader takes');
    return Buffer.concat([Buffer.from([p ? p.slot : NOTHING, mine ? mine.state & 0xFF : NO_RECORD]), after, kept, two()]).equals(want);
  };
  const other = count(build(), same); assert.deepEqual(other.slice(0, 3).map(c => c.toString('hex')), []); t.diagnostic(`${CASES.length} states compared: ${JSON.stringify(seen)}; a program that gives itself up makes way for another one in ${gone}`); assert.equal(Object.keys(seen).length, 5); assert.ok(gone > 1000 && gone < CASES.length / 2);
  // Would it be noticed? The same functions without the one try for a new program, without the way to the other half, and without asking whether there is another program to go back to.
  for (const change of [s => s.replaceAll('CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE', 'NO'), s => s.replace('index < (int)bs->app_count; index++', '0;'), s => s.replace('esp_ota_check_rollback_is_possible() == false', '0')]) assert.ok(count(build(change), (c, want) => { try { return same(c, want); } catch { return false; } }).length > 1000);
});
