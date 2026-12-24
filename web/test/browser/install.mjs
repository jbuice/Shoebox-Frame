// SPDX-License-Identifier: MIT
// The installer page from beginning to end, with a person who only does what is on the screen (install/world.mjs).
import { check, log } from './common.mjs';
import { A, fresh, nameOf, run, stockImage } from './install/world.mjs';

const T = {};
T['install, from the first screen to the last'] = async open => {
  const copy = stockImage({ mac: A }), w = await open([fresh()]); await w.follow('ready');
  log(w.path.join(' > ')); check(w.files().filter(f => f.endsWith(nameOf(A, copy))).length === 2, 'the copy is on the disk and on the stick'); check(w.kept(copy), 'the original is safe'); check(w.runs().startsWith('shoebox'), 'Shoebox runs');
};
run(T, 'INSTALLER PAGE TESTS PASSED');
