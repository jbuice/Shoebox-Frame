// SPDX-License-Identifier: MIT
// The command line tool on a simulated frame: the same decisions as the pages, commands of its own, what it says and what it leaves on the frame.
import test from 'node:test';
import assert from 'node:assert/strict';
import { execFile } from 'node:child_process';
import { existsSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { fileURLToPath } from 'node:url';
import { DEAD, MAC, NOTE, S, SLOTS, SLOT_SIZE, look, outcome, program, stockImage } from './helpers/sim.mjs';
import { ourImage } from './helpers/frame.mjs';
const at = p => fileURLToPath(new URL(p, import.meta.url)), OTHER = '02:00:00:00:00:02', RECEIPT = 0x4F000, dir = mkdtempSync(tmpdir() + '/picpak-'); process.on('exit', () => rmSync(dir, { recursive: true, force: true }));
const save = (name, b) => { writeFileSync(`${dir}/${name}`, b); return `${dir}/${name}`; }, app = (v, n) => save(v.replace(/ /g, '-') + '.bin', program('picpak_family', v, 16000, n)), A = app('1.5.0 a', 1), B = app('1.5.0 b', 2), C = app(DEAD + ' 3', 3);
/** A simulated frame: run(...arguments of the tool) -> { code, out }; b: its memory. PY: even if the port were not replaced, nothing could open the real one. */
function frame(name, image, env = {}) {
  const file = save(name + '.flash', image);
  return { env, get b() { return readFileSync(file); }, get waits() { return existsSync(file + '.held'); }, change(f) { const b = this.b; f(b); writeFileSync(file, b); }, run(...args) { return new Promise(done => execFile(process.execPath, ['--import', at('helpers/simport.mjs'), at('../../tools/ppflash.mjs'), ...args],
    { env: { ...process.env, ...this.env, SIM_FLASH: file, SIM_CLOCK: '1', PY: '/bin/false' }, maxBuffer: 1 << 24 }, (e, out, err) => done({ code: e ? e.code : 0, out: (out + err).replace(/^TRACE .*\n/gm, ''), dog: this.waits && JSON.parse(readFileSync(file + '.held')) }))); } };
}
const runs = b => { const p = outcome({ b }).at(-1); return p && p.project + ' ' + p.version; }, half = (b, i) => b.subarray(SLOTS[i], SLOTS[i] + SLOT_SIZE), json = r => JSON.parse(r.out.slice(r.out.indexOf('{'), r.out.lastIndexOf('}') + 1));
/** Whatever was done: a frame that stays in its loader leaves it by itself 12 minutes after the last call, not sooner. */
const waits = (r, limit = 720) => { if (r.dog) assert.ok(Math.round(r.dog.seconds) === limit && r.dog.ago < 1000, `the watchdog: ${JSON.stringify(r.dog)}\n${r.out}`); return r; };
const ok = (r, ...why) => { assert.equal(r.code, 0, r.out); for (const w of why) assert.match(r.out, w); assert.doesNotMatch(r.out, /TORN/); return waits(r); };
const no = async (f, args, ...why) => { const was = f.b, r = await f.run(...args); assert.equal(r.code, 1, r.out); for (const w of [/^FAILED: .*Nothing was changed\.$/m, ...why]) assert.match(r.out, w); assert.ok(f.b.equals(was), 'written although refused'); return waits(r); };

test('ppflash.mjs on a simulated frame', { concurrency: 3 }, async t => {
  const image = stockImage({ size: 24000 }), parts = [], copyOf = (name, b = image) => save(name + '.copy', b), part = (name, f) => parts.push(t.test(name, f));
  part('from the original software to ours and back, with a note that was cut off', async () => {
    const f = frame('whole', image), first = `${dir}/first.bin`, second = `${dir}/second.bin`; await no(f, ['info'], /The frame says nothing.*picture stands still.*--still/); assert.ok(!f.waits);
    let s = json(ok(await f.run('info', '--still', '--stay'))); assert.deepEqual([s.situation, s.receiptDamaged, s.running, s.records.map(r => r.state)], [{ state: 'original', actions: ['backup', 'install'] }, false, null, [2, 2]]); assert.ok(f.waits);
    ok(await f.run('backup', first, '--stay'), /^sha256 [0-9a-f]{64}/m); assert.ok(readFileSync(first).equals(image)); assert.equal(statSync(first).mode & 0o77, 0, 'other people may read the copy');      // it waits in its loader from now on: nobody has to look at it any more
    ok(await f.run('install', first, '--app', A, '--cut', '0x4f000:erase'), /RESET while 0x4f000/, /Project name: +PicPak$/m, /^USB and loader reachable/m); assert.ok(!f.b.subarray(RECEIPT, RECEIPT + S).every(v => v === 0xFF)); f.change(b => { b[0xC000] = 1; b[0x700000] = 1; });      // the original software goes on
    s = json(ok(await f.run('info', '--stay'))); assert.deepEqual([s.situation, s.receiptDamaged], [{ state: 'damaged-note', actions: ['clearReceipt'] }, true]); await no(f, ['install', first, '--app', A, '--stay'], /Remove the damaged note/); ok(await f.run('clear-receipt', '--stay'), /^written: the damaged note is gone/m);
    assert.ok(f.b.subarray(RECEIPT, RECEIPT + S).every(v => v === 0xFF)); await no(f, ['clear-receipt', '--stay'], /There is no damaged note/); await no(f, ['install', first, '--app', A, '--stay'], /not as it was when this copy was made/);
    ok(await f.run('backup', second, '--stay')); const r = ok(await f.run('install', second, '--app', A), /^written, checked and selected: 1\.5\.0 a [0-9a-f]{9} in half 1\. .*only the frame can say/m, /^install: finished/m); assert.doesNotMatch(r.out, /\b(runs|works now|confirmed|done)\b/); assert.equal(runs(f.b), 'picpak_family 1.5.0 a'); assert.ok(!f.waits);
    await no(f, ['install', second, '--app', A], /Shoebox is on this frame already/); await no(f, ['clear-receipt'], /it names the copy that belongs to this frame/); for (const x of [['restore-stock', first], ['rescue', first, '--dead']]) await no(f, x, /complete copy of this very frame, but not the one that was saved last.* names picpak-original-020000000001-[0-9a-f]{16}\.bin\. .*Here: --vouched/); for (const x of [[], ['--vouched']]) await no(f, ['update', first, '--app', B, ...x], /not the copy that was saved/);
    await no(f, ['update', '--app', B], /The original software is still on this frame.*Here: update BACKUP\.bin/); ok(await f.run('update', second, '--app', B), /^running now: .*"confirmed":true/m); assert.equal(runs(f.b), 'picpak_family 1.5.0 b'); ok(await f.run('update', '--app', B)); assert.equal(runs(f.b), 'picpak_family 1.5.0 b');
    ok(await f.run('restore-stock', second, '--stay'), /^written and compared: .*byte for byte$/m); assert.ok(f.b.equals(readFileSync(second))); ok(await f.run('compare', second, '--stay'), /^IDENTICAL/m); const d = await f.run('compare', first); assert.equal(d.code, 1); assert.match(d.out, /^DIFFERENT .*0x0? ?.*0x700000/m); assert.ok(!f.waits);
    // the file that the note names is lost: with the older one everything goes back to the day when that was made, if somebody says so
    ok(await f.run('install', second, '--app', A, '--still')); await no(f, ['restore-stock', first], /Here: --vouched/); ok(await f.run('restore-stock', first, '--vouched'), /^written and compared: .*byte for byte$/m); assert.ok(f.b.equals(readFileSync(first)));
  });
  part('updates that are cut off, and one that does not work', async () => {
    const f = frame('updates', image), copy = copyOf('updates'); ok(await f.run('install', copy, '--app', A, '--still')); const good = Buffer.from(half(f.b, 1));
    for (const cut of [`0x${(SLOTS[0] + NOTE).toString(16)}:erase`, '0x50000:erase', '0x50000:0.5', '0x49000:erase', '0x50000:start']) {
      ok(await f.run('update', copy, '--app', C, '--cut', cut), /^running now: .*"confirmed":true/m, /RESET while/, /Project name: +picpak_family$/m, /App version: +1\.5\.0 a$/m, /^USB and loader reachable/m); assert.ok(half(f.b, 1).equals(good), cut); assert.equal(runs(f.b), 'picpak_family 1.5.0 a', cut); ok(await f.run('run'));
    }
    ok(await f.run('update', '--app', C), /^written, checked and selected: dead 3/m); assert.equal(runs(f.b), 'picpak_family 1.5.0 a'); ok(await f.run('update', '--app', B)); assert.equal(runs(f.b), 'picpak_family 1.5.0 b'); assert.ok(half(f.b, 1).equals(good));
  });
  part('going back that is cut off, when ours is where the original belongs', async () => {
    const f = frame('back', image), copy = copyOf('back'); ok(await f.run('install', copy, '--app', A, '--still')); ok(await f.run('update', copy, '--app', B)); assert.equal(runs(f.b), 'picpak_family 1.5.0 b'); f.change(b => { program('', '', 90000, 8).copy(b, 0x400000); });
    for (const cut of ['0x400000:0.5', '0x1d0000:0.5', '0x1d0000:start']) {
      ok(await f.run('restore-stock', copy, '--cut', cut), /RESET while 0x(400000|1d0000)/, /App version: +1\.5\.0 b$/m, /^USB and loader reachable/m); assert.ok(f.waits);
      await no(f, [...cut.endsWith('start') ? ['update', copy, '--app', A] : ['restore-stock', copy], '--stay'], /has not said (so itself|whether its program works).*Here: ppflash\.mjs run/); ok(await f.run('run')); assert.equal(runs(f.b), 'picpak_family 1.5.0 b');
    }
    ok(await f.run('restore-stock', copy)); assert.ok(f.b.equals(image));
  });
  part('a first installation that does not work: one try, then the original software by itself', async () => {
    const f = frame('bad', image), copy = copyOf('bad'); ok(await f.run('install', copy, '--app', C, '--still', '--stay'), /^written, checked and selected: dead 3/m); const { out } = ok(await f.run('bootlog', '1'), /^USB and loader reachable/m); assert.deepEqual([...out.matchAll(/Project name: +(\w+)/g)].map(m => m[1]), ['picpak_family', 'PicPak']); assert.ok(f.waits);
    assert.deepEqual(json(ok(await f.run('info', '--stay'))).situation, { state: 'gave-up', actions: ['restore', 'install', 'repair'] });
    // nobody finds the copy: another version of ours goes into its own half once more, and the original beside it is not touched. And later once more, when that one does nothing any more
    const mine = () => assert.ok(half(f.b, 0).equals(half(image, 0))), again = async (...how) => { ok(await f.run('repair', '--app', A, ...how), /^written, checked and selected: 1\.5\.0 a [0-9a-f]{9} in half 1/m); mine(); assert.equal(runs(f.b), 'picpak_family 1.5.0 a'); };
    await again(); await no(f, ['repair', '--app', A], /has just answered.*use the update/); f.change(b => { half(b, 1).fill(0xFF, 0, NOTE); readFileSync(C).copy(b, SLOTS[1]); }); await no(f, ['repair', '--app', A, '--still', '--stay'], /only for a frame that does not start any more/); await again('--dead');
    ok(await f.run('restore-stock', copy)); assert.ok(f.b.equals(image));
  });
  // M1, the review's case: the program that does not work has a record that says it does, and the one that works has not
  part('a frame that does nothing: no command goes on without somebody who has seen it, and then the rescue', async () => {
    const f = frame('rescue', image), copy = copyOf('rescue'); ok(await f.run('install', copy, '--app', A, '--still')); f.change(b => { half(b, 0).fill(0xFF); readFileSync(C).copy(b, SLOTS[0]); b.writeUInt32LE(3, 0x49000 + S * [0, 1].find(s => look(b, s).slot === 1) + 24); });
    assert.equal(runs(f.b), 'picpak_family dead 3'); await no(f, ['restore-stock', copy], /The frame says nothing.*--still/); await no(f, ['restore-stock', copy, '--still', '--stay'], /has not said so itself/); await no(f, ['update', '--app', B, '--stay'], /has not said whether its program works/); await no(f, ['install', copy, '--app', B, '--stay'], /not the one in this copy any more/);
    assert.deepEqual(json(ok(await f.run('info', '--stay'))).situation, { state: 'silent', actions: ['start', 'rescue'] }); for (const x of [[copy], [copy, '1'], [copy, '1', '--dead'], ['--dead']]) assert.equal((await f.run('rescue', ...x)).code, 2); assert.equal((await f.run('restore-stock', copy, '--dead')).code, 2);
    ok(await f.run('rescue', copy, '--dead', '--cut', '0x50000:0.5'), /RESET while 0x50000/, /App version: +1\.5\.0 a$/m); ok(await f.run('rescue', copy, '--dead'), /^written and compared/m); assert.ok(f.b.equals(image));
  });
  part('another frame at the port: not touched, whatever is on it, also with its own copy', async () => {
    const other = stockImage({ mac: OTHER, size: 24000 }), f = frame('other', other, { SIM_MAC: OTHER }), copy = copyOf('other', other); for (const c of [['info'], ['install', copy, '--app', A], ['restore-stock', copy], ['rescue', copy, '--dead'], ['clear-receipt']]) await no(f, [...c, '--still'], new RegExp(`another frame \\(${OTHER}\\).*${MAC}`)); assert.ok(!f.waits);
    const g = frame('other-ours', ourImage(OTHER), { SIM_MAC: OTHER }); await no(g, ['update', copy, '--app', A], new RegExp(`REFUSED: ${OTHER} answered, not ${MAC}`)); assert.ok(!g.waits);
  });
  part('a write is never cut off on a real frame', async () => {
    const REAL = '00:00:5E:00:53:01', mine = stockImage({ mac: REAL, size: 24000 }), f = frame('real', mine, { SIM_MAC: REAL, SIM_PORT: REAL }), copy = copyOf('real', mine);      // set aside for examples (RFC 7042)
    for (const c of [['install', copy, '--app', A], ['restore-stock', copy]]) await no(f, [...c, '--still', '--cut', '0x50000:0.5'], /REFUSED: --cut is for the simulated chip only, never for a real frame/); assert.ok(!f.waits, 'and it was not even taken into its loader');
    ok(await f.run('install', copy, '--app', A, '--still')); assert.equal(runs(f.b), 'picpak_family 1.5.0 a');
  });
  part('a copy that names no frame, because the original software had never had its radio on', async () => {
    const mine = stockImage({ mac: null, size: 24000 }), f = frame('nameless', mine), copy = copyOf('nameless', mine), b = Buffer.from(mine); b[0x351000] ^= 1; const wrong = copyOf('nameless-other', b); await no(f, ['install', wrong, '--app', A, '--still', '--stay'], /does not say itself which frame.*Save a new copy/);
    ok(await f.run('install', copy, '--app', A)); await no(f, ['restore-stock', wrong], /not the copy that was saved/); const paper = Buffer.from(f.b.subarray(RECEIPT, RECEIPT + S)); f.change(b => b.fill(0xFF, RECEIPT, RECEIPT + S)); await no(f, ['restore-stock', copy], /does not say itself which frame.*Here: --vouched/);
    f.change(b => paper.copy(b, RECEIPT)); ok(await f.run('restore-stock', copy)); assert.ok(f.b.equals(mine));
  });
  part('a start program that nobody has tried with our software yet', async () => {
    const f = frame('untried', image, { SIM_LOADER: 'new' }), copy = copyOf('untried'); assert.equal(json(ok(await f.run('info', '--still', '--stay'))).loader.known, false); await no(f, ['install', copy, '--app', A, '--stay'], /start program that nobody has tried.*Here: --untried-loader/); ok(await f.run('install', copy, '--app', A, '--untried-loader')); assert.equal(runs(f.b), 'picpak_family 1.5.0 a');
    ok(await f.run('restore-stock', copy)); assert.ok(f.b.equals(image), 'the way back asks nothing about it');
  });
  part('going back on a memory with worn-out places: it gets to its end, says which they are, and is not wrong about the rest', async () => {
    const f = frame('worn', ourImage(MAC, { both: true })), copy = copyOf('worn'), O = [0x3A0000, 0x4C000, 0x4E000]; f.change(b => b.fill(0x5A, O[0] + 16, O[0] + 200)); f.env = { SIM_WORN: O.join() }; const was = f.b;
    ok(await f.run('restore-stock', copy, '--vouched'), /^written and compared: .*byte for byte, except where it is worn out$/m, /^worn out, 4 KiB each: 0x3a0000\. .* may be damaged, and what was there before may still be there$/m, /^could not be erased: 0x4c000 0x4e000\. /m);
    const want = Buffer.from(image); for (const o of O) was.copy(want, o, o, o + S); assert.ok(f.b.equals(want)); assert.equal(runs(f.b), 'PicPak V9.9.0'); f.env = {}; assert.equal(json(ok(await f.run('info', '--still'))).situation.state, 'damaged-note');
  });
  part('bench: a short limit. The frame stays in its loader for longer than that while the tool is there, and is given just that time when it has gone', async () => {
    const f = frame('limit', image), r = await f.run('info', '--still', '--stay', '--limit', '5', '--wait', '9'); assert.equal(r.code, 0, r.out); assert.match(r.out, /^still in its loader after 9 s of waiting/m); assert.ok(r.dog); waits(r, 5); for (const x of [['--limit', '900'], ['--limit', 'x'], ['--wait', '-1']]) assert.equal((await f.run('info', ...x)).code, 2);
    waits(ok(await f.run('read', '0x8000', '0xC00', `${dir}/table.bin`, '--stay'))); ok(await f.run('run')); assert.ok(!f.waits);
  });
  part('bench: after a restart a real frame is asked, and one that says nothing is left alone, whatever it does', async () => {
    const REAL = '00:00:5E:00:53:01', env = { SIM_MAC: REAL, SIM_PORT: REAL }, f = frame('real-silent', stockImage({ mac: REAL, size: 24000 }), env), g = frame('real-ours', ourImage(REAL, { both: true }), env);
    ok(await f.run('bootlog', '1', '--still'), /Project name: +PicPak$/m, /^It says nothing now, so it was left alone\./m); assert.ok(!f.waits, 'taken into its loader, and nobody has looked at it'); ok(await g.run('bootlog', '1'), /Project name: +picpak_family$/m, /^USB and loader reachable/m); assert.ok(g.waits);
  });
  part('its watchdog cannot be set: nothing is written, and it starts again. If the lines of the port do nothing either, the last line says that nothing ends its waiting, and what does', async () => {
    for (const [name, b, how] of [['original', image, ['--still']], ['ours', ourImage(MAC, { fw: '1.3.0', both: true }), []]]) {
      const f = frame('unguarded-' + name, b, { SIM_BAD: 'dog' }), r = await no(f, ['info', ...how], /could not make sure that the frame starts again by itself/); assert.ok(!f.waits); assert.doesNotMatch(r.out, /may still wait/);
      const g = frame('stuck-' + name, b, { SIM_BAD: 'dog,lines' }), was = g.b, s = await g.run('info', ...how); assert.equal(s.code, 1); assert.match(s.out, /^FAILED: .*Nothing was changed\.\nThe frame may still wait in its loader, and nothing ends that by itself\. It starts with: ppflash\.mjs run$/m); assert.ok(g.waits && g.b.equals(was)); g.env = {}; ok(await g.run('run')); assert.ok(!g.waits);
    }
  });
  part('it draws: whoever wants to do something waits until it has finished', async () => { const f = frame('busy', ourImage(MAC, { fw: '1.4.0', both: true }), { SIM_BUSY: 2500 }), r = ok(await f.run('update', '--app', A), /waiting: the frame is busy/, /^written, checked and selected/m); assert.ok(+/^update: finished, ([\d.]+) s$/m.exec(r.out)[1] > 2.5, r.out); assert.equal(runs(f.b), 'picpak_family 1.5.0 a'); });
  part('what is no command says how it goes, and touches nothing', async () => { const f = frame('usage', image), was = f.b; for (const c of [[], ['erase'], ['install'], ['read', '0', '16'], ['update', 'a', 'b'], ['info', '--force']]) { const r = await f.run(...c); assert.equal(r.code, 2); assert.match(r.out, /ppflash\.mjs restore-stock/); } assert.ok(f.b.equals(was)); });
  await Promise.all(parts);
});
