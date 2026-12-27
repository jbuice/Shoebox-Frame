// SPDX-License-Identifier: MIT
// The installer page with a person who only does what is on the screen (install/world.mjs): the four jobs from beginning to end, and everything that can go wrong on the way: install.mjs [name...]
import { readFileSync } from 'node:fs';
import { basename } from 'node:path';
import { at, check, watchRing } from './common.mjs';
import { A, B, CHAIN, Unit, begun, dead, fresh, nameOf, program, run, stockImage, withShoebox } from './install/world.mjs';
import { SLOTS, SLOT_SIZE, table } from '../helpers/sim.mjs';

const T = {}, sleep = ms => new Promise(r => setTimeout(r, ms)), has = (s, re, what) => check(re.test(s.title + '. ' + s.text), `${what}: ${s.title}. ${s.text.slice(0, 260)}`);
/** Somebody who has saved the copy of this frame before */
const mine = copy => ({ copy, files: [[nameOf(A, copy), copy]] });
const back = (f, copy) => check(f.flash.b.equals(copy), 'the memory of the frame is the copy, byte for byte');
const whole = (w, copy) => w.files().filter(f => readFileSync(f).equals(copy)).length;      // so many files have all of it
const steps = w => w.frame.flash.steps.length, same = (w, n, what = 'nothing was written') => check(steps(w) === n, `${what} (${steps(w) - n} steps)`);

// ---- the four jobs ----
T['install, from the first screen to the last: four screens, one copy'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }), s = await w.follow('done');
  check(whole(w, copy) === 1 && w.files().length === 1 && w.files()[0].includes('/Documents/'), 'one copy, saved on this computer: ' + w.files().map(f => basename(f)).join(', ')); check(w.runs().startsWith('shoebox') && w.frame.app?.info.update === 'confirmed', 'Shoebox runs and stays'); has(s, /Shoebox 1\.5\.0 is running/, 'the page says what the frame has said');
  has(s, /Your copy is saved.*only way back/, 'where the copy is, and what it is'); has(s, /USB stick[^.]*one day[^.]*never a step/, 'the stick is advice, never a step'); has(s, /Getting this frame ready as a gift/, 'the gift path is offered, small');
  check(w.frame.flash.b.subarray(0, 0x9000).equals(CHAIN), 'the boot chain is Shoebox\'s own now, exactly the one of the package'); check(w.frame.flash.b.subarray(0x9000, 0x49000).equals(copy.subarray(0x9000, 0x49000)), 'the settings of the original are untouched'); check(w.frame.flash.b.subarray(0x50000, 0x1D0000).equals(copy.subarray(0x50000, 0x1D0000)), 'and the original is still there, as the reserve');
  const { asked, locks, kept } = await w.page.evaluate(() => ({ asked: window.__asked, locks: window.__locks, kept: Object.entries(localStorage).join() })); check(asked >= 4 && locks === 0, `the computer was kept awake for each piece of work (${asked}), and not longer`); check(/^picpak\.copies\.picpak-original-020000000001-[0-9a-f]{16},1$/.test(kept), 'the browser keeps how many files were named for this copy, and nothing else: ' + kept);
  await w.page.close({ runBeforeUnload: true }); await sleep(600); check(!w.dialogs && w.page.isClosed(), 'the page can be closed without a question');
  check(w.order(['welcome', '(list of ports)', 'looking', 'work', 'save', '(where to save)', 'work', 'sure', 'work', 'done']), 'one step after the other: ' + w.path.join(', '));
  check(!w.path.some(p => ['held', 'press-once', 'original', 'why', 'second', 'second-self', 'installed', 'gift', 'ready', 'still', 'none'].includes(p)), 'the simple way, no screen that is only a Go on, and no second copy: ' + w.path.join(', '));
  check(w.path.filter(p => p === 'welcome').length === 1, 'the first screen was enough: ' + w.path.join(', '));
};
T['the gift step, from the Done screen: the copy is asked for once more, and the end names the new owner'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }); await w.follow('done'); await w.click('One more step');
  const g = await w.follow('gift'); has(g, /for someone else/, 'the gift screen');
  const s = await w.follow('ready', { other: { gift: 'It is for someone else: do this step now' } });
  has(s, /ready for its new owner.*original software is nowhere else/, 'done, for the new owner'); check(w.runs().startsWith('shoebox'), 'Shoebox runs: ' + w.runs());
};
T['in a low window the warning is seen above the ring, and the ring never says 100 %'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }), look = await watchRing(w.page, '#work', '.hands'); await w.follow('done'); const { n, hidden, most, low } = await look();
  check(n > 10 && !hidden, `seen every time (${n}), the ring ends at ${low}. ${hidden}`); check(most > 90 && most < 100, `at most ${most} %`);
};
T['update: one button, and no copy is needed when both halves hold Shoebox'] = async open => {
  for (const [fw, brings] of [['1.3.0', '1.5.0'], ['1.4.0', '1.5.0'], ['1.5.0', '1.5.1']]) {
    const copy = stockImage(), f = withShoebox(copy, { fw, both: true }), w = await open([f], { copy, fw: { fw: brings } }), n = v => v.replace(/\./g, '\\.'); let s = await w.follow('older'); has(s, new RegExp(`${n(fw)}.*${n(brings)}`), 'which versions'); s = await w.follow('ready'); has(s, new RegExp(`update is done.*${n(brings)} is running, and its 3 photos are there`), 'done');
    check(!w.path.some(p => /copy|which file/.test(p)), 'no file was asked for'); check(f.app.photos.length === 3 && f.app.info.fw === brings, 'the photos are there');
  }
};
T['update over the original: only with the right copy'] = async open => {
  const copy = stockImage(), changed = Buffer.from(copy), f = withShoebox(copy, { fw: '1.3.0' }), w = await open([f], mine(copy)); changed[0x400000] ^= 1; const [broken, program1] = [0x1000, 0x50000 + 20000].map(o => { const b = Buffer.from(copy); b[o] ^= 1; return b; });
  await w.follow('need-copy'); const n = steps(w);
  for (const [name, bytes, re] of [['holiday.jpg', Buffer.alloc(5000, 7), /“holiday\.jpg” is not a copy of a frame.*wrong size/], ['half.bin', copy.subarray(0, 9e6), /wrong size/], ['damaged.bin', broken, /start program is damaged/], ['damaged too.bin', program1, /not the copy that was saved before Shoebox/], ['other-frame.bin', stockImage({ mac: B }), /belongs to another frame \(02:00:00:00:00:02\)/], ['earlier.bin', changed, /not the copy that was saved before Shoebox/]]) {
    w.picks.push(w.puts(name, bytes)); const s = await w.follow('need-copy', { fresh: true }); has(s, re, name); check(s.title === 'This is not the right file', s.title);
  }
  same(w, n); await w.unreadable(); w.picks.push(w.finds(nameOf(A, copy))); has(await w.follow('need-copy', { fresh: true }), /cannot open.*cloud folder/, 'a file that cannot be read');
  await w.follow('ready'); check(f.app.photos.length === 3 && f.app.info.fw === '1.5.0' && f.app.info.other === 'shoebox' || f.app.other() === 'shoebox', 'updated, and the photo page can do it from now on');
};
T['back to the original, from the own copy'] = async open => {
  const copy = stockImage({ active: 1 }), f = withShoebox(copy, { image: copy }), w = await open([f], mine(copy)); await w.follow('sure-back', { other: { newest: 'Bring the original' } }); const s = await w.follow('restored'); has(s, /byte for byte/, 'the last screen'); back(f, copy);
  await w.follow('bye'); f.pull(); await sleep(300); f.press(); check(f.running?.project === 'PicPak' && !f.loader, 'and after a press of its button it works');
};
T['nothing starts any more: the repair'] = async open => {
  const copy = stockImage(), f = dead(copy), w = await open([f], mine(copy)), s = await w.follow('dead'); has(s, /can be repaired.*photos that you have put on the frame go away/, 'what the person reads'); await w.follow('restored'); back(f, copy); await w.follow('bye');
};
T['power lost inside the chain writes: the page never says that the frame starts, and both ways lead back'] = async open => {
  // One cut in the table erase, one in the start-program erase: the only moments in which nothing on the frame can start. The person reconnects with the button held, opens the page anew, and takes one of the two ways out
  for (const [place, exit] of [[0x8000, 'install'], [0x0, 'restore']]) {
    const copy = stockImage(), f = fresh(), w = await open([f], { copy }); let fell = false;
    const { watch } = f.flash; f.flash.watch = (what, at, remains) => { watch?.(what, at, remains); if (!fell && what === 'erase' && at === place) { fell = true; f.flash.left = 0; } }; f.cut = () => f.dies();
    const lost = await w.follow('again'); check(fell && w.runs() === 'nothing', `the cut fell at 0x${place.toString(16)}, and nothing starts (${w.runs()})`);
    has(lost, /button held down.*may not start by itself.*keep it pressed/, 'what helps is said, not a press of the button');
    await w.reopens(); const s = await w.follow('begun');
    has(s, /may not start by itself.*hold the round button down.*saved copy/, 'the truth, and the way out'); check(!/it is what starts on the frame/.test(s.text), 'the old claim is gone: ' + s.text.slice(0, 200));
    if (exit === 'install') { await w.follow('done'); check(w.runs().startsWith('shoebox'), 'Shoebox runs: ' + w.runs()); check(w.frame.flash.b.subarray(0, 0x9000).equals(CHAIN), 'the chain is complete and ours'); }
    else { await w.follow('restored', { other: { begun: 'Bring everything back' } }); back(f, copy); await w.follow('bye'); }
  }
};
T['a factory frame with a memory layout this page has never seen: it stops before the backup, and claims no file'] = async open => {
  // The 1.6.1 regression (storage moved), the 1.6.2 blocker of the same class (the unfamiliar layout keeps its OWN factory data in the very sector where a receipt would sit), and the 1.6.3 review's
  // wider revision (the factory data sits in the settings space at 0x4C000, 16 KiB, first page populated, receipt sector blank).
  // None is told the story of an interrupted installation; both choices leave zero writes, identical flash, and no claim of a saved copy
  for (const extra of ['moved', 'receipt', 'settings']) {
    const image = stockImage();
    table([['nvs', 1, 2, 0x9000, 0x40000], ['otadata', 1, 0, 0x49000, 0x2000], ['phy_init', 1, 1, 0x4B000, 0x1000],
      ...(extra === 'receipt' ? [['fdata', 1, 0x40, 0x4F000, 0x1000]] : extra === 'settings' ? [['fdata', 1, 0x40, 0x4C000, 0x4000]] : []),
      ['ota_0', 0, 0x10, SLOTS[0], SLOT_SIZE], ['ota_1', 0, 0x11, SLOTS[1], SLOT_SIZE], extra === 'moved' ? ['storage', 1, 6, 0x360000, 0xCA0000] : ['storage', 1, 6, 0x350000, 0x1CB0000]]).copy(image, 0x8000);
    if (extra === 'receipt') { image.fill(0x5A, 0x4F000, 0x4F000 + 64); image.write('its own factory data', 0x4F008, 'latin1'); }
    if (extra === 'settings') { image.fill(0x3C, 0x4C000, 0x4C000 + 256); image.write('its own factory data', 0x4C008, 'latin1'); }
    const f = new Unit(A, image), w = await open([f]), s = await w.follow('unsupported');
    has(s, /memory layout of this frame is not supported/i, 'named for what it is'); has(s, /Nothing was written, and no backup was saved/, 'the truth');
    check(!/not complete|unfinished|in your files|saved copy|is in your copy|damaged note|[Rr]emove the note/i.test(s.title + '. ' + s.text), 'no unfinished installation, no damaged note and no file is claimed: ' + s.text.slice(0, 260));
    check(f.flash.steps.length === 0 && f.flash.b.equals(image), 'nothing was written');
    const bye = await w.follow('bye'); has(bye, /Nothing was changed/, 'stopping says so too'); check(!/your files|your copy/.test(bye.text), 'and claims no file: ' + bye.text.slice(0, 260));
    check(w.runs() === 'original', 'the original still starts: ' + w.runs());
  }
};
T['a torn note: everything on the frame goes into a checked file first, only then the note is removed'] = async open => {
  // Invariant of this round: no write and no erase, not even of half a note, before a full copy of the frame is saved and verified. The story takes the recommended way to the end: note removed, Shoebox installed
  const copy = stockImage(), f = begun(copy); f.flash.b.fill(0xFF, 0x4F000 + 100, 0x50000);      // the receipt write was cut off
  const before = Buffer.from(f.flash.b), w = await open([f], { copy }); let firstWrite = null;
  const { watch } = f.flash; f.flash.watch = (what, at, remains) => { watch?.(what, at, remains); firstWrite ??= w.files().some(p => { try { return readFileSync(p).equals(before); } catch { return false; } }); };
  const s = await w.follow('torn'); has(s, /first reads everything on the frame into a file.*read back and checked.*removes that note, and nothing else/, 'the screen says the order');
  await w.follow('done'); check(firstWrite === true, 'before the first write, a file held everything that was on the frame');
  check(w.files().some(p => /picpak-before-repair-/.test(p) && readFileSync(p).equals(before)), 'and that file is still there, complete');
  check(w.runs().startsWith('shoebox'), 'Shoebox runs in the end: ' + w.runs());
};
T['the frame reports a storage or settings error after the install: not called ready, no step for a new owner, the photo page is the way on'] = async open => {
  // Invariant of this round (the 1.6.2 review, H3): Gift and Ready only when the frame reports healthy storage and settings; otherwise the page says what is wrong and what to do
  for (const [says, what] of [[{ store: 'error' }, /cannot read its photo memory just now/], [{ settings_ok: false }, /cannot read its settings just now/]]) {
    const copy = stockImage(), f = fresh(); f.says = says; const w = await open([f], { copy });
    const s = await w.follow('unwell-done');
    has(s, /Shoebox 1\.5\.0 is running/, 'what the frame has said'); has(s, what, 'what is wrong'); has(s, /photo page.*says what is wrong with it, and what helps/, 'and what to do');
    check(!/is ready|ready for its new owner/i.test(s.title + '. ' + s.text), 'the frame is not called ready: ' + s.title);
    check(!w.path.includes('gift') && !w.path.includes('ready') && !w.path.includes('done'), 'no done or ready screen and no step for a new owner: ' + w.path.join(', '));
    check(w.runs().startsWith('shoebox'), 'Shoebox runs all the same');
  }
};
T['power lost inside the chain writes of going back: the held button is asked for, with no single-press hint'] = async open => {
  const copy = stockImage(), f = withShoebox(copy), w = await open([f], mine(copy)); CHAIN.copy(f.flash.b, 0);      // installed by 1.6.x: the chain is Shoebox's own, so going back has to write the factory one
  let fell = false; const { watch } = f.flash;
  f.flash.watch = (what, at, remains) => { watch?.(what, at, remains); if (!fell && what === 'erase' && at === 0x8000) { fell = true; f.flash.left = 0; } }; f.cut = () => f.dies();
  const lost = await w.follow('again', { other: { newest: 'Bring the original' } });
  check(fell && w.runs() === 'nothing', `the cut fell in the table write, and nothing starts (${w.runs()})`);
  has(lost, /button held down.*may not start by itself.*keep it pressed/, 'the page heard of the chain write, and asks for the held button');
  check(!/press the round button on the frame once|but sleeps/.test(lost.text), 'no single-press or sleep hint beside it: ' + lost.text.slice(0, 300));
  await w.reopens(); await w.follow('going-back'); await w.follow('restored'); back(f, copy); await w.follow('bye');
};

// ---- the way to the frame ----
/** What the page asks a frame whose program runs, from now on: [so many questions for the loader in the chip, so many for a program of ours]. The first ones take time that this way does not have, and are left out if enter() is told since when the port is there (came). */
const asked = f => { const n = [0, 0], { handle } = f; f.handle = function (b) { if (!this.loader) n[b[0] === 0xC0 ? 0 : 1]++; return handle.call(this, b); }; return n; };
T['another frame is plugged in instead'] = async open => {
  const a = fresh(), b = fresh(B), w = await open([a, b]); w.granted.push(0, 1); await w.reopens(); await w.follow('save'); a.pull(); w.hand = 1; const n = b.flash.steps.length, s = await w.follow('trouble'); has(s, /This is another frame.*Unplug this one/, 'noticed'); w.hand = 0; check(b.flash.steps.length === n, 'nothing was written to it');
  check(await w.started(b), 'and it starts again'); await w.follow('done'); check(b.flash.b.equals(stockImage({ mac: B })) || b.flash.steps.length === n, 'the right one was installed'); check(w.runs().startsWith('shoebox'), 'to the end');
};
T['something else than a PICPAK frame'] = async open => {
  const f = new Unit('02:00:00:00:00:09', stockImage(), { chip: 's3' }), w = await open([f]), s = await w.follow('trouble'); has(s, /This is not a PICPAK frame/, 'said'); check(!f.touched && f.regWrites === 0 && !f.dog.seconds, 'nothing written, no register touched'); check(await w.started(f), 'and it is not left waiting in its loader: what would help against that on our chip nobody tries on another one');
};

// ---- the copy ----
/** The disks of these tests, and of copy.test.mjs, are made up. What the page relies on is measured here in a real browser: how it writes, in its private file system, which needs no window for choosing a place; and what becomes of a file
 *  from the window for opening, with one on this disk. (The window for saving itself cannot be opened by a test. That it empties a file at once is what the rules of the browsers say.) */
T['saving: cancelled, no room, damaged, the stick comes out, the browser asks for a permission'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy, fast: 4 }), { disk } = w, { saves } = w, n = steps(w), calm = () => { for (const k of Object.keys(disk)) delete disk[k]; }, held = () => { check(!w.spoiled.length, 'no file was deleted, emptied or replaced'); same(w, n); };
  await w.follow('save'); w.saves = () => null; has(await w.follow('save', { fresh: true }), /Nothing was saved.*click the button again/, 'cancelled'); w.saves = saves;
  for (const [how, re] of [['full', /could not be saved there.*empty file “picpak-original-[^”]*”.*you can delete it.*choose another place/], ['torn', /could not be saved there.*USB stick came out/]]) { disk[how] = true; has(await w.follow(['save', 'save-self'], { fresh: true }), re, how); calm(); await w.follow('save', { other: { 'save-self': 'Choose another place' } }); held(); }
  // It is there, but this page could not read it back. As soon as that is put right it is read once more, and the same file counts
  for (const [how, re] of [['pulled', /cannot read the saved file.*not there now.*plug the stick in again.*leaves every file as it is, and deletes none.*still in this page/], ['denied', /cannot read the saved file.*browser does not let this page open it/]]) {
    disk[how] = true; const before = w.files().length; has(await w.follow('doubt'), re, how); held(); if (how === 'denied') break;
    calm(); await w.click('Save the copy once more'); has(await w.follow('save'), /does not count, but this page has left it as it is/, 'or it is given up'); check(w.files().length === before + 1, 'and it is still there');
  }
  await w.follow('sure'); check(w.path.includes('(may it read the file?)'), 'the browser was asked for the permission');
  check(whole(w, copy) >= 2 && !w.frame.touched, `${w.files().length} files, ${whole(w, copy)} of them whole, and nothing was written to the frame so far`);
};
// ---- after the start ----
T['the new Shoebox does not work: back to the original by itself, and no endless trying'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy, fast: 6, fw: { fw: '1.5.0 dead' } }); await w.follow('gave-up'); check(w.runs() === 'original', 'the frame helps itself'); const s = await w.follow('twice'); has(s, /not the first time.*Leave the frame as it is/, 'the second time'); await w.follow('bye'); check(w.runs() === 'original' && w.kept(copy), 'it works as before');
  await w.reopens(); await w.follow('restored', { other: { 'gave-up': 'Undo everything' } }); back(w.frame, copy);
};

// ---- what does not get better by trying again ----
/** Only the recommended button, until the page itself recommends to stop. -> how often it was tried */
const stops = async (w, other, re, what) => {
  has(await w.follow('trouble', { other }), re, what); await w.follow('bye', { other }); const n = w.path.filter(p => p === 'trouble').length; check(n > 1 && n < 5, `then leaving it is recommended, after ${n} times`);
  // One whose button was held only starts when its watchdog lets it. If the line is so bad that the short time could not be set, that takes 12 minutes, and the page says what helps
  if (!await w.started()) { has(await w.see(), /cannot reach your frame any more\. Perhaps the frame is still waiting for this page, and then its button does nothing\. If that is so, plug it in again/, 'not told to start'); w.frame.alone(); } check(w.runs() !== 'nothing' && !w.frame.loader, 'and the frame works: ' + w.runs());
};
T['a cable that loses something: tried again, then it ends'] = async open => { const copy = stockImage(), f = begun(copy), w = await open([f], { ...mine(copy), fast: 4 }); await w.follow('begun'); f.noise = 3; await stops(w, {}, /connection to the frame is not good.*another cable/, 'a bad line'); };

// ---- the person stops, or closes the page ----
T['the computer sleeps for a quarter of an hour, and the frame has started by itself in the meantime'] = async open => {
  const copy = stockImage(), w = await open([fresh()], { copy }); await w.follow('save'); await w.sleeps(); await sleep(1500); await w.follow('done'); check(!w.path.includes('trouble'), 'nobody blames the cable: ' + w.path.join(', '));
  const f = withShoebox(copy, { fw: '1.3.0' }), v = await open([f], mine(copy)); v.event = async s => { if (s.id !== 'need-copy') return false; v.event = null; await v.sleeps(); return false; }; const s = await v.follow('ready'); has(s, /its 3 photos are there/, 'one with Shoebox'); check(!v.path.includes('trouble'), v.path.join(', '));
};
/** The second click of a double click, on what the first one has brought under the finger. Returns the screen after that */
const second = async (w, css) => { const b = await w.page.locator(css).boundingBox(); await w.page.mouse.move(b.x + b.width / 2, b.y + b.height / 2); await w.page.mouse.down({ clickCount: 2 }); await w.page.mouse.up({ clickCount: 2 }); await sleep(500); return (await w.see()).id; };
T['a double click: the second click does not begin the installation'] = async open => {
  const w = await open([fresh()]); await w.follow('sure'); const n = steps(w); check(await second(w, '#sure .primary') === 'sure', 'nothing begins before somebody has seen what it means'); same(w, n); await w.follow('done'); check(w.runs().startsWith('shoebox'), 'a click of its own is an answer');
};

run(T, 'INSTALLER PAGE TESTS PASSED');
