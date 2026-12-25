// SPDX-License-Identifier: MIT
// The two pages as they are built. Whoever builds them gets the same bytes, and nothing about the computer. They cannot load or send anything, they bring exactly the program that its manifest names, the photo page
// contains nothing of the installer, and the guide of the installer page says what is on its screens.
import test, { after } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, realpathSync, rmSync, symlinkSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const ROOT = new URL('../../', import.meta.url).pathname, MODULES = realpathSync(ROOT + 'web/node_modules'), NAMES = ['picpak.html', 'install.html'], sha = (b, enc = 'hex') => createHash('sha256').update(b).digest(enc);
const T = realpathSync(mkdtempSync(join(tmpdir(), 'picpak-build-'))); after(() => rmSync(T, { recursive: true, force: true })); let count = 0;
/** Both pages, built from this tree by somebody who stands in the folder `from`. */
const build = (tree, from) => { const to = join(T, 'out' + count++); mkdirSync(to); execFileSync(process.execPath, [join(tree, 'web/build.mjs'), to], { cwd: from, stdio: ['ignore', 'ignore', 'inherit'] }); assert.deepEqual(readdirSync(to).sort(), [...NAMES].sort()); return NAMES.map(n => readFileSync(join(to, n), 'utf8')); };
const both = build(ROOT, tmpdir()), [photo, install] = both;
/** What a page brings along as text, and the page without that and without its script */
const block = (page, id) => page.match(new RegExp(`<script type="text/plain" id="${id}">([^]*?)</script>`))[1], own = page => page.match(/<script>([^]*)<\/script>\s*<\/body>/)[1], frame = page => page.replace(own(page), '').replace(/<script type="text\/plain"[^]*?<\/script>/g, '');

test('the pages are the same, byte for byte, wherever they are built', () => {
  const copy = (name, modules) => { const tree = join(T, name); for (const f of ['web/build.mjs', 'web/package.json', 'web/src', 'web/assets', 'fw/prebuilt', 'fw/main/epd.c', 'fw/main/epd.h', 'LICENSE', 'THIRD_PARTY.md', 'licenses']) cpSync(ROOT + f, join(tree, f), { recursive: true }); modules(join(tree, 'web/node_modules')); return tree; };
  const real = copy('one', to => cpSync(MODULES, to, { recursive: true })), linked = copy('two/further/down', to => symlinkSync(MODULES, to));
  for (const [what, tree, from] of [['built in its folder', real, join(real, 'web')], ['started from another folder', real, '/'], ['node_modules is a link', linked, join(linked, 'web')], ['node_modules is a link, started from another folder', linked, T]]) build(tree, from).forEach((other, k) => {
    if (other === both[k]) return; const [a, b] = [both[k], other].map(s => s.slice(s.indexOf('</head>'))); let i = 0; while (a[i] === b[i]) i++;      // before it is the sum of the script, which is another one then, too
    assert.fail(`${NAMES[k]}, ${what}: ${JSON.stringify(b.slice(Math.max(0, i - 30), i + 90))} instead of ${JSON.stringify(a.slice(Math.max(0, i - 30), i + 90))}`);
  });
  for (const page of both) for (const name of [T, ROOT, MODULES]) assert.ok(!page.includes(name), 'the name of a folder of this computer is in the page');
});

test('a page runs its own script and nothing else, and has no way to load or send anything', () => {
  both.forEach((page, k) => {
    const name = NAMES[k], html = frame(page), rules = Object.fromEntries(html.match(/http-equiv="Content-Security-Policy" content="([^"]*)"/)[1].split(';').map(r => { const [what, ...from] = r.trim().split(' '); return [what, from.join(' ')]; }));
    // only the photo page runs something else: its worker, and the reader for the photos of an iPhone
    const mine = `'sha256-${sha(own(page), 'base64')}'`; assert.deepEqual(rules, { 'default-src': "'none'", 'script-src': k ? mine : mine + " 'wasm-unsafe-eval' blob:", ...(k ? {} : { 'worker-src': 'blob:' }), 'style-src': "'unsafe-inline'", 'img-src': 'data: blob:', 'connect-src': "'none'", 'base-uri': "'none'", 'form-action': "'none'" }, name);
    const at = s => page.search(s); assert.ok(at(/http-equiv="Content-Security-Policy"/) < Math.min(at(/<script/), at(/<style/), at(/<link/)), name + ': the rules come first'); assert.equal(page.match(/http-equiv/g).length, 1);
    for (const [, what, to] of html.matchAll(/\b(src|srcset|href|action|poster|data|formaction|ping)\s*=\s*["']?([^"'\s>]*)/g)) assert.match(to, /^(data:,|#\w+|picpak\.html|install\.html)$/, `${name}: ${what}=${to}`);
    assert.doesNotMatch(html, /@import|url\(|<(iframe|object|embed|form|base|img|audio|video)\b[^>]*(src|data|action|href)=|\son\w+=/i, name);
    assert.doesNotMatch(own(page), /\b(fetch|importScripts|eval|XMLHttpRequest|WebSocket|WebTransport|EventSource|sendBeacon|RTCPeerConnection|Function)\s*\(|serviceWorker|document\.(write|cookie)|\bimport\(|https?:\/\//, name);
  });
});

test('both pages bring the program that the manifest names, the licences, and the sources that have to be with it', () => {
  const app = readFileSync(ROOT + 'fw/prebuilt/picpak_family.bin'), manifest = JSON.parse(readFileSync(ROOT + 'fw/prebuilt/manifest.json', 'utf8')), text = (b, at) => b.subarray(at, at + 32).toString().split('\0')[0];
  assert.deepEqual([manifest.app.sha256, manifest.app.size, manifest.app.build, manifest.version], [sha(app), app.length, app.subarray(176, 208).toString('hex').slice(0, 9), text(app, 48)], 'the manifest and the program next to it');
  for (const page of both) {
    assert.deepEqual(JSON.parse(block(page, 'fw-manifest')), manifest); assert.ok(Buffer.from(block(page, 'fw-app'), 'base64').equals(app), 'the program'); assert.equal(page.match(/id="fw-app"/g).length, 1);
    for (const x of ['c', 'h']) assert.equal(block(page, 'src-epd-' + x), readFileSync(ROOT + 'fw/main/epd.' + x, 'utf8')); for (const f of ['LICENSE', 'licenses/MPL-2.0.txt', 'licenses/Apache-2.0.txt', 'licenses/NOTICES.txt']) assert.ok(block(page, 'licence-text').includes(readFileSync(ROOT + f, 'utf8').replace(/<\/script/gi, '')), f);
  }
});

test('the photo page contains nothing of the installer, and the installer nothing of the photo page', () => {
  const times = (page, w) => page.split(w).length - 1;
  // Names and texts of installer.js. All of them have to be in the installer page: otherwise this list is out of date
  for (const w of ['KNOWN_LOADERS', 'copyName', 'nvsValue', 'verifyCopy', 'makeReceipt', 'readReceipt', '_belongs', '_matches', '_back', 'sameStart', 'clearReceipt', 'situation(', 'backup(', 'restore(', 'rescue(', 'PPR1', 'cal_mac', 'picpak-original-', 'receiptDamaged', 'firstSettings', 'lived', 'f2d1da4ca3351d4ffb64afa8b04a263da30f67a81f0f5826bccbef03699a4c48']) {
    assert.equal(times(photo, w), 0, `${w} is in the photo page`); assert.ok(times(install, w) > 0, `${w} is not in the installer page any more`);
  }
  for (const w of ['id="heic-wasm"', 'id="face-weights"', 'id="worker-js"']) assert.deepEqual([times(photo, w), times(install, w)], [1, 0], w);
});

test('nothing big has got into the pages', () => { for (const [k, most] of [[0, 1700], [1, 1000]]) { const kb = Buffer.byteLength(both[k]) / 1024; assert.ok(kb < most, `${NAMES[k]} has ${kb.toFixed(0)} KB`); } });

test('the time that is left: a job that takes 4 minutes never says more than 6, and one that really is slow says so from the middle on', () => {
  const remaining = new Function(readFileSync(ROOT + 'web/src/install.js', 'utf8').match(/^const remaining = .*$/m)[0] + ' return remaining;')();
  // A real frame went back to its original software: after so many seconds so much was done
  const real = [[44, 0.03], [55, 0.035], [65, 0.083], [76, 0.17], [83, 0.32], [199, 0.88], [226, 1]], done = t => { const i = real.findIndex(([s]) => s >= t), [[a, x], [b, y]] = [real[i - 1] || real[0], real[i]]; return b > a ? x + (y - x) * (t - a) / (b - a) : y; };
  const says = slow => { const all = []; let last; for (let t = 44; t < 226; t++) all.push([t * slow, done(t), last = remaining(t * slow, done(t), 240, last)]); return all; };
  const minutes = says(1).map(([, , left]) => Math.round(left / 60)); assert.ok(Math.max(...minutes) <= 6, `up to ${Math.max(...minutes)} minutes`); assert.deepEqual(real.slice(0, 6).map(([t]) => minutes[t - 44]), [5, 5, 5, 4, 3, 0]);
  for (const [t, p, left] of says(5)) if (p >= 0.5) assert.ok(Math.abs(left - (5 * 226 - t)) < 90, `with a cable that is five times slower, after ${t} s: ${left} s, and it is ${5 * 226 - t}`);
  // Faster than usual, and then it stands still for a moment: what was said does not go up to more than that asks for
  const quick = remaining(20, 0.3, 240); assert.ok(quick <= 100 && remaining(30, 0.3, 240, quick) <= quick, 'one minute stays one minute');
});

// ---- docs/INSTALL.md. The steps in it are compared with what a person sees, in this order, in browser/install.mjs ----
const src = f => readFileSync(ROOT + 'web/src/' + f, 'utf8'), flat = s => s.replace(/<[^>]*>/g, '').replace(/&amp;/g, '&').replace(/\s+/g, ' ').trim(), bare = s => s.replace(/[.,:]$/, '');
/** Everything that a page can say, in whole pieces: titles, buttons, sentences. */
const pieces = (html, ...js) => {
  const all = new Set(), add = t => { for (const s of [t, ...t.split(/(?<=[.?!:])\s+/)]) all.add(bare(flat(s))); };
  for (const tag of ['h2', 'button', 'a', 'b', 'p', 'li', 'summary', 'span']) for (const [, t] of src(html).matchAll(new RegExp(`<${tag}\\b[^>]*>([^]*?)</${tag}>`, 'g'))) add(t);
  for (const f of js) for (const [, a, b] of src(f).matchAll(/'((?:[^'\\\n]|\\.)*)'|`((?:[^`\\]|\\.)*)`/g)) add(a ?? b); return all;
};
const guide = readFileSync(ROOT + 'docs/INSTALL.md', 'utf8'), quoted = t => [...t.replace(/```[^]*?```|`[^`\n]*`/g, ' ').replace(/\s+/g, ' ').matchAll(/"([^"]+)"/g)].map(m => bare(m[1]));
test('every title, button and message that INSTALL.md names is in the page, word for word', () => {
  const ours = pieces('install.html', 'install.js'), photos = pieces('index.html', 'ui.js', 'health.js'), is = (all, q) => all.has(q) || (q.endsWith(' …') && [...all].some(p => p.startsWith(q.slice(0, -1)))); let n = 0;
  for (const part of guide.split(/\n(?=\s*(?:- |\d+\. |\||\*\*\d)|\n)/)) for (const q of quoted(part)) { n++; assert.ok(is(ours, q) || (/photo page/i.test(part) && is(photos, q)), `"${q}" is not on the page`); }
  assert.ok(n > 80, `only ${n} names found`); assert.ok(!is(ours, 'Find my') && !is(ours, 'Find the frame') && !is(ours, 'This page cannot find …'), 'a wrong name is noticed');
});
test('neither page promises more than anybody knows: that nothing is lost (photos may be), how often something is the reason, that something cannot fail, or that waiting helps', () => {
  const all = [...pieces('install.html', 'install.js', 'installer.js', 'approach.js', 'flasher.js'), ...pieces('index.html', 'ui.js', 'health.js', 'jobs.js')]; assert.ok(all.length > 1000, `only ${all.length} pieces found`);
  assert.deepEqual(all.filter(t => /nothing is lost|\bmostly\b|\bmost often\b|\bnearly (always|everything)\b|cannot break|always go back|quarter of an hour/i.test(t)), []);
});
test('nothing says that the copy or "Delete all" reaches all of the memory: the chip has more than Shoebox ever uses, and there very many pictures of the original software may be', () => {
  const all = [...pieces('install.html', 'install.js', 'installer.js', 'approach.js', 'flasher.js'), ...pieces('index.html', 'ui.js', 'health.js', 'jobs.js')];
  const much = /(?<!starts )\b(everything|all) (that (is|was) )?on (the frame|your frame|it)\b(?! that Shoebox)|\bwhole memory\b|\ball of (the|its) memory\b|no (picture|photo) is left in (the|its) memory|\b(memory of the frame|its memory) still holds|old data (that )?is (still |left )?in (the|its) memory|\bframe (is|will be) (then |again )?(exactly )?as it was (on|when)/i;
  assert.deepEqual(all.filter(t => much.test(t)), []);
  for (const f of ['INSTALL.md', 'USER_GUIDE.md', 'RESTORE.md']) { const text = readFileSync(ROOT + 'docs/' + f, 'utf8').replace(/\*\*/g, '').replace(/\s+/g, ' '); assert.deepEqual(text.match(new RegExp(`.{0,60}(?:${much.source}).{0,60}`, 'gi')), null, f); assert.match(text, f === 'RESTORE.md' ? /not in the copy, and nothing of ours reads, writes or erases there/ : /frame probably has more memory.* very many pictures, more than about 400, some of them may be there/, f + ' explains it'); }
});
test('the installer page has a screen for every state, a button for every action and a text for every code of the library', () => {
  const lib = ['flasher.js', 'installer.js', 'approach.js'].map(src).join('\n'), html = src('install.html'), js = src('install.js'), all = (re, t = lib) => new Set([...t.matchAll(re)].map(m => m[1])), lacks = (names, has) => [...names].filter(n => !has(n));
  const states = new Set([...all(/\b(?:is|rest)\('([\w-]+)'/g), ...all(/\brest\('[\w-]+'[^:]*\) : rest\('([\w-]+)'/g), ...all(/\bstate: '([\w-]+)'/g)]), actions = all(/'(\w+)'/g, [...lib.matchAll(/(?:\b(?:is|rest)\('[\w-]+', |actions: )([^;]*?\])/g)].map(m => m[1]).join(' ')), codes = all(/new Stop\('([\w-]+)'/g);
  assert.ok(states.size >= 10 && actions.size >= 7 && codes.size >= 18, `${[...states]} | ${[...actions]} | ${[...codes]}`);
  // Screens with another name than their state, and the codes that recover() turns into something else than a text
  const as = { shoebox: ['older', 'newest', 'newer', 'unwell'], 'damaged-note': ['torn', 'no-note'], silent: ['no-start'] }, own = [...all(/code === '([\w-]+)'/g, js)], texts = all(/^\s+'?([\w-]+)'?: \['/gm, js.match(/const TROUBLE = \{([^]*?)\n\};/)[1]); for (const [, n] of js.matchAll(/TROUBLE(?:\.|\[')([\w-]+)(?:'\])? = /g)) texts.add(n);
  assert.deepEqual(lacks(states, s => (as[s] || [s]).every(id => html.includes(`<section id="${id}"`))), [], 'states without a screen'); assert.deepEqual(lacks(actions, a => html.includes(`data-say="${a}"`) || a === 'backup' || states.has(a)), [], 'actions without a button'); assert.deepEqual(lacks(codes, c => texts.has(c) || own.includes(c)), [], 'codes without a text');
});
test('INSTALL.md knows every trouble that the page can show and every screen on which somebody has to choose, and its links lead somewhere', () => {
  const named = new Set(quoted(guide)), list = src('install.js').match(/const TROUBLE = \{([^]*?)\n\};/)[1], titles = [...list.matchAll(/^\s+'?[\w-]+'?: \['([^']+)'/gm)].map(m => m[1]); assert.ok(titles.length >= 18, `${titles.length} troubles`);
  assert.deepEqual(titles.filter(t => !named.has(t)), []);
  const choose = [...src('install.html').matchAll(/<section id="[^"]+"[^>]*>\s*<h2>([^<]+)<\/h2>([^]*?)<\/section>/g)].filter(([, , body]) => body.match(/data-say=/g)?.length > 1).map(([, t]) => bare(flat(t))); assert.ok(choose.length >= 20, `${choose.length} screens`);
  assert.deepEqual(choose.filter(t => !named.has(t)), []);
  const anchors = new Set([...guide.matchAll(/^#+ (.*)$/gm)].map(m => m[1].toLowerCase().replace(/[^\w -]/g, '').replace(/ /g, '-')));
  for (const [, to] of guide.matchAll(/\]\(([^)]+)\)/g)) if (to.startsWith('#')) assert.ok(anchors.has(to.slice(1)), to); else if (!to.includes('releases/latest')) assert.ok(existsSync(ROOT + 'docs/' + to), to);
});
