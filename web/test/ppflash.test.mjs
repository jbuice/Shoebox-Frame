// SPDX-License-Identifier: MIT
// The command line tool on a simulated frame: the same decisions as the page, commands of its own, what it says and what it leaves on the frame.
import test from 'node:test';
import assert from 'node:assert/strict';
import { execFile } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { fileURLToPath } from 'node:url';
import { DEAD, S, SLOTS, SLOT_SIZE, look, outcome, program, says, stockImage } from './helpers/sim.mjs';
const at = p => fileURLToPath(new URL(p, import.meta.url)), UNIT = 'AA:BB:CC:DD:EE:FF', NOTE = 0x4F000, LOW = 0x350000, dir = mkdtempSync(tmpdir() + '/picpak-'); process.on('exit', () => rmSync(dir, { recursive: true, force: true }));
const save = (name, b) => { writeFileSync(`${dir}/${name}`, b); return `${dir}/${name}`; }, app = (v, n) => save(v.replace(/ /g, '-') + '.bin', program('picpak_family', v, 16000, n)), A = app('works 1', 1), B = app('works 2', 2), C = app(DEAD + ' 3', 3);
/** A simulated frame: run(...arguments of the tool) -> { code, out }; b: its memory. PY: even if the port were not replaced, nothing could open the real one. */
function frame(name, image, env = {}) {
  const file = save(name + '.flash', image);
  return { get b() { return readFileSync(file); }, change(f) { const b = this.b; f(b); writeFileSync(file, b); }, run: (...args) => new Promise(done => execFile(process.execPath, ['--import', at('helpers/simport.mjs'), at('../../tools/ppflash.mjs'), ...args], { env: { ...process.env, ...env, SIM_FLASH: file, PY: '/bin/false' }, maxBuffer: 1 << 24 },
    (e, out, err) => done({ code: e ? e.code : 0, out: (out + err).replace(/^TRACE .*\n/gm, '') }))) };
}
const runs = b => { const p = outcome({ b }).at(-1); return p && p.project + ' ' + p.version; }, half = (b, i) => b.subarray(SLOTS[i], SLOTS[i] + SLOT_SIZE);
const ok = (r, ...why) => { assert.equal(r.code, 0, r.out); for (const w of why) assert.match(r.out, w); return r; }, no = async (f, args, ...why) => { const was = f.b, r = await f.run(...args); assert.equal(r.code, 1, r.out); for (const w of [/^FAILED: .*Nothing was changed\.$/m, ...why]) assert.match(r.out, w); assert.ok(f.b.equals(was), 'written although refused'); };

test('ppflash.mjs on a simulated frame', { concurrency: 3 }, async t => {
  const image = stockImage({ mac: UNIT, size: 24000 }), parts = [];
  parts.push(t.test('from the original software to ours and back, with a note that was cut off', async () => {
    const f = frame('whole', image), first = `${dir}/first.bin`, second = `${dir}/second.bin`; ok(await f.run('info'), /"kind": "stock"/, /"receiptDamaged": false/); ok(await f.run('backup', first), /sha256/); assert.ok(readFileSync(first).equals(image));
    ok(await f.run('install', first, '--app', A, '--cut', '0x4f000:erase'), /RESET while 0x4f000/, /Project name: +PicPak$/m, /^USB and loader reachable/m); assert.ok(!f.b.subarray(NOTE, NOTE + S).every(v => v === 0xFF)); f.change(b => { b[0xC000] = 1; b[0x700000] = 1; });      // the original software goes on
    ok(await f.run('info'), /"receiptDamaged": true/); await no(f, ['install', first, '--app', A], /First remove the damaged note/); ok(await f.run('clear-receipt'), /^written: the damaged note is gone/m); assert.ok(f.b.subarray(NOTE, NOTE + S).every(v => v === 0xFF)); await no(f, ['clear-receipt'], /there is none/);
    ok(await f.run('backup', second)); const r = ok(await f.run('install', second, '--app', A), /^written, checked and selected: works 1 [0-9a-f]{9} in half 1\. .*only the frame can say/m, /^install: finished/m); assert.doesNotMatch(r.out, /\b(runs|works now|confirmed|done)\b/); assert.equal(runs(f.b), 'picpak_family works 1');
    await no(f, ['install', second, '--app', A], /does not have its original software/); await no(f, ['clear-receipt'], /it is complete/); await no(f, ['restore-stock', first], /not the copy that was saved/); await no(f, ['rescue', first, '1'], /not the copy that was saved/);
    ok(await f.run('restore-stock', second), /^written and compared: .*byte for byte$/m); assert.ok(f.b.equals(readFileSync(second))); ok(await f.run('compare', second), /^IDENTICAL/m); assert.equal((await f.run('compare', first)).code, 1);
  }));
  parts.push(t.test('updates that are cut off, and one that does not work', async () => {
    const f = frame('updates', image), copy = save('copy.bin', image); ok(await f.run('install', copy, '--app', A)); const good = Buffer.from(half(f.b, 1));
    for (const part of ['0x50000:erase', '0x50000:0.5', '0x49000:erase', '0x50000:start']) {
      ok(await f.run('update', '--app', C, '--cut', part), /^running now: .*"confirmed":true/m, /RESET while/, /Project name: +picpak_family$/m, /App version: +works 1$/m, /^USB and loader reachable/m); assert.ok(half(f.b, 1).equals(good), part); assert.equal(runs(f.b), 'picpak_family works 1', part); ok(await f.run('run'));
    }
    ok(await f.run('update', '--app', C), /^written, checked and selected: dead 3/m); assert.equal(runs(f.b), 'picpak_family works 1'); ok(await f.run('update', '--app', B)); assert.equal(runs(f.b), 'picpak_family works 2'); assert.ok(half(f.b, 1).equals(good));
  }));
  parts.push(t.test('going back that is cut off, when ours is where the original belongs', async () => {
    const f = frame('back', image), copy = save('copy5.bin', image); ok(await f.run('install', copy, '--app', A)); ok(await f.run('update', '--app', B)); assert.equal(runs(f.b), 'picpak_family works 2'); f.change(b => { program('', '', 90000, 8).copy(b, 0x400000); });
    for (const part of ['0x400000:0.5', '0x1d0000:0.5', '0x1d0000:start']) ok(await f.run('restore-stock', copy, '--cut', part), /RESET while 0x(400000|1d0000)/, /App version: +works 2$/m, /^USB and loader reachable/m);
    await no(f, ['update', '--app', A], /does not answer.*ppflash\.mjs run/); assert.equal(runs(f.b), 'picpak_family works 2'); ok(await f.run('restore-stock', copy)); assert.ok(f.b.equals(image));
  }));
  parts.push(t.test('a first installation that does not work: one try, then the original software by itself', async () => {
    const f = frame('bad', image), copy = save('copy4.bin', image); ok(await f.run('install', copy, '--app', C, '--stay'), /^written, checked and selected: dead 3/m); const { out } = ok(await f.run('bootlog', '1'), /^USB and loader reachable/m);
    assert.deepEqual([...out.matchAll(/Project name: +(\w+)/g)].map(m => m[1]), ['picpak_family', 'PicPak']); ok(await f.run('restore-stock', copy)); assert.ok(f.b.equals(image));
  }));
  parts.push(t.test('nobody can say which program works: refused, and the supervised rescue', async () => {
    const f = frame('rescue', image), copy = save('copy2.bin', image); ok(await f.run('install', copy, '--app', A)); f.change(b => { half(b, 0).fill(0xFF); readFileSync(B).copy(b, SLOTS[0]); b.writeUInt32LE(5, 0x49000 + S * [0, 1].find(s => look(b, s).slot === 0) + 24); });
    await no(f, ['restore-stock', copy], /does not say clearly which of its programs works/, /docs\/RESTORE\.md/); await no(f, ['update', '--app', B], /does not say clearly/); for (const x of [[], ['2'], ['yes']]) assert.equal((await f.run('rescue', copy, ...x)).code, 2);
    ok(await f.run('rescue', copy, '1'), /^written and compared/m); assert.ok(f.b.equals(image));
  }));
  parts.push(t.test('another frame at the port', async () => { const f = frame('other', image, { SIM_MAC: '02:00:00:00:00:02' }), copy = save('copy3.bin', image), was = f.b; for (const c of [['install', copy, '--app', A], ['restore-stock', copy], ['rescue', copy, 'none'], ['clear-receipt']]) { const r = await f.run(...c); assert.equal(r.code, 1); assert.match(r.out, /different frame/); } assert.ok(f.b.equals(was)); }));
  await Promise.all(parts);
});
