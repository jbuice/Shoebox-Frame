// SPDX-License-Identifier: MIT
// What only the installer may do: save the original software of a frame and check the copy, put our software and its boot chain on the frame for the first time, replace the original with an update, go back, and
// rescue a frame that does not start any more. The photo page does not contain this file (docs/DESIGN.md, rule 4). Why all this is safe: the rules at the top of flasher.js, and besides:
//  * the original program counts as proven when it is on the frame byte for byte as in the owner's checked copy. It worked before the installation, and the copy was made from it;
//  * a first installation begins only when all 16 MiB on the frame equal that copy. The receipt written then, before anything else, names the copy for good. From then on only that one can
//    replace the original with an update. For going back another complete copy of this very frame will do too, if a person agrees: the file that the receipt names may be lost;
//  * the original program on the frame is never erased before the owner's file has been checked again;
//  * more than that, nothing at all is written or erased on a frame before a full copy of it has been saved and verified, or a complete receipt on it proves a real installation, which saved one: the one gate in write();
//  * since 1.6.0 four jobs write the boot chain (the start program at 0x0 and the table at 0x8000): install and repair write Shoebox's own, going back and the rescue write the copy's, each inside zones that name it,
//    each only after the verified copy rule above, and the table sector always before the start program: ours and both factory chains share every core offset, so every completed in-between state starts. Updates never
//    touch the chain. From the first byte of the table erase to the last of the start program (36 KiB, a second or two) the frame cannot start by itself: the only such window anywhere. A frame cut there keeps both
//    complete programs; situation() knows it by its unreadable table, and repair (without the copy) or going back (with it) writes the chain first and closes the window;
//  * a job that was cut off anywhere can be repeated, or the way back begun; situation() says which, and it never takes a start record for a proof.
//
// The calls, without a page:
//   const f = await enter(port, () => new Installer(port, { manifest, files }, log), { expect });      // approach.js: the only way into its loader. If the frame says nothing and a person has just seen that its picture stands still: { expect, still: true }
//   const s = await f.situation();                                       // s.state, and s.actions: what is safe now, the recommended one first
//   const image = await f.backup(progress);                              // save it, read the file back, and give install() what was read
//   const want = await f.install(image, progress);                       // or update(progress), update(progress, image), repair(progress, { dead: true, image: await f.backup() }), restore(image, progress), rescue(image, progress, { dead: true }), clearReceipt(image)
//   await f.finish();                                                    // always, also after an error: the frame starts. If this is never reached, the watchdog of the chip lets it start, 12 minutes after the last word from here
//   const r = await comesBack(ports, { mac: f.mac, want });              // approach.js, after install and update: r.how === 'ok' means that it works
import { md5 } from './md5.js';
import { Stop, crc32 } from './protocol.js';
import { NOTE, firstSettings, lived, makeNote } from './note.js';
import { Flasher, PAGE, WAIT, mayUpdate } from './flasher.js';
import { FLASH_LIMIT, SECTOR, TABLE, TABLE_LEN, NVS, NVS_SIZE, OTADATA, PHY, CFG, CFG_SIZE, RECEIPT, SLOTS, SLOT_SIZE, PHOTOS, OUR_PROJECT, STOCK_PROJECT, NEW, PENDING, VALID, INVALID, ABORTED, LAST,
  blank, isBlank, hex, imageInfo, coreLayout, nameOf, otaRecord, otaSectors, chosen, sha256, str, view } from './stock.js';

/** So many sectors of the memory for pictures may be worn out: 256 KB of almost 13 MB. */
const WORN = 64;
const M = 1 << 20, ASK = 'Please ask for help.', failed = () => new Stop('write', 'The check after writing failed.', 'Please try again.');
/** The start programs (0 to 0x8000) with which it was seen that the original software comes back by itself when ours does not work. Since 1.6.0 a first installation writes our own start program, so this only still guards
 *  update() on a frame that keeps a factory chain (installed by 1.5.x): its way back relies on that loader. */
export const KNOWN_LOADERS = new Set(['f2d1da4ca3351d4ffb64afa8b04a263da30f67a81f0f5826bccbef03699a4c48']);

// ---- the owner's copy, and the receipt on the frame that names it ----

const notThis = (kind, why, what, more) => new Stop('copy', why, what, { kind, ...more });
/** How the file with the copy is called: whose it is, and which one, if there should be several. */
export const copyName = ({ mac, sha256 }) => `picpak-original-${mac.replace(/:/g, '')}-${sha256.slice(0, 16)}.bin`;
/** The settings of the original software (ESP-IDF "NVS", version 2): where their undamaged pages begin. */
const pages = area => Array.from({ length: area.length / SECTOR }, (_, i) => i * SECTOR).filter(p => crc32(area.subarray(p + 4, p + 28), 0xFFFFFFFF) === view(area).getUint32(p + 28, true));
/** The value of one key in them. */
export function nvsValue(area, space, key) {
  const v = view(area), all = [];
  for (const p of pages(area)) {
    for (let i = 0; i < 126;) {
      const o = p + 64 + 32 * i, e = area.subarray(o, o + 32), span = Math.max(1, e[2]), used = (area[p + 32 + (i >> 2)] >> 2 * (i & 3) & 3) === 2; i += used ? span : 1;
      if (!used || i > 126 || crc32(Uint8Array.from([...e.subarray(0, 4), ...e.subarray(8, 32)]), 0xFFFFFFFF) !== v.getUint32(o + 4, true)) continue;
      all.push({ ns: e[0], type: e[1], key: str(e.subarray(8, 24)), num: e[24], size: v.getUint16(o + 24, true), sum: v.getUint32(o + 28, true), data: area.subarray(o + 32, o + 32 * span) });
    }
  }
  const spaces = all.filter(e => e.ns === 0 && e.type === 1 && e.key === space).map(e => e.num);
  const hit = all.filter(e => spaces.includes(e.ns) && e.key === key && (e.type === 0x42 || e.type === 0x41) && e.size <= e.data.length && crc32(e.data.subarray(0, e.size), 0xFFFFFFFF) === e.sum);
  return hit.length ? hit[hit.length - 1].data.slice(0, hit[hit.length - 1].size) : null;
}
/** Is this a complete, startable copy of the original software of the frame `mac` (or of any)? Throws a Stop with the code 'copy', or returns the facts. slot: the half that the original ran from when the copy was
 *  made. It cannot say so itself, but its loader goes by these records, whatever state they have. mac: the frame that the copy names, or null: the original writes its address down only once its radio has been on, so the copy of a new
 *  frame may not have it. Then only the whole memory of a frame, or the receipt on it, says whose copy it is. loader, table: the sha256 of the copy's start program region (0 to 0x8000) and the parsed rows of its table,
 *  for the receipt. kind: 'damaged' = not such a copy; 'other-frame' (from); 'other-copy' and 'changed' come from the methods below. */
export async function verifyCopy(image, mac) {
  const no = t => { throw notThis('damaged', `This file is not a complete copy of a frame's original software (${t}).`, 'Please choose another file.'); };
  if (image.length !== FLASH_LIMIT) no('wrong size');
  if (!await imageInfo(image.subarray(0, TABLE))) no('the start program is damaged');
  const rows = coreLayout(image.subarray(TABLE, TABLE + TABLE_LEN)); if (!rows) no('unknown or damaged layout');
  const nvs = image.subarray(NVS, NVS + NVS_SIZE), own = nvsValue(nvs, 'phy', 'cal_mac'), from = own?.length === 6 ? hex(own).toUpperCase().match(/../g).join(':') : null; if (!pages(nvs).length && !isBlank(nvs)) no('its settings are damaged');
  if (mac && from && from !== mac) throw notThis('other-frame', `This copy belongs to another frame (${from}), not to this one (${mac}).`, 'Please choose the copy of this frame.', { from });
  if (!isBlank(image.subarray(CFG, SLOTS[0])) || SLOTS.some(o => nameOf(image.subarray(o, o + 128)) === OUR_PROJECT)) no('it was made when Shoebox was on the frame already, or when its installation had begun');
  const area = image.subarray(OTADATA, OTADATA + 2 * SECTOR), first = chosen(area)?.slot ?? 0; if (otaSectors(area).some(r => r.kind === 'record' && [NEW, PENDING].includes(r.state))) no('it was made in the middle of an update of the original software');
  for (const slot of [first, 1 - first]) { const app = await imageInfo(image.subarray(SLOTS[slot], SLOTS[slot] + SLOT_SIZE)); if (app?.project === STOCK_PROJECT) return { mac: from, sha256: await sha256(image), slot, size: app.size, version: app.version, loader: await sha256(image.subarray(0, TABLE)), table: rows }; if (app) break; }
  no('the original program is missing or damaged');
}
/** The receipt: a note on the frame itself that says which copy was saved and checked before the installation. Written once, before anything else, and never replaced. Since 1.6.0 it also records the chain that the frame
 *  came with: loader (sha256 of the copy's 0 to 0x8000) and table (the parsed rows, about 200 characters — the whole JSON stays well under the 1000-byte cap below). Old receipts without these fields stay valid. */
export function makeReceipt(r) {
  const s = blank(SECTOR), t = new TextEncoder().encode(JSON.stringify(r)); if (t.length > 1000) throw new Error('receipt too long');
  s.set([0x50, 0x50, 0x52, 0x31]); view(s).setUint32(4, t.length, true); view(s).setUint32(8, crc32(t), true); s.set(t, 12); return s;
}
/** -> the receipt; null: there is no complete one; {}: a complete one that this version does not understand. No copy fits that one, and it stays. */
export function readReceipt(s) {
  const v = view(s), n = v.getUint32(4, true); if (str(s.subarray(0, 4)) !== 'PPR1' || !n || n > 1000 || crc32(s.subarray(12, 12 + n)) !== v.getUint32(8, true)) return null;
  try { const r = JSON.parse(new TextDecoder().decode(s.subarray(12, 12 + n))); return /^[0-9a-f]{64}$/.test(r.sha256) && /^([0-9A-F]{2}:){5}[0-9A-F]{2}$/.test(r.mac) ? r : {}; } catch { return {}; }
}

/** Is the version a newer than b? */
const newer = (a, b) => { const [x, y] = [a, b].map(v => v.split(/[.+-]/, 3).map(Number)), k = x.findIndex((n, i) => n !== y[i]); return k >= 0 && x[k] > y[k]; };

export class Installer extends Flasher {
  /** The rule of this file (the 1.6.2 review, H1/H4): NOTHING on a frame is written or erased — no note removal, no record fix-up, nothing — before a full copy of the frame has been saved and verified, or a complete
   *  receipt on the frame names this very frame: the proof of a real Shoebox installation, before which exactly such a copy was saved, so that a job that was cut off may be resumed. `insured` is set only where the copy
   *  was seen: _matches (byte for byte the frame, or named by the receipt), _belongs (a verified complete copy of this frame; `vouched` is the owner's word for a frame that cannot say), the repair's own comparison, and
   *  insure() below. Every write and every erase of this class goes through write(), so this is the one gate; whatever state slips past every other check stops here, with nothing changed. */
  insured = false;
  async write(offset, data, progress) {
    if (!this.insured) {
      if (this.receipt === undefined) await this.paper();
      if (this.receipt?.mac !== this.mac) throw new Stop('no-backup', 'Nothing was changed on this frame: there is no checked copy of it yet, and no complete note of an earlier installation on it.', 'Begin again from the start: this page then saves the copy first.');
      this.insured = true;
    }
    return super.write(offset, data, progress);
  }
  /** The page says that the copy with this content is in a file, and was read back from it. If it is byte for byte what this session's backup() returned, nothing has to be read again; any other image is compared with the
   *  frame in full. */
  async insure(image, progress = () => {}) {
    if (this.insured || !image) return;
    if (await sha256(image) !== this.backedUp && !await this.equals(image, [], progress)) throw notThis('changed', 'The frame is not as it was when this copy was made.', 'Save a new copy of what is on it now, then go on with that one.', { first: 'backup' });
    this.insured = true;
  }

  // ---- what is on the frame. Reads only ----

  /** The receipt. A complete one must never be taken for the rest of one, so it gets three chances to prove itself. */
  async paper() { for (let i = 0; i < 3; i++) { const s = await this.read(RECEIPT, SECTOR); this.receipt = readReceipt(s); this.receiptDamaged = !this.receipt && !isBlank(s); if (this.receipt) return; } }
  /** Where does the frame stand, and what is safe now? -> { state, actions: the names of the methods that are safe, the recommended one first, and 'start' = finish(); and facts, see the end }
   *  tried: a person has seen that the frame was started, and that it does nothing. Then the rescue is safe too, whatever is on it, unless a program has just said that it works.
   *  Every state that a job can leave when it is cut off anywhere has actions that lead to a frame that works.
   *  Only 'shoebox' with nothing missing is known at once: there the program has just spoken, and everything that has to be there was found. Whatever else comes out also follows from something that is not there. So it is looked at
   *  twice, and if the two do not agree it is 'unclear': then the frame starts, and somebody looks again. Nothing that takes anything away is recommended before that. */
  situation({ tried = false } = {}) { return this._job(async () => {
    const sure = s => s.state === 'shoebox' && !s.refused && s.loader.known && ['shoebox', 'original'].includes(s.other), was = await this._look(tried); if (sure(was)) return was;
    await this.anew(); const is = await this._look(tried); if (sure(is) || JSON.stringify(is) === JSON.stringify(was)) return is;
    return { ...is, loader: was.loader.known ? was.loader : is.loader, state: 'unclear', fixable: false, actions: ['start', ...(tried ? ['rescue'] : [was, is].some(s => s.actions.includes('restore')) ? ['restore'] : [])] };
  }); }
  async _look(tried) {
    // The start program comes first in every look. If it was known before and is not any more, nothing that is read just now means anything: no job has written it between two looks. known: it has been seen to bring the
    // original back by itself when ours does not work — the factory one of the test frame, or our own
    let sum; const mine = (await this.fresh()).loaderSha, known = await this.find(async () => { sum = await sha256(await this.read(0, TABLE)); return KNOWN_LOADERS.has(sum) || sum === mine; });
    const facts = { mac: this.mac, loader: { known, sha256: sum }, boots: false, receipt: null, receiptDamaged: false, fixable: false, running: null, refused: null, newest: false, other: null, beside: null, photoPage: false }, is = (state, actions, more) => ({ state, actions, ...facts, ...more });
    // A half that is complete is not a frame that starts: only an understood table and a startable program at 0 are. A cut inside the chain writes takes exactly that away, and every screen that says what starts has to go by this
    facts.boots = !await this.broken();
    await this.paper(); const { receipt, receiptDamaged } = this, area = await this.records(), cfg = await this.read(CFG, CFG_SIZE), half = [await this.holds(0), await this.holds(1)]; Object.assign(facts, { receipt, receiptDamaged });
    // A table that is not understood no longer ends the look by itself: the receipt, the settings, the records and both halves are at fixed places, and a frame that was cut off inside the chain writes is exactly one whose
    // table cannot be read. Whatever is found leads below to actions that end in a frame that starts: repair without the copy, going back or the rescue with it. But every cut-off job leaves something of ours behind
    // (install and going back keep the receipt until the very end, the repair writes its note first): an alien table and NOTHING of ours is no interrupted installation. Such a frame is left alone (fail closed): its
    // memory is divided in a way never seen, nothing here knows where it may write, and nothing was written or saved. With an original of its own that is 'unsupported'; with nothing recognizable at all, 'unknown'.
    // Nonblank bytes where OUR receipt or OUR settings would sit are no evidence of a prior job on such a frame: a layout never seen may keep its own data in those very sectors (the 1.6.2 review: a
    // factory-data partition at the receipt address; the 1.6.3 review: one in the settings space). Only a COMPLETE receipt that names this frame counts, and every cut-off job but the very first
    // receipt write leaves one — that first write only happens under a layout that is understood
    if (!this.layout && receipt?.mac !== this.mac && !half.includes('shoebox')) return is(half.includes('original') ? 'unsupported' : 'unknown', []);
    const r = this.running; let now; if (r) try { now = await this.proven(); } catch (e) { if (!['silent', 'unclear'].includes(e.code)) throw e; }
    // On a frame that nobody has touched the original does what it wants with its other half. Everywhere else it counts what is complete
    const touched = receipt || receiptDamaged || !isBlank(cfg) || half.includes('shoebox'), first = chosen(area)?.slot ?? 0, slot = now ? now.slot : touched || half[first] !== 'original' ? (await this.starts())?.slot : first;
    // A program has just spoken, and what is in the memory does not agree with that: nobody knows which of the two is right. In its safe mode, or on trial, it does not say that it works
    if (r && !now && ((r.confirmed && !r.safe) || slot !== r.slot || !await this.fits())) return is('unclear', ['start', ...(tried ? ['rescue'] : half.includes('original') ? ['restore'] : [])], { running: r });
    const next = !now && await this.beside(half), again = !!next; facts.beside = next ? next.at : null; const rest = (state, actions) => is(state, [...(tried ? [...actions.filter(a => !['start', 'rescue'].includes(a)), 'rescue'] : actions), ...(again && (tried || state !== 'silent') ? ['repair'] : [])]); if (slot === undefined) return rest('dead', ['rescue']);
    const other = facts.other = half[1 - slot], given = otaSectors(area).some(r => r.kind === 'record' && r.slot !== slot && [PENDING, INVALID, ABORTED].includes(r.state));
    if (now) {
      facts.running = r; const { build, version } = await this.fresh(), newest = facts.newest = r.build === build || newer(r.version, version); try { mayUpdate(r); await this.carry(r); } catch (e) { if (!['store', 'settings'].includes(e.code)) throw e; facts.refused = { code: e.code, why: e.why, what: e.what }; }
      const ready = !facts.refused; facts.photoPage = ready && other === 'shoebox';
      if (receipt && r.lost && !await this.listed()) return is('going-back', ['restore', 'start']);
      return is('shoebox', ready ? newest ? ['start', 'update', 'restore'] : ['update', 'restore'] : ['start', 'restore']);
    }
    if (half[slot] === 'shoebox') return rest('silent', ['start', 'rescue']);
    if (half[slot] !== 'original') return rest('unknown', other === 'original' ? ['restore'] : []);
    if (!touched) return rest('original', ['backup', 'install']);
    if (!receipt) {
      // The writing of the receipt was cut off, the very first thing an installation does; or its erasing, the very last one of going back. Then nothing else of ours is there
      facts.fixable = receiptDamaged && isBlank(cfg) && other !== 'shoebox' && (!!await this.program(1 - slot) || await this.sum(SLOTS[1 - slot], SLOT_SIZE) === md5(blank(SLOT_SIZE)));
      return rest('damaged-note', facts.fixable ? ['clearReceipt'] : ['restore']);
    }
    // Going back writes over our list of photos first, and takes our settings away last. As long as the list is there it has not been begun: then ours is damaged, or was just being written once more
    return lived(cfg) && !await this.listed() ? rest('going-back', ['restore', 'install']) : other === 'shoebox' && given && await this.program(1 - slot) ? rest('gave-up', ['restore', 'install']) : rest('begun', ['install', 'restore']);
  }
  /** Is there anything left of a list of our photos? Going back overwrites it first. By the rule of the frame (was_complete in fw/main/store_core.c): one whose first word has up to two wrong bits is one, too. An erase that was cut off leaves that. */
  async listed() {
    const b = await this.read(PHOTOS, 16 * SECTOR), near = (x, k = 0) => { for (; x; x &= x - 1) k++; return k < 3; };
    for (let o = 0; o < b.length; o += SECTOR) if (str(b.subarray(o, o + 3)) === 'PPI' || [0x33495050, 0x34495050].some(m => near(view(b).getUint32(o, true) ^ m))) return true;
    return false;
  }

  /** All 16 MiB. A memory chip that does not answer for a moment reads as blank, without any error, and the sum of the chip is wrong in the same way. This copy is the only one that the owner will ever have: so in the end everything
   *  is compared once more, minutes after it was read. The caller saves it, and reads the file back. */
  backup(progress = () => {}) { return this._job(async () => {
    const out = blank(FLASH_LIMIT), empty = md5(blank(M)); let top = 0; const shown = to => progress(top = Math.max(top, 0.88 * to / FLASH_LIMIT), 'read');       // what arrives damaged is read again, and nobody has to see that
    for (let o = 0; o < FLASH_LIMIT; o += M) { if (await this.sum(o, M) !== empty) out.set(await this.read(o, M, p => shown(o + p * M)), o); shown(o + M); }
    for (let o = 0; o < FLASH_LIMIT; o += M) {
      const part = out.subarray(o, o + M); let good = await this.like(o, part);
      if (!good && isBlank(part)) { part.set(await this.read(o, M)); good = !isBlank(part) && await this.like(o, part); }      // only "blank" was believed after one answer. There is something after all
      if (!good) throw new Stop('cable', 'The memory of the frame did not read the same twice.', 'Please start again.'); progress(0.88 + 0.12 * (o + M) / FLASH_LIMIT, 'check');
    }
    this.backedUp = await sha256(out); return out;      // so insure() knows this session's own backup again without reading the frame once more
  }); }
  /** Is everything on the frame as in the image, except in the sectors named (in their order)? */
  async equals(image, except = [], progress = () => {}) {
    for (let o = 0; o < FLASH_LIMIT; o += M) { if (!await this.alike(image, o, o + M, except)) return false; progress((o + M) / FLASH_LIMIT, 'compare'); }
    return true;
  }
  /** The same for a part of it. */
  async alike(image, from, to, except) { for (const c of [...except.filter(e => e >= from && e < to), to]) { if (c > from && !await this.like(from, image.subarray(from, c))) return false; from = c + SECTOR; } return true; }
  /** (slot, size) -> does this half begin with the original program of the copy, byte for byte? */
  same(image, copy) { return (slot, size = copy.size) => this.like(SLOTS[slot], image.subarray(SLOTS[copy.slot], SLOTS[copy.slot] + size)); }
  /** The receipt is complete: only the copy that it names counts. */
  names(copy) { if (this.receipt.mac !== this.mac || this.receipt.sha256 !== copy.sha256) throw notThis('other-copy', 'This is not the copy that was saved before Shoebox was installed on this frame.', this.receipt.sha256 ? `Please choose that one: ${copyName(this.receipt)}` : ASK); }
  /** A start program that nobody has tried yet, before an update next to it: should the new version not keep itself, the way back hangs on that loader, and the person has to know. The factory one of the test frame and our
   *  own have been tried. A first installation and the repair do not ask: they replace the chain with ours. */
  async tried(agreed) { let s; const mine = (await this.fresh()).loaderSha; if (!agreed && !await this.find(async () => { s = await sha256(await this.read(0, TABLE)); return KNOWN_LOADERS.has(s) || s === mine; })) throw new Stop('loader', 'This frame has a start program that nobody has tried with Shoebox yet. Should Shoebox not work on it, the original software may not come back by itself; you would have to bring it back with your copy.', 'Go on only if you are ready for that.', { sha256: s }); }

  /** Is this the copy of the original software of this very frame? Replacing the original with an update, going back and the rescue begin with this, and the page can ask it before a person decides. -> { mac, sha256, version }
   *  The receipt names the copy. Without one the copy has to name this frame, and the original on the frame has to be the same as in it. If it does not name any, all of the memory has to be the same: many frames have the same
   *  original program. vouched: a person says that it is the right one, although nothing of this does.
   *  back: it is only for going back or for the rescue. Then a copy of this very frame will do that the receipt does not name, one from before the last installation: it has to name this frame itself, and a person has to agree.
   *  Otherwise somebody who has lost the named file could not go back with a good one in their hand. The error is 'vouch' then, too, and `named` is the file that the receipt names. */
  belongs(image, { vouched = false, back = false } = {}) { return this._job(() => this._belongs(image, vouched, back)); }
  async _belongs(image, vouched, back) {
    const copy = await verifyCopy(image, this.mac); await this.find(async () => { await this.paper(); return this.receipt; }); const { receipt } = this;
    if (receipt && back && receipt.mac === this.mac && copy.mac === this.mac && receipt.sha256 !== copy.sha256) {
      if (!vouched) throw new Stop('vouch', `This is a complete copy of this very frame, but not the one that was saved last: the note on the frame names ${copyName(receipt)}.`, 'Choose that one if you have it. If it is gone, this one will do for going back: the frame will be as on the day when this copy was made.', { named: copyName(receipt) });
    } else if (receipt) this.names(copy);
    else if (!vouched && !await (copy.mac ? this.same(image, copy)(copy.slot, SLOT_SIZE) : this.equals(image, [RECEIPT])))
      throw new Stop('vouch', `No note on the frame says any more which copy belongs to it, and ${copy.mac ? 'its original software is not the same as in this one' : 'this copy does not say itself which frame it was made from'}.`, 'Go on only if you are sure that this copy was made from this very frame before Shoebox was installed on it.');
    this.insured = true; return { ...copy, mac: this.mac };
  }
  /** Is this the copy with which Shoebox may be installed now? Either every single byte is as on the frame, or an installation was begun before, its receipt names exactly this copy, and the original program is still there.
   *  -> { mac, sha256, version, at: the half that has it. When going back was cut off that need not be the one in the copy } */
  matches(image, progress = () => {}) { return this._job(() => this._matches(image, progress)); }
  async _matches(image, progress) {
    if (this.running) throw new Stop('not-now', 'Shoebox is on this frame already.', 'Please use the update.');
    const copy = await verifyCopy(image, this.mac); await this.paper();
    if (this.receipt) {
      this.names(copy); for (const at of [copy.slot, 1 - copy.slot]) if (await this.same(image, copy)(at, SLOT_SIZE)) { this.insured = true; return { ...copy, mac: this.mac, at }; }
      throw notThis('changed', 'The original software on the frame is not the one in this copy any more.', 'Go back to the original software with this copy first, then install.', { first: 'restore' });
    // A receipt that was cut off while it was written: nothing else can have been changed yet, and that is checked
    } else if (!await this.equals(image, this.receiptDamaged ? [RECEIPT] : [], progress))
      throw notThis('changed', copy.mac ? 'The frame is not as it was when this copy was made.' : 'This copy is not the same as the memory of the frame, and it does not say itself which frame it was made from.',
        this.receiptDamaged ? 'Remove the damaged note from the frame, then save a new copy.' : 'Save a new copy of this frame now, then install with that one.', { first: this.receiptDamaged ? 'clearReceipt' : 'backup' });
    this.insured = true; return { ...copy, mac: this.mac, at: copy.slot };
  }

  // ---- installing and updating ----

  /** The panel is held before anything is written (flasher.js). On a frame whose table could not be read _enter has not done that, because only what situation() finds shows that it is a PICPAK at all. So every job of this
   *  file makes sure of it right before its first write. Where it was done already this costs nothing. */
  async quietly() { if (!this.calm) await this._quiet(); }
  /** Is the boot chain of the frame broken: no understood table, or no startable program at 0? Only a cut inside the chain writes leaves that, and then the chain goes first, so that the frame can start again as early
   *  as possible. */
  async broken() { return !await this.find(async () => coreLayout(await this.read(TABLE, TABLE_LEN)) && await imageInfo(await this.read(0, TABLE))); }
  /** Shoebox's own boot chain onto the frame, from the package (checked in fresh()): the table sector first, then the start program, each read back. From the first byte of the table erase to the last of the start program
   *  the frame cannot start by itself — the only such window anywhere, 36 KiB (a second or two); the way out of a cut here is the chip's ROM download mode (hold the button while plugging in) and this page, whose repair and
   *  rescue see the unreadable table and write the chain first. The order is what keeps the window this small: the factory start program with our table starts fine (both are ESP-IDF v5.5 loaders, every core offset is the
   *  same), ours with our table of course, so every completed in-between state starts. And write() skips byte for byte what is there already, so a repeated install opens the window only when the chain really differs. */
  async chain(ours, progress = () => {}) {
    if (!ours.loader || !ours.table) throw new Error('Internal safety check: the package has no boot chain.');
    progress(0, 'chain');      // before the first erase: from this word on the page knows that a cut leaves a frame that cannot start
    this.zones = [[TABLE, SECTOR], [0, TABLE]];
    await this.write(TABLE, ours.table, p => progress(p * 0.2, 'chain')); if (!await this.like(TABLE, ours.table)) throw failed();
    await this.write(0, ours.loader, p => progress(0.2 + p * 0.8, 'chain')); if (!await this.like(0, ours.loader)) throw failed();
    this.layout = coreLayout(ours.table.subarray(0, TABLE_LEN));
  }

  /** First installation. image: the saved copy, read back from where it was saved. Since 1.6.0 the whole boot chain becomes ours too; the original program stays in its half, and starts again by itself if ours does not
   *  prove itself — under our chain exactly as under the factory one, the start records work the same. Afterwards: finish(). -> { slot, build }: what has to be running then */
  install(image, progress = () => {}) { return this._job(async () => {
    const ours = await this.fresh(); if (!ours.loader || !ours.table) throw new Error('Internal safety check: the package has no boot chain.');      // before anything is written: a 1.6.0 installation without its chain must not begin
    const copy = await this._matches(image, (p, what) => progress(p * 0.42, what)); this._reads(progress, 0.42); await this.quietly();
    if (!this.receipt) {
      // The receipt now also keeps what the chain was: the sha256 of the copy's start program and the rows of its table, beside the version. Old receipts without these fields stay valid (readReceipt)
      this.zones = [[RECEIPT, SECTOR]]; await this.write(RECEIPT, makeReceipt({ mac: this.mac, sha256: copy.sha256, size: FLASH_LIMIT, original: copy.version, loader: copy.loader, table: copy.table, installed: ours.version, at: Math.floor(Date.now() / 1000) }));
      await this.paper(); if (this.receipt?.sha256 !== copy.sha256) throw failed();
    }
    return this._first(copy.at, this.birth(ours), ours, progress);
  }); }
  /** The parts of the bar are as long as they take on a frame: comparing 60 s, reading the original program 70 s, writing 7 s. From here to 0.93 it is the reading, and it never goes back. */
  _reads(progress, from) { let top = from; this.reading = p => progress(top = Math.max(top, from + p * (0.93 - from)), 'compare'); }
  /** The note for a frame that has never had ours, or that begins anew. */
  birth(ours) { return makeNote({ kind: 1, mac: this.mac, build: ours.build, gen: 1 }); }
  /** at: the half with the original, which stays. Ours goes into the other one, as on a frame that has never had it, and the boot chain becomes ours.
   *  The order: records first, while the chain that reads them is intact; then our app, complete; then the chain; the record that starts ours comes last. So up to the chain the frame starts the original exactly as before,
   *  wherever a cut falls, and after it too: the chain writes keep every in-between state startable (see chain). */
  async _first(at, note, ours, progress) {
    // A cut inside an earlier chain write leaves a frame that cannot start: then the chain goes first here, and the frame is startable again before anything else is touched. Everything after that writes only what still differs
    if (await this.broken()) await this.chain(ours);
    // The factory half's record is made orderly EARLY, while the chain that will read it on a cut is still whole (it may blank the other half's first sector: that half is still factory spare, which the copy holds)
    const now = await this.settle(at), list = [PHOTOS, 16 * SECTOR];
    // A list of ours from before goes. If it is whole, its photos would be back; if a part of it is missing, the new version would call it lost and never keep itself. Without one the photos of the original stay as they are until ours has proven itself.
    // The settings go before it: settings that have been in use and no list any more, that is what a way back leaves (see _look), and this is none. But it is looked for before that: what is written next shows that the chip has answered
    this.allow(now, [CFG, CFG_SIZE], list); const had = await this.find(() => this.listed()); await this.write(CFG, firstSettings()); if (had) await this.write(PHOTOS, blank(list[1]));
    // Our app, complete, note first and the whole program after it, first sector included, read back as one piece. This deliberately differs from load()'s dance (record, then body, record pointed, first sector last):
    // that dance is for a chain that may start this half at any moment. Here no record points at this half until the very end, so "a record never points at a half-written program" holds even more strongly: the record
    // that will point at it is written only after the app is complete AND the chain is ours
    const slot = 1 - now.slot, home = SLOTS[slot]; this.allow(now);
    await this.write(home + NOTE, note); await this.write(home, ours.app, p => progress(0.93 + p * 0.04, 'write'));
    if (!await this.like(home, ours.app) || !await this.like(home + NOTE, note)) throw failed();
    await this.chain(ours, (p, what) => progress(0.97 + p * 0.02, what));
    // Only now the flip: the loader tries ours once, and the original stays behind it, exactly as before 1.6.0
    this.allow(now); const next = await this.point(now, NEW);
    if (next.slot !== slot || !await this.like(home, ours.app.subarray(0, SECTOR)) || !await this.like(home + NOTE, note)) throw failed();
    progress(1, 'check'); return { slot, build: ours.build };
  }
  /** Shoebox once more, when it does not start any more, or when an installation was cut off, and the copy cannot be found. Nothing here needs a copy: the original in the other half is not written to, and it starts whenever ours cannot,
   *  also if the power fails in between. Only into a half that is ours by its own description, and only next to a complete original. Our photos are gone afterwards, as after a first installation; and should the original have to start,
   *  it finds what is left of them where its own were. dead: a person has seen that the frame does nothing; needed where the loader would still start ours. image: what was on the frame when all of it was read and saved, right before: then
   *  nothing goes that is not in that file. -> as install() */
  repair(progress = () => {}, { dead = false, image } = {}) { return this._job(async () => {
    const ours = await this.fresh(); if (!ours.loader || !ours.table) throw new Error('Internal safety check: the package has no boot chain.');
    if (this.running && !this.running.safe) throw new Stop('not-now', 'Shoebox runs on this frame, and it has just answered.', 'Please use the update.');
    if (image) { if (!await this.equals(image, [], (p, what) => progress(p * 0.42, what))) throw notThis('changed', 'The frame is not as it was when this copy was made.', 'Save a new copy of what is on it now, then go on with that one.', { first: 'backup' }); this.insured = true; }
    this._reads(progress, image ? 0.42 : 0); const beside = await this.find(() => this.beside()); if (!beside) throw new Stop('no-repair', 'Shoebox can only be written once more into its own half of the memory, and only next to the complete original software. This frame does not have both.', `With your copy ${PAGE}.`);
    // That ours does not start is no proof either, before it has been seen twice
    if (dead !== true && await this.find(async () => (await this.starts())?.slot !== beside.at)) throw new Stop('silent', 'This is only for a frame that does not start any more.', WAIT);
    await this.quietly();
    // Repair is "Shoebox once more", and 1.6.0's Shoebox includes its chain: a frame repaired here gets ours, also one installed by 1.5.x — intended, only what differs is written. If the chain is broken (a cut inside the
    // chain writes — the brief's "rescue from ROM mode when nothing answers"), it goes FIRST and closes the window; otherwise it follows the app, inside _first
    if (await this.broken()) await this.chain(ours);
    const note = this.birth(ours), last = SLOTS[1 - beside.at] + NOTE;
    // First of all the note: from then on it says whose half that is, wherever the power fails. Versions before 1.4 have none
    this.zones = [[last, SECTOR]]; await this.write(last, note); return this._first(beside.at, note, ours, progress);
  }); }
  /** Is one half ours by its own description, and a complete original in the other one? -> { at: where the original is }, or undefined */
  async beside(half) { half ??= [await this.holds(0), await this.holds(1)]; for (const at of [0, 1]) if (half[at] === 'original' && half[1 - at] === 'shoebox' && (await this.program(at))?.project === STOCK_PROJECT) return { at }; }
  /** As in class Flasher. Where the other half does not hold a program of ours, it still has the original, or what is left of something: then the owner's copy is needed, and it has to be the one that the
   *  receipt on the frame names. From then on it is the only one there is. */
  update(progress = () => {}, image, { loader = false } = {}) { return this._job(async () => { await this.tried(loader); return this._update(progress, image); }); }
  async spare(slot, image) {
    if (!image || await this.holds(slot) === 'shoebox') return super.spare(slot);
    // Without a complete note this cannot be done at all, whoever answers for the copy: to ask for that here would only be asked again after each yes
    await this._belongs(image, true); if (!this.receipt) throw new Stop('note', 'The note on the frame that names your copy is damaged or missing.', 'Go back to the original software first, then install Shoebox again.');
  }

  // ---- going back ----

  /** Everything back to the saved copy, byte for byte, since 1.6.0 the boot chain included (a first installation replaces it). There is one exception, for a memory with worn-out places: see spread(). -> { worn, left }: the sectors for the pictures of the original that do not take what the copy has there, and
   *  those of ours that cannot be erased. The original needs none of them to start, and nobody has to agree: before the writing nobody can know it, and nothing gets better by stopping.
   *  A program that is proven starts at every moment: ours, if it has just said that it works, or the original, wherever it is on the frame byte for byte. If a way back was begun with
   *  another copy, that one's original does until then. vouched: see belongs(). worn: what this frame did not take a moment ago (this.worn, also after an error), if it may be that everything was done then, and only the last word was missing */
  restore(image, progress = () => {}, { vouched = false, worn = [] } = {}) { return this._job(() => this._back(image, progress, vouched, false, worn)); }
  /** The same for a frame on which nothing is proven: it does not start any more, or what starts does nothing, also if that is the original. dead: a person has seen that. Its photos go by it, as in going back, and it can be repeated until it is
   *  through: the loader in the chip cannot be changed. What may still work is kept until the original can start: a program of ours that has said anything at all. If none has, the original goes first where no
   *  complete program is, and if both halves have one, over the one that the loader starts: just that one has been seen not to work. */
  rescue(image, progress = () => {}, { dead = false, vouched = false } = {}) { return this._job(() => { if (dead !== true) throw new Stop('silent', 'This is only for a frame that does not start any more.', WAIT); return this._back(image, progress, vouched, true, []); }); }

  /** write(), where it may be that the memory does not take it. -> has it? */
  async takes(at, data, progress) { try { await this.write(at, data, progress); return true; } catch (e) { if (e.code !== 'write') throw e; return false; } }
  /** write() for what the original can start without. If it is not right afterwards, all of it is written once more; then sector by sector, and one that is still wrong after that is noted in `odd`, and the work goes on: a place of 4 KB that is worn
   *  out must not keep the original from coming back. More than WORN of them are no wear, but a memory that takes nothing. That a sector is blank is only believed if the memory has just answered, as in write(). */
  async spread(at, data, odd, progress) {
    if (await this.takes(at, data, progress) || await this.takes(at, data)) return;
    for (let o = at; o < at + data.length; o += SECTOR) {
      const part = data.subarray(o - at, o - at + SECTOR); if ((!isBlank(part) || await this.answers()) && await this.sum(o, SECTOR) === md5(part)) continue;
      if (!await this.takes(o, part) && odd.push(o) > WORN) throw failed();
    }
  }
  /** What was noted gets one more chance. A chip that does not answer at all for a while is not worn out: so it has to answer in between. */
  async again(image, odd) { if (odd.length && !await this.answers()) throw failed(); for (const o of odd.splice(0)) if (!await this.takes(o, image.subarray(o, o + SECTOR))) odd.push(o); }
  async _back(image, progress, vouched, dead, before) {
    const untouched = !dead && (await this._look()).state === 'original', copy = await this._belongs(image, vouched || untouched, true), home = copy.slot, same = this.same(image, copy), part = (o, n) => image.subarray(o, o + n), app = part(SLOTS[home], SLOT_SIZE), there = await same(home) ? home : await same(1 - home) ? 1 - home : undefined;
    if (untouched) { if (await this.equals(image, before)) { progress(1, 'check'); return { worn: before, left: [] }; } if (!vouched) throw new Stop('not-now', 'This frame has its original software already, and it has changed since this copy was made.', 'Nothing has to be taken back.'); }
    const r = this.running; let now, keep; if (r) try { now = await this.proven(); keep = now.slot; } catch (e) { if (there === undefined && !dead) throw e; }
    if ((keep ??= there) === undefined) {
      const alive = (await this.starts())?.slot;
      if (!dead && this.whole[alive]?.project === STOCK_PROJECT) {
        // Another version of the original runs. Either it has updated itself, and nothing has to be taken back. Or a way back was begun, perhaps with another copy: our settings go last, and they are still there. Then that one stays
        // until the one of this copy can start
        if (!lived(await this.read(CFG, CFG_SIZE))) throw new Stop('not-now', 'This frame runs another version of its original software than the one in this copy: it has updated itself since.', `Nothing has to be taken back. If you want to install Shoebox again: ${ASK.toLowerCase()}`);
        keep = alive;
      } else {
        if (!dead) throw new Stop('silent', 'Nobody can say whether the program on this frame works: it has not said so itself.', WAIT);
        let first = alive ?? home; for (const slot of [1 - home, home]) if (!await this.find(() => this.program(slot))) first = slot; keep = await this.fits() ? r.slot : 1 - first;
      }
    }
    const rest = [[NVS, NVS_SIZE], [PHY, SLOTS[0] - PHY], [PHOTOS, FLASH_LIMIT - PHOTOS]], total = FLASH_LIMIT - NVS + SLOT_SIZE, worn = this.worn = [], left = []; let done = 0;
    const shown = n => p => progress(0.88 * Math.min(1, (done + p * n) / total), 'write'), put = async (o, data) => { await this.write(o, data, shown(data.length)); done += data.length; };
    const move = async () => { this.allow(now, ...rest); now = await this.load(now, app, VALID, shown(SLOT_SIZE)); this.allow(now, ...rest); done += SLOT_SIZE; };
    // The copy's whole boot chain comes back too, byte for byte, the table sector first, then the start program: every completed in-between state starts, ours and the factory chains share every core offset. Where the
    // chain never left (a frame installed by 1.5.x, or an untouched one) nothing below NVS is written — and nothing is announced. Where it differs the page hears 'chain' before the first erase, exactly as in chain():
    // from that word on it knows that a cut leaves a frame that cannot start, and its screens ask for the held button. No spread(): a chain that cannot be written is a frame that cannot start, not wear
    const back = async () => {
      if (await this.like(TABLE, part(TABLE, SECTOR)) && await this.like(0, part(0, TABLE))) { this.layout = coreLayout(image.subarray(TABLE, TABLE + TABLE_LEN)); return; }
      progress(0.88 * Math.min(1, done / total), 'chain'); this.zones = [[TABLE, SECTOR], [0, TABLE]];
      await this.write(TABLE, part(TABLE, SECTOR)); await this.write(0, part(0, TABLE)); this.layout = coreLayout(image.subarray(TABLE, TABLE + TABLE_LEN));
    };
    await this.quietly();
    // If the chain is broken (a cut inside the chain writes), the copy's chain goes FIRST, and the frame is startable again as early as possible; otherwise it waits until everything that it starts is in place
    if (await this.broken()) await back();
    // Before anything of ours is overwritten: a start record that was cut off can put it on trial, and then it looks for its photos.
    // What belongs to the original comes before that can start again, so that it never sees half of its settings. Ours does not use them
    now ??= await this.settle(keep); this.zones = rest;
    for (let o = PHOTOS, n; o < FLASH_LIMIT; o += n) { n = Math.min(M - o % M, FLASH_LIMIT - o); await this.spread(o, part(o, n), worn, shown(n)); done += n; }
    await put(NVS, part(NVS, NVS_SIZE)); await put(PHY, part(PHY, SECTOR));
    if (!await same(now.slot, now.slot === home ? SLOT_SIZE : copy.size)) await move();        // if ours is where the original belongs, the original steps aside first
    if (now.slot !== home) await move();
    if (md5(await this.records()) !== md5(part(OTADATA, 2 * SECTOR))) {
      // The copy's own records. Nothing can start in the other half meanwhile, so the original starts, whatever a cut leaves of them
      this.zones = [[SLOTS[1 - home], SLOT_SIZE], [OTADATA, 2 * SECTOR]]; await this.write(SLOTS[1 - home], blank(SECTOR)); await this.write(OTADATA, part(OTADATA, 2 * SECTOR));
    }
    this.zones = [[SLOTS[1 - home], SLOT_SIZE], rest[2], [CFG, CFG_SIZE], [RECEIPT, SECTOR]]; await put(SLOTS[1 - home], part(SLOTS[1 - home], SLOT_SIZE));
    // Now the chain, after the slots and the records and before the final comparison (the comparison starts at 0, so the chain is inside it like everything else)
    await back(); this.zones = [rest[2], [CFG, CFG_SIZE], [RECEIPT, SECTOR]];
    // The original starts from here on. What its pictures did not get has one more chance now, minutes later. Only what is still noted then is left out of the comparison
    await this.again(image, worn);
    const last = ok => { if (!ok) throw new Stop('write', 'The final check failed.', 'Please go back to the original software once more.'); }; last(await this.equals(image, [CFG, CFG + SECTOR, CFG + 2 * SECTOR, RECEIPT, ...worn], p => progress(0.88 + 0.11 * p, 'check')));
    // Our settings and the receipt go last: until here they say what was begun, and with which copy. Then they are compared like everything else, together with the table: they are blank, and that is not. The original does not use this part, and is
    // complete: so if one of these sectors cannot be erased, that is said, and does not make it begun for ever. The receipt goes all the same: without it nobody takes the rest for a way back that was cut off
    await this.spread(CFG, part(CFG, CFG_SIZE), left); await this.spread(RECEIPT, part(RECEIPT, SECTOR), left); await this.again(image, left); last(await this.alike(image, TABLE, SLOTS[0], left)); this.running = null; progress(1, 'check'); return { worn, left };
  }
  /** This half has the program that stays: the original, byte for byte; ours that has just spoken; or in a rescue what may still work. Make sure that the loader starts it, by a record that is in order.
   *  If that is not so: first nothing in the other half can start any more. From there on the loader goes to this half whatever the records say, or a cut leaves of them, and if that is still needed they are made new. -> the record */
  async settle(slot) {
    const good = () => this.find(() => this.orderly(slot)); let now = await good(); if (now) return now;
    this.zones = [[SLOTS[1 - slot], SLOT_SIZE], [OTADATA, 2 * SECTOR]]; await this.write(SLOTS[1 - slot], blank(SECTOR)); now = await good(); if (now) return now;
    await this.write(OTADATA + SECTOR, blank(SECTOR)); await this.write(OTADATA, otaRecord(slot + 1, VALID)); return this.chooses({ sector: 0, seq: slot + 1, state: VALID, slot });
  }

  /** Takes the rest of a receipt away. It names no copy; the original software goes on and changes its own data, so no copy fits any more until a new one can be made. Only if everything shows that nothing else of
   *  ours is on the frame — and only after everything on the frame is saved: image is that file, read back (see insure). Even this erase goes through the one gate. A complete note is never touched. */
  clearReceipt(image, progress = () => {}) { return this._job(async () => {
    const s = await this.situation(); if (s.state === 'unclear') throw new Stop('unclear', 'The memory of the frame did not read the same twice.', WAIT); if (!s.fixable) throw new Stop('note', s.receipt ? 'The note on the frame is complete, and it names the copy that belongs to this frame.' : ['unsupported', 'unknown'].includes(s.state) ? 'The memory of this frame is divided in a way that this page does not know, so nothing on it is touched.' : s.receiptDamaged ? 'There is more of Shoebox on this frame than a damaged note, so the note stays.' : 'There is no damaged note on this frame.',
      s.receiptDamaged ? `With your copy ${PAGE}.` : '');
    await this.insure(image, (p, what) => progress(p * 0.95, what));
    await this.quietly(); this.zones = [[RECEIPT, SECTOR]]; await this.write(RECEIPT, blank(SECTOR)); await this.paper(); if (this.receipt || this.receiptDamaged) throw failed(); progress(1, 'check');
  }); }
}
