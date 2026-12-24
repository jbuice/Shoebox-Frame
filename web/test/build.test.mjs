// SPDX-License-Identifier: MIT
// Whoever builds the page gets the same bytes, and nothing about the computer: in any folder, started from anywhere, and also where node_modules is only a link.
import test from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { cpSync, mkdtempSync, readFileSync, realpathSync, rmSync, symlinkSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const ROOT = new URL('../../', import.meta.url).pathname, MODULES = realpathSync(ROOT + 'web/node_modules');
test('the page is the same, byte for byte, wherever it is built', t => {
  const T = realpathSync(mkdtempSync(join(tmpdir(), 'picpak-build-'))); t.after(() => rmSync(T, { recursive: true, force: true }));
  const page = (tree, from) => { execFileSync(process.execPath, [join(tree, 'web/build.mjs'), join(T, 'out.html')], { cwd: from, stdio: ['ignore', 'ignore', 'inherit'] }); return readFileSync(join(T, 'out.html'), 'utf8'); };
  const copy = (name, modules) => { const tree = join(T, name); for (const f of ['web/build.mjs', 'web/package.json', 'web/src', 'web/assets', 'fw/prebuilt', 'fw/main/epd.c', 'fw/main/epd.h', 'LICENSE', 'THIRD_PARTY.md', 'licenses']) cpSync(ROOT + f, join(tree, f), { recursive: true }); modules(join(tree, 'web/node_modules')); return tree; };
  const own = copy('one', to => cpSync(MODULES, to, { recursive: true })), linked = copy('two/further/down', to => symlinkSync(MODULES, to)), here = page(own, join(own, 'web'));
  for (const [what, tree, from] of [['started from another folder', own, '/'], ['node_modules is a link', linked, join(linked, 'web')], ['node_modules is a link, started from another folder', linked, T], ['this folder', ROOT, tmpdir()]]) {
    const other = page(tree, from); if (other === here) continue;
    const [a, b] = [here, other].map(s => s.slice(s.indexOf('</head>'))); let i = 0; while (a[i] === b[i]) i++;      // before it is the sum of the script, which is another one then, too
    assert.fail(`${what}: ${JSON.stringify(b.slice(Math.max(0, i - 30), i + 90))} instead of ${JSON.stringify(a.slice(Math.max(0, i - 30), i + 90))}`);
  }
  for (const name of [T, ROOT, MODULES]) assert.ok(!here.includes(name), 'the name of a folder of this computer is in the page');
});
