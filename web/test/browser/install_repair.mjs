// SPDX-License-Identifier: MIT
// A frame that does nothing any more, and whose copy of the original software is lost: the installer page can write Shoebox once more, but not back. So it says first what goes; it starts the frame once more and asks who it is, and whatever does not add up ends
// it; and what is on the frame goes into a file before anything is written. With the real buttons and sentences, and a person who only does what is on the screen (install/world.mjs): install_repair.mjs [name...]
import { readFileSync } from 'node:fs';
import { basename } from 'node:path';
import { check } from './common.mjs';
import { SLOTS, SLOT_SIZE } from '../helpers/sim.mjs';
import { A, B, nameOf, program, restless, run, stockImage, withShoebox } from './install/world.mjs';

const T = {}, sleep = ms => new Promise(r => setTimeout(r, ms)), has = (s, re, what) => check(re.test(s.title + '. ' + s.text), `${what}: ${s.title}. ${s.text.slice(0, 260)}`), copy = stockImage();
/** What somebody clicks who has no copy and wants it all the same. Everything else is the recommended button. */
const NOTHING = { welcome: 'Repair it' }, AGREES = { ...NOTHING, without: /put Shoebox on the frame once more/i };
/** Next to the original, with a version that does not work. photos: what is left of its own */
const broken = (more = {}) => withShoebox(copy, { image: copy, fw: '1.5.0 dead', photos: 0, ...more }), beside = f => f.flash.b.subarray(SLOTS[0], SLOTS[0] + SLOT_SIZE).equals(copy.subarray(SLOTS[0], SLOTS[0] + SLOT_SIZE));
/** The file with what was on the frame before the repair */
const saved = w => w.files().filter(f => basename(f).startsWith('picpak-before-repair-020000000001-'));

T['the whole way: what is lost is said first, the frame is started and asked once more, what is on it goes into a file, and only then Shoebox is written'] = async open => {
  const f = broken(), was = Buffer.from(f.flash.b), w = await open([f], { copy, fast: 6 }), s = await w.follow('without', { other: NOTHING }); check(beside(f), 'the original is complete in the other half');
  has(s, /first you have to know what you lose:.*photos that are on the frame, and the settings of Shoebox.*cannot bring them back.*Perhaps the way back to the original software, for good.*still on the frame.*does not write there.*complete, but not whether it still works.*only your copy could bring it back/, 'what is lost');
  has(s, /goes back to its original software by itself.*look for your copy once more.*picpak-original-020000000001.*search box of Windows.*first starts the frame once more, to see whether it really does nothing.*reads your photos, what is left of Shoebox and the original software.*save all of that in a file.*Only after that Shoebox is written/, 'what helps, and what happens then'); check(s.buttons.find(b => b.first).text === 'Leave the frame as it is, and look for my copy', 'and to agree is not what is recommended'); check(!f.touched, 'nothing was written so far');
  const from = w.path.length, t = await w.follow(['save', 'ready'], { other: AGREES }); check(!f.touched && w.path.slice(from).filter(p => p === 'starts').length === 1, 'started once more, and looked at once more: ' + w.path.slice(from).join(', ')); has(t, /Before this page writes anything, this goes into a file: your photos.*what is left of Shoebox.*original software as it is now.*cannot bring it back by itself/, 'what the file is good for');
  const r = await w.follow('ready', { other: AGREES }); has(r, /Your frame is ready.*1\.5\.0 is running.*Go on looking for your copy.*picpak-original-020000000001.*And keep “picpak-before-repair-020000000001-[0-9a-f]{16}\.bin”: in it is what was on the frame before/, 'it works');
  check(saved(w).length === 1 && readFileSync(saved(w)[0]).subarray(0x50000).equals(was.subarray(0x50000)), 'what was on the frame is in that file'); check(beside(f) && w.runs().startsWith('shoebox') && !w.path.includes('installed'), 'and the original is as it was: ' + w.path.join(', '));
};
T['nobody agrees, or the copy turns up, or another file is shown instead of it: nothing is written'] = async open => {
  const f = broken(); let w = await open([f], { copy, fast: 6 }); const end = await w.follow(['bye', 'ready'], { other: NOTHING }); check(!f.touched && end.id === 'bye' && w.path.includes('without'), 'the recommended button leaves the frame as it is');
  await w.click('Begin again'); w.picks.push(w.puts('holiday.bin', Buffer.alloc(5000, 7)), w.puts('other.bin', stockImage({ mac: B }))); const wrong = async re => has(await w.follow('need-copy', { fresh: true, other: { ...NOTHING, without: 'I have found it' }, until: s => /not the right file/.test(s.title) }), re, 'a wrong file');
  await wrong(/“holiday\.bin” is not a copy of a frame/); await wrong(/belongs to another frame/); check(!f.touched, 'untouched');
  const g = broken(), v = await open([g], { copy, fast: 6 }); await v.follow('without', { other: NOTHING }); const file = v.puts(nameOf(A, copy), copy); v.picks.push(file); await v.follow('restored', { other: { without: 'I have found it' } }); check(g.flash.b.equals(copy), 'with the right one everything goes back');
};
/** It works, but this page cannot hear it: a bad cable, for as long as this says. Its owner has not noticed the light, either. */
const unheard = (w, f, long) => { w.misses = true; const { boot } = f; f.boot = function () { boot.call(this); if (this.app) this.app.lose = () => long(); }; f.boot(); };
T['a Shoebox that works, and nobody has heard or seen it so far: once more started it answers, and nothing is written over'] = async open => {
  const f = withShoebox(copy, { photos: 1 }), w = await open([f], { copy, fast: 6 }); let agreed = false; unheard(w, f, () => !agreed); const s = await w.follow(['trouble', 'ready'], { other: { ...AGREES, without: async () => { agreed = true; await w.click(AGREES.without); } }, ms: 150000 }); check(!f.touched && w.order(['starts', 'without', 'trouble']), 'it is not written over: ' + w.path.join(', '));
  has(s, /The frame does something after all.*does not write over it.*Nothing was changed on your frame/, 'said'); check(!f.touched, 'nothing was written'); const t = await w.follow('newest', { other: OWNERS }); has(t, /version 1\.5\.0/, 'and then the page sees what it is'); check(f.app.photos.length === 1 && !f.touched, 'its photo is there');
};
const OWNERS = { welcome: 'Update it' };
T['the same, and it is not heard after that either, but the person sees its light now: nothing is written over'] = async open => {
  const f = withShoebox(copy, { photos: 1 }), w = await open([f], { copy, fast: 6 }); unheard(w, f, () => true); const s = await w.follow(['trouble', 'ready'], { other: { ...AGREES, without: async () => { w.misses = false; await w.click(AGREES.without); } } });
  check(!f.touched && f.app.photos.length === 1, 'it is not written over, and its photo is there: ' + w.path.join(', ')); has(s, /The frame does something after all/, 'said');
};
T['its light flashes five times in a row after the yes: since version 1.5 a frame says so that it has crashed again and again, and that agrees with it'] = async open => {
  const f = withShoebox(copy, { image: copy, photos: 1, fw: '1.5.0' }), sick = f.app.info.build, w = await open([f], { copy, fast: 6, fw: { fw: '1.5.1' } }), { boot } = f; w.misses = true; f.boot = function () { boot.call(this); if (this.app?.info.build === sick) this.app.lose = () => true; }; f.boot();
  await w.follow('without', { other: NOTHING }); f.five = true; const s = await w.follow(['save', 'trouble', 'ready'], { other: AGREES }); check(s.id === 'save' && !f.touched, 'it goes on, and what is there goes into a file first: ' + w.path.join(', ')); f.five = false; await w.follow('ready', { other: AGREES }); check(beside(f) && f.app.info.build !== sick && saved(w).length === 1, 'done');
};
T['the original software starts after all when the frame is started once more: it is left as it is'] = async open => {
  const f = broken(), w = await open([f], { copy, fast: 6 }); await w.follow('without', { other: NOTHING }); f.after = null; const { boot } = f; f.boot = function () { if (!this.changed) { this.changed = true; this.flash.b.fill(0xFF, SLOTS[1], SLOTS[1] + 0x1000); } boot.call(this); };      // ours is gone, so the loader takes the other one
  const s = await w.follow(['trouble', 'ready'], { other: AGREES }); check(!f.touched && w.runs() === 'original', 'nothing was written: ' + w.path.join(', ')); has(s, /The frame does something after all/, 'its picture changes, and the person says so');
};
T['another frame is plugged in after the restart: nothing is written on it'] = async open => {
  const f = broken(), b = broken({ mac: B }), w = await open([f, b], { copy, fast: 6 }); w.granted.push(0, 1); await w.reopens(); check((await w.follow(['starts', 'ready'], { other: AGREES, fresh: true, until: () => w.path.includes('without') })).id === 'starts', 'it is started once more before anything is written'); f.pull(); w.hand = 1; const was = Buffer.from(b.flash.b);
  const s = await w.follow('trouble', { other: AGREES }); has(s, /This is another frame.*not the one that you began with/, 'noticed'); check(b.flash.b.equals(was) && !f.touched, 'neither of them was written to'); w.hand = 0; const r = await w.follow('ready', { other: AGREES }); check(b.flash.b.equals(was) && beside(f), 'and then the right one is repaired: ' + r.title); check(saved(w).length === 1, 'with a file of its own');
};
T['the frame is not as it was when somebody agreed: that yes is not good for it any more'] = async open => {
  const f = broken(), w = await open([f], { copy, fast: 6 }); check((await w.follow(['starts', 'ready'], { other: AGREES, fresh: true, until: () => w.path.includes('without') })).id === 'starts', 'it is started once more before anything is written'); f.flash.b[0x4F000 + 30] ^= 1;      // the note that names the copy
  const s = await w.follow('trouble', { other: AGREES }); has(s, /Something about this frame does not fit together/, 'said'); check(!f.touched, 'nothing was written');
};
for (const [what, title] of [['while everything on it is read', /^Reading the frame/], ['while Shoebox is written', /^Installing Shoebox/]]) T[`the cable comes out ${what}: plugged in again it goes on, without another yes`] = async open => {
  const f = broken(), w = await open([f], { copy, fast: 6 }); let cut = false; w.event = async s => { if (cut || !title.test(s.title)) return false; cut = true; if (/Inst/.test(s.title)) { f.flash.left = 6; f.cut = () => f.pull(); } else { await sleep(700); f.pull(); } return true; };
  await w.follow('ready', { other: AGREES }); check(cut && w.path.filter(p => p === 'without').length === 1 && w.order(['without', 'again', 'ready']), 'agreed once: ' + w.path.join(', ')); check(beside(f) && w.runs().startsWith('shoebox') && saved(w).length === 1, 'done, and one file has what was there before');
};
/** The same frame, and its own original software does nothing, either. */
const HOPELESS = Buffer.from(copy); program('PicPak', 'V9.9.0 dead', 60000, 11).copy(HOPELESS, SLOTS[0]);
for (const [what, its] of [['the original software runs then, and it is left like that', copy], ['the original software does not work, either: the next one begins anew, and does it', HOPELESS]]) T[`the page is closed in the middle of the repair, and ${what}`] = async open => {
  const f = broken({ image: its }), w = await open([f], { copy: its, fast: 6 }), was = f.flash.b.subarray(SLOTS[0], SLOTS[0] + SLOT_SIZE).toString('latin1'), same = () => f.flash.b.toString('latin1', SLOTS[0], SLOTS[0] + SLOT_SIZE) === was; let cut = false; f.flash.left = 6; f.cut = () => { cut = true; w.busy = w.reopens(); };
  await w.follow([], { other: AGREES, till: () => cut, ms: 120000 }); await w.busy; check(same() && saved(w).length === 1, 'the original is as it was, and the file is there'); f.dies(); const says = { ...AGREES, begun: 'It does nothing any more' }, s = await w.follow('begun', { other: says });
  has(s, /not finished.*original software is complete, and it is what starts on the frame.*Shoebox was just coming on this frame/, 'the next one'); if (its === copy) { has(await w.follow('trouble', { other: says }), /does something after all/, w.path.slice(-6).join(', ')); check(w.runs() === 'original', 'nothing more was written'); return; }
  await w.follow('without', { other: says }); await w.follow('ready', { other: says, ms: 150000 }); check(same() && w.runs().startsWith('shoebox') && saved(w).length === 2, 'done, and what was there before is in a file of its own: ' + w.path.slice(-14).join(', '));
};
T['the frame has started in between, and has written something, after its file was saved: that file is not enough any more, and it is read once more'] = async open => {
  const f = broken(), w = await open([f], { copy, fast: 6 }), { saves } = w; w.saves = async name => { const to = await saves.call(w, name); if (!w.once) { w.once = true; f.pull(); f.flash.b[0x9100] ^= 1; } return to; }; const s = await w.follow(['trouble', 'ready'], { other: AGREES });
  check(!f.touched && w.path.includes('again'), 'nothing was written: ' + w.path.join(', ')); has(s, /The frame has changed since the copy was made.*reads the frame once more/, 'said'); await w.follow('ready', { other: AGREES, ms: 150000 }); check(beside(f) && saved(w).length === 2 && w.path.filter(p => p === 'without').length === 1, 'and then it is done, with another file: ' + w.path.join(', '));
};
T['what is on the frame cannot be saved, or not be read: nothing is written before somebody has said yes to that, too'] = async open => {
  const f = broken(), w = await open([f], { copy, fast: 6 }), { saves } = w; check((await w.follow(['save', 'ready'], { other: AGREES })).id === 'save', 'what is there goes into a file first'); w.saves = () => null; for (let i = 0; i < 3; i++) await w.follow('save', { fresh: true, other: AGREES }); w.saves = saves; w.disk.full = true; await w.follow('save-self', { other: AGREES }); w.disk.full = false; check(!f.touched, 'cancelled, and no room: nothing was written');
  await w.click('Stop here, and let'); has(await w.follow('unsaved'), /not saved yet/, 'asked before the page is left'); await w.follow('bye', { other: { unsaved: 'Stop all the same' } }); check(!f.touched && !saved(w).some(p => readFileSync(p).length), 'left, as it was');
  // the place of one photo reads differently each time
  const g = broken(), v = await open([g], { copy, fast: 6 }); restless(g, 0x700000);
  has(await v.follow('trouble', { other: AGREES }), /connection to the frame is not good/, 'the first time'); const s = await v.follow('unread', { other: AGREES }); has(s, /cannot read what is on the frame.*did not read the same twice.*photos on the frame are gone, and nobody can bring them back.*better to stop here/, 'the second time'); check(!g.touched, 'nothing was written');
  await v.follow('bye'); check(!g.touched, 'to stop is recommended'); await v.reopens(); await v.follow('ready', { other: { ...AGREES, unread: 'Put Shoebox on the frame all the same' }, ms: 150000 }); check(v.runs().startsWith('shoebox') && beside(g) && !saved(v).length, 'or it is done without that file');
};
T['the new Shoebox does not start either: the original runs, and nobody is promised that it goes on without the copy'] = async open => {
  const f = broken(), w = await open([f], { copy, fast: 6, fw: { fw: '1.5.0 dead' } }); await w.follow('gave-up', { other: AGREES }); check(w.runs() === 'original' && beside(f), 'the original runs'); const t = await w.follow('bye'); has(t, /What starts there is its original software\. If that works, you can use the frame like that\..*needs your copy/, 'said'); check(!/where it stopped/.test(t.text), w.path.slice(-5).join(', '));
};
T['Shoebox says itself that it has crashed again and again, and the copy is lost: that agrees with what the person says'] = async open => {
  const f = withShoebox(copy, { image: copy, photos: 2 }), sick = f.app.info.build, was = Buffer.from(f.flash.b), w = await open([f], { copy, fast: 4 }); f.says = { safe_mode: true }; f.after = a => { if (a.info.build !== sick) a.info.safe_mode = false; };
  const other = { ...AGREES, ...OWNERS, trouble: s => w.click(s.buttons.some(b => /bring the original/.test(b.text)) ? 'bring the original' : s.buttons.find(b => b.first).text) };
  await w.follow('without', { other }); check(!f.touched && w.path.filter(p => p === 'trouble').length > 1, 'only after some looks that did not help: ' + w.path.join(', ')); const s = await w.follow(['save', 'ready'], { other }); check(!f.touched && s.id === 'save', 'its photos go into the file first');
  await w.follow('ready', { other }); check(beside(f) && saved(w).length === 1 && readFileSync(saved(w)[0]).subarray(0x50000).equals(was.subarray(0x50000)) && f.app.info.build !== sick, 'done: ' + w.path.slice(-12).join(', '));
};
T['what the frame says and what is in its memory do not agree, however often somebody looks, and the copy is lost: whatever the person says then, to write without it is not offered'] = async open => {
  const f = withShoebox(copy, { image: copy, photos: 2 }), w = await open([f], { copy, fast: 6 }); f.build = '0123456ab'; f.boot(); const helps = s => w.click((s.buttons.find(b => /bring the original/.test(b.text)) || s.buttons.find(b => b.first)).text);
  const s = await w.follow(['no-copy', 'without'], { other: { ...OWNERS, unclear: helps, trouble: helps }, ms: 150000 }); check(s.id === 'no-copy' && !f.touched && f.app.photos.length === 2, `${s.title}: ${w.path.join(', ')}`);
};

run(T, 'INSTALLER REPAIR PASSED');
