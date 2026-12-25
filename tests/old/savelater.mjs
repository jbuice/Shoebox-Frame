// SPDX-License-Identifier: MIT
// F6 of the fourth review once more: something goes wrong only AFTER the owner's copy was written. The page of today opens the file before it writes, so in the reviewer's savecheck.mjs the case "cannot-reopen" ends before that, and what
// it says there is no answer any more. An independent reader of the pages has shown the gap, with a program like this one. The functions of the page are cut out of install.js by their names, as savecheck.mjs does it, and get a made-up browser.
// In no case is a file removed, emptied or written over, what was written stays on the disk, and it counts as a copy only if it could be read back. The whole class, with lives made of chance: web/test/copy.test.mjs.
//   node savelater.mjs [install.js, default work/web/src/install.js]        called by tests/reviewer_probes5.sh on 1.4.0 and on this version
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
const source = readFileSync(process.argv[2] || 'work/web/src/install.js', 'utf8'), sha256 = b => createHash('sha256').update(b).digest('hex');
const between = (a, b) => { const from = source.indexOf(a), to = source.indexOf(b, from); if (from < 0 || to < 0) throw new Error(`install.js has no "${from < 0 ? a : b}" any more`); return source.slice(from, to); };
const now = source.includes('// ---------- the copy of the original software ----------'), body = now ? between('// ---------- the copy of the original software ----------', '/** job: [why the copy is needed') : between('async function same(', '/** Read everything') + between('async function saveAs(', '/** The other way');
const image = new Uint8Array(1 << 24).map((_, i) => i * 7 % 251), sum = sha256(image), no = (name, m = name) => { throw Object.assign(new Error(m), { name }); };
// once: only the first time that somebody looks at the file after the writing. empty: nothing has come onto the disk
const CASES = {
  'nothing goes wrong': { counts: 1 },
  'the file cannot be opened any more': { open: () => no('NotFoundError') },
  'the file cannot be opened, once': { once: true, open: () => no('NotAllowedError') },
  'the file cannot be read': { read: () => no('NotReadableError') },
  'a cloud gives back half of it at first': { once: true, seen: b => b.subarray(0, b.length / 2) },
  'a cloud gives back an empty file at first': { once: true, seen: () => new Uint8Array() },
  'one bit of it is wrong': { seen: b => { const c = b.slice(); c[c.length >> 1] ^= 1; return c; } },
  'the browser refuses to close it, but everything is there': { close: () => no('AbortError', 'Blocked by Safe Browsing.') },
  'the disk is full': { empty: true, write: () => no('QuotaExceededError') },
};
console.log("NOT THE REVIEWER'S PROGRAM: it goes on where savecheck.mjs ends now, after the copy was written"); let bad = 0;
for (const [what, x] of Object.entries(CASES)) {
  let disk = new Uint8Array(), written = 0, removed = 0, emptied = 0, looks = 0; const wrong = f => f && written && !(x.once && looks++);
  const handle = { name: 'copy.bin', isSameEntry: async o => o === handle, remove: async () => { removed++; disk = null; }, requestPermission: async () => 'granted',
    async createWritable() { let all; return { write: async b => { x.write?.(); all = b.slice(); }, truncate: async () => { emptied++; }, abort: async () => {}, close: async () => { if (disk?.length) emptied++; disk = all; written++; x.close?.(); } }; },
    async getFile() { if (wrong(x.open)) x.open(); if (!disk) no('NotFoundError'); const b = wrong(x.seen) ? x.seen(disk) : disk; return { name: 'copy.bin', size: b.length, arrayBuffer: async () => { if (wrong(x.read)) x.read(); return b.slice().buffer; } }; } };
  const env = { sha256, showSaveFilePicker: async () => handle, work: async (a, b, c, f) => f(() => {}), note() {}, task: { mac: '02:00:00:00:00:01', times: {} }, copyName: () => 'copy', localStorage: { getItem: () => null, setItem() {} }, window: { showSaveFilePicker: true }, ask: async () => 'go', ...(!now && { replaced: async () => false }) };
  const { saveAs } = new Function(...Object.keys(env), body + '\nreturn { saveAs };')(...Object.values(env)), copy = { image, sum, base: 'copy', files: [], doubt: [], fails: 0, n: 0 };
  await saveAs(copy, 'copy.bin').catch(e => { console.log('  ' + e.message); }); const whole = !!disk && disk.length === image.length && sha256(disk) === sum, counts = copy.files.length;
  const ok = !removed && !emptied && (x.empty ? disk?.length === 0 : whole) && counts === (x.counts ?? 0); bad += !ok;
  console.log(`${ok ? 'ok   ' : 'WRONG'} ${what}: removed ${removed}, emptied or written over ${emptied}, on the disk ${!disk ? 'NOTHING' : whole ? 'the whole copy' : disk.length + ' bytes'}, counts ${counts}`);
}
console.log(bad ? `in ${bad} of ${Object.keys(CASES).length} cases the copy is not safe` : 'nothing was removed, emptied or written over'); process.exitCode = bad ? 1 : 0;
