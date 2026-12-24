// SPDX-License-Identifier: MIT
// Builds the two pages, each of them one file that needs nothing else: node build.mjs [folder [picpak | install]]
//   picpak.html    the photo page (src/index.html, src/ui.js)
//   install.html   the installer (src/install.html, src/install.js)
import { build } from 'esbuild';
import { createHash } from 'node:crypto';
import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
const at = f => new URL(f, import.meta.url).pathname, text = f => readFileSync(at(f), 'utf8'), sha = (b, enc = 'hex') => createHash('sha256').update(b).digest(enc);
const FW = '../fw/prebuilt/', [to = at('.'), only] = process.argv.slice(2);

// The stub loaders are never used on this board (see flasher.js), so they stay out of the pages.
const noStubs = { name: 'no-stubs', setup(b) { b.onLoad({ filter: /stubFlasher\.js$/ }, () => ({ contents: 'export async function getStubJsonByChipName() { throw new Error("no stub loader"); }' })); } };
// The names of files outside these two folders would get into the page. So they count from here, wherever this is started, and also where node_modules is a link.
const bundle = async f => (await build({ entryPoints: [at(f)], bundle: true, write: false, absWorkingDir: at('.'), preserveSymlinks: true, format: 'iife', target: 'chrome110', minifyWhitespace: true, minifySyntax: true, legalComments: 'none', charset: 'utf8', plugins: [noStubs] })).outputFiles[0].text;

const manifest = JSON.parse(text(FW + 'manifest.json')), app = readFileSync(at(FW + manifest.app.file));
if (sha(app) !== manifest.app.sha256) throw new Error('firmware file does not match its manifest: ' + manifest.app.file);
const licences = [text('../LICENSE'), text('../THIRD_PARTY.md'), text('../licenses/NOTICES.txt'), text('../licenses/Apache-2.0.txt'), text('../licenses/MPL-2.0.txt')].join('\n\n' + '-'.repeat(60) + '\n\n');

const safe = s => s.replace(/<\/(script)/gi, '<\\/$1').replace(/<!--/g, '<\\!--'), block = (id, s) => `<script type="text/plain" id="${id}">${s}</script>`, b64 = b => b.toString('base64');
/** What both pages bring along: the program for the frame, the licences, and the files under the Mozilla Public License, exactly as compiled into that program (MPL 2.0, section 3.2) */
const both = [block('fw-manifest', JSON.stringify(manifest)), block('fw-app', b64(app)), block('licence-text', licences.replace(/<\/script/gi, '')),
  ...['c', 'h'].map(x => { const t = text('../fw/main/epd.' + x); if (/<\/script|<!--/i.test(t)) throw new Error('cannot embed epd.' + x); return block('src-epd-' + x, t); })];

/** Only this one script may run, and there is no way to load or send anything. run, rest: what else the page needs for itself. */
function page(name, html, code, data, { run = '', rest = '' } = {}) {
  const script = safe(code), csp = `default-src 'none'; script-src 'sha256-${sha(script, 'base64')}'${run}; ${rest}style-src 'unsafe-inline'; img-src data: blob:; connect-src 'none'; base-uri 'none'; form-action 'none'`;
  const fill = { CSP: csp, STYLE: text('src/style.css'), DATA: data.join('\n'), SCRIPT: script }, out = text(html).replace(/%(CSP|STYLE|DATA|SCRIPT)%/g, (_, k) => fill[k]), file = join(to, name);
  writeFileSync(file, out); console.log(file, (out.length / 1024).toFixed(0) + ' KB', 'script ' + (script.length / 1024).toFixed(0) + ' KB', 'sha256 ' + sha(out));
  for (const u of new Set(data.concat(code).filter(s => !both.includes(s)).join('\n').match(/https?:\/\/[^\s"'`)]+/g))) console.log('address in the code (text only):', u);
}
const PAGES = {
  picpak: async () => page('picpak.html', 'src/index.html', await bundle('src/ui.js'), [block('worker-js', safe(await bundle('src/worker.js'))), block('heic-wasm', b64(readFileSync(at('assets/heic.wasm')))), block('face-weights', b64(readFileSync(at('assets/yunet.bin')))), ...both],
    { run: " 'wasm-unsafe-eval' blob:", rest: 'worker-src blob:; ' }),
  install: async () => page('install.html', 'src/install.html', await bundle('src/install.js'), both),
};
for (const k of only ? [only] : Object.keys(PAGES)) await PAGES[k]();
