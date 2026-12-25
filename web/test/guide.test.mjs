// SPDX-License-Identifier: MIT
// What the guides quote from the page has to be what the page says: somebody looks for a message in the guide word by word, and for a button with the name it has
// there. "…" and "3 photos" in a quotation stand for whatever the page puts in.
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync, readdirSync } from 'node:fs';

const here = f => new URL('../' + f, import.meta.url), flat = s => s.replace(/\s+/g, ' ');
const page = flat(readdirSync(here('src')).map(f => readFileSync(here('src/' + f), 'utf8')).join('\n'));
/** Everything between straight double quotes, without code. */
const quoted = text => [...new Set([...flat(text.replace(/```[\s\S]*?```|`[^`\n]*`/g, ' ')).matchAll(/"([^"]{3,300})"/g)].map(m => m[1].replace(/[.,;:]$/, '')))];
const says = q => new RegExp(q.split(/…|\b\d+ photos?\b/).map(s => s.trim()).filter(Boolean).map(s => s.replace(/[.*+?^${}()|[\]\\]/g, '\\$&')).join('.{0,120}?')).test(page);

for (const [doc, least] of [['USER_GUIDE.md', 30], ['INSTALL.md', 30]]) test(`every message and button that ${doc} quotes is in the page`, () => {
  const all = quoted(readFileSync(here('../docs/' + doc), 'utf8')); assert.ok(all.length >= least, `only ${all.length} quotations found`);
  assert.deepEqual(all.filter(q => !says(q)), []);
});
test('a message that the page does not have is noticed', () => { assert.ok(says('The frame does not answer')); assert.ok(!says('The frame does not reply')); assert.ok(!says('Update at once')); });
