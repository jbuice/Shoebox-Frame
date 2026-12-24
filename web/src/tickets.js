// SPDX-License-Identifier: MIT
const PRE = 'picpak.sent.';
/** Uploads that may have arrived although nobody has heard so, for each frame by its address. A ticket (protocol.js) is kept before the first byte is sent, and
 *  until that frame has said which number it gave to that upload, or that it has none, whatever happens meanwhile to the list of photos, the cable, the page or the computer.
 *  That number is all that a ticket is good for. Whether a photo is on the frame is decided by the photo there: every byte, and which side of it is up. */
export class Tickets {
  /** storage(): the browser's own, where they outlive the page. Every ticket has an entry of its own, so that two windows cannot overwrite each other's.
   *  If the browser keeps nothing (private window, no space), they are kept here, as long as the page is open. */
  constructor(storage) { this.storage = storage; this.here = new Map(); }
  _try(f) { try { return f(this.storage()); } catch { return undefined; } }
  _name(mac, t) { return `${PRE}${mac}.${t.crc}.${t.added}`; }
  keep(mac, t) { const k = this._name(mac, t), v = `${t.tx} ${t.turns}`; this.here.set(k, v); this._try(s => s.setItem(k, v)); }
  drop(mac, t) { const k = this._name(mac, t); this.here.delete(k); this._try(s => s.removeItem(k)); }
  /** All that are open for this frame, the oldest first. Version 1.3 of this page did not write down which side is up (`turns`). */
  of(mac) {
    const all = new Map(this.here); this._try(s => { for (let i = 0; i < s.length; i++) { const k = s.key(i); if (k.startsWith(PRE)) all.set(k, s.getItem(k)); } }); const start = `${PRE}${mac}.`;
    return [...all].filter(([k]) => k.startsWith(start)).map(([k, v]) => { const [crc, added] = k.slice(start.length).split('.').map(Number), [tx, turns] = String(v).split(' ').map(Number); return { tx, crc, added, turns, sent: true }; })
      .filter(t => [t.tx, t.crc, t.added, t.turns ?? 0].every(Number.isSafeInteger)).sort((a, b) => a.added - b.added);
  }
  /** Would closing the page lose one? */
  get loose() { return [...this.here.keys()].some(k => !this._try(s => s.getItem(k))); }
}
