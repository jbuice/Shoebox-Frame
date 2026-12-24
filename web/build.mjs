// SPDX-License-Identifier: MIT
// Builds the single file web/picpak.html: node build.mjs [output file]
import { build } from 'esbuild';
import { createHash } from 'node:crypto';
import { readFileSync, writeFileSync } from 'node:fs';
const at = f => new URL(f, import.meta.url).pathname, text = f => readFileSync(at(f), 'utf8'), sha = (b, enc = 'hex') => createHash('sha256').update(b).digest(enc);
const FW = '../fw/prebuilt/';

// The stub loaders are never used on this board (see flasher.js), so they stay out of the page.
const noStubs = { name: 'no-stubs', setup(b) { b.onLoad({ filter: /stubFlasher\.js$/ }, () => ({ contents: 'export async function getStubJsonByChipName() { throw new Error("no stub loader"); }' })); } };
// The names of files outside these two folders would get into the page. So they count from here, wherever this is started, and also where node_modules is a link.
const bundle = async f => (await build({ entryPoints: [at(f)], bundle: true, write: false, absWorkingDir: at('.'), preserveSymlinks: true, format: 'iife', target: 'chrome110', minifyWhitespace: true, minifySyntax: true, legalComments: 'none', charset: 'utf8', plugins: [noStubs] })).outputFiles[0].text;
const [ui, worker] = await Promise.all(['src/ui.js', 'src/worker.js'].map(bundle));

const manifest = JSON.parse(text(FW + 'manifest.json')), fw = {};
for (const k of ['app']) {
  fw[k] = readFileSync(at(FW + manifest[k].file));
  if (sha(fw[k]) !== manifest[k].sha256) throw new Error('firmware file does not match its manifest: ' + manifest[k].file);
}
const licences = [text('../LICENSE'), text('../THIRD_PARTY.md'), text('../licenses/NOTICES.txt'), text('../licenses/Apache-2.0.txt'), text('../licenses/MPL-2.0.txt')].join('\n\n' + '-'.repeat(60) + '\n\n');

const safe = s => s.replace(/<\/(script)/gi, '<\\/$1').replace(/<!--/g, '<\\!--'), block = (id, s) => `<script type="text/plain" id="${id}">${s}</script>`, b64 = b => b.toString('base64');
const script = safe(ui);
const data = [block('worker-js', safe(worker)), block('heic-wasm', b64(readFileSync(at('assets/heic.wasm')))), block('face-weights', b64(readFileSync(at('assets/yunet.bin')))), block('fw-manifest', JSON.stringify(manifest)),
  ...Object.keys(fw).map(k => block('fw-' + k, b64(fw[k]))), block('licence-text', licences.replace(/<\/script/gi, '')),
  // The files under the Mozilla Public License, exactly as compiled into the program above (MPL 2.0, section 3.2)
  ...['c', 'h'].map(x => { const t = text('../fw/main/epd.' + x); if (/<\/script|<!--/i.test(t)) throw new Error('cannot embed epd.' + x); return block('src-epd-' + x, t); })].join('\n');
// Only this script may run, and there is no way to load or send anything.
const csp = `default-src 'none'; script-src 'sha256-${sha(script, 'base64')}' 'wasm-unsafe-eval' blob:; worker-src blob:; style-src 'unsafe-inline'; img-src data: blob:; connect-src 'none'; base-uri 'none'; form-action 'none'`;
const fill = { CSP: csp, STYLE: text('src/style.css'), DATA: data, SCRIPT: script };
const html = text('src/index.html').replace(/%(CSP|STYLE|DATA|SCRIPT)%/g, (_, k) => fill[k]);
const out = process.argv[2] || at('picpak.html');
writeFileSync(out, html);
console.log(out, (html.length / 1024).toFixed(0) + ' KB', 'script ' + (script.length / 1024).toFixed(0) + ' KB', 'sha256 ' + sha(html));
for (const u of new Set((ui + worker).match(/https?:\/\/[^\s"'`)]+/g))) console.log('address in the code (text only):', u);
